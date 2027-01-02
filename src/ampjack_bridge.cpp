// SPDX-License-Identifier: GPL-3.0-or-later
#include "ampjack/aj_msvc_compat.h"
#include <xecore/xboxkrnl.h>
#include "ampjack/xbox360/kernel_360.h"

#define BARRIER() __lwsync()

typedef struct _XBOX_KRNL_VERSION_AJ {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION_AJ, *PXBOX_KRNL_VERSION_AJ;

extern "C" {
    extern PXBOX_KRNL_VERSION_AJ XboxKrnlVersion;
}

#include "ampjack/core/gip.h"
#include "ampjack/core/platform.h"
#include "ampjack/xbox360/platform_360.h"
#include "ampjack/xbox360/detour.h"
#include "ampjack/xbox360/xinput_360.h"
#include "ampjack/xbox360/file_360.h"
#include "ampjack/xbox360/eq_360.h"
#include "ampjack/xbox360/surround_360.h"
#include "ampjack/xbox360/settings_360.h"
#include "ampjack/xbox360/team_360.h"
#include "ampjack/xbox360/voice_360.h"
#include "ampjack/xbox360/game_360.h"
#include "ampjack/xbox360/panel_360.h"
#include "ampjack/xbox360/hud_360.h"

#include "ampjack_bridge.h"
#include "xinput_virtual.h"
#include "remap.h"
#include "title_profile.h"
#include "config_store.h"
#include "lang.h"
#include "gip_guitar_policy.h"
#include "xbox_hooks.h"
#include "hid_parse.h"
#include "hid_device_class_policy.h"
#include "pad_snapshot.h"
#include "logger.h"
#include "compat.h"
#include "anylink_time.h"
#include "voice_sync.h"
#include "health.h"
#include "usb_bt_driver.h"
#include "usb_enet.h"
extern bool UsbBt_BlocksUsbdRescan();

namespace {

static const int kMaxAjPads = 4;
static const int kMaxAjDetours = 4;
static volatile LONG g_ajVoiceHooksBusy = 0;
static volatile LONG g_ajVoiceHooksDoneAtMs = 0;

struct AjSlotState {
    volatile LONG allocated;
    volatile LONG ready;
    volatile LONG isWireless;
    u16 vid;
    u16 pid;
    volatile LONG stateSeq;
    HidPadState pad;
    volatile LONG guideEdge;
    u8 lastGuide;
    volatile LONG rumbleLeft;   // 0..100
    volatile LONG rumbleRight;  // 0..100
    volatile LONG rumbleDirty;
    volatile LONG headsetPending; // 0 = none, 1 = bind, -1 = unbind
    u32 boundUid;
    u32 boundCtx;
    volatile LONG rxReports;
    DWORD boundAtMs;
    volatile LONG firstReportLogged;
    volatile LONG noReportWarned;
    volatile LONG isGuitar;     // guitarra GIP: subtipo XInput propio en esta ranura
};

static AjSlotState g_ajSlots[kMaxAjPads];
static volatile LONG g_ajTitleId = 0;
static volatile LONG g_ajInited = 0;
static volatile LONG g_ajSubsystemsInited = 0;
static volatile LONG g_ajDeferredStart = 0;
static volatile LONG g_ajThreadsRunning = 0;
static volatile LONG g_ajClaimAllowed = 0;
static volatile LONG g_ajStopRequested = 0;
static volatile LONG g_ajHooksEnabled = 0;
static volatile LONG g_ajCloudCompat = 0;
static volatile LONG g_ajAttachedCount = 0;

static HANDLE g_ajDriverThread = NULL;
static HANDLE g_ajXamThread = NULL;
static KEVENT g_ajXamEvent;
static volatile LONG g_ajNotifyMask = 0;

struct AjTitleSlotSnap {
    u8  allocated;
    u8  ready;
    u8  isWireless;
    s8  user;
    u16 vid;
    u16 pid;
    u32 rxReports;
};

static volatile LONG g_ajTitleBeforePending = 0;
static unsigned int g_ajTitleBeforeOldId = 0;
static unsigned int g_ajTitleBeforeNewId = 0;
static AjTitleSlotSnap g_ajTitleBeforeSnap[kMaxAjPads];
static volatile LONG g_ajTitleAfterPending = 0;
static DWORD g_ajTitleAfterAtMs = 0;
static unsigned int g_ajTitleAfterId = 0;
static u32 g_ajTitleBeforeReports[kMaxAjPads] = { 0, 0, 0, 0 };
static unsigned int g_ajLastWlsState = 0xFFFFFFFFu;
static unsigned int g_ajLastWlsClients = 0xFFFFFFFFu;
static int g_ajLastWlsAttached = -1;

// Pending USBD match handoff (DISPATCH_LEVEL only: single producer/consumer per USBD DPC)
static volatile LONG g_ajPendingKind = 0; // 0 = none, 1 = wired GIP, 2 = MT76 wireless
static u16 g_ajPendingVid = 0;
static u16 g_ajPendingPid = 0;

// Dedicated executable stubs for AmpJack detours (d_swap, d_close, d_submit, d_present)
static TrampolineHookRecord g_ajHookRecs[kMaxAjDetours];
static volatile LONG g_ajDetourUsed[kMaxAjDetours];

static __declspec(naked) void Stub_AjDetour0() {
    __emit(0x60000018); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_AjDetour1() {
    __emit(0x60000019); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_AjDetour2() {
    __emit(0x6000001A); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_AjDetour3() {
    __emit(0x6000001B); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static void* const kDetourStubs[kMaxAjDetours] = {
    (void*)Stub_AjDetour0,
    (void*)Stub_AjDetour1,
    (void*)Stub_AjDetour2,
    (void*)Stub_AjDetour3
};

// Retail 17559 XamUserBindDeviceCallback & Vibration table addresses (verified before deref)
static const DWORD kXamBind17559 = 0x816D9060u;
static const DWORD kXamVibTable17559 = 0x81AAC2DCu;
typedef int (*AjXamBindFn)(DWORD uid, DWORD ctx, BYTE category, BYTE disconnect, BYTE* outUser);

static bool Is17559Kernel() {
    if (!XboxKrnlVersion) return false;
    return XboxKrnlVersion->Build == 17559;
}

static AjXamBindFn ResolveXamBind17559() {
    if (!Is17559Kernel()) return NULL;
    if (!MmIsAddressValid((PVOID)kXamBind17559)) return NULL;
    const u32* code = (const u32*)kXamBind17559;
    if (code[0] != 0x7C8B2378u || code[1] != 0x7CA42B78u) return NULL;
    return (AjXamBindFn)kXamBind17559;
}

static u16 MapGipButtonsToXInput(u16 gipButtons) {
    u16 out = 0;
    if (gipButtons & GIP_GP_BTN_MENU)     out |= XINPUT_GAMEPAD_START;
    if (gipButtons & GIP_GP_BTN_VIEW)     out |= XINPUT_GAMEPAD_BACK;
    if (gipButtons & GIP_GP_BTN_A)        out |= XINPUT_GAMEPAD_A;
    if (gipButtons & GIP_GP_BTN_B)        out |= XINPUT_GAMEPAD_B;
    if (gipButtons & GIP_GP_BTN_X)        out |= XINPUT_GAMEPAD_X;
    if (gipButtons & GIP_GP_BTN_Y)        out |= XINPUT_GAMEPAD_Y;
    if (gipButtons & GIP_GP_BTN_DPAD_U)   out |= XINPUT_GAMEPAD_DPAD_UP;
    if (gipButtons & GIP_GP_BTN_DPAD_D)   out |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (gipButtons & GIP_GP_BTN_DPAD_L)   out |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (gipButtons & GIP_GP_BTN_DPAD_R)   out |= XINPUT_GAMEPAD_DPAD_RIGHT;
    if (gipButtons & GIP_GP_BTN_BUMPER_L) out |= XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (gipButtons & GIP_GP_BTN_BUMPER_R) out |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (gipButtons & GIP_GP_BTN_STICK_L)  out |= XINPUT_GAMEPAD_LEFT_THUMB;
    if (gipButtons & GIP_GP_BTN_STICK_R)  out |= XINPUT_GAMEPAD_RIGHT_THUMB;
    return out;
}

static void AjLogSink(const char* line) {
    if (line && line[0]) {
        LogInfo("[AJ] %s", line);
    }
}

static DWORD __stdcall AjXamThread(LPVOID param) {
    (void)param;
    while (!InterlockedCompareExchange(&g_ajStopRequested, 0, 0)) {
        Health_Beat(HT_AJXAM, "bucle");
        LONGLONG timeout = -100LL * 10000LL; // 100 ms
        KeWaitForSingleObject(&g_ajXamEvent, 0, 0, FALSE, &timeout);
        if (InterlockedCompareExchange(&g_ajStopRequested, 0, 0))
            break;

        AjXamBindFn pBind = ResolveXamBind17559();
        for (int i = 0; i < kMaxAjPads; ++i) {
            LONG op = InterlockedExchange(&g_ajSlots[i].headsetPending, 0);
            if (op == 0 || !pBind)
                continue;
            bool connect = (op > 0);
            u32 uid = 0, ctx = 0;
            bool haveIds = Xv_GetSlotUidAndCtx(XV_SRC_AMPJACK, (u8)i, &uid, &ctx);
            if (!haveIds && connect) {
                for (int w = 0; w < 25 && !InterlockedCompareExchange(&g_ajStopRequested, 0, 0); ++w) {
                    xa_sleep_ms(20);
                    if (Xv_GetSlotUidAndCtx(XV_SRC_AMPJACK, (u8)i, &uid, &ctx)) {
                        haveIds = true;
                        break;
                    }
                }
            } else if (!haveIds && !connect &&
                       g_ajSlots[i].boundUid != 0 && g_ajSlots[i].boundCtx != 0) {
                uid = g_ajSlots[i].boundUid;
                ctx = g_ajSlots[i].boundCtx;
                haveIds = true;
            }
            if (haveIds) {
                if (connect) {
                    g_ajSlots[i].boundUid = uid;
                    g_ajSlots[i].boundCtx = ctx;
                    BARRIER();
                }
                BYTE dummy = 0xFF;
                int st = Xv_CallXamBind(uid, ctx, 1u /* category 1: headset */, connect ? 0u : 1u, &dummy);
                if (!connect) {
                    g_ajSlots[i].boundUid = 0;
                    g_ajSlots[i].boundCtx = 0;
                    BARRIER();
                }
                xa_log("xinput: pad %d headset %s uid=%08x ctx=%08x -> %08x\n",
                       i, connect ? "bound" : "unbound", uid, ctx, (u32)st);
            } else {
                xa_log("xinput: pad %d headset %s skipped (no bound XInput slot)\n",
                       i, connect ? "bind" : "unbind");
            }
        }
    }
    return 0;
}

static DWORD __stdcall AjBootRescanThread(LPVOID param) {
    (void)param;
    if (!InterlockedCompareExchange(&g_ajStopRequested, 0, 0)) {
        Health_StackMark(HS_AJ_RESCAN);
        xw_bridge_boot_rescan();
        Health_StackLeave(HS_AJ_RESCAN);
    }
    return 0;
}

static DWORD __stdcall AjDriverThread(LPVOID param) {
    (void)param;
    u8* kt = Is17559Kernel() ? aj_current_kthread() : NULL;
    u8 origCeiling = kt ? kt[0xCA] : 0;
    int curPrio = 9;
    if (kt) {
        KeSetBasePriorityThread(kt, (LONG)(curPrio - kt[0xC9]));
    }

    // Boot rescan in its own transient thread so hotplug works immediately while title settles
    HANDLE hRescan = NULL;
    DWORD rescanTid = 0;
    if (ExCreateThread(&hRescan, 0x8000, &rescanTid, 0, (PVOID)AjBootRescanThread, NULL,
                       0x2u | ((1u << 2) << 24)) >= 0 && hRescan) {
        NtClose(hRescan);
    }

    while (!InterlockedCompareExchange(&g_ajStopRequested, 0, 0)) {
        int audioLive = xw_bridge_audio_active();
        int wantPrio = audioLive ? 20 : 9;
        if (wantPrio != curPrio && kt) {
            if (wantPrio > 9 && kt[0xCA] < (u8)wantPrio) {
                kt[0xCA] = (u8)wantPrio;
            }
            KeSetBasePriorityThread(kt, (LONG)(wantPrio - kt[0xC9]));
            if (wantPrio <= 9) {
                kt[0xCA] = origCeiling;
            }
            curPrio = wantPrio;
        }

        Health_Beat(HT_AMPJACK, "mandos");
        xw_bridge_tick();
        xa_bridge_tick();
        Health_Beat(HT_AMPJACK, "voz y panel");
        xv_poll();
        panel_poll();
        hud_poll();
        xt_poll();
        xq_poll();
        xs_poll();

        // Sin mandos no hay nada que atender deprisa: 10 ms bastan para ver uno nuevo.
        const bool idle = !audioLive && !xw_bridge_port_used() && !xa_bridge_running();
        xa_sleep_ms(audioLive ? 1u : (idle ? 10u : 2u));
    }
    Health_Stop(HT_AMPJACK);
    if (kt && curPrio != 9) {
        KeSetBasePriorityThread(kt, (LONG)(9 - kt[0xC9]));
        kt[0xCA] = origCeiling;
    }
    return 0;
}

} // namespace

// Gate universal para la re-oferta USBD de AmpJack xw: nunca mientras
// BT-COLD/BT-RECOVER/ENET-COLD o un dispositivo BT/Ethernet gestionado o en
// transicion este activo. xw solo considera ademas nodos Microsoft 0x045E.
unsigned char Aj_UsbdProcessor(void) {
    const unsigned char cpu = UsbdDpc_TargetProcessor();
    return cpu != 0u ? cpu : 3u;    // antes de arrancar Bluetooth: el de los kernels vistos
}

void Aj_HudBeat(int running) {
    if (running) Health_Beat(HT_HUD, "bucle");
    else Health_Stop(HT_HUD);
}

typedef char assert_aj_stack_ids[(HS_AJ_TEAM == HS_AJ_FILES + AJ_STACK_TEAM && HS_AJ_INIT == HS_AJ_FILES + AJ_STACK_INIT) ? 1 : -1];
void Aj_StackMark(int which, int running) {
    if (running) Health_StackMark(HS_AJ_FILES + which);
    else Health_StackLeave(HS_AJ_FILES + which);
}

int Aj_UsbdRescanBlocked(void) {
    return (UsbBt_BlocksUsbdRescan() || UsbEnet_BlocksUsbdRescan()) ? 1 : 0;
}

// ---------------------------------------------------------------------------
// AmpJack C/C++ platform/detour/XInput symbol implementations
// ---------------------------------------------------------------------------

volatile u32 xa_xinput_mute = 0;

static __declspec(naked) void Stub_AjGetKthread(void) {
    __emit(0x806D0100u); // lwz r3, 0x100(r13)
    __emit(0x4E800020u); // blr
}

u8* aj_current_kthread(void) {
    typedef u8* (*GetKthreadFn)(void);
    return ((GetKthreadFn)Stub_AjGetKthread)();
}

void aj_flush_ppc_cache(void* addr, u32 size) {
    FlushPowerPCCache(addr, size);
}

int detour_install(struct detour* d, const char* name, void* target, const void* hook) {
    if (!d || !target || !hook) return -XA_EINVAL;
    int idx = -1;
    for (int i = 0; i < kMaxAjDetours; ++i) {
        if (InterlockedCompareExchange(&g_ajDetourUsed[i], 1, 0) == 0) {
            idx = i;
            break;
        }
    }
    if (idx < 0) return -XA_ENOMEM;

    memset(&g_ajHookRecs[idx], 0, sizeof(g_ajHookRecs[idx]));
    void* stub = kDetourStubs[idx];
    // Publish trampoline metadata BEFORE patching target so a concurrent caller
    // entering the hook immediately sees a valid d->trampoline pointer.
    d->name = name;
    d->target = (u32*)target;
    d->trampoline = (u32*)stub;
    d->slot = NULL;
    d->prev_hook = 0;
    d->adopted = 0;
    d->aj_rec = &g_ajHookRecs[idx];
    BARRIER();
    if (!InstallChainedTrampoline(target, (void*)hook, stub, DETOUR_TRAMPOLINE_WORDS, g_ajHookRecs[idx])) {
        d->trampoline = NULL;
        d->aj_rec = NULL;
        BARRIER();
        InterlockedExchange(&g_ajDetourUsed[idx], 0);
        xa_log("detour: InstallChainedTrampoline failed for %s (%08x)\n",
               name ? name : "?", (u32)target);
        return -XA_EINVAL;
    }
    return 0;
}

void detour_remove(struct detour* d) {
    if (!d || !d->aj_rec) return;
    TrampolineHookRecord* rec = (TrampolineHookRecord*)d->aj_rec;
    // Con otro plugin encima el registro sigue ocupado y el trampolin en pie.
    if (!RestoreChainedTrampoline(*rec)) {
        d->aj_rec = NULL;
        return;
    }
    int idx = (int)(rec - g_ajHookRecs);
    if (idx >= 0 && idx < kMaxAjDetours) {
        InterlockedExchange(&g_ajDetourUsed[idx], 0);
    }
    d->trampoline = NULL;
    d->aj_rec = NULL;
}

int aj_pad_alloc_slot(int is_wireless, u16 vid, u16 pid) {
    for (int i = 0; i < kMaxAjPads; ++i) {
        if (InterlockedCompareExchange(&g_ajSlots[i].allocated, 1, 0) == 0) {
            AjSlotState& st = g_ajSlots[i];
            InterlockedExchange(&st.ready, 0);
            InterlockedExchange(&st.isWireless, is_wireless ? 1 : 0);
            InterlockedExchange(&st.isGuitar, 0);
            st.vid = vid;
            st.pid = pid;
            InterlockedIncrement(&st.stateSeq);
            BARRIER();
            memset(&st.pad, 0, sizeof(st.pad));
            BARRIER();
            InterlockedIncrement(&st.stateSeq);
            st.lastGuide = 0;
            st.boundUid = 0;
            st.boundCtx = 0;
            InterlockedExchange(&st.guideEdge, 0);
            InterlockedExchange(&st.rumbleLeft, 0);
            InterlockedExchange(&st.rumbleRight, 0);
            InterlockedExchange(&st.rumbleDirty, 0);
            InterlockedExchange(&st.headsetPending, 0);
            InterlockedExchange(&st.rxReports, 0);
            st.boundAtMs = 0;
            InterlockedExchange(&st.firstReportLogged, 0);
            InterlockedExchange(&st.noReportWarned, 0);
            return i;
        }
    }
    return -1;
}

void aj_pad_free_slot(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return;
    AjSlotState& st = g_ajSlots[slot];
    InterlockedExchange(&st.ready, 0);
    InterlockedExchange(&st.guideEdge, 0);
    // Cancel pending bind (+1) without dropping a queued headset unbind (-1).
    InterlockedCompareExchange(&st.headsetPending, 0, 1);
    InterlockedIncrement(&st.stateSeq);
    BARRIER();
    memset(&st.pad, 0, sizeof(st.pad));
    BARRIER();
    InterlockedIncrement(&st.stateSeq);
    InterlockedExchange(&st.isGuitar, 0);
    InterlockedExchange(&st.allocated, 0);
}

int xa_xinput_init(void) {
    return Is17559Kernel() ? 0 : -XA_ENODEV;
}

void xa_xinput_shutdown(void) {
    for (int i = 0; i < kMaxAjPads; ++i) {
        AjSlotState& st = g_ajSlots[i];
        InterlockedExchange(&st.ready, 0);
        InterlockedIncrement(&st.stateSeq);
        BARRIER();
        memset(&st.pad, 0, sizeof(st.pad));
        BARRIER();
        InterlockedIncrement(&st.stateSeq);
    }
}

void xa_xinput_release(void) {
    xa_xinput_shutdown();
}

bool xa_xinput_drain(unsigned int ms) {
    xa_sleep_ms(ms);
    return true;
}

bool xa_xinput_quiesce(void) {
    return true;
}

int xa_xinput_bind(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return -1;
    AjSlotState& st = g_ajSlots[slot];
    st.boundAtMs = AnyLink_NowMs();
    InterlockedExchange(&st.firstReportLogged, 0);
    InterlockedExchange(&st.noReportWarned, 0);
    InterlockedExchange(&st.ready, 1);
    if (Config_GetDiagVerbose()) {
        const int user = xa_xinput_user(slot);
        LogInfo("%s Slot %d bound (type=%s VID=0x%04X PID=0x%04X XInput=P%d)",
                (st.vid == 0x1532u) ? "[RAZER-DIAG]" : (st.isWireless ? "[WLS-DIAG]" : "[AJ-DIAG]"),
                slot, st.isWireless ? "WIRELESS" : "WIRED_GIP",
                static_cast<unsigned>(st.vid), static_cast<unsigned>(st.pid),
                (user >= 0) ? (user + 1) : 0);
    }
    return 0;
}

void xa_xinput_set_guitar(int slot, bool guitar) {
    if (slot < 0 || slot >= kMaxAjPads) return;
    InterlockedExchange(&g_ajSlots[slot].isGuitar, guitar ? 1 : 0);
}

void xa_xinput_unbind(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return;
    AjSlotState& st = g_ajSlots[slot];
    InterlockedExchange(&st.ready, 0);
    InterlockedExchange(&st.guideEdge, 0);
    // Cancel pending bind (+1) without dropping a queued headset unbind (-1).
    InterlockedCompareExchange(&st.headsetPending, 0, 1);
    InterlockedIncrement(&st.stateSeq);
    BARRIER();
    memset(&st.pad, 0, sizeof(st.pad));
    BARRIER();
    InterlockedIncrement(&st.stateSeq);
}

int xa_xinput_bind_headset(int slot, bool connect) {
    if (slot < 0 || slot >= kMaxAjPads) return -1;
    if (!ResolveXamBind17559()) return -1;
    InterlockedExchange(&g_ajSlots[slot].headsetPending, connect ? 1 : -1);
    KeSetEvent(&g_ajXamEvent, 0, FALSE);
    return 0;
}

bool xa_xinput_active(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return false;
    return InterlockedCompareExchange(&g_ajSlots[slot].ready, 0, 0) != 0;
}

int xa_xinput_user(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return -1;
    u8 u = Xv_GetPlayerForSource(XV_SRC_AMPJACK, (u8)slot);
    return (u < 4u) ? (int)u : -1;
}

void xa_xinput_update(int slot, const struct gip_gamepad_state* s) {
    if (slot < 0 || slot >= kMaxAjPads || !s) return;
    AjSlotState& st = g_ajSlots[slot];
    InterlockedIncrement(&st.stateSeq);
    BARRIER();
    u16 btns = MapGipButtonsToXInput(s->buttons);
    if (s->guide) {
        btns |= HID_PAD_GUIDE_BIT;
    }
    st.pad.buttons = btns;
    st.pad.rawButtons = s->buttons;
    st.pad.leftTrigger = (u8)(s->trigger_left >> 2);
    st.pad.rightTrigger = (u8)(s->trigger_right >> 2);
    st.pad.leftX = s->stick_left_x;
    st.pad.leftY = s->stick_left_y;
    st.pad.rightX = s->stick_right_x;
    st.pad.rightY = s->stick_right_y;
    st.pad.hat = 0xFF;
    st.pad.battery = 0xFF;
    st.pad.valid = 1;
    TitleProfile_Direct(TPROF_AMPJACK, static_cast<u32>(slot), st.vid, st.pid,
                        st.isGuitar != 0 ? HID_CLASS_GUITAR : HID_CLASS_GAMEPAD, st.pad);
    if (s->guide && !st.lastGuide) {
        InterlockedExchange(&st.guideEdge, 1);
    }
    st.lastGuide = s->guide ? 1 : 0;
    BARRIER();
    InterlockedIncrement(&st.stateSeq);
    const LONG cnt = InterlockedIncrement(&st.rxReports);
    if (cnt == 1 && Config_GetDiagVerbose() && InterlockedExchange(&st.firstReportLogged, 1) == 0) {
        const int user = xa_xinput_user(slot);
        LogInfo("%s Slot %d primer reporte GIP recibido (type=%s VID=0x%04X PID=0x%04X XInput=P%d btns=0x%04X)",
                (st.vid == 0x1532u) ? "[RAZER-DIAG]" : (st.isWireless ? "[WLS-DIAG]" : "[AJ-DIAG]"),
                slot, st.isWireless ? "WIRELESS" : "WIRED_GIP",
                static_cast<unsigned>(st.vid), static_cast<unsigned>(st.pid),
                (user >= 0) ? (user + 1) : 0,
                static_cast<unsigned>(btns));
    }
}

void xa_xinput_poll(int slot) {
    (void)slot;
}

bool xa_xinput_take_rumble(int slot, u8* left, u8* right) {
    if (slot < 0 || slot >= kMaxAjPads || !left || !right) return false;
    if (InterlockedExchange(&g_ajSlots[slot].rumbleDirty, 0) == 0)
        return false;
    *left = (u8)InterlockedCompareExchange(&g_ajSlots[slot].rumbleLeft, 0, 0);
    *right = (u8)InterlockedCompareExchange(&g_ajSlots[slot].rumbleRight, 0, 0);
    return true;
}

int xa_xinput_impulse_enabled(void) {
    // Ajuste del Manager: "Gatillos de impulso" (Xbox One / Series por GIP).
    return Config_GetImpulseTriggers() ? 1 : 0;
}

int xa_xinput_vibration(int slot) {
    int user = xa_xinput_user(slot);
    if (user < 0 || user > 3 || !Is17559Kernel()) return -1;
    if (!MmIsAddressValid((PVOID)kXamVibTable17559)) return -1;
    u8 val = ((const volatile u8*)kXamVibTable17559)[user];
    return (val == 0) ? 0 : 1;
}

u32 xa_xinput_vibration_table(void) {
    if (!Is17559Kernel() || !MmIsAddressValid((PVOID)kXamVibTable17559))
        return 0;
    const volatile u8* t = (const volatile u8*)kXamVibTable17559;
    return ((u32)t[0] << 24) | ((u32)t[1] << 16) | ((u32)t[2] << 8) | (u32)t[3];
}

void xa_xinput_notify(int msg) {
    if (xa_xinput_mute) return;
    if (msg >= 0 && msg < XA_NOTIFY_COUNT) {
        InterlockedOr(&g_ajNotifyMask, (1L << msg));
    }
}

void xa_xinput_debug_log(void) {
}

// ---------------------------------------------------------------------------
// AnyLink 360 Bridge Entry Points
// ---------------------------------------------------------------------------

extern "C" void AmpJack_NotifyVoiceHooksBegin(void) {
    InterlockedExchange(&g_ajVoiceHooksBusy, 1);
    InterlockedExchange(&g_ajVoiceHooksDoneAtMs, 0);
}

extern "C" void AmpJack_NotifyVoiceHooksEnd(void) {
    InterlockedExchange(&g_ajVoiceHooksDoneAtMs, static_cast<LONG>(AnyLink_NowMs()));
    InterlockedExchange(&g_ajVoiceHooksBusy, 0);
    LogInfo("[AJ] Ventana de hooks de voz cerrada; BT-COLD esperara 2.5 s antes de sondear/resetear USB.");
}

extern "C" int AmpJack_IsVoiceHooksBusy(void) {
    return InterlockedCompareExchange(&g_ajVoiceHooksBusy, 0, 0) != 0 ? 1 : 0;
}

extern "C" unsigned int AmpJack_GetVoiceHooksDoneAtMs(void) {
    return static_cast<unsigned int>(InterlockedCompareExchange(&g_ajVoiceHooksDoneAtMs, 0, 0));
}

static void EnsureAmpJackFullActive() {
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0))
        return;
    if (InterlockedCompareExchange(&g_ajThreadsRunning, 1, 0) != 0)
        return;

    InterlockedExchange(&g_ajDeferredStart, 0);
    g_ajStopRequested = 0;

    if (InterlockedCompareExchange(&g_ajSubsystemsInited, 1, 0) == 0) {
        xf_init();
        xq_init();
        xsv_init();
        xs_init();
        xt_init();
    }

    if (InterlockedCompareExchange(&g_ajHooksEnabled, 0, 0) != 0) {
        xv_init();
        panel_init();
        // hud_init() verifica los 23 opcodes de VdSwap antes de engancharse
        // (fail-closed automatico si otro plugin modifico VdSwap).
        hud_init();
    }

    DWORD tid = 0;
    ExCreateThread(&g_ajXamThread, 0x8000, &tid, 0, (PVOID)AjXamThread, NULL,
                   0x2u | ((1u << 4) << 24));
    ExCreateThread(&g_ajDriverThread, 0x10000, &tid, 0, (PVOID)AjDriverThread, NULL,
                   0x2u | ((1u << 2) << 24));

    LogInfo("[AmpJack] Worker & XAM headset threads started (hooks=%d).",
            (int)InterlockedCompareExchange(&g_ajHooksEnabled, 0, 0));
}

void AmpJack_Initialize(bool safeMode) {
    if (InterlockedCompareExchange(&g_ajInited, 1, 0) != 0)
        return;

    memset(g_ajSlots, 0, sizeof(g_ajSlots));
    memset((void*)g_ajDetourUsed, 0, sizeof(g_ajDetourUsed));
    g_ajStopRequested = 0;
    g_ajNotifyMask = 0;
    g_ajPendingKind = 0;
    InterlockedExchange(&g_ajSubsystemsInited, 0);
    InterlockedExchange(&g_ajDeferredStart, 0);
    g_ajHooksEnabled = (safeMode || !Is17559Kernel()) ? 0 : 1;
    // El reclamo USB se permite en cuanto AmpJack esta inicializado, aunque el
    // hilo worker aun no haya arrancado: si el adaptador 045E:02FE/02E6 ya esta
    // presente al registrar el driver USBD, su MatchDevice/AddDevice llega antes
    // que AmpJack_StartHooksAndThreads. El dispositivo queda encolado en el
    // puente y el worker lo procesa al arrancar (evita perderlo en arranque frio).
    InterlockedExchange(&g_ajClaimAllowed, safeMode ? 0 : 1);
    InterlockedExchange(&g_ajAttachedCount, 0);

    KeInitializeEvent(&g_ajXamEvent, 1 /* SynchronizationEvent */, FALSE);

    // AnytLink: en kernels distintos de 17559 no existe la direccion del DPC
    // de Usbd que usa AmpJack. El puente xw pasa a modo directo (mismas
    // llamadas Usbd, sin DPC) para que GIP/Razer funcione tambien en 17349.
    xw_bridge_set_compat_direct(!Is17559Kernel());
    int xwErr = xw_bridge_init();
    // El puente MT76 es independiente del GIP con cable: no debe caerse si xw
    // falla (por ejemplo, si una firma de kernel no coincide).
    int xaErr = xa_bridge_init();

    LogInfo("[AmpJack] Initialized (lazy, safeMode=%d, krnl17559=%d, xw=%d, xa=%d).",
            safeMode ? 1 : 0, Is17559Kernel() ? 1 : 0, xwErr, xaErr);
    aj_log_drain(AjLogSink);
}

void AmpJack_StartHooksAndThreads() {
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0))
        return;
    if (InterlockedCompareExchange(&g_ajThreadsRunning, 0, 0) != 0)
        return;

    if (InterlockedCompareExchange(&g_ajAttachedCount, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_ajPendingKind, 0, 0) == 0) {
        InterlockedExchange(&g_ajDeferredStart, 1);
        AmpJack_NotifyVoiceHooksEnd();
        LogInfo("[AmpJack] En espera bajo demanda (0 hilos/hooks hasta detectar adaptador Xbox Wireless/GIP).");
        return;
    }

    EnsureAmpJackFullActive();
}

void AmpJack_LogTitleTransition(unsigned int oldTitleId, unsigned int newTitleId) {
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0))
        return;
    // Solo captura rapida de contadores en el gate (sin I/O); [TITLE-BEFORE]
    // y [TITLE-AFTER] se escriben desde AmpJack_TickPassive() si diag_verbose=1.
    bool anySlot = false;
    for (int i = 0; i < kMaxAjPads; ++i) {
        AjSlotState& st = g_ajSlots[i];
        const u32 reps = static_cast<u32>(InterlockedCompareExchange(&st.rxReports, 0, 0));
        g_ajTitleBeforeReports[i] = reps;
        AjTitleSlotSnap& sn = g_ajTitleBeforeSnap[i];
        sn.allocated = (InterlockedCompareExchange(&st.allocated, 0, 0) != 0) ? 1u : 0u;
        sn.ready = (InterlockedCompareExchange(&st.ready, 0, 0) != 0) ? 1u : 0u;
        sn.isWireless = (InterlockedCompareExchange(&st.isWireless, 0, 0) != 0) ? 1u : 0u;
        sn.vid = st.vid;
        sn.pid = st.pid;
        sn.rxReports = reps;
        sn.user = sn.allocated ? static_cast<s8>(xa_xinput_user(i)) : static_cast<s8>(-1);
        if (sn.allocated) anySlot = true;
    }
    if (anySlot || InterlockedCompareExchange(&g_ajAttachedCount, 0, 0) > 0) {
        g_ajTitleBeforeOldId = oldTitleId;
        g_ajTitleBeforeNewId = newTitleId;
        g_ajTitleAfterId = newTitleId;
        g_ajTitleAfterAtMs = AnyLink_NowMs() + 3000u;
        BARRIER();
        InterlockedExchange(&g_ajTitleBeforePending, 1);
        InterlockedExchange(&g_ajTitleAfterPending, 1);
    }
}

