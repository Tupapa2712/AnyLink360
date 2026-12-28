// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Que hack tiene la consola y, por tanto, que variante de AnyLink necesita. Cabecera pura:
// el Manager rellena las senales con lo que ve en la consola y el instalador de PC lleva la
// misma tabla en C# con lo que ve en la unidad. Senales que se contradicen o ninguna: no se
// adivina, se ensena lo encontrado y elige el usuario.

#include <stddef.h>
#include <string.h>

enum HackKind {
    HACK_RGH = 0,             // mismo orden que AnyLinkInstallHackType
    HACK_ABADAVATAR = 1,
    HACK_PEERPRESSURE = 2,
    HACK_UNKNOWN = -1
};

// Cada senal vale para un solo hack, salvo DashLaunch y los launch.ini.
enum HackSignal {
    HS_PLUGIN_RGH      = 1 << 0,   // variante del plugin que esta cargado
    HS_PLUGIN_XE       = 1 << 1,
    HS_PLUGIN_PP       = 1 << 2,
    HS_MODULE_PPLOADER = 1 << 3,   // modulos en memoria
    HS_MODULE_XEUNSHACKLE = 1 << 4,
    HS_MODULE_DASHLAUNCH = 1 << 5, // launch.xex: lo lleva tambien XeUnshackle; no decide solo
    HS_FILE_PPLOADER   = 1 << 6,   // pploader.ini o PeerPressure\pploader.xex
    HS_FILE_XEUNSHACKLE = 1 << 7,  // XeUnshackle.xex, BadUpdatePayload, ABadAvatar
    HS_INI_HDD         = 1 << 8,   // launch.ini en el disco interno
    HS_INI_USB         = 1 << 9,   // launch.ini en el USB
    HS_DISK_RGH        = 1 << 10,  // el AnyLink ya instalado es de esta variante
    HS_DISK_XE         = 1 << 11,
    HS_DISK_PP         = 1 << 12
};

enum HackConfidence {
    HACK_CONF_NONE = 0,       // nada que mirar
    HACK_CONF_CONFLICT,       // senales que se contradicen
    HACK_CONF_WEAK,           // solo indicios: se marca, pero se pregunta
    HACK_CONF_SURE
};

struct HackResult {
    int          kind;        // HackKind; con CONFLICT, el mas probable
    int          confidence;
    unsigned int signals;
};

inline HackResult Hack_Detect(unsigned int s) {
    HackResult r;
    r.kind = HACK_UNKNOWN;
    r.confidence = HACK_CONF_NONE;
    r.signals = s;

    // 1) Lo que esta en marcha manda sobre los archivos: una unidad puede llevar restos de otro.
    const bool livePp = (s & (HS_PLUGIN_PP | HS_MODULE_PPLOADER)) != 0u;
    const bool liveXe = (s & (HS_PLUGIN_XE | HS_MODULE_XEUNSHACKLE)) != 0u;
    const bool liveRgh = (s & HS_PLUGIN_RGH) != 0u;
    const int live = (livePp ? 1 : 0) + (liveXe ? 1 : 0) + (liveRgh ? 1 : 0);
    if (live == 1) {
        r.kind = livePp ? HACK_PEERPRESSURE : (liveXe ? HACK_ABADAVATAR : HACK_RGH);
        r.confidence = HACK_CONF_SURE;
        // Variante RGH cargada en una consola con XeUnshackle: puede ser la equivocada.
        if (liveRgh && (s & HS_FILE_XEUNSHACKLE) != 0u) {
            r.confidence = HACK_CONF_CONFLICT;
        }
        return r;
    }
    if (live > 1) {
        // El cargador que esta en memoria es de fiar; la variante del plugin pudo elegirse mal.
        r.kind = (s & HS_MODULE_PPLOADER) ? HACK_PEERPRESSURE
               : (s & HS_MODULE_XEUNSHACKLE) ? HACK_ABADAVATAR
               : livePp ? HACK_PEERPRESSURE : HACK_ABADAVATAR;
        r.confidence = HACK_CONF_CONFLICT;
        return r;
    }

    // 2) Sin nada en marcha: archivos.
    const bool filePp = (s & (HS_FILE_PPLOADER | HS_DISK_PP)) != 0u;
    const bool fileXe = (s & (HS_FILE_XEUNSHACKLE | HS_DISK_XE)) != 0u;
    const bool fileRgh = (s & HS_DISK_RGH) != 0u;
    const int kinds = (filePp ? 1 : 0) + (fileXe ? 1 : 0) + (fileRgh ? 1 : 0);
    if (kinds == 1) {
        r.kind = filePp ? HACK_PEERPRESSURE : (fileXe ? HACK_ABADAVATAR : HACK_RGH);
        r.confidence = HACK_CONF_SURE;
        return r;
    }
    if (kinds > 1) {
        r.kind = filePp ? HACK_PEERPRESSURE : (fileXe ? HACK_ABADAVATAR : HACK_RGH);
        r.confidence = HACK_CONF_CONFLICT;
        return r;
    }

    // 3) Solo launch.ini: con el disco interno lo normal es RGH; solo en USB, cualquiera.
    if ((s & HS_INI_HDD) != 0u) {
        r.kind = HACK_RGH;
        r.confidence = HACK_CONF_WEAK;
    } else if ((s & HS_INI_USB) != 0u) {
        r.kind = HACK_ABADAVATAR;
        r.confidence = HACK_CONF_WEAK;
    }
    return r;
}

inline const char* Hack_VariantKey(int kind) {      // claves de update_manifest.json
    return kind == HACK_RGH ? "rgh" : kind == HACK_ABADAVATAR ? "xe" : kind == HACK_PEERPRESSURE ? "pp" : "";
}

// config.ini: hack_type = auto | rgh | xe | pp. Lo que no se entiende es automatico.
inline int Hack_ParseSetting(const char* v) {
    if (!v) return HACK_UNKNOWN;
    for (int k = HACK_RGH; k <= HACK_PEERPRESSURE; ++k) {
        if (strcmp(v, Hack_VariantKey(k)) == 0) return k;
    }
    return HACK_UNKNOWN;
}

inline const char* Hack_SettingKey(int kind) { return kind == HACK_UNKNOWN ? "auto" : Hack_VariantKey(kind); }

struct HackChoice {
    int  kind;         // variante que se usa; HACK_UNKNOWN = hay que preguntar
    bool manual;
    bool mismatch;     // elegida a mano y lo detectado es otra: aviso y segunda confirmacion
    bool ask;          // automatico sin una deteccion segura
};

// manual = HACK_UNKNOWN es "Automatico". La eleccion manual gana siempre.
inline HackChoice Hack_Choose(const HackResult& found, int manual) {
    HackChoice c;
    c.manual = manual != HACK_UNKNOWN;
    c.mismatch = false;
    c.ask = false;
    if (c.manual) {
        c.kind = manual;
        c.mismatch = found.confidence == HACK_CONF_CONFLICT ||
                     (found.kind != HACK_UNKNOWN && found.kind != manual);
        return c;
    }
    c.ask = found.confidence != HACK_CONF_SURE;
    c.kind = c.ask ? HACK_UNKNOWN : found.kind;
    return c;
}
