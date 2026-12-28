#pragma once

// AnyLink 360 Fase E2 - logica pura de USB Ethernet (sin dependencias de Xbox 360).
// Se comparte entre el plugin (MSVC PPC) y las pruebas host (g++/cl).
// Referencia de protocolo: NetUsb360 / CUsbEnet (GPL-2.0), proferabg y marcusisdahl.

#include <stdint.h>
#include <stddef.h>

struct UsbEnetRxFrame {
    const uint8_t* data;
    uint32_t       length;
    uint32_t       flags;
};

enum UsbEnetHookKind {
    USBENET_HOOK_INVALID = 0,
    USBENET_HOOK_PROLOGUE = 1,
    USBENET_HOOK_THUNK16 = 2,
    USBENET_HOOK_BRANCH4 = 3
};

struct UsbEnetHookEntryInfo {
    int  kind;
    bool chainable16;     // thunk absoluto PowerPC de 16 bytes (se puede encadenar)
    bool branch4;         // b/bl de 4 bytes (fail-closed)
    bool plausiblePrologue;
};

static inline uint32_t UsbEnetLogic_ReadU32LE(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

static inline uint64_t UsbEnetLogic_ReadU64LE(const uint8_t* p) {
    return static_cast<uint64_t>(UsbEnetLogic_ReadU32LE(p)) |
           (static_cast<uint64_t>(UsbEnetLogic_ReadU32LE(p + 4)) << 32);
}

static inline uint16_t UsbEnetLogic_ReadU16LE(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

// Helpers puros de identificacion de chipsets USB Ethernet (Linux r8152.c,
// ax88179_178a.c, asix_devices.c y NetUsb360).
// Regla de seguridad absoluta: VID 0x045E (Microsoft) queda SIEMPRE excluido.
static inline bool UsbEnetLogic_IsAx88179FamilyId(uint16_t vid, uint16_t pid) {
    if (vid == 0x0B95u && pid == 0x1790u) return true; // ASIX AX88179 / 179A / 179B / 772D / 279
    if (vid == 0x04B4u && pid == 0x3610u) return true; // Cypress GX3 SuperSpeed Gigabit
    if (vid == 0x2001u && pid == 0x4A00u) return true; // D-Link DUB-1312
    if (vid == 0x0DF6u && pid == 0x0072u) return true; // Sitecom LN-032
    if (vid == 0x04E8u && pid == 0xA100u) return true; // Samsung USB 3.0 Ethernet
    if (vid == 0x17EFu && pid == 0x304Bu) return true; // Lenovo OneLinkDock Gigabit
    if (vid == 0x050Du && pid == 0x0128u) return true; // Belkin B2B128
    if (vid == 0x0930u && pid == 0x0A13u) return true; // Toshiba USB 3.0 GBit
    if (vid == 0x0711u && pid == 0x0179u) return true; // MCT U3-A9003
    if (vid == 0x07C9u && (pid == 0x000Eu || pid == 0x000Fu || pid == 0x0010u)) return true; // Allied Telesis AT-UMC2000/200/SP
    return false;
}

// Normaliza la revision mayor (0x0100=AX88179, 0x0200=AX88179A/B,
// 0x0300=AX88772D, 0x0400=AX88279). Cubre sub-revisiones como 0x0201 sin
// rechazarlas y falla cerrado (>= 0x0500 -> 0).
static inline uint16_t UsbEnetLogic_Ax179MajorRevision(uint16_t vid, uint16_t bcdDevice) {
    const uint16_t major = static_cast<uint16_t>(bcdDevice & 0xFF00u);
    if (vid == 0x0B95u) {
        if (major == 0x0100u || major == 0x0200u || major == 0x0300u || major == 0x0400u) {
            return major;
        }
        return 0u;
    }
    if (major == 0x0200u || major == 0x0300u || major == 0x0400u) return major;
    if (major < 0x0200u) return 0x0100u; // OEMs AX88179 con bcdDevice 0x0001 / 0x0100
    return 0u;
}

static inline bool UsbEnetLogic_IsAx88178Id(uint16_t vid, uint16_t pid) {
    if (vid == 0x0B95u && pid == 0x1780u) return true; // ASIX AX88178 (original devkit)
    if (vid == 0x08DDu && pid == 0x0114u) return true; // Billionton GUSB2AM-1G-B
    if (vid == 0x0411u && pid == 0x006Eu) return true; // Buffalo LUA-U2-GT
    if (vid == 0x0DF6u && (pid == 0x0056u || pid == 0x061Cu)) return true; // Sitecom LN-031 / LN-028
    if (vid == 0x0789u && pid == 0x0160u) return true; // Logitec LAN-GTJ/U2A
    if (vid == 0x1737u && pid == 0x0039u) return true; // Linksys USB1000
    if (vid == 0x04BBu && pid == 0x0930u) return true; // IO-DATA ETG-US2
    if (vid == 0x050Du && pid == 0x5055u) return true; // Belkin F5D5055
    if (vid == 0x14EAu && pid == 0xAB11u) return true; // Abocom Gigabit
    return false;
}

static inline bool UsbEnetLogic_IsRtl8153FamilyId(uint16_t vid, uint16_t pid) {
    if (vid == 0x0BDAu && pid == 0x8153u) return true; // Realtek RTL8153 / RTL8153B
    if (vid == 0x2357u && (pid == 0x0601u || pid == 0x0602u)) return true; // TP-Link UE300 / UE300C / UE306 / UE330
    if (vid == 0x04E8u && pid == 0xA101u) return true; // Samsung USB Ethernet
    if (vid == 0x13B1u && pid == 0x0041u) return true; // Linksys USB3GIGV1
    if (vid == 0x0955u && pid == 0x09FFu) return true; // NVIDIA SHIELD Ethernet
    if (vid == 0x2001u && pid == 0xB301u) return true; // D-Link DUB-E100/1312 RTL8153
    if (vid == 0x413Cu && pid == 0xB097u) return true; // Dell USB-C Ethernet
    if (vid == 0x0B05u && pid == 0x1976u) return true; // ASUS USB Ethernet
    if (vid == 0x20F4u && (pid == 0xE02Bu || pid == 0xE02Cu)) return true; // TRENDnet TU3-ETG / TUC-ETG
    if (vid == 0x17EFu) {
        switch (pid) {
            case 0x304Fu: case 0x3054u: case 0x3062u: case 0x3069u:
            case 0x3082u: case 0x3098u: case 0x7205u: case 0x720Cu:
            case 0x7214u: case 0x721Eu: case 0xA359u: case 0xA387u:
                return true; // Lenovo USB 3.0 / USB-C Ethernet (RTL8153/B; verificado por PlaTcr0)
            default:
                return false;
        }
    }
    return false;
}

// Allowlist estricta de adaptadores USB Ethernet soportados.
// bcdDevice se expresa como valor USB normal (0x0100 = rev 1.00).
static inline bool UsbEnetLogic_IsAllowedId(uint16_t vid, uint16_t pid, uint16_t bcdDevice) {
    // Exclusiones de seguridad de AnyLink 360: Microsoft no gestionado y clases prohibidas.
    if (vid == 0x045Eu) return false;
    if (UsbEnetLogic_IsAx88179FamilyId(vid, pid)) {
        return UsbEnetLogic_Ax179MajorRevision(vid, bcdDevice) != 0u;
    }
    if (vid == 0x0B95u && pid == 0x178Au) return true; // AX88178A
    if (UsbEnetLogic_IsAx88178Id(vid, pid)) return true;
    if (UsbEnetLogic_IsRtl8153FamilyId(vid, pid)) return true;
    return false;
}

static inline bool UsbEnetLogic_SupportsDualConfigSwitch(uint16_t vid, uint16_t pid, uint16_t bcdDevice) {
    if (vid == 0x045Eu) return false;
    if (UsbEnetLogic_IsRtl8153FamilyId(vid, pid)) return true;
    if (UsbEnetLogic_IsAx88179FamilyId(vid, pid)) {
        const uint16_t major = UsbEnetLogic_Ax179MajorRevision(vid, bcdDevice);
        return major >= 0x0200u && major <= 0x0400u; // AX88179A/B (0200), AX88772D (0300), AX88279 (0400)
    }
    return false;
}

static inline bool UsbEnetLogic_ShouldClaim(uint16_t vid, uint16_t pid, uint16_t bcdDevice,
                                            uint8_t devClass, uint8_t ifClass, uint8_t ifSubClass) {
    if (!UsbEnetLogic_IsAllowedId(vid, pid, bcdDevice)) return false;
    // Excluir Mass Storage, hubs y Bluetooth tambien a nivel dispositivo.
    if (devClass == 0x08u || devClass == 0x09u || devClass == 0xE0u) return false;
    // Interfaz vendor-specific (FF/FF) del adaptador Ethernet.
    if (ifClass != 0xFFu || ifSubClass != 0xFFu) return false;
    return true;
}

// Reclamo extendido para adaptadores multi-configuracion (AX88179A rev 0200 y
// RTL8153B) cuya Configuracion 1 es CDC-NCM (02/0D) o CDC-ECM (02/06) y la
// Configuracion 2 es Vendor (FF/FF). Nunca acepta almacenamiento/hubs/BT/HID/audio.
static inline bool UsbEnetLogic_ShouldClaimEx(uint16_t vid, uint16_t pid, uint16_t bcdDevice,
                                              uint8_t devClass, uint8_t numConfigs,
                                              uint8_t ifNumber, uint8_t ifClass, uint8_t ifSubClass,
                                              bool* outNeedsCfgSwitch) {
    if (outNeedsCfgSwitch) *outNeedsCfgSwitch = false;
    if (UsbEnetLogic_ShouldClaim(vid, pid, bcdDevice, devClass, ifClass, ifSubClass)) {
        return true;
    }
    if (!UsbEnetLogic_SupportsDualConfigSwitch(vid, pid, bcdDevice)) return false;
    if (devClass == 0x08u || devClass == 0x09u || devClass == 0xE0u ||
        devClass == 0x01u || devClass == 0x03u) return false;
    if (numConfigs < 2u || ifNumber != 0u) return false;
    if (ifClass == 0x02u && (ifSubClass == 0x0Du || ifSubClass == 0x06u)) {
        if (outNeedsCfgSwitch) *outNeedsCfgSwitch = true;
        return true;
    }
    return false;
}

struct UsbEnetVendorConfigInfo {
    uint8_t configValue;
    uint8_t hasIntEp;
    uint8_t hasRxEp;
    uint8_t hasTxEp;
    uint8_t intEpDesc[7];
    uint8_t rxEpDesc[7];
    uint8_t txEpDesc[7];
};

// Analiza un Configuration Descriptor crudo buscando una interfaz Vendor FF/FF
// (alt 0) con endpoints Interrupt IN + Bulk IN + Bulk OUT, rechazando cualquier
// configuracion que exponga clases prohibidas (08/09/E0/01/03).
static inline bool UsbEnetLogic_ParseVendorConfig(const uint8_t* cfg, uint16_t len,
                                                  UsbEnetVendorConfigInfo* out) {
    if (!cfg || len < 9u || !out) return false;
    out->configValue = 0u;
    out->hasIntEp = 0u;
    out->hasRxEp = 0u;
    out->hasTxEp = 0u;
    if (cfg[0] < 9u || cfg[1] != 0x02u) return false;
    const uint16_t totalLen = static_cast<uint16_t>(cfg[2] | (static_cast<uint16_t>(cfg[3]) << 8));
    if (totalLen < 9u) return false;
    const uint16_t limit = (totalLen <= len) ? totalLen : len;
    const uint8_t cfgVal = cfg[5];
    if (cfgVal == 0u) return false;

    bool inVendorIf = false;
    uint16_t off = 0u;
    while (off + 2u <= limit) {
        const uint8_t dLen = cfg[off];
        const uint8_t dType = cfg[off + 1u];
        if (dLen < 2u || static_cast<uint32_t>(off) + dLen > limit) break;
        if (dType == 0x04u && dLen >= 9u) {
            const uint8_t ifAlt = cfg[off + 3u];
            const uint8_t ifCls = cfg[off + 5u];
            const uint8_t ifSub = cfg[off + 6u];
            if (ifCls == 0x08u || ifCls == 0x09u || ifCls == 0xE0u ||
                ifCls == 0x01u || ifCls == 0x03u) {
                return false;
            }
            inVendorIf = (ifAlt == 0u && ifCls == 0xFFu && ifSub == 0xFFu);
        } else if (dType == 0x05u && dLen >= 7u && inVendorIf) {
            const uint8_t addr = cfg[off + 2u];
            const uint8_t attr = static_cast<uint8_t>(cfg[off + 3u] & 0x03u);
            if (attr == 0x03u && (addr & 0x80u) != 0u && !out->hasIntEp) {
                for (int k = 0; k < 7; ++k) out->intEpDesc[k] = cfg[off + k];
                out->hasIntEp = 1u;
            } else if (attr == 0x02u && (addr & 0x80u) != 0u && !out->hasRxEp) {
                for (int k = 0; k < 7; ++k) out->rxEpDesc[k] = cfg[off + k];
                out->hasRxEp = 1u;
            } else if (attr == 0x02u && (addr & 0x80u) == 0u && !out->hasTxEp) {
                for (int k = 0; k < 7; ++k) out->txEpDesc[k] = cfg[off + k];
                out->hasTxEp = 1u;
            }
        }
        off = static_cast<uint16_t>(off + dLen);
    }
    if (!out->hasRxEp || !out->hasTxEp) return false;
    out->configValue = cfgVal;
    return true;
}

static inline const char* UsbEnetLogic_ChipsetName(uint16_t vid, uint16_t pid, uint16_t bcdDevice) {
    if (UsbEnetLogic_IsAx88179FamilyId(vid, pid)) {
        switch (UsbEnetLogic_Ax179MajorRevision(vid, bcdDevice)) {
            case 0x0100u: return "AX88179";
            case 0x0200u: return "AX88179A/B";
            case 0x0300u: return "AX88772D";
            case 0x0400u: return "AX88279";
            default: return "ASIX 1790?";
        }
    }
    if (vid == 0x0B95u && pid == 0x178Au) return "AX88178A";
    if (UsbEnetLogic_IsAx88178Id(vid, pid)) return "AX88178";
    if (UsbEnetLogic_IsRtl8153FamilyId(vid, pid)) return "RTL8153/B";
    return "";
}

// AX88179/178A/179A: los frames vienen en un agregado con trailer de 32 bits al final:
//   low16 = numero de descriptores, high16 = offset de la tabla de descriptores.
// Cada descriptor es un DWORD LE: bits 0..15 flags, bits 16..28 longitud del paquete.
// El paquete incluye 2 bytes de prefijo; se devuelve la trama Ethernet (len-2).
static inline bool UsbEnetLogic_ParseAx88179Rx(const uint8_t* buf, uint32_t len,
                                               UsbEnetRxFrame* out, int maxFrames,
                                               int* outCount) {
    if (outCount) *outCount = 0;
    if (!buf || len < 4u || !out || maxFrames <= 0) return false;
    const uint32_t trailerOffset = len - 4u;
    const uint32_t trailer = UsbEnetLogic_ReadU32LE(buf + trailerOffset);
    const uint32_t count = trailer & 0xFFFFu;
    const uint32_t metaOff = trailer >> 16;
    if (count == 0u || metaOff > trailerOffset ||
        count > (trailerOffset - metaOff) / 4u)
        return false;

    uint32_t dataOff = 0u;
    int produced = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t hdrOff = metaOff + i * 4u;
        if (hdrOff + 4u > trailerOffset) return false;
        const uint32_t hdr = UsbEnetLogic_ReadU32LE(buf + hdrOff);
        const uint32_t pktLen = (hdr >> 16) & 0x1FFFu;
        const uint32_t aligned = (pktLen + 7u) & ~7u;
        if (pktLen == 0u) continue;
        if (dataOff + aligned > metaOff) return false;

        const uint8_t* pkt = buf + dataOff;
        dataOff += aligned;

        const uint32_t badFlags = 0x80000000u | 0x40000000u | 0x20000000u; // drop/mii/crc
        if ((hdr & badFlags) != 0u || pktLen < 16u) continue;
        if (produced < maxFrames) {
            out[produced].data = pkt + 2;
            out[produced].length = pktLen - 2u;
            out[produced].flags = hdr;
            ++produced;
        } else {
            return false; // overflow: el llamador debe descartar el lote
        }
    }
    if (outCount) *outCount = produced;
    return true;
}

// RTL8153: registros de 24 bytes (6 DWORD LE), Options1 bits 0..14 = longitud
// (incluye FCS de 4 bytes), seguidos de la trama; alineado a 8 bytes.
static inline bool UsbEnetLogic_ParseRtl8153Rx(const uint8_t* buf, uint32_t len,
                                               UsbEnetRxFrame* out, int maxFrames,
                                               int* outCount) {
    if (outCount) *outCount = 0;
    if (!buf || !out || maxFrames <= 0) return false;
    uint32_t off = 0u;
    int produced = 0;
    while (off < len) {
        if (len - off < 24u) break; // resto de padding final
        const uint8_t* rec = buf + off;
        const uint32_t opts1 = UsbEnetLogic_ReadU32LE(rec);
        const uint32_t pktLen = opts1 & 0x7FFFu;
        if (pktLen == 0u) break;
        const uint32_t recLen = 24u + pktLen;
        const uint32_t aligned = (recLen + 7u) & ~7u;
        if (pktLen <= 4u || pktLen > 1522u + 4u || recLen > (len - off))
            return false;
        if (produced >= maxFrames) return false;
        out[produced].data = rec + 24u;
        out[produced].length = pktLen - 4u;
        out[produced].flags = opts1;
        ++produced;
        off += (aligned <= (len - off)) ? aligned : recLen;
    }
    if (outCount) *outCount = produced;
    return true;
}

// AX88179A/B, AX88772D, AX88279: trailer de 64 bits con contador/offset y
// descriptores de 64 bits (coincide con CAx179AFamily de NetUsb360).
static inline bool UsbEnetLogic_ParseAx179ARx(const uint8_t* buf, uint32_t len,
                                              bool ipAlignment,
                                              UsbEnetRxFrame* out, int maxFrames,
                                              int* outCount) {
    if (outCount) *outCount = 0;
    if (!buf || len < 8u || !out || maxFrames <= 0) return false;
    const uint32_t trailerOffset = len - 8u;
    const uint64_t header = UsbEnetLogic_ReadU64LE(buf + trailerOffset);
    const uint32_t count = static_cast<uint32_t>(header) & 0x1FFFu;
    const uint32_t metaOff = (static_cast<uint32_t>(header) & 0xFFFFE000u) >> 13;
    if (count == 0u || count > trailerOffset / 8u ||
        metaOff != trailerOffset - count * 8u)
        return false;

    const uint32_t prefix = ipAlignment ? 2u : 0u;
    uint32_t dataOff = 0u;
    int produced = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t descOff = metaOff + i * 8u;
        if (descOff + 8u > trailerOffset) return false;
        const uint64_t desc = UsbEnetLogic_ReadU64LE(buf + descOff);
        const uint32_t storedLen = static_cast<uint32_t>(
            (desc & 0x000000007FFF0000ull) >> 16);
        const uint32_t aligned = (storedLen + 7u) & ~7u;
        if (storedLen < prefix || dataOff + aligned > metaOff) return false;
        const uint8_t* pkt = buf + dataOff;
        dataOff += aligned;
        const uint32_t low = static_cast<uint32_t>(desc);
        if ((low & 0x80000000u) != 0u || (low & 0x00000800u) == 0u)
            continue; // drop o rx-ok ausente
        if (produced >= maxFrames) return false;
        out[produced].data = pkt + prefix;
        out[produced].length = storedLen - prefix;
        out[produced].flags = low;
        ++produced;
    }
    if (dataOff != metaOff) return false;
    if (outCount) *outCount = produced;
    return true;
}

