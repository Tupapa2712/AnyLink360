// SPDX-License-Identifier: GPL-3.0-or-later
#include "new_device.h"

#include <stdio.h>
#include <string.h>

#include "bt_chipset.h"
#include "usb_filter.h"
#include "usb_hci_core.h"

namespace {

inline u16 Le16(const u8* p) { return static_cast<u16>(p[0] | (static_cast<u16>(p[1]) << 8)); }

void Put(char* out, size_t cap, const char* text) {
    const size_t n = strlen(out);
    if (n + strlen(text) + 1u <= cap) strcpy(out + n, text);
}

} // namespace

bool NewDev_IsUnknownHid(u16 vid, u16 pid, u8 cls, u8 proto) {
    if (cls != 0x03u || proto == 1u || proto == 2u) return false;
    // Los que AnyLink descarta a proposito: Microsoft, Valve y Apple.
    if (vid == 0x045Eu || vid == 0x28DEu || vid == 0x05ACu) return false;
    return !UsbFilter_IsKnownGamepadVid(vid) && !UsbFilter_IsRaphnetWii(vid, pid);
}

bool NewDev_IsUnknownBt(u16 vid, u16 pid) {
    if (vid == 0x33FAu && pid == 0x0012u) return true;      // en la tabla, pendiente de un log
    return !IsKnownBtAdapter(vid, pid) && !HciUsb_IsAllowlistedAdapter(vid, pid) && !BtMediatek_IsUsbId(vid, pid);
}

void NewDev_FormatDevice(NewDevKind kind, const u8* dev, const u8* cfg, u32 len, char* out, size_t cap) {
    static const char* const kEp[4] = { "ctl", "iso", "bulk", "int" };
    static const char* const kEnd[3] = {
        " - sin reclamar: no esta en las tablas", " - HID sin reclamar: si es un mando, prueba hid_generic=1",
        " - Bluetooth por su clase"
    };
    if (cap == 0u) return;
    out[0] = '\0';
    char part[64];
    _snprintf(out, cap - 1u, "%04X:%04X rev=0x%04X clase=0x%02X/0x%02X/0x%02X", Le16(dev + 8), Le16(dev + 10),
              Le16(dev + 12), dev[4], dev[5], dev[6]);
    out[cap - 1u] = '\0';
    const char* const end = kEnd[kind];
    const size_t room = cap > strlen(end) ? cap - strlen(end) : 0u;     // el final cabe siempre
    if (cfg && len >= 9u && cfg[0] >= 9u && cfg[1] == 0x02u) {
        const u32 total = Le16(cfg + 2) < len ? Le16(cfg + 2) : len;
        bool cut = false;
        for (u32 off = cfg[0]; off + 2u <= total && !cut; off += cfg[off]) {
            const u8* d = cfg + off;
            if (d[0] < 2u || off + d[0] > total) break;
            part[0] = '\0';
            if (d[1] == 0x04u && d[0] >= 9u) {
                _snprintf(part, sizeof(part) - 1u, "; interfaz %u.%u 0x%02X/0x%02X/0x%02X", d[2], d[3], d[5], d[6], d[7]);
            } else if (d[1] == 0x05u && d[0] >= 7u) {
                _snprintf(part, sizeof(part) - 1u, " 0x%02X/%s/%u", d[2], kEp[d[3] & 3u], Le16(d + 4) & 0x07FFu);
            }
            part[sizeof(part) - 1u] = '\0';
            cut = strlen(out) + strlen(part) + 5u > room;
            Put(out, room, cut ? " ..." : part);
        }
    }
    Put(out, cap, end);
}

void NewDev_FormatBt(u16 vid, u16 pid, const NewDevBt& bt, char* out, size_t cap) {
    static const char* const kFw[5] = { "sin intentar", "no necesita", "cargado", "falta", "fallo" };
    if (cap == 0u) return;
    _snprintf(out, cap - 1u, "%04X:%04X Bluetooth: chip=%s fabricante=0x%04X version=0x%02X lmp=0x%04X "
              "firmware=%s (%s) resultado=%s", vid, pid, bt.chip && bt.chip[0] ? bt.chip : "desconocido",
              bt.manufacturer, bt.hciVersion, bt.lmpSubversion, bt.firmware && bt.firmware[0] ? bt.firmware : "ninguno",
              kFw[bt.firmwareState < 5u ? bt.firmwareState : 0u], bt.ready ? "listo" : "no arranca");
    out[cap - 1u] = '\0';
}

bool NewDevList_Add(NewDevList& l, u32 key, const char* text, bool replace) {
    int i = 0;
    while (i < l.count && l.key[i] != key) ++i;
    if (i < l.count ? (!replace || strcmp(l.text[i], text) == 0) : l.count >= NEWDEV_MAX) return false;
    l.key[i] = key;
    strncpy(l.text[i], text, NEWDEV_TEXT - 1);
    l.text[i][NEWDEV_TEXT - 1] = '\0';
    if (i == l.count) ++l.count;
    return true;
}

// ---------------------------------------------------------------------------
#ifdef _XBOX

