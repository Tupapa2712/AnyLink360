// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hid_parse.h"

// ---------------------------------------------------------------------------
// Mapeador teclado/raton -> mando virtual XInput.
//
// Configuracion independiente (kbm.ini + kbm_profiles.ini por TitleID) y
// desactivada por defecto. El preset por defecto es Xenia Default.
// Todo el estado se calcula en PASSIVE y se sirve al mando virtual via Xv.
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
    KBM_M_L3,
    KBM_M_R3,
    KBM_MOUSE_ACTION_COUNT
};

enum KbmPreset {
    KBM_PRESET_XENIA = 0,
    KBM_PRESET_SHOOTER,
    KBM_PRESET_CLASSIC,
    KBM_PRESET_COUNT,
    KBM_PRESET_CUSTOM = 3
};

static const int KBM_PROFILE_NAME_LEN = 24;
static const int KBM_MAX_PROFILES     = 12;

struct KbmConfig {
    u8  enabled;
    u8  mouseSensitivity;  // X 1..100 (50 = normal)
    u8  mouseSensitivityY; // Y 1..100 (50 = normal)
    u8  deadzone;          // 0..40 (deadzone minima de salida del stick derecho)
    u8  smoothing;         // 0..100 (0 = directo, 100 = muy suave)
    u8  invertY;
    u8  basePreset;        // KbmPreset o KBM_PRESET_CUSTOM
    u16 keyMap[KBM_ACTION_COUNT];     // HID usage page 0x07 (0 = sin asignar)
    u16 keyAltMap[KBM_ACTION_COUNT];  // segunda tecla opcional por accion
    u8  mouseMap[KBM_MOUSE_ACTION_COUNT]; // 0 = sin asignar, 1..5 = boton
    u8  invertX;
    u8  mouseToStick;
    u8  mousehook;       // direct aim por camara (opt-in; default OFF)
    u16 mhSensitivity;   // direct aim: 1..400 % sobre la sensibilidad X del KBM (100)
    u8  mhInvertX;       // direct aim: invertir horizontal (0)
    u8  mhInvertY;       // direct aim: invertir vertical (0; archivo sin la clave: invert_y)
};

struct KbmProfileSummary {
    unsigned int titleId;
    char         name[KBM_PROFILE_NAME_LEN];
    u8           preset;
};

void Kbm_ResetDefaults(KbmConfig& cfg);
void Kbm_ApplyPreset(KbmConfig& cfg, u8 preset);
const char* Kbm_PresetName(u8 preset);
const char* Kbm_KeyName(u16 usage);

bool Kbm_Init(const char* appsDir);
bool Kbm_Load(const char* appsDir, KbmConfig& cfg);
bool Kbm_Save(const char* appsDir, const KbmConfig& cfg);

void Kbm_SetConfig(const KbmConfig& cfg);
void Kbm_GetConfig(KbmConfig& cfg);
// Lo que se aplica de verdad: la configuracion con lo del perfil del juego encima. Kbm_GetConfig
// y lo que se guarda no lo incluyen.
void Kbm_GetEffectiveConfig(KbmConfig& cfg);
struct TitleProfile;
void Kbm_SetTitleOverlay(const TitleProfile* p);    // NULL = nada
void Kbm_SetEnabled(bool enabled);
bool Kbm_IsEnabled();
void Kbm_SetCloudMode(bool active);
void Kbm_SetCloudSession(bool active);
void Kbm_SetKey(u8 action, u16 keyUsage);
void Kbm_SetMouse(u8 action, u8 button);
void Kbm_SetSensitivityY(u8 value);
void Kbm_SetSmoothing(u8 value);
void Kbm_SetPreset(u8 preset);
void Kbm_Reset();

// Perfiles por TitleID (kbm_profiles.ini).
void         Kbm_OnTitleChanged(unsigned int titleId);
unsigned int Kbm_GetActiveTitleId();
bool         Kbm_SaveTitleProfile(unsigned int titleId, const char* name);
bool         Kbm_LoadTitleProfile(unsigned int titleId);
bool         Kbm_DeleteTitleProfile(unsigned int titleId);
bool         Kbm_DuplicateTitleProfile(unsigned int srcTitleId, unsigned int dstTitleId, const char* name);
unsigned int Kbm_GetProfileCount();
bool         Kbm_GetProfileAt(unsigned int index, KbmProfileSummary& out);
bool         Kbm_GetProfileSummary(unsigned int titleId, KbmProfileSummary& out);
bool         Kbm_BuildProfilesText(char* out, size_t outSize);

void Kbm_UpdateKeyboard(const HidKeyboardState& kb);
void Kbm_UpdateMouse(const HidMouseState& ms);
void Kbm_NotifyDeviceAttached();
void Kbm_Tick(float dtMs);
bool Kbm_GetPadState(HidPadState& out);
bool Kbm_GetMouseHookDelta(int& dx, int& dy);
void Kbm_SetMouseMovementCaptured(bool captured);
bool Kbm_IsActive(); // teclado/raton vistos recientemente
bool Kbm_IsReady();  // mapeador activo y al menos un dispositivo visto
u8   Kbm_GetLastKey();
u8   Kbm_GetLastMouseButton();
u32  Kbm_GetLastKeySeq();
// Modificadores pulsados ahora (bit1 Mayus izq, bit5 der, bit6 AltGr).
u8   Kbm_GetModifiers();
u32  Kbm_GetLastMouseSeq();
u32  Kbm_GetGeneration();

// Decodificadores de boot protocol (BT/teclados y ratones sin descriptor).
bool Hid_DecodeKeyboardBoot(const u8* report, u16 len, HidKeyboardState& kb);
bool Hid_DecodeMouseBoot(const u8* report, u16 len, HidMouseState& ms);