// AX88178 original: cabecera de 4 bytes con longitud y complemento.
static inline bool UsbEnetLogic_ParseAx88178Rx(const uint8_t* buf, uint32_t len,
                                               UsbEnetRxFrame* out, int maxFrames,
                                               int* outCount) {
    if (outCount) *outCount = 0;
    if (!buf || !out || maxFrames <= 0) return false;
    uint32_t off = 0u;
    int produced = 0;
    while (off < len) {
        if (len - off < 4u) return false;
        const uint16_t flen = UsbEnetLogic_ReadU16LE(buf + off);
        const uint16_t fcomp = UsbEnetLogic_ReadU16LE(buf + off + 2u);
        if (static_cast<uint16_t>(flen ^ fcomp) != 0xFFFFu) return false;
        const uint32_t aligned = (static_cast<uint32_t>(flen) + 1u) & ~1u;
        if (flen > (len - off - 4u) || aligned > (len - off - 4u)) return false;
        if (produced >= maxFrames) return false;
        out[produced].data = buf + off + 4u;
        out[produced].length = flen;
        out[produced].flags = 0u;
        ++produced;
        off += 4u + aligned;
    }
    if (outCount) *outCount = produced;
    return true;
}

// Decodifica un thunk absoluto PowerPC de 16 bytes:
//   lis rN,hi ; ori/addi/lwz rN,rN/rN,lo ; mtctr rN ; bctr
static inline bool UsbEnetLogic_DecodeThunk16(const uint32_t w[4], uint32_t* outTarget) {
    if (outTarget) *outTarget = 0u;
    if (!w) return false;
    const uint32_t w0 = w[0], w1 = w[1], w2 = w[2], w3 = w[3];
    if ((w0 & 0xFC1F0000u) != 0x3C000000u || w3 != 0x4E800420u) return false;
    const uint32_t reg = (w0 >> 21) & 31u;
    if (w2 != (0x7C0903A6u | (reg << 21))) return false;
    const uint32_t hi = (w0 & 0xFFFFu) << 16;
    const uint32_t pair = (reg << 21) | (reg << 16);
    if ((w1 & 0xFFFF0000u) == (0x60000000u | pair)) {
        if (outTarget) *outTarget = hi | (w1 & 0xFFFFu);
        return true;
    }
    if ((w1 & 0xFFFF0000u) == (0x38000000u | pair)) {
        const int32_t simm = static_cast<int16_t>(w1 & 0xFFFFu);
        if (outTarget) *outTarget = hi + static_cast<uint32_t>(simm);
        return true;
    }
    // lwz rN, lo(rN): no tenemos acceso a memoria aqui; se acepta como thunk
    // encadenable si la forma coincide (el runtime resuelve el slot).
    if ((w1 & 0xFFFF0000u) == (0x80000000u | pair)) {
        if (outTarget) *outTarget = 0u;
        return true;
    }
    return false;
}

