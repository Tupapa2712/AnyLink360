// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Modos "Xbox" y "Emulador" de los mandos de Wii y GameCube, perfiles por titulo y
// estado nativo para la API de emuladores. Ajustes en <AnyLink>\pad_modes.ini.

#include "native_pad.h"
#include "wii_ext.h"

struct AnyLinkEmuPads;

enum PadMode { PADMODE_AUTO = 0, PADMODE_XBOX, PADMODE_EMULATOR, PADMODE_COUNT };
enum PadOrientation { PADORI_AUTO = 0, PADORI_VERTICAL, PADORI_HORIZONTAL, PADORI_COUNT };
enum PadTilt { PADTILT_OFF = 0, PADTILT_ON, PADTILT_INVERTED, PADTILT_COUNT };

// Opciones, en el orden de la IPC (AnyLinkPadMapInfo.option).
enum PadOption {
    PADOPT_MODE = 0, PADOPT_ORIENTATION, PADOPT_SHAKE, PADOPT_SHAKE_LEVEL, PADOPT_TILT,
    PADOPT_EMU_SHAKE, PADOPT_KNOWN_BASE, PADOPT_NOTICE, PADOPT_COUNT
};

static const int PADMODES_MAX_TITLES = 32;

void PadModes_Init(const char* appsDir);    // hilo principal; se puede repetir
void PadModes_Reset();                      // ajustes de fabrica
void PadModes_SetTitle(u32 titleId);
u32  PadModes_GetTitle();
u32  PadModes_GetOption(int opt);
bool PadModes_SetOption(int opt, u32 value);
u32  PadModes_GetTitleMode(u32 titleId);            // PadMode; AUTO = sin ajuste propio
bool PadModes_SetTitleMode(u32 titleId, u32 mode);
bool PadModes_ConsumeDirty();
bool PadModes_Save();

// Perfil activo ahora: 0 = modo Xbox.
u32  PadModes_ActiveProfile();
const char* PadModes_ProfileName(u32 profile);
u32  PadModes_ProfileTitle(u32 profile);

// Traducen el estado propio del mando. st llega con la salida de siempre y solo se cambia
// donde el modo lo pide. Devuelven true si se aplico un perfil de emulador.
bool PadModes_ApplyWii(const NativePad& n, WiiMotion& m, u32 now, HidPadState& st);
bool PadModes_ApplyGc(const NativePad& n, HidPadState& st);

// Copia para la API nativa. source: 1 = USB, 2 = Bluetooth. Un solo hilo escribe cada slot.
void PadModes_Publish(u8 source, u32 slot, const NativePad& n);
void PadModes_Clear(u8 source, u32 slot);
bool PadModes_ReadNative(u8 source, u32 slot, NativePad& out);
// playerOf[source-1][slot] = jugador 0..3 o 0xFF.
u32  PadModes_FillApi(AnyLinkEmuPads* out, u32 size, const u8 playerOf[2][8]);
