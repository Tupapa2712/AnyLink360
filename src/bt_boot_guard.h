// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Acceso compartido al boot guard de arranque (implementado en usb_bt_driver.cpp).
// USB Ethernet lo consulta para no ejecutar DriverEntry/AddDevice/chipset/USB
// ni parchear NicInterfaceFlags mientras el logo de Xbox esta en pantalla.

// Variante/Hack compilada solo para trazas de diagnostico. La politica de
// arranque es 100% universal: misma ventana en frio, mismas exclusiones y
// mismas reglas para todos los hacks y adaptadores.
#if defined(ANYLINK_PEERPRESSURE) && ANYLINK_PEERPRESSURE
#define ANYLINK_HACK_TAG "PeerPressure/pploader"
#elif defined(ANYLINK_INCLUDE_USBDSEC) && ANYLINK_INCLUDE_USBDSEC
#define ANYLINK_HACK_TAG "RGH/JTAG/RGH3"
#else
#define ANYLINK_HACK_TAG "XeUnshackle/ABadAvatar"
#endif
#define ANYLINK_COLD_BOOT_WINDOW_MS 120000u

bool UsbBt_BootGuardConfigured();
bool UsbBt_BootGuardReadyForEnet();
bool UsbBt_BootGuardColdBoot();
unsigned int UsbBt_BootGuardRemainingMs();
bool UsbBt_IsColdOrRecoverActive();
bool UsbBt_IsColdUsbReenumBusy();
unsigned int UsbBt_GetColdActivityEndMs();
bool UsbBt_BlocksUsbdRescan();

// Propietario atomico unico BT <-> ENET para sondas/resets frios USB.
bool UsbCold_IsBlocked(int owner);
bool UsbCold_Acquire(int owner);
void UsbCold_Release(int owner, bool didUsbReset);