// Valida el exito de un thunk de 16 bytes que apunta exactamente a `detour`
// (debe coincidir con WriteJump16 de xbox_hooks.cpp: lis/addi/mtctr/bctr).
static inline bool UsbEnetLogic_IsJump16To(const uint32_t w[4], uint32_t detour) {
    if (!w) return false;
    uint32_t hi = (detour >> 16) & 0xFFFFu;
    if (detour & 0x8000u) hi = (hi + 1u) & 0xFFFFu;
    if (w[0] != (0x3D600000u | hi)) return false;
    if (w[1] != (0x396B0000u | (detour & 0xFFFFu))) return false;
    if (w[2] != 0x7D6903A6u || w[3] != 0x4E800420u) return false;
    return true;
}

// Clasifica el punto de entrada de un hook NIC antes de tocarlo.
// - thunk16: se encadena preservando Stealth/xbdm.
// - branch4 / invalido: fail-closed.
static inline UsbEnetHookEntryInfo UsbEnetLogic_ClassifyHookEntry(const uint32_t w[4]) {
    UsbEnetHookEntryInfo info;
    info.kind = USBENET_HOOK_INVALID;
    info.chainable16 = false;
    info.branch4 = false;
    info.plausiblePrologue = false;
    if (!w) return info;
    if (w[0] == 0u || w[0] == 0xFFFFFFFFu) return info;
    if ((w[0] & 0xFC000000u) == 0x48000000u) {
        info.kind = USBENET_HOOK_BRANCH4;
        info.branch4 = true;
        return info;
    }
    uint32_t target = 0u;
    if (UsbEnetLogic_DecodeThunk16(w, &target)) {
        info.kind = USBENET_HOOK_THUNK16;
        info.chainable16 = true;
        return info;
    }
    if (w[0] == 0x4E800420u || w[0] == 0x4E800020u) return info; // bctr/blr
    if (w[1] == 0u || w[2] == 0u || w[3] == 0u) return info;
    if (w[1] == 0xFFFFFFFFu || w[2] == 0xFFFFFFFFu || w[3] == 0xFFFFFFFFu) return info;
    // Prologo PowerPC plausible (mflr / stwu / stw / std / lis / addi / mr / ori...).
    const uint32_t op = w[0] >> 26;
    if (op == 0u || op == 63u) return info; // opcode 0/63 no son prologos tipicos
    info.kind = USBENET_HOOK_PROLOGUE;
    info.plausiblePrologue = true;
    return info;
}

