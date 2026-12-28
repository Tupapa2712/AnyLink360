// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_combo_owner.h"
#include "../usb_hci_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static u16 ComboLe16(const u8* p) {
    return static_cast<u16>(p[0] | (static_cast<u32>(p[1]) << 8));
}

bool UsbCombo_IsWifiRelated(u16 vid, u16 pid) {
    if (Wifi_FindDevice(vid, pid)) return true;
    WifiMatch m;
    return Wifi_Match(vid, pid, 0xFFu, &m);
}

#if ANYLINK_WIFI_AIC
bool UsbCombo_IsRunningAic(u16 vid, u16 pid, u8 cls, u8 sub, u8 proto) {
    if (vid != 0x368Bu || pid != 0x8D81u) return false;
    return cls == 0xFFu || (cls == 0xE0u && sub == 0x01u && proto == 0x01u);
}
#endif

// HCI en interfaz de fabricante: solo se considera en AICSemi y si hay otra
// interfaz FF con bulk en los dos sentidos para el Wi-Fi. Es una suposicion por
// los endpoints (interrupcion de entrada + bulk), sin ninguna fuente publica
// que la confirme; por eso solo se anota y nadie la abre.
static void MarkVendorHci(UsbComboInfo* info) {
    int hci = -1;
    int data = 0;
    for (int i = 0; i < info->ifCount; ++i) {
        const UsbComboInterface& f = info->ifs[i];
        if (f.cls != 0xFFu || f.bulkIn == 0u || f.bulkOut == 0u) continue;
        ++data;
        if (f.intrIn != 0u && hci < 0) hci = i;
    }
    if (hci < 0 || data < 2) return;
    info->ifs[hci].role = USB_ROLE_HCI_VENDOR;
    info->hciVendorIf = info->ifs[hci].number;
}

bool UsbCombo_Classify(u16 vid, u16 pid, const u8* cfg, u32 len, UsbComboInfo* out) {
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    out->vid = vid;
    out->pid = pid;
    out->hciIf = 0xFFu;
    out->hciVendorIf = 0xFFu;
    out->wifiIf = 0xFFu;
    if (!cfg || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) return false;
    u32 total = ComboLe16(cfg + 2);
    if (total > len) {
        out->truncated = true;
        total = len;
    }

    int cur = -1;
    bool alt0 = false;
    u32 off = cfg[0];
    while (off + 2u <= total) {
        const u8* d = cfg + off;
        if (d[0] < 2u || off + d[0] > total) break;
        if (d[1] == 0x04u && d[0] >= 9u) {
            alt0 = false;
            cur = -1;
            for (int i = 0; i < out->ifCount; ++i) {
                if (out->ifs[i].number == d[2]) cur = i;
            }
            if (cur < 0 && out->ifCount < USB_COMBO_MAX_IFS) {
                cur = out->ifCount++;
                UsbComboInterface& f = out->ifs[cur];
                f.number = d[2];
                f.cls = d[5];
                f.sub = d[6];
                f.proto = d[7];
                alt0 = true;
            }
            if (cur >= 0) ++out->ifs[cur].altCount;
        } else if (d[1] == 0x05u && d[0] >= 7u && cur >= 0 && alt0) {
            UsbComboInterface& f = out->ifs[cur];
            const u8 type = static_cast<u8>(d[3] & 0x03u);
            const bool in = (d[2] & 0x80u) != 0u;
            if (type == 0x03u && in) ++f.intrIn;
            else if (type == 0x02u && in) ++f.bulkIn;
            else if (type == 0x02u) ++f.bulkOut;
        }
        off += d[0];
    }
    if (out->ifCount == 0u) return false;

    // La misma eleccion que hace el driver Bluetooth al acoplarse.
    HciUsbIfInfo hci;
    const u16 hciLen = static_cast<u16>(total);
    if (HciUsb_ParseConfigDescriptor(cfg, hciLen, vid, pid, 0xFFu, 0xFFu, &hci)) {
        out->hciIf = hci.interfaceNumber;
    }

    const WifiDevice* known = Wifi_FindDevice(vid, pid);
    const bool storageMode = known && (known->flags & WIFI_F_STORAGE) != 0;
    int i;
    for (i = 0; i < out->ifCount; ++i) {
        UsbComboInterface& f = out->ifs[i];
        if (f.number == out->hciIf) f.role = USB_ROLE_HCI;
        else if (f.cls == 0xE0u && f.sub == 0x01u && f.proto == 0x01u) f.role = USB_ROLE_HCI_AUX;
        else if (f.cls == 0x08u) f.role = USB_ROLE_STORAGE;
    }
    WifiMatch m;
#if ANYLINK_WIFI_AIC
    // 368B:8D81 en marcha: mismas interfaces que A69C:8D81. La tabla lo tiene
    // como almacenamiento, asi que se consulta con la otra identidad.
    if (vid == 0x368Bu && pid == 0x8D81u && out->hciIf != 0xFFu) vid = 0xA69Cu;
#endif
    const bool aic = Wifi_Match(vid, pid, 0xFFu, &m) && m.family == WIFI_FAM_AIC;
    if (aic && out->hciIf == 0xFFu) MarkVendorHci(out);

    // Un dongle Bluetooth conocido con una interfaz FF de mas no es Wi-Fi.
    const bool maybeWifi = known != NULL || !HciUsb_IsAllowlistedAdapter(vid, pid);
    for (i = 0; maybeWifi && i < out->ifCount && out->wifiIf == 0xFFu; ++i) {
        UsbComboInterface& f = out->ifs[i];
        if (f.role != USB_ROLE_OTHER || f.bulkIn == 0u || f.bulkOut == 0u) continue;
        if (!Wifi_Match(vid, pid, f.cls, &m) || f.cls != 0xFFu) continue;
        f.role = USB_ROLE_WIFI;
        out->wifiIf = f.number;
    }

    const bool bt = (out->hciIf != 0xFFu || out->hciVendorIf != 0xFFu);
    if (bt && out->wifiIf != 0xFFu) out->kind = USB_COMBO_BT_WIFI;
    else if (bt) out->kind = USB_COMBO_BT_ONLY;
    else if (out->wifiIf != 0xFFu) out->kind = USB_COMBO_WIFI_ONLY;
    else if (storageMode) out->kind = USB_COMBO_STORAGE;
    return true;
}

