// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * xa: the Xbox Wireless Adapter driver as an Xbox 360 system DLL (kernel 17559).
 *
 * A class driver linked into the kernel's runtime USB driver list claims the adapter
 * (045e:02fe). AddDevice opens its endpoints; a driver thread then runs the portable
 * core (core/): firmware upload (the file next to xa.xex), radio, pairing, controllers.
 * Controller state lands in g_xa.pads; g_xa and the log ring are read over xbdm.
 *
 * Kernel context rules (see docs/INTERNALS.md): every kernel -> plugin call goes through
 * an NV64 thunk (thunks.s); the driver thread is pinned to a hw thread; Usbd callbacks
 * run on Usbd's DPC and only set flags; the thread reaches Usbd only through
 * platform_360.c's call queue.
 */
#include <stdlib.h>

#include <xecore/xboxkrnl.h>

#include "../core/gip.h"
#include "../core/platform.h"
#include "platform_360.h"
#include "xinput_360.h"
#include "panel_360.h"
#include "rumble_360.h"
#include "firmware_store.h"

#define BARRIER() __lwsync()

#define ADAPTER_VID 0x045E
#define EP_IN_CMD (XA_MT_EP_IN_CMD | 0x80)
#define EP_IN_WLAN (XA_MT_EP_IN_WLAN | 0x80)
#define EP_MAX_PACKET 512

/* the slim (2017) and the original (2015) Xbox Wireless Adapter for Windows: the same driver,
 * each with its own firmware, as in xone */
static const struct {
	u16 pid;
	const char *firmware;
	int no_firmware; /* the notification when it's plugged in and its firmware is missing */
} adapters[] = {
	{ 0x02FE, "xone_dongle_02fe.bin", XA_NOTIFY_NO_FIRMWARE_02FE },
	{ 0x02E6, "xone_dongle_02e6.bin", XA_NOTIFY_NO_FIRMWARE_02E6 },
};

/* the firmware is looked for next to AnyLink360 first, then in AnyLink / xadapter folders on HDD and USB */
#define XA_NAME "AnyLink360"
#define FIRMWARE_PATH_MAX 260
#define FIRMWARE_MAX 0x20000
static const char *const firmware_roots[] = {
	"\\Device\\Harddisk0\\Partition1", "\\Device\\Mass0", "\\Device\\Mass1", "\\Device\\Mass2",
	"\\Device\\Mass3", "\\Device\\BuiltInMuSfc", "\\Device\\BuiltInMuMmcStorage",
};
static const char *const firmware_dirs[] = {
	"\\Apps\\AnyLink 360\\firmware\\",
	"\\Apps\\AnyLink 360\\",
	"\\Plugins\\",
	"\\Apps\\xadapter\\",
	"\\Apps\\xadapter\\firmware\\",
};
/* LDR_DATA_TABLE_ENTRY, as far as the module's full path (the module handle points to it) */
struct ldr_entry {
	u32 links[6];
	void *nt_headers;
	u8 *image_base;
	u32 image_size;
	u16 full_name_length; /* bytes */
	u16 full_name_max;
	const u16 *full_name;
};

/* ExCreateThread: system thread, pinned to hw thread 2 (affinity mask in the top byte) */
#define THREAD_FLAGS (0x2 | (1u << 2) << 24)
#define THREAD_STACK 0x10000
/* The driver thread's priority. Hw thread 2 is also Usbd's DPC processor and home to a
 * XAM worker-pool thread (priority 6) and the title's workers. At the default 5 the
 * driver thread starved whenever the guide opened (that XAM worker kept the processor
 * busy): no input, the controller dropped, and the guide waited on it. A system-process
 * thread may only go up to 9 (17559 clamps the base to 2..9), which is above that worker.
 * It still only runs in short bursts (2 ms sleeps, drain_rx capped). */
#define THREAD_PRIORITY 9
/* KTHREAD fields (kernel 17559, KeSetBasePriorityThread): current priority, and the
 * process base / lowest / highest base priority the increment is clamped to */
#define KTHREAD_PRIORITY 0x70
#define KTHREAD_PRIORITY_MIN 0xc8
#define KTHREAD_PRIORITY_BASE 0xc9
#define KTHREAD_PRIORITY_MAX 0xca
/* frames handed to the core per loop pass, so commands and the heartbeat still run
 * while a backlog drains */
#define DRAIN_MAX 64

/* ---- kernel 17559 ---------------------------------------------------------------------- */
#define K_DRIVER_LIST 0x801A8048    /* LIST_ENTRY head walked by UsbdSelectClassDriver */
#define K_USBD_TIMER_DPC 0x801721D0 /* Usbd's own DPC: byte 3 = target processor + 1 */
#define K_WGC_DRIVER 0x80172598     /* the console's wireless (FF/5D/81) driver entry */
/* kernel 17559 list of USB devices no driver claimed: 20 entries, {node, mask} stride 8
 * (from UsbdTitleDriverSetUnrecognizedPort). An
 * adapter plugged in before we loaded sits here, so we can re-enumerate it (no replug). */
#define K_UNRECOGNIZED 0x801A7FA0
#define K_UNRECOGNIZED_COUNT 20
#define ORD_UsbdGetDeviceDescriptor 759
/* UsbdTitleDriverResetAllUnrecognizedPorts (17559 export table: 0x800D9BB8, prologue
 * mflr r12; bl __savegprlr). It re-queries every unrecognized device so the linked class
 * drivers get offered it again. It queues transfers and timers on unlocked Usbd state, so
 * it runs on Usbd's DPC, never blocks, and finishes asynchronously: the caller's context
 * (~0xF40 bytes, kept alive) carries a KEVENT at +0x1c that is set when it's done. */
