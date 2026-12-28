// SPDX-License-Identifier: GPL-3.0-or-later
// Bluetooth de los chips MediaTek por USB. El protocolo (registros por EP0, ordenes
// WMT y formato del archivo) son datos leidos de drivers/bluetooth/btmtk.c de Linux
// (ISC, Copyright (c) 2021 MediaTek Inc.); el codigo es propio. Ver CREDITS.md.
#include "bt_chipset.h"
#include "firmware_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

namespace {

const u8  MTK_EVT_WMT = 0xE4u;
const u8  WMT_OP_PATCH_DWNLD = 0x01u;
const u8  WMT_OP_FUNC_CTRL   = 0x06u;
const u8  WMT_OP_RESET       = 0x07u;
const u8  WMT_OP_SEMAPHORE   = 0x17u;
const u16 WMT_BLOCK          = 250u;
const u32 WMT_EVT_BYTES      = 64u;
const int WMT_POLLS          = 2500;    // mas de 2,5 s

const u32 REG_DEV_ID_OLD = 0x80000008u; // MT7663 y MT7668
const u32 REG_DEV_ID     = 0x70010200u;
const u32 REG_FW_VERSION = 0x80021004u;
const u32 REG_FW_FLAVOR  = 0x70010020u;
const u32 REG_EP_RST_OPT = 0x74011890u;

// Con la clase E0/01/01, btusb da por MediaTek todo el fabricante 0E8D. El resto son
// marcas: las de btusb_main.c (BTUSB_MEDIATEK) y, al final, los MT7921AU de mt76
// (mt7921/usb.c), que no estan en btusb: el chip se confirma leyendolo.
struct MtkIds { u16 vid; u8 count; const u16* pids; };
const u16 kIds043E[] = { 0x3109, 0x310C };
const u16 kIds0489[] = {
    0xE0C8, 0xE0CD, 0xE0D8, 0xE0D9, 0xE0E0, 0xE0E2, 0xE0E4, 0xE0F1, 0xE0F2, 0xE0F5, 0xE0F6, 0xE0FA,
    0xE102, 0xE10F, 0xE110, 0xE111, 0xE113, 0xE116, 0xE118, 0xE11D, 0xE11E, 0xE124, 0xE134, 0xE135,
    0xE139, 0xE13A, 0xE14E, 0xE14F, 0xE150, 0xE151, 0xE152, 0xE153, 0xE156, 0xE158, 0xE170, 0xE174
};
const u16 kIds04CA[] = { 0x3801, 0x3802, 0x3804, 0x3807, 0x38E4 };
const u16 kIds13D3[] = {
    0x3560, 0x3563, 0x3564, 0x3567, 0x3568, 0x3576, 0x3578, 0x3579, 0x3580, 0x3583, 0x3584, 0x3585,
    0x3588, 0x3594, 0x3596, 0x3602, 0x3603, 0x3604, 0x3605, 0x3606, 0x3607, 0x3608, 0x3609, 0x3610,
    0x3613, 0x3614, 0x3615, 0x3620, 0x3621, 0x3622, 0x3625, 0x3627, 0x3628, 0x3630, 0x3631, 0x3633
};
const u16 kIds2C7C[] = { 0x7009 };
const u16 kIds35F5[] = { 0x7922 };
const u16 kIds3574[] = { 0x6211 };
const u16 kIds0846[] = { 0x9060, 0x9065 };
const u16 kIds35BC[] = { 0x0107 };
#define MTK_IDS(vid, list) { vid, static_cast<u8>(sizeof(list) / sizeof(list[0])), list }
const MtkIds kIds[] = {
    MTK_IDS(0x043E, kIds043E), MTK_IDS(0x0489, kIds0489), MTK_IDS(0x04CA, kIds04CA), MTK_IDS(0x13D3, kIds13D3),
    MTK_IDS(0x2C7C, kIds2C7C), MTK_IDS(0x35F5, kIds35F5),
    MTK_IDS(0x3574, kIds3574), MTK_IDS(0x0846, kIds0846), MTK_IDS(0x35BC, kIds35BC)
};
#undef MTK_IDS

void SetReason(BtChipsetContext* ctx, const char* fmt, const char* a, const char* b) {
    _snprintf(ctx->reason, sizeof(ctx->reason) - 1u, fmt, a, b);
    ctx->reason[sizeof(ctx->reason) - 1u] = '\0';
}

void Wait(BtChipsetContext* ctx, u32 ms) {
    if (ctx->delayMs) ctx->delayMs(ctx->user, ms);
}

bool ReadReg(BtChipsetContext* ctx, u32 reg, u32* out) {
    u8 b[4] = { 0u, 0u, 0u, 0u };
    if (!ctx->vendorControl(ctx->user, 0xC0u, 0x63u, static_cast<u16>(reg >> 16),
                            static_cast<u16>(reg & 0xFFFFu), b, 4u, 500u)) return false;
    *out = BtChipset_Le32(b);
    return true;
}

bool WriteReg(BtChipsetContext* ctx, u32 reg, u32 value) {
    u8 b[4] = { static_cast<u8>(value), static_cast<u8>(value >> 8),
                static_cast<u8>(value >> 16), static_cast<u8>(value >> 24) };
    return ctx->vendorControl(ctx->user, 0x5Eu, 0x02u, static_cast<u16>(reg >> 16),
                              static_cast<u16>(reg & 0xFFFFu), b, 4u, 500u);
}

// Respuesta a una orden WMT. El evento es E4 len dir op dlen(2) flag [estado BE16].
struct WmtReply { u8 flag; bool hasStatus; u16 status; };

bool ParseReply(const u8* e, u32 cap, u8 op, WmtReply* out) {
    if (e[0] != MTK_EVT_WMT || e[1] < 5u || e[1] + 2u > cap || e[3] != op) return false;
    out->flag = e[6];
    out->hasStatus = e[1] >= 7u;
    out->status = out->hasStatus ? static_cast<u16>((e[7] << 8) | e[8]) : static_cast<u16>(0u);
    return true;
}

// La respuesta no llega sola: hay que pedirla por el endpoint 0 hasta que este. Si
// algun chip la manda ademas por la entrada de eventos, tambien vale.
bool Wmt(BtChipsetContext* ctx, u8 op, u8 flag, const u8* data, u16 dlen, WmtReply* out) {
    if (dlen > WMT_BLOCK) return false;
    u8 cmd[8u + WMT_BLOCK];
    cmd[0] = 0x6Fu; cmd[1] = 0xFCu;                     // 0xFC6F
    cmd[2] = static_cast<u8>(5u + dlen);
    cmd[3] = 0x01u;                                     // hacia el chip
    cmd[4] = op;
    cmd[5] = static_cast<u8>(dlen + 1u);
    cmd[6] = static_cast<u8>((dlen + 1u) >> 8);
    cmd[7] = flag;
    if (dlen != 0u) memcpy(cmd + 8, data, dlen);
    if (!ctx->vendorControl(ctx->user, 0x20u, 0x00u, 0u, 0u, cmd, static_cast<u16>(8u + dlen), 1000u)) return false;
    WmtReply r;
    int errors = 0;
    for (int i = 0; i < WMT_POLLS; ++i) {
        u8 evt[WMT_EVT_BYTES];
        memset(evt, 0, sizeof(evt));
        if (!ctx->vendorControl(ctx->user, 0xC0u, 0x01u, 0x30u, 0u, evt, static_cast<u16>(sizeof(evt)), 500u)) {
            if (++errors >= 5) return false;
        } else if (ParseReply(evt, sizeof(evt), op, &r)) {
            if (out) *out = r;
            return true;
        }
        if (ctx->popVendorEvent && ctx->popVendorEvent(ctx->user, MTK_EVT_WMT, evt, static_cast<u16>(sizeof(evt))) &&
            ParseReply(evt, sizeof(evt), op, &r)) {
            if (out) *out = r;
            return true;
        }
        if (i < 40 && ctx->delayUs) ctx->delayUs(ctx->user, 500u);
        else Wait(ctx, 1u);
    }
    return false;
}

struct MtkChip { u32 devId; u32 fwVersion; bool flavor; };

bool ReadChip(BtChipsetContext* ctx, MtkChip* c) {
    memset(c, 0, sizeof(*c));
    if (!ctx->vendorControl || !ReadReg(ctx, REG_DEV_ID_OLD, &c->devId)) return false;
    if (c->devId == 0x7663u || c->devId == 0x7668u) return true;
    u32 flavor = 0u;
    if (!ReadReg(ctx, REG_DEV_ID, &c->devId) || !ReadReg(ctx, REG_FW_VERSION, &c->fwVersion) ||
        !ReadReg(ctx, REG_FW_FLAVOR, &flavor)) return false;
    c->flavor = (flavor & 0x80u) != 0u;
    return true;
}

bool SendBlocks(BtChipsetContext* ctx, FwFile* fw, u32 off, u32 size) {
    for (u32 pos = 0u; pos < size;) {
        const u16 n = size - pos > WMT_BLOCK ? WMT_BLOCK : static_cast<u16>(size - pos);
        const u8 flag = pos == 0u ? 1u : (pos + n >= size ? 3u : 2u);   // primero, ultimo, los demas
        u8 data[WMT_BLOCK];
        WmtReply r;
        if (FwStore_ReadAt(fw, off + pos, data, n) != n) return false;
        if (!Wmt(ctx, WMT_OP_PATCH_DWNLD, flag, data, n, &r) || r.flag == 1u) {
            LogError("[BT-FW][MTK] Fallo el bloque en el byte %u de %u.", static_cast<unsigned>(pos),
                     static_cast<unsigned>(size));
            return false;
        }
        pos += n;
    }
    return true;
}

bool SetFunction(BtChipsetContext* ctx, u8 flag, u8 on, WmtReply* r) {
    return Wmt(ctx, WMT_OP_FUNC_CTRL, flag, &on, 1u, r);
}

// Archivos con secciones: cabecera de 32 bytes, descriptor de 64 (numero de secciones
// en el 12) y 64 por seccion.
u32 SectionCount(FwFile* fw) {
    u8 b[4];
    if (fw->size < 96u || FwStore_ReadAt(fw, 44u, b, 4u) != 4u) return 0u;
    const u32 n = BtChipset_Le32(b);
    return n != 0u && n <= 32u && fw->size >= 96u + n * 64u ? n : 0u;
}

bool LoadSections(BtChipsetContext* ctx, FwFile* fw, u32 count, u32 devId) {
    for (u32 i = 0u; i < count; ++i) {
        u8 map[64];
        if (FwStore_ReadAt(fw, 96u + i * 64u, map, sizeof(map)) != sizeof(map)) return false;
        const u32 off = BtChipset_Le32(&map[4]);
        const u32 size = BtChipset_Le32(&map[16]);
        if (size == 0u || (devId == 0x6639u && map[20] != 0x01u)) continue;
        if (off > fw->size || size > fw->size - off) {
            LogError("[BT-FW][MTK] Seccion %u fuera del archivo.", static_cast<unsigned>(i));
            return false;
        }
        u8 ask[53];
        ask[0] = 0u;
        memcpy(ask + 1, &map[12], 52u);
        WmtReply r;
        r.flag = 1u;
        for (int t = 0; t < 20 && r.flag == 1u; ++t) {      // 1: otro lado la esta cargando
            if (t != 0) Wait(ctx, 100u);
            if (!Wmt(ctx, WMT_OP_PATCH_DWNLD, 0u, ask, sizeof(ask), &r)) {
                LogError("[BT-FW][MTK] El chip no contesta por la seccion %u.", static_cast<unsigned>(i));
                return false;
            }
        }
        if (r.flag == 1u) {
            LogError("[BT-FW][MTK] La seccion %u sigue ocupada.", static_cast<unsigned>(i));
            return false;
        }
        if (r.flag == 2u) continue;                         // ya la tiene
        if (!SendBlocks(ctx, fw, off, size)) return false;
        LogInfo("[BT-FW][MTK] Seccion %u enviada (%u B).", static_cast<unsigned>(i), static_cast<unsigned>(size));
    }
    Wait(ctx, 120u);
    WmtReply done;
    if (!WriteReg(ctx, REG_EP_RST_OPT, 0x00010001u) || !SetFunction(ctx, 0u, 1u, &done)) {
        LogError("[BT-FW][MTK] El chip no activa el Bluetooth.");
        return false;
    }
    return true;
}

// MT7663 y MT7668: el archivo entero menos 30 bytes de cabecera.
bool LoadWhole(BtChipsetContext* ctx, FwFile* fw) {
    WmtReply r;
    if (fw->size <= 30u || !Wmt(ctx, WMT_OP_SEMAPHORE, 1u, NULL, 0u, &r)) return false;
    if (r.flag == 2u) {                                     // 2: todavia sin firmware
        if (!SetFunction(ctx, 3u, 1u, NULL) || !SendBlocks(ctx, fw, 30u, fw->size - 30u) ||
            !Wmt(ctx, WMT_OP_RESET, 4u, NULL, 0u, NULL)) return false;
        Wait(ctx, 12u);
    }
    bool on = false;
    for (int t = 0; ; ++t) {
        if (t >= 500 || !SetFunction(ctx, 4u, 0u, &r)) return false;
        on = r.hasStatus ? r.status == 0x0404u : r.flag == 0u;
        if (!r.hasStatus || r.status != 0x0420u) break;     // 0x420: arrancando
        Wait(ctx, 10u);
    }
    if (!on && !SetFunction(ctx, 0u, 1u, NULL)) return false;
    // Ahorro de energia, con los valores de btmtk. Sin el tambien funciona.
    static const u8 kTciSleep[7] = { 0x05u, 0x40u, 0x06u, 0x40u, 0x06u, 0x00u, 0x00u };
    u8 evt[16];
    u16 len = 0u;
    BtChipset_SendHciWait(ctx, 0xFC7Au, kTciSleep, sizeof(kTciSleep), evt, sizeof(evt), &len, 1000u);
    return true;
}

} // namespace

