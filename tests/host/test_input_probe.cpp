// SPDX-License-Identifier: GPL-3.0-or-later
// Diagnostico de XBGuard (#35): conteo de llamadas a los hooks existentes.
#include <stdio.h>

#include "../../src/input_probe_policy.h"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    CHECK(InputProbe_ComboHeld(0x0082u));
    CHECK(InputProbe_ComboHeld(0x1082u));
    CHECK(!InputProbe_ComboHeld(0x0002u));
    CHECK(!InputProbe_ComboHeld(0x0080u));

    InputProbe p = InputProbe();
    InputProbeReport rep;
    long c[INPUT_PROBE_COUNTERS] = { 0, 0, 0, 0 };
    CHECK(!InputProbe_Step(p, 1000u, false, c, rep));
    c[INPUT_PROBE_XAM401] = 600; c[INPUT_PROBE_CAPS] = 3;
    CHECK(!InputProbe_Step(p, 11000u, false, c, rep));        // cierra ventana previa
    c[INPUT_PROBE_XAM401] = 660;
    CHECK(!InputProbe_Step(p, 12000u, true, c, rep));         // combo: ventana corta
    c[INPUT_PROBE_XAM401] = 700; c[INPUT_PROBE_XAM401_NULL] = 50;
    CHECK(!InputProbe_Step(p, 15000u, true, c, rep));         // mantenido: no rearma
    c[INPUT_PROBE_XAM401] = 760; c[INPUT_PROBE_KERNEL486] = 7;
    CHECK(InputProbe_Step(p, 22000u, false, c, rep));
    CHECK(rep.before[INPUT_PROBE_XAM401] == 600 && rep.before[INPUT_PROBE_CAPS] == 3);
    CHECK(rep.after[INPUT_PROBE_XAM401] == 100 && rep.after[INPUT_PROBE_XAM401_NULL] == 50);
    CHECK(rep.after[INPUT_PROBE_KERNEL486] == 7 && rep.after[INPUT_PROBE_CAPS] == 0);
    CHECK(!InputProbe_Step(p, 23000u, false, c, rep));        // un solo informe

    // Ventana en curso ya larga: se usa como "antes".
    c[INPUT_PROBE_XAM401] = 1000;
    CHECK(!InputProbe_Step(p, 29000u, true, c, rep));
    CHECK(InputProbe_Step(p, 39000u, false, c, rep));
    CHECK(rep.before[INPUT_PROBE_XAM401] == 240);
    CHECK(rep.after[INPUT_PROBE_XAM401] == 0);

    printf("Input probe: %d pass, %d fail\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
