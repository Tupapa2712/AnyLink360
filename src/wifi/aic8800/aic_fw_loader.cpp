// SPDX-License-Identifier: GPL-3.0-or-later
// Procedencia: codigo propio a partir del protocolo de aic_load_fw
// (https://github.com/radxa-pkg/aic8800, AICSemi / Radxa); licencia sin
// aclarar, ver docs/LICENCIAS_v6.md. Ver aic_fw_loader.h.
#if ANYLINK_WIFI_AIC

#include "aic_fw_loader.h"
#include "../../firmware_store.h"

#include <stdio.h>
#include <string.h>

static const u16 kTaskDebug = 1u;
static const u16 kTaskHost = 100u;
static const u8  kTypeCommand = 0x11u;
static const u32 kChipIdReg = 0x40500000u;
static const u32 kBootAuto = 1u;
static const u32 kInfPairs = 4u;            // de la entrada INF solo se escriben 4 pares
static const int kMaxStrayPackets = 8;

// Tipos de entrada de la tabla de parches.
enum { PT_INF = 0, PT_BTMODE = 3, PT_PWRON = 4, PT_VERSION = 6 };

// Valores del arranque por USB para el D80, por posicion en la entrada BTMODE:
// sin informacion de hardware (2), modo de coexistencia, modo Bluetooth "solo
// BT, antena compartida", puerto interno, velocidad y control de flujo de UART
// (sin uso por USB), ahorro de energia y potencia.
static const u32 kBtMode[] = { 1u, 0xFFFFFFFFu, 0u, 5u, 1u, 1500000u, 1u, 0u, 0x6F2Fu };
static const u32 kBtModeCount = sizeof(kBtMode) / sizeof(kBtMode[0]);

// Ajustes del firmware principal: desplazamiento desde su zona de configuracion
// y valor.
static const u32 kMainSettings[][2] = {
    { 0x00B4u, 0xF3010000u },
    { 0x0170u, 0x0001000Au },
    { 0x0188u, 0x00000001u }
};
static const u32 kMainSettingCount = sizeof(kMainSettings) / sizeof(kMainSettings[0]);
// Los del juego de la MCU 1 (rama legacy-mcu1 de github.com/shenmintao/aic8800d80).
static const u32 kMainSettingsMcu1[][2] = {
    { 0x00B4u, 0xF3010000u },
    { 0x0170u, 0x00000002u }
};
static const u32 kMainSettingCountMcu1 = sizeof(kMainSettingsMcu1) / sizeof(kMainSettingsMcu1[0]);

static u16 Rd16(const u8* p) { return static_cast<u16>(p[0] | (static_cast<u32>(p[1]) << 8)); }
static u32 Rd32(const u8* p) {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) |
           (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24);
}
static void Wr16(u8* p, u32 v) { p[0] = static_cast<u8>(v); p[1] = static_cast<u8>(v >> 8); }
static void Wr32(u8* p, u32 v) { Wr16(p, v); Wr16(p + 2, v >> 16); }

const char* Aic_TableFileFor(u32 chipWord) { return Aic_IsMcu1(chipWord) ? AIC_FW_TABLE_MCU1 : AIC_FW_TABLE; }
const char* Aic_PatchFileFor(u32 chipWord) { return Aic_IsMcu1(chipWord) ? AIC_FW_PATCH_MCU1 : AIC_FW_PATCH; }
const char* Aic_MainFileFor(u32 chipWord) {
    if (Aic_IsMcu1(chipWord)) return AIC_FW_MAIN_MCU1;
    return Aic_IsChipH(chipWord) ? AIC_FW_MAIN_H : AIC_FW_MAIN;
}

u32 Aic_BuildTaskMessage(u8* out, u32 cap, u8 task, u16 id, const u8* params, u32 paramLen) {
    if (!out || paramLen > AIC_MAX_PARAMS || (paramLen != 0u && !params)) return 0u;
    const u32 total = AIC_TX_OVERHEAD + paramLen;
    if (total > cap) return 0u;
    // Cabecera USB (4) + relleno (4) + cabecera del mensaje (8) + parametros.
    // La longitud no se cuenta a si misma ni al resto de la cabecera USB.
    memset(out, 0, AIC_TX_OVERHEAD);
    const u32 len = total - 4u;
    out[0] = static_cast<u8>(len);
    out[1] = static_cast<u8>((len >> 8) & 0x0Fu);
    out[2] = kTypeCommand;
    Wr16(out + 8, id);
    Wr16(out + 10, task);
    Wr16(out + 12, kTaskHost);
    Wr16(out + 14, paramLen);
    if (paramLen != 0u) memcpy(out + AIC_TX_OVERHEAD, params, paramLen);
    return total;
}