u32 xa_guitar_tilt(void) {
    return static_cast<u32>(Config_GetGuitar()) & 0xFFFFu;
}

void AmpJack_SetTitle(unsigned int titleId) {
    InterlockedExchange(&g_ajTitleId, static_cast<LONG>(titleId));
}

// Una linea cada vez que cambia lo que ve el juego de una guitarra GIP.
static void LogGuitarPolicy() {
    static u32 s_slots = 0, s_title = 0, s_cfg = 0;
    static bool s_global = false;
    u32 slots = 0;
    for (int i = 0; i < kMaxAjPads; ++i) {
        if (AmpJack_IsSlotReady(i) && InterlockedCompareExchange(&g_ajSlots[i].isGuitar, 0, 0) != 0)
            slots |= 1u << i;
    }
    const u32 title = static_cast<u32>(InterlockedCompareExchange(&g_ajTitleId, 0, 0));
    const u32 packed = Config_GetGuitar();
    const bool global = Remap_GetGuitarMode();
    if (slots == s_slots && title == s_title && packed == s_cfg && global == s_global) return;
    s_slots = slots;
    s_title = title;
    s_cfg = packed;
    s_global = global;
    if (slots == 0u) return;
    GuitarConfig cfg;
    Guitar_Unpack(packed, &cfg);
    LogInfo("[AJ] Guitarra GIP: ranuras=0x%X titulo=0x%08X subtipo=%u selector en LT=%d inclinacion=%u/%u",
            slots, title, Guitar_XinputSubtype(&cfg, title, global),
            Guitar_PickupToLt(&cfg, title) ? 1 : 0,
            static_cast<unsigned>(cfg.tiltOn), static_cast<unsigned>(cfg.tiltOff));
}

