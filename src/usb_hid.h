#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"

// ---------------------------------------------------------------------------
// HID por USB integrado en el MISMO driver USBD del HCI y del audio.
// No registra un segundo USB_DRIVER_OBJECT. Match/Add/Remove solo tocan
// memoria; toda la inicializacion (I/O de control, apertura de endpoints)
// ocurre en un hilo pasivo propio.
// ---------------------------------------------------------------------------

static const int HID_USB_MAX_SLOTS = 4;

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
void HidUsb_NoteAudioDevice(u16 vid, u16 pid);
void HidUsb_AddDevice(void* device);
void HidUsb_RemoveDevice(void* device);
bool HidUsb_IsDevice(void* device);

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

// Configuracion (persistida en config.ini).
void HidUsb_SetEnabled(bool enabled);
bool HidUsb_IsEnabled();
void HidUsb_SetGenericMode(bool enabled);
bool HidUsb_GetGenericMode();
void HidUsb_SetKeyboardMouse(bool enabled);
bool HidUsb_GetKeyboardMouse();