void UsbCombo_Assign(UsbComboInfo* info, bool wifiEnabled, bool wifiReady) {
    for (int i = 0; i < info->ifCount; ++i) {
        UsbComboInterface& f = info->ifs[i];
        switch (f.role) {
            case USB_ROLE_HCI:
            case USB_ROLE_HCI_AUX:
                f.owner = USB_IFOWNER_BLUETOOTH;
                break;
            case USB_ROLE_WIFI:
                f.owner = (wifiEnabled && wifiReady) ? USB_IFOWNER_WIFI : USB_IFOWNER_NONE;
                break;
            case USB_ROLE_STORAGE:
                f.owner = info->kind == USB_COMBO_STORAGE ? USB_IFOWNER_MODESWITCH : USB_IFOWNER_NONE;
                break;
            default:
                f.owner = USB_IFOWNER_NONE;
                break;
        }
    }
}

const char* UsbCombo_KindName(u8 kind) {
    switch (kind) {
        case USB_COMBO_BT_ONLY:   return "solo Bluetooth";
        case USB_COMBO_WIFI_ONLY: return "solo Wi-Fi";
        case USB_COMBO_BT_WIFI:   return "combo Bluetooth + Wi-Fi";
        case USB_COMBO_STORAGE:   return "adaptador en modo almacenamiento";
        default:                  return "sin interfaces conocidas";
    }
}

const char* UsbCombo_RoleName(u8 role) {
    switch (role) {
        case USB_ROLE_HCI:        return "Bluetooth HCI";
        case USB_ROLE_HCI_AUX:    return "Bluetooth, audio SCO";
        case USB_ROLE_HCI_VENDOR: return "posible Bluetooth de fabricante";
        case USB_ROLE_WIFI:       return "Wi-Fi";
        case USB_ROLE_STORAGE:    return "almacenamiento";
        default:                  return "otra";
    }
}