bool BtMediatek_IsUsbId(u16 vid, u16 pid) {
    if (vid == 0x0E8Du) return true;
    for (size_t i = 0; i < sizeof(kIds) / sizeof(kIds[0]); ++i) {
        if (kIds[i].vid != vid) continue;
        for (u8 k = 0u; k < kIds[i].count; ++k) if (kIds[i].pids[k] == pid) return true;
    }
    return false;
}

bool BtMediatek_FirmwareName(u32 devId, u32 fwVersion, bool flavor, char* out, size_t cap) {
    const unsigned id = static_cast<unsigned>(devId);
    const unsigned ver = static_cast<unsigned>((fwVersion & 0xFFu) + 1u);
    if (!out || cap == 0u) return false;
    out[0] = '\0';
    switch (devId) {
        case 0x7663u: case 0x7668u: _snprintf(out, cap - 1u, "mt%04xpr2h.bin", id); break;
        case 0x6639u: _snprintf(out, cap - 1u, "BT_RAM_CODE_MT%04x_2_%x_hdr.bin", id, ver); break;
        case 0x7902u: case 0x7922u: case 0x7925u: case 0x7961u:
            _snprintf(out, cap - 1u, "BT_RAM_CODE_MT%04x_1%s_%x_hdr.bin", id,
                      devId == 0x7961u && flavor ? "a" : "", ver);
            break;
        default: return false;
    }
    out[cap - 1u] = '\0';
    return true;
}

