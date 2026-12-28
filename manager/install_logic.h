// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Logica de instalar, reparar y diagnosticar (6.0 fase 7). Sin XTL: se prueba
// en host con fallos provocados (tests/host/test_manager_install.cpp).

#include <stdlib.h>
#include "../src/file_txn.h"
#include "../src/launch_ini_editor.h"

static const size_t kInstallIniMax = 16384u;
static const size_t kInstallIniOutMax = 18432u;

enum InstallStage {
    INSTALL_DONE = 0,
    INSTALL_INI_UNREADABLE,   // no se toco nada
    INSTALL_INI_TOO_BIG,      // no se toco nada
    INSTALL_SLOT_FOREIGN,     // el slot elegido lo usa otro plugin; nada tocado
    INSTALL_SLOTS_FULL,       // 5 slots ajenos; nada tocado
    INSTALL_XEX_SOURCE,       // falta el .xex de origen; nada tocado
    INSTALL_XEX_DAMAGED,      // origen incompleto o no es XEX2; nada tocado
    INSTALL_XEX_VARIANT,      // el origen es de otra variante; nada tocado
    INSTALL_XEX_WRITE,        // no se pudo copiar; queda el plugin anterior
    INSTALL_INI_WRITE,        // plugin copiado; el ini anterior sigue como estaba
    INSTALL_NO_MEMORY
};

struct InstallRequest {
    const char* xexSource;     // NULL = conservar el .xex que ya hay en xexDest
    const char* xexDest;
    const char* iniPath;
    const char* iniValue;      // ruta tal como la resuelve DashLaunch/pploader
    const char* xbdmValue;     // solo pploader sin ini previo
    unsigned long variant;     // 1 RGH, 2 XE, 3 PeerPressure
    int preferredSlot;         // 0 = automatico
    bool isPpLoader;
    unsigned int removeSlots;  // slots que el usuario eligio vaciar; bit 0 = plugin1
};

struct InstallResult {
    InstallStage stage;
    TxnResult txn;
    int slot;
    int conflictsRemoved;
    bool iniChanged;
};

struct XexInfo {
    bool valid;              // XEX2 con datos despues de la cabecera
    unsigned long variant;   // 0 = sin marca
};

inline XexInfo Xex_Inspect(const char* path) {
    XexInfo info;
    info.valid = false;
    info.variant = 0ul;
    FILE* f = fopen(path, "rb");
    if (!f) return info;
    unsigned char buf[4096 + 64];
    size_t keep = 0u, total = 0u;
    unsigned long dataOffset = 0ul;
    bool magic = false;
    static const char kKey[] = "ANYLINK_BUILD_VARIANT=";
    const size_t keyLen = sizeof(kKey) - 1u;
    for (;;) {
        const size_t n = fread(buf + keep, 1u, 4096u, f);
        if (total == 0u && n >= 12u) {
            magic = memcmp(buf, "XEX2", 4u) == 0;
            dataOffset = (static_cast<unsigned long>(buf[8]) << 24) | (static_cast<unsigned long>(buf[9]) << 16) |
                         (static_cast<unsigned long>(buf[10]) << 8) | buf[11];
        }
        total += n;
        const size_t have = keep + n;
        for (size_t i = 0u; i + keyLen + 13u <= have || (n == 0u && i + keyLen + 2u <= have); ++i) {
            if (memcmp(buf + i, kKey, keyLen) != 0) continue;
            const char* v = reinterpret_cast<const char*>(buf + i + keyLen);
            const size_t left = have - i - keyLen;
            if (left >= 12u && memcmp(v, "PEERPRESSURE", 12u) == 0) info.variant = 3ul;
            else if (left >= 3u && memcmp(v, "RGH", 3u) == 0) info.variant = 1ul;
            else if (left >= 2u && memcmp(v, "XE", 2u) == 0) info.variant = 2ul;
        }
        if (n == 0u) break;
        keep = have < 64u ? have : 64u;
        memmove(buf, buf + have - keep, keep);
    }
    const bool readOk = !ferror(f);
    fclose(f);
    info.valid = readOk && magic && dataOffset >= 24ul && static_cast<size_t>(dataOffset) < total;
    return info;
}

