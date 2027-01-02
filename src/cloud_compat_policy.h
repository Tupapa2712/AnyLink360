// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdio.h>
#include <string.h>

// Una sesión de juego en la nube de GodStix empieza por la tienda (0x05AB81F0).
// 0xFFFF011D se tomó por su lanzador, pero es DashLaunch: sale también en registros
// de consolas sin GodStix. Estas tres funciones siguen como estaban porque son las
// que usa el arranque con cloud_gaming_mode=1; el normal usa CloudSession_OnTitle.
// NexusPlay parte de su título
// 0xFFFE4E50 (XboxGameLibrary.exe). El juego real que se lance después puede
// tener cualquier TitleID (el log real vio 0x5454084E), así que no se usa una
// lista cerrada de juegos. La compatibilidad permanece activa durante toda la
// sesión y solo se suelta al volver a un dashboard/Aurora.
static inline bool CloudCompat_IsGodStixEntry(unsigned int titleId) {
    return titleId == 0x05AB81F0u || titleId == 0xFFFF011Du ||
           titleId == 0xFFFE4E50u;
}

static inline bool CloudCompat_IsDashboardTitle(unsigned int titleId) {
    return titleId == 0xF5D10000u || titleId == 0xFFFE07D1u;
}

static inline bool CloudCompat_NextActive(bool active, unsigned int titleId) {
    if (active)
        return !CloudCompat_IsDashboardTitle(titleId);
    return CloudCompat_IsGodStixEntry(titleId);
}

// ---- Arranque normal -------------------------------------------------------
// DashLaunch solo abre sesión si hay un módulo de la nube cargado, y la sesión
// termina en cualquier dashboard: los conocidos y los vistos en esta consola.

static const char* const kCloudModules[3] = { "GsNetIso.xex", "GodStixTools.xex", "NexusLink.xex" };
static const unsigned int kGodStixNovaTitleId = 0x95126000u;

static inline bool CloudCompat_IsKnownDashboard(unsigned int titleId) {
    return CloudCompat_IsDashboardTitle(titleId) ||
           (titleId & 0xFFFF0000u) == 0xF5D20000u ||     // Freestyle
           titleId == 0xC0DE9999u || titleId == 0xFFFF0055u ||  // XeXMenu
           titleId == 0xFFFF0360u;                       // Omni 360
}

// Los juegos llevan dos letras o cifras del editor en la mitad alta ("TT", "MS").
static inline bool CloudCompat_IsPublisherByte(unsigned int c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z');
}
static inline bool CloudCompat_IsCommercial(unsigned int titleId) {
    return CloudCompat_IsPublisherByte(titleId >> 24) && CloudCompat_IsPublisherByte((titleId >> 16) & 0xFFu);
}

// Puede ser el dashboard de esta consola: ni un juego, ni el emulador de Xbox, ni la nube.
static inline bool CloudCompat_CanLearn(unsigned int titleId) {
    return titleId != 0u && titleId != 0xFFFE07D2u &&
           titleId != kGodStixNovaTitleId &&
           !CloudCompat_IsGodStixEntry(titleId) &&
           !CloudCompat_IsCommercial(titleId);
}

enum CloudWhy { CLOUD_WHY_NONE, CLOUD_WHY_STORE, CLOUD_WHY_MODULE, CLOUD_WHY_KNOWN, CLOUD_WHY_BOOT, CLOUD_WHY_FROM };

struct CloudSession {
    bool         active;
    unsigned int boot[2];   // al arrancar y al estabilizarse el arranque
    unsigned int from;      // desde donde se abrio la nube
    int          why;       // CloudWhy del ultimo cambio
};

static inline void CloudSession_Learn(CloudSession& s, int slot, unsigned int titleId) {
    if (!s.active && CloudCompat_CanLearn(titleId)) s.boot[slot & 1] = titleId;
}

// legacy: arranque con cloud_gaming_mode=1. Devuelve si hay sesion con este titulo.
static inline bool CloudSession_OnTitle(CloudSession& s, bool legacy, bool cloudModule,
                                        unsigned int prevTitleId, unsigned int titleId) {
    const bool was = s.active;
    int why = CLOUD_WHY_NONE;
    if (legacy) {
        s.active = CloudCompat_NextActive(was, titleId);
        why = s.active ? CLOUD_WHY_STORE : CLOUD_WHY_KNOWN;
    } else if (was) {
        if (CloudCompat_IsKnownDashboard(titleId)) why = CLOUD_WHY_KNOWN;
        else if (titleId != 0u && (titleId == s.boot[0] || titleId == s.boot[1])) why = CLOUD_WHY_BOOT;
        else if (titleId != 0u && titleId == s.from) why = CLOUD_WHY_FROM;
        s.active = why == CLOUD_WHY_NONE;
    } else {
        if (titleId == 0x05AB81F0u || titleId == kGodStixNovaTitleId || titleId == 0xFFFE4E50u) why = CLOUD_WHY_STORE;
        else if (titleId == 0xFFFF011Du && cloudModule) why = CLOUD_WHY_MODULE;
        s.active = why != CLOUD_WHY_NONE;
        if (s.active) s.from = CloudCompat_CanLearn(prevTitleId) ? prevTitleId : 0u;
    }
    if (s.active != was) s.why = why;
    return s.active;
}

static inline const char* CloudWhy_Text(int why) {
    static const char* const kText[6] = { "-", "titulo de la nube", "DashLaunch con un modulo de la nube",
        "dashboard conocido", "dashboard de esta consola", "titulo desde el que se abrio" };
    return kText[why >= 0 && why < 6 ? why : 0];
}

// Modulos de la nube cargados, en un texto. mask: bit i, kCloudModules[i].
static inline void CloudModules_Text(unsigned int mask, char* out, size_t cap) {
    out[0] = '\0';
    for (int i = 0; i < 3; ++i) {
        if ((mask & (1u << i)) == 0u) continue;
        const size_t n = strlen(out);
        if (n + strlen(kCloudModules[i]) + 2u > cap) return;
        if (n) strcat(out, ",");
        strcat(out, kCloudModules[i]);
    }
    if (!out[0] && cap > 8u) strcpy(out, "ninguno");
}