void AmpJack_TickPassive() {
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0))
        return;

    if (InterlockedCompareExchange(&g_ajDeferredStart, 0, 0) != 0 &&
        (InterlockedCompareExchange(&g_ajAttachedCount, 0, 0) > 0 ||
         InterlockedCompareExchange(&g_ajPendingKind, 0, 0) != 0)) {
        EnsureAmpJackFullActive();
    }

    aj_log_drain(AjLogSink);
    LogGuitarPolicy();

    const DWORD nowMs = AnyLink_NowMs();
    const bool verbose = Config_GetDiagVerbose();

    // Emitir [TITLE-BEFORE] capturado en UpdateTitleGate desde el tick pasivo.
    if (InterlockedExchange(&g_ajTitleBeforePending, 0) != 0 && verbose) {
        for (int i = 0; i < kMaxAjPads; ++i) {
            const AjTitleSlotSnap& sn = g_ajTitleBeforeSnap[i];
            if (!sn.allocated) continue;
            LogInfo("%s [TITLE-BEFORE] 0x%08X -> 0x%08X | slot=%d type=%s VID=0x%04X PID=0x%04X claimed=1 ready=%u XInput=P%d rxReports=%u",
                    (sn.vid == 0x1532u) ? "[RAZER-DIAG]" : "[AJ-DIAG]",
                    g_ajTitleBeforeOldId, g_ajTitleBeforeNewId, i,
                    sn.isWireless ? "WIRELESS" : "WIRED_GIP",
                    static_cast<unsigned>(sn.vid), static_cast<unsigned>(sn.pid),
                    static_cast<unsigned>(sn.ready),
                    (sn.user >= 0) ? (static_cast<int>(sn.user) + 1) : 0,
                    static_cast<unsigned>(sn.rxReports));
        }
    }

    // Diagnostico de enlace inalambrico MT76 (#49: Xbox One 1537 + Gen 2).
    if (verbose) {
        AmpJackWirelessStatus ws;
        if (AmpJack_GetWirelessStatus(ws)) {
            if (ws.attached != g_ajLastWlsAttached ||
                ws.xaState != g_ajLastWlsState ||
                ws.clients != g_ajLastWlsClients) {
                g_ajLastWlsAttached = ws.attached;
                g_ajLastWlsState = ws.xaState;
                g_ajLastWlsClients = ws.clients;
                if (ws.attached || ws.xaState >= 5u) {
                    LogInfo("[WLS-DIAG] state=%u(xa=%u) attached=%d VID=0x%04X PID=0x%04X clients=%u fw='%s'(%u B) err=%d",
                            ws.state, ws.xaState, ws.attached,
                            static_cast<unsigned>(ws.vendorId), static_cast<unsigned>(ws.productId),
                            ws.clients, ws.firmwareFile, ws.firmwareSize, ws.lastError);
                }
            }
        }

        // Si un mando inalambrico lleva >=3 s enlazado sin ningun reporte GIP, avisar en log.
        for (int i = 0; i < kMaxAjPads; ++i) {
            AjSlotState& st = g_ajSlots[i];
            if (InterlockedCompareExchange(&st.allocated, 0, 0) == 0) continue;
            if (InterlockedCompareExchange(&st.ready, 0, 0) == 0) continue;
            if (InterlockedCompareExchange(&st.rxReports, 0, 0) == 0 &&
                st.boundAtMs != 0u &&
                (nowMs - st.boundAtMs) >= 3000u &&
                InterlockedExchange(&st.noReportWarned, 1) == 0) {
                const int user = xa_xinput_user(i);
                LogInfo("%s Slot %d (%04X:%04X type=%s XInput=P%d): enlazado pero 0 reportes GIP tras 3 s.",
                        (st.vid == 0x1532u) ? "[RAZER-DIAG]" : (st.isWireless ? "[WLS-DIAG]" : "[AJ-DIAG]"),
                        i, static_cast<unsigned>(st.vid), static_cast<unsigned>(st.pid),
                        st.isWireless ? "WIRELESS" : "WIRED_GIP",
                        (user >= 0) ? (user + 1) : 0);
            }
        }
    }

    // Foto posterior al cambio de titulo (#51: estado tras abrir juego).
    if (InterlockedCompareExchange(&g_ajTitleAfterPending, 0, 0) != 0 &&
        static_cast<LONG>(nowMs - g_ajTitleAfterAtMs) >= 0) {
        InterlockedExchange(&g_ajTitleAfterPending, 0);
        if (verbose) {
            bool anySlot = false;
            for (int i = 0; i < kMaxAjPads; ++i) {
                AjSlotState& st = g_ajSlots[i];
                if (InterlockedCompareExchange(&st.allocated, 0, 0) == 0) continue;
                anySlot = true;
                const u32 reps = static_cast<u32>(InterlockedCompareExchange(&st.rxReports, 0, 0));
                const u32 delta = reps - g_ajTitleBeforeReports[i];
                const int user = xa_xinput_user(i);
                LogInfo("%s [TITLE-AFTER] title=0x%08X | slot=%d type=%s VID=0x%04X PID=0x%04X claimed=1 ready=%ld XInput=P%d rxReports=%u (+%u)",
                        (st.vid == 0x1532u) ? "[RAZER-DIAG]" : "[AJ-DIAG]",
                        g_ajTitleAfterId, i,
                        st.isWireless ? "WIRELESS" : "WIRED_GIP",
                        static_cast<unsigned>(st.vid), static_cast<unsigned>(st.pid),
                        static_cast<long>(InterlockedCompareExchange(&st.ready, 0, 0)),
                        (user >= 0) ? (user + 1) : 0,
                        static_cast<unsigned>(reps), static_cast<unsigned>(delta));
            }
            if (!anySlot) {
                LogInfo("[AJ-DIAG] [TITLE-AFTER] title=0x%08X | 0 slots GIP activos (attachedCount=%ld).",
                        g_ajTitleAfterId, static_cast<long>(InterlockedCompareExchange(&g_ajAttachedCount, 0, 0)));
            }
        }
    }

    LONG mask = InterlockedExchange(&g_ajNotifyMask, 0);
    if (mask != 0) {
        // Mismo orden que XA_NOTIFY_*.
        static const LangText kMsgs[XA_NOTIFY_COUNT] = {
            LT_AJ_AUDIO, LT_AJ_XW_READY, LT_AJ_XW_NO_FW, LT_AJ_COPY_02FE, LT_AJ_COPY_02E6,
            LT_AJ_PAD_ON, LT_AJ_SLOTS_FULL, LT_AJ_MIC_OFF, LT_AJ_MIC_ON
        };
        for (int i = 0; i < XA_NOTIFY_COUNT; ++i) {
            if (mask & (1L << i)) {
                ShowConsoleNotification(LT(kMsgs[i]));
            }
        }
    }
}

