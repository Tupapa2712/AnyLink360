// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Internet del movil por USB (usb_tether=1). Reclama solo la interfaz de red de un movil
// con el "anclaje USB" encendido y la entrega al puente de red del Wi-Fi. El protocolo
// esta en usb_tether_proto; aqui, USBD y el hilo. Un Wi-Fi conectado va primero, y entre
// el movil y el cable decide net_prefer.

#include "wifi_bytes.h"

// Lo que ensena el Manager (AnyLink360_WifiGet, ANYLINK_WIFI_GET_TETHER). Los numeros son
// parte del IPC: anadir al final.
enum TetherUiState {
    TETHER_UI_OFF = 0,          // usb_tether=0, o apagado por el modo seguro o el modo cloud
    TETHER_UI_NONE,             // sin movil con el anclaje encendido
    TETHER_UI_STARTING,
    TETHER_UI_CONNECTED,
    TETHER_UI_NO_DATA,          // el movil contesta, pero dice que no tiene conexion
    TETHER_UI_WAIT_WIFI,        // hay un Wi-Fi en marcha y tiene prioridad
    TETHER_UI_ERROR,
    TETHER_UI_LOW_MEMORY,
    TETHER_UI_UNAVAILABLE,      // esta consola o este arranque no admiten el puente de red
    TETHER_UI_COUNT
};
u32 UsbTether_UiState();

bool UsbTether_Initialize();
void UsbTether_Shutdown();                  // despues de WifiThread_Shutdown
// USBD, en DISPATCH_LEVEL. TryAddDevice debe ver todos los AddDevice.
bool UsbTether_MatchInterface(const u8* ifDesc, const u8* devDesc);
bool UsbTether_TryAddDevice(void* device, u16 vid, u16 pid);
bool UsbTether_IsDevice(void* device);
void UsbTether_RemoveDevice(void* device);
void UsbTether_TickPassive();               // bucle principal
