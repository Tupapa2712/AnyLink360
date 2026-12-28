// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Perfiles por juego: <carpeta de AnyLink>\profiles\<TitleID>.ini. Solo llevan lo que
// cambia; lo demas se hereda. Formato, prioridad y limites: docs\extra\PERFILES.md.

#include "hid_parse.h"
#include "kbm_map.h"
#include "pad_map.h"

static const int TPROF_TEXT_MAX = 8192;
static const int TPROF_SECTIONS = 12;
static const int TPROF_SOURCES = KBM_GUIDE;     // la guia puede ser destino, no origen
static const u8  TPROF_NONE = 0xFFu;

// Valores de una seccion de mandos. El orden es el de los nombres en el archivo.
enum TitleProfileValue {
    TPV_DEAD_L = 0, TPV_DEAD_R, TPV_CURVE_L, TPV_CURVE_R,
    TPV_INV_LX, TPV_INV_LY, TPV_INV_RX, TPV_INV_RY,
    TPV_LT_START, TPV_LT_FULL, TPV_RT_START, TPV_RT_FULL,
    TPV_COUNT
};

struct PadTweaks {
    u8  map[TPROF_SOURCES];     // KbmAction de origen -> 0 igual, 1 + KbmAction, TPROF_NONE nada
    u8  val[TPV_COUNT];
    u16 set;                    // bit n: val[n] esta puesto
};

enum { TPS_ALL = 0, TPS_TYPE, TPS_DEVICE };

struct ProfileSection {
    u8  kind;                   // TPS_*
    u8  cls;                    // HidDevClass
    u16 vid, pid;
    PadTweaks t;
};

struct TitleProfile {
    char name[40];
    u16  lines;                 // las que se entienden
    u16  errors;
    // Desde aqui, lo que cambia el comportamiento.
    u8   count;
    u8   mouseCurve;            // exponente en %, 0 = sin poner
    u8   hasKbm;
    ProfileSection sec[TPROF_SECTIONS];
    KbmConfig kbm;              // valores de [kbm]...
    KbmConfig kbmMask;          // ...y que bytes estan puestos
};

// Campo del editor y del archivo.
struct ProfileKey {
    const char* name;
    u16 lo, hi;
    u16 def;                    // el de AnyLink sin tocar nada
};

// ---- Logica pura (plugin, Manager y pruebas) ----

// false: danado (nulos, demasiado grande o ninguna linea que se entienda); out queda vacio.
bool TitleProfile_Parse(const char* text, u32 len, TitleProfile& out);
void TitleProfile_Resolve(const TitleProfile& p, u16 vid, u16 pid, u8 cls, PadTweaks& out);
void TitleProfile_ShapeMap(const PadTweaks& t, PadMap& m);          // sustituye, no suma
void TitleProfile_Output(const PadTweaks& t, u8 cls, HidPadState& st);
const char* TitleProfile_ActionName(int action);                    // KbmAction en el archivo
const char* TitleProfile_ClassName(int cls);                        // gamepad, guitar...
const ProfileKey* TitleProfile_PadKey(int value);                   // TitleProfileValue
// i-esima clave suelta de [kbm] (sin teclas ni botones del raton); NULL al acabar.
const ProfileKey* TitleProfile_KbmKey(int i);
int TitleProfile_KbmValue(const TitleProfile& p, int i);              // -1: sin poner

// ---- Plugin ----

enum { TPROF_USB = 0, TPROF_BT, TPROF_BLE, TPROF_AMPJACK, TPROF_KBM, TPROF_ORIGINS };
static const int TPROF_SLOTS = 8;
static const u32 TPROF_RELEASE_MS = 250u;   // sticks y gatillos en reposo al cambiar

void TitleProfile_Init(const char* appsDir);    // hilo principal; se puede repetir
void TitleProfile_Shutdown();                   // con los hilos de entrada ya parados
void TitleProfile_Reset();                      // fabrica: borra los perfiles
// Hilo principal, unico que lee el disco. true: ha cambiado lo que se aplica.
bool TitleProfile_Tick(u32 titleId, bool enabled);
const TitleProfile* TitleProfile_Current();     // hilo principal; NULL = sin perfil

// Hilos de entrada: mapeo del mando, ajustes de volante, remapeo general y perfil.
void TitleProfile_Chain(u8 origin, u32 slot, u16 tag, const HidDeviceInfo& info, const u8* rep, u16 len,
                        HidPadState& st);
// Mandos sin mapeo propio (GIP por AmpJack) y mando virtual del teclado.
void TitleProfile_Direct(u8 origin, u32 slot, u16 vid, u16 pid, u8 cls, HidPadState& st);
// Lo que quedo publicado con el perfil anterior vale como suelto. Sin candados ni disco: lo
// llaman los ganchos de XInput.
void TitleProfile_Fresh(HidPadState& st);