// pploader y DashLaunch escriben "Hdd:" y "Usb:"; el Manager ve Hdd1: y Usb0:.
inline void Install_ManagerPath(const char* value, char* out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!value) return;
    const char* prefix = "";
    const char* rest = value;
    char head[6];
    size_t i = 0u;
    for (; i < 5u && value[i]; ++i) head[i] = static_cast<char>(LaunchIni_ToLowerAscii(static_cast<unsigned char>(value[i])));
    head[i] = '\0';
    if (strncmp(head, "hdd:", 4) == 0) { prefix = "Hdd1:"; rest = value + 4; }
    else if (strncmp(head, "usb:", 4) == 0) { prefix = "Usb0:"; rest = value + 4; }
    const size_t a = strlen(prefix), b = strlen(rest);
    if (a + b + 1u > cap) return;
    memcpy(out, prefix, a);
    memcpy(out + a, rest, b + 1u);
}

// Nombre de modulo que guarda la cabecera del XEX (clave 0x000183FF): sigue ahi aunque
// renombren el archivo.
inline bool Xex_InternalName(const char* path, char* out, size_t cap) {
    if (!out || cap == 0u) return false;
    out[0] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    unsigned char h[4096];
    const size_t n = fread(h, 1u, sizeof(h), f);
    fclose(f);
    if (n < 24u || memcmp(h, "XEX2", 4u) != 0) return false;
    const unsigned long count = (static_cast<unsigned long>(h[20]) << 24) | (h[21] << 16) | (h[22] << 8) | h[23];
    for (unsigned long i = 0ul; i < count && 24u + 8u * i + 8u <= n; ++i) {
        const unsigned char* e = h + 24u + 8u * i;
        if (e[0] != 0u || e[1] != 1u || e[2] != 0x83u || e[3] != 0xFFu) continue;
        const unsigned long at = ((static_cast<unsigned long>(e[4]) << 24) | (e[5] << 16) | (e[6] << 8) | e[7]) + 4ul;
        size_t k = 0u;
        while (at < n && at + k < n && k + 1u < cap && h[at + k] >= 0x20u && h[at + k] < 0x7Fu) {
            out[k] = static_cast<char>(h[at + k]);
            ++k;
        }
        out[k] = '\0';
        return k != 0u;
    }
    return false;
}

// Un slot elegido a mano no puede pisar un plugin ajeno, salvo que se pidiera quitarlo.
inline bool Install_SlotAllowed(const LaunchIniSlots& slots, int preferred, unsigned int removeSlots) {
    if (preferred < 1 || preferred > 5) return true;
    const LaunchIniSlotInfo& s = slots.slots[preferred - 1];
    return s.isEmpty || s.isAnyLink || ((removeSlots >> (preferred - 1)) & 1u) != 0u;
}

// Slot que ya lista AnyLink (1..5) o 0.
inline int Install_FindAnyLink(const LaunchIniSlots& slots) {
    for (int i = 0; i < 5; ++i) {
        if (slots.slots[i].isAnyLink) return i + 1;
    }
    return 0;
}

// Todo lo que puede fallar sin escribir: lee el ini y prepara en 'out' (kInstallIniOutMax)
// como quedara. INSTALL_DONE = se puede seguir.
inline InstallStage Install_PlanIni(FileTxnFs& fs, const InstallRequest& rq, char* out, InstallResult& res) {
    InstallStage stage = INSTALL_NO_MEMORY;
    char* in = static_cast<char*>(malloc(kInstallIniMax));
    char* scratch = static_cast<char*>(malloc(kInstallIniOutMax));
    char* cleared = static_cast<char*>(malloc(kInstallIniOutMax));
    do {
        if (!in || !scratch || !cleared) break;
        FileTxn_Recover(fs, rq.iniPath);
        const TxnReadResult rd = FileTxn_ReadText(rq.iniPath, in, kInstallIniMax);
        if (rd == TXN_READ_TOO_BIG) { stage = INSTALL_INI_TOO_BIG; break; }
        if (rd == TXN_READ_ERROR || (rd == TXN_READ_MISSING && fs.Exists(rq.iniPath))) {
            stage = INSTALL_INI_UNREADABLE;
            break;
        }
        LaunchIniSlots slots;
        LaunchIni_ParseSlots(in, slots);
        if (!Install_SlotAllowed(slots, rq.preferredSlot, rq.removeSlots)) {
            stage = INSTALL_SLOT_FOREIGN;
            break;
        }
        if (LaunchIni_IsUtf16(in)) { stage = INSTALL_INI_UNREADABLE; break; }
        const char* base = in;
        if (rq.removeSlots != 0u) {
            if (!LaunchIni_ClearSlots(in, rq.removeSlots, cleared, kInstallIniOutMax, &res.conflictsRemoved)) {
                stage = INSTALL_INI_TOO_BIG;
                break;
            }
            base = cleared;
        }
        int bare = 0;
        const bool planned = rq.isPpLoader
            ? PpLoaderIni_Edit(base, rq.iniValue, rq.preferredSlot, false, rq.xbdmValue,
                               scratch, kInstallIniOutMax, out, kInstallIniOutMax,
                               &res.slot, NULL, &bare)
            : LaunchIni_Edit(base, rq.iniValue, rq.preferredSlot, false,
                             out, kInstallIniOutMax, &res.slot, NULL);
        if (!planned) { stage = INSTALL_SLOTS_FULL; break; }
        res.iniChanged = (rd == TXN_READ_MISSING) || strcmp(in, out) != 0;
        stage = INSTALL_DONE;
    } while (false);
    free(in);
    free(scratch);
    free(cleared);
    return stage;
}