u32 Aic_BuildMessage(u8* out, u32 cap, u16 id, const u8* params, u32 paramLen) {
    return Aic_BuildTaskMessage(out, cap, static_cast<u8>(kTaskDebug), id, params, paramLen);
}

bool Aic_FindReply(const u8* rx, u32 len, u16 id, const u8** params, u32* paramLen) {
    if (!rx) return false;
    u32 off = 0u;
    while (off + 4u <= len) {
        const u8* p = rx + off;
        const u32 n = Rd16(p);
        if (n == 0u) return false;
        const u8 type = static_cast<u8>(p[2] & 0x7Fu);
        if ((type & 0x10u) == 0u) {         // datos Wi-Fi: no interesan al cargador
            off += n + 60u;                 // pegados: por USB los datos no llevan relleno
            continue;
        }
        if (n > len - off - 4u) return false;
        // 8 de cabecera y 4 de relleno antes de los parametros.
        if (type == kTypeCommand && n >= 12u && Rd16(p + 4) == id) {
            u32 plen = Rd16(p + 10);
            if (plen > n - 12u) return false;
            if (params) *params = p + 16;
            if (paramLen) *paramLen = plen;
            return true;
        }
        off += 4u + ((n + 3u) & ~3u);
    }
    return false;
}

// RAM del chip donde la referencia coloca los parches y el firmware.
static bool IsRamAddress(u32 addr) {
    return addr >= 0x00100000u && addr < 0x00280000u && (addr & 3u) == 0u;
}

bool Aic_ParseTable(const u8* data, u32 len, AicPatchTable* out, const char** why) {
    const char* dummy;
    if (!why) why = &dummy;
    *why = "tabla_vacia";
    if (!data || !out) return false;
    memset(out, 0, sizeof(*out));
    out->adidAddr = 0x00201940u;
    out->patchAddr = 0x0020B43Cu;
    *why = "sin_firma_AICBT_PT_TAG";
    if (len < 16u || memcmp(data, "AICBT_PT_TAG", 12) != 0) return false;
    u32 off = 16u;
    while (off < len) {
        *why = "entrada_cortada";
        if (len - off < 24u) return false;
        const u32 type = Rd32(data + off + 16u);
        u32 pairs = Rd32(data + off + 20u);
        off += 24u;
        if (type >= 1000u) pairs = 0u;      // entrada sin datos
        if (pairs > (len - off) / 8u) return false;
        *why = "demasiadas_entradas";
        if (out->entryCount >= AIC_MAX_ENTRIES) return false;
        AicTableEntry& e = out->entries[out->entryCount++];
        e.type = type;
        e.pairs = pairs;
        e.offset = off;
        off += pairs * 8u;
    }
    *why = "sin_entrada_INF";
    if (out->entryCount == 0 || out->entries[0].type != PT_INF || out->entries[0].pairs < kInfPairs) return false;
    for (int i = 0; i < out->entryCount; ++i) {
        *why = "entrada_BTMODE_corta";
        if (out->entries[i].type == PT_BTMODE && out->entries[i].pairs < kBtModeCount) return false;
    }
    const u8* inf = data + out->entries[0].offset;
    out->adidAddr = Rd32(inf + 4);
    out->patchAddr = Rd32(inf + 12);
    if (out->entries[0].pairs > kInfPairs) {
        const u32 nb = Rd32(inf + kInfPairs * 8u + 4u);
        *why = "parches_extra_incoherentes";
        if (nb > static_cast<u32>(AIC_MAX_EXT) || nb > out->entries[0].pairs - kInfPairs - 1u) return false;
        out->extCount = static_cast<int>(nb);
        for (u32 i = 0; i < nb; ++i) {
            const u8* pair = inf + (kInfPairs + 1u + i) * 8u;
            out->extId[i] = Rd32(pair);
            out->extAddr[i] = Rd32(pair + 4);
            if (out->extId[i] > 99u || !IsRamAddress(out->extAddr[i])) return false;
        }
        out->entries[0].pairs = kInfPairs;
    }
    *why = "direccion_fuera_de_la_RAM";
    if (!IsRamAddress(out->adidAddr) || !IsRamAddress(out->patchAddr)) return false;
    *why = "ok";
    return true;
}

void Aic_Init(AicLoader* l, const AicIo& io, const AicFiles& files) {
    memset(l, 0, sizeof(*l));
    l->io = io;
    l->files = files;
}

static bool Aborted(AicLoader* l) {
    return l->io.aborted && l->io.aborted(l->io.user);
}

