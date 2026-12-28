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

bool UsbBtDetector::QueryUsbBluetoothDevice(u16& outVid, u16& outPid, u8& outPort) {
    // Punto de integración con USBD del kernel de Xbox 360:
    // Aquí se inspeccionan los descriptores USB activos buscando:
    //   bDeviceClass == USB_CLASS_WIRELESS (0xE0)
    //   bDeviceSubClass == USB_SUBCLASS_RF (0x01)
    //   bDeviceProtocol == USB_PROTOCOL_BLUETOOTH (0x01)
    (void)outVid;
    (void)outPid;
    (void)outPort;
    return false;
}

bool UsbBtDetector::PollForAdapter() {
    u16 vid = 0;
    u16 pid = 0;
    u8 port = 0;

    bool found = QueryUsbBluetoothDevice(vid, pid, port);

    if (found && (!m_current.connected || m_current.vendorId != vid || m_current.productId != pid)) {
        m_current.connected = true;
        m_current.vendorId = vid;
        m_current.productId = pid;
        m_current.usbPort = port;
        m_current.profile = ResolveBtAdapterProfile(vid, pid);

        LogInfo("Adaptador BT detectado en puerto %u -> VID:0x%04X PID:0x%04X (%s | Familia: %s)",
                port, vid, pid, m_current.profile.name,
                BtChipsetFamilyToString(m_current.profile.family));

        if (m_current.profile.quirks & BT_QUIRK_NEEDS_FIRMWARE_UPLOAD) {
            LogInfo("Requiere firmware externo: %s",
                    m_current.profile.firmwareFilename ? m_current.profile.firmwareFilename : "desconocido");
        } else {
            LogInfo("Listo para modo USB-HCI directo (sin firmware externo).");
        }

        ShowConsoleNotification(LT(LT_BT_ADAPTER_DETECTED));
        return true;
    }

    if (!found && m_current.connected) {
        LogInfo("Adaptador BT desconectado (VID:0x%04X PID:0x%04X).",
                m_current.vendorId, m_current.productId);
        memset(&m_current, 0, sizeof(m_current));
        ShowConsoleNotification(LT(LT_BT_ADAPTER_LOST));
        return true;
    }

    return false;
}