#define ORD_UsbdTitleDriverResetAllUnrecognizedPorts 890
#define RESCAN_CTX_SIZE 0x1000
#define RESCAN_EVENT 0x1c
/* The boot grab waits for the title switch after we load to finish (it resets unrecognized
 * ports itself): our loader handing over to Aurora, or, as a launch.ini boot plugin, the
 * boot launching the default title. The running title is XexExecutableModuleHandle (krnl
 * ord 403, a variable). */
#define ORD_XexExecutableModuleHandle 403
#define TITLE_WAIT_MS 60000  /* no switch seen by then: go ahead anyway */
#define TITLE_SETTLE_MS 8000 /* the new title unchanged this long */
#define RESCAN_WAIT_MS 10000
/* at boot the drives or XAM may not be ready the moment launch.xex loads us */
#define BOOT_RETRY_MS 30000

/* after the firmware starts, how long the 360 gets to notice the chip re-enumerating */
#define REENUMERATE_WAIT_MS 1000

long xa_kcall9(const u32 args[9], void *fn);

#define BODY
static HANDLE *pExecutableModule; /* ord 403, optional */
static HANDLE g_self;             /* our module handle, for module_dir firmware lookup */
static volatile int g_xa_inited;
static volatile int g_xa_init_busy;
static volatile int g_xa_running;
static volatile int g_xa_stop_requested;
static void *g_xa_active_node;
static int g_xa_pad_slot[4] = { -1, -1, -1, -1 };

/* ---- status block, read over xbdm (magic "XA36"); initialised, so .data isn't empty ---- */

enum xa_state {
	XA_STARTED = 1, XA_RESOLVE_FAILED, XA_CODE_MISMATCH, XA_WAITING, XA_ADDED,
	XA_FIRMWARE, XA_REENUMERATING, XA_RADIO, XA_RUNNING, XA_REMOVED, XA_FAILED,
	XA_NO_FIRMWARE, XA_RELEASED,
};

/* this build's module name */

struct xa_pad {
	u32 connected;
	u32 wcid;
	u32 packets;
	u16 buttons; /* GIP_GP_BTN_* */
	u8 guide;
	u8 reserved;
	u16 trigger_left, trigger_right; /* 0..1023 */
	s16 stick_left_x, stick_left_y, stick_right_x, stick_right_y;
};

struct xa_status {
	u32 magic;
	u32 version;
	volatile u32 state;
	u32 node;
	u32 adds, removes, match_calls;
	s32 last_error;
	u32 firmware_size;
	u32 rx_cmd, rx_wlan, rx_errors;
	u32 log_addr;
	s32 open_status[4];
	volatile u32 cmd_reset_node; /* xbdm writes a device node: re-enumerate it */
	volatile u32 cmd_pairing;    /* xbdm writes 1: pairing on */
	u32 heartbeat;
	struct xa_pad pads[4];
	/* debug: with hold set, a USB removal stops before each step until xbdm writes
	 * cmd_step = 1 (xa.py step), so a freeze can be pinned to one Usbd call */
	volatile u32 hold;
	volatile u32 cmd_step;
	u32 no_led; /* testing: never send the LED command (xa.py led 0|1, read at adapter start) */
	/* debug: adapter register access over xbdm (xa.py reg). xbdm sets reg_addr (and
	 * reg_value to write), then reg_op = 1 read / 2 write; the thread clears reg_op
	 * when done, with reg_status 0 or a negative error */
	volatile u32 reg_op;
	volatile u32 reg_addr;
	volatile u32 reg_value;
	volatile s32 reg_status;
	volatile u32 cmd_unload; /* xbdm writes 1: tear down and XexUnloadImage ourselves */
	/* xbdm writes 1: hand the adapter over to the next build (xa.py reload). We unbind
	 * the pads, remove the hooks, stop the radio and unlink our driver, but keep the
	 * device: the next build resets it, Usbd calls our remove (on its DPC), and the
	 * adapter re-enumerates into the new driver. State becomes XA_RELEASED, node stays. */
	volatile u32 cmd_release;
};

static inline struct xa_status aj_mk_g_xa(void)
{
	struct xa_status _s;
	memset(&_s, 0, sizeof(_s));
	_s.magic = 0x58413336;
	_s.version = 1;
	_s.hold = 0;
	_s.no_led = 0;
	return _s;
}
struct xa_status g_xa = aj_mk_g_xa();

static struct xa_usb g_usb;
static struct xa_xfer g_close[4]; /* one per close step */
static u32 g_close_step;
static void *g_removing; /* the node whose removal is in progress */
static struct xa_dongle *g_dongle;
static int g_adapter; /* index in adapters[] of the one being taken; set on Usbd's DPC */
static struct {
	u8 *data;
	u32 len;
} g_fw[ARRAY_SIZE(adapters)];

/*
 * IN buffers: heap-allocated on adapter attach and 4 KB page-aligned for EHCI single-TD transfers.
 */
#define IN_WLAN_SIZE 0x4000
static void *g_xa_in_raw;
static u8 *in_cmd_buf[XA_XFER_IN_COUNT];
static u8 *in_wlan_buf[XA_XFER_IN_COUNT];