void AmpJack_Shutdown() {
    if (InterlockedExchange(&g_ajInited, 0) == 0)
        return;

    LONG hadHooks = InterlockedExchange(&g_ajHooksEnabled, 0);
    InterlockedExchange(&g_ajClaimAllowed, 0);
    xg_quiesce();
    InterlockedExchange(&g_ajStopRequested, 1);
    KeSetEvent(&g_ajXamEvent, 0, FALSE);

    // Una transferencia USB sincrona tarda hasta 1,5 s en rendirse (1 s y su cancelacion).
    bool driverStopped = true;
    if (g_ajDriverThread) {
        driverStopped = WaitForSingleObject(g_ajDriverThread, 3000) == WAIT_OBJECT_0;
        NtClose(g_ajDriverThread);
        g_ajDriverThread = NULL;
    }
    if (g_ajXamThread) {
        WaitForSingleObject(g_ajXamThread, 500);
        NtClose(g_ajXamThread);
        g_ajXamThread = NULL;
    }
    InterlockedExchange(&g_ajThreadsRunning, 0);

    if (hadHooks != 0) {
        hud_shutdown();
        xv_shutdown();
    }
    if (!driverStopped) {
        LogError("[AMPJACK] El hilo no ha parado en 3 s: su memoria se queda reservada.");
        return;
    }
    if (InterlockedExchange(&g_ajSubsystemsInited, 0) != 0) {
        xt_shutdown();
        xf_shutdown();
    }
    xa_bridge_shutdown();
    xw_bridge_shutdown();
    aj_log_drain(AjLogSink);
}