// Verifica una firma esperada (word & mask) == expected (fail-closed).
static inline bool UsbEnetLogic_VerifyWord(uint32_t word, uint32_t expected, uint32_t mask) {
    return (word & mask) == expected;
}

// Extrae velocidad/duplex del linkState NIC (flags de CNicUser.h).
static inline uint32_t UsbEnetLogic_LinkSpeedMbps(uint32_t linkState) {
    if ((linkState & 0x00000001u) == 0u) return 0u;
    if ((linkState & 0x00000040u) != 0u) return 1000u;
    if ((linkState & 0x00000002u) != 0u) return 100u;
    if ((linkState & 0x00000004u) != 0u) return 10u;
    return 0u;
}

// ---------------------------------------------------------------------------
// Reglas puras de gating de arranque en frio (probadas en tests host).
// El boot guard debe bloquear TODO el trabajo del motor USB Ethernet
// (DriverEntry, AddDevice, chipset, control USB y NicInterfaceFlags) hasta
// superar el logo de Xbox, con un margen y sin competir con los hooks de voz.
// ---------------------------------------------------------------------------
static inline bool UsbEnetLogic_BootGateBlocks(bool bootGuardConfigured, bool bootGuardReady) {
    return !(bootGuardConfigured && bootGuardReady);
}

