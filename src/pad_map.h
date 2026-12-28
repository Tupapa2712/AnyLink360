// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Mapeo por mando. Orden: archivo del usuario para el juego, archivo del usuario para el
// mando, base conocida (pads.db) y, sin nada de eso, lo que da el parser.
// Formato, nombres y uso desde el Manager: docs\MAPEO_MANDOS.md.

#include "anylink_ipc.h"
#include "hid_parse.h"

#include <stddef.h>

// Entradas de Xbox, con los nombres que usa RetroBat.
enum PadTarget {
    PT_A = 0, PT_B, PT_X, PT_Y, PT_START, PT_SELECT, PT_HOTKEY,
    PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT,
    PT_LSHOULDER, PT_RSHOULDER, PT_LTHUMB, PT_RTHUMB, PT_LTRIGGER, PT_RTRIGGER,
    PT_LS_UP, PT_LS_DOWN, PT_LS_LEFT, PT_LS_RIGHT, PT_RS_UP, PT_RS_DOWN, PT_RS_LEFT, PT_RS_RIGHT,
    // Guitarra y bateria: lo que no se puede decir con los nombres de arriba. Al final,
    // para no cambiar pads.db ni los archivos ya escritos.
    PT_WHAMMY,                                              // stick derecho X, en reposo a la izquierda del todo
    PT_DRUM_RED, PT_DRUM_YELLOW, PT_DRUM_BLUE, PT_DRUM_GREEN,   // color + marca de parche
    PT_CYMBAL_YELLOW, PT_CYMBAL_BLUE, PT_CYMBAL_GREEN,          // color + marca de platillo
    PT_COUNT
};

// Origen en un byte: 0 nada, 1..32 boton, 0x40.. cruceta, 0x80.. eje*4 + parte.
static const u8 PSRC_HAT = 0x40u;       // + 0 arriba, 1 derecha, 2 abajo, 3 izquierda
static const u8 PSRC_AXIS = 0x80u;
enum { PSRC_POS = 0, PSRC_NEG, PSRC_FULL, PSRC_FULL_INV };

struct PadTweaks;   // title_profile.h

static const int PADMAP_MAX_RULES = 48;
static const int PADMAP_TEXT_MAX = 8192;

struct PadRule {
    u8 target;
    u8 src[2];      // src[1] != 0: los dos a la vez
};

struct PadMap {
    u8 count;
    u8 complete;    // lo que no se nombra queda suelto
    u8 deadzone[2]; // %, stick izquierdo y derecho
    u8 curve[2];    // 0 lineal, 1 suave, 2 rapida
    u8 invert;      // bit 0 LX, 1 LY, 2 RX, 3 RY
    u8 title;       // hay algo propio del juego
    PadRule rule[PADMAP_MAX_RULES];
};

// ---- Logica pura (pruebas host) ----

// titleOnly: solo la seccion del juego. Devuelve los errores de sintaxis; out queda con
// lo que si se entendio.
int  PadMap_Parse(const char* text, u32 len, u32 titleId, bool titleOnly, PadMap& out);
bool PadMap_IsEmpty(const PadMap& m);
const char* PadMap_TargetName(int target);  // el nombre en los archivos
void PadMap_Eval(const PadMap& m, const HidDeviceInfo& info, const HidAxes& axes, HidPadState& st);
void PadMap_Shape(const PadMap& m, HidPadState& st);     // sentido, zona muerta y curva
void PadMap_AxesFromPad(const HidPadState& st, HidAxes& out);

// La base sirve para este descriptor: mando desconocido para AnyLink y con el mismo orden
// de botones y ejes que ve DirectInput. axisMask recibe los ejes X..Slider.
bool PadBase_Eligible(const HidDeviceInfo& info, u8& axisMask);
static const int PADBASE_RECORD = 30;
enum PadBaseResult { PADBASE_OK = 0, PADBASE_ABSENT, PADBASE_BAD, PADBASE_UNKNOWN_PAD, PADBASE_NO_FIT };
// Convierte un registro. false si nombra un boton, eje o cruceta que el mando no tiene.
bool PadBase_Convert(const u8* rec, int buttons, bool hasHat, u8 axisMask, PadMap& out);
PadBaseResult PadBase_Find(const char* path, u16 vid, u16 pid, int buttons, bool hasHat, u8 axisMask,
                           PadMap& out);

// ---- Plugin ----

static const int PADMAP_SOURCES = 3;    // 1 USB, 2 Bluetooth, 3 BLE
static const int PADMAP_SLOTS = 8;

void PadMap_Init(const char* appsDir);  // hilo principal; se puede repetir
void PadMap_Reset();                    // fabrica: borra los archivos del usuario
u16  PadMap_MacTag(const u8 mac[6]);
// Hilo de entrada, con cada informe ya decodificado. tag distingue dos mandos iguales.
// over: zona muerta, curva y sentido del perfil del juego, en lugar de los del mapeo.
void PadMap_Apply(u8 source, u32 slot, u16 tag, const HidDeviceInfo& info, const u8* rep, u16 len,
                  HidPadState& st, const PadTweaks* over = NULL);
// Hilo principal: lee los archivos de los mandos recien llegados. true: hay uno nuevo con
// mapeo automatico y toca avisar.
bool PadMap_Tick(char name[24]);
// playerOf[(origen-1)*8+slot]: jugador, 0xFE listo sin jugador, 0xFF no conectado.
// Con ANYLINK_PADMAP_LIVE, info->text lleva un AnyLinkPadLive.
u32  PadMap_Ipc(u32 op, u32 arg, const u8 playerOf[24], AnyLinkPadMapInfo* io);