void AmpJack_SetCloudCompatibility(bool enabled) {
    const LONG want = enabled ? 1 : 0;
    const LONG had = InterlockedExchange(&g_ajCloudCompat, want);
    if (had == want)
        return;
    if (InterlockedCompareExchange(&g_ajInited, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_ajThreadsRunning, 0, 0) == 0) {
        LogInfo("[CLOUD-BC] AmpJack inactivo/bajo demanda: sin cambios.");
        return;
    }
    if (enabled) {
        // Pausar solo las capas opcionales que pueden chocar con el juego en
        // la nube. HUD/VdSwap, Guía/XUI, XVoiced y MEC se quiescen; el
        // mapeo de mandos, USB/HID, BT y USB Ethernet siguen activos.
        hud_quiesce();
        LogInfo("[CLOUD-BC] hud_quiesce OK.");
        xv_quiesce();
        LogInfo("[CLOUD-BC] xv_quiesce OK.");
        xg_quiesce();
        LogInfo("[CLOUD-BC] xg_quiesce OK.");
    } else {
        hud_resume();
        LogInfo("[CLOUD-BC] hud_resume OK.");
        xv_resume();
        LogInfo("[CLOUD-BC] xv_resume OK.");
        xg_resume();
        LogInfo("[CLOUD-BC] xg_resume OK.");
    }
    LogInfo("[CLOUD] Compatibilidad GodStix 0xFFFF011D: HUD/Guia/voz/MEC %s.",
            enabled ? "pausados" : "reanudados");
}

