#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Mando virtual XInput.
//
// Tecnica (verificada por BT360 en 17559):
//   - xboxkrnl@486  XInputdReadState        -> sirve el estado del mando virtual
//   - xam.xex@685   XamInputGetCapabilitiesEx
//   - xam.xex@402   XamInputSetState        -> captura la vibracion
//   - XamUserBindDeviceCallback (direccion fija + firma de opcodes)
//
// Nunca se depende de un mando original de Xbox 360. Si algo no valida,
// la inyeccion queda deshabilitada (fail-closed) sin afectar al resto.
// ---------------------------------------------------------------------------

bool Xv_Initialize();
void Xv_Shutdown();

// Debe llamarse periodicamente desde el hilo principal (PASSIVE_LEVEL).
void Xv_Tick();

bool Xv_IsActive();
bool Xv_IsAvailable();      // hooks + bind localizados correctamente
bool Xv_IsEnabled();
void Xv_SetEnabled(bool enabled);
// Compatibilidad Stealth: si true (por defecto) no se encadena sobre hooks
// ajenos. Si false, se permite el encadenado antiguo (solo diagnostico).
void Xv_SetSafeHooks(bool enabled);
// Si false, no se instala el trampolin de kernel XInputdReadState; se usa la
// ruta XAM (XamInputGetState). Recomendado en ABadAvatar/XeUnshackle.
void Xv_SetKernelHooks(bool enabled);

// Emulacion por titulo: si false, el pad virtual no se sirve en este titulo
// (los hooks siguen instalados y dejan pasar el mando nativo). Cambiable en
// caliente cuando el Title ID cambia.
void Xv_SetTitleEmulationAllowed(bool allowed);

// Suprime la apertura de la Guia Xbox al pulsar el boton Guide (para que el
// asistente de remapeo pueda capturarlo sin abrir la Guia).
void Xv_SetGuideSuppress(bool enabled);

// Jugador asignado (0..3) o 0xFF si no hay mando virtual activo.
u8   Xv_GetUserIndex();

// Soporte Multi-Jugador (P1..P4) por origen fisico (USB o BT HID).
static const u8 XV_SRC_NONE = 0;
static const u8 XV_SRC_USB  = 1;
static const u8 XV_SRC_BT   = 2;
static const u8 XV_SRC_KBM  = 3;
static const u8 XV_SRC_BLE  = 4;
u8   Xv_GetPlayerForSource(u8 sourceType, u8 sourceSlot);
u8   Xv_GetActiveMask();
u32  Xv_GetActiveCount();

// Ultima vibracion pedida por el juego (0..65535).
u16  Xv_GetLeftMotor();
u16  Xv_GetRightMotor();

// Prueba manual de vibracion desde el Manager (si el dispositivo la soporta).
void Xv_TestVibration(u16 left, u16 right, u32 ms);