static int ensure_xa_runtime(void)
{
	uintptr_t base;

	if (!g_dongle) {
		g_dongle = (struct xa_dongle *)aj_calloc(1, sizeof(*g_dongle));
		if (!g_dongle)
			return 0;
	}
	if (!g_xa_in_raw) {
		size_t sz = (size_t)XA_XFER_IN_COUNT * (0x1000u + IN_WLAN_SIZE) + 0x1000u;
		g_xa_in_raw = aj_malloc(sz);
		if (!g_xa_in_raw)
			return 0;
		memset(g_xa_in_raw, 0, sz);
		base = ((uintptr_t)g_xa_in_raw + 0xFFFu) & ~(uintptr_t)0xFFFu;
		for (int i = 0; i < XA_XFER_IN_COUNT; i++) {
			in_cmd_buf[i] = (u8 *)base;
			base += 0x1000u;
		}
		for (int i = 0; i < XA_XFER_IN_COUNT; i++) {
			in_wlan_buf[i] = (u8 *)base;
			base += IN_WLAN_SIZE;
		}
	}
	return 1;
}

static void free_xa_runtime(void)
{
	if (g_xa_in_raw) {
		aj_free(g_xa_in_raw);
		g_xa_in_raw = NULL;
		for (int i = 0; i < XA_XFER_IN_COUNT; i++) {
			in_cmd_buf[i] = NULL;
			in_wlan_buf[i] = NULL;
		}
	}
	if (g_dongle) {
		aj_free(g_dongle);
		g_dongle = NULL;
	}
	xa_usb_wireless_free();
}

static long XaCloseDone(struct usbd_transfer *t, long status);

/* ---- class driver (Usbd DPC) ------------------------------------------------------------ */

u32 xa_bridge_match(const u8 *ifdesc, const u8 *devdesc)
{
	u16 vid, pid;
	unsigned int i;

	if (!g_xa_inited || !devdesc)
		return 0;
	vid = (u16)(devdesc[8] | (devdesc[9] << 8));
	pid = (u16)(devdesc[10] | (devdesc[11] << 8));
	(void)ifdesc;
	g_xa.match_calls++;
	if (vid != ADAPTER_VID)
		return 0;
	for (i = 0; i < ARRAY_SIZE(adapters) && adapters[i].pid != pid; i++)
		;
	if (i == ARRAY_SIZE(adapters))
		return 0;
	xa_log("usb: adapter %04x offered (%s)\n", pid, g_usb.node ? "busy, declined" : "taking it");
	if (g_usb.node)
		return 0;
	g_adapter = (int)i;
	BARRIER(); /* before AddDevice publishes the node the thread waits for */
	return 1;
}

/* open an endpoint into the first block of a group and share its handle with the rest */
static long open_group(void *node, struct xa_xfer *x, int count, int type, int address)
{
	long st = usbd.open_endpoint(node, type, address, EP_MAX_PACKET, 0, &x[0].c.t);

	for (int i = 1; st >= 0 && i < count; i++)
		x[i].c.t = x[0].c.t;
	return st;
}

void xa_bridge_add_device(void *node)
{
	struct xa_usb *u = &g_usb;

	g_xa.adds++;
	g_xa.node = (u32)node;
	xa_log("usb: adding device %08x\n", (u32)node);
	usbd.add_device_complete(node, 0);

	memset(&u->ctrl, 0, sizeof(u->ctrl));
	memset(&u->bulk_out, 0, sizeof(u->bulk_out));
	memset(u->in_cmd, 0, sizeof(u->in_cmd));
	memset(u->in_wlan, 0, sizeof(u->in_wlan));
	u->open_status[0] = usbd.open_default_endpoint(node, &u->ctrl.c);
	u->open_status[1] = open_group(node, &u->bulk_out, 1, USBD_TYPE_BULK, XA_MT_EP_OUT);
	u->open_status[2] = open_group(node, u->in_cmd, XA_XFER_IN_COUNT, USBD_TYPE_BULK, EP_IN_CMD);
	u->open_status[3] = open_group(node, u->in_wlan, XA_XFER_IN_COUNT, USBD_TYPE_BULK,
				       EP_IN_WLAN);
	for (int i = 0; i < 4; i++)
		g_xa.open_status[i] = u->open_status[i];
	xa_log("usb: endpoints opened: %08x %08x %08x %08x\n", (u32)u->open_status[0],
	       (u32)u->open_status[1], (u32)u->open_status[2], (u32)u->open_status[3]);

	u->gone = 0;
	u->broken = 0;
	g_xa_active_node = NULL;
	BARRIER();
	u->node = node;
	/* with no firmware at all the adapter stays unused: keep that the state xa.py shows */
	if (g_xa.state != XA_NO_FIRMWARE)
		g_xa.state = XA_ADDED;
}

/* closes the endpoints one by one, then the default endpoint, then reports the removal
 * done, as the kernel's own drivers do. A close is asynchronous (Usbd links the block
 * into the controller's close list) and its completion continues here through
 * XaCloseDone, sometimes from inside the close call itself. So each step has its own
 * block: Usbd may still be unlinking the previous one when its callback runs. */