static inline bool UsbEnetLogic_ColdWorkAllowed(bool bootGuardConfigured,
                                                bool bootGuardReady,
                                                bool coldBoot,
                                                uint32_t readySinceMs,
                                                uint32_t nowMs,
                                                uint32_t guardMarginMs,
                                                bool voiceHooksBusy,
                                                bool voiceDoneKnown,
                                                uint32_t voiceDoneMs,
                                                uint32_t voiceMarginMs) {
    if (UsbEnetLogic_BootGateBlocks(bootGuardConfigured, bootGuardReady)) return false;
    if (voiceHooksBusy) return false;
    if (coldBoot && readySinceMs != 0u &&
        static_cast<int32_t>(nowMs - readySinceMs) < static_cast<int32_t>(guardMarginMs)) {
        return false;
    }
    if (voiceDoneKnown && voiceDoneMs != 0u &&
        static_cast<int32_t>(nowMs - voiceDoneMs) < static_cast<int32_t>(voiceMarginMs)) {
        return false;
    }
    return true;
}

// La interfaz NIC (hooks activos + NicInterfaceFlags) solo se activa cuando el
// boot guard ya se libero, el motor acoplo el nodo y el chipset esta listo.
static inline bool UsbEnetLogic_IsColdScanCandidate(bool descriptorPresent,
                                                    uint16_t vid, uint16_t pid,
                                                    uint16_t bcdDevice, uint8_t devClass,
                                                    uint8_t devSubClass, uint8_t devProtocol) {
    if (!descriptorPresent) return false;
    // Exclusiones universales estrictas: Microsoft, storage, hubs y BT.
    if (vid == 0x045Eu) return false;
    if (devClass == 0x08u || devClass == 0x09u || devClass == 0xE0u) return false;
    // Audio/HID ajenos tampoco son candidatos Ethernet.
    if (devClass == 0x01u || devClass == 0x03u) return false;
    (void)devSubClass;
    (void)devProtocol;
    // Solo adaptadores de la allowlist Ethernet.
    return UsbEnetLogic_IsAllowedId(vid, pid, bcdDevice);
}

// Valida un Configuration Descriptor leido por EP0 en arranque en frio.
// Rechaza cualquier dispositivo que exponga alguna interfaz prohibida
// (Mass Storage 0x08, Hub 0x09, Wireless/BT 0xE0, Audio 0x01 o HID 0x03)
// y exige al menos una interfaz Ethernet valida (Vendor 0xFF o CDC 0x02/0x0A).
static inline bool UsbEnetLogic_ValidateConfigDescriptor(const uint8_t* cfg, uint16_t len) {
    if (!cfg || len < 9u) return false;
    if (cfg[0] < 9u || cfg[1] != 0x02u) return false;
    const uint16_t totalLen = static_cast<uint16_t>(cfg[2] | (static_cast<uint16_t>(cfg[3]) << 8));
    if (totalLen < 9u) return false;
    const uint16_t limit = (totalLen <= len) ? totalLen : len;
    bool hasEnetIf = false;
    uint16_t off = 0u;
    while (off + 2u <= limit) {
        const uint8_t dLen = cfg[off];
        const uint8_t dType = cfg[off + 1u];
        if (dLen < 2u || static_cast<uint32_t>(off) + dLen > limit) break;
        if (dType == 0x04u && dLen >= 9u) {
            const uint8_t ifCls = cfg[off + 5u];
            if (ifCls == 0x08u || ifCls == 0x09u || ifCls == 0xE0u ||
                ifCls == 0x01u || ifCls == 0x03u) {
                return false;
            }
            if (ifCls == 0xFFu || ifCls == 0x02u || ifCls == 0x0Au) {
                hasEnetIf = true;
            }
        }
        off = static_cast<uint16_t>(off + dLen);
    }
    return hasEnetIf;
}

static inline bool UsbEnetLogic_CanActivateInterface(bool bootGuardReleased,
                                                     bool engineAttached,
                                                     bool chipsetReady) {
    return bootGuardReleased && engineAttached && chipsetReady;
}

static const uint32_t USB_ENET_COLD_MAX_ATTEMPTS = 3u; // intento inicial + 2 reintentos
static const uint32_t USB_ENET_COLD_RETRY_MS = 2500u;
static const uint32_t USB_ENET_STAGE0_DIAG_MS = 2000u;
static const uint32_t USB_ENET_COLD_BT_DEFER_MAX_MS = 4000u;
static const uint32_t USB_ENET_COLD_LATE_RECHECK_MAX = 2u;
static const uint32_t USB_ENET_COLD_LATE_RECHECK_MS = 5000u;