bool AmpJack_MatchDevice(const unsigned char* ifDesc, const unsigned char* devDesc) {
    // En Modo Seguro no se inicializa AmpJack (tampoco se permite reclamar
    // GIP/MT76). Si esta inicializado, se puede reclamar aunque el hilo worker
    // aun no este corriendo: AddDevice deja el nodo encolado y el worker lo
    // atiende al arrancar. Esto elimina la carrera de arranque en frio.
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0) ||
        !InterlockedCompareExchange(&g_ajClaimAllowed, 0, 0) ||
        InterlockedCompareExchange(&g_ajStopRequested, 0, 0) ||
        !devDesc)
        return false;

    const u16 vid = (u16)(devDesc[8] | (devDesc[9] << 8));
    const u16 pid = (u16)(devDesc[10] | (devDesc[11] << 8));

    if (xa_bridge_match(ifDesc, devDesc)) {
        g_ajPendingVid = vid;
        g_ajPendingPid = pid;
        InterlockedExchange(&g_ajPendingKind, 2);
        return true;
    }
    if (xw_bridge_match(ifDesc, devDesc)) {
        g_ajPendingVid = vid;
        g_ajPendingPid = pid;
        InterlockedExchange(&g_ajPendingKind, 1);
        return true;
    }
    return false;
}

