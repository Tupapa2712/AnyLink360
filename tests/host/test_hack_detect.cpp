// SPDX-License-Identifier: GPL-3.0-or-later
// X1: deteccion del hack y eleccion manual.
#include "src/common/hack_detect.h"
#include <stdio.h>

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static bool Is(unsigned int s, int kind, int conf) {
    const HackResult r = Hack_Detect(s);
    return r.kind == kind && r.confidence == conf && r.signals == s;
}

int main() {
    // En marcha.
    CHECK(Is(HS_PLUGIN_RGH | HS_INI_HDD | HS_MODULE_DASHLAUNCH, HACK_RGH, HACK_CONF_SURE));
    CHECK(Is(HS_PLUGIN_XE | HS_INI_USB, HACK_ABADAVATAR, HACK_CONF_SURE));
    CHECK(Is(HS_PLUGIN_PP, HACK_PEERPRESSURE, HACK_CONF_SURE));
    CHECK(Is(HS_MODULE_PPLOADER | HS_INI_HDD, HACK_PEERPRESSURE, HACK_CONF_SURE));
    CHECK(Is(HS_MODULE_XEUNSHACKLE, HACK_ABADAVATAR, HACK_CONF_SURE));
    // Restos de otro hack en la unidad: manda lo que esta en marcha.
    CHECK(Is(HS_PLUGIN_PP | HS_FILE_XEUNSHACKLE, HACK_PEERPRESSURE, HACK_CONF_SURE));
    CHECK(Is(HS_PLUGIN_RGH | HS_FILE_PPLOADER, HACK_RGH, HACK_CONF_SURE));
    // Solo archivos.
    CHECK(Is(HS_FILE_PPLOADER | HS_INI_HDD, HACK_PEERPRESSURE, HACK_CONF_SURE));
    CHECK(Is(HS_FILE_XEUNSHACKLE | HS_INI_USB, HACK_ABADAVATAR, HACK_CONF_SURE));
    CHECK(Is(HS_DISK_RGH | HS_INI_HDD, HACK_RGH, HACK_CONF_SURE));
    CHECK(Is(HS_DISK_XE | HS_FILE_XEUNSHACKLE, HACK_ABADAVATAR, HACK_CONF_SURE));
    // Se contradicen: se marca uno, pero nunca como seguro.
    CHECK(Is(HS_PLUGIN_RGH | HS_MODULE_XEUNSHACKLE, HACK_ABADAVATAR, HACK_CONF_CONFLICT));
    CHECK(Is(HS_PLUGIN_XE | HS_MODULE_PPLOADER, HACK_PEERPRESSURE, HACK_CONF_CONFLICT));
    CHECK(Is(HS_PLUGIN_RGH | HS_FILE_XEUNSHACKLE, HACK_RGH, HACK_CONF_CONFLICT));
    CHECK(Is(HS_FILE_PPLOADER | HS_FILE_XEUNSHACKLE, HACK_PEERPRESSURE, HACK_CONF_CONFLICT));
    CHECK(Is(HS_DISK_RGH | HS_FILE_XEUNSHACKLE, HACK_ABADAVATAR, HACK_CONF_CONFLICT));
    CHECK(Is(HS_DISK_RGH | HS_DISK_PP, HACK_PEERPRESSURE, HACK_CONF_CONFLICT));
    // Indicios y nada. launch.ini no dice si es RGH, JTAG u otra cosa.
    CHECK(Is(HS_INI_HDD, HACK_RGH, HACK_CONF_WEAK));
    CHECK(Is(HS_INI_HDD | HS_INI_USB, HACK_RGH, HACK_CONF_WEAK));
    CHECK(Is(HS_INI_USB, HACK_ABADAVATAR, HACK_CONF_WEAK));
    CHECK(Is(0u, HACK_UNKNOWN, HACK_CONF_NONE));
    CHECK(Is(HS_MODULE_DASHLAUNCH, HACK_UNKNOWN, HACK_CONF_NONE));

    // Nunca es "seguro" si dos hacks distintos dejan senal del mismo nivel, ni sin ninguna.
    for (unsigned int s = 0u; s < (1u << 13); ++s) {
        const HackResult r = Hack_Detect(s);
        const bool pp = (s & (HS_PLUGIN_PP | HS_MODULE_PPLOADER)) != 0u;
        const bool xe = (s & (HS_PLUGIN_XE | HS_MODULE_XEUNSHACKLE)) != 0u;
        const bool rgh = (s & HS_PLUGIN_RGH) != 0u;
        if ((pp && xe) || (pp && rgh) || (xe && rgh)) CHECK(r.confidence == HACK_CONF_CONFLICT);
        if (r.confidence == HACK_CONF_SURE) CHECK(r.kind != HACK_UNKNOWN);
        if (r.kind == HACK_UNKNOWN) CHECK(r.confidence == HACK_CONF_NONE);
        const HackChoice c = Hack_Choose(r, HACK_UNKNOWN);
        CHECK(c.ask == (r.confidence != HACK_CONF_SURE) && (c.kind == HACK_UNKNOWN) == c.ask && !c.manual && !c.mismatch);
        for (int m = HACK_RGH; m <= HACK_PEERPRESSURE; ++m) {
            const HackChoice h = Hack_Choose(r, m);
            CHECK(h.manual && h.kind == m && !h.ask);
            if (r.confidence == HACK_CONF_SURE) CHECK(h.mismatch == (r.kind != m));
        }
    }
    // Sin nada detectado, elegir a mano no avisa de un choque que no existe.
    CHECK(!Hack_Choose(Hack_Detect(0u), HACK_PEERPRESSURE).mismatch);
    CHECK(Hack_Choose(Hack_Detect(HS_INI_HDD), HACK_PEERPRESSURE).mismatch);

    CHECK(Hack_ParseSetting("rgh") == HACK_RGH && Hack_ParseSetting("xe") == HACK_ABADAVATAR);
    CHECK(Hack_ParseSetting("pp") == HACK_PEERPRESSURE);
    CHECK(Hack_ParseSetting("auto") == HACK_UNKNOWN && Hack_ParseSetting("") == HACK_UNKNOWN);
    CHECK(Hack_ParseSetting(NULL) == HACK_UNKNOWN && Hack_ParseSetting("RGH3") == HACK_UNKNOWN);

    printf("test_hack_detect: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
