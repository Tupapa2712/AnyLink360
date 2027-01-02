// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_bt_detector.h"
#include "logger.h"
#include "lang.h"

#include <stdio.h>
#include <string.h>

UsbBtDetector::UsbBtDetector() {
    memset(&m_current, 0, sizeof(m_current));
}

bool UsbBtDetector::Initialize() {
    LogInfo("Inicializando detector USB Bluetooth (clase HCI 0xE0/0x01/0x01)...");
    // En la Fase 2 aquí se registra el cliente en la pila USBD del kernel de Xbox 360
    // (UsbdRegisterDriver / UsbdAddDevice) para recibir eventos de conexión y desconexión.
    return true;
}