int AmpJack_ConsumePendingMatch(u16 vid, u16 pid) {
    LONG kind = InterlockedCompareExchange(&g_ajPendingKind, 0, 0);
    if (kind == 0)
        return 0;
    if (g_ajPendingVid != vid || g_ajPendingPid != pid)
        return 0;
    return (int)InterlockedExchange(&g_ajPendingKind, 0);
}

bool AmpJack_GetWirelessStatus(AmpJackWirelessStatus& out) {
    memset(&out, 0, sizeof(out));
    out.state = 0;
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0))
        return false;
    out.initialized = 1;

    struct xa_link_status xs;
    memset(&xs, 0, sizeof(xs));
    xa_bridge_get_status(&xs);
    out.xaState = xs.state;
    out.attached = xs.attached ? 1 : 0;
    out.vendorId = xs.vid;
    out.productId = xs.pid;
    out.firmwareSize = xs.firmware_size;
    out.lastError = xs.last_error;
    out.clients = xs.client_count;
    memcpy(out.mac, xs.mac, 6);
    if (xs.firmware[0]) {
        _snprintf(out.firmwareFile, sizeof(out.firmwareFile) - 1, "%s", xs.firmware);
        out.firmwareFile[sizeof(out.firmwareFile) - 1] = '\0';
    }

    // xa_plugin enum: 1 STARTED,2 RESOLVE_FAILED,3 CODE_MISMATCH,4 WAITING,
    // 5 ADDED,6 FIRMWARE,7 REENUMERATING,8 RADIO,9 RUNNING,10 REMOVED,
    // 11 FAILED,12 NO_FIRMWARE,13 RELEASED
    if (xs.state == 12u) {
        out.state = XA_LINK_FW_MISSING;
    } else if (xs.state == 11u) {
        out.state = XA_LINK_FW_ERROR;
    } else if (xs.state == 9u && xs.attached) {
        out.state = XA_LINK_READY;
    } else if (xs.attached || (xs.state >= 5u && xs.state <= 8u)) {
        out.state = XA_LINK_DETECTED;
    } else {
        out.state = XA_LINK_NONE;
    }
    return true;
}

