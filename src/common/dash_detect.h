// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Que dashboards hay y donde puede dejar AnyLink sus imagenes. Cabecera pura.
//
// Documentado: Aurora (y su antecesor Freestyle) lee {Aurora}\Data\GameData\FFFF3601_<id>\ y el
// <id> lo pone ella al anadir el Manager a su lista; por eso solo se escribe en carpetas que ya
// existen y nunca se inventa una. Omni 360 y Series 360 toman las caratulas de Aurora. De los
// demas no hay formato publicado: no se escribe nada en sus carpetas.

#include <stddef.h>
#include <string.h>

enum DashKind {
    DASH_AUTO = 0, DASH_AURORA, DASH_OMNI360, DASH_SERIES360, DASH_FREESTYLE, DASH_NEXUS, DASH_OTHER, DASH_COUNT
};

inline const char* Dash_Key(int kind) {           // config.ini: dashboard=
    static const char* const kKeys[DASH_COUNT] = {
        "auto", "aurora", "omni360", "series360", "freestyle", "nexus", "other"
    };
    return kind >= 0 && kind < DASH_COUNT ? kKeys[kind] : kKeys[0];
}

inline const char* Dash_Name(int kind) {
    static const char* const kNames[DASH_COUNT] = {
        "", "Aurora", "Omni 360", "Series 360", "Freestyle", "Nexus", ""
    };
    return kind >= 0 && kind < DASH_COUNT ? kNames[kind] : kNames[0];
}

inline int Dash_ParseSetting(const char* v) {
    for (int i = 0; v && i < DASH_COUNT; ++i) if (strcmp(v, Dash_Key(i)) == 0) return i;
    return DASH_AUTO;
}

inline char Dash_Low(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : c; }

inline bool Dash_Contains(const char* s, const char* word) {
    for (; *s; ++s) {
        size_t i = 0u;
        while (word[i] && Dash_Low(s[i]) == word[i]) ++i;
        if (!word[i]) return true;
    }
    return false;
}

// Por la ruta de su .xex: Series 360 y Nexus se llaman default.xex, asi que cuenta la carpeta.
inline int Dash_Classify(const char* xexPath) {
    if (Dash_Contains(xexPath, "omni360")) return DASH_OMNI360;
    if (Dash_Contains(xexPath, "series360")) return DASH_SERIES360;
    if (Dash_Contains(xexPath, "aurora")) return DASH_AURORA;
    if (Dash_Contains(xexPath, "freestyle") || Dash_Contains(xexPath, "\\fsd")) return DASH_FREESTYLE;
    if (Dash_Contains(xexPath, "\\nexus\\")) return DASH_NEXUS;
    return DASH_OTHER;
}

// Su .xex dentro de la carpeta, el mas propio primero. NULL = no hay mas.
inline const char* Dash_Exe(int kind, int i) {
    static const char* const kOwn[DASH_COUNT] = { NULL, "Aurora.xex", "Omni360.xex", NULL, NULL, NULL, NULL };
    if (kind <= DASH_AUTO || kind >= DASH_OTHER || i < 0) return NULL;
    if (kOwn[kind]) return i == 0 ? kOwn[kind] : i == 1 ? "default.xex" : NULL;
    return i == 0 ? "default.xex" : NULL;
}

// El que se puede elegir para salir despues de 'now' (dir 1 o -1): automatico y los que hay en la
// consola. Si no hay otro devuelve 'now'.
inline int Dash_NextExit(const bool* have, int now, int dir) {
    for (int n = 1; n < DASH_OTHER; ++n) {
        const int k = ((now + dir * n) % DASH_OTHER + DASH_OTHER) % DASH_OTHER;
        if (k == DASH_AUTO || have[k]) return k;
    }
    return now;
}

inline bool Dash_HasGameData(int kind) { return kind == DASH_AURORA || kind == DASH_FREESTYLE; }

// Capturas. A diferencia de las otras tres imagenes, Aurora guarda aqui tambien las del usuario.
static const char kDashShots[] = "SSFFFF3601.asset";
static const unsigned long kDashNoShots = 2048ul;    // solo la cabecera: el archivo vacio que crea Aurora

static const int kDashMax = 12;
struct DashEntry {
    char dir[160];           // carpeta, sin barra final, con la unidad del Manager (Hdd1:, Usb0:)
    int  kind;
    bool isDefault;          // el que abre la consola al encender
    bool manual;             // carpeta que eligio el usuario (dashboard_path)
};
struct DashList { DashEntry e[kDashMax]; int count; };

inline int Dash_Add(DashList& l, const char* dir, int kind, bool isDefault) {
    size_t n = strlen(dir);
    while (n > 0u && (dir[n - 1u] == '\\' || dir[n - 1u] == '/')) --n;
    if (n == 0u || n >= sizeof(l.e[0].dir)) return -1;
    for (int i = 0; i < l.count; ++i) {
        size_t k = 0u;
        while (k < n && Dash_Low(l.e[i].dir[k]) == Dash_Low(dir[k])) ++k;
        if (k == n && l.e[i].dir[n] == '\0') {
            if (isDefault) l.e[i].isDefault = true;
            return i;
        }
    }
    if (l.count >= kDashMax) return -1;
    DashEntry& d = l.e[l.count];
    memcpy(d.dir, dir, n);
    d.dir[n] = '\0';
    d.kind = kind;
    d.isDefault = isDefault;
    d.manual = false;
    return l.count++;
}