enum UsbEnetColdRetryAction {
    USB_ENET_COLD_RETRY_WAIT = 0,
    USB_ENET_COLD_RETRY_NOW = 1,
    USB_ENET_COLD_RETRY_DONE = 2
};

enum UsbEnetColdReenumOp {
    USB_ENET_COLD_OP_NONE = 0,
    USB_ENET_COLD_OP_REPORT_CONNECT = 1,
    USB_ENET_COLD_OP_RESET_DEVICE = 2
};

struct UsbEnetColdRetryPolicy {
    static bool IsExhausted(uint32_t attempts) {
        return attempts >= USB_ENET_COLD_MAX_ATTEMPTS;
    }
    static uint32_t NextRetryAt(uint32_t nowMs) {
        return nowMs + USB_ENET_COLD_RETRY_MS;
    }
    // addDelivered: ya llego Match/Add/Match pendiente -> termina la sonda.
    static int NextAction(bool addDelivered, uint32_t attempts,
                          uint32_t nowMs, uint32_t nextRetryMs) {
        if (addDelivered) return USB_ENET_COLD_RETRY_DONE;
        if (attempts == 0u) return USB_ENET_COLD_RETRY_NOW;
        if (IsExhausted(attempts)) return USB_ENET_COLD_RETRY_DONE;
        if (static_cast<int32_t>(nowMs - nextRetryMs) < 0) return USB_ENET_COLD_RETRY_WAIT;
        return USB_ENET_COLD_RETRY_NOW;
    }
    // Un reintento quirurgico solo puede dirigirse al mismo hub/puerto
    // allowlist ya verificado y con descriptor revalidado en ese instante.
    static bool SameTarget(uint32_t savedHub, uint32_t savedPort,
                           uint32_t hub, uint32_t port) {
        return savedHub == hub && savedPort == port;
    }
    static bool IsPortListed(uint32_t hub, uint32_t port, uint32_t listedHub, uint8_t portMask) {
        return hub != 0u && listedHub == hub && port < 8u && (portMask & (1u << port)) != 0u;
    }
    // Solo se puede seleccionar en [ENET-COLD] un nodo allowlist NO reclamado
    // (DriverObject == NULL). Nunca reofertar ni resetear nodos reclamados.
    static bool CanSelectColdScanNode(bool descriptorCandidate, bool driverObjectNull) {
        return descriptorCandidate && driverObjectNull;
    }
    // Propiedad universal en arranque en frio (kernel 17559):
    // Un adaptador Ethernet bDeviceClass==0x00 (RTL8153, AX88179, UE300, etc.)
    // queda enlazado en USBD a UsbdInterfaceLevelDriverObject en el nodo padre
    // con uno o mas nodos hijos de interfaz sin reclamar (DriverObject == NULL).
    // Solo se permite seleccionar un nodo si:
    //  - paso la verificacion de descriptor HW + config Ethernet, Y
    //  - o bien DriverObject == NULL, o bien DriverObject es el divisor de
    //    interfaces de USBD con >= 1 hijo valido y 0 hijos reclamados.
    // Jamas toca nodos con driver ajeno ni padres con algun hijo reclamado.
    static bool CanSelectColdNodeWithOwnership(bool descriptorCandidate,
                                               bool parentDriverNull,
                                               bool parentIsInterfaceLevelDriver,
                                               uint32_t validChildCount,
                                               uint32_t claimedChildCount) {
        if (!descriptorCandidate) return false;
        if (parentDriverNull) return true;
        if (parentIsInterfaceLevelDriver && validChildCount > 0u && claimedChildCount == 0u) {
            return true;
        }
        return false;
    }
    // Difiere el inicio de [ENET-COLD] mientras BT-COLD/BT-RECOVER/HCI init
    // este activo para evitar contencion durante el arranque, con tope maximo
    // (p. ej. 12 s) para no bloquear nunca a Ethernet si BT tarda o falla.
    static bool ShouldDeferForBt(bool btActive, uint32_t eligibleSinceMs,
                                 uint32_t nowMs, uint32_t maxDeferMs) {
        if (!btActive) return false;
        if (eligibleSinceMs == 0u) return true;
        return static_cast<int32_t>(nowMs - eligibleSinceMs) < static_cast<int32_t>(maxDeferMs);
    }
    static bool CanRetryOnResolvedNode(uint32_t savedHub, uint32_t savedPort,
                                       uint32_t hub, uint32_t port,
                                       bool descriptorValid, uint16_t vid, uint16_t pid,
                                       uint16_t bcdDevice, uint8_t devClass,
                                       uint8_t devSubClass, uint8_t devProtocol,
                                       uint16_t savedVid, uint16_t savedPid) {
        if (!SameTarget(savedHub, savedPort, hub, port)) return false;
        if (!descriptorValid) return false;
        if (vid != savedVid || pid != savedPid) return false;
        return UsbEnetLogic_IsColdScanCandidate(true, vid, pid, bcdDevice,
                                                devClass, devSubClass, devProtocol);
    }
    // Fallback acotado cuando EP0 falla sobre un puerto en arranque en frio
    // que USBD ya listo en UnrecognizedPort (0x801A7FA0): exige propiedad
    // verificada sin reclamar, pertenencia real a UnrecognizedPort y
    // coincidencia estricta del descriptor cacheado con la allowlist Ethernet.
    // Solo habilita UsbdReportDeviceConnect; jamas habilita UsbdResetDevice.
    static bool CanUseUnrecognizedCacheFallback(bool ownEligible,
                                                bool inUnrecognizedTable,
                                                bool cachedValid,
                                                uint16_t vid, uint16_t pid,
                                                uint16_t bcdDevice, uint8_t devClass,
                                                uint8_t devSubClass, uint8_t devProtocol) {
        if (!ownEligible || !inUnrecognizedTable || !cachedValid) return false;
        return UsbEnetLogic_IsColdScanCandidate(true, vid, pid, bcdDevice,
                                                devClass, devSubClass, devProtocol);
    }
    // Selecciona la operacion quirurgica permitida:
    //  - Si el puerto figura en UnrecognizedPort y ReportDeviceConnect es valido:
    //    UsbdReportDeviceConnect (valido tanto con HW EP0 como con fallback cache).
    //  - Si no esta en UnrecognizedPort: UsbdResetDevice SOLO con HW EP0 verificado.
    //  - En cualquier otro caso: NONE (fail-closed).
    static int ChooseColdReenumOp(bool hwEp0Verified,
                                  bool inUnrecognizedTable,
                                  bool reportConnectAvailable) {
        if (inUnrecognizedTable && reportConnectAvailable) {
            return USB_ENET_COLD_OP_REPORT_CONNECT;
        }
        if (hwEp0Verified) {
            return USB_ENET_COLD_OP_RESET_DEVICE;
        }
        return USB_ENET_COLD_OP_NONE;
    }
    // Re-comprobacion pasiva acotada (solo lectura de arbol USBD, 0 resets)
    // para hubs USB externos lentos que tardan unos segundos mas en enumerar
    // un adaptador Ethernet allowlist al arrancar en frio. Si ya hubo candidato
    // o se hallaron nodos reclamados por seguridad, nunca re-escanea.
    static bool ShouldScheduleLateHubRecheck(bool candidateFound,
                                             uint32_t claimedSkippedCount,
                                             uint32_t rechecksDone) {
        if (candidateFound) return false;
        if (claimedSkippedCount > 0u) return false;
        return rechecksDone < USB_ENET_COLD_LATE_RECHECK_MAX;
    }
    static bool LateHubRecheckReady(bool scheduled,
                                    uint32_t nowMs,
                                    uint32_t nextAtMs) {
        if (!scheduled) return true;
        return static_cast<int32_t>(nowMs - nextAtMs) >= 0;
    }
};

