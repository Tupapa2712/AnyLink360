// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_chipset.h"
#include "firmware_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

// Nombre del chip segun su LMP subversion (dato publico de btbcm); NULL si no se conoce.
static const char* BcmChipName(u16 lmpSub) {
    static const struct { u16 sub; char name[12]; } kChips[] = {
        { 0x2105u, "BCM20703A1" }, { 0x210Bu, "BCM43142A0" }, { 0x2112u, "BCM4314A0" },
        { 0x2118u, "BCM20702A0" }, { 0x2126u, "BCM4335A0" }, { 0x220Eu, "BCM20702A1" },
        { 0x230Fu, "BCM4356A2" }, { 0x4106u, "BCM4335B0" }, { 0x410Eu, "BCM20702B0" },
        { 0x6109u, "BCM4335C0" }, { 0x610Cu, "BCM4354" }, { 0x6607u, "BCM4350C5" }
    };
    for (int i = 0; i < static_cast<int>(sizeof(kChips) / sizeof(kChips[0])); ++i) {
        if (kChips[i].sub == lmpSub) return kChips[i].name;
    }
    return NULL;
}

bool BtBroadcom_Match(const BtChipsetContext* ctx) {
    if (!ctx) return false;
    if (ctx->manufacturerId == 0x000Fu) return true;
    if (ctx->vendorId == 0x0A5Cu) return true;
    return false;
}

void BtBroadcom_ApplyQuirks(BtChipsetContext* ctx) {
    if (!ctx) return;
    ctx->familyId = BTCHIP_BROADCOM;
    _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "Broadcom");
    ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
    ctx->quirks |= BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_SLOW_CMD;
}