static void close_next(void *node)
{
	struct xa_usb *u = &g_usb;

	for (;;) {
		u32 step = g_close_step++;
		struct xa_xfer *c;

		if (step < 3) {
			static const int order[3] = { 3, 2, 1 }; /* wlan, cmd, out */
			int which = order[step];
			struct xa_xfer *x = which == 3 ? &u->in_wlan[0] : which == 2 ? &u->in_cmd[0]
										   : &u->bulk_out;

			if (u->open_status[which] < 0)
				continue;
			c = &g_close[step];
			memset(c, 0, sizeof(*c));
			c->c.t.saved_endpoint = x->c.t.endpoint;
			c->c.t.callback = (void *)XaCloseDone;
			xa_log("usb: closing endpoint %d\n", which);
			usbd.queue_close_endpoint(node, c);
			return;
		}
		if (step == 3) {
			if (u->open_status[0] < 0)
				continue;
			c = &g_close[step];
			memset(c, 0, sizeof(*c));
			c->c.t.saved_endpoint = u->ctrl.c.t.endpoint;
			c->c.t.callback = (void *)XaCloseDone;
			xa_log("usb: closing the default endpoint\n");
			usbd.queue_close_default_endpoint(node, c);
			return;
		}
		g_xa.removes++;
		g_xa.state = XA_REMOVED;
		g_removing = NULL;
		xa_log("usb: device %08x removed\n", (u32)node);
		usbd.remove_device_complete(node);
		return;
	}
}

static long XaCloseDone(struct usbd_transfer *t, long status)
{
	xa_log("usb: close %d done (status %08x)\n", (int)((struct xa_xfer *)t - g_close),
	       (u32)status);
	if (g_xa.hold)
		xa_log("usb: holding before the next removal step\n");
	else
		close_next(g_removing);
	return 0;
}

/* xa.py step: the next held removal step, on Usbd's DPC */
static void step_removal(void *arg)
{
	(void)arg;
	if (g_removing)
		close_next(g_removing);
	else
		xa_log("usb: no removal in progress\n");
}

int xa_bridge_is_device(void *node)
{
	return node != NULL && node == g_usb.node;
}

void xa_bridge_remove_device(void *node)
{
	if (node != g_usb.node) {
		usbd.remove_device_complete(node);
		return;
	}
	xa_log("usb: device %08x is going away\n", (u32)node);
	g_usb.gone = 1;
	BARRIER();
	g_usb.node = 0;
	g_close_step = 0;
	g_removing = node;
	if (g_xa.hold)
		xa_log("usb: holding the removal (xa.py step runs each step)\n");
	else
		close_next(node);
}

/* ---- controllers --------------------------------------------------------------------------- */

static struct xa_pad *pad_for(struct gip_client *gc)
{
	return (struct xa_pad *)gc->user;
}

static void pad_ready(struct gip_client *gc)
{
	for (int i = 0; i < 4; i++) {
		struct xa_pad *p = &g_xa.pads[i];
		int slot;

		if (p->connected)
			continue;
		slot = aj_pad_alloc_slot(1, ADAPTER_VID, adapters[g_adapter].pid);
		if (slot < 0) {
			xa_log("pad: client %d ready, but all 4 unified pads are taken\n", gc->xc->wcid);
			return;
		}
		memset(p, 0, sizeof(*p));
		p->wcid = gc->xc->wcid;
		p->connected = 1;
		g_xa_pad_slot[i] = slot;
		gc->user = p;
		panel_pad_reset(slot);
		xr_pad_reset(slot);
		xa_log("pad %d (xa %d): ready (client %d)%s\n", slot, i, gc->xc->wcid,
		       gc->guitar ? " as a guitar" : "");
		xa_xinput_set_guitar(slot, gc->guitar);
		xa_xinput_bind(slot);
		xa_xinput_notify(XA_NOTIFY_PAD_ON);
		return;
	}
	xa_log("pad: client %d ready, but all 4 pads are taken\n", gc->xc->wcid);
}

static void pad_input(struct gip_client *gc, const struct gip_gamepad_state *s)
{
	struct xa_pad *p = pad_for(gc);
	bool changed;
	int local, slot;

	if (!p)
		return;
	local = (int)(p - g_xa.pads);
	slot = g_xa_pad_slot[local];
	changed = p->buttons != s->buttons || p->guide != s->guide;
	p->buttons = s->buttons;
	p->guide = s->guide;
	p->trigger_left = s->trigger_left;
	p->trigger_right = s->trigger_right;
	p->stick_left_x = s->stick_left_x;
	p->stick_left_y = s->stick_left_y;
	p->stick_right_x = s->stick_right_x;
	p->stick_right_y = s->stick_right_y;
	p->packets++;

	if (slot >= 0) {
		struct gip_gamepad_state st = *s;
		panel_filter(slot, &st);
		xa_xinput_update(slot, &st);
	}

	if (changed)
		xa_log("pad %d: buttons %04x%s\n", slot >= 0 ? slot : local, s->buttons,
		       s->guide ? " Guide" : "");
}

static void pad_gone(struct gip_client *gc)
{
	struct xa_pad *p = pad_for(gc);

	if (p) {
		int local = (int)(p - g_xa.pads);
		int slot = g_xa_pad_slot[local];
		xa_log("pad %d (xa %d): off\n", slot >= 0 ? slot : local, local);
		if (slot >= 0) {
			xa_xinput_unbind(slot);
			panel_pad_reset(slot);
			aj_pad_free_slot(slot);
			g_xa_pad_slot[local] = -1;
		}
		p->connected = 0;
		gc->user = NULL;
	}
}

static inline struct gip_ops aj_mk_pad_ops(void)
{
	struct gip_ops _s;
	memset(&_s, 0, sizeof(_s));
	_s.ready = pad_ready;
	_s.input = pad_input;
	_s.gone = pad_gone;
	return _s;
}
static const struct gip_ops pad_ops = aj_mk_pad_ops();

static void client_added(struct xa_client *client)
{
	client->priv = gip_client_new(client, &pad_ops, NULL);
}

