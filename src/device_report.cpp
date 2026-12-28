// SPDX-License-Identifier: GPL-3.0-or-later
// Informe de dispositivo (6.0 fase 3). Ver device_report.h.

#include "device_report.h"
#include "anylink_time.h"
#include "once_buffer.h"
#include "sys_mem.h"

#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#include <stdio.h>
#include "anylink_ipc.h"
#include "ble_hogp.h"
#include "bt_hid.h"
#include "build_id.h"
#include "logger.h"
#include "usb_bt_driver.h"
#include "usb_hid.h"
#include "xbox_hooks.h"
#else
#include <windows.h>
#endif

// ---------------------------------------------------------------------------
// Captura de reportes: un solo productor (el dispositivo elegido).
// ---------------------------------------------------------------------------
static volatile LONG g_capArmed = 0;   // (origen << 8) | (slot + 1); 0 = sin captura
// Se pide con el primer informe y no se devuelve: la entrada puede estar escribiendo en ella.
static DevReportCapture* g_cap = NULL;

void DevReport_CaptureInput(int source, int slot, const u8* data, u16 len) {
    if (g_capArmed != static_cast<LONG>((source << 8) | (slot + 1))) return;
    DevReportCapture* const cap = g_cap;
    if (!cap) return;
    const int index = static_cast<int>(cap->count);
    if (DevReport_CaptureAt(*cap, index, static_cast<uint32_t>(AnyLink_NowMs()), data, len)) {
        InterlockedExchange(&cap->count, static_cast<LONG>(index + 1));
    }
}

#ifdef _XBOX

// ---------------------------------------------------------------------------
// Interfaces vistas en MatchDevice (DPC): solo memoria.
// ---------------------------------------------------------------------------
static const int kSeenDevices = 16;
static const int kSeenIfaces = 8;
static const int kSeenBytes = 64;

struct SeenIface {
    u8 len;
    u8 data[kSeenBytes];
};
struct SeenDevice {
    u16 vid;
    u16 pid;
    u8  dev[18];
    volatile LONG ifCount;
    SeenIface ifs[kSeenIfaces];
};
// SeenDevice[kSeenDevices]. Se pide antes de registrar el driver USBD y la escribe
// MatchDevice (DPC). Sin memoria no se apunta nada: el informe sale sin esa parte.
static OnceBuffer g_seenMem = NULL;
static volatile LONG g_seenCount = 0;