static AicResult FailUsb(AicLoader* l) {
    return Aborted(l) ? AIC_ERR_ABORTED : AIC_ERR_USB;
}

static void SetError(AicLoader* l, const char* what, u32 addr) {
    if (l->error[0] != '\0') return;    // vale el primero
    _snprintf(l->error, sizeof(l->error) - 1u, "%s (0x%08X)", what, static_cast<unsigned>(addr));
}

static bool Command(AicLoader* l, u16 id, const u8* params, u32 plen, u16 cfm,
                    const u8** reply, u32* replyLen) {
    if (Aborted(l)) return false;
    const u32 addr = plen >= 4u ? Rd32(params) : 0u;
    const u32 n = Aic_BuildMessage(l->tx, sizeof(l->tx), id, params, plen);
    if (n == 0u || !l->io.send(l->io.user, l->tx, n)) {
        SetError(l, "no acepta un comando", addr);
        return false;
    }
    if (cfm == 0u) return true;
    for (int i = 0; i < kMaxStrayPackets; ++i) {
        const int got = l->io.recv(l->io.user, l->rx, sizeof(l->rx));
        if (got <= 0) break;
        const u32 len = static_cast<u32>(got) < sizeof(l->rx) ? static_cast<u32>(got) : sizeof(l->rx);
        if (Aic_FindReply(l->rx, len, cfm, reply, replyLen)) return true;
    }
    SetError(l, "no confirma un comando", addr);
    return false;
}

bool Aic_ReadWord(AicLoader* l, u32 addr, u32* value) {
    u8 p[4];
    const u8* r = NULL;
    u32 rlen = 0u;
    Wr32(p, addr);
    if (!Command(l, AIC_MSG_MEM_READ, p, sizeof(p), AIC_MSG_MEM_READ_CFM, &r, &rlen)) return false;
    if (rlen < 8u || Rd32(r) != addr) {
        SetError(l, "lectura con respuesta incorrecta", addr);
        return false;
    }
    if (value) *value = Rd32(r + 4);
    return true;
}

bool Aic_WriteWord(AicLoader* l, u32 addr, u32 value) {
    u8 p[8];
    Wr32(p, addr);
    Wr32(p + 4, value);
    l->touched = true;
    return Command(l, AIC_MSG_MEM_WRITE, p, sizeof(p), AIC_MSG_MEM_WRITE_CFM, NULL, NULL);
}

static AicResult BadFile(AicLoader* l, const char* why) {
    _snprintf(l->error, sizeof(l->error) - 1u, "%s", why);
    return AIC_ERR_BAD_FILE;
}

static void NameFile(AicLoader* l, const char* name) {
    _snprintf(l->file, sizeof(l->file) - 1u, "%s", name);
    l->file[sizeof(l->file) - 1u] = '\0';
}

// Abre, comprueba cabecera y tamano y lo lee entero: una memoria USB que falla
// a mitad se descubre aqui, no con el chip a medio cargar.
static AicResult CheckFile(AicLoader* l, const char* name, u32 minBytes, u32 maxBytes, bool isMain) {
    NameFile(l, name);
    u32 size = 0u;
    if (!l->files.open(l->files.user, name, &size)) return AIC_ERR_MISSING;
    const char* why = NULL;
    u32 off = 0u;
    if (size < minBytes || size > maxBytes) {
        why = size == 0u ? "vacio_0B" : "tamano_incorrecto";
    }
    while (!why && off < size) {
        if (Aborted(l)) {
            l->files.close(l->files.user);
            return AIC_ERR_ABORTED;
        }
        const u32 want = size - off < sizeof(l->rx) ? size - off : sizeof(l->rx);
        if (l->files.read(l->files.user, off, l->rx, want) != want) {
            why = "error_de_lectura";
            break;
        }
        if (off == 0u) {
            if (!FwStore_ValidateCandidate(name, l->rx, want, size, &why)) break;
            why = NULL;
            if (isMain) {
                // Vector de reset dentro de la imagen y con el bit 0 a 1.
                const u32 entry = Rd32(l->rx + 4);
                if (entry < AIC_MAIN_ADDR || entry >= AIC_MAIN_ADDR + size || (entry & 1u) == 0u) {
                    why = "no_es_firmware_del_D80";
                }
            }
        }
        off += want;
    }
    l->files.close(l->files.user);
    return why ? BadFile(l, why) : AIC_OK;
}

