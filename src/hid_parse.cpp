// SPDX-License-Identifier: GPL-3.0-or-later
#include "hid_parse.h"

#include <string.h>

// Codificacion del hat switch:
//   0 = DS4 oficial (0..7 direcciones, 8 neutral)
//   1 = clones (0 neutral, 1..8 direcciones)
// Se deduce del descriptor (logicalMin/Max) y, si no hay descriptor, de la marca.
u8 Hid_HatBase(const HidDeviceInfo& info) {
    for (int i = 0; i < info.fieldCount; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType == 0 && f.usagePage == 0x01u && f.usage == 0x39u) {
            // 1..8 con null 0: claramente codificacion "clon".
            if (f.logicalMin >= 1 && f.logicalMax >= 8) return 1;
            // Sony oficial y DS4: 0..7 con 8 = neutral. Un descriptor 0..8
            // en un mando Sony sigue siendo 0..7 + neutral 8, no 1..8.
            if (f.logicalMin == 0 && f.logicalMax == 7) return 0;
            if (info.brand == HID_BRAND_SONY) return 0;
            if (f.logicalMin == 0 && f.logicalMax >= 8) return 1;
            return 0;
        }
    }
    if (info.brand == HID_BRAND_SONY) return 0;
    if (info.brand == HID_BRAND_GAMESIR ||
        info.brand == HID_BRAND_8BITDO ||
        info.brand == HID_BRAND_IPEGA) {
        return 1;
    }
    return 0;
}