static void client_removed(struct xa_client *client)
{
	struct gip_client *gc = (struct gip_client *)client->priv;

	if (gc && gc->user)
		pad_gone(gc);
	gip_client_free(gc);
	client->priv = NULL;
}

static void client_data(struct xa_client *client, const u8 *data, int len)
{
	struct gip_client *gc = (struct gip_client *)client->priv;
	if (!gc)
		return;
	{
		struct xa_pad *p = (struct xa_pad *)gc->user;
		if (p && len >= 1 && data[0] == 0x20) {
			int slot = g_xa_pad_slot[(int)(p - g_xa.pads)];
			if (slot >= 0)
				panel_raw_input(slot, ADAPTER_VID, adapters[g_adapter].pid, data, len);
		}
	}
	gip_rx(gc, data, len);
}

static inline struct xa_dongle_ops aj_mk_dongle_ops(void)
{
	struct xa_dongle_ops _s;
	memset(&_s, 0, sizeof(_s));
	_s.client_added = client_added;
	_s.client_removed = client_removed;
	_s.client_data = client_data;
	return _s;
}
static const struct xa_dongle_ops dongle_ops = aj_mk_dongle_ops();

/* ---- driver thread ------------------------------------------------------------------------- */

/* appends s to the path at out (n: its length so far); the new length, or -1 if too long */
static int path_append(char *out, int n, const char *s)
{
	while (*s) {
		if (n >= FIRMWARE_PATH_MAX - 1)
			return -1;
		out[n++] = *s++;
	}
	out[n] = 0;
	return n;
}

/* the folder xa.xex was loaded from, with a trailing backslash, from our loader entry. Only a
 * \Device\ path inside an entry that really describes this image is trusted; 0 = unknown. */
static int module_dir(char *out)
{
	const struct ldr_entry *e = (const struct ldr_entry *)g_self;
	int n, slash = -1;

	if (!e || !e->full_name || (u8 *)&g_xa < e->image_base ||
	    (u8 *)&g_xa >= e->image_base + e->image_size)
		return 0;
	n = e->full_name_length / 2;
	if (n < 9 || n >= FIRMWARE_PATH_MAX)
		return 0;
	for (int i = 0; i < n; i++) {
		if (e->full_name[i] > 0x7e || e->full_name[i] < 0x20)
			return 0;
		out[i] = (char)e->full_name[i];
		if (out[i] == '\\')
			slash = i;
	}
	out[n] = 0;
	if (memcmp(out, "\\Device\\", 8) || slash < 0)
		return 0;
	out[slash + 1] = 0;
	return slash + 1;
}

/* apps dir on the same device where this module was loaded, e.g.
 * \Device\Mass0\Apps\AnyLink 360; 0 = unknown. */
static int module_apps_dir(char *out)
{
	static const char *const roots[] = {
		"\\Device\\Harddisk0\\Partition1", "\\Device\\Mass0", "\\Device\\Mass1",
		"\\Device\\Mass2", "\\Device\\Mass3", "\\Device\\BuiltInMuSfc",
		"\\Device\\BuiltInMuMmcStorage",
	};
	char dir[FIRMWARE_PATH_MAX];
	int n = module_dir(dir);
	if (n <= 0)
		return 0;
	for (unsigned int i = 0; i < ARRAY_SIZE(roots); i++) {
		unsigned int rl = 0;
		while (roots[i][rl])
			rl++;
		if ((unsigned int)n <= rl || memcmp(dir, roots[i], rl) != 0 ||
		    dir[rl] != '\\')
			continue;
		int m = path_append(out, 0, roots[i]);
		m = path_append(out, m, "\\Apps\\AnyLink 360");
		return (m > 0) ? m : 0;
	}
	return 0;
}

/* the firmware at path, or NULL (*status: why). Usa firmware_store (rutas NT
 * nativas + respaldo fopen) para compartir exactamente la misma resolucion de
 * rutas que el resto del plugin; el archivo se lee por streaming. */
static u8 *load_firmware_at(const char *path, u32 *len, NTSTATUS *status)
{
	FwFile f;
	u8 *buf;
	u32 total;
	size_t got = 0;

	*len = 0;
	if (status)
		*status = (NTSTATUS)0xC0000034L; /* OBJECT_NAME_NOT_FOUND */
	if (!path || !path[0] || !FwStore_Open(path, &f))
		return NULL;
	if (f.size < 1024u || f.size > FIRMWARE_MAX) {
		FwStore_Close(&f);
		if (status)
			*status = (NTSTATUS)0xC0000001L; /* STATUS_UNSUCCESSFUL */
		return NULL;
	}
	total = f.size;
	buf = (u8 *)aj_malloc(total);
	if (!buf) {
		FwStore_Close(&f);
		if (status)
			*status = (NTSTATUS)0xC000009AL; /* INSUFFICIENT_RESOURCES */
		return NULL;
	}
	while (got < total) {
		u32 chunk = (total - (u32)got > 65536u) ? 65536u : (total - (u32)got);
		size_t n = FwStore_ReadAt(&f, (u32)got, buf + got, chunk);
		if (!n)
			break;
		got += n;
	}
	FwStore_Close(&f);
	if (got < 1024u) {
		aj_free(buf);
		if (status)
			*status = (NTSTATUS)0xC0000001L;
		return NULL;
	}
	*len = (u32)got;
	if (status)
		*status = 0;
	xa_log("xa: firmware %u bytes from %s\n", (u32)got, path);
	return buf;
}

/* the firmware named name from the first place that has it; NULL if none does. The places
 * tried are logged the first time only, as the boot retries call this every second. */
