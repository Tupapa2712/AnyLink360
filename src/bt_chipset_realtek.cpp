// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_chipset.h"
#include "firmware_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

namespace {

const u16 HCI_OP_RESET_CTRL     = 0x0C03u;
const u16 HCI_OP_READ_LOCAL_VER = 0x1001u;
const u16 HCI_OP_RTL_READ_ROM   = 0xFC6Du;
const u16 HCI_OP_RTL_DOWNLOAD   = 0xFC20u;

const char* ResolveByVersion(u16 lmpSub, u16 hciRev) {
    switch (lmpSub) {
        case 0x8761u:
            if (hciRev == 0x000Au) return "rtl8761a_fw.bin";
            if (hciRev == 0x000Eu || hciRev == 0x000Cu) return "rtl8761cu_fw.bin";
            return "rtl8761bu_fw.bin";
        case 0x1200u:
            return "rtl8723a_fw.bin";
        case 0x8703u:
            return "rtl8723cs_xx_fw.bin";
        case 0x8723u:
            return (hciRev == 0x000Du) ? "rtl8723d_fw.bin" : "rtl8723b_fw.bin";
        case 0x8821u:
            if (hciRev == 0x000Au) return "rtl8821a_fw.bin";
            if (hciRev == 0x000Cu) return "rtl8821c_fw.bin";
            return "rtl8821cs_fw.bin";
        case 0x8822u:
            if (hciRev == 0x000Bu) return "rtl8822b_fw.bin";
            if (hciRev == 0x000Cu) return "rtl8822cu_fw.bin";
            return "rtl8822cs_fw.bin";
        case 0x8812u:
            return "rtl8812ae_fw.bin";
        case 0x8851u:
            return "rtl8851bu_fw.bin";
        case 0x8852u:
            if (hciRev == 0x000Au) return "rtl8852au_fw.bin";
            if (hciRev == 0x000Bu) return "rtl8852bu_fw.bin";
            if (hciRev == 0x0087u) return "rtl8852btu_fw.bin";
            return "rtl8852cu_fw_v2.bin";
        case 0x8922u:
            return "rtl8922au_fw.bin";
        default:
            return NULL;
    }
}

void MakeConfigName(const char* fwName, char* out, size_t cap) {
    out[0] = '\0';
    if (!fwName) return;
    const char* tag = strstr(fwName, "_fw");
    if (!tag) return;
    const size_t prefix = static_cast<size_t>(tag - fwName);
    _snprintf(out, cap, "%.*s_config.bin", static_cast<int>(prefix), fwName);
    out[cap - 1u] = '\0';
}

bool SendWait(BtChipsetContext* ctx, u16 op, const u8* params, u8 plen,
              u8* evt, u16 cap, u16* outLen, u32 timeoutMs) {
    u16 len = 0;
    if (!ctx || !ctx->sendHciCmdWait) return false;
    const bool ok = ctx->sendHciCmdWait(ctx->user, op, params, plen, evt, cap, &len, timeoutMs);
    if (outLen) *outLen = len;
    return ok;
}

bool ReadRomVersion(BtChipsetContext* ctx, u8* outRom) {
    if (outRom) *outRom = 1u;
    u8 evt[260]; u16 len = 0;
    if (SendWait(ctx, HCI_OP_RTL_READ_ROM, NULL, 0u, evt, sizeof(evt), &len, 1200u) &&
        len >= 7u && evt[0] == 0x0Eu && evt[5] == 0x00u) {
        if (outRom) *outRom = evt[6];
        return true;
    }
    return false;
}

// Envia un firmware Realtek ya seleccionado (EPATCH "Realtech", RTBTCore v2 o
// binario plano) + config por streaming. No carga archivos en RAM.
bool DownloadRealtek(BtChipsetContext* ctx, FwFile* fw, const char* fwName,
                     FwFile* cfg, const char* cfgName) {
    u8 evt[260]; u16 evtLen = 0;
    const u32 cfgSize = (cfg && cfg->isOpen) ? cfg->size : 0u;
    u8 hdr[32];
    memset(hdr, 0, sizeof(hdr));
    const size_t hdrGot = FwStore_ReadAt(fw, 0u, hdr, 24u);
    bool ok = true;

    if (fw->size >= 24u && hdrGot >= 24u && memcmp(hdr, "RTBTCore", 8) == 0) {
        const u32 numSections = BtChipset_Le32(&hdr[16]);
        struct RtlV2Sub { u32 off; u32 len; u8 prio; u8 eco; };
        RtlV2Sub subs[64];
        int subCount = 0;
        int prioOrder[64];
        u8 romVer = 1u;
        ReadRomVersion(ctx, &romVer);
        const u8 wantEco = static_cast<u8>(romVer + 1u);
        u32 secOff = 20u;
        bool parseOk = (numSections > 0u && numSections <= 64u);
        for (u32 si = 0u; si < numSections && parseOk; ++si) {
            u8 sh[8];
            if (secOff + 8u > fw->size || FwStore_ReadAt(fw, secOff, sh, 8u) != 8u) {
                parseOk = false; break;
            }
            const u32 opcode = BtChipset_Le32(&sh[0]);
            const u32 slen   = BtChipset_Le32(&sh[4]);
            secOff += 8u;
            if (slen > fw->size - secOff) { parseOk = false; break; }
            if (opcode == 1u || opcode == 2u || opcode == 3u) {
                u8 ch[4];
                if (slen < 4u || FwStore_ReadAt(fw, secOff, ch, 4u) != 4u) { parseOk = false; break; }
                const u16 numSubs = BtChipset_Le16(&ch[0]);
                u32 p = secOff + 4u;
                const u32 secEnd = secOff + slen;
                for (u16 sub = 0u; sub < numSubs; ++sub) {
                    u8 subHdr[8];
                    if (p + 8u > secEnd || FwStore_ReadAt(fw, p, subHdr, 8u) != 8u) {
                        parseOk = false; break;
                    }
                    const u8 eco = subHdr[0];
                    const u8 prio = subHdr[1];
                    const u32 dlen = BtChipset_Le32(&subHdr[4]);
                    p += 8u;
                    if (dlen > secEnd - p) { parseOk = false; break; }
                    if (opcode != 3u && eco == wantEco) {
                        if (subCount >= 64) { parseOk = false; break; }
                        subs[subCount].off = p;
                        subs[subCount].len = dlen;
                        subs[subCount].prio = prio;
                        subs[subCount].eco = eco;
                        ++subCount;
                    }
                    p += dlen;
                }
            }
            secOff += slen;
        }
        if (!parseOk || subCount == 0) {
            LogError("[BT-FW][RTL] RTBTCore v2 invalido o sin subsecciones eco=%u en %s.",
                     static_cast<unsigned>(wantEco), fwName);
            return false;
        }
        for (int i = 0; i < subCount; ++i) prioOrder[i] = i;
        for (int i = 1; i < subCount; ++i) {
            const int key = prioOrder[i];
            int j = i - 1;
            while (j >= 0 && subs[prioOrder[j]].prio > subs[key].prio) {
                prioOrder[j + 1] = prioOrder[j];
                --j;
            }
            prioOrder[j + 1] = key;
        }
        u32 fwTotal = 0u;
        u32 segStart[64];
        for (int i = 0; i < subCount; ++i) {
            segStart[i] = fwTotal;
            const u32 l = subs[prioOrder[i]].len;
            if (l > 0x7FFFFFFFu - fwTotal) { parseOk = false; break; }
            fwTotal += l;
        }
        if (!parseOk) return false;
        const u32 totalPayload = fwTotal + cfgSize;
        const u32 totalFrags = (totalPayload + 251u) / 252u;
        LogInfo("[BT-FW][RTL] RTBTCore %s (eco=%u subs=%d fw=%u B) + %s (%u B) -> %u frags...",
                fwName, static_cast<unsigned>(wantEco), subCount, static_cast<unsigned>(fwTotal),
                (cfgName && cfgName[0]) ? cfgName : "(sin config)",
                static_cast<unsigned>(cfgSize), static_cast<unsigned>(totalFrags));
        u16 j = 0u;
        for (u32 pos = 0u; pos < totalPayload && ok; ) {
            const size_t n = (totalPayload - pos >= 252u) ? 252u : static_cast<size_t>(totalPayload - pos);
            u8 chunk[252];
            size_t gen = 0u;
            while (gen < n) {
                const u32 cur = pos + static_cast<u32>(gen);
                if (cur < fwTotal) {
                    int seg = 0;
                    for (int s2 = 0; s2 < subCount; ++s2) {
                        if (cur >= segStart[s2] && cur < segStart[s2] + subs[prioOrder[s2]].len) {
                            seg = s2; break;
                        }
                    }
                    const RtlV2Sub& e = subs[prioOrder[seg]];
                    const u32 inSeg = cur - segStart[seg];
                    size_t take = static_cast<size_t>(e.len - inSeg);
                    if (take > n - gen) take = n - gen;
                    if (FwStore_ReadAt(fw, e.off + inSeg, chunk + gen, take) != take) { ok = false; break; }
                    gen += take;
                } else if (cfgSize > 0u && cfg && cfg->isOpen) {
                    const u32 cOff = cur - fwTotal;
                    size_t take = static_cast<size_t>(cfgSize - cOff);
                    if (take > n - gen) take = n - gen;
                    if (FwStore_ReadAt(cfg, cOff, chunk + gen, take) != take) { ok = false; break; }
                    gen += take;
                } else {
                    break;
                }
            }
            if (!ok) break;
            u8 params[253];
            u8 index = static_cast<u8>(j++);
            if (index == 0x7Fu) j = 1u;
            u8 indexByte = index;
            if (pos + static_cast<u32>(n) >= totalPayload) indexByte |= 0x80u;
            params[0] = indexByte;
            memcpy(params + 1, chunk, n);
            if (!SendWait(ctx, HCI_OP_RTL_DOWNLOAD, params, static_cast<u8>(n + 1u),
                          evt, sizeof(evt), &evtLen, 3000u)) {
                LogError("[BT-FW][RTL] Fallo en fragmento RTBTCore en %s.", fwName);
                ok = false; break;
            }
            pos += static_cast<u32>(n);
        }
    } else if (fw->size >= 24u && hdrGot >= 14u && memcmp(hdr, "Realtech", 8) == 0) {
        u8 romVer = 1u;
        ReadRomVersion(ctx, &romVer);
        const u16 targetChipId = static_cast<u16>(romVer + 1u);
        const u16 numPatches = BtChipset_Le16(&hdr[12]);
        if (numPatches == 0u || numPatches > 32u) {
            LogError("[BT-FW][RTL] EPATCH numPatches invalido (%u) en %s.",
                     static_cast<unsigned>(numPatches), fwName);
            return false;
        }
        u8 tbl[32 * 8];
        const size_t tblBytes = static_cast<size_t>(numPatches) * 8u;
        if (FwStore_ReadAt(fw, 14u, tbl, tblBytes) != tblBytes) return false;
        int chosen = -1;
        for (int p = 0; p < static_cast<int>(numPatches); ++p) {
            if (BtChipset_Le16(&tbl[p * 2]) == targetChipId) { chosen = p; break; }
        }
        if (chosen < 0) {
            LogError("[BT-FW][RTL] EPATCH sin bloque para chip id=%u en %s.",
                     static_cast<unsigned>(targetChipId), fwName);
            return false;
        }
        const u32 patchLen = BtChipset_Le16(&tbl[numPatches * 2 + chosen * 2]);
        const u32 patchOff = BtChipset_Le32(&tbl[numPatches * 4 + chosen * 4]);
        if (patchLen < 4u || patchOff >= fw->size || patchLen > fw->size - patchOff) {
            LogError("[BT-FW][RTL] EPATCH bloque invalido off=%u len=%u en %s.",
                     static_cast<unsigned>(patchOff), static_cast<unsigned>(patchLen), fwName);
            return false;
        }
        const u32 totalPayload = patchLen + cfgSize;
        const u32 totalFrags = (totalPayload + 251u) / 252u;
        LogInfo("[BT-FW][RTL] EPATCH %s (rom=%u id=%u off=%u len=%u) + %s (%u B) -> %u frags...",
                fwName, static_cast<unsigned>(romVer), static_cast<unsigned>(targetChipId),
                static_cast<unsigned>(patchOff), static_cast<unsigned>(patchLen),
                (cfgName && cfgName[0]) ? cfgName : "(sin config)",
                static_cast<unsigned>(cfgSize), static_cast<unsigned>(totalFrags));
        u16 j = 0u;
        for (u32 pos = 0u; pos < totalPayload && ok; ) {
            const size_t n = (totalPayload - pos >= 252u) ? 252u : static_cast<size_t>(totalPayload - pos);
            u8 chunk[252];
            size_t gen = 0u;
            while (gen < n) {
                const u32 cur = pos + static_cast<u32>(gen);
                if (cur < patchLen - 4u) {
                    size_t take = static_cast<size_t>((patchLen - 4u) - cur);
                    if (take > n - gen) take = n - gen;
                    if (FwStore_ReadAt(fw, patchOff + cur, chunk + gen, take) != take) { ok = false; break; }
                    gen += take;
                } else if (cur < patchLen) {
                    const size_t vOff = static_cast<size_t>(cur - (patchLen - 4u));
                    chunk[gen++] = hdr[8u + vOff];
                } else if (cfgSize > 0u && cfg && cfg->isOpen) {
                    const u32 cOff = cur - patchLen;
                    size_t take = static_cast<size_t>(cfgSize - cOff);
                    if (take > n - gen) take = n - gen;
                    if (FwStore_ReadAt(cfg, cOff, chunk + gen, take) != take) { ok = false; break; }
                    gen += take;
                } else {
                    break;
                }
            }
            if (!ok) break;
            u8 params[253];
            u8 index = static_cast<u8>(j++);
            if (index == 0x7Fu) j = 1u;
            u8 indexByte = index;
            if (pos + static_cast<u32>(n) >= totalPayload) indexByte |= 0x80u;
            params[0] = indexByte;
            memcpy(params + 1, chunk, n);
            if (!SendWait(ctx, HCI_OP_RTL_DOWNLOAD, params, static_cast<u8>(n + 1u),
                          evt, sizeof(evt), &evtLen, 3000u)) {
                LogError("[BT-FW][RTL] Fallo en fragmento EPATCH en %s.", fwName);
                ok = false; break;
            }
            pos += static_cast<u32>(n);
        }
    } else {
        const u32 totalPayload = fw->size + cfgSize;
        const u32 totalFrags = (totalPayload + 251u) / 252u;
        LogInfo("[BT-FW][RTL] Binario plano %s (%u B) + %s (%u B) -> %u frags...",
                fwName, static_cast<unsigned>(fw->size),
                (cfgName && cfgName[0]) ? cfgName : "(sin config)",
                static_cast<unsigned>(cfgSize), static_cast<unsigned>(totalFrags));
        u16 j = 0u;
        for (u32 pos = 0u; pos < totalPayload && ok; ) {
            const size_t n = (totalPayload - pos >= 252u) ? 252u : static_cast<size_t>(totalPayload - pos);
            u8 chunk[252];
            size_t gen = 0u;
            while (gen < n) {
                const u32 cur = pos + static_cast<u32>(gen);
                if (cur < fw->size) {
                    size_t take = static_cast<size_t>(fw->size - cur);
                    if (take > n - gen) take = n - gen;
                    if (FwStore_ReadAt(fw, cur, chunk + gen, take) != take) { ok = false; break; }
                    gen += take;
                } else if (cfgSize > 0u && cfg && cfg->isOpen) {
                    const u32 cOff = cur - fw->size;
                    size_t take = static_cast<size_t>(cfgSize - cOff);
                    if (take > n - gen) take = n - gen;
                    if (FwStore_ReadAt(cfg, cOff, chunk + gen, take) != take) { ok = false; break; }
                    gen += take;
                } else {
                    break;
                }
            }
            if (!ok) break;
            u8 params[253];
            u8 index = static_cast<u8>(j++);
            if (index == 0x7Fu) j = 1u;
            u8 indexByte = index;
            if (pos + static_cast<u32>(n) >= totalPayload) indexByte |= 0x80u;
            params[0] = indexByte;
            memcpy(params + 1, chunk, n);
            if (!SendWait(ctx, HCI_OP_RTL_DOWNLOAD, params, static_cast<u8>(n + 1u),
                          evt, sizeof(evt), &evtLen, 3000u)) {
                LogError("[BT-FW][RTL] Fallo en fragmento de %s.", fwName);
                ok = false; break;
            }
            pos += static_cast<u32>(n);
        }
    }
    return ok;
}

} // namespace

