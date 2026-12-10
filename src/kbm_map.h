#pragma once

#include "hid_parse.h"

// ---------------------------------------------------------------------------
// Mapeador teclado/raton -> mando virtual XInput.
//
// Configuracion independiente (kbm.ini) y desactivada por defecto. El raton
// mueve el stick derecho; el teclado puede mover el stick izquierdo/cruceta y
// pulsar botones/gatillos. Todo el estado se calcula en PASSIVE y se sirve al
// mando virtual a traves de Xv (XV_SRC_KBM).
// ---------------------------------------------------------------------------

enum KbmAction {
    KBM_A = 0,
    KBM_B,
    KBM_X,
    KBM_Y,
    KBM_LB,
    KBM_RB,
    KBM_LT,
    KBM_RT,
    KBM_BACK,
    KBM_START,
    KBM_L3,
    KBM_R3,
    KBM_DPAD_UP,
    KBM_DPAD_DOWN,
    KBM_DPAD_LEFT,
    KBM_DPAD_RIGHT,
    KBM_GUIDE,
    KBM_ACTION_COUNT
};

enum KbmMouseAction {
    KBM_M_A = 0,
    KBM_M_B,
    KBM_M_X,
    KBM_M_Y,
    KBM_M_LB,
    KBM_M_RB,
    KBM_M_LT,
    KBM_M_RT,
    KBM_M_BACK,
    KBM_M_START,
    KBM_MOUSE_ACTION_COUNT
};

struct KbmConfig {
    u8  enabled;
    u8  mouseSensitivity; // 1..100 (50 = normal)
    u8  deadzone;         // 0..40 (aplicado al stick del raton)
    u8  invertY;
    u16 keyMap[KBM_ACTION_COUNT];        // HID usage page 0x07 (0 = sin asignar)
    u8  mouseMap[KBM_MOUSE_ACTION_COUNT]; // 0 = sin asignar, 1..5 = boton
};

void Kbm_ResetDefaults(KbmConfig& cfg);
bool Kbm_Init(const char* appsDir); // carga kbm.ini (o defaults) una vez
bool Kbm_Load(const char* appsDir, KbmConfig& cfg);
bool Kbm_Save(const char* appsDir, const KbmConfig& cfg);

void Kbm_SetConfig(const KbmConfig& cfg);
void Kbm_GetConfig(KbmConfig& cfg);
void Kbm_SetEnabled(bool enabled);
bool Kbm_IsEnabled();
void Kbm_SetKey(u8 action, u16 keyUsage);
void Kbm_SetMouse(u8 action, u8 button);
void Kbm_Reset();

void Kbm_UpdateKeyboard(const HidKeyboardState& kb);
void Kbm_UpdateMouse(const HidMouseState& ms);
void Kbm_Tick(float dtMs);
bool Kbm_GetPadState(HidPadState& out);
bool Kbm_IsActive(); // teclado/raton vistos recientemente
bool Kbm_IsReady();  // mapeador activo y al menos un dispositivo visto
u8   Kbm_GetLastKey();
u8   Kbm_GetLastMouseButton();
u32  Kbm_GetLastKeySeq();
u32  Kbm_GetLastMouseSeq();
u32  Kbm_GetGeneration();

// Decodificadores de boot protocol (BT/teclados y ratones sin descriptor).
bool Hid_DecodeKeyboardBoot(const u8* report, u16 len, HidKeyboardState& kb);
bool Hid_DecodeMouseBoot(const u8* report, u16 len, HidMouseState& ms);