static u8 *load_firmware(const char *name, u32 *len, bool *logged_once)
{
	bool logged = *logged_once;
	char path[FIRMWARE_PATH_MAX];
	char rootPath[FIRMWARE_PATH_MAX];
	char rootName[64];
	char activeApps[FIRMWARE_PATH_MAX];
	NTSTATUS st = (NTSTATUS)0xC0000034L;
	u8 *fw;
	int n;

	/* 1. Junto al propio modulo (si el loader reporto una ruta \\Device\\ valida) */
	n = module_dir(path);
	if (n > 0 && path_append(path, n, name) > 0) {
		if ((fw = load_firmware_at(path, len, &st)))
			return fw;
		if (!logged)
			xa_log("xa: no firmware at %s (%08x)\n", path, (u32)st);
	} else if (!logged) {
		xa_log("xa: own path unknown, trying the default folders\n");
	}

	/* 2. Ruta canonica del pack: <appsDir>/firmware/<name>, priorizando la
	 * unidad desde la que se cargo el plugin y luego Hdd, Usb0..Usb3 e IntMu
	 * mediante firmware_store (NT nativo + fopen de respaldo). */
	int haveActive = module_apps_dir(activeApps) > 0;
	if (FwStore_FindFirmware(haveActive ? activeApps : NULL, name, path, sizeof(path), rootName, sizeof(rootName))) {
		if ((fw = load_firmware_at(path, len, &st)))
			return fw;
		if (!logged)
			xa_log("xa: found %s but could not read it (%08x)\n", path, (u32)st);
	}

	/* 3. Ubicaciones heredadas (raiz de Apps, Plugins, xadapter) */
	for (unsigned int i = 0; i < ARRAY_SIZE(firmware_roots); i++) {
		for (unsigned int d = 0; d < ARRAY_SIZE(firmware_dirs); d++) {
			n = path_append(rootPath, 0, firmware_roots[i]);
			if (n < 0 || (n = path_append(rootPath, n, firmware_dirs[d])) < 0 ||
			    path_append(rootPath, n, name) < 0)
				continue;
			if ((fw = load_firmware_at(rootPath, len, &st)))
				return fw;
			g_xa.last_error = st;
			if (!logged)
				xa_log("xa: no firmware at %s (%08x)\n", rootPath, (u32)st);
		}
	}
	*logged_once = true;
	return NULL;
}

/* loads every adapter's firmware not loaded yet; the number of adapters that have one */
static int load_all_firmware(void)
{
	static bool logged[ARRAY_SIZE(adapters)];
	int have = 0;

	for (unsigned int i = 0; i < ARRAY_SIZE(adapters); i++) {
		if (!g_fw[i].data) {
			u32 len = 0;
			u8 *fw = load_firmware(adapters[i].firmware, &len, &logged[i]);

			if (fw && len >= 1024) {
				g_fw[i].data = fw;
				g_fw[i].len = len;
			}
		}
		have += g_fw[i].data != NULL;
	}
	return have;
}

/* xbdm commands, checked during waits and steady state */
static void wait_ms(unsigned int ms);

static void service_commands(void)
{
	u32 node = g_xa.cmd_reset_node;

	if (node) {
		g_xa.cmd_reset_node = 0;
		xa_log("xa: re-enumerating device %08x\n", node);
		if ((void *)node == g_usb.node)
			xa_usbd_reset(&g_usb, (void *)node);
		else
			xa_usbd_reset(NULL, (void *)node);
	}
	if (g_xa.reg_op && g_dongle) {
		u32 op = g_xa.reg_op, addr = g_xa.reg_addr, val = g_xa.reg_value;

		if (!g_usb.node || g_usb.gone) {
			g_xa.reg_status = -XA_ENODEV;
		} else if (op == 1) {
			g_xa.reg_status = xa_mt_peek(&g_dongle->mt, addr, &val);
			g_xa.reg_value = val;
			xa_log("reg: %08x = %08x (%d)\n", addr, val, g_xa.reg_status);
		} else {
			xa_mt_poke(&g_dongle->mt, addr, val);
			g_xa.reg_status = 0;
			xa_log("reg: %08x <- %08x\n", addr, val);
		}
		BARRIER();
		g_xa.reg_op = 0;
	}
	if (g_xa.cmd_step) {
		g_xa.cmd_step = 0;
		xa_usbd_run(step_removal, NULL);
	}
	if (g_xa.cmd_pairing && g_dongle) {
		g_xa.cmd_pairing = 0;
		if (g_xa.state == XA_RUNNING)
			xa_dongle_set_pairing(g_dongle, true);
	}
	g_xa.heartbeat++;
}

static void wait_ms(unsigned int ms)
{
	for (unsigned int i = 0; i < ms && !g_xa_stop_requested; i += 10) {
		service_commands();
		xa_sleep_ms(10);
	}
}

static void start_in(struct xa_xfer *x, u8 ep, u8 *buf, u32 size)
{
	if (xa_usb_start_in(&g_usb, x, ep, buf, size))
		g_xa.rx_errors++;
}

/* hands the frames the IN completions queued to the core (platform_360.c keeps the
 * transfers themselves flowing) */