bool BtMediatek_Match(const BtChipsetContext* ctx) {
    return ctx && (ctx->manufacturerId == 0x0046u || BtMediatek_IsUsbId(ctx->vendorId, ctx->productId));
}

void BtMediatek_ApplyQuirks(BtChipsetContext* ctx) {
    if (!ctx) return;
    ctx->familyId = BTCHIP_MEDIATEK;
    _snprintf(ctx->familyName, sizeof(ctx->familyName) - 1u, "MediaTek");
    ctx->familyName[sizeof(ctx->familyName) - 1u] = '\0';
    ctx->quirks |= BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND | BT_QUIRK_SLOW_CMD;
}

bool BtMediatek_LoadFirmware(BtChipsetContext* ctx) {
    if (!ctx) return false;
    ctx->firmwareState = BTC_FW_NOT_ATTEMPTED;
    ctx->firmwareRequired = true;
    ctx->reason[0] = '\0';

    MtkChip chip;
    char name[64];
    const bool forced = ctx->fwOverride && ctx->fwOverride[0];
    const bool known = ReadChip(ctx, &chip) &&
                       BtMediatek_FirmwareName(chip.devId, chip.fwVersion, chip.flavor, name, sizeof(name));
    if (!known && (!forced || !ctx->vendorControl)) {
        // Sin saber el chip no se le manda nada: si contesta a HCI, sigue como generico.
        ctx->firmwareState = BTC_FW_NOT_NEEDED;
        ctx->firmwareRequired = false;
        char id[16];
        _snprintf(id, sizeof(id) - 1u, "0x%08X", static_cast<unsigned>(chip.devId));
        id[sizeof(id) - 1u] = '\0';
        SetReason(ctx, "MediaTek %s sin mapeo de firmware%s", id, "");
        LogInfo("[BT-FW][MTK] %s; no se envia nada.", ctx->reason);
        return true;
    }
    LogInfo("[BT-FW][MTK] Chip 0x%04X, version 0x%08X, variante %d.", static_cast<unsigned>(chip.devId),
            static_cast<unsigned>(chip.fwVersion), chip.flavor ? 1 : 0);

    // Respaldo: el nombre que ponian los instaladores antiguos.
    char legacy[48];
    _snprintf(legacy, sizeof(legacy) - 1u, "bt_%04x_%04x_fw.bin", static_cast<unsigned>(ctx->vendorId),
              static_cast<unsigned>(ctx->productId));
    legacy[sizeof(legacy) - 1u] = '\0';
    const char* names[2] = { forced ? ctx->fwOverride : name, legacy };
    const char* found = NULL;
    char path[320], root[260];
    const bool ok = FwStore_FindAnyFirmware(ctx->appsDir, names, forced ? 1 : 2, &found, path, sizeof(path),
                                            root, sizeof(root));
    _snprintf(ctx->firmwareFile, sizeof(ctx->firmwareFile) - 1u, "%s", ok && found ? found : names[0]);
    ctx->firmwareFile[sizeof(ctx->firmwareFile) - 1u] = '\0';
    if (!ok) {
        ctx->firmwareState = BTC_FW_MISSING;
        SetReason(ctx, "Firmware no encontrado en %s (%s)", FwStore_GetRootsLabel(), names[0]);
        LogError("[BT-FW][MTK] %s", ctx->reason);
        return false;
    }
    ctx->firmwareState = BTC_FW_FAILED;
    FwFile fw;
    if (!FwStore_Open(path, &fw)) {
        SetReason(ctx, "No se pudo abrir %s%s", path, "");
        return false;
    }
    const u32 sections = SectionCount(&fw);
    const bool whole = known ? (chip.devId == 0x7663u || chip.devId == 0x7668u) : sections == 0u;
    bool loaded = false;
    if (!whole && sections == 0u) {
        SetReason(ctx, "Firmware invalido o corrupto (%s%s)", ctx->firmwareFile, "");
        LogError("[BT-FW][MTK] %s", ctx->reason);
    } else {
        LogInfo("[BT-FW][MTK] Cargando %s (%u B)...", ctx->firmwareFile, static_cast<unsigned>(fw.size));
        loaded = whole ? LoadWhole(ctx, &fw) : LoadSections(ctx, &fw, sections, chip.devId);
        if (!loaded) SetReason(ctx, "Fallo cargando %s%s", ctx->firmwareFile, "");
    }
    FwStore_Close(&fw);
    if (!loaded) return false;
    ctx->firmwareState = BTC_FW_LOADED;
    LogInfo("[BT-FW][MTK] %s en marcha.", ctx->firmwareFile);
    return true;
}

bool BtMediatek_PostReset(BtChipsetContext* ctx) {
    return BtChipset_VerifyPostReset(ctx);
}

const BtChipsetOps kBtChipsetMediatek = {
    "btmtk",
    BtMediatek_Match,
    BtMediatek_ApplyQuirks,
    BtMediatek_LoadFirmware,
    BtMediatek_PostReset
};
