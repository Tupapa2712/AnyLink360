// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_chipset.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

u16 BtChipset_Le16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

u32 BtChipset_Le32(const u8* p) {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) |
           (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24);
}

u8 BtChipset_EventStatus(const u8* evt, u16 len) {
    if (!evt || len < 6u) return 0xFFu;
    if (evt[0] != 0x0Eu) return 0xFFu;
    return evt[5];
}

bool BtChipset_SendHciWait(BtChipsetContext* ctx, u16 opcode, const u8* params, u8 plen,
                           u8* evt, u16 evtCap, u16* evtLen, u32 timeoutMs) {
    if (!ctx || !ctx->sendHciCmdWait) return false;
    u8 tmp[260];
    u16 len = 0;
    const bool ok = ctx->sendHciCmdWait(ctx->user, opcode, params, plen,
                                        tmp, sizeof(tmp), &len, timeoutMs);
    if (evt && evtCap > 0u) {
        u16 copy = (len < evtCap) ? len : evtCap;
        memcpy(evt, tmp, copy);
        if (evtLen) *evtLen = copy;
    } else if (evtLen) {
        *evtLen = 0u;
    }
    return ok;
}

bool BtChipset_VerifyPostReset(BtChipsetContext* ctx) {
    if (!ctx) return false;
    u8 evt[260];
    u16 len = 0;
    bool resetOk = false;
    for (int i = 0; i < 3 && !resetOk; ++i) {
        if (BtChipset_SendHciWait(ctx, 0x0C03u, NULL, 0u, evt, sizeof(evt), &len, 1800u) &&
            len >= 6u && evt[5] == 0x00u) {
            resetOk = true;
            break;
        }
        if (ctx->delayMs) ctx->delayMs(ctx->user, 150u);
    }
    if (!resetOk) {
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "Post-FW HCI_Reset failed");
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    if (ctx->delayMs) ctx->delayMs(ctx->user, 150u);
    len = 0;
    if (!BtChipset_SendHciWait(ctx, 0x1001u, NULL, 0u, evt, sizeof(evt), &len, 1500u) ||
        len < 14u || evt[5] != 0x00u) {
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "Post-FW Read_Local_Version failed");
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    ctx->postHciVersion    = evt[6];
    ctx->postHciRevision   = BtChipset_Le16(&evt[7]);
    ctx->postLmpVersion    = evt[9];
    ctx->postManufacturerId = BtChipset_Le16(&evt[10]);
    ctx->postLmpSubversion = BtChipset_Le16(&evt[12]);
    return true;
}

const BtChipsetOps* BtChipset_ByFamilyId(u8 familyId) {
    switch (familyId) {
        case BTCHIP_REALTEK:  return &kBtChipsetRealtek;
        case BTCHIP_BROADCOM: return &kBtChipsetBroadcom;
        case BTCHIP_INTEL:    return &kBtChipsetIntel;
        case BTCHIP_MEDIATEK: return &kBtChipsetMediatek;
#if ANYLINK_WIFI_AIC
        case BTCHIP_AIC:      return &kBtChipsetAic;
#endif
        default:              return &kBtChipsetGenericQuirks;
    }
}

static bool NameIs(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = *a++; char cb = *b++;
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return *a == '\0' && *b == '\0';
}

bool BtChipset_LoadsBeforeReset(u16 vid, u16 pid, const char* familyOverride) {
    if (familyOverride && familyOverride[0] != '\0') {
        BtChipsetContext none;
        memset(&none, 0, sizeof(none));
        return BtChipset_Select(&none, familyOverride) == &kBtChipsetMediatek;
    }
    return BtMediatek_IsUsbId(vid, pid);
}

bool BtChipset_IsCsrFake(u16 manufacturer, u8 hciVersion, u16 hciRevision, u16 lmpSubversion, u16 bcdDevice) {
    // Ultima lmp_subver que saco CSR con cada version de Bluetooth: si anuncia mas
    // version de la que le toca, no es de CSR.
    static const struct { u16 lmpSub; u8 maxHci; } kReal[] = {
        { 0x034Eu, 1u }, { 0x0529u, 2u }, { 0x0C5Cu, 3u }, { 0x1899u, 4u }, { 0x22BBu, 6u }
    };
    if (manufacturer != 0x000Au || hciRevision != lmpSubversion) return true;
    for (size_t i = 0; i < sizeof(kReal) / sizeof(kReal[0]); ++i) {
        if (lmpSubversion <= kReal[i].lmpSub) {
            if (hciVersion > kReal[i].maxHci) return true;
            break;
        }
    }
    return bcdDevice == 0x0134u && lmpSubversion == 0x0C5Cu && hciVersion == 3u;
}

const BtChipsetOps* BtChipset_Select(const BtChipsetContext* ctx, const char* familyOverride) {
    if (familyOverride && familyOverride[0] != '\0') {
        if (NameIs(familyOverride, "realtek") || NameIs(familyOverride, "btrtl")) return &kBtChipsetRealtek;
        if (NameIs(familyOverride, "broadcom") || NameIs(familyOverride, "btbcm")) return &kBtChipsetBroadcom;
        if (NameIs(familyOverride, "intel") || NameIs(familyOverride, "btintel")) return &kBtChipsetIntel;
        if (NameIs(familyOverride, "mediatek") || NameIs(familyOverride, "btmtk") || NameIs(familyOverride, "mtk")) return &kBtChipsetMediatek;
        if (NameIs(familyOverride, "csr") || NameIs(familyOverride, "actions") ||
            NameIs(familyOverride, "barrot") || NameIs(familyOverride, "generic") ||
            NameIs(familyOverride, "generic_quirks")) return &kBtChipsetGenericQuirks;
    }
    if (!ctx) return &kBtChipsetGenericQuirks;
    if (kBtChipsetRealtek.match(ctx)) return &kBtChipsetRealtek;
    if (kBtChipsetBroadcom.match(ctx)) return &kBtChipsetBroadcom;
    if (kBtChipsetIntel.match(ctx)) return &kBtChipsetIntel;
    if (kBtChipsetMediatek.match(ctx)) return &kBtChipsetMediatek;
#if ANYLINK_WIFI_AIC
    if (kBtChipsetAic.match(ctx)) return &kBtChipsetAic;
#endif
    return &kBtChipsetGenericQuirks;
}
