// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"

class AudioCapture;

// ---------------------------------------------------------------------------
// HID por USB integrado en el MISMO driver USBD del HCI y del audio.
// No registra un segundo USB_DRIVER_OBJECT. Match/Add/Remove solo tocan
// memoria; toda la inicializacion (I/O de control, apertura de endpoints)
// ocurre en un hilo pasivo propio.
// ---------------------------------------------------------------------------

static const int HID_USB_MAX_SLOTS = 4;
// Mandos: los 4 slots y, detras, los demas puertos de un adaptador de GameCube
// (HID_USB_MAX_SLOTS + puerto). Valen en las funciones de mando, no en las de estado.
static const int HID_USB_SOURCES = 8;

struct HidUsbStatus {
    u8  attached;
    u8  ready;
    u8  kind;
    u8  brand;
    u8  model;
    u8  hidProtocol;    // HidProtocol (PS3/PS4/PS5/Switch/DirectInput/...)
    u8  transport;      // 1 = USB, 2 = Bluetooth, 3 = dongle 2.4G
    u8  ifNum;
    u8  protocol;
    u8  epAddr;
    u8  interval;
    u8  battery;        // 0..100, 0xFF = no reporta
    u8  index;          // slot 0..3
    u8  count;          // dispositivos HID conectados (todos los slots)
    u8  gamepadCount;   // mandos conectados
    u8  slotMask;       // bit n = slot n ocupado
    u16 vid;
    u16 pid;
    u16 maxPacket;
    u16 reportLen;
    u32 reports;
    u32 lastReportMs;
    u32 dropped;
    HidPadState      pad;
    HidKeyboardState keyboard;
    HidMouseState    mouse;
    char name[48];
    char lastError[96];
};

bool HidUsb_Initialize();
void HidUsb_Shutdown();
void HidUsb_TickPassive();

// Integracion en el driver USBD existente.
bool HidUsb_MatchInterface(const u8* ifDesc, const void* devDesc);
bool HidUsb_HasPendingMatch(u16 vid, u16 pid);
bool HidUsb_HasPendingMatchEx(u16 vid, u16 pid, bool* outAllowComposite, bool* outIsHidOrXid);
void HidUsb_DiscardPendingMatch(u16 vid, u16 pid);
void HidUsb_NoteAudioDevice(u16 vid, u16 pid);
void HidUsb_AddDevice(void* device);
void HidUsb_RemoveDevice(void* device);
bool HidUsb_IsDevice(void* device);
// Devuelve true si ya hay un slot HID activo/reclamado con ese VID:PID.
bool HidUsb_HasActiveVidPid(u16 vid, u16 pid);
// Diagnostico #40 (Direwolf 4): comprueba si 04B4:2412 estuvo activo/desconectado
// recientemente (<= 30 s) para correlacionar la aparicion de 045E:028E.
bool HidUsb_CheckRecentFlydigi2412Cycle(u32* outElapsedMs, u32* outPrevReports);

// Estado actual (para IPC y para la inyeccion XInput).
// HidUsb_GetStatus devuelve el primer slot con mando (o el primero ocupado).
void HidUsb_GetStatus(HidUsbStatus& out);
bool HidUsb_GetSlotStatus(u32 index, HidUsbStatus& out);
bool HidUsb_GetGamepadState(HidPadState& out);
bool HidUsb_GetGamepadStateSlot(u32 index, HidPadState& out);
bool HidUsb_IsSlotGamepadReady(u32 index);
u32  HidUsb_GetGeneration();   // cambia al conectar/desconectar un mando
u32  HidUsb_GetDeviceCount();  // slots HID ocupados
u32  HidUsb_GetGamepadCount();
u32  HidUsb_GetSlotCount();    // HID_USB_MAX_SLOTS
bool HidUsb_ConsumeGuidePressed();
bool HidUsb_ConsumeSlotGuidePressed(u32 index);
void HidUsb_SetSlotRumble(u32 index, u16 left, u16 right, u8 playerIdx);

// Freno de bucle conectar/desconectar (#55): true mientras dura el bloqueo.
bool HidUsb_IsLoopBlocked(u16 vid, u16 pid);
// Informe de dispositivo: el hilo HID lee los descriptores del slot.
void HidUsb_RequestDescriptors(u32 index);
// Diagnostico: conexiones acumuladas, reportes perdidos, errores y lecturas de
// estado fallidas del slot.
void HidUsb_GetDiagCounters(u32 index, u32& outAttaches, u32& outDropped,
                            u32& outErrors, u32& outSnapshotFails);

// Configuracion (persistida en config.ini).
void HidUsb_SetEnabled(bool enabled);
bool HidUsb_IsEnabled();
void HidUsb_SetDs4AudioEnabled(bool enabled); // experimental: audio jack DS4/DualSense USB
void HidUsb_BindAudioCapture(AudioCapture* capture); // PCM real para el jack DS4
void HidUsb_SetGenericMode(bool enabled);
bool HidUsb_GetGenericMode();
void HidUsb_SetKeyboardMouse(bool enabled);
// Si hidmouse.xex (240p Dream) esta cargado, se dejan los ratones al HID
// nativo para que el plugin de 240p Dream pueda leerlos.
void HidUsb_SetPreserveNativeMouse(bool preserve);
bool HidUsb_GetKeyboardMouse();