inline InstallStage Install_CheckXex(FileTxnFs& fs, const char* xex, unsigned long variant) {
    if (!fs.Exists(xex)) return INSTALL_XEX_SOURCE;
    const XexInfo xi = Xex_Inspect(xex);
    if (!xi.valid) return INSTALL_XEX_DAMAGED;
    return xi.variant != 0ul && xi.variant != variant ? INSTALL_XEX_VARIANT : INSTALL_DONE;
}

// Solo plugin e ini. La instalacion completa va por src\common\set_install.h; esto queda para
// reparar sin red ni paquete local.
inline InstallResult Install_Run(FileTxnFs& fs, const InstallRequest& rq) {
    InstallResult res;
    res.stage = INSTALL_NO_MEMORY;
    res.txn = TXN_OK;
    res.slot = 0;
    res.conflictsRemoved = 0;
    res.iniChanged = false;
    char* out = static_cast<char*>(malloc(kInstallIniOutMax));
    do {
        if (!out) break;
        // 1) Todo lo que puede fallar sin escribir, primero.
        FileTxn_Recover(fs, rq.xexDest);
        res.stage = Install_PlanIni(fs, rq, out, res);
        if (res.stage != INSTALL_DONE) break;

        // 2) El .xex.
        res.stage = Install_CheckXex(fs, rq.xexSource ? rq.xexSource : rq.xexDest, rq.variant);
        if (res.stage != INSTALL_DONE) break;
        if (rq.xexSource) {
            res.txn = FileTxn_Replace(fs, rq.xexSource, rq.xexDest, true);
            if (res.txn != TXN_OK) { res.stage = INSTALL_XEX_WRITE; break; }
        }

        // 3) El ini, con .bak; si no cambia no se escribe.
        if (res.iniChanged) {
            res.txn = FileTxn_WriteBuffer(fs, rq.iniPath, out, strlen(out), true);
            if (res.txn != TXN_OK) { res.stage = INSTALL_INI_WRITE; break; }
        }
    } while (false);
    free(out);
    return res;
}

// --- Por que el plugin no esta activo -------------------------------------
enum PluginState {
    PLUGIN_ACTIVE = 0,
    PLUGIN_NO_IPC,             // cargado pero no responde
    PLUGIN_NOT_LISTED,
    PLUGIN_SLOTS_BUSY,         // no listado y los 5 slots ocupados
    PLUGIN_XEX_MISSING,
    PLUGIN_LISTED_NOT_LOADED
};

struct PluginStateInput {
    bool ipcOk;
    bool moduleLoaded;
    bool xexExists;            // el .xex que lista el ini
    LaunchIniSlots slots;      // del ini efectivo (vacios si no hay ini)
};

inline PluginState PluginState_Diagnose(const PluginStateInput& in) {
    if (in.ipcOk) return PLUGIN_ACTIVE;
    if (in.moduleLoaded) return PLUGIN_NO_IPC;
    if (Install_FindAnyLink(in.slots) != 0) {
        return in.xexExists ? PLUGIN_LISTED_NOT_LOADED : PLUGIN_XEX_MISSING;
    }
    for (int i = 0; i < 5; ++i) {
        if (in.slots.slots[i].isEmpty) return PLUGIN_NOT_LISTED;
    }
    return PLUGIN_SLOTS_BUSY;
}