const char* UsbCombo_OwnerName(u8 owner) {
    switch (owner) {
        case USB_IFOWNER_BLUETOOTH:  return "driver Bluetooth";
        case USB_IFOWNER_WIFI:       return "Wi-Fi";
        case USB_IFOWNER_MODESWITCH: return "cambio de modo";
        default:                     return "sin reclamar";
    }
}

static void EmitF(UsbComboLineFn emit, void* ctx, int* lines, const char* fmt, ...) {
    char line[200];
    va_list args;
    va_start(args, fmt);
    _vsnprintf(line, sizeof(line) - 1u, fmt, args);
    va_end(args);
    line[sizeof(line) - 1u] = '\0';
    emit(ctx, line);
    ++*lines;
}

int UsbCombo_FormatDescriptors(const u8* dev, const u8* cfg, u32 len, UsbComboLineFn emit, void* ctx) {
    static const char* const kEpTypes[4] = { "control", "isoc", "bulk", "interrupcion" };
    int lines = 0;
    if (!emit) return 0;
    if (dev && dev[0] >= 18u && dev[1] == 0x01u) {
        EmitF(emit, ctx, &lines,
              "dispositivo %04X:%04X USB=%X.%02X clase=%02X/%02X/%02X EP0=%u bcdDevice=%04X cadenas=%u/%u/%u configs=%u",
              ComboLe16(dev + 8), ComboLe16(dev + 10), dev[3], dev[2], dev[4], dev[5], dev[6], dev[7],
              ComboLe16(dev + 12), dev[14], dev[15], dev[16], dev[17]);
    }
    if (!cfg || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) {
        EmitF(emit, ctx, &lines, "configuracion no disponible");
        return lines;
    }
    const u32 declared = ComboLe16(cfg + 2);
    const u32 total = declared < len ? declared : len;
    EmitF(emit, ctx, &lines, "configuracion %u: %u interfaces, %u bytes%s, atributos=%02X, %u mA",
          cfg[5], cfg[4], declared, declared > len ? " (incompleta)" : "", cfg[7], cfg[8] * 2u);
    u32 off = cfg[0];
    while (off + 2u <= total) {
        const u8* d = cfg + off;
        if (d[0] < 2u || off + d[0] > total) break;
        if (d[1] == 0x04u && d[0] >= 9u) {
            EmitF(emit, ctx, &lines, "  interfaz %u alt %u: clase=%02X/%02X/%02X, %u endpoints",
                  d[2], d[3], d[5], d[6], d[7], d[4]);
        } else if (d[1] == 0x05u && d[0] >= 7u) {
            EmitF(emit, ctx, &lines, "    endpoint %02X %s %s, paquete=%u, intervalo=%u",
                  d[2], (d[2] & 0x80u) != 0u ? "IN" : "OUT", kEpTypes[d[3] & 3u],
                  ComboLe16(d + 4) & 0x07FFu, d[6]);
        } else if (d[1] == 0x0Bu && d[0] >= 8u) {
            EmitF(emit, ctx, &lines, "  asociacion: interfaces %u a %u, funcion=%02X/%02X/%02X",
                  d[2], d[2] + d[3] - 1u, d[4], d[5], d[6]);
        } else {
            EmitF(emit, ctx, &lines, "    descriptor tipo %02X, %u bytes", d[1], d[0]);
        }
        off += d[0];
    }
    for (off = 0u; off < total; off += 32u) {
        char hex[72];
        u32 n = 0u;
        for (u32 i = off; i < total && i < off + 32u; ++i) {
            static const char kHex[] = "0123456789ABCDEF";
            hex[n++] = kHex[cfg[i] >> 4];
            hex[n++] = kHex[cfg[i] & 15u];
        }
        hex[n] = '\0';
        EmitF(emit, ctx, &lines, "hex %03X: %s", off, hex);
    }
    return lines;
}

