// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Desactivar y reactivar plugins del launch.ini (DashLaunch) o pploader.ini (Peer Pressure).
// Desactivar no borra nada: la linea se queda en el mismo ini como comentario
//     ;AnyLink-off plugin2 = Hdd:\otro.xex
// que ningun cargador lee, y plugin2 queda vacio. Sin XTL: prueba en test_plugin_slots.
//
// Que ini lee cada cargador:
//   * DashLaunch 3 (RGH, JTAG y el launch.xex que lleva XeUnshackle): el primer launch.ini que
//     encuentra recorriendo sus 8 primeros dispositivos, en el orden de kPluginSources. Leido en
//     la tabla del binario. Las notas de la 2.x ponen la flash al final.
//   * pploader 1.2: Usb:\pploader.ini y, si no esta, Hdd:\pploader.ini (Main.cpp, FindIniPath).
// Las lineas que empiezan por ';' o '#' son comentario en los dos.

#include <stdlib.h>
#include "../src/file_txn.h"
#include "../src/launch_ini_editor.h"

struct PluginSource {
    const char* path;      // como lo ve el Manager
    const char* show;      // como lo nombra el cargador
    const char* device;    // unidad que hay que montar; NULL = de las de siempre
    bool ppLoader;
    bool readOnly;         // en la flash: AnyLink no escribe en la NAND
};

static const PluginSource kPluginSources[] = {
    { "Usb0:\\launch.ini",     "Usb0:\\launch.ini",  NULL, false, false },
    { "Usb1:\\launch.ini",     "Usb1:\\launch.ini",  NULL, false, false },
    { "Usb2:\\launch.ini",     "Usb2:\\launch.ini",  NULL, false, false },
    { "Hdd1:\\launch.ini",     "Hdd:\\launch.ini",   NULL, false, false },
    { "AlIntMu:\\launch.ini",  "IntMu:\\launch.ini", "\\Device\\BuiltInMuUsb\\Storage", false, false },
    { "AlMmcMu:\\launch.ini",  "MmcMu:\\launch.ini", "\\Device\\BuiltInMuMmc\\Storage", false, false },
    { "AlMu0:\\launch.ini",    "Mu0:\\launch.ini",   "\\Device\\Mu0", false, false },
    { "AlMu1:\\launch.ini",    "Mu1:\\launch.ini",   "\\Device\\Mu1", false, false },
    { "AlFlash:\\launch.ini",  "Flash:\\launch.ini", "\\Device\\Flash", false, true },
    { "Usb0:\\pploader.ini",   "Usb:\\pploader.ini", NULL, true, false },
    { "Hdd1:\\pploader.ini",   "Hdd:\\pploader.ini", NULL, true, false }
};
static const int kPluginSourceCount = static_cast<int>(sizeof(kPluginSources) / sizeof(kPluginSources[0]));

// Los que existen (bit i = kPluginSources[i]), los del cargador de esta consola delante y cada
// grupo en su orden de lectura: el primero de cada grupo es el que cuenta. Devuelve cuantos.
inline int PluginSources_Order(unsigned int found, bool ppFirst, int* out) {
    int n = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < kPluginSourceCount; ++i) {
            if (((found >> i) & 1u) != 0u && kPluginSources[i].ppLoader == ((pass == 0) == ppFirst)) out[n++] = i;
        }
    }
    return n;
}

// El que lee el cargador en lugar de order[at]; at si es el mismo.
inline int PluginSources_Winner(const int* order, int at) {
    int w = 0;
    while (kPluginSources[order[w]].ppLoader != kPluginSources[order[at]].ppLoader) ++w;
    return w;
}

enum PluginSlotsResult {
    PSLOT_OK = 0,
    PSLOT_CHANGED,       // el ini ya no es el que se enseno (otro USB, otro programa): nada tocado
    PSLOT_FULL,          // no hay hueco para reactivar: nada tocado
    PSLOT_UNREADABLE,    // no se lee, es UTF-16 o no cabe en lo que lee el cargador: nada tocado
    PSLOT_WRITE          // no se pudo guardar; el ini anterior sigue
};

static const int kPluginOffMax = 8;
static const int kPluginEntryMax = 5 + kPluginOffMax;
static const char kPluginOffTag[] = ";AnyLink-off";

struct PluginEntry {
    int  slot;                   // 1..5; en una desactivada, el que tenia
    bool off;
    char value[kIniValueCap];    // "" = slot libre
};

struct PluginSlotsLine {
    const char* p;
    size_t len;            // sin el fin de linea
    size_t raw;            // con el
    const char* eq;        // el '=' de un pluginN de [Plugins], activo o desactivado
    int  slot;             // 0 = otra cosa
    bool off;
    char value[kIniValueCap];
};