// Default= y BUT_*= de un launch.ini.
inline void Dash_ScanIni(const char* text, DashList& l) {
    for (const char* p = text; p && *p; ) {
        const char* nl = strchr(p, '\n');
        size_t len = nl ? static_cast<size_t>(nl - p) : strlen(p);
        const char* s = p;
        p = nl ? nl + 1 : NULL;
        while (len > 0u && (s[len - 1u] == '\r' || s[len - 1u] == ' ' || s[len - 1u] == '\t')) --len;
        while (len > 0u && (*s == ' ' || *s == '\t')) { ++s; --len; }
        const char* eq = static_cast<const char*>(memchr(s, '=', len));
        if (!eq) continue;
        char key[16];
        size_t kn = static_cast<size_t>(eq - s);
        while (kn > 0u && (s[kn - 1u] == ' ' || s[kn - 1u] == '\t')) --kn;
        if (kn == 0u || kn >= sizeof(key)) continue;
        for (size_t i = 0u; i < kn; ++i) key[i] = Dash_Low(s[i]);
        key[kn] = '\0';
        const bool isDefault = strcmp(key, "default") == 0;
        if (!isDefault && strncmp(key, "but_", 4u) != 0) continue;
        const char* v = eq + 1;
        size_t vn = len - static_cast<size_t>(v - s);
        while (vn > 0u && (*v == ' ' || *v == '\t')) { ++v; --vn; }
        char path[176];
        const char* prefix = "";
        if (vn > 5u && Dash_Low(v[0]) == 'h' && Dash_Low(v[1]) == 'd' && Dash_Low(v[2]) == 'd' && v[3] == ':') { prefix = "Hdd1:"; v += 4; vn -= 4u; }
        else if (vn > 5u && Dash_Low(v[0]) == 'u' && Dash_Low(v[1]) == 's' && Dash_Low(v[2]) == 'b' && v[3] == ':') { prefix = "Usb0:"; v += 4; vn -= 4u; }
        const size_t pn = strlen(prefix);
        if (vn == 0u || pn + vn >= sizeof(path)) continue;
        memcpy(path, prefix, pn);
        memcpy(path + pn, v, vn);
        path[pn + vn] = '\0';
        for (char* c = path; *c; ++c) if (*c == '/') *c = '\\';
        char* slash = strrchr(path, '\\');
        if (!slash || !Dash_Contains(slash, ".xex")) continue;    // .con de la NAND y "\sfc:": nada que colocar
        const int kind = Dash_Classify(path);
        if (kind == DASH_OTHER && !isDefault) continue;           // un boton suele abrir una aplicacion suelta
        *slash = '\0';
        Dash_Add(l, path, kind, isDefault);
    }
}

// Carpetas donde suele estar cada uno; sirven si launch.ini no los nombra.
struct DashFolder { const char* dir; int kind; };
static const DashFolder kDashFolders[] = {
    { "Aurora", DASH_AURORA }, { "AuroraLaunch", DASH_AURORA }, { "Apps\\Aurora", DASH_AURORA },
    { "Dash\\Aurora", DASH_AURORA }, { "Dashboard\\Aurora", DASH_AURORA }, { "Dashboards\\Aurora", DASH_AURORA },
    { "Homebrew\\Aurora", DASH_AURORA }, { "Aurora 0.7b", DASH_AURORA }, { "Aurora 0.7b.2", DASH_AURORA },
    { "Freestyle", DASH_FREESTYLE }, { "Apps\\Omni360", DASH_OMNI360 }, { "Omni360", DASH_OMNI360 },
    { "Apps\\Series360", DASH_SERIES360 }, { "Series360", DASH_SERIES360 }, { "Nexus", DASH_NEXUS }
};
static const int kDashFolderCount = sizeof(kDashFolders) / sizeof(kDashFolders[0]);

// Se miran sus carpetas FFFF3601_<id>. En la elegida a mano, sea cual sea su tipo: si no las tiene
// no se escribe nada, igual que en el instalador de PC.
inline bool Dash_LookInside(const DashEntry& d) { return Dash_HasGameData(d.kind) || d.manual; }

// El que se ensena: el elegido a mano, el que abre la consola o el primero encontrado.
inline int Dash_Primary(const DashList& l, int manual) {
    if (manual != DASH_AUTO) return manual;
    for (int i = 0; i < l.count; ++i) if (l.e[i].isDefault) return l.e[i].kind;
    return l.count > 0 ? l.e[0].kind : DASH_AUTO;
}

// FFFF3601_<8 hex>; la _00000000 la inventaban versiones anteriores de AnyLink.
inline bool Dash_IsOurTitleDir(const char* leaf) {
    static const char kId[] = "ffff3601_";
    for (int i = 0; i < 9; ++i) if (Dash_Low(leaf[i]) != kId[i]) return false;
    bool zero = true;
    for (int i = 9; i < 17; ++i) {
        const char c = Dash_Low(leaf[i]);
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
        if (c != '0') zero = false;
    }
    return leaf[17] == '\0' && !zero;
}