int UsbCombo_FormatBrief(const u8* dev, const u8* cfg, u32 len, UsbComboLineFn emit, void* ctx) {
    static const char* const kEpTypes[4] = { "ctl", "iso", "bulk", "int" };
    int lines = 0;
    if (!emit || !dev || dev[0] < 18u || dev[1] != 0x01u) return 0;
    EmitF(emit, ctx, &lines, "%04X:%04X clase=%02X/%02X/%02X", ComboLe16(dev + 8), ComboLe16(dev + 10),
          dev[4], dev[5], dev[6]);
    if (!cfg || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) return lines;
    const u32 declared = ComboLe16(cfg + 2);
    const u32 total = declared < len ? declared : len;
    char line[160];
    u32 n = 0u;
    for (u32 off = cfg[0]; off + 2u <= total; off += cfg[off]) {
        const u8* d = cfg + off;
        if (d[0] < 2u || off + d[0] > total) break;
        if (d[1] == 0x04u && d[0] >= 9u) {
            if (n != 0u) EmitF(emit, ctx, &lines, "%s", line);
            _snprintf(line, sizeof(line) - 1u, "  interfaz %u alt %u: clase=%02X/%02X/%02X", d[2], d[3], d[5], d[6], d[7]);
            line[sizeof(line) - 1u] = '\0';
            n = static_cast<u32>(strlen(line));
        } else if (d[1] == 0x05u && d[0] >= 7u && n != 0u && n + 24u < sizeof(line)) {
            _snprintf(line + n, sizeof(line) - n - 1u, ", %02X %s %u", d[2], kEpTypes[d[3] & 3u],
                      ComboLe16(d + 4) & 0x07FFu);
            n = static_cast<u32>(strlen(line));
        }
    }
    if (n != 0u) EmitF(emit, ctx, &lines, "%s", line);
    return lines;
}

bool UsbCombo_WorthReporting(u16 vid, u8 cls, u8 sub) {
    if (vid == 0x045Eu) return false;
    return cls == 0xE0u || (cls == 0xFFu && sub != 0x5Du && sub != 0x47u);
}

u32 UsbCombo_HeaderDistance(const u8* ifDesc, bool (*readable)(const void*)) {
    static const u32 kBack[2] = { 9u, 17u };
    if (!ifDesc || !readable) return 0u;
    for (int i = 0; i < 2; ++i) {
        const u32 back = kBack[i];
        const u8* h = ifDesc - back;
        if (!readable(h) || !readable(ifDesc)) continue;
        if (h[0] != 9u || h[1] != 0x02u || h[4] == 0u || h[4] > 32u) continue;
        if (ComboLe16(h + 2) < back + 9u) continue;
        if (back == 17u && (h[9] != 8u || h[10] != 0x0Bu)) continue;
        return back;
    }
    return 0u;
}

// ---------------------------------------------------------------------------
// Modulo de consola.
// ---------------------------------------------------------------------------
#ifdef _XBOX

#include <xtl.h>
#include "../anylink_time.h"
#include "../logger.h"
#include "../xbox_hooks.h"
#include "usb_modeswitch.h"
#include "wifi_usb_port.h"
#include "usb_combo_hold.h"
#if ANYLINK_WIFI_AIC
#include "aic8800/aic_wifi.h"
#include "aic8800/aic_usb_boot.h"
#endif

UsbComboHold g_usbComboHold = { 0, 0, 0 };

namespace {

// USBD pide la configuracion con wLength 0x150: nunca hay mas bytes validos.
static const u32 kKernelConfigBytes = 0x150u;
static const int kSlots = 6;

enum { SLOT_FREE = 0, SLOT_FILLING = 1, SLOT_READY = 2, SLOT_LOGGED = 3 };

struct Slot {
    volatile LONG state;
    volatile LONG key;
    u32 len;
    u8  dev[18];
    u8  cfg[512];
};

Slot g_slots[kSlots];
Slot g_unclaimed;                   // el ultimo que nadie reclamo
volatile LONG g_unclaimedMs = 0;
static const u32 kSameConnectionMs = 3000u;     // USBD ofrece una a una todas sus interfaces

inline LONG Rd(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }

void Capture(u16 vid, u16 pid, const u8* devDesc, const u8* cfg, u32 len) {
    const LONG key = static_cast<LONG>((static_cast<u32>(vid) << 16) | pid);
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        const LONG old = InterlockedCompareExchange(&s.state, SLOT_FILLING, SLOT_FREE);
        if (old != SLOT_FREE) {
            if (Rd(s.key) == key) return; // una vez por VID:PID
            continue;
        }
        InterlockedExchange(&s.key, key);
        memcpy(s.dev, devDesc, sizeof(s.dev));
        s.len = len > sizeof(s.cfg) ? static_cast<u32>(sizeof(s.cfg)) : len;
        if (cfg && s.len != 0u) memcpy(s.cfg, cfg, s.len);
        __lwsync();
        InterlockedExchange(&s.state, SLOT_READY);
        return;
    }
}