// Quita el comentario de detras del valor igual que pploader (RemoveInlineComment).
inline void PluginSlots_Value(const char* a, size_t n, char* out, size_t cap) {
    LaunchIni_TrimCopy(a, n, out, cap);
    for (size_t i = 0u; out[i]; ++i) {
        if ((out[i] == ';' || out[i] == '#') && (i == 0u || out[i - 1u] == ' ' || out[i - 1u] == '\t')) {
            out[i] = '\0';
            while (i > 0u && (out[i - 1u] == ' ' || out[i - 1u] == '\t')) out[--i] = '\0';
            return;
        }
    }
}

inline bool PluginSlots_Next(const char*& p, bool& inPlugins, PluginSlotsLine& l) {
    if (!*p) return false;
    const char* const nl = strchr(p, '\n');
    const char* const end = nl ? nl : p + strlen(p);
    l.p = p;
    l.len = static_cast<size_t>(end - p);
    if (l.len != 0u && nl && end[-1] == '\r') --l.len;
    l.raw = static_cast<size_t>(end - p) + (nl ? 1u : 0u);
    l.eq = NULL;
    l.slot = 0;
    l.off = false;
    l.value[0] = '\0';
    p += l.raw;

    const char* a = l.p;
    const char* const stop = l.p + l.len;
    while (a < stop && (*a == ' ' || *a == '\t')) ++a;
    if (a < stop && *a == '[') {
        const char* q = a;
        while (q < stop && *q != ']') ++q;
        if (q < stop) {
            char sec[64];
            LaunchIni_TrimCopy(a + 1, static_cast<size_t>(q - a - 1), sec, sizeof(sec));
            inPlugins = LaunchIni_EqualsNoCase(sec, "Plugins");
        }
        return true;
    }
    if (!inPlugins || a >= stop) return true;
    const size_t tag = sizeof(kPluginOffTag) - 1u;
    if (static_cast<size_t>(stop - a) > tag && strncmp(a, kPluginOffTag, tag) == 0) {
        l.off = true;
        a += tag;
    } else if (*a == ';' || *a == '#') {
        return true;
    }
    const char* q = a;
    while (q < stop && *q != '=') ++q;
    if (q >= stop) return true;
    char key[64];
    LaunchIni_TrimCopy(a, static_cast<size_t>(q - a), key, sizeof(key));
    l.slot = LaunchIni_ParsePluginSlotKey(key);
    if (l.slot == 0) return true;
    l.eq = q;
    PluginSlots_Value(q + 1, static_cast<size_t>(stop - q - 1), l.value, sizeof(l.value));
    return true;
}

// out: los 5 slots y detras las desactivadas. Si una clave se repite manda la ultima. Una
// desactivada que ya vuelve a estar en un slot (la puso Reparar, por ejemplo) no se ensena.
inline int PluginSlots_List(const char* text, PluginEntry* out) {
    memset(out, 0, sizeof(PluginEntry) * kPluginEntryMax);
    for (int i = 0; i < 5; ++i) out[i].slot = i + 1;
    PluginSlotsLine l;
    bool in = false;
    const char* p = text + LaunchIni_BomLen(text);
    while (PluginSlots_Next(p, in, l)) {
        if (l.slot != 0 && !l.off) memcpy(out[l.slot - 1].value, l.value, sizeof(l.value));
    }
    int n = 5;
    in = false;
    p = text + LaunchIni_BomLen(text);
    while (n < kPluginEntryMax && PluginSlots_Next(p, in, l)) {
        if (l.slot == 0 || !l.off || !l.value[0]) continue;
        bool known = false;
        for (int i = 0; i < n && !known; ++i) {
            known = LaunchIni_SamePath(l.value, out[i].value) ||
                    (i < 5 && LaunchIni_IsAnyLinkPlugin(l.value) && LaunchIni_IsAnyLinkPlugin(out[i].value));
        }
        if (known) continue;
        out[n].slot = l.slot;
        out[n].off = true;
        memcpy(out[n++].value, l.value, sizeof(l.value));
    }
    return n;
}