// Politica pura de recuperacion acotada de pipes para RTL8153/B:
// limpia halt/data-toggle del endpoint propio (nunca reset de dispositivo ni de
// bus) con enfriamiento por pipe para evitar bucles o tormentas en errores USB.
struct UsbEnetRtl8153ErrorPolicy {
    static bool ShouldSchedulePipeReset(bool stoppingOrResetting,
                                        uint32_t ntStatus,
                                        uint32_t nowMs,
                                        uint32_t lastResetMs,
                                        uint32_t cooldownMs) {
        if (stoppingOrResetting) return false;
        if (static_cast<int32_t>(ntStatus) >= 0) return false; // NT_SUCCESS
        // Ignorar cancelacion normal y desconexion fisica.
        if (ntStatus == 0xC0000120u || // STATUS_CANCELLED
            ntStatus == 0xC00002B6u || // STATUS_DEVICE_REMOVED
            ntStatus == 0xC000009Du) { // STATUS_DEVICE_NOT_CONNECTED
            return false;
        }
        if (lastResetMs != 0u &&
            static_cast<int32_t>(nowMs - lastResetMs) < static_cast<int32_t>(cooldownMs)) {
            return false;
        }
        return true;
    }
};

// Envio atascado con el enlace arriba: hay transferencias en vuelo y ninguna termina. El
// adaptador ya no vuelve solo; se reinicia ese aparato, pocas veces por arranque.
struct UsbEnetTxStall {
    // kSelfMs: chipsets con recuperacion propia (hasta 5 vencimientos de 5 s), que va primero.
    enum { kStallMs = 8000, kSelfMs = 40000, kMaxResets = 3 };
    uint32_t sinceMs;
    uint32_t lastDone;
    uint32_t resets;
    bool     waiting;

    // true: toca reiniciar el adaptador.
    bool Step(uint32_t nowMs, bool linkUp, uint32_t pending, uint32_t done, bool selfRecovers = false) {
        if (!linkUp || pending == 0u || done != lastDone || !waiting) {
            waiting = linkUp && pending != 0u;
            lastDone = done;
            sinceMs = nowMs;
            return false;
        }
        if (nowMs - sinceMs < static_cast<uint32_t>(selfRecovers ? kSelfMs : kStallMs) || resets >= static_cast<uint32_t>(kMaxResets))
            return false;
        ++resets;
        sinceMs = nowMs;
        return true;
    }
};

// #59: reenvio de una peticion RX/interrupcion que acabo con error. Reenviarla
// siempre desde el propio completado convierte un endpoint parado en un bucle
// sin pausa dentro del DPC de USBD. Un error aislado se reenvia al momento; a
// partir de kMaxImmediateErrors seguidos la peticion se aparca y la repone el
// temporizador de 1 s del chipset.
struct UsbEnetErrorResubmitPolicy {
    static const uint32_t kMaxImmediateErrors = 8u;
    // Una cancelacion no cuenta: la pide el propio driver.
    static bool AllowImmediate(uint32_t& consecutiveErrors, uint32_t ntStatus) {
        if (static_cast<int32_t>(ntStatus) >= 0) {
            consecutiveErrors = 0u;
            return true;
        }
        if (ntStatus == 0xC0000120u) return true; // STATUS_CANCELLED
        if (consecutiveErrors < kMaxImmediateErrors) {
            ++consecutiveErrors;
            return true;
        }
        return false;
    }
};

// #59 (solo diag_verbose=1): primeras 5 transferencias de cada tipo tras cada
// subida de enlace. Record solo guarda en memoria (se llama a DISPATCH_LEVEL
// con NicLock); el hilo pasivo saca los eventos y los escribe en el log.
struct UsbEnetTransferTrace {
    enum Kind { TxSubmit = 0, TxComplete = 1, RxComplete = 2, KindCount = 3 };
    enum { kPerKind = 5, kCapacity = 15 };
    struct Event {
        uint32_t kind;
        uint32_t seq;
        uint32_t length;      // bytes pedidos
        uint32_t transferred; // bytes hechos (0 en TxSubmit)
        uint32_t buffer;
        uint32_t status;      // 0 en TxSubmit
        uint32_t timeMs;
    };
    Event events[kCapacity];
    uint32_t head;
    uint32_t tail;
    uint32_t counts[KindCount];
    bool linkUp;