#include <xtl.h>
#include "logger.h"
#include "wifi/usb_combo_owner.h"

namespace {

enum { FREE = 0, FILLING, READY, DONE };
struct Slot {
    volatile LONG state;
    volatile LONG key;
    u8  kind;
    u8  dev[18];
    u32 len;
    u8  cfg[256];
};
Slot g_slots[NEWDEV_MAX];           // no se reutilizan: uno por dispositivo y arranque

struct BtResult { u16 vid, pid; NewDevBt bt; char chip[24], firmware[64]; };
BtResult g_bt;
volatile LONG g_btState = FREE;
volatile LONG g_btTold[2] = { 0, 0 };   // VID:PID ya contado, que fallo y que arranco

NewDevList g_list;                  // la escribe el hilo principal
CRITICAL_SECTION g_lock;            // y la lee la IPC
volatile LONG g_lockReady = 0;

void Publish(u32 key, const char* text, bool replace) {
    if (InterlockedCompareExchange(&g_lockReady, 0, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        InterlockedExchange(&g_lockReady, 1);
    }
    EnterCriticalSection(&g_lock);
    const bool added = NewDevList_Add(g_list, key, text, replace);
    LeaveCriticalSection(&g_lock);
    if (added) LogInfo("[DIAG-NEWDEV] %s", text);
}

} // namespace

void NewDev_NoteMatch(NewDevKind kind, const u8* ifDesc, const u8* devDesc) {
    if (!ifDesc || !devDesc) return;
    const LONG key = static_cast<LONG>((static_cast<u32>(Le16(devDesc + 8)) << 16) | Le16(devDesc + 10));
    __try {
        for (int i = 0; i < NEWDEV_MAX; ++i) {
            Slot& s = g_slots[i];
            if (InterlockedCompareExchange(&s.state, FILLING, FREE) != FREE) {
                if (InterlockedCompareExchange(&s.key, 0, 0) == key) return;
                continue;
            }
            InterlockedExchange(&s.key, key);
            s.kind = static_cast<u8>(kind);
            memcpy(s.dev, devDesc, sizeof(s.dev));
            u32 len = 0u;
            const u8* cfg = UsbCombo_ConfigOf(ifDesc, &len);
            s.len = !cfg ? 0u : len < sizeof(s.cfg) ? len : static_cast<u32>(sizeof(s.cfg));
            if (s.len != 0u) memcpy(s.cfg, cfg, s.len);
            __lwsync();
            InterlockedExchange(&s.state, READY);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void NewDev_NoteBtResult(u16 vid, u16 pid, const NewDevBt& bt) {
    if (vid == 0u || !NewDev_IsUnknownBt(vid, pid)) return;
    const LONG key = static_cast<LONG>((static_cast<u32>(vid) << 16) | pid);
    // Cada reintento repite la conversacion: solo cuenta el primero de cada resultado.
    if (InterlockedCompareExchange(&g_btTold[bt.ready ? 1 : 0], key, 0) != 0) return;
    if (InterlockedCompareExchange(&g_btState, FILLING, FREE) != FREE) return;
    g_bt.vid = vid;
    g_bt.pid = pid;
    g_bt.bt = bt;
    _snprintf(g_bt.chip, sizeof(g_bt.chip) - 1u, "%s", bt.chip ? bt.chip : "");
    _snprintf(g_bt.firmware, sizeof(g_bt.firmware) - 1u, "%s", bt.firmware ? bt.firmware : "");
    g_bt.bt.chip = g_bt.chip;
    g_bt.bt.firmware = g_bt.firmware;
    __lwsync();
    InterlockedExchange(&g_btState, READY);
}

void NewDev_TickPassive() {
    char text[NEWDEV_TEXT];
    for (int i = 0; i < NEWDEV_MAX; ++i) {
        Slot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.state, DONE, READY) != READY) continue;
        __lwsync();
        NewDev_FormatDevice(static_cast<NewDevKind>(s.kind), s.dev, s.cfg, s.len, text, sizeof(text));
        Publish(static_cast<u32>(s.key), text, false);
    }
    if (InterlockedCompareExchange(&g_btState, READY, READY) == READY) {
        __lwsync();
        NewDev_FormatBt(g_bt.vid, g_bt.pid, g_bt.bt, text, sizeof(text));
        // Con el bit alto: es otra linea que la de sus descriptores.
        Publish(((static_cast<u32>(g_bt.vid) << 16) | g_bt.pid) ^ 0x80000000u, text, true);
        InterlockedExchange(&g_btState, FREE);
    }
}

int NewDev_Get(int index, char* out, size_t cap) {
    if (out && cap) out[0] = '\0';
    if (InterlockedCompareExchange(&g_lockReady, 0, 0) == 0) return 0;
    EnterCriticalSection(&g_lock);
    const int n = g_list.count;
    if (out && cap && index >= 0 && index < n) {
        strncpy(out, g_list.text[index], cap - 1u);
        out[cap - 1u] = '\0';
    }
    LeaveCriticalSection(&g_lock);
    return n;
}

#endif // _XBOX
