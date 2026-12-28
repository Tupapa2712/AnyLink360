// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_chipset.h"
#include "firmware_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

namespace {

const u16 INTEL_OP_READ_VERSION = 0xFC05u;
const u16 INTEL_OP_READ_BOOTPARAM = 0xFC0Du;
const u16 INTEL_OP_SECURE_SEND = 0xFC09u;
const u16 INTEL_OP_RESET = 0xFC01u;
const u16 INTEL_OP_WRITE_DDC = 0xFC8Bu;
const u16 INTEL_OP_MFG = 0xFC11u;
const u16 INTEL_OP_RESET_CTRL = 0x0C03u;

bool IntelSecureSend(BtChipsetContext* ctx, FwFile* fw, u32 offset, u32 len, u8 fragmentType) {
    u8 buf[252];
    u32 done = 0u;
    while (done < len) {
        u32 chunk = len - done;
        if (chunk > 252u) chunk = 252u;
        if (FwStore_ReadAt(fw, offset + done, buf, chunk) != chunk) return false;
        u8 params[253];
        params[0] = fragmentType;
        memcpy(params + 1, buf, chunk);
        u8 evt[260]; u16 evtLen = 0;
        if (!BtChipset_SendHciWait(ctx, INTEL_OP_SECURE_SEND, params,
                                   static_cast<u8>(chunk + 1u), evt, sizeof(evt), &evtLen, 2500u)) {
            LogError("[BT-FW][INTEL] Fallo fragmento 0xFC09 tipo=0x%02X off=%u.",
                     static_cast<unsigned>(fragmentType), static_cast<unsigned>(offset + done));
            return false;
        }
        done += chunk;
    }
    return true;
}

bool LoadIntelSfi(BtChipsetContext* ctx, FwFile* fw, const char* name) {
    if (fw->size < 644u) {
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "%s demasiado pequeno (%u B)",
                  name, static_cast<unsigned>(fw->size));
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    u8 hdr16[16];
    memset(hdr16, 0, sizeof(hdr16));
    if (FwStore_ReadAt(fw, 0u, hdr16, sizeof(hdr16)) != sizeof(hdr16)) return false;
    const u32 cssVer = BtChipset_Le32(&hdr16[8]);
    u32 payloadOffset = 644u;
    bool hdrOk = false;
    if (cssVer == 0x00069700u && fw->size >= 2116u) {
        // Cabecera hybrida: CSS(128) + ECDSA pub(96) + ECDSA sig(96) + LMS pub(52) + LMS sig(1744).
        hdrOk = IntelSecureSend(ctx, fw, 0u, 128u, 0x00u) &&
                IntelSecureSend(ctx, fw, 128u, 96u, 0x03u) &&
                IntelSecureSend(ctx, fw, 224u, 96u, 0x02u) &&
                IntelSecureSend(ctx, fw, 320u, 52u, 0x05u) &&
                IntelSecureSend(ctx, fw, 372u, 1744u, 0x04u);
        payloadOffset = 2116u;
    } else if (cssVer == 0x00010000u || cssVer == 0x00020000u || cssVer == 0u) {
        // RSA/ECDSA: CSS(128) + PKey(256) + Signature(256) = 644 bytes.
        hdrOk = IntelSecureSend(ctx, fw, 0u, 128u, 0x00u) &&
                IntelSecureSend(ctx, fw, 128u, 256u, 0x03u) &&
                IntelSecureSend(ctx, fw, 388u, 256u, 0x02u);
        payloadOffset = 644u;
    } else {
        LogError("[BT-FW][INTEL] CSS header version 0x%08X no soportada en %s.",
                 static_cast<unsigned>(cssVer), name);
        return false;
    }
    if (!hdrOk) return false;

    LogInfo("[BT-FW][INTEL] Enviando payload .sfi %s desde offset %u (streaming)...",
            name, static_cast<unsigned>(payloadOffset));
    const u32 total = fw->size;
    for (u32 off = payloadOffset; off < total; ) {
        u32 chunk = total - off;
        if (chunk > 252u) chunk = 252u;
        u8 buf[252];
        if (FwStore_ReadAt(fw, off, buf, chunk) != chunk) return false;
        u8 params[253];
        params[0] = 0x01u;
        memcpy(params + 1, buf, chunk);
        u8 evt[260]; u16 evtLen = 0;
        if (!BtChipset_SendHciWait(ctx, INTEL_OP_SECURE_SEND, params,
                                   static_cast<u8>(chunk + 1u), evt, sizeof(evt), &evtLen, 2500u)) {
            LogError("[BT-FW][INTEL] Fallo fragmento payload en offset %u.", static_cast<unsigned>(off));
            return false;
        }
        off += chunk;
    }

    // Intel_Reset: soft reset, patch_enable=1, ddc_reload=0, boot_option=1, boot_param=0.
    u8 resetParams[8] = { 0x00u, 0x01u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u };
    u8 evt[260]; u16 evtLen = 0;
    if (!BtChipset_SendHciWait(ctx, INTEL_OP_RESET, resetParams, sizeof(resetParams),
                               evt, sizeof(evt), &evtLen, 1500u)) {
        LogError("[BT-FW][INTEL] Intel_Reset (0xFC01) sin respuesta tras %s.", name);
        return false;
    }
    if (ctx->delayMs) ctx->delayMs(ctx->user, 300u);
    return true;
}

bool LoadIntelBseq(BtChipsetContext* ctx, FwFile* fw, const char* name) {
    LogInfo("[BT-FW][INTEL] Cargando bootloader legacy .bseq %s (%u B) en streaming...",
            name, static_cast<unsigned>(fw->size));
    u8 evt[260]; u16 evtLen = 0;
    u8 enter[2] = { 0x01u, 0x00u };
    BtChipset_SendHciWait(ctx, INTEL_OP_MFG, enter, 2u, evt, sizeof(evt), &evtLen, 1200u);
    if (ctx->delayMs) ctx->delayMs(ctx->user, 50u);

    bool ok = true;
    u32 off = 0u;
    u32 records = 0u;
    while (off < fw->size && ok) {
        u8 prefix = 0u;
        if (FwStore_ReadAt(fw, off, &prefix, 1u) != 1u) { ok = false; break; }
        ++off;
        if (prefix != 0x01u) {
            LogError("[BT-FW][INTEL] .bseq corrupto: prefijo 0x%02X en offset %u.",
                     static_cast<unsigned>(prefix), static_cast<unsigned>(off - 1u));
            ok = false; break;
        }
        u8 ch[3];
        if (FwStore_ReadAt(fw, off, ch, 3u) != 3u) { ok = false; break; }
        off += 3u;
        const u16 opcode = BtChipset_Le16(&ch[0]);
        const u8 plen = ch[2];
        u8 params[255];
        if (plen > 0u) {
            if (FwStore_ReadAt(fw, off, params, plen) != plen) { ok = false; break; }
            off += plen;
        }
        ++records;
        if (!BtChipset_SendHciWait(ctx, opcode, plen > 0u ? params : NULL, plen,
                                   evt, sizeof(evt), &evtLen, 1600u)) {
            LogError("[BT-FW][INTEL] Fallo comando 0x%04X del .bseq (registro %u).",
                     static_cast<unsigned>(opcode), static_cast<unsigned>(records));
            ok = false; break;
        }
        // Consumir eventos esperados embebidos (prefijo 0x02 + hdr(2) + params).
        while (off < fw->size) {
            u8 next = 0u;
            if (FwStore_ReadAt(fw, off, &next, 1u) != 1u) break;
            if (next != 0x02u) break;
            ++off;
            u8 eh[2];
            if (FwStore_ReadAt(fw, off, eh, 2u) != 2u) { ok = false; break; }
            off += 2u;
            const u16 elen = eh[1];
            if (off + elen > fw->size) { ok = false; break; }
            off += elen;
        }
    }
    u8 exitMfg[2] = { 0x00u, 0x02u }; // reset con patch activado
    BtChipset_SendHciWait(ctx, INTEL_OP_MFG, exitMfg, 2u, evt, sizeof(evt), &evtLen, 1500u);
    if (ctx->delayMs) ctx->delayMs(ctx->user, 250u);
    if (ok) LogInfo("[BT-FW][INTEL] .bseq enviado (%u comandos).", static_cast<unsigned>(records));
    return ok;
}

bool LoadIntelDdc(BtChipsetContext* ctx, const char* ddcName) {
    char path[320], root[260];
    if (!ddcName || !ddcName[0]) return true;
    if (!FwStore_FindFirmware(ctx->appsDir, ddcName, path, sizeof(path), root, sizeof(root))) {
        return true; // opcional
    }
    FwFile ddc;
    if (!FwStore_Open(path, &ddc)) return true;
    LogInfo("[BT-FW][INTEL] Aplicando DDC opcional %s (%u B)...", ddcName, static_cast<unsigned>(ddc.size));
    bool ok = true;
    u32 off = 0u;
    u8 evt[260]; u16 evtLen = 0;
    while (off < ddc.size && ok) {
        u8 lenByte = 0u;
        if (FwStore_ReadAt(&ddc, off, &lenByte, 1u) != 1u) { ok = false; break; }
        const u32 cmdPlen = static_cast<u32>(lenByte) + 1u;
        if (cmdPlen < 3u || cmdPlen > 255u || off + cmdPlen > ddc.size) {
            LogError("[BT-FW][INTEL] DDC malformado en offset %u.", static_cast<unsigned>(off));
            ok = false; break;
        }
        u8 rec[255];
        if (FwStore_ReadAt(&ddc, off, rec, cmdPlen) != cmdPlen) { ok = false; break; }
        if (!BtChipset_SendHciWait(ctx, INTEL_OP_WRITE_DDC, rec, static_cast<u8>(cmdPlen),
                                   evt, sizeof(evt), &evtLen, 1500u)) {
            ok = false; break;
        }
        off += cmdPlen;
    }
    FwStore_Close(&ddc);
    return ok;
}

} // namespace