bool BtBroadcom_LoadFirmware(BtChipsetContext* ctx) {
    if (!ctx) return false;
    ctx->firmwareState = BTC_FW_NOT_ATTEMPTED;
    ctx->firmwareRequired = true;

    const BtAdapterProfile prof = ResolveBtAdapterProfile(ctx->vendorId, ctx->productId);
    char cand0[64], cand1[64], cand2[64], cand3[64], cand4[64], byChip[64];
    byChip[0] = cand0[0] = cand1[0] = cand2[0] = cand3[0] = cand4[0] = '\0';
    const char* candidates[7];
    int candCount = 0;

    if (ctx->fwOverride && ctx->fwOverride[0]) {
        _snprintf(cand0, sizeof(cand0) - 1u, "%s", ctx->fwOverride);
        cand0[sizeof(cand0) - 1u] = '\0';
        candidates[candCount++] = cand0;
    } else {
        // Primero el del chip que ha contestado; el VID:PID solo no distingue revisiones.
        const char* chip = BcmChipName(ctx->lmpSubversion);
        if (chip) {
            _snprintf(byChip, sizeof(byChip) - 1u, "%s-%04x-%04x.hcd", chip,
                      static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
            byChip[sizeof(byChip) - 1u] = '\0';
            candidates[candCount++] = byChip;
        }
        if (prof.family == CHIPSET_BROADCOM && prof.firmwareFilename && prof.firmwareFilename[0]) {
            _snprintf(cand0, sizeof(cand0) - 1u, "%s", prof.firmwareFilename);
            cand0[sizeof(cand0) - 1u] = '\0';
            candidates[candCount++] = cand0;
        }
        _snprintf(cand1, sizeof(cand1) - 1u, "BCM20702A1-%04x-%04x.hcd",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        cand1[sizeof(cand1) - 1u] = '\0';
        candidates[candCount++] = cand1;
        _snprintf(cand2, sizeof(cand2) - 1u, "BCM43142A0-%04x-%04x.hcd",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        cand2[sizeof(cand2) - 1u] = '\0';
        candidates[candCount++] = cand2;
        _snprintf(cand3, sizeof(cand3) - 1u, "bt_%04x_%04x.hcd",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        cand3[sizeof(cand3) - 1u] = '\0';
        candidates[candCount++] = cand3;
        // Respaldo de instaladores antiguos que extraian bt_<vid>_<pid>_fw.bin.
        _snprintf(cand4, sizeof(cand4) - 1u, "bt_%04x_%04x_fw.bin",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        cand4[sizeof(cand4) - 1u] = '\0';
        candidates[candCount++] = cand4;
    }

    char path[320];
    char root[260];
    const char* foundName = NULL;
    bool found = false;
    if (ctx->fwOverride && ctx->fwOverride[0]) {
        found = FwStore_FindFirmware(ctx->appsDir, ctx->fwOverride, path, sizeof(path), root, sizeof(root));
        if (found) foundName = ctx->fwOverride;
    } else {
        found = FwStore_FindAnyFirmware(ctx->appsDir, candidates, candCount, &foundName,
                                        path, sizeof(path), root, sizeof(root));
    }
    const char* expected = foundName ? foundName : candidates[0];
    if (!found) {
        _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", expected);
        ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
        ctx->firmwareState = BTC_FW_MISSING;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Firmware no encontrado en %s (%s)", FwStore_GetRootsLabel(), expected);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        if (ctx->vendorId != 0x0A5Cu && !(ctx->fwOverride && ctx->fwOverride[0])) {
            // Marcas con chip Broadcom: la ROM funciona sin el parche, como en btbcm.
            LogInfo("[BT-FW][BCM] %s; se sigue con la ROM. Si falla, copia ahi ese archivo.", ctx->reason);
            ctx->firmwareState = BTC_FW_NOT_NEEDED;
            ctx->firmwareRequired = false;
            return true;
        }
        LogError("[BT-FW][BCM] %s", ctx->reason);
        return false;
    }
    _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", foundName);
    ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';

    FwFile fw;
    if (!FwStore_Open(path, &fw)) {
        ctx->firmwareState = BTC_FW_FAILED;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "No se pudo abrir %s", path);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    {
        u8 probeHdr[16];
        memset(probeHdr, 0, sizeof(probeHdr));
        const size_t got = FwStore_ReadAt(&fw, 0u, probeHdr, sizeof(probeHdr));
        const bool looksText = (got >= 4u &&
            (probeHdr[0] == '<' || memcmp(probeHdr, "<!DO", 4) == 0 ||
             memcmp(probeHdr, "<htm", 4) == 0 || memcmp(probeHdr, "HTTP", 4) == 0 ||
             memcmp(probeHdr, "404:", 4) == 0 || memcmp(probeHdr, "Not ", 4) == 0));
        if (fw.size < 16u || got < 6u || looksText) {
            FwStore_Close(&fw);
            ctx->firmwareState = BTC_FW_FAILED;
            _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                      "Firmware .hcd invalido o corrupto (%s, %u B)", foundName, static_cast<unsigned>(fw.size));
            ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
            LogError("[BT-FW][BCM] %s", ctx->reason);
            return false;
        }
    }
    LogInfo("[BT-FW][BCM] Cargando %s (%u B) para %04X:%04X...",
            foundName, static_cast<unsigned>(fw.size),
            static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));

    u8 evt[260]; u16 evtLen = 0;
    // Download_Minidriver (0xFC2E) antes del patchram, como en btbcm.
    if (!BtChipset_SendHciWait(ctx, 0xFC2Eu, NULL, 0u, evt, sizeof(evt), &evtLen, 1500u)) {
        LogInfo("[BT-FW][BCM] Aviso: Download_Minidriver 0xFC2E sin respuesta (continuando con .hcd).");
    } else {
        if (ctx->delayMs) ctx->delayMs(ctx->user, 50u);
    }

    bool ok = true;
    u32 off = 0u;
    u8 recHdr[3];
    while (off + 3u <= fw.size && ok) {
        if (FwStore_ReadAt(&fw, off, recHdr, 3u) != 3u) { ok = false; break; }
        off += 3u;
        const u16 op = static_cast<u16>(recHdr[0]) | (static_cast<u16>(recHdr[1]) << 8);
        const u8 plen = recHdr[2];
        u8 params[255];
        if (plen > 0u) {
            if (off + plen > fw.size || FwStore_ReadAt(&fw, off, params, plen) != plen) {
                ok = false; break;
            }
            off += plen;
        }
        if (!BtChipset_SendHciWait(ctx, op, plen > 0u ? params : NULL, plen,
                                   evt, sizeof(evt), &evtLen, 1500u)) {
            LogError("[BT-FW][BCM] Fallo en comando 0x%04X de %s (offset %u).",
                     static_cast<unsigned>(op), foundName, static_cast<unsigned>(off));
            ok = false;
            break;
        }
    }
    FwStore_Close(&fw);
    if (ctx->delayMs) ctx->delayMs(ctx->user, 150u);
    if (!ok) {
        ctx->firmwareState = BTC_FW_FAILED;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "Fallo enviando %s", foundName);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    ctx->firmwareState = BTC_FW_LOADED;
    ctx->reason[0] = '\0';
    LogInfo("[BT-FW][BCM] Patchram .hcd enviado correctamente (%s).", foundName);
    return true;
}

bool BtBroadcom_PostReset(BtChipsetContext* ctx) {
    return BtChipset_VerifyPostReset(ctx);
}

const BtChipsetOps kBtChipsetBroadcom = {
    "btbcm",
    BtBroadcom_Match,
    BtBroadcom_ApplyQuirks,
    BtBroadcom_LoadFirmware,
    BtBroadcom_PostReset
};