    void ObserveLink(bool up) {
        if (up && !linkUp) {
            head = tail = 0u;
            for (uint32_t i = 0u; i < KindCount; ++i) counts[i] = 0u;
        }
        linkUp = up;
    }
    void Record(bool verbose, Kind kind, uint32_t length, uint32_t transferred,
                uint32_t buffer, uint32_t status, uint32_t timeMs) {
        if (!linkUp || counts[kind] >= kPerKind) return;
        const uint32_t seq = ++counts[kind];
        if (!verbose || tail >= kCapacity) return;
        Event& e = events[tail++];
        e.kind = kind;
        e.seq = seq;
        e.length = length;
        e.transferred = transferred;
        e.buffer = buffer;
        e.status = status;
        e.timeMs = timeMs;
    }
    bool Pending() const { return head < tail; }
    bool Pop(Event& out) {
        if (!Pending()) return false;
        out = events[head++];
        return true;
    }
    static const char* KindName(uint32_t kind) {
        return kind == TxSubmit ? "TX envio" : (kind == TxComplete ? "TX fin" : "RX fin");
    }
};

// Longitud exacta del registro TX de RTL8153/B (padding a 4B + cabecera 8B + trama)
// que CountXmitTrackerFrames debe restar de Transfer.BufferLength.
static inline uint32_t UsbEnetLogic_Rtl8153TxFramedLength(uint32_t aggregateOffset,
                                                          uint32_t frameLength) {
    const uint32_t pad = (4u - (aggregateOffset & 3u)) & 3u;
    return pad + 8u + frameLength;
}

// Terminador de 1 byte de AX88179 cuando el bloque TX cae en limite exacto de maxPacket.
static inline uint32_t UsbEnetLogic_Ax88179TxTerminatorLength(uint32_t transferLength,
                                                              uint32_t maxPacketSize) {
    return (maxPacketSize != 0u && (transferLength % maxPacketSize) == 0u) ? 1u : 0u;
}

// Reglas del alta diferida: el motor se inicializa en el worker pasivo,
// despues de que el callback de USBD publique el nodo y retorne.
struct UsbEnetLifecyclePolicy {
    static uint32_t MatchKey(uint16_t vid, uint16_t pid) {
        return (static_cast<uint32_t>(vid) << 16) | pid;
    }
    static bool AddCallbackQueued(uint32_t pending, uint16_t vid, uint16_t pid) {
        return pending != 0u && pending == MatchKey(vid, pid);
    }
    static bool WorkerReadyForUsbdAdd(bool passive, bool engineInitialized, bool runtimeActive) {
        return passive && engineInitialized && runtimeActive;
    }
    static bool ShouldPrepareAdd(bool enabled, bool removePending) {
        return enabled && !removePending;
    }
    static bool InitAttached(uint32_t initStage, bool deviceAttached) {
        return deviceAttached && initStage > 0u;
    }
    static bool NeedsStage0Diagnostic(uint32_t initStage, uint32_t elapsedMs) {
        return initStage == 0u && elapsedMs >= USB_ENET_STAGE0_DIAG_MS;
    }
    static uint32_t ApplyNicInterfaceFlags(uint32_t originalFlags) {
        return originalFlags | 0x08u; // 0x03 -> 0x0B (bit USB Ethernet)
    }
};

// [ENET-COLD] es una unica pasada pasiva RootHub -> PortNode. Si no hay
// adaptador allowlist, termina sin tocar USB ni repetir resets; jamas existe
// un bucle de resecans globales.
static inline bool UsbEnetLogic_ShouldColdScanOnce(bool bootGuardConfigured,
                                                   bool bootGuardReady,
                                                   bool usbdRegistered,
                                                   bool haveActiveDevice,
                                                   bool addPending,
                                                   bool coldScanDone) {
    if (UsbEnetLogic_BootGateBlocks(bootGuardConfigured, bootGuardReady)) return false;
    if (!usbdRegistered || haveActiveDevice || addPending || coldScanDone) return false;
    return true;
}

// Gate estricto de la sonda pasiva [ENET-COLD]:
//  - boot guard de la variante ya liberado,
//  - margen de 1500 ms tras la liberacion (solo cold boot),
//  - ventana de hooks de voz de AmpJack cerrada (voiceDone) + 2.5 s,
//  - nunca si USBD ya entrego el adaptador Ethernet por MatchDevice/AddDevice.
// La exclusion mutua BT/ENET vive en el unico propietario atomico
// UsbColdOwnerPolicy (NONE/BT/ENET + pausa 1.5 s solo tras reset real).
static inline bool UsbEnetLogic_ColdProbeAllowed(bool bootGuardConfigured,
                                                 bool bootGuardReady,
                                                 bool coldBoot,
                                                 bool guardReleaseKnown,
                                                 uint32_t guardReleaseMs,
                                                 uint32_t nowMs,
                                                 uint32_t guardMarginMs,
                                                 bool voiceDoneKnown,
                                                 uint32_t voiceDoneMs,
                                                 uint32_t voiceMarginMs,
                                                 bool matchOrAddDelivered) {
    if (UsbEnetLogic_BootGateBlocks(bootGuardConfigured, bootGuardReady)) return false;
    if (matchOrAddDelivered) return false;
    if (!voiceDoneKnown) return false;
    if (coldBoot) {
        if (!guardReleaseKnown) return false;
        if (static_cast<int32_t>(nowMs - guardReleaseMs) < static_cast<int32_t>(guardMarginMs)) {
            return false;
        }
    }
    if (static_cast<int32_t>(nowMs - voiceDoneMs) < static_cast<int32_t>(voiceMarginMs)) {
        return false;
    }
    return true;
}

// Si un dashboard personalizado (ej. 0xFFFF0360) difiere indefinidamente los hooks
// de voz de AmpJack (voiceBusy=0, voiceDone=0), liberar el gate de ENET-COLD tras
// fallbackMs (6000 ms) desde la liberacion del boot guard para no bloquear Ethernet.
static inline bool UsbEnetLogic_VoiceDeferredFallbackReady(bool voiceBusy,
                                                           bool voiceDoneKnown,
                                                           bool guardReleaseKnown,
                                                           uint32_t guardReleaseMs,
                                                           uint32_t nowMs,
                                                           uint32_t fallbackMs = 6000u) {
    if (voiceDoneKnown) return true;
    if (voiceBusy || !guardReleaseKnown) return false;
    return static_cast<int32_t>(nowMs - guardReleaseMs) >= static_cast<int32_t>(fallbackMs);
}