void LogLine(void* /*ctx*/, const char* line) {
    LogInfo("[WIFI-USB] %s", line);
}

void LogBriefLine(void* /*ctx*/, const char* line) {
    LogInfo("[USB-ID] %s", line);
}

void LogUnclaimed(const Slot& s) {
    LogInfo("[USB-ID] Adaptador que AnyLink no reconoce. Si es Bluetooth o Wi-Fi, estas lineas bastan para "
            "identificarlo:");
    UsbCombo_FormatBrief(s.dev, s.cfg, s.len, LogBriefLine, NULL);
}

void LogSlot(const Slot& s, bool wifiEnabled) {
    const u16 vid = ComboLe16(s.dev + 8);
    const u16 pid = ComboLe16(s.dev + 10);
    UsbComboInfo info;
    const bool parsed = UsbCombo_Classify(vid, pid, s.cfg, s.len, &info);
    const bool inTable = Wifi_FindDevice(vid, pid) != NULL;
    // Mismo fabricante, pero ni esta en la tabla ni ofrece nada parecido a Wi-Fi.
    if (!inTable && info.wifiIf == 0xFFu) {
        if (info.hciIf == 0xFFu) LogUnclaimed(s);
        return;
    }
    UsbCombo_FormatDescriptors(s.dev, s.cfg, s.len, LogLine, NULL);
    if (!parsed) return;
#if ANYLINK_WIFI_AIC
    const bool aic = AicWifi_IsRunningId(vid, pid);
    const bool aicRom = Aic_IsBootRom(vid, pid);
#else
    const bool aic = false;
    const bool aicRom = false;
#endif
    const bool ready = aic || WifiPort_Handles(vid, pid);
    UsbCombo_Assign(&info, wifiEnabled, ready);
    LogInfo("[WIFI-USB] %04X:%04X: %s.", static_cast<unsigned>(vid), static_cast<unsigned>(pid),
            UsbCombo_KindName(info.kind));
    for (int i = 0; i < info.ifCount; ++i) {
        const UsbComboInterface& f = info.ifs[i];
        const char* owner = UsbCombo_OwnerName(f.owner);
        if (f.owner == USB_IFOWNER_MODESWITCH &&
            Msw_Decide(UsbModeSwitch_GetMode(), vid, pid, f.cls, f.sub, f.proto, 0u, 2u) == MSW_IGNORE) {
            owner = "driver de la consola (usb_modeswitch no lo permite)";
        } else if (f.owner == USB_IFOWNER_MODESWITCH && !wifiEnabled && Msw_NeedsWifi(vid, pid)) {
            owner = "driver de la consola; se cambia de modo con wifi=1";
        } else if (aicRom) {
            owner = "carga de firmware (lineas [BT-AIC])";
        }
        LogInfo("[WIFI-USB]   interfaz %u: %s -> %s", static_cast<unsigned>(f.number),
                UsbCombo_RoleName(f.role), owner);
    }
    if (info.wifiIf != 0xFFu && !aicRom) {
        LogInfo("[WIFI-USB] %04X:%04X: Wi-Fi %s (wifi=%d): %s.",
                static_cast<unsigned>(vid), static_cast<unsigned>(pid),
                inTable || ready ? "identificado" : "posible (VID:PID fuera de la tabla)", wifiEnabled ? 1 : 0,
                !ready ? "sin reclamar, esta version no trae driver para el" :
                wifiEnabled ? (aic ? "lo atiende AnyLink (lineas [WIFI-AIC])" : "lo atiende AnyLink (lineas [WIFI-USB])") : "sin reclamar; se activa con wifi=1");
    }
    if (vid == 0xA69Cu && pid == 0x8D80u) {
#if ANYLINK_WIFI_AIC
        LogInfo("[WIFI-USB] A69C:8D80 es la ROM de arranque del AIC8800D80: no ofrece Bluetooth ni Wi-Fi hasta "
                "cargarle firmware; lo hace AnyLink si encuentra los archivos (lineas [BT-AIC]).");
#else
        LogInfo("[WIFI-USB] A69C:8D80 es la ROM de arranque del AIC8800D80: no ofrece Bluetooth ni Wi-Fi hasta "
                "cargarle firmware, y esta version no lo carga.");
#endif
    }
}

} // namespace

