#pragma once
#include <stdint.h>

// Direct aim (mousehook) for AnyLink 360, based on the camera-line engine and
// known camera list from HB-Agadir/X360Remap (GPL-3.0). See NOTICE_X360REMAPP.txt.
// pluginModule = handle del propio plugin: su imagen queda vetada para el mousehook.
void Mousehook_Init(const char* appsDir, void* pluginModule);
void Mousehook_Shutdown();
void Mousehook_OnTitleChanged(uint32_t titleId);

// Applies dx/dy to the current title's camera when a known camera line matches.
// Returns true when the mouse movement has been consumed by direct aim and must
// not also be sent to the right stick. No gamepad state is touched.
bool Mousehook_Tick(uint32_t titleId, int32_t dx, int32_t dy);

bool Mousehook_IsMatched();
const char* Mousehook_ActiveName();
unsigned int Mousehook_LastActiveMs();
unsigned int Mousehook_LoadedLineCount();

// Resultado del ultimo Mousehook_Tick. reason = MhReason (mousehook_guard.h).
// yaw/pitch solo valen si haveYaw/havePitch; se borran al cambiar de titulo.
struct MousehookDiag {
    uint32_t reason;
    uint32_t rejectedWrites;   // movimientos no aplicados por seguridad en este titulo
    uint32_t rejectAddr;       // direccion del ultimo rechazo (0 = ninguna)
    bool     haveYaw;
    bool     havePitch;
    float    yaw;
    float    pitch;
};
void Mousehook_GetDiag(MousehookDiag* out);

// Ultimo estado del juego anterior que tenia lineas (titleId 0 = ninguno).
struct MousehookLast {
    uint32_t titleId;
    MousehookDiag diag;
    char name[40];
};
void Mousehook_GetLast(MousehookLast* out);

// Recarga camera_addresses.txt: RequestReload desde cualquier hilo (IPC) y
// Poll en cada vuelta del hilo principal, que es quien recarga.
void Mousehook_RequestReload();
void Mousehook_Poll();