static AicResult LoadTable(AicLoader* l) {
    const char* name = Aic_TableFileFor(l->chipWord);
    AicResult r = CheckFile(l, name, 16u, AIC_TABLE_MAX, false);
    if (r != AIC_OK) return r;
    if (!l->files.open(l->files.user, name, &l->tableLen)) return AIC_ERR_MISSING;
    const bool ok = l->tableLen <= AIC_TABLE_MAX &&
        l->files.read(l->files.user, 0u, l->tableData, l->tableLen) == l->tableLen;
    l->files.close(l->files.user);
    if (!ok) return BadFile(l, "error_de_lectura");
    const char* why = NULL;
    if (!Aic_ParseTable(l->tableData, l->tableLen, &l->table, &why)) return BadFile(l, why);
    return AIC_OK;
}

static void ExtName(char out[48], u32 id) {
    _snprintf(out, 47u, AIC_FW_EXT_FMT, static_cast<unsigned>(id));
    out[47] = '\0';
}

static AicResult Upload(AicLoader* l, const char* name, u32 addr) {
    NameFile(l, name);
    u32 size = 0u;
    if (!l->files.open(l->files.user, name, &size)) return AIC_ERR_MISSING;
    AicResult r = AIC_OK;
    static u8 params[AIC_MAX_PARAMS]; // un solo cargador a la vez, en su hilo
    for (u32 off = 0u; off < size && r == AIC_OK; off += AIC_BLOCK_BYTES) {
        const u32 n = size - off < AIC_BLOCK_BYTES ? size - off : AIC_BLOCK_BYTES;
        memset(params, 0, sizeof(params));
        Wr32(params, addr + off);
        Wr32(params + 4, n);
        if (l->files.read(l->files.user, off, params + 8, n) != n) {
            r = BadFile(l, "error_de_lectura");
            break;
        }
        const u8* reply = NULL;
        u32 rlen = 0u;
        l->touched = true;
        if (!Command(l, AIC_MSG_BLOCK_WRITE, params, sizeof(params), AIC_MSG_BLOCK_WRITE_CFM, &reply, &rlen)) {
            r = FailUsb(l);
            break;
        }
        // La referencia no mira el estado; se guarda para el log.
        if (rlen >= 4u && l->blockStatus == 0u) l->blockStatus = Rd32(reply);
        l->bytesSent += n;
    }
    l->files.close(l->files.user);
    return r;
}

static AicResult WriteTable(AicLoader* l) {
    for (int i = 0; i < l->table.entryCount; ++i) {
        const AicTableEntry& e = l->table.entries[i];
        if (e.type == PT_VERSION) continue; // texto con la version del parche
        const u8* p = l->tableData + e.offset;
        for (u32 k = 0; k < e.pairs; ++k, p += 8) {
            u32 value = Rd32(p + 4);
            if (e.type == PT_BTMODE && k < kBtModeCount) value = kBtMode[k];
            if (!Aic_WriteWord(l, Rd32(p), value)) return FailUsb(l);
        }
        if (e.type == PT_PWRON) l->io.delayMs(l->io.user, 100u);
    }
    return AIC_OK;
}

// El firmware principal, ya en RAM pero parado, publica donde esta su
// configuracion y donde espera la lista de ajustes.
static AicResult WriteMainSettings(AicLoader* l) {
    const bool mcu1 = Aic_IsMcu1(l->chipWord);
    const u32 (*settings)[2] = mcu1 ? kMainSettingsMcu1 : kMainSettings;
    const u32 count = mcu1 ? kMainSettingCountMcu1 : kMainSettingCount;
    u32 config = 0u, list = 0u, buffer = 0x001D7000u;
    if (!Aic_ReadWord(l, AIC_MAIN_ADDR + 0x198u, &config) ||
        !Aic_ReadWord(l, AIC_MAIN_ADDR + 0x1A0u, &list) ||
        !Aic_ReadWord(l, AIC_MAIN_ADDR + 0x01Cu, &l->fwVersion)) {
        return FailUsb(l);
    }
    if (!mcu1 && l->fwVersion > 0x06090100u && !Aic_ReadWord(l, AIC_MAIN_ADDR + 0x1A4u, &buffer)) return FailUsb(l);
    if (!IsRamAddress(config) || !IsRamAddress(list) || !IsRamAddress(buffer)) {
        return BadFile(l, "configuracion_interna_incoherente");
    }
    bool ok = Aic_WriteWord(l, list + 0u, 0x48435450u) &&
              Aic_WriteWord(l, list + 8u, 0x50544348u) &&
              Aic_WriteWord(l, list + 4u, buffer) &&
              Aic_WriteWord(l, list + 12u, count);
    for (u32 i = 0; ok && i < count; ++i) {
        ok = Aic_WriteWord(l, buffer + 8u * i, config + settings[i][0]) &&
             Aic_WriteWord(l, buffer + 8u * i + 4u, settings[i][1]);
    }
    for (u32 b = 0; ok && b < 4u; ++b) ok = Aic_WriteWord(l, list + 48u + 4u * b, 0u);
    return ok ? AIC_OK : FailUsb(l);
}

