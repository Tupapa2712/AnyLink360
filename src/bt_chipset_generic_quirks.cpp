// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_chipset.h"
#include "firmware_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

namespace {

bool IsActions(u16 vid, u16 pid) {
    // Actions Semiconductor ATS2851 (Linux btusb: 10d7:b012).
    if (vid == 0x10D7u && (pid == 0xB012u || pid == 0xB013u || pid == 0xB015u)) return true;
    return false;
}

bool IsBarrot(u16 vid, u16 pid) {
    return (vid == 0x33FAu && (pid == 0x0001u || pid == 0x0010u || pid == 0x0012u || pid == 0x0002u));
}

bool IsCsr(const BtChipsetContext* ctx) {
    if (!ctx) return false;
    if (ctx->vendorId == 0x0A12u && ctx->productId == 0x0001u) return true;
    if (ctx->manufacturerId == 0x000Au) return true;
    return false;
}

// Carga opcional para dongle.ini (familia generic con firmware=...). Usa el
// protocolo Realtek 0xFC20 en streaming solo si el usuario lo pidio de forma
// explicita en dongle.ini; el resto de chips zero-firmware no toca 0xFC20.
// Si no hay override, acepta como ultimo respaldo el firmware legado
// bt_<vid>_<pid>_fw.bin que instaladores antiguos dejaban en firmware\.
bool LoadGenericOverride(BtChipsetContext* ctx) {
    if (!ctx) return false;
    const char* selected = (ctx->fwOverride && ctx->fwOverride[0]) ? ctx->fwOverride : NULL;
    char legacy[48];
    legacy[0] = '\0';
    char path[320], root[260];
    bool found = false;
    if (selected) {
        found = FwStore_FindFirmware(ctx->appsDir, selected, path, sizeof(path), root, sizeof(root));
    } else {
        _snprintf(legacy, sizeof(legacy) - 1u, "bt_%04x_%04x_fw.bin",
                  static_cast<unsigned>(ctx->vendorId), static_cast<unsigned>(ctx->productId));
        legacy[sizeof(legacy) - 1u] = '\0';
        found = FwStore_FindFirmware(ctx->appsDir, legacy, path, sizeof(path), root, sizeof(root));
        if (found) selected = legacy;
    }
    if (!selected) {
        ctx->firmwareState = BTC_FW_NOT_NEEDED;
        ctx->firmwareRequired = false;
        return true;
    }
    if (!found) {
        _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", selected);
        ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
        ctx->firmwareState = BTC_FW_MISSING;
        ctx->firmwareRequired = true;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u,
                  "Firmware no encontrado en %s (%s)", FwStore_GetRootsLabel(), selected);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        LogError("[BT-FW][GEN] %s", ctx->reason);
        return false;
    }
    _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", selected);
    ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
    FwFile fw;
    if (!FwStore_Open(path, &fw)) {
        ctx->firmwareState = BTC_FW_FAILED;
        ctx->firmwareRequired = true;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "No se pudo abrir %s", path);
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    LogInfo("[BT-FW][GEN] Firmware %s (%u B) via 0xFC20 (streaming)...",
            selected, static_cast<unsigned>(fw.size));
    const u32 totalFrags = (fw.size + 251u) / 252u;
    u8 evt[260]; u16 evtLen = 0;
    bool ok = true;
    u16 j = 0u;
    for (u32 pos = 0u; pos < fw.size && ok; ) {
        const size_t n = (fw.size - pos >= 252u) ? 252u : static_cast<size_t>(fw.size - pos);
        u8 chunk[252];
        if (FwStore_ReadAt(&fw, pos, chunk, n) != n) { ok = false; break; }
        u8 params[253];
        u8 index = static_cast<u8>(j++);
        if (index == 0x7Fu) j = 1u;
        u8 indexByte = index;
        if (pos + static_cast<u32>(n) >= fw.size) indexByte |= 0x80u;
        params[0] = indexByte;
        memcpy(params + 1, chunk, n);
        if (!BtChipset_SendHciWait(ctx, 0xFC20u, params, static_cast<u8>(n + 1u),
                                   evt, sizeof(evt), &evtLen, 3000u)) {
            ok = false; break;
        }
        pos += static_cast<u32>(n);
    }
    FwStore_Close(&fw);
    if (!ok) {
        ctx->firmwareState = BTC_FW_FAILED;
        ctx->firmwareRequired = true;
        _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, "Fallo enviando %s (%u frags)",
                  selected, static_cast<unsigned>(totalFrags));
        ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
        return false;
    }
    ctx->firmwareState = BTC_FW_LOADED;
    ctx->firmwareRequired = true;
    ctx->reason[0] = '\0';
    return true;
}

} // namespace

bool BtGeneric_Match(const BtChipsetContext* ctx) {
    (void)ctx;
    return true; // ultimo recurso de seleccion
}

void BtGeneric_ApplyQuirks(BtChipsetContext* ctx) {
    if (!ctx) return;
    if (IsActions(ctx->vendorId, ctx->productId)) {
        ctx->familyId = BTCHIP_ACTIONS;
        _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "Actions ATS2851");
        ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
        ctx->quirks |= BT_QUIRK_ACTIONS_ATS2851 | BT_QUIRK_FIXUP_BUFFER_SIZE |
                       BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD;
    } else if (IsBarrot(ctx->vendorId, ctx->productId)) {
        ctx->familyId = BTCHIP_BARROT;
        _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "Barrot BR8041/BR8651");
        ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
        ctx->quirks |= BT_QUIRK_BARROT_CLONE | BT_QUIRK_FIXUP_BUFFER_SIZE |
                       BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD;
    } else if (IsCsr(ctx)) {
        ctx->familyId = BTCHIP_CSR;
        _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "CSR8510 / clon");
        ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
        ctx->quirks |= BT_QUIRK_CSR_FAKE_CLONE | BT_QUIRK_FIXUP_BUFFER_SIZE |
                       BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD | BT_QUIRK_STANDARD_INQUIRY;
    } else {
        ctx->familyId = BTCHIP_GENERIC;
        _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "Generic HCI");
        ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
        ctx->quirks |= BT_QUIRK_NO_SUSPEND;
    }
}

bool BtGeneric_LoadFirmware(BtChipsetContext* ctx) {
    if (!ctx) return false;
    return LoadGenericOverride(ctx);
}

bool BtGeneric_PostReset(BtChipsetContext* ctx) {
    if (!ctx) return false;
    if (ctx->firmwareState == BTC_FW_LOADED) {
        return BtChipset_VerifyPostReset(ctx);
    }
    return true;
}

const BtChipsetOps kBtChipsetGenericQuirks = {
    "generic_quirks",
    BtGeneric_Match,
    BtGeneric_ApplyQuirks,
    BtGeneric_LoadFirmware,
    BtGeneric_PostReset
};
