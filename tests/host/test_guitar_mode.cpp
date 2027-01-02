// SPDX-License-Identifier: GPL-3.0-or-later
#include "remap.h"
#include "hid_parse.h"
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

void LogInfo(const char*, ...) {}

static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("FAIL: %s\n", what);
    }
}

static HidPadState MakePad() {
    HidPadState p;
    memset(&p, 0, sizeof(p));
    p.valid = 1u;
    p.buttons = 0x1000u | 0x0100u;
    p.rawButtons = 1u;
    p.leftX = 12345;
    p.leftY = -2345;
    p.rightX = 3000;
    p.rightY = -4000;
    p.leftTrigger = 200u;
    p.rightTrigger = 150u;
    return p;
}

int main() {
    Remap_Init();
    HidPadState p = MakePad();
    Remap_Apply(p);
    ck(!Remap_GetGuitarMode(), "guitar mode starts disabled");
    ck(p.leftX == 12345 && p.leftY == -2345, "disabled keeps left stick");

    Remap_SetGuitarMode(true);
    p = MakePad();
    Remap_Apply(p);
    ck(Remap_GetGuitarMode(), "guitar mode can be enabled");
    ck(p.leftX == 0 && p.leftY == 0, "guitar mode centers left stick");
    ck(p.rightX == 3000 && p.rightY == -4000, "guitar mode keeps right stick");
    ck((p.buttons & 0x1100u) == 0x1100u, "guitar mode keeps buttons");
    ck(p.leftTrigger == 200u && p.rightTrigger == 150u, "guitar mode keeps triggers");

    Remap_Reset();
    p = MakePad();
    Remap_Apply(p);
    ck(!Remap_GetGuitarMode(), "remap reset disables guitar mode");
    ck(p.leftX == 12345 && p.leftY == -2345, "remap reset restores automatic left stick");

    Remap_SetLsToDpad(true);
    Remap_SetGuitarMode(true);
    p = MakePad();
    p.leftX = -30000;
    p.leftY = 20000;
    Remap_Apply(p);
    ck((p.buttons & 0x000Fu) == 0u, "guitar mode suppresses LS-to-DPad conversion");
    ck(p.leftX == 0 && p.leftY == 0, "guitar mode wins over LS-to-DPad on left stick");

    // #35: el panel tactil de DS4/DualSense (boton fisico 14) como boton Guia.
    Remap_Reset();
    Remap_Set(REMAP_GUIDE, 14u);
    p = MakePad();
    p.rawButtons = 1u << 13;
    Remap_Apply(p);
    ck((p.buttons & 0x0400u) != 0u, "touchpad click works as Guide");
    p = MakePad();
    p.rawButtons = 0u;
    Remap_Apply(p);
    ck((p.buttons & 0x0400u) == 0u, "touchpad released frees Guide");
    Remap_Reset();

    printf("test_guitar_mode: checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