static void drain_rx(void)
{
	static u32 logged;
	const u8 *data;
	u8 ep;
	int len, n = 0;

	if (!g_dongle)
		return;
	while (n++ < DRAIN_MAX && (len = xa_usb_rx_next(&data, &ep)) > 0) {
		if (logged < 6) {
			logged++;
			xa_log("usb: in %02x, %d bytes\n", ep, len);
		}
		if (ep == EP_IN_CMD)
			g_xa.rx_cmd++;
		else
			g_xa.rx_wlan++;
		xa_dongle_rx(g_dongle, data, len);
	}
	g_xa.rx_errors = xa_rx_errors + xa_rx_dropped;
}

static u32 init_adapter(void *context)
{
	int a = g_adapter;
	int err;
	(void)context;

	if (a < 0 || a >= (int)ARRAY_SIZE(adapters) || g_xa_stop_requested) {
		g_xa_init_busy = 0;
		return 0;
	}
	if (!ensure_xa_runtime()) {
		xa_log("xa: out of memory allocating MT76 runtime buffers\n");
		g_xa.state = XA_FAILED;
		g_xa_init_busy = 0;
		return 0;
	}
	if (!g_fw[a].data)
		load_all_firmware();
	if (!g_fw[a].data) {
		xa_log("xa: firmware missing for adapter %04x (%s)\n", adapters[a].pid, adapters[a].firmware);
		g_xa.state = XA_NO_FIRMWARE;
		xa_xinput_notify(adapters[a].no_firmware);
		g_xa_init_busy = 0;
		return 0;
	}

	g_xa.firmware_size = g_fw[a].len;
	memset(g_dongle, 0, sizeof(*g_dongle));
	g_dongle->ops = &dongle_ops;
	g_dongle->mt.usb = &g_usb;
	g_dongle->no_led = g_xa.no_led;

	for (int i = 0; i < 4; i++) {
		if (g_usb.open_status[i] < 0) {
			xa_log("xa: endpoint %d did not open: %08x\n", i, (u32)g_usb.open_status[i]);
			g_xa.state = XA_FAILED;
			g_xa_init_busy = 0;
			return 0;
		}
	}

	g_xa.state = XA_FIRMWARE;
	err = xa_mt_load_firmware(&g_dongle->mt, g_fw[a].data, g_fw[a].len);
	if (err == XA_MT_REENUMERATE) {
		xa_log("xa: adapter re-enumerating after firmware upload\n");
		g_xa.state = XA_REENUMERATING;
		for (unsigned int ms = 0; ms < REENUMERATE_WAIT_MS && !g_usb.gone && !g_xa_stop_requested; ms += 10)
			wait_ms(10);
		if (!g_usb.gone && !g_xa_stop_requested && g_usb.node) {
			xa_log("xa: no removal seen: asking Usbd to re-enumerate it\n");
			if (xa_usbd_reset(&g_usb, g_usb.node))
				xa_log("xa: cannot re-enumerate (a transfer is stuck): re-plug the adapter\n");
		}
		g_xa_init_busy = 0;
		return 0;
	}
	if (err || g_xa_stop_requested || g_usb.gone) {
		xa_log("xa: firmware load failed: %d\n", err);
		g_xa.last_error = err;
		g_xa.state = XA_FAILED;
		g_xa_init_busy = 0;
		return 0;
	}
	xa_log("xa: firmware running\n");

	for (int i = 0; i < XA_XFER_IN_COUNT; i++) {
		start_in(&g_usb.in_cmd[i], EP_IN_CMD, in_cmd_buf[i], 0x1000u);
		start_in(&g_usb.in_wlan[i], EP_IN_WLAN, in_wlan_buf[i], IN_WLAN_SIZE);
	}

	g_xa.state = XA_RADIO;
	err = xa_dongle_start(g_dongle);
	if (err || g_xa_stop_requested || g_usb.gone) {
		xa_log("xa: radio init failed: %d\n", err);
		g_xa.last_error = err;
		g_xa.state = XA_FAILED;
		g_xa_init_busy = 0;
		return 0;
	}
	g_xa.state = XA_RUNNING;
	xa_log("xa: radio up, waiting for controllers\n");
	xa_xinput_notify(XA_NOTIFY_READY);
	xa_usb_out_async(1);
	BARRIER();
	g_xa_running = 1;
	g_xa_init_busy = 0;
	return 0;
}

static u32 AjMt76InitThread(void *context)
{
	u32 r;

	Aj_StackMark(AJ_STACK_INIT, 1);
	r = init_adapter(context);
	Aj_StackMark(AJ_STACK_INIT, 0);
	return r;
}

static void xa_cleanup_clients(void)
{
	if (!g_dongle)
		return;
	if (g_xa.state != XA_REENUMERATING && g_xa.state != XA_NO_FIRMWARE)
		xa_dongle_stop(g_dongle);
	for (int i = 0; i < XA_DONGLE_MAX_CLIENTS; i++) {
		if (g_dongle->clients[i] && g_dongle->clients[i]->priv)
			client_removed(g_dongle->clients[i]);
	}
}

int xa_bridge_init(void)
{
	HANDLE krnl = NULL;
	void *p = NULL;

	for (int i = 0; i < 4; i++)
		g_xa_pad_slot[i] = -1;
	g_adapter = -1;
	g_xa_stop_requested = 0;
	g_xa_init_busy = 0;
	g_xa_running = 0;
	g_xa_active_node = NULL;
	g_xa.state = XA_STARTED;
	g_xa.log_addr = (u32)&xa_log_ring;

	if (!usbd.add_device_complete || !ke_dpc.insert)
		return -XA_EINVAL;

	if (XexGetModuleHandle("xboxkrnl.exe", &krnl) < 0 || !krnl)
		return -1;
	XexGetModuleHandle(XA_NAME, &g_self);
	XexGetProcedureAddress(krnl, ORD_XexExecutableModuleHandle, &p);
	pExecutableModule = (HANDLE *)p;

	g_xa.state = XA_WAITING;
	g_xa_inited = 1;
	xa_log("xa: MT76 wireless bridge initialized\n");
	return 0;
}