void AmpJack_AddDevice(void* deviceNode, int matchKind) {
    if (matchKind == 2) {
        InterlockedIncrement(&g_ajAttachedCount);
        xa_bridge_add_device(deviceNode);
    } else if (matchKind == 1) {
        InterlockedIncrement(&g_ajAttachedCount);
        xw_bridge_add_device(deviceNode);
    }
}

bool AmpJack_IsDevice(void* deviceNode) {
    return xw_bridge_is_device(deviceNode) || xa_bridge_is_device(deviceNode);
}

void AmpJack_RemoveDevice(void* deviceNode) {
    if (xa_bridge_is_device(deviceNode)) {
        if (InterlockedDecrement(&g_ajAttachedCount) < 0) InterlockedExchange(&g_ajAttachedCount, 0);
        xa_bridge_remove_device(deviceNode);
        return;
    }
    if (xw_bridge_is_device(deviceNode)) {
        if (InterlockedDecrement(&g_ajAttachedCount) < 0) InterlockedExchange(&g_ajAttachedCount, 0);
        xw_bridge_remove_device(deviceNode);
    }
}

extern "C" int aj_pad_of_xinput_ctx(u32 ctx) {
    if (ctx == 0) return -1;
    for (int i = 0; i < kMaxAjPads; ++i) {
        if (g_ajSlots[i].boundCtx == ctx)
            return i;
        u32 uid = 0, sctx = 0;
        if (Xv_GetSlotUidAndCtx(XV_SRC_AMPJACK, (u8)i, &uid, &sctx) && sctx == ctx)
            return i;
    }
    return -1;
}

extern "C" int AmpJack_IsIsochActive(void) {
    if (!InterlockedCompareExchange(&g_ajInited, 0, 0))
        return 0;
    return xw_bridge_audio_active();
}

// Idioma de los textos del panel de auriculares (panel_360.c).
extern "C" int aj_ui_lang(void) {
    return static_cast<int>(Lang_Get());
}

extern "C" int aj_has_any_device(void) {
    if (InterlockedCompareExchange(&g_ajAttachedCount, 0, 0) > 0) {
        return 1;
    }
    for (int i = 0; i < kMaxAjPads; ++i) {
        if (InterlockedCompareExchange(&g_ajSlots[i].allocated, 0, 0) != 0) {
            return 1;
        }
    }
    return 0;
}

bool AmpJack_IsSlotReady(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return false;
    return InterlockedCompareExchange(&g_ajSlots[slot].ready, 0, 0) != 0;
}

u8 AmpJack_GetSlotGuitarSubtype(int slot, bool globalGuitar) {
    if (slot < 0 || slot >= kMaxAjPads) return 0u;
    if (InterlockedCompareExchange(&g_ajSlots[slot].isGuitar, 0, 0) == 0) return 0u;
    GuitarConfig cfg;
    Guitar_Unpack(Config_GetGuitar(), &cfg);
    return static_cast<u8>(Guitar_XinputSubtype(
        &cfg, static_cast<u32>(InterlockedCompareExchange(&g_ajTitleId, 0, 0)), globalGuitar));
}

bool AmpJack_GetSlotPadState(int slot, HidPadState& out) {
    if (slot < 0 || slot >= kMaxAjPads || !AmpJack_IsSlotReady(slot)) {
        memset(&out, 0, sizeof(out));
        return false;
    }
    AjSlotState& st = g_ajSlots[slot];
    PadSnapshot_Read(&st.stateSeq, &st.pad, &out);
    // Al leer y no al recibir: cambia con el juego aunque la guitarra
    // no envie otro reporte.
    if (InterlockedCompareExchange(&st.isGuitar, 0, 0) != 0) {
        GuitarConfig cfg;
        Guitar_Unpack(Config_GetGuitar(), &cfg);
        if (!Guitar_PickupToLt(&cfg, static_cast<u32>(InterlockedCompareExchange(&g_ajTitleId, 0, 0))))
            out.leftTrigger = 0u;
    }
    return out.valid != 0;
}

void AmpJack_SetSlotRumble(int slot, u8 left, u8 right) {
    if (slot < 0 || slot >= kMaxAjPads) return;
    // Scale 0..255 XInput motor speed -> 0..100% GIP rumble level
    u32 l100 = ((u32)left * 100u + 127u) / 255u;
    u32 r100 = ((u32)right * 100u + 127u) / 255u;
    InterlockedExchange(&g_ajSlots[slot].rumbleLeft, (LONG)l100);
    InterlockedExchange(&g_ajSlots[slot].rumbleRight, (LONG)r100);
    InterlockedExchange(&g_ajSlots[slot].rumbleDirty, 1);
}

bool AmpJack_ConsumeSlotGuide(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return false;
    return InterlockedExchange(&g_ajSlots[slot].guideEdge, 0) != 0;
}

void AmpJack_OnPadUnbinding(int slot) {
    if (slot < 0 || slot >= kMaxAjPads) return;
    InterlockedExchange(&g_ajSlots[slot].rumbleLeft, 0);
    InterlockedExchange(&g_ajSlots[slot].rumbleRight, 0);
    InterlockedExchange(&g_ajSlots[slot].rumbleDirty, 1);
    InterlockedExchange(&g_ajSlots[slot].headsetPending, -1);
    KeSetEvent(&g_ajXamEvent, 0, FALSE);
}

bool AmpJack_NeedsMecAudio() {
    if (!InterlockedCompareExchange(&g_ajHooksEnabled, 0, 0) ||
        InterlockedCompareExchange(&g_ajThreadsRunning, 0, 0) == 0)
        return false;
    return xg_needs_mec_audio() != 0;
}

void AmpJack_OnMecFrame6ch(const unsigned int* planar6chBeF32) {
    if (!planar6chBeF32) return;
    xg_feed_mec_frame((const u32*)planar6chBeF32);
}