bool BtRealtek_Match(const BtChipsetContext* ctx) {
    if (!ctx) return false;
    if (ctx->manufacturerId == 0x005Du) return true;
    // Marcas que casi siempre montan Realtek, salvo que el chip diga que es otro.
    if (ctx->manufacturerId == 0x000Fu || ctx->manufacturerId == 0x0046u) return false;
    switch (ctx->vendorId) {
        case 0x0BDAu: case 0x2357u: case 0x0B05u: case 0x2550u:
        case 0x2C4Eu: case 0x37ADu: case 0x2B89u: case 0x6655u: case 0x7392u:
            return true;
        default:
            return false;
    }
}

void BtRealtek_ApplyQuirks(BtChipsetContext* ctx) {
    if (!ctx) return;
    ctx->familyId = BTCHIP_REALTEK;
    _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "Realtek");
    ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
    ctx->quirks |= BT_QUIRK_NO_SUSPEND | BT_QUIRK_NEEDS_FIRMWARE_UPLOAD;
}

bool BtRealtek_LoadFirmware(BtChipsetContext* ctx) {
    if (!ctx) return false;
    ctx->firmwareState = BTC_FW_NOT_ATTEMPTED;
    ctx->firmwareRequired = true;

    const char* primary = NULL;
    if (ctx->fwOverride && ctx->fwOverride[0]) {
        primary = ctx->fwOverride;
    } else {
        primary = ResolveByVersion(ctx->lmpSubversion, ctx->hciRevision);
    }
    if (!primary) {
        if (ctx->lmpSubversion == 0xD922u && ctx->hciRevision == 0xDFC6u) {
            ctx->firmwareState = BTC_FW_NOT_NEEDED;
            ctx->firmwareRequired = false;
            _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                      "Realtek RTL8761BU post-FW ya activo (lmpSub=0xD922 hciRev=0xDFC6)");
            ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
            LogInfo("[BT-FW][RTL] %s; se reutiliza estado post-FW.", ctx->reason);
            return true;
        }
        ctx->firmwareState = BTC_FW_NOT_NEEDED;
        ctx->firmwareRequired = false;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Realtek lmpSub=0x%04X hciRev=0x%04X sin mapeo de firmware",
                  static_cast<unsigned>(ctx->lmpSubversion),
                  static_cast<unsigned>(ctx->hciRevision));
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        LogInfo("[BT-FW][RTL] %s; se continua con ROM/HCI generico.", ctx->reason);
        return true;
    }

    const char* alt1 = NULL;
    const char* alt2 = NULL;
    if (!(ctx->fwOverride && ctx->fwOverride[0])) {
        if (strcmp(primary, "rtl8852cu_fw_v2.bin") == 0) alt1 = "rtl8852cu_fw.bin";
        else if (strcmp(primary, "rtl8852cu_fw.bin") == 0) alt1 = "rtl8852cu_fw_v2.bin";
        else if (strcmp(primary, "rtl8761bu_fw.bin") == 0) alt1 = "rtl8761b_fw.bin";
        else if (strcmp(primary, "rtl8761b_fw.bin") == 0) alt1 = "rtl8761bu_fw.bin";
        else if (strcmp(primary, "rtl8822cu_fw.bin") == 0) { alt1 = "rtl8822cs_fw.bin"; alt2 = "rtl8822b_fw.bin"; }
        else if (strcmp(primary, "rtl8822cs_fw.bin") == 0) { alt1 = "rtl8822cu_fw.bin"; alt2 = "rtl8822b_fw.bin"; }
        else if (strcmp(primary, "rtl8821c_fw.bin") == 0) { alt1 = "rtl8821cs_fw.bin"; alt2 = "rtl8821a_fw.bin"; }
        else if (strcmp(primary, "rtl8821cs_fw.bin") == 0) { alt1 = "rtl8821c_fw.bin"; alt2 = "rtl8821a_fw.bin"; }
        else if (strcmp(primary, "rtl8723cs_xx_fw.bin") == 0) { alt1 = "rtl8723b_fw.bin"; alt2 = "rtl8723bs_fw.bin"; }
        else if (strcmp(primary, "rtl8723b_fw.bin") == 0) alt1 = "rtl8723bs_fw.bin";
    }
    // Fallbacks por VID:PID usados por el instalador de PC
    // (bt_<vid>_<pid>_fw.bin) y por el nombre canonico si hay override.
    char vidPidFw[48];
    _snprintf(vidPidFw, sizeof(vidPidFw) - 1u, "bt_%04x_%04x_fw.bin",
              static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
    vidPidFw[sizeof(vidPidFw) - 1u] = '\0';
    const char* resolved = ResolveByVersion(ctx->lmpSubversion, ctx->hciRevision);
    const char* names[6];
    int nameCount = 0;
    names[nameCount++] = primary;
    if (alt1) names[nameCount++] = alt1;
    if (alt2) names[nameCount++] = alt2;
    if (ctx->fwOverride && ctx->fwOverride[0] && resolved && strcmp(resolved, primary) != 0) {
        names[nameCount++] = resolved;
    }
    if (strcmp(vidPidFw, primary) != 0) names[nameCount++] = vidPidFw;

    char fwPath[320];
    char fwRoot[260];
    char fwDir[260];
    const char* chosen = primary;
    const char* foundName = NULL;
    const bool found = FwStore_FindAnyFirmware(ctx->appsDir, names, nameCount, &foundName,
                                               fwPath, sizeof(fwPath), fwRoot, sizeof(fwRoot));
    if (found && foundName) {
        chosen = foundName;
        if (strcmp(chosen, primary) != 0) {
            LogInfo("[BT-FW][RTL] %s no esta en el pack; usando alternativa %s.", primary, chosen);
        }
    }
    _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", chosen);
    ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
    if (!found) {
        ctx->firmwareState = BTC_FW_MISSING;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Firmware no encontrado en %s (%s)", FwStore_GetRootsLabel(), chosen);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        LogError("[BT-FW][RTL] %s", ctx->reason);
        return false;
    }

    char cfgName[80] = "";
    if (ctx->cfgOverride && ctx->cfgOverride[0]) {
        _snprintf(cfgName, sizeof(cfgName) - 1u, "%s", ctx->cfgOverride);
        cfgName[sizeof(cfgName) - 1u] = '\0';
    } else {
        MakeConfigName(chosen, cfgName, sizeof(cfgName));
    }

    FwFile fw;
    if (!FwStore_Open(fwPath, &fw)) {
        ctx->firmwareState = BTC_FW_FAILED;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "No se pudo abrir %s", fwPath);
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
        if (fw.size < 32u || got < 16u || looksText) {
            FwStore_Close(&fw);
            ctx->firmwareState = BTC_FW_FAILED;
            _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                      "Firmware invalido o corrupto (%s, %u B)", chosen, static_cast<unsigned>(fw.size));
            ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
            LogError("[BT-FW][RTL] %s", ctx->reason);
            return false;
        }
    }
    FwFile cfg;
    memset(&cfg, 0, sizeof(cfg));
    if (cfgName[0]) {
        char cfgPath[320];
        bool cfgFound = FwStore_FindFirmware(ctx->appsDir, cfgName, cfgPath, sizeof(cfgPath), NULL, 0);
        char vidPidCfg[48];
        _snprintf(vidPidCfg, sizeof(vidPidCfg) - 1u, "bt_%04x_%04x_config.bin",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        vidPidCfg[sizeof(vidPidCfg) - 1u] = '\0';
        if (!cfgFound && strcmp(vidPidCfg, cfgName) != 0) {
            cfgFound = FwStore_FindFirmware(ctx->appsDir, vidPidCfg, cfgPath, sizeof(cfgPath), NULL, 0);
            if (cfgFound) {
                _snprintf(cfgName, sizeof(cfgName) - 1u, "%s", vidPidCfg);
                cfgName[sizeof(cfgName) - 1u] = '\0';
            }
        }
        if (cfgFound) {
            if (FwStore_Open(cfgPath, &cfg)) {
                _snprintf(ctx->firmwareConfigFile, sizeof(ctx->firmwareConfigFile) - 1u, "%s", cfgName);
                ctx->firmwareConfigFile[sizeof(ctx->firmwareConfigFile) - 1u] = '\0';
            }
        }
    }
    (void)fwDir;

    LogInfo("[BT-FW][RTL] Cargando %s (%u B) para %04X:%04X...",
            chosen, static_cast<unsigned>(fw.size),
            static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
    const bool ok = DownloadRealtek(ctx, &fw, chosen, &cfg, cfgName);
    FwStore_Close(&cfg);
    FwStore_Close(&fw);
    if (!ok) {
        ctx->firmwareState = BTC_FW_FAILED;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "Fallo enviando %s", chosen);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    ctx->firmwareState = BTC_FW_LOADED;
    ctx->firmwareRequired = true;
    ctx->reason[0] = '\0';
    LogInfo("[BT-FW][RTL] Firmware enviado correctamente (%s).", chosen);
    return true;
}

bool BtRealtek_PostReset(BtChipsetContext* ctx) {
    return BtChipset_VerifyPostReset(ctx);
}

const BtChipsetOps kBtChipsetRealtek = {
    "btrtl",
    BtRealtek_Match,
    BtRealtek_ApplyQuirks,
    BtRealtek_LoadFirmware,
    BtRealtek_PostReset
};
