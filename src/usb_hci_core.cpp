// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_hci_core.h"
#include "dongle_ini.h"

#include <string.h>

HciLeAclProbe HciUsb_ProbeLeAclBuffers(u8 hciVersion, u32 quirks,
                                      HciAclBufferSize classic, HciUsbCommandWaitFn send) {
    HciLeAclProbe result = { HCI_LE_ACL_UNAVAILABLE, { 0u, 0u }, false, NULL, -1 };
    if ((quirks & BT_QUIRK_DISABLE_BLE) != 0u) {
        result.error = "BT_QUIRK_DISABLE_BLE";
        return result;
    }
    if (hciVersion < 0x06u) {
        result.error = "version HCI inferior a 4.0 o desconocida";
        return result;
    }

    u8 evt[14];
    u16 len = 0u;
    if (!send(0x1003u, NULL, 0u, evt, sizeof(evt), &len, 1000u)) {
        result.error = "sin respuesta a Read_Local_Supported_Features";
        return result;
    }
    if (len >= 6u && evt[5] != 0u) {
        result.error = "Read_Local_Supported_Features rechazado";
        result.status = evt[5];
        return result;
    }
    if (len < 14u || (evt[10] & 0x40u) == 0u) {
        result.error = len < 14u ? "respuesta incompleta de Read_Local_Supported_Features"
                                 : "Read_Local_Supported_Features no anuncia LE";
        return result;
    }
    const bool hasBrEdr = (evt[10] & 0x20u) == 0u;

    len = 0u;
    if (!send(0x2002u, NULL, 0u, evt, sizeof(evt), &len, 1000u)) {
        result.error = "sin respuesta a LE_Read_Buffer_Size";
        return result;
    }
    if (len >= 6u && evt[5] != 0u) {
        result.error = "LE_Read_Buffer_Size rechazado";
        result.status = evt[5];
        return result;
    }
    if (len < 9u) {
        result.error = "respuesta incompleta de LE_Read_Buffer_Size";
        return result;
    }

    result.read = true;
    result.reported.len = static_cast<u16>(evt[6] | (static_cast<u16>(evt[7]) << 8));
    result.reported.count = evt[8];
    // Bluetooth Core, Vol 4, Part E, 4.1.1: zero LE buffers selects the BR/EDR pool.
    if (result.reported.count == 0u) {
        if (hasBrEdr && classic.len >= 27u && classic.count != 0u) {
            result.mode = HCI_LE_ACL_SHARED;
        } else {
            result.error = "LE sin buffers dedicados y sin buffers BR/EDR validos";
        }
    } else if (result.reported.len >= 27u) {
        result.mode = HCI_LE_ACL_DEDICATED;
    } else {
        result.error = "tamano de buffer ACL LE dedicado invalido";
    }
    return result;
}

