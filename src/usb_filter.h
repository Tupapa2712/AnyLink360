// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Filtro de reclamacion USB, portable y testeable en host.
//
// Objetivo de seguridad:
//  - Nunca reclamar Wi-Fi, Kinect, mandos Xbox 360 nativos ni PIDs 0x045E
//    desconocidos.
//  - Nunca reclamar almacenamiento (0x08), hubs (0x09), audio (0x01) ni HCI
//    Bluetooth (0xE0).
//  - HID de mando conocido si; HID generico solo opt-in; teclado/raton solo
//    opt-in explicito.
//  - GIP (Xbox One/Series) solo con lista blanca de PID.
// ---------------------------------------------------------------------------

bool UsbFilter_IsKnownGamepadVid(u16 vid);
bool UsbFilter_IsRaphnetWii(u16 vid, u16 pid);

// Lista blanca estricta para la re-enumeracion quirurgica en arranque en frio
// de dongles 2.4 GHz (nunca 0x045E ni receptores desconocidos).
bool UsbFilter_IsColdBoot24GHzAllowlisted(u16 vid, u16 pid);

// Lista blanca de mandos HID que pueden quedar ya guardados al cargar el
// plugin tarde: mandos por cable y el dongle RF PS3 de PowerA. Excluye
// Microsoft 0x045E y almacenamiento/hubs/audio/BT (filtrados aparte).
bool UsbFilter_IsColdBootHidControllerAllowlisted(u16 vid, u16 pid);

// 368B:8D81 que puede estar ya en marcha (reinicio sin cortar la corriente del USB): hay que
// mirar sus interfaces antes de tomarlo por una unidad (#38).
bool UsbFilter_AicMayBeRunning(u16 vid, u16 pid, u8 devClass);
// Detecta dongles AICSemi AIC8800D80 en modo almacenamiento USB/CD-ROM (#38).
// Este filtro solo diagnostica: el cambio de modo lo decide Msw_Decide
// (src/wifi/usb_modeswitch.cpp) antes de llegar aqui.
bool UsbFilter_IsAicSemiStorage(u16 vid, u16 pid, u8 devClass);

bool UsbFilter_ShouldClaim(
    u16 vid, u16 pid,
    u8 devClass,
    u8 ifClass, u8 ifSubClass, u8 ifProtocol, u8 ifNumber,
    bool genericMode,
    bool keyboardMouse,
    bool isNotedAudio,
    bool usbdSecPatchActive);