namespace {

// Bits XInput (valores fijos; no dependemos de xtl.h en este modulo).
enum {
    kPadDpadUp    = 0x0001,
    kPadDpadDown  = 0x0002,
    kPadDpadLeft  = 0x0004,
    kPadDpadRight = 0x0008,
    kPadStart     = 0x0010,
    kPadBack      = 0x0020,
    kPadLThumb    = 0x0040,
    kPadRThumb    = 0x0080,
    kPadLB        = 0x0100,
    kPadRB        = 0x0200,
    kPadGuide     = 0x0400,
    kPadA         = 0x1000,
    kPadB         = 0x2000,
    kPadX         = 0x4000,
    kPadY         = 0x8000
};

// ---------------------------------------------------------------------------
// Utilidades de bits (formato HID: LSB primero, little-endian por byte).
// ---------------------------------------------------------------------------
u32 GetBits(const u8* data, u16 bitOffset, u8 bitSize) {
    u32 v = 0;
    if (bitSize == 0) return 0;
    if (bitSize > 32) bitSize = 32;
    for (u8 i = 0; i < bitSize; ++i) {
        const u16 b = static_cast<u16>(bitOffset + i);
        const u32 byteIdx = b >> 3;
        const u32 bit = b & 7u;
        if (data[byteIdx] & (1u << bit)) {
            v |= (1u << i);
        }
    }
    return v;
}

int SignExtend(u32 v, u8 bits) {
    if (bits == 0) return 0;
    if (bits >= 32) return static_cast<int>(v);
    const u32 sign = 1u << (bits - 1);
    if (v & sign) {
        v |= ~((1u << bits) - 1u);
    }
    return static_cast<int>(v);
}

int ClampI(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

// Eje centrado (stick): rango logico -> -32768..32767.
int ScaleCentered(int v, int lo, int hi) {
    if (hi <= lo) return 0;
    const int center = (lo + hi) / 2;
    int half = (hi - lo) / 2;
    if (half <= 0) return 0;
    int r = ((v - center) * 32767) / half;
    return ClampI(r, -32768, 32767);
}

// Valor absoluto (gatillo) -> 0..255.
int ScaleUnsigned(int v, int lo, int hi) {
    if (hi <= lo) return 0;
    int r = ((v - lo) * 255) / (hi - lo);
    return ClampI(r, 0, 255);
}

struct GlobalItem {
    u32 usagePage;
    int logicalMin;
    int logicalMax;
    u32 reportSize;
    u32 reportCount;
    u32 reportId;
};

struct LocalItem {
    u32 usages[32];
    int usageCount;
    int usageMin;   // -1 = no definido
    int usageMax;
};

void ClearLocals(LocalItem& loc) {
    memset(&loc, 0, sizeof(loc));
    loc.usageMin = -1;
    loc.usageMax = -1;
}

void AddField(HidDeviceInfo& out, u8 type, const GlobalItem& g, const LocalItem& loc,
              u16& bitOffset, u32 usagePage, u32 usage, bool array, int umin, int umax) {
    if (out.fieldCount >= HID_MAX_FIELDS) return;
    HidField& f = out.fields[out.fieldCount++];
    memset(&f, 0, sizeof(f));
    f.reportId = static_cast<u8>(g.reportId & 0xFFu);
    f.reportType = type;
    f.bitOffset = bitOffset;
    f.bitSize = static_cast<u8>(g.reportSize > 32 ? 32 : g.reportSize);
    f.flags = static_cast<u8>((array ? HID_FIELD_ARRAY : HID_FIELD_VARIABLE));
    f.hasRange = array ? 1 : 0;
    f.usagePage = static_cast<u16>(usagePage);
    f.usage = static_cast<u16>(usage);
    f.usageMin = static_cast<u16>(umin < 0 ? 0 : umin);
    f.usageMax = static_cast<u16>(umax < 0 ? 0 : umax);
    f.count = static_cast<u8>(array ? (g.reportCount > 32 ? 32 : g.reportCount) : 1);
    f.logicalMin = g.logicalMin;
    f.logicalMax = g.logicalMax;
    bitOffset = static_cast<u16>(bitOffset + (array ? (g.reportSize * g.reportCount) : g.reportSize));
}

} // namespace

struct HidProfileEntry {
    u16 vid;
    u16 pid;        // 0 = cualquier PID de ese VID
    u8  brand;
    u8  model;
    u8  protocol;
    u8  family;
};

// Base de perfiles. El VID/PID decide marca/modelo/protocolo; la familia
// decide el decodificador de reportes. Unknown -> HID generico/DirectInput.
static const HidProfileEntry kHidProfiles[] = {
    // Sony
    { 0x054Cu, 0x0268u, HID_BRAND_SONY, HID_MODEL_PS3_DS3,       HID_PROTO_PS3,         HID_FAMILY_PS3 },
    { 0x054Cu, 0x05C4u, HID_BRAND_SONY, HID_MODEL_PS4_DS4,       HID_PROTO_PS4,         HID_FAMILY_PS4 },
    { 0x054Cu, 0x05C5u, HID_BRAND_SONY, HID_MODEL_PS4_DS4,       HID_PROTO_PS4,         HID_FAMILY_PS4 },
    { 0x054Cu, 0x09CCu, HID_BRAND_SONY, HID_MODEL_PS4_DS4,       HID_PROTO_PS4,         HID_FAMILY_PS4 },
    { 0x054Cu, 0x0BA0u, HID_BRAND_SONY, HID_MODEL_PS4_DS4,       HID_PROTO_PS4,         HID_FAMILY_PS4 },
    { 0x054Cu, 0x0CE6u, HID_BRAND_SONY, HID_MODEL_PS5_DUALSENSE, HID_PROTO_PS5,         HID_FAMILY_PS5 },
    { 0x054Cu, 0x0DF2u, HID_BRAND_SONY, HID_MODEL_PS5_DUALSENSE, HID_PROTO_PS5,         HID_FAMILY_PS5 },
    { 0x054Cu, 0x0CDAu, HID_BRAND_SONY, HID_MODEL_PS_CLASSIC,    HID_PROTO_GENERIC,     HID_FAMILY_GENERIC },
    { 0x054Cu, 0x0000u, HID_BRAND_SONY, HID_MODEL_GENERIC,       HID_PROTO_GENERIC,     HID_FAMILY_GENERIC },
    // Valve Steam Controller (USB cable / wireless receiver)
    { 0x28DEu, 0x1102u, HID_BRAND_VALVE, HID_MODEL_STEAM_CONTROLLER, HID_PROTO_GENERIC, HID_FAMILY_STEAM },
    { 0x28DEu, 0x1142u, HID_BRAND_VALVE, HID_MODEL_STEAM_CONTROLLER, HID_PROTO_GENERIC, HID_FAMILY_STEAM },
    // Nintendo
    { 0x057Eu, 0x2009u, HID_BRAND_NINTENDO, HID_MODEL_SWITCH_PRO,  HID_PROTO_SWITCH,      HID_FAMILY_SWITCH_PRO },
    { 0x057Eu, 0x2006u, HID_BRAND_NINTENDO, HID_MODEL_JOYCON,      HID_PROTO_SWITCH,      HID_FAMILY_SWITCH_PRO },
    { 0x057Eu, 0x2007u, HID_BRAND_NINTENDO, HID_MODEL_JOYCON,      HID_PROTO_SWITCH,      HID_FAMILY_SWITCH_PRO },
    { 0x057Eu, 0x0337u, HID_BRAND_NINTENDO, HID_MODEL_GAMECUBE,    HID_PROTO_GENERIC,     HID_FAMILY_GAMECUBE },
    { 0x057Eu, 0x0330u, HID_BRAND_NINTENDO, HID_MODEL_WIIU_PRO,    HID_PROTO_GENERIC,     HID_FAMILY_GENERIC },
    { 0x057Eu, 0x0306u, HID_BRAND_NINTENDO, HID_MODEL_WII_REMOTE,  HID_PROTO_GENERIC,     HID_FAMILY_WII_REMOTE },
    { 0x057Eu, 0x0000u, HID_BRAND_NINTENDO, HID_MODEL_GENERIC,     HID_PROTO_GENERIC,     HID_FAMILY_GENERIC },
    // Microsoft (XInput nativo no reclamado; Xbox One/Series GIP por cable si se reclama)
    { 0x045Eu, 0x028Eu, HID_BRAND_MICROSOFT, HID_MODEL_XBOX360_WIRED,    HID_PROTO_XINPUT, HID_FAMILY_GENERIC },
    { 0x045Eu, 0x02AAu, HID_BRAND_MICROSOFT, HID_MODEL_XBOX360_WIRELESS, HID_PROTO_XINPUT, HID_FAMILY_GENERIC },
    { 0x045Eu, 0x02B8u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX360_WIRED,    HID_PROTO_XINPUT, HID_FAMILY_GENERIC },
    // Xbox Clasica nativa (XID, clase USB 0x58/0x42, sin descriptor HID)
    { 0x045Eu, 0x0202u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_CLASSIC,     HID_PROTO_XINPUT, HID_FAMILY_XBOX_XID },
    { 0x045Eu, 0x0285u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_CLASSIC,     HID_PROTO_XINPUT, HID_FAMILY_XBOX_XID },
    { 0x045Eu, 0x0287u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_CLASSIC,     HID_PROTO_XINPUT, HID_FAMILY_XBOX_XID },
    { 0x045Eu, 0x0289u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_CLASSIC,     HID_PROTO_XINPUT, HID_FAMILY_XBOX_XID },
    { 0x045Eu, 0x02D1u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_ONE,         HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x02DDu, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_ONE,         HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x02E3u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_ONE,         HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x02EAu, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_ONE,         HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B00u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B05u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B0Au, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B12u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B13u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B20u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B21u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0B22u, HID_BRAND_MICROSOFT, HID_MODEL_XBOX_SERIES,      HID_PROTO_GIP,    HID_FAMILY_XBOX_GIP },
    { 0x045Eu, 0x0000u, HID_BRAND_MICROSOFT, HID_MODEL_GENERIC,          HID_PROTO_XINPUT, HID_FAMILY_GENERIC },
    // Adaptadores PS1/PS2 -> USB (el mando original no es USB; esto cubre
    // adaptadores HID de un puerto y los duales con dos colecciones).
    { 0x0810u, 0x0001u, HID_BRAND_GENERIC, HID_MODEL_PS2_ADAPTER, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x0925u, 0x8866u, HID_BRAND_GENERIC, HID_MODEL_PS2_ADAPTER, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x0925u, 0x8888u, HID_BRAND_GENERIC, HID_MODEL_PS2_ADAPTER, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x0E8Fu, 0x0003u, HID_BRAND_GENERIC, HID_MODEL_PS2_ADAPTER, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x2563u, 0x0575u, HID_BRAND_BROOK,   HID_MODEL_PS2_ADAPTER, HID_PROTO_PS3,     HID_FAMILY_PS3 },
    { 0x2563u, 0x0404u, HID_BRAND_BROOK,   HID_MODEL_ANDROID, HID_PROTO_ANDROID,    HID_FAMILY_GENERIC }, // shanwan Android GamePad (issue #24)
    // Terceros
    { 0x2DC8u, 0x0000u, HID_BRAND_8BITDO, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x3537u, 0x100Bu, HID_BRAND_GAMESIR, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC }, // GameSir Cyclone 2 dongle (issue #25)
    { 0x3537u, 0x0000u, HID_BRAND_GAMESIR, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x1949u, 0x0000u, HID_BRAND_IPEGA,   HID_MODEL_ANDROID, HID_PROTO_ANDROID, HID_FAMILY_GENERIC },
    { 0x0F0Du, 0x0000u, HID_BRAND_HORI,    HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x20D6u, 0x0000u, HID_BRAND_POWERA,  HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x0E6Fu, 0x0000u, HID_BRAND_PDP,     HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x0738u, 0x0000u, HID_BRAND_MADCATZ, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC },
    { 0x2563u, 0x0000u, HID_BRAND_BROOK,   HID_MODEL_ANDROID, HID_PROTO_ANDROID, HID_FAMILY_GENERIC },
    { 0x046Du, 0x0000u, HID_BRAND_LOGITECH, HID_MODEL_DIRECTINPUT, HID_PROTO_DIRECTINPUT, HID_FAMILY_GENERIC },
    { 0x12BAu, 0x0000u, HID_BRAND_SONY,    HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC }, // RedOctane / Guitar Hero PS3
    { 0x2E8Au, 0x0000u, HID_BRAND_GENERIC, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC }, // RP2040 / GP2040-CE Hitbox
    { 0x0C12u, 0x0000u, HID_BRAND_BROOK,   HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC }, // ZeroPlus / Brook
    { 0x04B4u, 0x2412u, HID_BRAND_GENERIC, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC }, // Flydigi Vader / Apex / Direwolf 2.4G
    { 0x37D7u, 0x0000u, HID_BRAND_GENERIC, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_FLYDIGI }, // Flydigi V2 (Apex 5/6, Vader 5, Direwolf 4)
    { 0xD7D7u, 0x0041u, HID_BRAND_GENERIC, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_FLYDIGI }, // Flydigi Vader 4 Pro BLE
    { 0x20BCu, 0x0000u, HID_BRAND_GENERIC, HID_MODEL_DIRECTINPUT, HID_PROTO_DIRECTINPUT, HID_FAMILY_GENERIC }, // EasySMX / BETOP (X05 Pro / etc.)
    { 0x11C1u, 0x0000u, HID_BRAND_GENERIC, HID_MODEL_DIRECTINPUT, HID_PROTO_DIRECTINPUT, HID_FAMILY_GENERIC }, // EasySMX (11C1:9101)
    { 0x2F24u, 0x0000u, HID_BRAND_GENERIC, HID_MODEL_GENERIC, HID_PROTO_GENERIC, HID_FAMILY_GENERIC }  // Flydigi / EasySMX
};

bool Hid_IsKnownGipController(u16 vid, u16 pid) {
    if (vid != 0x045Eu) return false;
    switch (pid) {
        case 0x02D1u: // Xbox One
        case 0x02DDu: // Xbox One S
        case 0x02E3u: // Xbox One Elite
        case 0x02EAu: // Xbox One S (Bluetooth)
        case 0x0B00u: // Xbox Elite Series 2
        case 0x0B05u: // Xbox One/Series
        case 0x0B0Au: // Xbox Adaptive
        case 0x0B12u: // Xbox Series X|S
        case 0x0B13u: // Xbox Series X|S
        case 0x0B20u: // Xbox Series X|S
        case 0x0B21u: // Xbox Series X|S (revision)
        case 0x0B22u: // Xbox Series X|S (revision)
            return true;
        default:
            return false;
    }
}

bool Hid_IsXbox360HidPad(u16 vid, u16 pid) {
    if (vid != 0x045Eu) return false;
    return pid == 0x028Eu || pid == 0x02B8u;
}

bool Hid_LookupProfile(u16 vid, u16 pid, HidProfile& out) {
    memset(&out, 0, sizeof(out));
    out.brand = HID_BRAND_GENERIC;
    out.model = HID_MODEL_GENERIC;
    out.protocol = HID_PROTO_GENERIC;
    out.family = HID_FAMILY_GENERIC;
    out.brandName = Hid_BrandName(out.brand);
    out.modelName = Hid_ModelName(out.model);
    out.protocolName = Hid_ProtocolName(out.protocol);

    const int count = static_cast<int>(sizeof(kHidProfiles) / sizeof(kHidProfiles[0]));
    // 1) Coincidencia exacta VID/PID.
    for (int i = 0; i < count; ++i) {
        const HidProfileEntry& e = kHidProfiles[i];
        if (e.vid == vid && e.pid == pid) {
            out.brand = e.brand; out.model = e.model;
            out.protocol = e.protocol; out.family = e.family;
            out.brandName = Hid_BrandName(out.brand);
            out.modelName = Hid_ModelName(out.model);
            out.protocolName = Hid_ProtocolName(out.protocol);
            return true;
        }
    }
    // 2) Familia por VID (PID comodin).
    for (int i = 0; i < count; ++i) {
        const HidProfileEntry& e = kHidProfiles[i];
        if (e.vid == vid && e.pid == 0u) {
            out.brand = e.brand; out.model = e.model;
            out.protocol = e.protocol; out.family = e.family;
            out.brandName = Hid_BrandName(out.brand);
            out.modelName = Hid_ModelName(out.model);
            out.protocolName = Hid_ProtocolName(out.protocol);
            return true;
        }
    }
    return false;
}

u8 Hid_DetectFamily(u16 vid, u16 pid) {
    HidProfile p;
    Hid_LookupProfile(vid, pid, p);
    return p.family;
}

bool Hid_UsesPs3OutputProtocol(u16 vid, u16 pid, u8 family) {
    (void)vid;
    (void)pid;
    return family == HID_FAMILY_PS3;
}

bool Hid_NeedsPs3UsbInitialization(u8 family) {
    return family == HID_FAMILY_PS3;
}

const char* Hid_FamilyName(u8 family) {
    switch (family) {
        case HID_FAMILY_PS3:        return "PS3";
        case HID_FAMILY_PS4:        return "PS4";
        case HID_FAMILY_PS5:        return "PS5";
        case HID_FAMILY_SWITCH_PRO: return "Switch Pro";
        case HID_FAMILY_GAMECUBE:   return "GameCube";
        case HID_FAMILY_XINPUT:     return "XInput";
        case HID_FAMILY_XBOX_GIP:   return "Xbox GIP";
        case HID_FAMILY_XBOX_BT:    return "Xbox BT";
        case HID_FAMILY_XBOX_XID:   return "Xbox Classic XID";
        case HID_FAMILY_WII_REMOTE: return "Wii Remote";
        case HID_FAMILY_FLYDIGI:    return "Flydigi";
        case HID_FAMILY_STEAM:      return "Steam Controller";
        default:                    return "HID";
    }
}

const char* Hid_BrandName(u8 brand) {
    switch (brand) {
        case HID_BRAND_SONY:      return "Sony";
        case HID_BRAND_MICROSOFT: return "Microsoft";
        case HID_BRAND_NINTENDO:  return "Nintendo";
        case HID_BRAND_8BITDO:    return "8BitDo";
        case HID_BRAND_GAMESIR:   return "GameSir";
        case HID_BRAND_IPEGA:     return "IPEGA";
        case HID_BRAND_HORI:      return "Hori";
        case HID_BRAND_POWERA:    return "PowerA";
        case HID_BRAND_PDP:       return "PDP";
        case HID_BRAND_MADCATZ:   return "Mad Catz";
        case HID_BRAND_BROOK:     return "ShanWan/Brook";
        case HID_BRAND_LOGITECH:  return "Logitech";
        case HID_BRAND_VALVE:     return "Valve";
        case HID_BRAND_GENERIC:   return "Generico";
        default:                  return "Desconocido";
    }
}

const char* Hid_ModelName(u8 model) {
    switch (model) {
        case HID_MODEL_PS3_DS3:          return "DualShock 3";
        case HID_MODEL_PS4_DS4:          return "DualShock 4";
        case HID_MODEL_PS5_DUALSENSE:    return "DualSense";
        case HID_MODEL_PS_CLASSIC:       return "PlayStation Classic";
        case HID_MODEL_XBOX360_WIRED:    return "Xbox 360 cable";
        case HID_MODEL_XBOX360_WIRELESS: return "Xbox 360 inalambrico";
        case HID_MODEL_XBOX_CLASSIC:     return "Xbox Clasica";
        case HID_MODEL_XBOX_ONE:         return "Xbox One";
        case HID_MODEL_XBOX_SERIES:      return "Xbox Series";
        case HID_MODEL_SWITCH_PRO:       return "Switch Pro";
        case HID_MODEL_JOYCON:           return "Joy-Con";
        case HID_MODEL_GAMECUBE:         return "GameCube";
        case HID_MODEL_WII_REMOTE:       return "Wii Remote";
        case HID_MODEL_WII_CLASSIC:      return "Wii Classic";
        case HID_MODEL_WIIU_PRO:         return "Wii U Pro";
        case HID_MODEL_PS2_ADAPTER:      return "PS2 adaptador";
        case HID_MODEL_DIRECTINPUT:      return "DirectInput";
        case HID_MODEL_ANDROID:          return "Android HID";
        case HID_MODEL_STEAM_CONTROLLER: return "Steam Controller";
        case HID_MODEL_GENERIC:          return "HID generico";
        default:                         return "Desconocido";
    }
}

const char* Hid_ProtocolName(u8 protocol) {
    switch (protocol) {
        case HID_PROTO_PS3:        return "PS3 HID";
        case HID_PROTO_PS4:        return "PS4 HID";
        case HID_PROTO_PS5:        return "PS5 HID";
        case HID_PROTO_SWITCH:     return "Switch HID";
        case HID_PROTO_DIRECTINPUT:return "DirectInput";
        case HID_PROTO_ANDROID:    return "Android HID";
        case HID_PROTO_XINPUT:     return "XInput nativo";
        case HID_PROTO_GIP:        return "Xbox GIP";
        default:                   return "HID generico";
    }
}

bool Hid_FamilyNeedsUsbHandshake(u8 family) {
    return family == HID_FAMILY_SWITCH_PRO;
}

bool Hid_ParseReportDescriptor(const u8* desc, u16 len, HidDeviceInfo& out) {
    // El llamador pre-rellena vid/pid antes de parsear; no perderlos al limpiar.
    const u16 keepVid = out.vid;
    const u16 keepPid = out.pid;
    memset(&out, 0, sizeof(out));
    out.vid = keepVid;
    out.pid = keepPid;
    if (!desc || len < 2) return false;

    GlobalItem g;
    memset(&g, 0, sizeof(g));
    g.usagePage = 0;
    g.logicalMax = 0;
    g.reportSize = 0;
    g.reportCount = 0;
    g.reportId = 0;

    GlobalItem stack[8];
    int stackDepth = 0;

    LocalItem loc;
    ClearLocals(loc);

    u16 inputOffsets[256];
    u16 outputOffsets[256];
    u16 featureOffsets[256];
    memset(inputOffsets, 0, sizeof(inputOffsets));
    memset(outputOffsets, 0, sizeof(outputOffsets));
    memset(featureOffsets, 0, sizeof(featureOffsets));

    int collectionDepth = 0;
    u32 topUsage = 0;
    u8 kind = HID_KIND_NONE;

    u16 pos = 0;
    while (pos + 1u <= len) {
        const u8 prefix = desc[pos++];

        // Item largo: 0xFE, tamano, tag, datos.
        if (prefix == 0xFEu) {
            if (pos + 2u > len) break;
            const u8 size = desc[pos];
            pos = static_cast<u16>(pos + 2u);
            if (pos + size > len) break;
            pos = static_cast<u16>(pos + size);
            continue;
        }

        u32 size = prefix & 3u;
        if (size == 3u) size = 4u;
        const u8 type = static_cast<u8>((prefix >> 2) & 3u);
        const u8 tag = static_cast<u8>((prefix >> 4) & 0xFu);

        if (pos + size > len) break;
        u32 data = 0;
        for (u32 i = 0; i < size; ++i) {
            data |= (static_cast<u32>(desc[pos + i]) << (8u * i));
        }
        pos = static_cast<u16>(pos + size);

        if (type == 0u) { // Main
            if (tag == 0x8u || tag == 0x9u || tag == 0xBu) { // Input / Output / Feature
                const u8 rtype = (tag == 0x8u) ? 0u : ((tag == 0x9u) ? 1u : 2u);
                u16* offs = (rtype == 0u) ? inputOffsets : ((rtype == 1u) ? outputOffsets : featureOffsets);
                const u32 rid = g.reportId & 0xFFu;
                const bool constant = (data & 1u) != 0;
                const bool variable = (data & 2u) != 0;

                if (constant) {
                    offs[rid] = static_cast<u16>(offs[rid] + g.reportSize * g.reportCount);
                } else if (variable) {
                    if (rtype != 0u) {
                        offs[rid] = static_cast<u16>(offs[rid] + g.reportSize * g.reportCount);
                    } else {
                        for (u32 i = 0; i < g.reportCount; ++i) {
                            u32 usage = 0u;
                            if (loc.usageCount > 0) {
                                const int idx = (static_cast<int>(i) < loc.usageCount) ? static_cast<int>(i) : (loc.usageCount - 1);
                                usage = loc.usages[idx];
                            } else if (loc.usageMin >= 0) {
                                int uval = loc.usageMin + static_cast<int>(i);
                                if (loc.usageMax >= loc.usageMin && uval > loc.usageMax) uval = loc.usageMax;
                                usage = (g.usagePage << 16) | (static_cast<u32>(uval) & 0xFFFFu);
                            } else if (g.usagePage != 0u) {
                                usage = (g.usagePage << 16);
                            }
                            const u32 upage = usage >> 16;
                            const u32 u = usage & 0xFFFFu;
                            if (upage >= 0xFF00u) {
                                offs[rid] = static_cast<u16>(offs[rid] + g.reportSize);
                            } else {
                                if (upage == 0x09u && u >= 1u && u <= 32u && static_cast<u8>(u) > out.buttonCount) {
                                    out.buttonCount = static_cast<u8>(u);
                                } else if (upage == 0x02u && (u == 0xC4u || u == 0xC5u)) {
                                    out.hasSimTriggers = 1u;
                                } else if (upage == 0x0Cu && (u == 0x0223u || u == 0x0224u)) {
                                    out.hasConsumerNav = 1u;
                                }
                                AddField(out, rtype, g, loc, offs[rid],
                                         upage, u, false, -1, -1);
                            }
                        }
                    }
                } else {
                    if (rtype != 0u) {
                        offs[rid] = static_cast<u16>(offs[rid] + g.reportSize * g.reportCount);
                    } else {
                        // Array (p. ej. teclado): un campo con rango de usages.
                        int umin = loc.usageMin;
                        int umax = loc.usageMax;
                        u32 page = g.usagePage;
                        if (umin < 0 && loc.usageCount > 0) {
                            umin = static_cast<int>(loc.usages[0] & 0xFFFFu);
                            page = loc.usages[0] >> 16;
                        }
                        if (umax < 0) {
                            umax = umin + static_cast<int>(g.reportCount) - 1;
                        }
                        AddField(out, rtype, g, loc, offs[rid], page, 0, true, umin, umax);
                    }
                }

                if (rtype == 0u) {
                    if (offs[rid] > out.inputMaxBits) out.inputMaxBits = offs[rid];
                } else if (rtype == 1u) {
                    if (offs[rid] > out.outputMaxBits) out.outputMaxBits = offs[rid];
                    if (out.outputFirstBits == 0u) out.outputFirstId = static_cast<u8>(rid);
                    if (out.outputFirstId == rid) out.outputFirstBits = offs[rid];
                } else {
                    if (offs[rid] > out.featureMaxBits) out.featureMaxBits = offs[rid];
                }
                ClearLocals(loc);
            } else if (tag == 0xAu) { // Collection
                if (collectionDepth == 0) {
                    if (loc.usageCount > 0) {
                        topUsage = loc.usages[0];
                    } else if (loc.usageMin >= 0 && loc.usageMax >= 0 && loc.usageMin == loc.usageMax) {
                        topUsage = (g.usagePage << 16) | static_cast<u32>(loc.usageMin);
                    }
                    if (topUsage != 0) {
                        const u32 page = topUsage >> 16;
                        const u32 usage = topUsage & 0xFFFFu;
                        const bool padUsage = page == 0x01u && (usage == 0x04u || usage == 0x05u || usage == 0x08u);
                        if (out.appPage == 0u || (padUsage && kind != HID_KIND_GAMEPAD)) {
                            out.appPage = static_cast<u16>(page);
                            out.appUsage = static_cast<u16>(usage);
                        }
                        u8 k = HID_KIND_OTHER;
                        if (page == 0x01u) {
                            if (usage == 0x05u || usage == 0x04u || usage == 0x08u) k = HID_KIND_GAMEPAD;
                            else if (usage == 0x06u || usage == 0x07u) k = HID_KIND_KEYBOARD;
                            else if (usage == 0x02u) k = HID_KIND_MOUSE;
                        } else if (page == 0x0Cu || page == 0x0Bu) {
                            k = HID_KIND_OTHER;
                        }
                        if (kind == HID_KIND_NONE) kind = k;
                        else if (kind != k && k != HID_KIND_OTHER) kind = HID_KIND_MULTI;
                    }
                }
                ++collectionDepth;
                ClearLocals(loc);
            } else if (tag == 0xCu) { // EndCollection
                if (collectionDepth > 0) --collectionDepth;
                if (collectionDepth == 0) topUsage = 0;
                ClearLocals(loc);
            } else {
                ClearLocals(loc);
            }
        } else if (type == 1u) { // Global
            switch (tag) {
                case 0x0: g.usagePage = data; break;
                case 0x1: g.logicalMin = (size > 0u) ? SignExtend(data, static_cast<u8>(size * 8u)) : 0; break;
                case 0x2: g.logicalMax = (size > 0u && g.logicalMin < 0) ? SignExtend(data, static_cast<u8>(size * 8u)) : static_cast<int>(data); break;
                case 0x7: g.reportSize = (data <= 32u) ? data : 32u; break;
                case 0x8: g.reportId = data; if (data != 0) out.hasReportIds = 1; break;
                case 0x9: g.reportCount = (data <= 1024u) ? data : 0u; break;
                case 0xA: // Push
                    if (stackDepth < 8) stack[stackDepth++] = g;
                    break;
                case 0xB: // Pop
                    if (stackDepth > 0) g = stack[--stackDepth];
                    break;
                default: break;
            }
        } else if (type == 2u) { // Local
            switch (tag) {
                case 0x0: // Usage
                    if (loc.usageCount < 32) {
                        u32 u = data;
                        if ((u >> 16) == 0u) {
                            u = (g.usagePage << 16) | (u & 0xFFFFu);
                        }
                        loc.usages[loc.usageCount++] = u;
                    }
                    break;
                case 0x1: // Usage Minimum
                    loc.usageMin = static_cast<int>(data);
                    break;
                case 0x2: // Usage Maximum
                    loc.usageMax = static_cast<int>(data);
                    break;
                default: break;
            }
        }
    }

    // Analizar senales de mando aunque el descriptor ya haya fijado un tipo
    // por colecciones: iPega/GameSir/hibridos exponen una coleccion de teclado
    // o consumer junto a ejes X/Y + botones, y deben seguir siendo gamepad.
    bool hasPadAxis = false;
    bool hasMouse = false;
    bool hasKey = false;
    bool hasButton = false;
    for (int i = 0; i < out.fieldCount; ++i) {
        const HidField& f = out.fields[i];
        if (f.reportType != 0 || (f.flags & HID_FIELD_CONSTANT)) continue;
        if (f.usagePage == 0x01u && (f.usage == 0x30u || f.usage == 0x31u)) hasPadAxis = true;
        if (f.usagePage == 0x01u && f.usage == 0x39u) hasPadAxis = true;
        if (f.usagePage == 0x02u && f.usage == 0xC8u) hasPadAxis = true; // volante (Steering)
        if (f.usagePage == 0x09u) hasButton = true;
        if (f.usagePage == 0x07u) hasKey = true;
        if (f.usagePage == 0x01u && (f.usage == 0x38u || f.hasRange)) hasMouse = true;
    }
    if (hasPadAxis && hasButton) {
        kind = HID_KIND_GAMEPAD;
    } else if (kind == HID_KIND_NONE || kind == HID_KIND_OTHER) {
        if (hasKey) kind = HID_KIND_KEYBOARD;
        else if (hasMouse) kind = HID_KIND_MOUSE;
        else kind = HID_KIND_OTHER;
    }

    out.kind = kind;
    HidProfile prof;
    Hid_LookupProfile(out.vid, out.pid, prof);
    out.family   = prof.family;
    out.brand    = prof.brand;
    out.model    = prof.model;
    out.protocol = prof.protocol;
    return out.fieldCount > 0;
}

namespace {

struct AxisCollect {
    int x, y, z, rx, ry, rz, slider, brake, accel;
    bool hasX, hasY, hasZ, hasRx, hasRy, hasRz, hasSlider, hasBrake, hasAccel;
    int xMin, xMax, yMin, yMax, zMin, zMax, rxMin, rxMax, ryMin, ryMax, rzMin, rzMax;
    int brakeMin, brakeMax, accelMin, accelMax;
    int hatRaw;
    int hatMin, hatMax;
    bool hasHat;
    u32 buttons;
    u16 dpadButtons;   // cruceta declarada como usages 0x90..0x93
    bool homeBtn;
    bool backBtn;
    int battRaw;
    bool hasBatt;
    int battMin, battMax;
};

void CollectFields(const HidDeviceInfo& info, const u8* data, u16 dataLen, u8 reportId, AxisCollect& a) {
    memset(&a, 0, sizeof(a));
    a.hatRaw = -1;
    a.battRaw = -1;
    const int maxBytes = (dataLen < HID_MAX_REPORT_BYTES) ? static_cast<int>(dataLen) : HID_MAX_REPORT_BYTES;

    for (int i = 0; i < info.fieldCount; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0) continue;
        if (f.reportId != reportId) continue;
        if (f.flags & HID_FIELD_CONSTANT) continue;
        if (f.bitSize == 0 || f.bitSize > 32) continue;
        const int byteNeeded = (f.bitOffset + f.bitSize + 7) / 8;
        if (byteNeeded > maxBytes) continue;

        if (f.flags & HID_FIELD_ARRAY) {
            // Arrays de usages (botones HID, teclas): cada slot lleva un usage.
            const u8 count = (f.count == 0) ? 1u : f.count;
            for (u8 s = 0; s < count; ++s) {
                const u16 off = static_cast<u16>(f.bitOffset + s * f.bitSize);
                if ((off + f.bitSize + 7) / 8 > maxBytes) break;
                const u32 v = GetBits(data, off, f.bitSize);
                if (f.usagePage == 0x09u && v >= f.usageMin && v <= f.usageMax && v >= 1u && v <= 32u) {
                    a.buttons |= (1u << (v - 1u));
                }
            }
            continue;
        }

        const u32 raw = GetBits(data, f.bitOffset, f.bitSize);
        const int val = (f.logicalMin < 0) ? SignExtend(raw, f.bitSize) : static_cast<int>(raw);

        if (f.usagePage == 0x01u) {
            switch (f.usage) {
                case 0x30: a.x = val; a.hasX = true; a.xMin = f.logicalMin; a.xMax = f.logicalMax; break;
                case 0x31: a.y = val; a.hasY = true; a.yMin = f.logicalMin; a.yMax = f.logicalMax; break;
                case 0x32: a.z = val; a.hasZ = true; a.zMin = f.logicalMin; a.zMax = f.logicalMax; break;
                case 0x33: a.rx = val; a.hasRx = true; a.rxMin = f.logicalMin; a.rxMax = f.logicalMax; break;
                case 0x34: a.ry = val; a.hasRy = true; a.ryMin = f.logicalMin; a.ryMax = f.logicalMax; break;
                case 0x35: a.rz = val; a.hasRz = true; a.rzMin = f.logicalMin; a.rzMax = f.logicalMax; break;
                case 0x36: a.slider = val; a.hasSlider = true; break;
                case 0x39: a.hatRaw = val; a.hatMin = f.logicalMin; a.hatMax = f.logicalMax; a.hasHat = true; break;
                // Cruceta como botones HID estandar (muchos adaptadores retro/genericos).
                case 0x90: if (val != 0) a.dpadButtons |= kPadDpadUp; break;
                case 0x91: if (val != 0) a.dpadButtons |= kPadDpadDown; break;
                case 0x92: if (val != 0) a.dpadButtons |= kPadDpadRight; break;
                case 0x93: if (val != 0) a.dpadButtons |= kPadDpadLeft; break;
                default: break;
            }
        } else if (f.usagePage == 0x02u) {
            if (f.usage == 0xC5u) {
                a.brake = val; a.hasBrake = true; a.brakeMin = f.logicalMin; a.brakeMax = f.logicalMax;
            } else if (f.usage == 0xC4u) {
                a.accel = val; a.hasAccel = true; a.accelMin = f.logicalMin; a.accelMax = f.logicalMax;
            }
        } else if (f.usagePage == 0x09u) {
            if (f.usage >= 1u && f.usage <= 32u) {
                if (val != 0) a.buttons |= (1u << (f.usage - 1u));
            }
        } else if (f.usagePage == 0x06u && f.usage == 0x20u) {
            a.battRaw = val;
            a.hasBatt = true;
            a.battMin = f.logicalMin;
            a.battMax = f.logicalMax;
        } else if (f.usagePage == 0x0Cu) {
            if (f.usage == 0x0224u) {
                if (val != 0) a.backBtn = true;
            } else if (f.usage == 0x0223u || f.usage == 0x0040u) {
                if (val != 0) a.homeBtn = true;
            }
        }
    }
}

// Decide si el stick derecho son Z/Rz (clasico) o Rx/Ry (Android/clones PS).
// Se apoya en el estado en reposo (stick centrado, gatillo al minimo) y se
// cachea por VID/PID para no cambiar si el usuario esta moviendo el mando.
struct AxisLayoutCacheEntry {
    u16 vid;
    u16 pid;
    volatile int mode; // 0 = sin decision, 1 = Z/Rz stick, 2 = Rx/Ry stick
};
AxisLayoutCacheEntry g_axisLayoutCache[8];
volatile int g_axisLayoutCursor = 0;

bool AxisNearCenter(int v, int lo, int hi) {
    const int range = hi - lo;
    if (range <= 0) return false;
    const int center = (lo + hi) / 2;
    int d = v - center;
    if (d < 0) d = -d;
    return d <= range / 5;
}

bool AxisNearMin(int v, int lo, int hi) {
    const int range = hi - lo;
    if (range <= 0) return false;
    return (v - lo) <= range / 5;
}

u8 DecideAxisLayout(const HidDeviceInfo& info, const AxisCollect& a) {
    const bool hasZr  = a.hasZ && a.hasRz;
    const bool hasRxy = a.hasRx && a.hasRy;
    if (hasZr && !hasRxy) return 1;
    if (hasRxy && !hasZr) return 2;
    if (!hasZr && !hasRxy) return 1;

    for (int i = 0; i < 8; ++i) {
        if (g_axisLayoutCache[i].mode != 0 &&
            g_axisLayoutCache[i].vid == info.vid &&
            g_axisLayoutCache[i].pid == info.pid) {
            return static_cast<u8>(g_axisLayoutCache[i].mode);
        }
    }

    u8 mode = 1;
    const bool zIdleMin = AxisNearMin(a.z, a.zMin, a.zMax) &&
                          AxisNearMin(a.rz, a.rzMin, a.rzMax);
    const bool rIdleCenter = AxisNearCenter(a.rx, a.rxMin, a.rxMax) &&
                             AxisNearCenter(a.ry, a.ryMin, a.ryMax);
    const bool zIdleCenter = AxisNearCenter(a.z, a.zMin, a.zMax) &&
                             AxisNearCenter(a.rz, a.rzMin, a.rzMax);
    const bool rIdleMin = AxisNearMin(a.rx, a.rxMin, a.rxMax) &&
                          AxisNearMin(a.ry, a.ryMin, a.ryMax);
    if (zIdleMin && rIdleCenter) {
        mode = 2;
    } else if (zIdleCenter && rIdleMin) {
        mode = 1;
    } else {
        return mode; // mando en uso: no cachear una decision dudosa
    }

    const int idx = (g_axisLayoutCursor++) & 7;
    g_axisLayoutCache[idx].vid  = info.vid;
    g_axisLayoutCache[idx].pid  = info.pid;
    g_axisLayoutCache[idx].mode = mode;
    return mode;
}

// Mapea botones HID genericos a bits XInput segun el layout del mando.
// 0 = Xbox/DirectInput clasico, 1 = PlayStation / 12-13 btn, 2 = Nintendo,
// 3 = Android HID (ShanWan/IPEGA/GameSir), 4 = DragonRise/Twin USB.
// Mandos con cable para Switch: Y,B,A,X,LB,RB,LT,RT,-,+,L3,R3,Home por posicion, el orden de
// layout 1. Con sus 14 botones caian en el orden Android. Los VID:PID son los
// SwitchInputOnlyController de SDL (test_pad_layouts los coteja con pad_types_sdl.h).
bool IsWiredSwitchPad(u16 vid, u16 pid) {
    switch (vid) {
        case 0x0E6Fu: return pid == 0x0180u || pid == 0x0181u || pid == 0x0184u || pid == 0x0185u ||
                             pid == 0x0187u || pid == 0x0188u || pid == 0x018Bu;
        case 0x0F0Du: return pid == 0x0092u || pid == 0x00AAu || pid == 0x00C1u || pid == 0x00F0u;
        case 0x20D6u: return (pid >= 0xA711u && pid <= 0xA716u) || pid == 0xA718u;
        case 0x33DDu: return pid >= 0x0001u && pid <= 0x0003u;
        default:      return false;
    }
}

int DetectLayout(const HidDeviceInfo& info) {
    if (info.vid == 0x054Cu) return 1;
    if (info.vid == 0x057Eu) {
        // Switch Pro por USB: su descriptor expone B,A,X,Y (no B,A,Y,X).
        // Se usa un layout propio para corregir X/Y sin tocar Wii Classic/GC.
        if (info.family == HID_FAMILY_SWITCH_PRO) return 5;
        return 2;
    }
    if (info.vid == 0x0079u || info.vid == 0x0810u) return 4;
    // ShanWan en modo PC (#45): triangulo, circulo, cruz, cuadrado; no es un mando Android.
    if (info.vid == 0x2563u && info.pid == 0x0575u) return 4;
    if (IsWiredSwitchPad(info.vid, info.pid)) return 1;
    if (info.protocol == HID_PROTO_ANDROID || info.hasSimTriggers || info.hasConsumerNav ||
        info.buttonCount >= 14u || info.vid == 0x2563u || info.vid == 0x1949u || info.vid == 0x3537u) {
        return 3;
    }
    if (info.buttonCount == 12u || info.buttonCount == 13u) return 1;
    return 0;
}

u16 MapButtons(u32 hidButtons, int layout) {
    u16 out = 0;

    if (layout == 3) {
        // Android HID: b0=A, b1=B, b3=X, b4=Y, b6=LB, b7=RB, b8=LT, b9=RT,
        // b10=Back, b11=Start, b12=Guide, b13=L3, b14=R3.
        if (hidButtons & (1u << 0))  out |= kPadA;
        if (hidButtons & (1u << 1))  out |= kPadB;
        if (hidButtons & (1u << 3))  out |= kPadX;
        if (hidButtons & (1u << 4))  out |= kPadY;
        if (hidButtons & (1u << 6))  out |= kPadLB;
        if (hidButtons & (1u << 7))  out |= kPadRB;
        if (hidButtons & (1u << 10)) out |= kPadBack;
        if (hidButtons & (1u << 11)) out |= kPadStart;
        if (hidButtons & (1u << 12)) out |= kPadGuide;
        if (hidButtons & (1u << 13)) out |= kPadLThumb;
        if (hidButtons & (1u << 14)) out |= kPadRThumb;
        return out;
    }

    if (layout == 4) {
        // DragonRise / Twin USB: 0=Y, 1=B, 2=A, 3=X, 4=LB, 5=RB, 8=Back, 9=Start, 10=L3, 11=R3
        if (hidButtons & (1u << 0)) out |= kPadY;
        if (hidButtons & (1u << 1)) out |= kPadB;
        if (hidButtons & (1u << 2)) out |= kPadA;
        if (hidButtons & (1u << 3)) out |= kPadX;
    } else if (layout == 1) {
        if (hidButtons & (1u << 0)) out |= kPadX;
        if (hidButtons & (1u << 1)) out |= kPadA;
        if (hidButtons & (1u << 2)) out |= kPadB;
        if (hidButtons & (1u << 3)) out |= kPadY;
    } else if (layout == 2) {
        if (hidButtons & (1u << 0)) out |= kPadB;
        if (hidButtons & (1u << 1)) out |= kPadA;
        if (hidButtons & (1u << 2)) out |= kPadY;
        if (hidButtons & (1u << 3)) out |= kPadX;
    } else if (layout == 5) {
        // Switch Pro por USB: el descriptor entrega A,B,X,Y. A/B estaban
        // cruzados; X/Y ya quedaron correctos. Mapeo posicional final.
        if (hidButtons & (1u << 0)) out |= kPadA;
        if (hidButtons & (1u << 1)) out |= kPadB;
        if (hidButtons & (1u << 2)) out |= kPadX;
        if (hidButtons & (1u << 3)) out |= kPadY;
    } else {
        if (hidButtons & (1u << 0)) out |= kPadA;
        if (hidButtons & (1u << 1)) out |= kPadB;
        if (hidButtons & (1u << 2)) out |= kPadX;
        if (hidButtons & (1u << 3)) out |= kPadY;
    }

    if (hidButtons & (1u << 4)) out |= kPadLB;
    if (hidButtons & (1u << 5)) out |= kPadRB;

    if (layout == 0) {
        // Xbox/DirectInput: 7=Back, 8=Start, 9=L3, 10=R3, 11=Guide.
        if (hidButtons & (1u << 6))  out |= kPadBack;
        if (hidButtons & (1u << 7))  out |= kPadStart;
        if (hidButtons & (1u << 8))  out |= kPadLThumb;
        if (hidButtons & (1u << 9))  out |= kPadRThumb;
        if (hidButtons & (1u << 10)) out |= kPadGuide;
    } else {
        // PlayStation/Nintendo/12-13btn: 7=L2, 8=R2, 9=Back, 10=Start, 11=L3, 12=R3, 13=Guide.
        if (hidButtons & (1u << 8))  out |= kPadBack;
        if (hidButtons & (1u << 9))  out |= kPadStart;
        if (hidButtons & (1u << 10)) out |= kPadLThumb;
        if (hidButtons & (1u << 11)) out |= kPadRThumb;
    }
    if (hidButtons & (1u << 12)) out |= kPadGuide;
    return out;
}

bool TriggerButtons(u32 hidButtons, int layout, u8& lt, u8& rt) {
    if (layout == 0) return false; // Xbox/DirectInput clasico usa 7/8 como Back/Start
    bool any = false;
    if (layout == 3) {
        if ((hidButtons & (1u << 8)) && lt == 0u) { lt = 255u; any = true; }
        if ((hidButtons & (1u << 9)) && rt == 0u) { rt = 255u; any = true; }
        return any;
    }
    if ((hidButtons & (1u << 6)) && lt == 0u) { lt = 255u; any = true; }
    if ((hidButtons & (1u << 7)) && rt == 0u) { rt = 255u; any = true; }
    return any;
}

void ApplyHat(int hatRaw, int hatMin, int hatMax, u8& hat, u16& buttons) {
    hat = 0xFF;
    if (hatRaw < 0) return;
    // Rango habitual 0..7; algunos mandos usan 1..8 con null=0 y otros
    // -1..7 con null=-1. Aceptamos los tres para no perder el D-Pad.
    if (hatRaw < hatMin || hatRaw > hatMax) return;
    int h;
    if (hatMin == 1) {
        h = (hatRaw - 1) & 7;
    } else {
        h = hatRaw & 7;
    }
    hat = static_cast<u8>(h);
    switch (h) {
        case 0: buttons |= kPadDpadUp; break;
        case 1: buttons |= kPadDpadUp | kPadDpadRight; break;
        case 2: buttons |= kPadDpadRight; break;
        case 3: buttons |= kPadDpadDown | kPadDpadRight; break;
        case 4: buttons |= kPadDpadDown; break;
        case 5: buttons |= kPadDpadDown | kPadDpadLeft; break;
        case 6: buttons |= kPadDpadLeft; break;
        case 7: buttons |= kPadDpadUp | kPadDpadLeft; break;
        default: break;
    }
}

// ---------------------------------------------------------------------------
// Perfiles por familia (layout fijo). Se usan solo si el report ID coincide;
// si el reporte no encaja se vuelve al parser generico (fail-open).
// ---------------------------------------------------------------------------
enum RawBit {
    RAW_CROSS    = 1u << 0,
    RAW_CIRCLE   = 1u << 1,
    RAW_SQUARE   = 1u << 2,
    RAW_TRIANGLE = 1u << 3,
    RAW_L1       = 1u << 4,
    RAW_R1       = 1u << 5,
    RAW_L2       = 1u << 6,
    RAW_R2       = 1u << 7,
    RAW_SELECT   = 1u << 8,
    RAW_START    = 1u << 9,
    RAW_L3       = 1u << 10,
    RAW_R3       = 1u << 11,
    RAW_PS       = 1u << 12,
    RAW_TOUCH    = 1u << 13,
    RAW_HOME     = 1u << 14,
    RAW_CAPTURE  = 1u << 15
};

void ApplyDpadState(int d, u16& buttons, u8& hat) {
    hat = 0xFF;
    if (d < 0 || d > 7) return;
    hat = static_cast<u8>(d);
    switch (d) {
        case 0: buttons |= kPadDpadUp; break;
        case 1: buttons |= kPadDpadUp | kPadDpadRight; break;
        case 2: buttons |= kPadDpadRight; break;
        case 3: buttons |= kPadDpadDown | kPadDpadRight; break;
        case 4: buttons |= kPadDpadDown; break;
        case 5: buttons |= kPadDpadDown | kPadDpadLeft; break;
        case 6: buttons |= kPadDpadLeft; break;
        case 7: buttons |= kPadDpadUp | kPadDpadLeft; break;
        default: break;
    }
}

short InvertAxis(short v) {
    return (v == -32768) ? 32767 : static_cast<short>(-v);
}

short ScaleByteAxis(int v) {
    const int r = (v - 128) * 256;
    return static_cast<short>(ClampI(r, -32768, 32767));
}

short ScaleSwitch12BitAxis(u32 v) {
    // Rango oficial del Switch Pro: centro 2048, recorrido util +/-1400.
    const int iv = ClampI(static_cast<int>(v), 648, 3448);
    int r = 0;
    if (iv >= 2048) {
        r = ((iv - 2048) * 32767) / (3448 - 2048);
    } else {
        r = ((iv - 2048) * 32768) / (2048 - 648);
    }
    return static_cast<short>(ClampI(r, -32768, 32767));
}

static u32 RawWithDpadInternal(const HidPadState& pad) {
    u32 raw = pad.rawButtons;
    // Bits 16..19: cruceta fisica. No colisionan con los botones 0..15.
    switch (pad.hat) {
        case 0: raw |= (1u << 16); break;                         // up
        case 1: raw |= (1u << 16) | (1u << 19); break;            // up+right
        case 2: raw |= (1u << 19); break;                         // right
        case 3: raw |= (1u << 19) | (1u << 17); break;            // right+down
        case 4: raw |= (1u << 17); break;                         // down
        case 5: raw |= (1u << 17) | (1u << 18); break;            // down+left
        case 6: raw |= (1u << 18); break;                         // left
        case 7: raw |= (1u << 18) | (1u << 16); break;            // left+up
        default: break;
    }
    return raw;
}

void ApplyDpadBits(bool up, bool down, bool left, bool right, u16& buttons, u8& hat) {
    if (up)    buttons |= kPadDpadUp;
    if (down)  buttons |= kPadDpadDown;
    if (left)  buttons |= kPadDpadLeft;
    if (right) buttons |= kPadDpadRight;
    hat = 0xFF;
    if (up && left)         hat = 7;
    else if (up && right)   hat = 1;
    else if (down && left)  hat = 5;
    else if (down && right) hat = 3;
    else if (up)            hat = 0;
    else if (right)         hat = 2;
    else if (down)          hat = 4;
    else if (left)          hat = 6;
}

// DualShock 3 (054C:0268), reporte 0x01 de 49 bytes.
// data[] ya excluye el byte de report ID: data[0] == report[1].
bool DecodePs3(const u8* data, u16 dataLen, HidPadState& pad) {
    if (dataLen < 10) return false;

    const u8 b0 = data[1];  // report[2]: Select/L3/R3/Start/D-Pad bits
    const u8 b1 = data[2];  // report[3]: L2/R2/L1/R1/Tri/Cir/Cross/Square
    const u8 b2 = data[3];  // report[4]: PS
    u16 buttons = 0;
    u32 raw = 0;

    if (b0 & 0x01u) { buttons |= kPadBack;   raw |= RAW_SELECT; }
    if (b0 & 0x02u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (b0 & 0x04u) { buttons |= kPadRThumb; raw |= RAW_R3; }
    if (b0 & 0x08u) { buttons |= kPadStart;  raw |= RAW_START; }

    u8 hat = 0xFF;
    ApplyDpadBits((b0 & 0x10u) != 0, (b0 & 0x40u) != 0,
                  (b0 & 0x80u) != 0, (b0 & 0x20u) != 0,
                  buttons, hat);

    // Byte 3 real del DS3:
    // bit0=L2, bit1=R2, bit2=L1, bit3=R1, bit4=Triangle, bit5=Circle, bit6=Cross, bit7=Square
    u8 lt = 0;
    u8 rt = 0;
    if (b1 & 0x01u) { raw |= RAW_L2; }
    if (b1 & 0x02u) { raw |= RAW_R2; }
    if (b1 & 0x04u) { buttons |= kPadLB; raw |= RAW_L1; }
    if (b1 & 0x08u) { buttons |= kPadRB; raw |= RAW_R1; }
    if (b1 & 0x10u) { buttons |= kPadY;  raw |= RAW_TRIANGLE; }
    if (b1 & 0x20u) { buttons |= kPadB;  raw |= RAW_CIRCLE; }
    if (b1 & 0x40u) { buttons |= kPadA;  raw |= RAW_CROSS; }
    if (b1 & 0x80u) { buttons |= kPadX;  raw |= RAW_SQUARE; }

    // Presion analogica L2/R2 real del DS3 en report[18]/report[19] (data[17]/data[18]).
    if (dataLen >= 19) {
        lt = data[17];
        rt = data[18];
    }
    if ((b1 & 0x01u) && lt == 0) lt = 255;
    if ((b1 & 0x02u) && rt == 0) rt = 255;
    if (b2 & 0x01u) { buttons |= kPadGuide; raw |= RAW_PS; }

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = ScaleByteAxis(data[5]);
    // DS3: el reporte crece hacia abajo; XInput usa positivo = arriba.
    pad.leftY = InvertAxis(ScaleByteAxis(data[6]));
    pad.rightX = ScaleByteAxis(data[7]);
    pad.rightY = InvertAxis(ScaleByteAxis(data[8]));
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// DualShock 4 (054C:05C4/09CC/0BA0) y genericos en modo PS4. USB 0x01; BT 0x11.
bool DecodePs4(const u8* data, u16 dataLen, u8 rid, HidPadState& pad, u8 hatBase) {
    int base = -1;
    if (rid == 0x01u) base = 0;       // USB DS4: data[0] == report[1] (LX)
    else if (rid == 0x11u) base = 2;  // BT DS4: data[2] == report[3] (LX)
    else return false;
    if (dataLen < static_cast<u16>(base + 9)) return false;

    const u8 b0 = data[base + 4]; // hat (bajo) + Square/Cross/Circle/Triangle (alto)
    const u8 b1 = data[base + 5]; // L1/R1/L2/R2/Share/Options/L3/R3
    const u8 b2 = data[base + 6]; // PS / Touchpad

    u16 buttons = 0;
    u32 raw = 0;
    u8 hat = 0xFF;
    const u8 dp = static_cast<u8>(b0 & 0x0Fu);
    int dpDir = -1;
    if (hatBase) {
        if (dp >= 1u && dp <= 8u) dpDir = static_cast<int>(dp - 1u);
    } else {
        if (dp <= 7u) dpDir = static_cast<int>(dp);
    }
    ApplyDpadState(dpDir, buttons, hat);

    if (b0 & 0x10u) { buttons |= kPadX; raw |= RAW_SQUARE; }
    if (b0 & 0x20u) { buttons |= kPadA; raw |= RAW_CROSS; }
    if (b0 & 0x40u) { buttons |= kPadB; raw |= RAW_CIRCLE; }
    if (b0 & 0x80u) { buttons |= kPadY; raw |= RAW_TRIANGLE; }

    if (b1 & 0x01u) { buttons |= kPadLB;     raw |= RAW_L1; }
    if (b1 & 0x02u) { buttons |= kPadRB;     raw |= RAW_R1; }
    if (b1 & 0x04u) { raw |= RAW_L2; }
    if (b1 & 0x08u) { raw |= RAW_R2; }
    if (b1 & 0x10u) { buttons |= kPadBack;   raw |= RAW_SELECT; }
    if (b1 & 0x20u) { buttons |= kPadStart;  raw |= RAW_START; }
    if (b1 & 0x40u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (b1 & 0x80u) { buttons |= kPadRThumb; raw |= RAW_R3; }

    if (b2 & 0x01u) { buttons |= kPadGuide; raw |= RAW_PS; }
    if (b2 & 0x02u) raw |= RAW_TOUCH;

    u8 lt = data[base + 7];
    u8 rt = data[base + 8];
    if ((b1 & 0x04u) && lt == 0) lt = 255;
    if ((b1 & 0x08u) && rt == 0) rt = 255;

    u8 batt = 0xFF;
    if (rid == 0x01u && dataLen >= 30u) {
        const u8 lvl = static_cast<u8>(data[29] & 0x0Fu);
        batt = (lvl > 10u) ? 100u : static_cast<u8>(lvl * 10u);
    } else if (rid == 0x11u && dataLen >= 32u) {
        const u8 lvl = static_cast<u8>(data[31] & 0x0Fu);
        batt = (lvl > 10u) ? 100u : static_cast<u8>(lvl * 10u);
    }

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = ScaleByteAxis(data[base + 0]);
    pad.leftY = InvertAxis(ScaleByteAxis(data[base + 1]));
    pad.rightX = ScaleByteAxis(data[base + 2]);
    pad.rightY = InvertAxis(ScaleByteAxis(data[base + 3]));
    pad.hat = hat;
    pad.battery = batt;
    pad.valid = 1;
    return true;
}

// DualSense (054C:0CE6/0DF2). USB 0x01 (base=0); BT completo 0x31 (base=1);
// BT corto 0x01 (9 bytes, layout igual a DS4 USB).
bool DecodePs5(const u8* data, u16 dataLen, u8 rid, HidPadState& pad, u8 hatBase) {
    if (rid == 0x01u && dataLen == 9u) {
        return DecodePs4(data, dataLen, 0x01u, pad, hatBase);
    }
    int base = -1;
    if (rid == 0x01u) base = 0;
    else if (rid == 0x31u) base = 1;
    else return false;
    if (dataLen < static_cast<u16>(base + 10)) return false;

    const u8 b0 = data[base + 7];
    const u8 b1 = data[base + 8];
    const u8 b2 = data[base + 9];

    u16 buttons = 0;
    u32 raw = 0;
    u8 hat = 0xFF;
    const u8 dp = static_cast<u8>(b0 & 0x0Fu);
    int dpDir = -1;
    if (hatBase) {
        if (dp >= 1u && dp <= 8u) dpDir = static_cast<int>(dp - 1u);
    } else {
        if (dp <= 7u) dpDir = static_cast<int>(dp);
    }
    ApplyDpadState(dpDir, buttons, hat);

    if (b0 & 0x10u) { buttons |= kPadX; raw |= RAW_SQUARE; }
    if (b0 & 0x20u) { buttons |= kPadA; raw |= RAW_CROSS; }
    if (b0 & 0x40u) { buttons |= kPadB; raw |= RAW_CIRCLE; }
    if (b0 & 0x80u) { buttons |= kPadY; raw |= RAW_TRIANGLE; }

    if (b1 & 0x01u) { buttons |= kPadLB;     raw |= RAW_L1; }
    if (b1 & 0x02u) { buttons |= kPadRB;     raw |= RAW_R1; }
    if (b1 & 0x04u) { raw |= RAW_L2; }
    if (b1 & 0x08u) { raw |= RAW_R2; }
    if (b1 & 0x10u) { buttons |= kPadBack;   raw |= RAW_SELECT; }
    if (b1 & 0x20u) { buttons |= kPadStart;  raw |= RAW_START; }
    if (b1 & 0x40u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (b1 & 0x80u) { buttons |= kPadRThumb; raw |= RAW_R3; }

    if (b2 & 0x01u) { buttons |= kPadGuide; raw |= RAW_PS; }
    if (b2 & 0x02u) raw |= RAW_TOUCH;

    u8 lt = data[base + 4];
    u8 rt = data[base + 5];
    if ((b1 & 0x04u) && lt == 0) lt = 255;
    if ((b1 & 0x08u) && rt == 0) rt = 255;

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = ScaleByteAxis(data[base + 0]);
    pad.leftY = InvertAxis(ScaleByteAxis(data[base + 1]));
    pad.rightX = ScaleByteAxis(data[base + 2]);
    pad.rightY = InvertAxis(ScaleByteAxis(data[base + 3]));
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}


// ---------------------------------------------------------------------------
// Valve Steam Controller (28DE:1102 cable / 28DE:1142 dongle inalambrico).
// Reporte vendor de 64 bytes: 01 00 01 3C | seq(4) | btn(3) | LT8 RT8 ...
// Offsets: botones 8..10, LT 11, RT 12, stick izq 16/18, trackpad der 20/22,
// gatillos completos 24/26 (solo cable). El reporte 0x01 tambien se usa para
// hotplug (subtipo 0x03) y secuencia (0x04): esos no actualizan el pad.
// ---------------------------------------------------------------------------
static u16 SteamReadLe16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}
static short SteamReadS16(const u8* p) {
    return static_cast<short>(SteamReadLe16(p));
}
static u8 SteamTrigger16(u16 full, u8 byteVal) {
    if (full != 0u) {
        int v = static_cast<int>(full) >> 7; // 0..32767 -> 0..255
        if (v > 255) v = 255;
        return static_cast<u8>(v);
    }
    return byteVal;
}
static short SteamSmoothAxis(int v, int dz) {
    if (dz < 0) dz = 0;
    if (v > dz) {
        const int range = 32767 - dz;
        if (range <= 0) return 0;
        return static_cast<short>(((v - dz) * 32767) / range);
    }
    if (v < -dz) {
        const int range = 32768 - dz;
        if (range <= 0) return 0;
        int out = ((v + dz) * 32768) / range;
        if (out < -32768) out = -32768;
        return static_cast<short>(out);
    }
    return 0;
}

bool DecodeSteamController(const u8* report, u16 len, HidPadState& pad) {
    // Reporte vendor completo. Se exige cabecera de estado + subtipo Update.
    if (!report || len < 28u) return false;
    if (report[0] != 0x01u || report[2] != 0x01u) return false;

    const u32 b = static_cast<u32>(report[8]) |
                  (static_cast<u32>(report[9]) << 8) |
                  (static_cast<u32>(report[10]) << 16);

    u16 buttons = 0;
    u32 raw = 0;
    // Botones frontales (A/B/X/Y). Bits bajos del bloque Valve ulButtons.
    if (b & 0x000080u) { buttons |= kPadA; raw |= 1u << 0; }
    if (b & 0x000020u) { buttons |= kPadB; raw |= 1u << 1; }
    if (b & 0x000040u) { buttons |= kPadX; raw |= 1u << 2; }
    if (b & 0x000010u) { buttons |= kPadY; raw |= 1u << 3; }
    // Hombros.
    if (b & 0x000008u) { buttons |= kPadLB; raw |= 1u << 4; }
    if (b & 0x000004u) { buttons |= kPadRB; raw |= 1u << 5; }
    // Botones de sistema.
    if (b & 0x001000u) { buttons |= kPadBack;  raw |= 1u << 6; } // Select / Back
    if (b & 0x002000u) { buttons |= kPadGuide; raw |= 1u << 10; } // Steam -> Guia
    if (b & 0x004000u) { buttons |= kPadStart; raw |= 1u << 7; }
    // Paddles traseros L4/R4 (grips) + clicks de stick/trackpad.
    if (b & 0x00008000u) { buttons |= kPadLThumb; raw |= 1u << 8; } // L4
    if (b & 0x00010000u) { buttons |= kPadRThumb; raw |= 1u << 9; } // R4
    if (b & 0x00020000u) buttons |= kPadLThumb; // click trackpad izquierdo
    if (b & 0x00040000u) buttons |= kPadRThumb; // click trackpad derecho
    if (b & 0x00400000u) buttons |= kPadLThumb; // click del joystick

    // D-Pad en los bits 8..11 del bloque de botones (trackpad izquierdo).
    const bool dUp    = (b & 0x000100u) != 0u;
    const bool dRight = (b & 0x000200u) != 0u;
    const bool dLeft  = (b & 0x000400u) != 0u;
    const bool dDown  = (b & 0x000800u) != 0u;
    u8 hat = 0xFF;
    ApplyDpadBits(dUp, dDown, dLeft, dRight, buttons, hat);

    // Stick izquierdo: si bit7 y bit3 estan activos, l_an_* contiene la
    // posicion del trackpad izquierdo (paquete intercalado), no del stick.
    short lx = 0, ly = 0;
    const bool leftAxesArePad = (b & 0x00080000u) != 0u; // STEAM_LEFTPAD_FINGERDOWN_MASK
    if (!leftAxesArePad) {
        lx = SteamReadS16(report + 16);
        ly = static_cast<short>(-SteamReadS16(report + 18));
    }

    // Trackpad derecho -> stick derecho suavizado con deadzone limpia.
    short rx = SteamReadS16(report + 20);
    short ry = static_cast<short>(-SteamReadS16(report + 22));
    rx = SteamSmoothAxis(static_cast<int>(rx), 1400);
    ry = SteamSmoothAxis(static_cast<int>(ry), 1400);

    const u16 ltFull = SteamReadLe16(report + 24);
    const u16 rtFull = SteamReadLe16(report + 26);

    memset(&pad, 0, sizeof(pad));
    pad.buttons      = buttons;
    pad.leftTrigger  = SteamTrigger16(ltFull, report[11]);
    pad.rightTrigger = SteamTrigger16(rtFull, report[12]);
    pad.leftX        = lx;
    pad.leftY        = ly;
    pad.rightX       = rx;
    pad.rightY       = ry;
    pad.hat          = hat;
    pad.battery      = 0xFF;
    pad.valid        = 1;
    // rawButtons: incluir la cruceta para que el remapeador pueda capturarla.
    pad.rawButtons   = raw;
    pad.rawButtons   = Hid_RawWithDpad(pad);
    return true;
}

// Switch Pro Controller (057E:2009), reporte 0x30. El descriptor oficial
// engana: el reporte real usa sticks de 12 bits empaquetados (6 bytes) y la
// cruceta como bits individuales, no como hat numerico.
bool DecodeSwitchPro(const u8* data, u16 dataLen, HidPadState& pad) {
    if (dataLen < 11) return false;

    const u8 b1 = data[2];  // Y X B A, SR SL R ZR
    const u8 b2 = data[3];  // - + R3 L3 Home Cap ...
    const u8 b3 = data[4];  // Down Up Right Left SL SR L ZL

    u16 buttons = 0;
    u32 raw = 0;
    // Posicional: Switch Y (izquierda) -> Xbox X; Switch X (arriba) -> Xbox Y.
    if (b1 & 0x01u) { buttons |= kPadX;  raw |= RAW_SQUARE; }   // Y (izquierda)
    if (b1 & 0x02u) { buttons |= kPadY;  raw |= RAW_TRIANGLE; } // X (arriba)
    if (b1 & 0x04u) { buttons |= kPadA;  raw |= RAW_CROSS; }    // B (abajo)
    if (b1 & 0x08u) { buttons |= kPadB;  raw |= RAW_CIRCLE; }   // A (derecha)
    if (b1 & 0x40u) { buttons |= kPadRB; raw |= RAW_R1; }       // R
    if (b1 & 0x80u) { raw |= RAW_R2; }                          // ZR (solo gatillo derecho)

    if (b2 & 0x01u) { buttons |= kPadBack;   raw |= RAW_SELECT; }
    if (b2 & 0x02u) { buttons |= kPadStart;  raw |= RAW_START; }
    if (b2 & 0x04u) { buttons |= kPadRThumb; raw |= RAW_R3; }
    if (b2 & 0x08u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (b2 & 0x10u) { buttons |= kPadGuide; raw |= RAW_HOME; }
    if (b2 & 0x20u) raw |= RAW_CAPTURE;

    if (b3 & 0x40u) { buttons |= kPadLB; raw |= RAW_L1; }      // L
    u8 lt = 0;
    if (b3 & 0x80u) { raw |= RAW_L2; lt = 255; }               // ZL (gatillo izquierdo)

    u8 hat = 0xFF;
    ApplyDpadBits((b3 & 0x02u) != 0, (b3 & 0x01u) != 0,
                  (b3 & 0x08u) != 0, (b3 & 0x04u) != 0,
                  buttons, hat);

    // Sticks 12 bits empaquetados: L X/Y en data[5..7], R X/Y en data[8..10].
    // En Switch Pro report 0x30 el eje Y ya crece hacia arriba (como XInput).
    const u32 lx = static_cast<u32>(data[5]) | ((static_cast<u32>(data[6]) & 0x0Fu) << 8);
    const u32 ly = (static_cast<u32>(data[6]) >> 4) | (static_cast<u32>(data[7]) << 4);
    const u32 rx = static_cast<u32>(data[8]) | ((static_cast<u32>(data[9]) & 0x0Fu) << 8);
    const u32 ry = (static_cast<u32>(data[9]) >> 4) | (static_cast<u32>(data[10]) << 4);

    // Nintendo: A (derecha) debe ocupar la posicion Xbox B (abajo) y
    // B (abajo) la posicion Xbox A (derecha).
    {
        const bool pa = (buttons & kPadA) != 0u;
        const bool pb = (buttons & kPadB) != 0u;
        buttons = static_cast<u16>(buttons & ~(kPadA | kPadB));
        if (pa) buttons |= kPadB;
        if (pb) buttons |= kPadA;
    }

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = (b1 & 0x80u) ? 255u : 0u;
    pad.leftX = ScaleSwitch12BitAxis(lx);
    // Switch Pro: igual que BT360, el reporte ya crece hacia arriba (Y+ = arriba);
    // no invertir. XInput tambien usa positivo = arriba.
    pad.leftY = ScaleSwitch12BitAxis(ly);
    pad.rightX = ScaleSwitch12BitAxis(rx);
    pad.rightY = ScaleSwitch12BitAxis(ry);
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Adaptador GameCube oficial (057E:0337), reporte 0x21 (4 puertos x 9 bytes).
bool DecodeGameCube(const u8* data, u16 dataLen, HidPadState& pad) {
    if (dataLen < 9) return false;

    int portOff = -1;
    for (int p = 0; p < 4; ++p) {
        const u16 off = static_cast<u16>(p * 9);
        if (static_cast<u16>(off + 9u) > dataLen) break;
        // 0x10 = mando normal, 0x20 = wavebird
        if ((data[off] & 0x30u) != 0u) {
            portOff = off;
            break;
        }
    }
    if (portOff < 0) return false;

    return Hid_DecodeGameCubePort(data + portOff, pad);
}

} // namespace

bool Hid_DecodeGameCubePort(const u8* d, HidPadState& pad) {
    const u8 b1 = d[1];
    const u8 b2 = d[2];

    u16 buttons = 0;
    u32 raw = 0;
    if (b1 & 0x01u) { buttons |= kPadA; raw |= RAW_CROSS; }
    if (b1 & 0x02u) { buttons |= kPadX; raw |= RAW_SQUARE; }    // B en GC
    if (b1 & 0x04u) { buttons |= kPadB; raw |= RAW_CIRCLE; }    // X en GC
    if (b1 & 0x08u) { buttons |= kPadY; raw |= RAW_TRIANGLE; }  // Y en GC

    u8 hat = 0xFF;
    ApplyDpadBits((b1 & 0x80u) != 0, (b1 & 0x40u) != 0,
                  (b1 & 0x10u) != 0, (b1 & 0x20u) != 0,
                  buttons, hat);

    if (b2 & 0x01u) { buttons |= kPadStart; raw |= RAW_START; }
    if (b2 & 0x02u) { buttons |= kPadRB;    raw |= RAW_R1; }    // Z
    if (b2 & 0x04u) { raw |= RAW_R2; }
    if (b2 & 0x08u) { raw |= RAW_L2; }

    u8 lt = d[7];
    u8 rt = d[8];
    if ((b2 & 0x08u) && lt < 200u) lt = 255u;
    if ((b2 & 0x04u) && rt < 200u) rt = 255u;

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = ScaleByteAxis(d[3]);
    pad.leftY = ScaleByteAxis(d[4]);  // GC Y+ es arriba
    pad.rightX = ScaleByteAxis(d[5]);
    pad.rightY = ScaleByteAxis(d[6]); // C-Stick Y+ es arriba
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

namespace {

// XInput USB estandar (0xFF/0x5D/0x01): reporte 0x00, len=0x14 (20 bytes).
bool DecodeXInput(const u8* report, u16 len, HidPadState& pad) {
    if (!report || len < 14u) return false;
    // Algunos receptores HID (clones del mando 360) anteponen el Report ID
    // 0x01 al paquete XInput completo (00 14 ...). Se ignora ese byte.
    if (len >= 21u && report[0] == 0x01u && report[1] == 0x00u && report[2] == 0x14u) {
        ++report;
        --len;
    }
    if (report[0] != 0x00u || report[1] != 0x14u) return false;

    const u16 wButtons = static_cast<u16>(
        static_cast<u16>(report[2]) | (static_cast<u16>(report[3]) << 8));
    u32 raw = static_cast<u32>(wButtons);
    if (wButtons & kPadGuide) raw |= RAW_HOME;

    const bool up    = (wButtons & kPadDpadUp) != 0u;
    const bool down  = (wButtons & kPadDpadDown) != 0u;
    const bool left  = (wButtons & kPadDpadLeft) != 0u;
    const bool right = (wButtons & kPadDpadRight) != 0u;
    u16 dummy = 0;
    u8 hat = 0xFF;
    ApplyDpadBits(up, down, left, right, dummy, hat);

    memset(&pad, 0, sizeof(pad));
    pad.rawOrder = HID_RAW_ORDER_XINPUT;
    pad.buttons = wButtons;
    pad.rawButtons = raw;
    pad.leftTrigger = report[4];
    pad.rightTrigger = report[5];
    pad.leftX  = static_cast<short>(static_cast<u16>(report[6])  | (static_cast<u16>(report[7])  << 8));
    pad.leftY  = static_cast<short>(static_cast<u16>(report[8])  | (static_cast<u16>(report[9])  << 8));
    pad.rightX = static_cast<short>(static_cast<u16>(report[10]) | (static_cast<u16>(report[11]) << 8));
    pad.rightY = static_cast<short>(static_cast<u16>(report[12]) | (static_cast<u16>(report[13]) << 8));
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Flydigi V2 HID propietario (SDL3 SDL_hidapi_flydigi.c: Direwolf 4, Apex 5/6,
// Vader 5 Pro): [rid opcional] 5A A5 EF | LX(2) LY(2) RX(2) RY(2) |
//   [11] hat + A/B/Back/X, [12] Y/Start/LB/RB/L3/R3, [13] C/Z/M1..M4/LM/RM,
//   [14] bit 0x08 = Guide, [15] LT, [16] RT.
static bool DecodeFlydigiV2MagicInternal(const u8* report, u16 len, HidPadState& pad) {
    if (!report || len < 17u) return false;
    const u8* r = report;
    u16 n = len;
    if (r[0] != 0x5Au && n >= 18u && r[1] == 0x5Au && r[2] == 0xA5u) {
        ++r; --n;
    }
    if (n < 17u || r[0] != 0x5Au || r[1] != 0xA5u || r[2] != 0xEFu) return false;

    u16 buttons = 0u;
    u32 raw = 0u;
    const u8 hatNibble = static_cast<u8>(r[11] & 0x0Fu);
    u8 hat = 0xFFu;
    switch (hatNibble) {
        case 0x01u: hat = 0u; break;
        case 0x03u: hat = 1u; break;
        case 0x02u: hat = 2u; break;
        case 0x06u: hat = 3u; break;
        case 0x04u: hat = 4u; break;
        case 0x0Cu: hat = 5u; break;
        case 0x08u: hat = 6u; break;
        case 0x09u: hat = 7u; break;
        default: hat = 0xFFu; break;
    }
    if (hat != 0xFFu) ApplyDpadState(hat, buttons, hat);

    if (r[11] & 0x10u) { buttons |= kPadA;      raw |= RAW_CROSS; }
    if (r[11] & 0x20u) { buttons |= kPadB;      raw |= RAW_CIRCLE; }
    if (r[11] & 0x40u) { buttons |= kPadBack;   raw |= RAW_SELECT; }
    if (r[11] & 0x80u) { buttons |= kPadX;      raw |= RAW_SQUARE; }
    if (r[12] & 0x01u) { buttons |= kPadY;      raw |= RAW_TRIANGLE; }
    if (r[12] & 0x02u) { buttons |= kPadStart;  raw |= RAW_START; }
    if (r[12] & 0x04u) { buttons |= kPadLB;     raw |= RAW_L1; }
    if (r[12] & 0x08u) { buttons |= kPadRB;     raw |= RAW_R1; }
    if (r[12] & 0x40u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (r[12] & 0x80u) { buttons |= kPadRThumb; raw |= RAW_R3; }
    if (r[14] & 0x08u) { buttons |= kPadGuide;  raw |= RAW_HOME; }

    if (r[13] & 0x04u) raw |= (1u << 20); // M1
    if (r[13] & 0x08u) raw |= (1u << 21); // M2
    if (r[13] & 0x10u) raw |= (1u << 22); // M3
    if (r[13] & 0x20u) raw |= (1u << 23); // M4
    if (r[13] & 0x01u) raw |= (1u << 24); // C
    if (r[13] & 0x02u) raw |= (1u << 25); // Z

    const short lx = static_cast<short>(static_cast<u16>(r[3]) | (static_cast<u16>(r[4]) << 8));
    const short lyRaw = static_cast<short>(static_cast<u16>(r[5]) | (static_cast<u16>(r[6]) << 8));
    const short rx = static_cast<short>(static_cast<u16>(r[7]) | (static_cast<u16>(r[8]) << 8));
    const short ryRaw = static_cast<short>(static_cast<u16>(r[9]) | (static_cast<u16>(r[10]) << 8));
    // En SDL3 V2 el eje Y del reporte viene invertido respecto a Y+ arriba de XInput.
    const short ly = InvertAxis(lyRaw);
    const short ry = InvertAxis(ryRaw);
    const u8 lt = r[15];
    const u8 rt = r[16];
    if (lt > 32u) raw |= RAW_L2;
    if (rt > 32u) raw |= RAW_R2;

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = rx;
    pad.rightY = ry;
    pad.hat = hat;
    pad.battery = 0xFFu;
    pad.valid = 1u;
    return true;
}

// Flydigi Direwolf 4 / firmware 7.2.x (formato V2 medido): transferencia USB
// de 32 bytes con cabecera 00 14 (o Report ID 0x04 + 00 14), o protocolo V2
// propietario 5A A5 EF (SDL3).
static bool DecodeFlydigiV2Internal(const u8* report, u16 len, HidPadState& pad) {
    if (DecodeFlydigiV2MagicInternal(report, len, pad)) return true;
    if (!report || len < 14u) return false;
    const u8* r = report;
    u16 n = len;
    // Report ID 0x04/0x01 delante del payload 00 14 ...
    if (n >= 15u && (r[0] == 0x04u || r[0] == 0x01u) && r[1] == 0x00u && r[2] == 0x14u) {
        ++r; --n;
    }
    if (n < 14u || r[0] != 0x00u || r[1] != 0x14u) return false;
    if (n >= 16u && r[14] == 0xA5u && (r[15] == 0x10u || r[15] == 0x22u)) {
        return false; // reply de info/estado, no paquete de input
    }

    const u16 wButtons = static_cast<u16>(
        static_cast<u16>(r[2]) | (static_cast<u16>(r[3]) << 8));
    u16 buttons = wButtons;

    const bool up    = (wButtons & kPadDpadUp) != 0u;
    const bool down  = (wButtons & kPadDpadDown) != 0u;
    const bool left  = (wButtons & kPadDpadLeft) != 0u;
    const bool right = (wButtons & kPadDpadRight) != 0u;
    u16 dummy = 0;
    u8 hat = 0xFF;
    ApplyDpadBits(up, down, left, right, dummy, hat);

    const short lx = static_cast<short>(static_cast<u16>(r[6])  | (static_cast<u16>(r[7])  << 8));
    const short ly = static_cast<short>(static_cast<u16>(r[8])  | (static_cast<u16>(r[9])  << 8));
    const short rx = static_cast<short>(static_cast<u16>(r[10]) | (static_cast<u16>(r[11]) << 8));
    const short ry = static_cast<short>(static_cast<u16>(r[12]) | (static_cast<u16>(r[13]) << 8));

    u32 raw = static_cast<u32>(wButtons);
    if (wButtons & kPadGuide) raw |= RAW_HOME;
    if (n > 19u) {
        if (r[19] & 0x08u) raw |= (1u << 20); // paddle izquierdo L4
        if (r[19] & 0x04u) raw |= (1u << 21); // paddle derecho R4
    }

    memset(&pad, 0, sizeof(pad));
    pad.rawOrder = HID_RAW_ORDER_XINPUT;
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = r[4];
    pad.rightTrigger = r[5];
    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = rx;
    pad.rightY = ry;
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Flydigi Vader/Apex DInput por USB (interfaz vendor 2). El reporte V1 ocupa
// 32 bytes; los ejes y botones son los documentados por SDL/OpenJoystickDriver:
//   data[9]  = hat + A/B/Back/X, data[10] = Y/Start/LB/RB/L3/R3,
//   data[8]  bit 0x08 = Home/Guide,
//   data[17/19] = stick izquierdo, data[21/22] = stick derecho,
//   data[23/24] = LT/RT.
static bool DecodeFlydigiV1Internal(const u8* r, u16 len, HidPadState& pad) {
    if (!r || len < 25u) return false;
    // Formato V1 (Vader/Apex): Report ID 0x04 + 0xFE, o variante sin ID 0xFE.
    if (!((r[0] == 0x04u && r[1] == 0xFEu) || r[0] == 0xFEu)) return false;

    u16 buttons = 0;
    u32 raw = 0;
    const u8 hatNibble = static_cast<u8>(r[9] & 0x0Fu);
    u8 hat = 0xFF;
    switch (hatNibble) {
        case 0x01u: hat = 0; break; // arriba
        case 0x03u: hat = 1; break; // arriba-derecha
        case 0x02u: hat = 2; break; // derecha
        case 0x06u: hat = 3; break; // abajo-derecha
        case 0x04u: hat = 4; break; // abajo
        case 0x0Cu: hat = 5; break; // abajo-izquierda
        case 0x08u: hat = 6; break; // izquierda
        case 0x09u: hat = 7; break; // arriba-izquierda
        default: hat = 0xFF; break;
    }
    if (hat != 0xFF) ApplyDpadState(hat, buttons, hat);

    if (r[9] & 0x10u) { buttons |= kPadA;    raw |= RAW_CROSS; }
    if (r[9] & 0x20u) { buttons |= kPadB;    raw |= RAW_CIRCLE; }
    if (r[9] & 0x40u) { buttons |= kPadBack; raw |= RAW_SELECT; }
    if (r[9] & 0x80u) { buttons |= kPadX;    raw |= RAW_SQUARE; }
    if (r[10] & 0x01u) { buttons |= kPadY;    raw |= RAW_TRIANGLE; }
    if (r[10] & 0x02u) { buttons |= kPadStart; raw |= RAW_START; }
    if (r[10] & 0x04u) { buttons |= kPadLB;    raw |= RAW_L1; }
    if (r[10] & 0x08u) { buttons |= kPadRB;    raw |= RAW_R1; }
    if (r[10] & 0x40u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (r[10] & 0x80u) { buttons |= kPadRThumb; raw |= RAW_R3; }
    if (r[8] & 0x08u)  { buttons |= kPadGuide; raw |= RAW_HOME; }

    // Botones extra M1-M4 y C/Z: se exponen como bits crudos 20..25 para que
    // el asistente de mapeo pueda capturarlos. Los bits 16..19 son la cruceta.
    if (r[7] & 0x04u) raw |= (1u << 20); // M1
    if (r[7] & 0x08u) raw |= (1u << 21); // M2
    if (r[7] & 0x10u) raw |= (1u << 22); // M3
    if (r[7] & 0x20u) raw |= (1u << 23); // M4
    if (r[7] & 0x01u) raw |= (1u << 24); // C
    if (r[7] & 0x02u) raw |= (1u << 25); // Z

    const short lx = ScaleCentered(r[17], 0, 255);
    const short ly = InvertAxis(ScaleCentered(r[19], 0, 255));
    const short rx = ScaleCentered(r[21], 0, 255);
    const short ry = InvertAxis(ScaleCentered(r[22], 0, 255));
    const u8 lt = r[23];
    const u8 rt = r[24];
    if (lt > 32u) raw |= RAW_L2;
    if (rt > 32u) raw |= RAW_R2;

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = rx;
    pad.rightY = ry;
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Flydigi Vader 4 Pro por Bluetooth (BLE/HOGP, D7D7:0041). Reporte 0x01 de 15
// bytes. El descriptor HID de algunos firmwares no expone Home; se lee de
// offset 12 (0x80). Los sticks son de 8 bits con signo (Y negativa = arriba).
// Uso principal: respaldo si el Report Map no esta disponible. Cuando el mapa
// esta disponible se decodifica con el descriptor y solo se superpone Home.
static bool DecodeFlydigiBleInternal(const u8* r, u16 len, HidPadState& pad) {
    if (!r || len < 13u) return false;
    if (r[0] != 0x01u) return false;

    u16 buttons = 0;
    u32 raw = 0;
    const u8 d = static_cast<u8>(r[9] & 0x0Fu);
    u8 hat = 0xFF;
    if (d >= 1u && d <= 8u) {
        hat = static_cast<u8>(d - 1u);
        ApplyDpadState(hat, buttons, hat);
    }
    // OJD: 0x10 A, 0x20 B, 0x40 X, 0x80 Y.
    if (r[9] & 0x10u) { buttons |= kPadA; raw |= RAW_CROSS; }
    if (r[9] & 0x20u) { buttons |= kPadB; raw |= RAW_CIRCLE; }
    if (r[9] & 0x40u) { buttons |= kPadX; raw |= RAW_SQUARE; }
    if (r[9] & 0x80u) { buttons |= kPadY; raw |= RAW_TRIANGLE; }
    // Byte 10: botones auxiliares. El mapa del descriptor manda cuando existe;
    // este es el respaldo habitual de los gamepads de 15 bytes.
    if (r[10] & 0x01u) { buttons |= kPadLB;    raw |= RAW_L1; }
    if (r[10] & 0x02u) { buttons |= kPadRB;    raw |= RAW_R1; }
    if (r[10] & 0x04u) { raw |= RAW_L2; }
    if (r[10] & 0x08u) { raw |= RAW_R2; }
    if (r[10] & 0x10u) { buttons |= kPadBack;  raw |= RAW_SELECT; }
    if (r[10] & 0x20u) { buttons |= kPadStart; raw |= RAW_START; }
    if (r[10] & 0x40u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (r[10] & 0x80u) { buttons |= kPadRThumb; raw |= RAW_R3; }
    if (r[12] & 0x80u) { buttons |= kPadGuide; raw |= RAW_HOME; }

    const short lx = ScaleCentered(static_cast<signed char>(r[1]), -128, 127);
    const short ly = InvertAxis(ScaleCentered(static_cast<signed char>(r[2]), -128, 127));
    const short rx = ScaleCentered(static_cast<signed char>(r[3]), -128, 127);
    const short ry = InvertAxis(ScaleCentered(static_cast<signed char>(r[4]), -128, 127));
    u8 lt = r[5];
    u8 rt = r[6];
    if ((r[10] & 0x04u) && lt < 200u) lt = 255u;
    if ((r[10] & 0x08u) && rt < 200u) rt = 255u;

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = rx;
    pad.rightY = ry;
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Xbox One / Series X|S GIP USB (0xFF/0x47/0xD0): comando 0x20 (min 18 bytes).
static bool DecodeXboxGipInternal(const u8* report, u16 len, HidPadState& pad) {
    if (!report || len < 18u) return false;
    if (report[0] != 0x20u) return false;

    const u8 b4 = report[4];
    const u8 b5 = report[5];
    u16 buttons = 0u;
    if (b4 & 0x04u) buttons |= kPadStart;
    if (b4 & 0x08u) buttons |= kPadBack;
    if (b4 & 0x10u) buttons |= kPadA;
    if (b4 & 0x20u) buttons |= kPadB;
    if (b4 & 0x40u) buttons |= kPadX;
    if (b4 & 0x80u) buttons |= kPadY;

    if (b5 & 0x10u) buttons |= kPadLB;
    if (b5 & 0x20u) buttons |= kPadRB;
    if (b5 & 0x40u) buttons |= kPadLThumb;
    if (b5 & 0x80u) buttons |= kPadRThumb;

    u8 hat = 0xFFu;
    ApplyDpadBits((b5 & 0x01u) != 0u, (b5 & 0x02u) != 0u,
                  (b5 & 0x04u) != 0u, (b5 & 0x08u) != 0u,
                  buttons, hat);

    const u16 ltRaw = static_cast<u16>(static_cast<u16>(report[6]) | (static_cast<u16>(report[7]) << 8));
    const u16 rtRaw = static_cast<u16>(static_cast<u16>(report[8]) | (static_cast<u16>(report[9]) << 8));
    const u8 lt = static_cast<u8>((ltRaw >> 2) > 255u ? 255u : (ltRaw >> 2));
    const u8 rt = static_cast<u8>((rtRaw >> 2) > 255u ? 255u : (rtRaw >> 2));

    memset(&pad, 0, sizeof(pad));
    pad.rawOrder = HID_RAW_ORDER_GIP;
    pad.buttons = buttons;
    pad.rawButtons = static_cast<u32>(b4) | (static_cast<u32>(b5) << 8);
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX  = static_cast<short>(static_cast<u16>(report[10]) | (static_cast<u16>(report[11]) << 8));
    pad.leftY  = static_cast<short>(static_cast<u16>(report[12]) | (static_cast<u16>(report[13]) << 8));
    pad.rightX = static_cast<short>(static_cast<u16>(report[14]) | (static_cast<u16>(report[15]) << 8));
    pad.rightY = static_cast<short>(static_cast<u16>(report[16]) | (static_cast<u16>(report[17]) << 8));
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Xbox Clasica nativa (XID, USB clase 0x58/0x42): reporte de 20 bytes.
// [0]=0x00 [1]=0x14 [2]=dpad/start/back/sticks [4..9]=A,B,X,Y,Black,White
// [10]=LT [11]=RT [12..19]=ejes signed LE. Y positivo = arriba.
bool DecodeXboxXidInternal(const u8* r, u16 len, HidPadState& pad) {
    if (!r || len < 20u) return false;
    if (r[0] != 0x00u || r[1] != 0x14u) return false;

    const u8 d = r[2];
    u16 buttons = 0u;
    u32 raw = 0u;
    u8 hat = 0xFFu;
    ApplyDpadBits((d & 0x01u) != 0u, (d & 0x02u) != 0u,
                  (d & 0x04u) != 0u, (d & 0x08u) != 0u,
                  buttons, hat);
    if (d & 0x10u) { buttons |= kPadStart;  raw |= RAW_START; }
    if (d & 0x20u) { buttons |= kPadBack;   raw |= RAW_SELECT; }
    if (d & 0x40u) { buttons |= kPadLThumb; raw |= RAW_L3; }
    if (d & 0x80u) { buttons |= kPadRThumb; raw |= RAW_R3; }

    if (r[4] >= 0x40u) { buttons |= kPadA; raw |= RAW_CROSS; }
    if (r[5] >= 0x40u) { buttons |= kPadB; raw |= RAW_CIRCLE; }
    if (r[6] >= 0x40u) { buttons |= kPadX; raw |= RAW_SQUARE; }
    if (r[7] >= 0x40u) { buttons |= kPadY; raw |= RAW_TRIANGLE; }
    if (r[8] >= 0x40u) { buttons |= kPadRB; raw |= RAW_R1; } // Black
    if (r[9] >= 0x40u) { buttons |= kPadLB; raw |= RAW_L1; } // White

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = r[10];
    pad.rightTrigger = r[11];
    pad.leftX  = static_cast<short>(static_cast<u16>(r[12]) | (static_cast<u16>(r[13]) << 8));
    pad.leftY  = static_cast<short>(static_cast<u16>(r[14]) | (static_cast<u16>(r[15]) << 8));
    pad.rightX = static_cast<short>(static_cast<u16>(r[16]) | (static_cast<u16>(r[17]) << 8));
    pad.rightY = static_cast<short>(static_cast<u16>(r[18]) | (static_cast<u16>(r[19]) << 8));
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Wii Remote (Bluetooth Classic HID): reportes 0x30..0x37.
// Botones: (r[1]<<8) | r[2]; A=0x0008, B=0x0004, 1=0x0002, 2=0x0001,
// Minus=0x0010, Home=0x0080, Left/Right/Down/Up=0x0100/0x0200/0x0400/0x0800,
// Plus=0x1000. Nunchuk (report 0x32/0x35) en el bloque de extension.
bool DecodeWiiRemoteInternal(const u8* r, u16 len, HidPadState& pad) {
    if (!r || len < 3u) return false;
    const u8 rid = r[0];
    if (rid != 0x30u && rid != 0x31u && rid != 0x32u && rid != 0x33u &&
        rid != 0x34u && rid != 0x35u && rid != 0x36u && rid != 0x37u) {
        return false;
    }

    const u16 b = static_cast<u16>((static_cast<u16>(r[1]) << 8) |
                   static_cast<u16>(r[2]));
    u16 buttons = 0u;
    u32 raw = 0u;
    u8 hat = 0xFFu;
    const bool up    = (b & 0x0800u) != 0u;
    const bool down  = (b & 0x0400u) != 0u;
    const bool left  = (b & 0x0100u) != 0u;
    const bool right = (b & 0x0200u) != 0u;
    ApplyDpadBits(up, down, left, right, buttons, hat);

    if (b & 0x0008u) { buttons |= kPadA; raw |= RAW_CROSS; }
    if (b & 0x0004u) { buttons |= kPadB; raw |= RAW_CIRCLE; }
    if (b & 0x0002u) { buttons |= kPadX; raw |= RAW_SQUARE; }   // 1
    if (b & 0x0001u) { buttons |= kPadY; raw |= RAW_TRIANGLE; } // 2
    if (b & 0x0010u) { buttons |= kPadBack; raw |= RAW_SELECT; } // Minus
    if (b & 0x1000u) { buttons |= kPadStart; raw |= RAW_START; } // Plus
    if (b & 0x0080u) { buttons |= kPadGuide; raw |= RAW_HOME; }  // Home

    // Sin Nunchuk, la cruceta tambien mueve el stick izquierdo para que
    // los juegos que solo leen analogico respondan.
    short lx = 0;
    short ly = 0;
    if (left)  lx = -30000;
    if (right) lx =  30000;
    if (up)    ly =  30000;
    if (down)  ly = -30000;

    // 0x32 lleva la extension tras los botones; 0x35 incluye antes acelerometro.
    int extOff = -1;
    if (rid == 0x32u) extOff = 3;
    if (rid == 0x35u) extOff = 6;
    if (extOff > 0 && len >= static_cast<u16>(extOff + 6)) {
        const u8* e = r + extOff;
        const bool allFF = (e[0] == 0xFFu && e[1] == 0xFFu && e[2] == 0xFFu &&
                            e[3] == 0xFFu && e[4] == 0xFFu && e[5] == 0xFFu);
        const bool all00 = (e[0] == 0x00u && e[1] == 0x00u && e[2] == 0x00u &&
                            e[3] == 0x00u && e[4] == 0x00u && e[5] == 0x00u);
        if (!allFF && !all00) {
            lx = ScaleByteAxis(e[0]);
            ly = ScaleByteAxis(e[1]);
            if ((e[5] & 0x02u) == 0u) { buttons |= kPadLB; raw |= RAW_L1; } // C
            if ((e[5] & 0x01u) == 0u) { buttons |= kPadRB; raw |= RAW_R1; } // Z
        }
    }

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = 0;
    pad.rightY = 0;
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

// Xbox One S / Series X|S Bluetooth Classic HID: report 0x01 (min 16 bytes, data[] sin report ID).
static bool DecodeXboxBtInternal(const u8* data, u16 dataLen, HidPadState& pad) {
    if (!data || dataLen < 15u) return false;

    const u16 ux = static_cast<u16>(static_cast<u16>(data[0]) | (static_cast<u16>(data[1]) << 8));
    const u16 uy = static_cast<u16>(static_cast<u16>(data[2]) | (static_cast<u16>(data[3]) << 8));
    const u16 urx = static_cast<u16>(static_cast<u16>(data[4]) | (static_cast<u16>(data[5]) << 8));
    const u16 ury = static_cast<u16>(static_cast<u16>(data[6]) | (static_cast<u16>(data[7]) << 8));

    const short lx = static_cast<short>(ux ^ 0x8000u);
    const short sy = static_cast<short>(uy ^ 0x8000u);
    const short ly = (sy == -32768) ? 32767 : static_cast<short>(-sy);
    const short rx = static_cast<short>(urx ^ 0x8000u);
    const short sry = static_cast<short>(ury ^ 0x8000u);
    const short ry = (sry == -32768) ? 32767 : static_cast<short>(-sry);

    const u16 ltRaw = static_cast<u16>(static_cast<u16>(data[8]) | (static_cast<u16>(data[9]) << 8));
    const u16 rtRaw = static_cast<u16>(static_cast<u16>(data[10]) | (static_cast<u16>(data[11]) << 8));
    const u8 lt = static_cast<u8>((ltRaw >> 2) > 255u ? 255u : (ltRaw >> 2));
    const u8 rt = static_cast<u8>((rtRaw >> 2) > 255u ? 255u : (rtRaw >> 2));

    u16 buttons = 0u;
    u8 hat = 0xFFu;
    const u8 hatVal = static_cast<u8>(data[12] & 0x0Fu);
    if (hatVal >= 1u && hatVal <= 8u) {
        ApplyDpadState(static_cast<int>(hatVal - 1u), buttons, hat);
    }

    const u8 b0 = data[13];
    const u8 b1 = data[14];
    if (b0 & 0x01u) buttons |= kPadA;
    if (b0 & 0x02u) buttons |= kPadB;
    if (b0 & 0x08u) buttons |= kPadX;
    if (b0 & 0x10u) buttons |= kPadY;
    if (b0 & 0x40u) buttons |= kPadLB;
    if (b0 & 0x80u) buttons |= kPadRB;

    if (b1 & 0x04u) buttons |= kPadBack;
    if (b1 & 0x08u) buttons |= kPadStart;
    if (b1 & 0x10u) buttons |= kPadGuide;
    if (b1 & 0x20u) buttons |= kPadLThumb;
    if (b1 & 0x40u) buttons |= kPadRThumb;
    if (dataLen >= 16u && (data[15] & 0x01u) != 0u) buttons |= kPadBack;

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = static_cast<u32>(b0) | (static_cast<u32>(b1) << 8);
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = rx;
    pad.rightY = ry;
    pad.hat = hat;
    pad.battery = 0xFF;
    pad.valid = 1;
    return true;
}

u8 ReportIdOf(const HidDeviceInfo& info, const u8* report, u16 len, const u8*& data, u16& dataLen) {
    if (!report || len == 0) return 0xFF;
    if (info.hasReportIds) {
        if (len < 2) return 0xFF;
        data = report + 1;
        dataLen = static_cast<u16>(len - 1);
        return report[0];
    }
    data = report;
    dataLen = len;
    return 0;
}

} // namespace

// Envoltorios publicos para el camino BLE/HOGP (ble_hogp.cpp).
void Hid_ReadAxes(const HidDeviceInfo& info, const u8* report, u16 len, HidAxes& io) {
    const u8* data = NULL;
    u16 dataLen = 0;
    const u8 rid = ReportIdOf(info, report, len, data, dataLen);
    if (rid == 0xFF || !data || dataLen == 0) return;
    const int maxBytes = (dataLen < HID_MAX_REPORT_BYTES) ? static_cast<int>(dataLen) : HID_MAX_REPORT_BYTES;

    for (int i = 0; i < info.fieldCount && i < HID_MAX_FIELDS; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0 || f.reportId != rid) continue;
        if (f.flags & (HID_FIELD_CONSTANT | HID_FIELD_ARRAY)) continue;
        if (f.bitSize == 0 || f.bitSize > 32) continue;
        if ((f.bitOffset + f.bitSize + 7) / 8 > maxBytes) continue;
        int axis = -1;
        if (f.usagePage == 0x01u && f.usage >= 0x30u && f.usage <= 0x37u) {
            axis = static_cast<int>(f.usage - 0x30u);
        } else if (f.usagePage == 0x02u) {
            if (f.usage == 0xC8u) axis = HID_AXIS_STEERING;
            else if (f.usage == 0xC4u) axis = HID_AXIS_ACCEL;
            else if (f.usage == 0xC5u) axis = HID_AXIS_BRAKE;
            else if (f.usage == 0xC6u) axis = HID_AXIS_CLUTCH;
        }
        if (axis < 0 || f.logicalMax <= f.logicalMin) continue;
        const u32 raw = GetBits(data, f.bitOffset, f.bitSize);
        io.value[axis] = (f.logicalMin < 0) ? SignExtend(raw, f.bitSize) : static_cast<int>(raw);
        io.lo[axis] = f.logicalMin;
        io.hi[axis] = f.logicalMax;
        io.mask |= 1u << axis;
    }
}

bool DecodeSteamControllerReport(const u8* report, u16 len, HidPadState& pad) {
    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    info.kind = HID_KIND_GAMEPAD;
    info.family = HID_FAMILY_STEAM;
    info.brand = HID_BRAND_VALVE;
    info.model = HID_MODEL_STEAM_CONTROLLER;
    info.vid = 0x28DEu;
    info.pid = 0x1102u;
    return Hid_DecodeGamepad(info, report, len, pad);
}

static short SteamBleS16(const u8* p) {
    return static_cast<short>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}
static void SteamBlePut16(u8* p, short v) {
    const u16 u = static_cast<u16>(v);
    p[0] = static_cast<u8>(u & 0xFFu);
    p[1] = static_cast<u8>((u >> 8) & 0xFFu);
}

static bool SteamBleParseState(SteamBleState& st, const u8* buf, u16 len, HidPadState& pad) {
    if (!buf || len < 2u) return false;
    if ((buf[0] & 0x0Fu) != 0x04u) return false; // k_EBLEReportState
    const u16 mask = static_cast<u16>((buf[0] & 0xF0u) | (static_cast<u16>(buf[1]) << 8));
    const u8* p = buf + 2;
    const u8* end = buf + len;
#define STEAM_BLE_NEED(n) do { if (!p || p + (n) > end) return false; } while (0)
    if (mask & 0x0010u) { STEAM_BLE_NEED(3); memcpy(st.buttons, p, 3); p += 3; }
    if (mask & 0x0020u) { STEAM_BLE_NEED(2); st.trigL = p[0]; st.trigR = p[1]; p += 2; }
    if (mask & 0x0040u) { STEAM_BLE_NEED(3); p += 3; }
    if (mask & 0x0080u) { STEAM_BLE_NEED(4); st.lx = SteamBleS16(p); st.ly = SteamBleS16(p + 2); p += 4; }
    if (mask & 0x0100u) { STEAM_BLE_NEED(4); p += 4; }
    if (mask & 0x0200u) { STEAM_BLE_NEED(4); st.rx = SteamBleS16(p); st.ry = SteamBleS16(p + 2); p += 4; }
    // IMU/trackpad extras opcionales: no se usan, pero se validan longitudes.
    if (mask & 0x0400u) { STEAM_BLE_NEED(6); p += 6; }
    if (mask & 0x0800u) { STEAM_BLE_NEED(6); p += 6; }
    if (mask & 0x1000u) { STEAM_BLE_NEED(8); p += 8; }
#undef STEAM_BLE_NEED

    u8 stdRep[64];
    memset(stdRep, 0, sizeof(stdRep));
    stdRep[0] = 0x01u; stdRep[1] = 0x00u; stdRep[2] = 0x01u; stdRep[3] = 60u;
    stdRep[8]  = st.buttons[0];
    stdRep[9]  = st.buttons[1];
    stdRep[10] = st.buttons[2];
    stdRep[11] = st.trigL;
    stdRep[12] = st.trigR;
    SteamBlePut16(stdRep + 16, st.lx);
    SteamBlePut16(stdRep + 18, st.ly);
    SteamBlePut16(stdRep + 20, st.rx);
    SteamBlePut16(stdRep + 22, st.ry);
    return DecodeSteamController(stdRep, sizeof(stdRep), pad);
}

bool SteamBle_HandleReport(SteamBleState& st, const u8* report, u16 len, HidPadState& pad) {
    if (!report || len < 20u || report[0] != 0x03u) return false;
    const u8 hdr = report[1];
    if ((hdr & 0x80u) == 0u) return false; // REPORT_SEGMENT_DATA_FLAG
    const u8 seg = static_cast<u8>(hdr & 0x07u);
    if (seg != st.expectedSeg) {
        st.expectedSeg = 0;
        if (seg != 0u) return false;
    }
    if (static_cast<u32>(seg) * 18u + 18u > sizeof(st.buf)) return false;
    memcpy(st.buf + static_cast<u32>(seg) * 18u, report + 2, 18u);
    if ((hdr & 0x40u) != 0u) { // REPORT_SEGMENT_LAST_FLAG
        st.expectedSeg = 0;
        return SteamBleParseState(st, st.buf, static_cast<u16>((seg + 1u) * 18u), pad);
    }
    st.expectedSeg = static_cast<u8>(seg + 1u);
    return false;
}

bool DecodeXboxGip(const u8* report, u16 len, HidPadState& pad) {
    return DecodeXboxGipInternal(report, len, pad);
}

bool DecodeXboxBt(const u8* data, u16 dataLen, HidPadState& pad) {
    return DecodeXboxBtInternal(data, dataLen, pad);
}

bool DecodeFlydigiBle(const u8* report, u16 len, HidPadState& pad) {
    return DecodeFlydigiBleInternal(report, len, pad);
}

bool DecodeXboxXid(const u8* report, u16 len, HidPadState& pad) {
    return DecodeXboxXidInternal(report, len, pad);
}

bool DecodeWiiRemote(const u8* report, u16 len, HidPadState& pad) {
    return DecodeWiiRemoteInternal(report, len, pad);
}

void Hid_ButtonOutput(const HidDeviceInfo& info, int raw, u16& buttons, u8& lt, u8& rt) {
    buttons = 0u;
    lt = rt = 0u;
    if (raw < 0 || raw > 31) return;
    const u32 bit = 1u << raw;
    if (info.family == HID_FAMILY_GENERIC && info.fieldCount > 0u) {
        const int layout = DetectLayout(info);
        buttons = MapButtons(bit, layout);
        TriggerButtons(bit, layout, lt, rt);
        return;
    }
    static const u16 kFixed[16] = { kPadA, kPadB, kPadX, kPadY, kPadLB, kPadRB, 0u, 0u, kPadBack, kPadStart,
                                    kPadLThumb, kPadRThumb, kPadGuide, 0u, kPadGuide, 0u };
    static const u16 kXboxBt[16] = { kPadA, kPadB, 0u, kPadX, kPadY, 0u, kPadLB, kPadRB, 0u, 0u, kPadBack, kPadStart,
                                     kPadGuide, kPadLThumb, kPadRThumb, 0u };
    if (raw > 15) return;
    const bool xb = info.family == HID_FAMILY_XBOX_BT;
    buttons = xb ? kXboxBt[raw] : kFixed[raw];
    if (!xb && raw == 6) lt = 255u;
    if (!xb && raw == 7) rt = 255u;
}

u32 Hid_RawWithDpad(const HidPadState& pad) {
    return RawWithDpadInternal(pad);
}

bool Hid_DecodeXiaomiBt(const u8* report, u16 len, HidPadState& pad) {
    // Xiaomi Mi Gamepad por Bluetooth. El reporte de entrada tiene 21 bytes:
    //   [0]=0x04, [1..2]=botones, [4]=D-Pad, [5..8]=sticks,
    //   [11]=LT, [12]=RT, [19]=bateria, [20]&1=boton MI/Guide.
    if (!report || len < 21u || report[0] != 0x04u) return false;
    u16 buttons = 0u;
    u32 raw = 0u;
    u8 hat = 0xFFu;
    const u8 b1 = report[1];
    const u8 b2 = report[2];
    if (b1 & 0x01u) { buttons |= kPadA;       raw |= 1u << 0; }
    if (b1 & 0x02u) { buttons |= kPadB;       raw |= 1u << 1; }
    if (b1 & 0x08u) { buttons |= kPadX;       raw |= 1u << 2; }
    if (b1 & 0x10u) { buttons |= kPadY;       raw |= 1u << 3; }
    if (b1 & 0x40u) { buttons |= kPadLB;      raw |= 1u << 4; }
    if (b1 & 0x80u) { buttons |= kPadRB;      raw |= 1u << 5; }
    if (b2 & 0x04u) { buttons |= kPadBack;    raw |= 1u << 6; }
    if (b2 & 0x08u) { buttons |= kPadStart;   raw |= 1u << 7; }
    if (b2 & 0x20u) { buttons |= kPadLThumb;  raw |= 1u << 8; }
    if (b2 & 0x40u) { buttons |= kPadRThumb;  raw |= 1u << 9; }
    if (report[20] & 0x01u) { buttons |= kPadGuide; raw |= 1u << 10; }

    int dpDir = -1;
    if (report[4] <= 7u) dpDir = static_cast<int>(report[4]);
    ApplyDpadState(dpDir, buttons, hat);

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = report[11];
    pad.rightTrigger = report[12];
    pad.leftX = ScaleByteAxis(report[5]);
    pad.leftY = InvertAxis(ScaleByteAxis(report[6]));
    pad.rightX = ScaleByteAxis(report[7]);
    pad.rightY = InvertAxis(ScaleByteAxis(report[8]));
    pad.hat = hat;
    pad.battery = (report[19] <= 100u) ? report[19] : 0xFFu;
    pad.valid = 1u;
    return true;
}

bool Hid_DecodeGamepad(const HidDeviceInfo& info, const u8* report, u16 len,
                       HidPadState& pad) {
    if (info.family == HID_FAMILY_STEAM) {
        return DecodeSteamController(report, len, pad);
    }
    // Paquete XInput empaquetado en HID: 00 14 ... (o Report ID 0x01 delante).
    // Es la firma real de clones/receptores 045E:028E por HID (Fantech WGP12,
    // iPega) y del Flydigi Direwolf 4 V2. Se decodifica por layout real aunque
    // el descriptor HID del clon sea incorrecto o generico.
    if (report &&
        ((len >= 14u && report[0] == 0x00u && report[1] == 0x14u) ||
         (len >= 21u && report[0] == 0x01u && report[1] == 0x00u && report[2] == 0x14u))) {
        if (info.family == HID_FAMILY_FLYDIGI) {
            return DecodeFlydigiV2Internal(report, len, pad);
        }
        if (DecodeXInput(report, len, pad)) return true;
    }
    // DS4 por Bluetooth: el Report ID 0x11 (extendido, 78 bytes) es una
    // firma inequivoca. Aunque el SDP haya dejado familia GENERIC o el
    // descriptor del clon sea incompleto, se decodifica con el layout PS4
    // real (base +2) en lugar de caer al fallback generico Android.
    if (info.family == HID_FAMILY_GENERIC && report && len >= 10u &&
        report[0] == 0x11u) {
        if (DecodePs4(report + 1, static_cast<u16>(len - 1u), 0x11u, pad, 0u)) {
            return true;
        }
    }
    if (info.family == HID_FAMILY_XINPUT) {
        return DecodeXInput(report, len, pad);
    }
    if (info.family == HID_FAMILY_XBOX_GIP) {
        return DecodeXboxGipInternal(report, len, pad);
    }
    if (info.family == HID_FAMILY_XBOX_XID) {
        return DecodeXboxXidInternal(report, len, pad);
    }
    if (info.family == HID_FAMILY_WII_REMOTE) {
        return DecodeWiiRemoteInternal(report, len, pad);
    }
    if (info.family == HID_FAMILY_FLYDIGI) {
        if (DecodeFlydigiV2Internal(report, len, pad)) return true;
        if (report && len >= 25u && (report[0] == 0x04u || report[0] == 0xFEu)) {
            if (DecodeFlydigiV1Internal(report, len, pad)) return true;
        }
        // El reporte BLE (15 bytes) solo se decodifica aqui si no hay Report
        // Map del descriptor; si el descriptor existe se usa mas abajo para
        // no pisar botones/ejes que el mapa conoce mejor.
        if (report && len >= 13u && report[0] == 0x01u && info.fieldCount == 0u) {
            if (DecodeFlydigiBleInternal(report, len, pad)) return true;
        }
    }

    // Microsoft: usar el layout nativo (ejes signed con Y positivo arriba)
    // antes del decodificador generico, que negaria Y por convencion HID.
    if (info.vid == 0x045Eu && report && len >= 2u) {
        if (DecodeXInput(report, len, pad)) return true;
        if (report[0] == 0x20u) {
            if (DecodeXboxGipInternal(report, len, pad)) return true;
        }
        if (report[0] == 0x01u && len >= 16u) {
            if (DecodeXboxBtInternal(report + 1, static_cast<u16>(len - 1u), pad)) return true;
        }
    }

    const u8 hatBase = Hid_HatBase(info);

    // Familias conocidas pueden llegar sin descriptor HID previo (por ejemplo BT sin SDP):
    // inspeccionar report[0] directamente sin depender de hasReportIds.
    // Nota (#45): clones ShanWan 2563:0575 tienen descriptor HID estandar sin
    // report IDs (reportIds=0, 19 B) donde pulsar Square/X pone report[0]=0x01.
    // No activar DecodePs3 (49 B) en reportes cortos sin report IDs.
    if (report && len >= 2u) {
        if (info.family == HID_FAMILY_PS3 && report[0] == 0x01u &&
            (info.hasReportIds != 0u || info.fieldCount == 0u || len >= 49u)) {
            if (DecodePs3(report + 1, static_cast<u16>(len - 1u), pad)) return true;
        } else if (info.family == HID_FAMILY_PS4 && (report[0] == 0x01u || report[0] == 0x11u)) {
            if (DecodePs4(report + 1, static_cast<u16>(len - 1u), report[0], pad, hatBase)) return true;
        } else if (info.family == HID_FAMILY_PS5 && (report[0] == 0x01u || report[0] == 0x31u)) {
            if (DecodePs5(report + 1, static_cast<u16>(len - 1u), report[0], pad, hatBase)) return true;
        } else if (info.family == HID_FAMILY_SWITCH_PRO) {
            // Paquetes de control/handshake USB (0x81) y respuestas de subcomando
            // (0x21) no son reportes de mando: ignorarlos sin caer al generico.
            if (report[0] == 0x81u || report[0] == 0x21u) return false;
            if (report[0] == 0x30u) {
                if (DecodeSwitchPro(report + 1, static_cast<u16>(len - 1u), pad)) return true;
            }
        } else if (info.family == HID_FAMILY_GAMECUBE && report[0] == 0x21u) {
            if (DecodeGameCube(report + 1, static_cast<u16>(len - 1u), pad)) return true;
        } else if (info.family == HID_FAMILY_XBOX_BT && report[0] == 0x01u) {
            if (DecodeXboxBtInternal(report + 1, static_cast<u16>(len - 1u), pad)) return true;
        }
    }

    const u8* data = NULL;
    u16 dataLen = 0;
    const u8 rid = ReportIdOf(info, report, len, data, dataLen);
    if (rid == 0xFF || !data || dataLen == 0) return false;

    // Si el reporte no corresponde a ningun campo declarado para ese Report ID
    // (p. ej. un HID compuesto enviando su reporte de teclado), no tocar el
    // estado del mando: convertirlo en "todo suelto" hacia parpadear botones.
    bool anyField = false;
    for (int i = 0; i < info.fieldCount; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0 || f.reportId != rid) continue;
        if (f.flags & HID_FIELD_CONSTANT) continue;
        anyField = true;
        break;
    }
    if (!anyField) return false;

    AxisCollect a;
    CollectFields(info, data, dataLen, rid, a);

    const int layout = DetectLayout(info);
    const u16 mapped = MapButtons(a.buttons, layout);
    pad.buttons = mapped;
    pad.rawButtons = a.buttons;
    pad.leftTrigger = 0;
    pad.rightTrigger = 0;

    // Sticks y gatillos. Cuando el mando expone los 4 ejes (Z/Rz y Rx/Ry),
    // decidimos cual pareja es el stick derecho mirando el estado en reposo:
    // el stick esta centrado y el gatillo esta al minimo. Se cachea por
    // VID/PID para que no cambie si el usuario esta moviendo el mando.
    short lx = 0, ly = 0, rx = 0, ry = 0;
    if (a.hasX) lx = static_cast<short>(ScaleCentered(a.x, a.xMin, a.xMax));
    if (a.hasY) ly = InvertAxis(ScaleCentered(a.y, a.yMin, a.yMax));

    const u8 axisMode = DecideAxisLayout(info, a);
    if (axisMode == 2) {
        // Android/clones PS: Rx/Ry = stick derecho, Z/Rz = gatillos.
        if (a.hasRx) rx = static_cast<short>(ScaleCentered(a.rx, a.rxMin, a.rxMax));
        if (a.hasRy) ry = InvertAxis(ScaleCentered(a.ry, a.ryMin, a.ryMax));
        if (a.hasZ && !a.hasBrake)  pad.leftTrigger  = static_cast<u8>(ScaleUnsigned(a.z, a.zMin, a.zMax));
        if (a.hasRz && !a.hasAccel) pad.rightTrigger = static_cast<u8>(ScaleUnsigned(a.rz, a.rzMin, a.rzMax));
    } else {
        // Clasico Xbox/HID: Z/Rz = stick derecho, Rx/Ry = gatillos.
        if (a.hasZ) {
            if (!a.hasRz && !a.hasRx && !a.hasRy) {
                // DirectInput de 3 ejes: Z suele ser el gatillo combinado
                // (centro = suelto, hacia un lado = LT, hacia el otro = RT).
                rx = 0;
                const int zc = ScaleCentered(a.z, a.zMin, a.zMax);
                if (zc > 1024) {
                    pad.leftTrigger = static_cast<u8>((zc * 255) / 32767);
                } else if (zc < -1024) {
                    pad.rightTrigger = static_cast<u8>(((-zc) * 255) / 32767);
                }
            } else {
                rx = static_cast<short>(ScaleCentered(a.z, a.zMin, a.zMax));
            }
        }
        if (a.hasRz) ry = InvertAxis(ScaleCentered(a.rz, a.rzMin, a.rzMax));
        if (!a.hasRz && a.hasRx && !a.hasRy) {
            // Variante Z + Rx como stick derecho.
            ry = InvertAxis(ScaleCentered(a.rx, a.rxMin, a.rxMax));
        } else {
            if (a.hasRx && !a.hasBrake) pad.leftTrigger  = static_cast<u8>(ScaleUnsigned(a.rx, a.rxMin, a.rxMax));
            if (a.hasRy && !a.hasAccel) pad.rightTrigger = static_cast<u8>(ScaleUnsigned(a.ry, a.ryMin, a.ryMax));
        }
    }
    if (a.hasBrake) pad.leftTrigger  = static_cast<u8>(ScaleUnsigned(a.brake, a.brakeMin, a.brakeMax));
    if (a.hasAccel) pad.rightTrigger = static_cast<u8>(ScaleUnsigned(a.accel, a.accelMin, a.accelMax));

    pad.leftX = lx;
    pad.leftY = ly;
    pad.rightX = rx;
    pad.rightY = ry;

    u16 buttons = pad.buttons;
    u8 lt = pad.leftTrigger;
    u8 rt = pad.rightTrigger;
    TriggerButtons(a.buttons, layout, lt, rt);
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    ApplyHat(a.hatRaw, a.hatMin, a.hatMax, pad.hat, buttons);
    if (a.dpadButtons != 0u) { // cruceta declarada como usages 0x90..0x93
        // Tambien en hat: el mapeo y el probador leen la cruceta de ahi.
        if (pad.hat == 0xFFu) {
            u16 same = 0u;
            ApplyDpadBits((a.dpadButtons & kPadDpadUp) != 0u, (a.dpadButtons & kPadDpadDown) != 0u,
                          (a.dpadButtons & kPadDpadLeft) != 0u, (a.dpadButtons & kPadDpadRight) != 0u,
                          same, pad.hat);
        }
        buttons |= a.dpadButtons;
    }
    pad.rawOrder = HID_RAW_ORDER_OWN;
    pad.consumer = static_cast<u8>((a.homeBtn ? 1u : 0u) | (a.backBtn ? 2u : 0u));
    if (a.backBtn) buttons |= kPadBack;
    if (a.homeBtn) {
        buttons |= kPadGuide;
        pad.rawButtons |= RAW_HOME;
    }
    pad.buttons = buttons;

    // Flydigi Vader por Bluetooth (reporte 0x01 de 15 bytes): Home vive en
    // byte 12 (0x80) y suele quedar fuera del Report Map. Se superpone aqui
    // para que tambien funcione por HID clasico y para que el asistente de
    // mapeo vea el boton fisico (RAW_HOME).
    if (info.family == HID_FAMILY_FLYDIGI && report && len >= 13u && report[0] == 0x01u) {
        if ((report[12] & 0x80u) != 0u) {
            buttons |= kPadGuide;
            pad.rawButtons |= RAW_HOME;
        } else {
            buttons = static_cast<u16>(buttons & ~kPadGuide);
            pad.rawButtons &= ~RAW_HOME;
        }
        pad.buttons = buttons;
    }

    pad.battery = 0xFF;
    if (a.hasBatt) pad.battery = static_cast<u8>(ClampI(ScaleUnsigned(a.battRaw, a.battMin, a.battMax), 0, 100));
    pad.valid = 1;
    return true;
}

bool Hid_DecodeKeyboard(const HidDeviceInfo& info, const u8* report, u16 len,
                        HidKeyboardState& kb) {
    if (info.fieldCount == 0) return false;
    const u8* data = NULL;
    u16 dataLen = 0;
    const u8 rid = ReportIdOf(info, report, len, data, dataLen);
    if (rid == 0xFF || !data || dataLen == 0) return false;

    memset(&kb, 0, sizeof(kb));
    u8 keys[6];
    int keyCount = 0;
    bool matched = false;
    const int maxBytes = (dataLen < HID_MAX_REPORT_BYTES) ? static_cast<int>(dataLen) : HID_MAX_REPORT_BYTES;

    for (int i = 0; i < info.fieldCount; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0 || f.reportId != rid) continue;
        if (f.flags & HID_FIELD_CONSTANT) continue;
        if (f.bitSize == 0 || f.bitSize > 32) continue;
        const int byteNeeded = (f.bitOffset + f.bitSize + 7) / 8;
        if (byteNeeded > maxBytes) continue;
        // Solo campos propios de teclado (pagina de uso 0x07 o arrays de usages).
        if (!(f.flags & HID_FIELD_ARRAY) && f.usagePage != 0x07u) continue;
        matched = true;

        if (f.flags & HID_FIELD_ARRAY) {
            for (u32 s = 0; s < 6u; ++s) {
                const u16 off = static_cast<u16>(f.bitOffset + s * f.bitSize);
                if ((off + f.bitSize + 7) / 8 > maxBytes) break;
                const u32 key = GetBits(data, off, f.bitSize);
                if (key >= (u32)f.usageMin && key <= (u32)f.usageMax && key != 0u) {
                    if (keyCount < 6) keys[keyCount++] = static_cast<u8>(key);
                }
            }
        } else if (f.usagePage == 0x07u) {
            const u32 raw = GetBits(data, f.bitOffset, f.bitSize);
            if (raw != 0) {
                if (f.usage >= 0xE0u && f.usage <= 0xE7u) {
                    kb.modifiers |= static_cast<u16>(1u << (f.usage - 0xE0u));
                } else if (f.usage >= 0x04u) {
                    if (keyCount < 6) keys[keyCount++] = static_cast<u8>(f.usage);
                }
            }
        }
    }

    for (int i = 0; i < keyCount; ++i) kb.keys[i] = keys[i];
    kb.keyCount = static_cast<u8>(keyCount);
    kb.lastKey = (keyCount > 0) ? keys[0] : 0;
    kb.valid = 1;
    if (!matched) return false;
    return true;
}

bool Hid_DecodeMouse(const HidDeviceInfo& info, const u8* report, u16 len,
                     HidMouseState& ms) {
    if (info.fieldCount == 0) return false;
    const u8* data = NULL;
    u16 dataLen = 0;
    const u8 rid = ReportIdOf(info, report, len, data, dataLen);
    if (rid == 0xFF || !data || dataLen == 0) return false;

    memset(&ms, 0, sizeof(ms));
    bool matched = false;
    const int maxBytes = (dataLen < HID_MAX_REPORT_BYTES) ? static_cast<int>(dataLen) : HID_MAX_REPORT_BYTES;
    for (int i = 0; i < info.fieldCount; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0 || f.reportId != rid) continue;
        if (f.flags & HID_FIELD_CONSTANT) continue;
        if (f.bitSize == 0 || f.bitSize > 32) continue;
        const int byteNeeded = (f.bitOffset + f.bitSize + 7) / 8;
        if (byteNeeded > maxBytes) continue;
        const u32 raw = GetBits(data, f.bitOffset, f.bitSize);
        const int val = SignExtend(raw, f.bitSize);
        if (f.usagePage == 0x01u) {
            if (f.usage == 0x30u) { ms.deltaX = static_cast<short>(val); matched = true; }
            else if (f.usage == 0x31u) { ms.deltaY = static_cast<short>(-val); matched = true; }
            else if (f.usage == 0x38u) { ms.wheel = static_cast<short>(val); matched = true; }
        } else if (f.usagePage == 0x09u) {
            matched = true;
            if (f.usage >= 1u && f.usage <= 16u && val != 0) {
                ms.buttons |= static_cast<u16>(1u << (f.usage - 1u));
            }
        }
    }
    if (!matched) return false;
    ms.valid = 1;
    return true;
}

const char* Hid_KindName(u8 kind) {
    switch (kind) {
        case HID_KIND_GAMEPAD:  return "Mando";
        case HID_KIND_KEYBOARD: return "Teclado";
        case HID_KIND_MOUSE:    return "Raton";
        case HID_KIND_MULTI:    return "HID compuesto";
        case HID_KIND_OTHER:    return "HID";
        default:                return "Desconocido";
    }
}

u8 Hid_ExtractKnownBattery(u16 vid, u16 pid, const HidDeviceInfo& info,
                           const u8* report, u16 len) {
    if (!report || len < 2) return 0xFF;
    const bool forceRid = (info.hasReportIds != 0u) ||
                          (info.family == HID_FAMILY_PS3) ||
                          (info.family == HID_FAMILY_PS4) ||
                          (info.family == HID_FAMILY_PS5) ||
                          (info.family == HID_FAMILY_SWITCH_PRO);
    const u8 rid = forceRid ? report[0] : 0;
    const u8* d = forceRid ? (report + 1) : report;
    const u16 dl = static_cast<u16>(forceRid ? (len - 1) : len);

    // DualShock 4 y genericos en modo PS4: byte 30 del reporte completo USB (0x01) / 32 en BT (0x11).
    // d[] ya excluye el ID, por eso se resta 1.
    if (info.family == HID_FAMILY_PS4 ||
        (vid == 0x054Cu && (pid == 0x05C4u || pid == 0x05C5u || pid == 0x09CCu || pid == 0x0BA0u))) {
        if (rid == 0x01u && dl >= 30u) {
            const u8 b = d[29];
            const u8 lvl = b & 0x0Fu;
            return (lvl > 10u) ? 100u : static_cast<u8>(lvl * 10u);
        }
        if (rid == 0x11u && dl >= 32u) {
            const u8 b = d[31];
            const u8 lvl = b & 0x0Fu;
            return (lvl > 10u) ? 100u : static_cast<u8>(lvl * 10u);
        }
    }

    // DualSense / Edge: byte 53 USB (0x01) / 54 BT (0x31) del reporte completo.
    if (vid == 0x054Cu && (pid == 0x0CE6u || pid == 0x0DF2u)) {
        if (rid == 0x01u && dl >= 53u) {
            const u8 b = d[52];
            const u8 lvl = b & 0x0Fu;
            return static_cast<u8>(ClampI(lvl * 10 + 5, 0, 100));
        }
        if (rid == 0x31u && dl >= 54u) {
            const u8 b = d[53];
            const u8 lvl = b & 0x0Fu;
            return static_cast<u8>(ClampI(lvl * 10 + 5, 0, 100));
        }
    }

    // DualShock 3: niveles discretos (0..5), 0xEE cargando, 0xEF lleno.
    if (vid == 0x054Cu && pid == 0x0268u) {
        const u16 idx = 29u;
        if (dl > idx) {
            const u8 b = d[idx];
            if (b == 0xEEu) return 50u;   // cargando
            if (b == 0xEFu) return 100u;  // lleno
            if (b <= 5u) return static_cast<u8>(b * 20u);
        }
    }

    // Switch Pro Controller: nibble alto (0,2,4,6,8) -> 0,25,50,75,100.
    if (vid == 0x057Eu && (pid == 0x2009u || pid == 0x2006u || pid == 0x2007u)) {
        // Reporte 0x30 completo: byte 2 = conexion(bajo) + bateria(alto).
        if (rid == 0x30u && dl >= 2u) {
            const u8 lvl = static_cast<u8>((d[1] >> 4) & 0x0Fu);
            return static_cast<u8>(ClampI((lvl * 25) / 2, 0, 100));
        }
    }

    // descriptor generico con Battery Strength (ya cubierto en el pad state).
    return 0xFF;
}
