// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/kbm_map.h"
#include <stdio.h>
#include <string.h>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "Expected an isolated test directory\n");
        return 2;
    }

    int failures = 0;
    KbmConfig cfg;
    Kbm_ResetDefaults(cfg);
    if (cfg.invertX != 0u || cfg.mouseToStick != 1u) ++failures;
    cfg.invertX = 1u;
    cfg.mouseToStick = 0u;
    if (!Kbm_Save(argv[1], cfg)) return 2;
    KbmConfig loaded;
    if (!Kbm_Load(argv[1], loaded) || loaded.invertX != 1u || loaded.mouseToStick != 0u) ++failures;

    char path[512];
    _snprintf(path, sizeof(path), "%s\\kbm.ini", argv[1]);
    path[sizeof(path) - 1u] = '\0';
    FILE* legacy = fopen(path, "wb");
    if (!legacy) return 2;
    fputs("enabled=1\nmouse_sensitivity_x=50\ninvert_y=0\n", legacy);
    if (fclose(legacy) != 0) return 2;
    if (!Kbm_Load(argv[1], loaded) || loaded.invertX != 0u || loaded.mouseToStick != 1u) ++failures;
    if (!Kbm_Init(argv[1])) return 2;
    Kbm_SetEnabled(true);

    HidMouseState mouse;
    memset(&mouse, 0, sizeof(mouse));
    mouse.valid = 1u;
    mouse.deltaX = 10;
    mouse.deltaY = 10;
    mouse.buttons = 1u;
    mouse.wheel = 1;
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    HidPadState pad;
    if (!Kbm_GetPadState(pad) || pad.rightX <= 0 || pad.rightY <= 0 ||
        pad.rightTrigger != 255u || (pad.buttons & 0x0100u) == 0u) ++failures;

    Kbm_GetConfig(cfg);
    cfg.invertX = 1u;
    cfg.invertY = 1u;
    Kbm_SetConfig(cfg);
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    if (!Kbm_GetPadState(pad) || pad.rightX >= 0 || pad.rightY >= 0) ++failures;

    Kbm_GetConfig(cfg);
    cfg.mouseToStick = 0u;
    Kbm_SetConfig(cfg);
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    if (!Kbm_GetPadState(pad) || pad.rightX != 0 || pad.rightY != 0 ||
        pad.rightTrigger != 255u || (pad.buttons & 0x0100u) == 0u) ++failures;

    Kbm_SetCloudMode(true);
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    if (!Kbm_GetPadState(pad) || pad.rightX <= 0) ++failures;
    Kbm_SetCloudMode(false);
    Kbm_SetCloudSession(true);
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    if (!Kbm_GetPadState(pad) || pad.rightX <= 0) ++failures;
    Kbm_SetCloudSession(false);
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    if (!Kbm_GetPadState(pad) || pad.rightX != 0) ++failures;

    if (!Kbm_SaveTitleProfile(0x12345678u, "test")) ++failures;
    cfg.invertX = 0u;
    cfg.mouseToStick = 1u;
    Kbm_SetConfig(cfg);
    if (!Kbm_Init(argv[1])) return 2;
    Kbm_OnTitleChanged(0x12345678u);
    Kbm_GetConfig(loaded);
    if (loaded.invertX != 1u || loaded.mouseToStick != 0u || !loaded.enabled) ++failures;

    Kbm_SetEnabled(false);
    Kbm_UpdateMouse(mouse);
    Kbm_Tick(16.0f);
    if (Kbm_GetPadState(pad)) ++failures;

    printf("KBM mouse: %d failures\n", failures);
    return failures ? 1 : 0;
}