void DevReport_NoteMatch(const u8* ifDesc, const u8* devDesc) {
    __try {
        if (!ifDesc || !devDesc || ifDesc[0] < 9u || ifDesc[1] != 0x04u || devDesc[0] < 18u) return;
        const u16 vid = static_cast<u16>(devDesc[8] | (devDesc[9] << 8));
        const u16 pid = static_cast<u16>(devDesc[10] | (devDesc[11] << 8));
        SeenDevice* const table = static_cast<SeenDevice*>(OnceBuffer_Get(g_seenMem));
        if (!table) return;
        const LONG count = g_seenCount;
        SeenDevice* d = NULL;
        for (LONG i = 0; i < count; ++i) {
            if (table[i].vid == vid && table[i].pid == pid) { d = &table[i]; break; }
        }
        if (!d) {
            if (count >= kSeenDevices) return;
            d = &table[count];
            d->vid = vid;
            d->pid = pid;
            memcpy(d->dev, devDesc, sizeof(d->dev));
            d->ifCount = 0;
            InterlockedExchange(&g_seenCount, count + 1);
        }
        const LONG n = d->ifCount;
        for (LONG i = 0; i < n; ++i) {
            // Misma interfaz y alternativa ya apuntada.
            if (d->ifs[i].data[2] == ifDesc[2] && d->ifs[i].data[3] == ifDesc[3]) return;
        }
        if (n >= kSeenIfaces) return;
        SeenIface& s = d->ifs[n];
        // La interfaz y los descriptores HID/endpoint que la siguen en el
        // descriptor de configuracion que USBD tiene en memoria.
        u32 used = 9u;
        memcpy(s.data, ifDesc, 9u);
        while (used + 2u <= static_cast<u32>(kSeenBytes)) {
            const u8* next = ifDesc + used;
            if (!IsMemoryAddressValid(next) || !IsMemoryAddressValid(next + 1)) break;
            const u8 bLen = next[0];
            const u8 bType = next[1];
            if (bLen < 2u || used + bLen > static_cast<u32>(kSeenBytes) ||
                (bType != 0x21u && bType != 0x05u && bType != 0x24u && bType != 0x25u) ||
                !IsMemoryAddressValid(next + bLen - 1)) break;
            memcpy(s.data + used, next, bLen);
            used += bLen;
        }
        s.len = static_cast<u8>(used);
        InterlockedExchange(&d->ifCount, n + 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// ---------------------------------------------------------------------------
// Lista de dispositivos y sesion.
// ---------------------------------------------------------------------------
static const int kListMax = 32;

struct ListEntry {
    u8   source;    // DevReportSource
    u8   slot;
    u8   claimed;
    u16  vid;
    u16  pid;
    char name[48];
    char mac[18];   // solo en memoria; en el informe se enmascara
};

static volatile LONG g_lock = 0;
struct ReportLock {
    ReportLock() { while (InterlockedCompareExchange(&g_lock, 1, 0) != 0) Sleep(1); }
    ~ReportLock() { InterlockedExchange(&g_lock, 0); }
};

static ListEntry g_list[kListMax];
static int g_listCount = 0;

static DevReportPort g_ports[kDevReportMaxPorts];
static int g_portCount = -1;              // -1 = aun sin barrido
static bool g_appendPorts = false;        // anadir a la lista al terminar el barrido
static volatile LONG g_scanWanted = 0;
static u16 g_probeVid = 0;
static u16 g_probePid = 0;

enum { REPORT_IDLE = 0, REPORT_CAPTURING = 1, REPORT_WRITING = 2, REPORT_DONE = 3, REPORT_ERROR = 4 };
static volatile LONG g_state = REPORT_IDLE;
static volatile LONG g_descDone = 0;
static ListEntry g_target;
static OnceBuffer g_descMem = NULL;     // DevReportUsbDesc, con el primer informe
static DWORD g_startMs = 0;
static char g_dir[260] = "";
static char g_fileName[48] = "";

__declspec(align(128)) static u8 g_dma[kDevReportMaxConfig];

void DevReport_SetDir(const char* appsDir) {
    if (!appsDir || appsDir[0] == '\0') return;
    _snprintf(g_dir, sizeof(g_dir) - 1u, "%s", appsDir);
    g_dir[sizeof(g_dir) - 1u] = '\0';
}

bool DevReport_Prepare() {
    return OnceBuffer_Ensure(g_seenMem, sizeof(SeenDevice) * kSeenDevices) != NULL;
}

int DevReport_TakeMemory(void** out) {
    InterlockedExchange(&g_capArmed, 0);
    InterlockedExchange(&g_state, REPORT_IDLE);
    out[0] = OnceBuffer_Take(g_seenMem);
    out[1] = OnceBuffer_Take(g_descMem);
    out[2] = g_cap;
    g_cap = NULL;
    ONCE_BUFFER_SYNC();
    return 3;
}

// --- Lectura de descriptores (hilo HID o BT) -------------------------------
static bool ReadString(DevReportReadFn read, void* ctx, u8 index, char* out, size_t cap) {
    out[0] = '\0';
    if (index == 0u) return false;
    u16 got = 0u;
    if (!read(ctx, 0x80u, static_cast<u16>(0x0300u | index), 0x0409u, g_dma, 255u, &got) ||
        got < 2u || g_dma[1] != 0x03u) {
        return false;
    }
    const u16 end = (g_dma[0] < got) ? g_dma[0] : got;
    char raw[128];
    size_t j = 0u;
    for (u16 i = 2u; i + 1u < end && j + 1u < sizeof(raw); i += 2u) {
        raw[j++] = (g_dma[i + 1u] == 0u) ? static_cast<char>(g_dma[i]) : '?';
    }
    raw[j] = '\0';
    DevReport_Sanitize(raw, out, cap);
    return true;
}

void DevReport_ReadUsbDescriptors(DevReportReadFn read, void* ctx) {
    u16 got = 0u;
    DevReportUsbDesc* const mem = static_cast<DevReportUsbDesc*>(OnceBuffer_Get(g_descMem));
    if (!mem) return;
    DevReportUsbDesc& desc = *mem;
    memset(&desc, 0, sizeof(desc));
    if (read(ctx, 0x80u, 0x0100u, 0u, g_dma, 18u, &got) && got >= 18u) {
        memcpy(desc.dev, g_dma, 18u);
        desc.devValid = 1u;
    }
    if (read(ctx, 0x80u, 0x0200u, 0u, g_dma, 9u, &got) && got >= 9u && g_dma[1] == 0x02u) {
        u16 total = static_cast<u16>(g_dma[2] | (g_dma[3] << 8));
        if (total > kDevReportMaxConfig) total = kDevReportMaxConfig;
        if (total >= 9u && read(ctx, 0x80u, 0x0200u, 0u, g_dma, total, &got) && got >= 9u) {
            desc.configLen = (got < total) ? got : total;
            memcpy(desc.config, g_dma, desc.configLen);
        }
    }
    if (desc.devValid) {
        // La cadena del numero de serie no se lee: en algunos mandos es la
        // direccion Bluetooth.
        desc.hasSerial = (desc.dev[16] != 0u) ? 1u : 0u;
        ReadString(read, ctx, desc.dev[14], desc.manufacturer, sizeof(desc.manufacturer));
        ReadString(read, ctx, desc.dev[15], desc.product, sizeof(desc.product));
    }
    size_t cursor = 0u;
    u8 ifNum = 0u;
    u16 reportLen = 0u;
    while (desc.hidCount < kDevReportMaxHidIf &&
           DevReport_NextHidInterface(desc.config, desc.configLen, cursor, ifNum, reportLen)) {
        u16 want = reportLen;
        if (want == 0u || want > kDevReportMaxHidDesc) want = kDevReportMaxHidDesc;
        if (read(ctx, 0x81u, 0x2200u, ifNum, g_dma, want, &got) && got > 0u) {
            const int i = desc.hidCount++;
            desc.hidIf[i] = ifNum;
            desc.hidLen[i] = (got < want) ? got : want;
            memcpy(desc.hid[i], g_dma, desc.hidLen[i]);
        }
    }
}

void DevReport_DescriptorsDone() {
    InterlockedExchange(&g_descDone, 1);
}

// --- Barrido de puertos (hilo BT) ------------------------------------------
bool DevReport_WantsPortScan(u16& outProbeVid, u16& outProbePid) {
    if (g_scanWanted == 0) return false;
    ReportLock lock;
    outProbeVid = g_probeVid;
    outProbePid = g_probePid;
    return true;
}

static bool ListHasVidPid(u16 vid, u16 pid) {
    for (int i = 0; i < g_listCount; ++i) {
        if (g_list[i].vid == vid && g_list[i].pid == pid) return true;
    }
    return false;
}

static void AddEntry(u8 source, u8 slot, u8 claimed, u16 vid, u16 pid,
                     const char* name, const char* mac) {
    if (g_listCount >= kListMax) return;
    ListEntry& e = g_list[g_listCount++];
    memset(&e, 0, sizeof(e));
    e.source = source;
    e.slot = slot;
    e.claimed = claimed;
    e.vid = vid;
    e.pid = pid;
    DevReport_Sanitize(name, e.name, sizeof(e.name));
    if (mac) _snprintf(e.mac, sizeof(e.mac) - 1u, "%s", mac);
}

static const char* OwnerName(u8 owner) {
    switch (owner) {
        case DEVREP_OWNER_HID:     return "AnyLink HID";
        case DEVREP_OWNER_BT:      return "AnyLink adaptador Bluetooth";
        case DEVREP_OWNER_AUDIO:   return "AnyLink audio USB";
        case DEVREP_OWNER_ETH:     return "AnyLink Ethernet";
        case DEVREP_OWNER_AMPJACK: return "AnyLink AmpJack";
        case DEVREP_OWNER_FOREIGN: return "driver ajeno o de la consola";
        case DEVREP_OWNER_NONE:    return "sin reclamar";
        case DEVREP_OWNER_HUB:     return "hub";
        default:                   return "vacio";
    }
}

static void AppendPortEntries() {
    for (int i = 0; i < g_portCount; ++i) {
        const DevReportPort& p = g_ports[i];
        if (p.owner == DEVREP_OWNER_EMPTY || p.owner == DEVREP_OWNER_HUB) continue;
        if ((p.vid == 0u && p.pid == 0u) || ListHasVidPid(p.vid, p.pid)) continue;
        char name[48];
        _snprintf(name, sizeof(name) - 1u, "USB c%u p%u (%s)", static_cast<unsigned>(p.ctrl),
                  static_cast<unsigned>(p.port), OwnerName(p.owner));
        name[sizeof(name) - 1u] = '\0';
        AddEntry(DEVREP_SRC_PORT, 0u, 0u, p.vid, p.pid, name, NULL);
    }
}

void DevReport_PortScanDone(const DevReportPort* ports, int count) {
    ReportLock lock;
    if (count > kDevReportMaxPorts) count = kDevReportMaxPorts;
    memcpy(g_ports, ports, sizeof(DevReportPort) * static_cast<size_t>(count));
    g_portCount = count;
    if (g_appendPorts) {
        g_appendPorts = false;
        AppendPortEntries();
    }
    InterlockedExchange(&g_scanWanted, 0);
}

static void RefreshList() {
    g_listCount = 0;
    for (u32 i = 0; i < static_cast<u32>(HID_USB_MAX_SLOTS); ++i) {
        HidUsbStatus st;
        if (HidUsb_GetSlotStatus(i, st) && st.attached) {
            AddEntry(DEVREP_SRC_USB, static_cast<u8>(i), 1u, st.vid, st.pid, st.name, NULL);
        }
    }
    for (u32 i = 0; i < static_cast<u32>(BT_HID_MAX_SLOTS); ++i) {
        HidUsbStatus st;
        char mac[18];
        if (BtHid_GetSlotStatus(i, st) && st.attached && BtHid_GetSlotMac(i, mac)) {
            AddEntry(DEVREP_SRC_BT, static_cast<u8>(i), 1u, st.vid, st.pid, st.name, mac);
        }
    }
    {
        char mac[18];
        char name[64];
        if (BleHogp_GetConnectedMac(mac) && BleHogp_GetDisplayName(name)) {
            AddEntry(DEVREP_SRC_BLE, 0u, 1u, 0u, 0u, name, mac);
        }
    }
    const SeenDevice* const table = static_cast<const SeenDevice*>(OnceBuffer_Get(g_seenMem));
    const LONG seen = table ? g_seenCount : 0;
    for (LONG i = 0; i < seen; ++i) {
        if (ListHasVidPid(table[i].vid, table[i].pid)) continue;
        AddEntry(DEVREP_SRC_PORT, 0u, 0u, table[i].vid, table[i].pid, "USB (MatchDevice)", NULL);
    }
    g_appendPorts = true;
    g_probeVid = 0u;
    g_probePid = 0u;
    InterlockedExchange(&g_scanWanted, 1);
}

static bool StartReport(const ListEntry& entry) {
    if (g_state == REPORT_CAPTURING || g_state == REPORT_WRITING || g_dir[0] == '\0') return false;
    if (!g_cap) g_cap = static_cast<DevReportCapture*>(SysMem_Alloc(sizeof(DevReportCapture)));
    DevReportUsbDesc* const desc = static_cast<DevReportUsbDesc*>(OnceBuffer_Ensure(g_descMem, sizeof(DevReportUsbDesc)));
    if (!g_cap || !desc) {
        LogError("[DIAG-REPORT] Sin memoria para el informe (%u KB).",
                 static_cast<unsigned>((sizeof(DevReportCapture) + sizeof(DevReportUsbDesc)) / 1024u + 1u));
        return false;
    }
    g_target = entry;
    memset(desc, 0, sizeof(*desc));
    InterlockedExchange(&g_descDone, 0);
    InterlockedExchange(&g_capArmed, 0);
    memset(g_cap, 0, sizeof(*g_cap));
    DevReport_FileName(entry.vid, entry.pid, g_fileName, sizeof(g_fileName));
    g_portCount = -1;
    g_probeVid = 0u;
    g_probePid = 0u;
    if (entry.source == DEVREP_SRC_USB) {
        HidUsb_RequestDescriptors(entry.slot);
    } else if (entry.source == DEVREP_SRC_PORT) {
        g_probeVid = entry.vid;
        g_probePid = entry.pid;
    } else {
        InterlockedExchange(&g_descDone, 1); // Bluetooth: no hay descriptores USB
    }
    InterlockedExchange(&g_scanWanted, 1);
    if (entry.source != DEVREP_SRC_PORT) {
        __lwsync();
        InterlockedExchange(&g_capArmed, static_cast<LONG>((entry.source << 8) | (entry.slot + 1)));
    }
    g_startMs = AnyLink_NowMs();
    InterlockedExchange(&g_state, REPORT_CAPTURING);
    LogInfo("[DIAG-REPORT] captura iniciada para %04X:%04X (origen=%u).",
            static_cast<unsigned>(entry.vid), static_cast<unsigned>(entry.pid),
            static_cast<unsigned>(entry.source));
    return true;
}

unsigned long DevReport_Ipc(unsigned long op, unsigned long arg, AnyLinkDevReportInfo* out) {
    if (!out) return 0u;
    ReportLock lock;
    unsigned long ok = 1u;
    unsigned long index = arg;
    if (op == ANYLINK_DEVREP_REFRESH) {
        RefreshList();
        index = 0u;
    } else if (op == ANYLINK_DEVREP_START) {
        ok = (arg < static_cast<unsigned long>(g_listCount) && StartReport(g_list[arg])) ? 1u : 0u;
    } else if (op != ANYLINK_DEVREP_QUERY) {
        return 0u;
    }
    memset(out, 0, sizeof(*out));
    out->magic = ANYLINK_IPC_MAGIC;
    out->version = ANYLINK_IPC_VERSION;
    out->structSize = sizeof(*out);
    out->state = static_cast<unsigned int>(g_state);
    out->count = static_cast<unsigned int>(g_listCount);
    out->captured = g_cap ? static_cast<unsigned int>(g_cap->count) : 0u;
    _snprintf(out->fileName, sizeof(out->fileName) - 1u, "%s", g_fileName);
    if (index < static_cast<unsigned long>(g_listCount)) {
        const ListEntry& e = g_list[index];
        out->vid = e.vid;
        out->pid = e.pid;
        out->transport = (e.source == DEVREP_SRC_BT) ? 2u : ((e.source == DEVREP_SRC_BLE) ? 3u : 1u);
        out->claimed = e.claimed;
        _snprintf(out->name, sizeof(out->name) - 1u, "%s", e.name);
    }
    return ok;
}

// --- Escritura (hilo principal) --------------------------------------------
static bool FileSink(void* ctx, const char* text, size_t len) {
    return fwrite(text, 1u, len, static_cast<FILE*>(ctx)) == len;
}

static void WriteDescriptors(DevReportWriter& w) {
    const DevReportUsbDesc* const mem = static_cast<const DevReportUsbDesc*>(OnceBuffer_Get(g_descMem));
    if (!mem) return;
    const DevReportUsbDesc& desc = *mem;
    if (desc.devValid) {
        DevReport_Line(w, "");
        DevReport_Line(w, "[Descriptor de dispositivo]");
        DevReport_Hex(w, desc.dev, sizeof(desc.dev));
        DevReport_Line(w, "fabricante: %s", desc.manufacturer);
        DevReport_Line(w, "producto: %s", desc.product);
        DevReport_Line(w, "numero de serie: %s",
                       desc.hasSerial ? "(omitido por privacidad)" : "(no declara)");
    }
    if (desc.configLen) {
        DevReport_Line(w, "");
        DevReport_Line(w, "[Descriptor de configuracion, %u bytes]",
                       static_cast<unsigned>(desc.configLen));
        DevReport_Interfaces(w, desc.config, desc.configLen);
        DevReport_Hex(w, desc.config, desc.configLen);
    }
    for (int i = 0; i < desc.hidCount; ++i) {
        DevReport_Line(w, "");
        DevReport_Line(w, "[Descriptor HID de reportes, interfaz %u, %u bytes]",
                       static_cast<unsigned>(desc.hidIf[i]), static_cast<unsigned>(desc.hidLen[i]));
        DevReport_Hex(w, desc.hid[i], desc.hidLen[i]);
    }
    if (!desc.devValid && !desc.configLen &&
        (g_target.source == DEVREP_SRC_USB || g_target.source == DEVREP_SRC_PORT)) {
        DevReport_Line(w, "");
        DevReport_Line(w, "Descriptores USB no leidos (dispositivo de otro driver, desconectado o sin respuesta).");
    }
}

static void WriteReport(DevReportWriter& w) {
    static const char* const kVariant[4] = { "?", "RGH/JTAG", "XeUnshackle", "PeerPressure" };
    const unsigned long variant = AnyLink360_GetBuildVariant();
    DevReport_Line(w, "AnyLink 360 - informe de dispositivo");
    DevReport_Line(w, "build=%s variante=%s kernel=%u usbd=%s", ANYLINK_BUILD_ID,
                   kVariant[variant < 4u ? variant : 0u],
                   static_cast<unsigned>(UsbBt_KernelBuild()),
                   UsbdDpc_IsSerialized() ? "dpc" : (UsbdDpc_IsQueued() ? "dpc sin firma" : "directo"));
    DevReport_Line(w, "VID:PID %04X:%04X  nombre: %s", static_cast<unsigned>(g_target.vid),
                   static_cast<unsigned>(g_target.pid), g_target.name);
    DevReport_Line(w, "origen: %s  reclamado por AnyLink: %s",
                   g_target.source == DEVREP_SRC_BT ? "Bluetooth" :
                   (g_target.source == DEVREP_SRC_BLE ? "Bluetooth LE" : "USB"),
                   g_target.claimed ? "si" : "no");
    if (g_target.mac[0] != '\0') {
        char masked[18];
        DevReport_MaskAddress(g_target.mac, masked, sizeof(masked));
        DevReport_Line(w, "direccion Bluetooth: %s", masked);
    }

    DevReport_Line(w, "");
    DevReport_Line(w, "[Puertos USB]");
    if (g_portCount < 0) {
        DevReport_Line(w, "lista de puertos no disponible");
    }
    for (int i = 0; i < g_portCount; ++i) {
        const DevReportPort& p = g_ports[i];
        if (p.owner == DEVREP_OWNER_EMPTY) {
            DevReport_Line(w, "c=%u p=%u d=%u vacio", static_cast<unsigned>(p.ctrl),
                           static_cast<unsigned>(p.port), static_cast<unsigned>(p.depth));
        } else {
            DevReport_Line(w, "c=%u p=%u d=%u %04X:%04X clase %02X %s%s",
                           static_cast<unsigned>(p.ctrl), static_cast<unsigned>(p.port),
                           static_cast<unsigned>(p.depth), static_cast<unsigned>(p.vid),
                           static_cast<unsigned>(p.pid), static_cast<unsigned>(p.devClass),
                           OwnerName(p.owner), p.fromCache ? " (descriptor en cache)" : "");
        }
    }

    WriteDescriptors(w);

    const SeenDevice* const table = static_cast<const SeenDevice*>(OnceBuffer_Get(g_seenMem));
    const LONG seen = table ? g_seenCount : 0;
    for (LONG i = 0; i < seen; ++i) {
        const SeenDevice& d = table[i];
        if (d.vid != g_target.vid || d.pid != g_target.pid) continue;
        DevReport_Line(w, "");
        DevReport_Line(w, "[Interfaces vistas en MatchDevice]");
        DevReport_Hex(w, d.dev, sizeof(d.dev));
        for (LONG k = 0; k < d.ifCount; ++k) {
            DevReport_Interfaces(w, d.ifs[k].data, d.ifs[k].len);
            DevReport_Hex(w, d.ifs[k].data, d.ifs[k].len);
        }
    }

    DevReport_Line(w, "");
    const int captured = static_cast<int>(g_cap->count);
    DevReport_Line(w, "[Reportes de entrada: %d]", captured);
    if (g_target.source == DEVREP_SRC_PORT) {
        DevReport_Line(w, "sin reportes: AnyLink no lee la entrada de un dispositivo que no reclama.");
    }
    for (int i = 0; i < captured; ++i) {
        const DevReportSample& s = g_cap->s[i];
        DevReport_Line(w, "#%02d t=%lu ms len=%u", i,
                       static_cast<unsigned long>(s.ms - g_startMs), static_cast<unsigned>(s.len));
        DevReport_Hex(w, s.data, s.len < kDevReportReportBytes ? s.len : kDevReportReportBytes);
    }
}

void DevReport_Tick() {
    if (g_state != REPORT_CAPTURING) return;
    const DWORD elapsed = AnyLink_NowMs() - g_startMs;
    const bool descReady = (g_descDone != 0 && g_scanWanted == 0) || elapsed >= 8000u;
    const bool capReady = g_target.source == DEVREP_SRC_PORT ||
                          g_cap->count >= kDevReportMaxReports || elapsed >= 10000u;
    if (!descReady || !capReady) return;
    InterlockedExchange(&g_capArmed, 0);
    InterlockedExchange(&g_state, REPORT_WRITING);

    char path[320];
    _snprintf(path, sizeof(path) - 1u, "%s\\%s", g_dir, g_fileName);
    path[sizeof(path) - 1u] = '\0';
    bool ok = false;
    FILE* f = fopen(path, "wb");
    if (f) {
        DevReportWriter w;
        DevReport_WriterInit(w, FileSink, f);
        {
            ReportLock lock;
            WriteReport(w);
        }
        ok = !w.failed;
        if (fclose(f) != 0) ok = false;
    }
    if (ok) {
        LogInfo("[DIAG-REPORT] guardado %s (reportes=%ld).", g_fileName,
                static_cast<long>(g_cap->count));
    } else {
        LogError("[DIAG-REPORT] no se pudo escribir %s.", g_fileName);
    }
    InterlockedExchange(&g_state, ok ? REPORT_DONE : REPORT_ERROR);
}

#else

// En host no hay USB ni archivo: solo la captura en memoria.
void DevReport_NoteMatch(const u8*, const u8*) {}
void DevReport_ReadUsbDescriptors(DevReportReadFn, void*) {}
void DevReport_DescriptorsDone() {}
bool DevReport_WantsPortScan(u16&, u16&) { return false; }
void DevReport_PortScanDone(const DevReportPort*, int) {}
void DevReport_SetDir(const char*) {}
bool DevReport_Prepare() { return true; }
int DevReport_TakeMemory(void**) { return 0; }
void DevReport_Tick() {}
unsigned long DevReport_Ipc(unsigned long, unsigned long, AnyLinkDevReportInfo*) { return 0u; }

#endif