bool BtIntel_Match(const BtChipsetContext* ctx) {
    if (!ctx) return false;
    return (ctx->manufacturerId == 0x0002u) || (ctx->vendorId == 0x8087u);
}

void BtIntel_ApplyQuirks(BtChipsetContext* ctx) {
    if (!ctx) return;
    ctx->familyId = BTCHIP_INTEL;
    _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "Intel");
    ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
    ctx->quirks |= BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD;
}

bool BtIntel_LoadFirmware(BtChipsetContext* ctx) {
    if (!ctx) return false;
    ctx->firmwareState = BTC_FW_NOT_ATTEMPTED;
    ctx->firmwareRequired = true;

    u8 evt[260]; u16 evtLen = 0;
    if (!BtChipset_SendHciWait(ctx, INTEL_OP_READ_VERSION, NULL, 0u,
                               evt, sizeof(evt), &evtLen, 1600u) ||
        evtLen < 15u || evt[5] != 0x00u) {
        ctx->firmwareState = BTC_FW_FAILED;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Intel_Read_Version (0xFC05) fallo o respuesta invalida");
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        LogError("[BT-FW][INTEL] %s", ctx->reason);
        return false;
    }
    const u8 hwPlatform = evt[6];
    const u8 hwVariant  = evt[7];
    const u8 hwRevision = evt[8];
    const u8 fwVariant  = evt[9];
    const u8 fwRevision = evt[10];
    const u8 fwBuildNum = evt[11];
    const u8 fwBuildWw  = evt[12];
    const u8 fwBuildYy  = evt[13];
    LogInfo("[BT-FW][INTEL] version: hw_platform=0x%02X hw_variant=0x%02X hw_rev=0x%02X "
            "fw_variant=0x%02X fw_rev=0x%02X build=0x%02X ww=%u yy=%u",
            static_cast<unsigned>(hwPlatform), static_cast<unsigned>(hwVariant),
            static_cast<unsigned>(hwRevision), static_cast<unsigned>(fwVariant),
            static_cast<unsigned>(fwRevision), static_cast<unsigned>(fwBuildNum),
            static_cast<unsigned>(fwBuildWw), static_cast<unsigned>(fwBuildYy));

    // fw_variant 0x23 = operational; 0x06 = bootloader legacy; TLV: 0x03 operativo / 0x01 bootloader.
    if (fwVariant == 0x23u || fwVariant == 0x03u) {
        ctx->firmwareState = BTC_FW_NOT_NEEDED;
        ctx->firmwareRequired = false;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Intel firmware ya operativo (fw_variant=0x%02X)", static_cast<unsigned>(fwVariant));
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        LogInfo("[BT-FW][INTEL] %s; no se requiere descarga.", ctx->reason);
        return true;
    }

    u16 devRevid = 0u;
    bool haveBootParams = false;
    if (fwVariant == 0x06u) {
        evtLen = 0;
        if (BtChipset_SendHciWait(ctx, INTEL_OP_READ_BOOTPARAM, NULL, 0u,
                                  evt, sizeof(evt), &evtLen, 1500u) &&
            evtLen >= 12u && evt[5] == 0x00u) {
            devRevid = static_cast<u16>(evt[10]) | (static_cast<u16>(evt[11]) << 8);
            haveBootParams = true;
        }
    }

    char cand[8][80];
    const char* sfiNames[8]; int sfiCount = 0;
    const char* bseqNames[8]; int bseqCount = 0;
    if (ctx->fwOverride && ctx->fwOverride[0]) {
        _snprintf(cand[0], sizeof(cand[0]) - 1u, "%s", ctx->fwOverride);
        cand[0][sizeof(cand[0]) - 1u] = '\0';
        if (strstr(cand[0], ".bseq")) bseqNames[bseqCount++] = cand[0];
        else sfiNames[sfiCount++] = cand[0];
    } else {
        int ci = 0;
        if (haveBootParams && (hwVariant == 0x0Bu || hwVariant == 0x0Cu)) {
            _snprintf(cand[ci], sizeof(cand[ci]) - 1u, "ibt-%u-%u.sfi",
                      static_cast<unsigned>(hwVariant), static_cast<unsigned>(devRevid));
            cand[ci][sizeof(cand[ci]) - 1u] = '\0';
            sfiNames[sfiCount++] = cand[ci++];
        }
        if (hwVariant >= 0x11u && hwVariant <= 0x14u) {
            _snprintf(cand[ci], sizeof(cand[ci]) - 1u, "ibt-%u-%u-%u.sfi",
                      static_cast<unsigned>(hwVariant), static_cast<unsigned>(hwRevision),
                      static_cast<unsigned>(fwRevision));
            cand[ci][sizeof(cand[ci]) - 1u] = '\0';
            sfiNames[sfiCount++] = cand[ci++];
        }
        _snprintf(cand[ci], sizeof(cand[ci]) - 1u, "ibt-hw-%x.%x.%x-fw-%x.%x.%x.%x.%x.bseq",
                  static_cast<unsigned>(hwPlatform), static_cast<unsigned>(hwVariant),
                  static_cast<unsigned>(hwRevision), static_cast<unsigned>(fwVariant),
                  static_cast<unsigned>(fwRevision), static_cast<unsigned>(fwBuildNum),
                  static_cast<unsigned>(fwBuildWw), static_cast<unsigned>(fwBuildYy));
        cand[ci][sizeof(cand[ci]) - 1u] = '\0';
        bseqNames[bseqCount++] = cand[ci++];
        _snprintf(cand[ci], sizeof(cand[ci]) - 1u, "ibt-hw-%x.%x.bseq",
                  static_cast<unsigned>(hwPlatform), static_cast<unsigned>(hwVariant));
        cand[ci][sizeof(cand[ci]) - 1u] = '\0';
        bseqNames[bseqCount++] = cand[ci++];
        // Nombres genericos de respaldo por variante.
        _snprintf(cand[ci], sizeof(cand[ci]) - 1u, "ibt-%x-%x.sfi",
                  static_cast<unsigned>(hwVariant), static_cast<unsigned>(devRevid));
        cand[ci][sizeof(cand[ci]) - 1u] = '\0';
        sfiNames[sfiCount++] = cand[ci++];
    }

    char path[320];
    char root[260];
    const char* foundName = NULL;
    bool useBseq = false;
    bool found = false;
    if (sfiCount > 0) {
        found = FwStore_FindAnyFirmware(ctx->appsDir, sfiNames, sfiCount, &foundName,
                                        path, sizeof(path), root, sizeof(root));
    }
    if (!found && bseqCount > 0) {
        found = FwStore_FindAnyFirmware(ctx->appsDir, bseqNames, bseqCount, &foundName,
                                        path, sizeof(path), root, sizeof(root));
        useBseq = found;
    }
    if (!found && !(ctx->fwOverride && ctx->fwOverride[0])) {
        // Ultimo recurso: firmware legado extraido por instaladores antiguos.
        char legacy[48];
        _snprintf(legacy, sizeof(legacy) - 1u, "bt_%04x_%04x_fw.bin",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        legacy[sizeof(legacy) - 1u] = '\0';
        if (FwStore_FindFirmware(ctx->appsDir, legacy, path, sizeof(path), root, sizeof(root))) {
            found = true;
            foundName = legacy;
            useBseq = (strstr(legacy, ".bseq") != NULL);
        }
    }
    if (!found) {
        const char* expected = sfiCount > 0 ? sfiNames[0] : (bseqCount > 0 ? bseqNames[0] : "ibt-*.sfi");
        _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", expected);
        ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
        ctx->firmwareState = BTC_FW_MISSING;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Firmware no encontrado en %s (%s)", FwStore_GetRootsLabel(), expected);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        LogError("[BT-FW][INTEL] %s", ctx->reason);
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
    bool ok = useBseq ? LoadIntelBseq(ctx, &fw, foundName) : LoadIntelSfi(ctx, &fw, foundName);
    FwStore_Close(&fw);
    if (!ok) {
        ctx->firmwareState = BTC_FW_FAILED;
        if (ctx->reason[0] == '\0') {
            _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "Fallo cargando %s", foundName);
            ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        }
        return false;
    }

    // DDC opcional (solo si existe en firmware\).
    char ddcName[80];
    ddcName[0] = '\0';
    if (ctx->cfgOverride && ctx->cfgOverride[0]) {
        _snprintf(ddcName, sizeof(ddcName) - 1u, "%s", ctx->cfgOverride);
    } else if (!useBseq) {
        // Mismo nombre que el .sfi cargado, que ya lleva la revision del chip.
        _snprintf(ddcName, sizeof(ddcName) - 1u, "%s", foundName);
        ddcName[sizeof(ddcName) - 1u] = '\0';
        char* ext = strstr(ddcName, ".sfi");
        if (ext) memcpy(ext, ".ddc", 4u);
        else ddcName[0] = '\0';
    }
    ddcName[sizeof(ddcName) - 1u] = '\0';
    if (ddcName[0]) {
        if (LoadIntelDdc(ctx, ddcName)) {
            _snprintf(ctx->firmwareConfigFile, sizeof(ctx->firmwareConfigFile) - 1u, "%s", ddcName);
            ctx->firmwareConfigFile[sizeof(ctx->firmwareConfigFile) - 1u] = '\0';
        }
    }
    ctx->firmwareState = BTC_FW_LOADED;
    ctx->firmwareRequired = true;
    ctx->reason[0] = '\0';
    LogInfo("[BT-FW][INTEL] Firmware %s cargado correctamente.", foundName);
    return true;
}

bool BtIntel_PostReset(BtChipsetContext* ctx) {
    return BtChipset_VerifyPostReset(ctx);
}

const BtChipsetOps kBtChipsetIntel = {
    "btintel",
    BtIntel_Match,
    BtIntel_ApplyQuirks,
    BtIntel_LoadFirmware,
    BtIntel_PostReset
};