int xa_bridge_running(void)
{
	return g_xa_running || g_xa_active_node ? 1 : 0;
}

/* something Usbd still holds uses the buffers free_xa_runtime frees */
static int xa_transfers_busy(void)
{
	if (g_removing || xa_usb_out_pending(&g_usb))
		return 1;
	for (int i = 0; i < XA_XFER_IN_COUNT; i++)
		if ((g_usb.in_cmd[i].buffer && !g_usb.in_cmd[i].done) ||
		    (g_usb.in_wlan[i].buffer && !g_usb.in_wlan[i].done))
			return 1;
	return 0;
}

void xa_bridge_tick(void)
{
	if (!g_xa_inited)
		return;

	if (g_xa_running) {
		if (g_usb.gone || g_usb.broken || g_xa_stop_requested) {
			xa_usb_out_async(0);
			xa_cleanup_clients();
			if (g_usb.broken)
				xa_log("xa: a USB transfer timed out; waiting for the adapter to be re-plugged\n");
			g_xa_running = 0;
			g_xa_active_node = NULL;
			if (!g_usb.broken) {
				for (int w = 0; w < 50 && g_removing; w++)
					xa_sleep_ms(10);
				if (!xa_transfers_busy())
					free_xa_runtime();
			}
			return;
		}
		if (g_dongle) {
			u32 title = pExecutableModule ? (u32)*pExecutableModule : 0;
			drain_rx();
			xa_usb_in_service(&g_usb, (u32)xa_now_ms());
			xa_dongle_poll(g_dongle);
			for (int i = 0; i < XA_DONGLE_MAX_CLIENTS; i++) {
				struct gip_client *gc = g_dongle->clients[i] ? (struct gip_client *)g_dongle->clients[i]->priv : NULL;
				struct xa_pad *p;
				int local, slot;

				if (!gc)
					continue;
				p = (struct xa_pad *)gc->user;
				if (p) {
					local = (int)(p - g_xa.pads);
					slot = g_xa_pad_slot[local];
					if (slot >= 0) {
						xa_xinput_poll(slot);
						xr_service(slot, gc, title);
					}
				}
				gip_poll(gc);
			}
		}
		service_commands();
		return;
	}

	if (g_usb.gone || g_xa_stop_requested)
		g_xa_active_node = NULL;

	if (g_usb.node && !g_usb.gone && !g_usb.broken && !g_xa_init_busy && !g_xa_stop_requested &&
	    g_usb.node != g_xa_active_node) {
		HANDLE hThread = NULL;
		u32 tid = 0;
		g_xa_active_node = g_usb.node;
		g_xa_init_busy = 1;
		BARRIER();
		if (ExCreateThread(&hThread, THREAD_STACK, (LPDWORD)&tid, 0, (void *)AjMt76InitThread, NULL, THREAD_FLAGS) >= 0 &&
		    hThread) {
			NtClose(hThread);
		} else {
			g_xa_init_busy = 0;
		}
	}
}

int xa_bridge_get_status(struct xa_link_status *out)
{
	if (!out)
		return 0;
	memset(out, 0, sizeof(*out));
	out->attached = (g_usb.node != NULL && !g_usb.gone) ? 1u : 0u;
	out->state = g_xa.state;
	out->firmware_size = g_xa.firmware_size;
	out->last_error = g_xa.last_error;
	out->vid = ADAPTER_VID;
	if (g_adapter >= 0 && g_adapter < (int)ARRAY_SIZE(adapters)) {
		out->pid = adapters[g_adapter].pid;
		aj_snprintf(out->firmware, sizeof(out->firmware), "%s", adapters[g_adapter].firmware);
	} else {
		out->pid = 0;
		out->firmware[0] = '\0';
	}
	for (int i = 0; i < 4; i++) {
		if (g_xa.pads[i].connected)
			out->client_count++;
	}
	/* MAC sintetizada por el firmware MT76: 62:45:bx:xx:xx:xx (prefijo fijo) */
	out->mac[0] = 0x62; out->mac[1] = 0x45; out->mac[2] = 0xbd;
	return 1;
}

void xa_bridge_shutdown(void)
{
	g_xa_stop_requested = 1;
	g_xa_inited = 0;
	BARRIER();
	/* the start-up thread sees the stop within a USB transfer and its cancel (1.5 s) */
	for (int w = 0; w < 300 && g_xa_init_busy; w++)
		xa_sleep_ms(10);
	if (g_xa_init_busy) {
		/* it is still using g_dongle, the buffers and the firmware: leave them to it */
		xa_log("xa: the start-up thread has not stopped: its memory stays allocated\n");
		return;
	}
	xa_usb_out_async(0);
	xa_cleanup_clients();
	g_xa_running = 0;
	g_xa_active_node = NULL;
	g_usb.gone = 1;
	if (!g_usb.broken) {
		for (int w = 0; w < 50 && g_removing; w++)
			xa_sleep_ms(10);
		if (!xa_transfers_busy())
			free_xa_runtime();
	}
	for (unsigned int i = 0; i < ARRAY_SIZE(adapters); i++) {
		if (g_fw[i].data) {
			aj_free(g_fw[i].data);
			g_fw[i].data = NULL;
			g_fw[i].len = 0;
		}
	}
}


