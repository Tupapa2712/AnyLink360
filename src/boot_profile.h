// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Que partes se inician en este arranque. Se decide una vez: apagar AmpJack o la captura
// con la consola en marcha, al entrar en la nube, acabo en luz roja en los ensayos E8 y E9
// (docs/extra/NUBE.md). Logica pura.

#include <stdio.h>
#include <string.h>

enum CloudMode { CLOUD_MODE_OFF = 0, CLOUD_MODE_ON = 1, CLOUD_MODE_ONCE = 2 };   // cloud_gaming_mode

// cloud_test: solo cuenta en un arranque Cloud y devuelve UNA pieza, para saber cual estorba.
enum CloudTest { CLOUD_TEST_NONE = 0, CLOUD_TEST_KERNEL, CLOUD_TEST_PADS, CLOUD_TEST_GUIDE, CLOUD_TEST_COUNT };

struct BootProfile {
    bool kernel;    // UsbdSecPatch y XInputCaps
    bool net;       // Wi-Fi USB y movil por USB
    bool ampjack;
    bool pads;      // mandos virtuales: ganchos de XInput
    bool guide;     // panel de la Guia
    bool capture;   // captura MEC
    bool voice;     // ganchos de voz y hilos de AmpJack
};

static inline BootProfile BootProfile_Make(bool safeMode, bool cloudMode, unsigned int cloudTest) {
    const bool all = !safeMode && !cloudMode;
    const unsigned int test = cloudMode && !safeMode ? cloudTest : static_cast<unsigned int>(CLOUD_TEST_NONE);
    BootProfile p;
    p.kernel  = all || test == CLOUD_TEST_KERNEL;
    p.net     = all;
    p.ampjack = all;
    p.pads    = all || test == CLOUD_TEST_PADS;
    p.guide   = all || test == CLOUD_TEST_GUIDE;
    p.capture = all;
    p.voice   = all;
    return p;
}

// Lo que se quedo sin iniciar, para el log. "nada" si esta todo.
static inline void BootProfile_Missing(const BootProfile& p, char* out, size_t cap) {
    const bool on[7] = { p.kernel, p.net, p.ampjack, p.pads, p.guide, p.capture, p.voice };
    static const char* const kName[7] = { "parches de kernel", "Wi-Fi USB", "AmpJack", "mandos virtuales",
                                          "panel de la Guia", "captura MEC", "voz" };
    out[0] = '\0';
    for (int i = 0; i < 7; ++i) {
        if (on[i]) continue;
        const size_t n = strlen(out);
        if (n + strlen(kName[i]) + 3u > cap) return;
        if (n) strcat(out, ", ");
        strcat(out, kName[i]);
    }
    if (!out[0] && cap > 5u) strcpy(out, "nada");
}

static inline const char* CloudTest_Text(unsigned int test) {
    static const char* const kText[CLOUD_TEST_COUNT] = { "ninguna", "parches de kernel", "mandos virtuales",
                                                         "panel de la Guia" };
    return kText[test < static_cast<unsigned int>(CLOUD_TEST_COUNT) ? test : 0u];
}