// Configuracion que contiene la interfaz, si es la primera. NULL si no lo es.
const u8* UsbCombo_ConfigOf(const u8* ifDesc, u32* len) {
    const u32 back = UsbCombo_HeaderDistance(ifDesc, IsMemoryAddressValid);
    if (back == 0u) return NULL;
    const u8* cfg = ifDesc - back;
    *len = ComboLe16(cfg + 2);
    if (*len > kKernelConfigBytes) *len = kKernelConfigBytes;
    return IsMemoryAddressValid(cfg + *len - 1u) ? cfg : NULL;
}

void UsbCombo_NoteMatch(const u8* ifDesc, const u8* devDesc) {
    if (!ifDesc || !devDesc) return;
    const u16 vid = ComboLe16(devDesc + 8);
    const u16 pid = ComboLe16(devDesc + 10);
    if (!UsbCombo_IsWifiRelated(vid, pid)) return;
    __try {
        u32 len = 0u;
        const u8* cfg = UsbCombo_ConfigOf(ifDesc, &len);
        if (cfg) Capture(vid, pid, devDesc, cfg, len);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void UsbCombo_NoteUnclaimed(const u8* ifDesc, const u8* devDesc) {
    if (!ifDesc || !devDesc) return;
    const u16 vid = ComboLe16(devDesc + 8);
    const u16 pid = ComboLe16(devDesc + 10);
    if (!UsbCombo_WorthReporting(vid, ifDesc[5], ifDesc[6]) || UsbCombo_IsWifiRelated(vid, pid)) return;
    __try {
        const LONG key = static_cast<LONG>((static_cast<u32>(vid) << 16) | pid);
        const u32 now = AnyLink_NowMs();
        const bool same = Rd(g_unclaimed.key) == key && now - static_cast<u32>(Rd(g_unclaimedMs)) < kSameConnectionMs;
        if (same) {
            InterlockedExchange(&g_unclaimedMs, static_cast<LONG>(now));
            return;
        }
        u32 len = 0u;
        const u8* cfg = UsbCombo_ConfigOf(ifDesc, &len);
        if (InterlockedCompareExchange(&g_unclaimed.state, SLOT_FILLING, SLOT_FREE) != SLOT_FREE) return;
        InterlockedExchange(&g_unclaimed.key, key);
        InterlockedExchange(&g_unclaimedMs, static_cast<LONG>(now));
        memcpy(g_unclaimed.dev, devDesc, sizeof(g_unclaimed.dev));
        g_unclaimed.len = cfg ? len : 0u;
        if (cfg) memcpy(g_unclaimed.cfg, cfg, len);
        __lwsync();
        InterlockedExchange(&g_unclaimed.state, SLOT_READY);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void UsbCombo_NoteConfig(const u8* devDesc, const u8* cfg, u32 len) {
    if (!devDesc || !cfg || len < 9u) return;
    const u16 vid = ComboLe16(devDesc + 8);
    const u16 pid = ComboLe16(devDesc + 10);
    if (!UsbCombo_IsWifiRelated(vid, pid)) return;
    const u32 total = ComboLe16(cfg + 2);
    Capture(vid, pid, devDesc, cfg, total < len ? total : len);
}

void UsbCombo_TickPassive(bool wifiEnabled) {
    for (int i = 0; i < kSlots; ++i) {
        Slot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.state, SLOT_LOGGED, SLOT_READY) != SLOT_READY) continue;
        __lwsync();
        LogSlot(s, wifiEnabled);
    }
    if (InterlockedCompareExchange(&g_unclaimed.state, SLOT_LOGGED, SLOT_READY) == SLOT_READY) {
        __lwsync();
        LogUnclaimed(g_unclaimed);
        InterlockedExchange(&g_unclaimed.state, SLOT_FREE);
    }
}

#endif // _XBOX