namespace {

struct HciAllowEntry {
    u16 vid;
    u16 pid;
    u32 quirks;
    u8  familyHint; // 0 generico, 1 CSR, 2 Realtek, 3 Broadcom, 4 Intel, 5 Barrot
    const char* name;
};

// Allowlist mantenida de dongles que pueden enumerar con clase vendor-specific
// 0xFF o como compuesto. Los VID:PID de bt_chipset_db tambien se aceptan via
// IsKnownBtAdapter(); aqui van los que aun no estan en esa tabla.
const HciAllowEntry kAllow[] = {
    // Realtek RTL8761B/BU (clase 0xFF o compuestos en algunos clones/rebrands)
    { 0x0BDA, 0x8771, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND, 2, "Realtek RTL8761B/BU (0BDA:8771)" },
    { 0x2B89, 0x6275, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND, 2, "UGREEN Bluetooth 5.0 RTL8761BU (2B89:6275)" },
    { 0x0BDA, 0xB00C, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND, 2, "Realtek RTL8761BU (0BDA:B00C)" },
    // CSR 4.0 mini clones
    { 0x0A12, 0x0001, BT_QUIRK_CSR_FAKE_CLONE | BT_QUIRK_FIXUP_BUFFER_SIZE |
                      BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 1, "CSR8510 / clone 4.0 (0A12:0001)" },
    // Broadcom BCM20702 / BCM43142
    { 0x0A5C, 0x21E6, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_SLOW_CMD, 3, "Broadcom BCM20702 (0A5C:21E6)" },
    { 0x0A5C, 0x21E8, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_SLOW_CMD, 3, "Broadcom BCM20702 (0A5C:21E8)" },
    { 0x0A5C, 0x21D7, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_SLOW_CMD, 3, "Broadcom BCM43142A0 (0A5C:21D7)" },
    // Acciones/Barrot conocidos con interfaz vendor
    { 0x33FA, 0x0001, BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND, 5, "Barrot BR8041/BR8651 (33FA:0001)" },
    { 0x33FA, 0x0010, BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND, 5, "Barrot BR8554 (33FA:0010)" },
    { 0x33FA, 0x0012, BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND, 5, "UGREEN BT 6.0, Barrot (33FA:0012)" },
    // Actions ATS2851 (10D7:B012) - firmware en ROM, limites conservadores.
    { 0x10D7, 0xB012, BT_QUIRK_ACTIONS_ATS2851 | BT_QUIRK_FIXUP_BUFFER_SIZE |
                      BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "Actions ATS2851 (10D7:B012)" },
    // Intel USB/CNVi Bluetooth (el modulo btintel decide el firmware por version).
    { 0x8087, 0x0A2B, BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "Intel AX200/AX201 (8087:0A2B)" },
    { 0x8087, 0x0026, BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "Intel 7260/7265 (8087:0026)" },
    { 0x8087, 0x0AAA, BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "Intel AX211/BT 5.2 (8087:0AAA)" },
    // MediaTek MT76xx/MT79xx y OEMs conocidos (estrictamente estos VID:PID).
    { 0x0E8D, 0x0608, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921/MT79xx (0E8D:0608)" },
    { 0x13D3, 0x3560, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7615 (13D3:3560)" },
    { 0x043E, 0x310C, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7663 (043E:310C)" },
    { 0x04CA, 0x3801, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7663 (04CA:3801)" },
    { 0x043E, 0x3109, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7668 (043E:3109)" },
    { 0x0489, 0xE0C8, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (0489:E0C8)" },
    { 0x0489, 0xE0CD, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (0489:E0CD)" },
    { 0x0489, 0xE0D8, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0D8)" },
    { 0x0489, 0xE0D9, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0D9)" },
    { 0x0489, 0xE0E0, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (0489:E0E0)" },
    { 0x0489, 0xE0E2, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0E2)" },
    { 0x0489, 0xE0E4, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0E4)" },
    { 0x0489, 0xE0F1, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0F1)" },
    { 0x0489, 0xE0F2, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921/MT7922 (0489:E0F2)" },
    { 0x0489, 0xE0F5, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0F5)" },
    { 0x0489, 0xE0F6, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E0F6)" },
    { 0x0489, 0xE102, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (0489:E102)" },
    { 0x04CA, 0x3802, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (04CA:3802)" },
    { 0x04CA, 0x3804, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (04CA:3804)" },
    { 0x13D3, 0x3563, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (13D3:3563)" },
    { 0x13D3, 0x3564, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (13D3:3564)" },
    { 0x13D3, 0x3567, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (13D3:3567)" },
    { 0x13D3, 0x3568, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (13D3:3568)" },
    { 0x13D3, 0x3578, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (13D3:3578)" },
    { 0x13D3, 0x3583, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7921 (13D3:3583)" },
    { 0x35F5, 0x7922, BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD, 0, "MediaTek MT7922 (35F5:7922)" }
};

static u16 Le16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

// Marcas que venden chips Broadcom con el HCI en una interfaz FF/01/01 (tabla de
// btusb_main.c). Apple queda fuera: sus teclados y ratones usan la misma.
static bool IsBroadcomVendorHci(u16 vid, u8 cls, u8 sub, u8 proto) {
    if (cls != 0xFFu || sub != 0x01u || proto != 0x01u) return false;
    switch (vid) {
        case 0x105Bu: case 0x0BB4u: case 0x0489u: case 0x04CAu: case 0x0A5Cu:
        case 0x0B05u: case 0x050Du: case 0x13D3u: case 0x413Cu: case 0x0930u:
            return true;
        default:
            return false;
    }
}

static const HciAllowEntry* FindAllowEntry(u16 vid, u16 pid) {
    const unsigned int n = sizeof(kAllow) / sizeof(kAllow[0]);
    for (unsigned int i = 0; i < n; ++i) {
        if (kAllow[i].vid == vid && kAllow[i].pid == pid) return &kAllow[i];
    }
    return NULL;
}

static void ConsiderInterface(const HciUsbIfInfo& cur, u16 vid, u16 pid,
                              u8 wantIf, u8 wantAlt, HciUsbIfInfo& best, int& bestScore) {
    const bool excluded = HciUsb_IsExcludedInterface(vid, pid, 0u, 0u, 0u,
                                                     cur.interfaceClass, cur.interfaceSubClass,
                                                     cur.interfaceProtocol, false);
    if (excluded) return;
    const bool classMatch = (cur.interfaceClass == 0xE0u && cur.interfaceSubClass == 0x01u &&
                             cur.interfaceProtocol == 0x01u);
    const bool allowMatch = HciUsb_IsAllowlistedAdapter(vid, pid) ||
        IsBroadcomVendorHci(vid, cur.interfaceClass, cur.interfaceSubClass, cur.interfaceProtocol);
    if (!classMatch && !allowMatch) return;
    if (!cur.hasIntrIn) return;
    if (!classMatch && allowMatch) {
        // Guard: la interfaz abierta desde allowlist debe tener todos los endpoints HCI.
        if (!cur.hasBulkIn || !cur.hasBulkOut) return;
    }
    if (wantIf != 0xFFu && cur.interfaceNumber != wantIf) return;

    int score = 0;
    if (classMatch) score += 16;
    if (allowMatch) score += 4;
    if (wantIf != 0xFFu && cur.interfaceNumber == wantIf) score += 12;
    if (wantAlt != 0xFFu && cur.alternateSetting == wantAlt) score += 12;
    if (cur.hasBulkIn) score += 8;
    if (cur.hasBulkOut) score += 8;
    if (cur.hasIntrIn) score += 2;
    if (cur.alternateSetting == 0u) score += 1;
    if (score > bestScore) {
        best = cur;
        best.valid = 1u;
        best.matchedBy = classMatch ? static_cast<u8>(HCI_USB_MATCH_CLASS)
                                    : static_cast<u8>(HCI_USB_MATCH_ALLOWLIST);
        bestScore = score;
    }
}

} // namespace

bool HciUsb_IsAllowlistedAdapter(u16 vid, u16 pid) {
    if (vid == 0x045Eu) return false;
    if (FindAllowEntry(vid, pid) != NULL) return true;
    // dongle.ini (cache cargado en worker) permite dongles raros 0xFF/compuestos.
    if (DongleIni_IsKnownCached(vid, pid)) return true;
    // Tabla base de chipsets conocidos (CSR/Realtek/Broadcom/Intel/Barrot/...).
    return IsKnownBtAdapter(vid, pid);
}

u32 HciUsb_AllowlistQuirks(u16 vid, u16 pid) {
    u32 q = 0u;
    const HciAllowEntry* e = FindAllowEntry(vid, pid);
    if (e) q |= e->quirks;
    DongleIniProfile dp;
    if (DongleIni_FindCached(vid, pid, &dp)) q |= dp.quirks;
    return q;
}

bool HciUsb_IsExcludedInterface(u16 vid, u16 pid, u8 devClass, u8 devSub, u8 devProto,
                                u8 ifClass, u8 ifSub, u8 ifProto,
                                bool allowMicrosoftHidOrXid) {
    (void)devSub; (void)devProto; (void)ifSub; (void)ifProto;
    if (vid == 0x045Eu && !allowMicrosoftHidOrXid) return true;
    // Mass Storage y hubs nunca se reclaman como HCI.
    if (devClass == 0x08u || ifClass == 0x08u) return true;
    if (devClass == 0x09u || ifClass == 0x09u) return true;
    // Interfaces que pertenecen a los otros drivers de AnyLink (HID/Audio).
    if (ifClass == 0x03u || ifClass == 0x01u) return true;
    if (devClass == 0x01u || devClass == 0x09u) return true;
    return false;
}

bool HciUsb_MatchesInterface(u16 vid, u16 pid, u8 ifClass, u8 ifSub, u8 ifProto,
                             u8 altSetting, u8* outSource) {
    (void)altSetting;
    if (vid == 0x045Eu) return false;
    if (HciUsb_IsExcludedInterface(vid, pid, 0u, 0u, 0u, ifClass, ifSub, ifProto, false)) {
        return false;
    }
    if (ifClass == 0xE0u && ifSub == 0x01u && ifProto == 0x01u) {
        if (outSource) *outSource = static_cast<u8>(HCI_USB_MATCH_CLASS);
        return true;
    }
    if (HciUsb_IsAllowlistedAdapter(vid, pid) || IsBroadcomVendorHci(vid, ifClass, ifSub, ifProto)) {
        if (outSource) *outSource = static_cast<u8>(HCI_USB_MATCH_ALLOWLIST);
        return true;
    }
    return false;
}

void HciUsb_InitIfInfo(HciUsbIfInfo* info) {
    if (!info) return;
    memset(info, 0, sizeof(*info));
    info->interfaceNumber = 0xFFu;
    info->alternateSetting = 0xFFu;
}

bool HciUsb_ValidateAllowlistInterface(const HciUsbIfInfo& info, u16 vid, u16 pid) {
    if (!info.valid) return false;
    if (HciUsb_IsExcludedInterface(vid, pid, 0u, 0u, 0u, info.interfaceClass,
                                   info.interfaceSubClass, info.interfaceProtocol, false)) {
        return false;
    }
    return info.hasIntrIn && info.hasBulkIn && info.hasBulkOut;
}

bool HciUsb_ParseConfigDescriptor(const u8* cfg, u16 len, u16 vid, u16 pid,
                                  u8 wantIf, u8 wantAlt, HciUsbIfInfo* out) {
    if (!out) return false;
    HciUsb_InitIfInfo(out);
    if (!cfg || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) return false;
    u16 total = Le16(cfg + 2u);
    if (total < 9u || total > len) total = len;

    HciUsbIfInfo cur;
    HciUsb_InitIfInfo(&cur);
    bool hasCur = false;
    HciUsbIfInfo best;
    HciUsb_InitIfInfo(&best);
    int bestScore = -1;

    u16 off = cfg[0];
    while (off + 2u <= total) {
        const u8 dlen = cfg[off];
        const u8 dtype = cfg[off + 1u];
        if (dlen < 2u || static_cast<u32>(off) + dlen > total) break;
        if (dtype == 0x04u && dlen >= 9u) {
            if (hasCur) {
                ConsiderInterface(cur, vid, pid, wantIf, wantAlt, best, bestScore);
            }
            HciUsb_InitIfInfo(&cur);
            cur.interfaceNumber  = cfg[off + 2u];
            cur.alternateSetting = cfg[off + 3u];
            cur.interfaceClass   = cfg[off + 5u];
            cur.interfaceSubClass = cfg[off + 6u];
            cur.interfaceProtocol = cfg[off + 7u];
            hasCur = true;
        } else if (dtype == 0x05u && dlen >= 7u && hasCur) {
            const u8 epAddr = cfg[off + 2u];
            const u8 epAttr = cfg[off + 3u];
            const u16 maxPkt = static_cast<u16>(Le16(cfg + off + 4u) & 0x07FFu);
            const u8 interval = cfg[off + 6u];
            const u8 epType = static_cast<u8>(epAttr & 0x03u);
            const bool isIn = (epAddr & 0x80u) != 0u;
            if (epType == 0x03u && isIn) {
                cur.hasIntrIn = 1u;
                cur.intrInAddr = epAddr;
                cur.intrInMaxPkt = maxPkt;
                cur.intrInInterval = interval;
            } else if (epType == 0x02u && isIn) {
                cur.hasBulkIn = 1u;
                cur.bulkInAddr = epAddr;
                cur.bulkInMaxPkt = maxPkt;
            } else if (epType == 0x02u && !isIn) {
                cur.hasBulkOut = 1u;
                cur.bulkOutAddr = epAddr;
                cur.bulkOutMaxPkt = maxPkt;
            }
        }
        off = static_cast<u16>(off + dlen);
    }
    if (hasCur) {
        ConsiderInterface(cur, vid, pid, wantIf, wantAlt, best, bestScore);
    }
    if (best.valid) {
        *out = best;
        return true;
    }
    return false;
}

u32 HciUsb_CommandTimeoutMs(u16 opcode, u32 quirks, u32 overrideMs) {
    u32 t = 800u;
    switch (opcode) {
        case 0x0C03u: // HCI_Reset
            t = 2000u;
            break;
        case 0x1001u: // Read_Local_Version
        case 0x1009u: // Read_BD_ADDR
        case 0x1005u: // Read_Buffer_Size
            t = 1200u;
            break;
        case 0x0405u: // Create_Connection
        case 0x0406u: // Disconnect
        case 0x0409u: // Accept_Connection_Request
            t = 1800u;
            break;
        case 0x0401u: // Inquiry
            t = 2500u;
            break;
        default:
            break;
    }
    if ((quirks & BT_QUIRK_SLOW_CMD) != 0) {
        t += 600u;
        if (t > 4500u) t = 4500u;
    }
    if (opcode == 0xFC20u) {
        // Descarga de firmware: siempre margen amplio.
        if (overrideMs > 3000u && overrideMs < 10000u) t = overrideMs;
        else t = 3000u;
    } else if (overrideMs >= 100u) {
        if (overrideMs > 10000u) overrideMs = 10000u;
        t = overrideMs;
    }
    return t;
}

void HciUsb_AclReasmReset(HciUsbAclReassembler* r) {
    if (!r) return;
    r->len = 0u;
    r->skipBytes = 0u;
    ++r->resets;
}

static bool HciCore_AllZero(const u8* p, u16 n) {
    for (u16 i = 0u; i < n; ++i) {
        if (p[i] != 0u) return false;
    }
    return true;
}

void HciUsb_AclReasmFeed(HciUsbAclReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbAclEmitFn emit, void* ctx) {
    if (!r || !chunk || chunkLen == 0u) return;
    const u16 cap = static_cast<u16>(sizeof(r->buf));
    u16 pos = 0u;
    while (pos < chunkLen) {
        if (r->skipBytes > 0u) {
            u32 avail = static_cast<u32>(chunkLen - pos);
            u32 take = (avail < r->skipBytes) ? avail : r->skipBytes;
            r->skipBytes -= take;
            pos = static_cast<u16>(pos + take);
            if (r->skipBytes > 0u) break;
            continue;
        }
        // Relleno de ceros al inicio cuando no hay un paquete parcial pendiente.
        if (r->len == 0u) {
            while (pos < chunkLen && chunk[pos] == 0x00u) ++pos;
            if (pos >= chunkLen) break;
        }
        // Llenar el reensamblador con lo que quepa de este bloque.
        if (r->len < cap) {
            u16 room = static_cast<u16>(cap - r->len);
            u16 avail = static_cast<u16>(chunkLen - pos);
            u16 take = (avail < room) ? avail : room;
            memcpy(r->buf + r->len, chunk + pos, take);
            r->len = static_cast<u16>(r->len + take);
            pos = static_cast<u16>(pos + take);
        }
        // Extraer todos los paquetes ACL completos disponibles.
        while (r->len >= 4u) {
            const u16 handleFlags = Le16(r->buf);
            const u16 aclLen = Le16(r->buf + 2u);
            if (handleFlags == 0u && aclLen == 0u) {
                // Relleno de ceros de una transferencia USB corta (USBD rellena
                // hasta el tamano solicitado). No es un paquete corrupto.
                if (!HciCore_AllZero(r->buf, r->len)) ++r->droppedBad;
                r->len = 0u;
                break;
            }
            if (aclLen == 0u) {
                ++r->droppedBad;
                r->len = 0u;
                break;
            }
            const u32 total = static_cast<u32>(4u) + static_cast<u32>(aclLen);
            if (aclLen > static_cast<u16>(HCI_USB_MAX_ACL_PACKET_BYTES - 4)) {
                ++r->droppedOversize;
                const u32 have = static_cast<u32>(r->len);
                if (total <= have) {
                    const u16 remain = static_cast<u16>(have - total);
                    if (remain > 0u) memmove(r->buf, r->buf + total, remain);
                    r->len = remain;
                } else {
                    r->skipBytes = total - have;
                    r->len = 0u;
                }
                break;
            }
            if (static_cast<u32>(r->len) < total) break;
            if (emit) emit(ctx, r->buf, static_cast<u16>(total));
            ++r->packets;
            const u16 remain = static_cast<u16>(static_cast<u32>(r->len) - total);
            if (remain > 0u) memmove(r->buf, r->buf + total, remain);
            r->len = remain;
        }
        // Restos de 1..3 ceros de relleno: descartarlos sin contarlos como error.
        if (r->len > 0u && r->len < 4u && HciCore_AllZero(r->buf, r->len)) {
            r->len = 0u;
        }
        if (r->len == cap && pos < chunkLen) {
            // Un paquete que no cabe jamás en el buffer: evitar bucle infinito.
            ++r->droppedBad;
            r->len = 0u;
            break;
        }
        if (pos == 0u && r->len == 0u && r->skipBytes > 0u) break;
    }
}

void HciUsb_EvtReasmReset(HciUsbEvtReassembler* r) {
    if (!r) return;
    r->len = 0u;
}

void HciUsb_EvtReasmFeed(HciUsbEvtReassembler* r, const u8* chunk, u16 chunkLen,
                         HciUsbEvtEmitFn emit, void* ctx) {
    if (!r || !chunk || chunkLen == 0u) return;
    // Descartar relleno de ceros al inicio cuando no hay evento pendiente.
    if (r->len == 0u) {
        while (chunkLen > 0u && chunk[0] == 0x00u) {
            ++chunk;
            --chunkLen;
        }
        if (chunkLen == 0u) return;
    }
    const u16 cap = static_cast<u16>(sizeof(r->buf));
    if (static_cast<u32>(r->len) + static_cast<u32>(chunkLen) > cap) {
        r->len = 0u;
        ++r->droppedBad;
        return;
    }
    memcpy(r->buf + r->len, chunk, chunkLen);
    r->len = static_cast<u16>(r->len + chunkLen);

    // Un byte 0x00 aislado entre eventos era relleno de un chunk corto; si se
    // dejaba en el acumulador desalineaba el siguiente evento (evBad). Se
    // descartan ceros iniciales en cualquier iteracion, no solo al empezar.
    while (r->len >= 1u) {
        if (r->buf[0] == 0x00u) {
            const u16 remainZero = static_cast<u16>(r->len - 1u);
            if (remainZero > 0u) memmove(r->buf, r->buf + 1u, remainZero);
            r->len = remainZero;
            continue;
        }
        if (r->len < 2u) break;
        const u16 expected = static_cast<u16>(2u + static_cast<u16>(r->buf[1]));
        if (expected < 3u || expected > cap) {
            r->len = 0u;
            ++r->droppedBad;
            break;
        }
        if (r->len < expected) break;
        if (emit) emit(ctx, r->buf, expected);
        const u16 remain = static_cast<u16>(r->len - expected);
        if (remain > 0u) memmove(r->buf, r->buf + expected, remain);
        r->len = remain;
    }
}