// Ajustes de la placa que la MCU 1 necesita antes de recibir nada: cache para el Bluetooth y,
// en el producto 0x8820, reloj y alimentacion (sin ellos el Wi-Fi no arranca).
static bool PrepareMcu1(AicLoader* l) {
    u32 v = 0u;
    if (!Aic_ReadWord(l, 0x40100020u, &v) || !Aic_WriteWord(l, 0x40100020u, v | 1u)) return false;
    if ((l->chipWord & 0xFFFFu) != 0x8820u) return true;
    return Aic_WriteWord(l, 0x40500010u, 2u) && Aic_ReadWord(l, 0x40506024u, &v) &&
           Aic_WriteWord(l, 0x40506024u, (v & ~0xFFu) | 0xDFu);
}

AicResult Aic_Load(AicLoader* l) {
    l->error[0] = '\0';
    l->file[0] = '\0';
    l->touched = false;
    l->bytesSent = 0u;
    l->blockStatus = 0u;
    if (!Aic_ReadWord(l, kChipIdReg, &l->chipWord)) return FailUsb(l);
    if (Aic_ChipRevision(l->chipWord) == 0x01u) {
        // Primera revision del chip: usa otros archivos y otras direcciones.
        _snprintf(l->error, sizeof(l->error) - 1u, "AIC8800D80 revision U01 sin soporte");
        return AIC_ERR_CHIP;
    }
    const char* mainFile = Aic_MainFileFor(l->chipWord);
    const char* patchFile = Aic_PatchFileFor(l->chipWord);
    char ext[48];
    int i;

    AicResult r = LoadTable(l);
    if (r == AIC_OK) r = CheckFile(l, AIC_FW_ADID, 16u, AIC_MAX_PART_BYTES, false);
    if (r == AIC_OK) r = CheckFile(l, patchFile, 16u, AIC_MAX_PART_BYTES, false);
    for (i = 0; r == AIC_OK && i < l->table.extCount; ++i) {
        ExtName(ext, l->table.extId[i]);
        r = CheckFile(l, ext, 16u, AIC_MAX_PART_BYTES, false);
    }
    if (r == AIC_OK) r = CheckFile(l, mainFile, 0x400u, AIC_MAX_MAIN_BYTES, true);
    if (r != AIC_OK) return r;

    if (Aic_IsMcu1(l->chipWord) && !PrepareMcu1(l)) return FailUsb(l);
    r = Upload(l, AIC_FW_ADID, l->table.adidAddr);
    if (r == AIC_OK) r = Upload(l, patchFile, l->table.patchAddr);
    for (i = 0; r == AIC_OK && i < l->table.extCount; ++i) {
        ExtName(ext, l->table.extId[i]);
        r = Upload(l, ext, l->table.extAddr[i]);
    }
    if (r == AIC_OK) {
        NameFile(l, Aic_TableFileFor(l->chipWord));
        r = WriteTable(l);
    }
    if (r == AIC_OK) r = Upload(l, mainFile, AIC_MAIN_ADDR);
    if (r == AIC_OK) r = WriteMainSettings(l);
    if (r != AIC_OK) return r;

    u8 p[8];
    Wr32(p, AIC_MAIN_ADDR);
    Wr32(p + 4, kBootAuto);
    // Sin confirmacion: el chip arranca y se va del bus.
    if (!Command(l, AIC_MSG_START_APP, p, sizeof(p), 0u, NULL, NULL)) return FailUsb(l);
    return AIC_OK;
}

bool Aic_BudgetTake(AicBudget* b, u32 nowMs) {
    if (b->quick > 0 && nowMs - b->lastOkMs > AIC_QUICK_WINDOW_MS) b->quick = 0;
    if (b->failed >= AIC_MAX_FAILED_LOADS || b->quick >= AIC_MAX_QUICK_LOADS) return false;
    ++b->failed;
    return true;
}

void Aic_BudgetRefund(AicBudget* b) {
    if (b->failed > 0) --b->failed;
}

void Aic_BudgetSuccess(AicBudget* b, u32 nowMs) {
    if (b->failed > 0) --b->failed;
    ++b->quick;
    b->lastOkMs = nowMs;
}

#endif // ANYLINK_WIFI_AIC