// Deja en out el ini con esa entrada cambiada: desactivada si estaba activa y al reves. what
// tiene que ser lo que se enseno. *slot: el que se vacia o se ocupa.
inline PluginSlotsResult PluginSlots_Toggle(const char* text, const PluginEntry& what, char* out, size_t cap, int* slot) {
    *slot = 0;
    if (!text || !out || cap == 0u || LaunchIni_IsUtf16(text)) return PSLOT_UNREADABLE;
    PluginEntry now[kPluginEntryMax];
    const int n = PluginSlots_List(text, now);
    int at = -1;
    for (int i = 0; i < n; ++i) {
        if (now[i].slot == what.slot && now[i].off == what.off && what.value[0] && strcmp(now[i].value, what.value) == 0) at = i;
    }
    if (at < 0) return PSLOT_CHANGED;
    int to = what.slot;
    if (what.off && now[to - 1].value[0]) {
        for (to = 1; to <= 5 && now[to - 1].value[0]; ++to) {}
        if (to > 5) return PSLOT_FULL;
    }
    *slot = to;

    const char* const eol = LaunchIni_Eol(text);
    const char* const start = text + LaunchIni_BomLen(text);
    PluginSlotsLine l;
    bool in = false, done = false;
    int line = 0, last = -1;          // la linea del slot que cuenta
    const char* p = start;
    for (; PluginSlots_Next(p, in, l); ++line) if (l.slot == to && !l.off) last = line;

    size_t pos = 0u;
    out[0] = '\0';
    bool ok = LaunchIni_Append(out, cap, pos, text, static_cast<size_t>(start - text));
    in = false;
    line = 0;
    p = start;
    for (; ok && PluginSlots_Next(p, in, l); ++line) {
        if (l.off && l.slot != 0 && LaunchIni_SamePath(l.value, what.value)) {
            // La marca que se reactiva, o una vieja del mismo plugin.
            if (what.off && last < 0 && !done) {
                ok = LaunchIni_AppendSlot(out, cap, pos, "plugin", to, what.value, NULL, eol);
                done = true;
            }
            continue;
        }
        if (l.slot != to || l.off || (what.off ? line != last : !l.value[0])) {
            ok = LaunchIni_Append(out, cap, pos, l.p, l.raw);
            continue;
        }
        const size_t head = static_cast<size_t>(l.eq + 1 - l.p);
        if (what.off) {
            // Lo que hubiera detras del '=' era un comentario: a su propia linea.
            const char* c = l.eq + 1;
            while (c < l.p + l.len && (*c == ' ' || *c == '\t')) ++c;
            if (c < l.p + l.len) {
                ok = LaunchIni_Append(out, cap, pos, c, static_cast<size_t>(l.p + l.len - c)) && LaunchIni_AppendStr(out, cap, pos, eol);
            }
            ok = ok && LaunchIni_Append(out, cap, pos, l.p, head) && LaunchIni_AppendStr(out, cap, pos, " ") &&
                 LaunchIni_AppendStr(out, cap, pos, what.value) && LaunchIni_AppendStr(out, cap, pos, eol);
        } else {
            ok = LaunchIni_AppendStr(out, cap, pos, kPluginOffTag) && LaunchIni_AppendStr(out, cap, pos, " ") &&
                 LaunchIni_Append(out, cap, pos, l.p, l.len) && LaunchIni_AppendStr(out, cap, pos, eol) &&
                 LaunchIni_Append(out, cap, pos, l.p, head) && LaunchIni_AppendStr(out, cap, pos, eol);
        }
    }
    return ok ? PSLOT_OK : PSLOT_UNREADABLE;
}

inline PluginSlotsResult PluginSlots_Read(FileTxnFs& fs, const char* path, char* out) {
    FileTxn_Recover(fs, path);
    return FileTxn_ReadText(path, out, kPpLoaderIniMax) == TXN_READ_OK && !LaunchIni_IsUtf16(out) ? PSLOT_OK : PSLOT_UNREADABLE;
}

// Hace el cambio en el archivo. La primera vez guarda el ini entero, sin nada desactivado, en
// <ini>.anylink.bak; cada escritura deja ademas el .bak de siempre.
inline PluginSlotsResult PluginSlots_Apply(FileTxnFs& fs, const char* path, const PluginEntry& what, int* slot) {
    char* const in = static_cast<char*>(malloc(kPpLoaderIniMax));
    char* const out = static_cast<char*>(malloc(kPpLoaderIniMax));    // no puede crecer mas de lo que se lee
    char bak[300];
    PluginSlotsResult r = PSLOT_UNREADABLE;
    *slot = 0;
    if (in && out) {
        r = PluginSlots_Read(fs, path, in);
        if (r == PSLOT_OK) r = PluginSlots_Toggle(in, what, out, kPpLoaderIniMax, slot);
        if (r == PSLOT_OK && (!FileTxn_Sidecar(path, ".anylink.bak", bak, sizeof(bak)) ||
                              (strstr(in, kPluginOffTag) == NULL && FileTxn_Replace(fs, path, bak, false) != TXN_OK) ||
                              FileTxn_WriteBuffer(fs, path, out, strlen(out), true) != TXN_OK)) r = PSLOT_WRITE;
    }
    free(in);
    free(out);
    return r;
}
