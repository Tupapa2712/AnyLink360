// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"

// ---------------------------------------------------------------------------
// Remapeo de mandos HID.
//
// Tabla global: para cada destino XInput se puede indicar el boton fisico HID
// que lo activa. Valores:
//   0    = usar el mapeo automatico del mando (por defecto)
//   0xFF = desactivar ese destino
//   1..32 = boton fisico HID (bit rawButtons)
//
// Se guarda en <Apps>\remap.ini. El asistente guiado del Manager rellena la
// tabla capturando el boton que el usuario pulsa.
// ---------------------------------------------------------------------------

enum RemapTarget {
    REMAP_UP = 0,
    REMAP_DOWN,
    REMAP_LEFT,
    REMAP_RIGHT,
    REMAP_START,
    REMAP_BACK,
    REMAP_LTHUMB,
    REMAP_RTHUMB,
    REMAP_LB,
    REMAP_RB,
    REMAP_A,
    REMAP_B,
    REMAP_X,
    REMAP_Y,
    REMAP_GUIDE,
    REMAP_LT,
    REMAP_RT,
    REMAP_COUNT
};

// Ejes normalizados que el asistente puede reasignar/invertir.
enum RemapAxis {
    REMAP_AXIS_LX = 0,
    REMAP_AXIS_LY,
    REMAP_AXIS_RX,
    REMAP_AXIS_RY,
    REMAP_AXIS_COUNT
};

// Fuente de cada eje: 0 = automatico (identidad), 1..4 = stick LX/LY/RX/RY,
// 5 = gatillo LT, 6 = gatillo RT.
enum RemapAxisSource {
    REMAP_AXIS_AUTO = 0,
    REMAP_AXIS_SRC_LX,
    REMAP_AXIS_SRC_LY,
    REMAP_AXIS_SRC_RX,
    REMAP_AXIS_SRC_RY,
    REMAP_AXIS_SRC_LT,
    REMAP_AXIS_SRC_RT
};

void Remap_Init();
void Remap_Reset();
void Remap_Set(u8 target, u8 physicalButton);
u8   Remap_Get(u8 target);
void Remap_GetAll(u8* outTargets);
void Remap_SetAll(const u8* targets);
void Remap_Apply(HidPadState& pad);
// El usuario cambio algun boton o eje, o invirtio A y B.
bool Remap_IsCustom();

// Ejes: source = RemapAxisSource, invert = niega el eje.
void Remap_SetAxis(u8 axis, u8 source, bool invert);
u8   Remap_GetAxisSource(u8 axis);
bool Remap_GetAxisInvert(u8 axis);

// Inversion rapida A <-> B (posicion Xbox) aplicada tras el remapeo de botones.
void Remap_SetSwapAB(bool enabled);
bool Remap_GetSwapAB();

// En modo Hitbox/Arcade Stick: convierte el stick izquierdo en D-Pad y limpia LS.
void Remap_SetLsToDpad(bool enabled);
bool Remap_GetLsToDpad();

// Modo guitarra generico: el pad virtual se anuncia como XInput Guitar y se
// anula el stick izquierdo. Los botones, el D-Pad y el stick derecho siguen
// disponibles para el remapeo normal y para el whammy/tilt de cada guitarra.
void Remap_SetGuitarMode(bool enabled);
bool Remap_GetGuitarMode();

const char* Remap_TargetName(u8 target);

bool Remap_Load(const char* appsDir);
bool Remap_Save(const char* appsDir);
