// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// Clase estándar USB para controladores Bluetooth HCI (BT 4.0 - 6.0)
static const u8 USB_CLASS_WIRELESS       = 0xE0;
static const u8 USB_SUBCLASS_RF          = 0x01;
static const u8 USB_PROTOCOL_BLUETOOTH   = 0x01;

// Exclusión estricta: nunca interceptar dispositivos Microsoft (Wi-Fi interno Slim/E, mandos, Kinect)
static const u16 USB_VID_MICROSOFT       = 0x045E;

struct DetectedBtDevice {
    bool connected;
    u16 vendorId;
    u16 productId;
    u8 usbPort;
    BtAdapterProfile profile;
};

class UsbBtDetector {
public:
    UsbBtDetector();

    // Inicializa el subsistema de detección USB al arranque de la consola.
    bool Initialize();

    // Escanea puertos USB en busca de un adaptador Bluetooth HCI.
    // Devuelve true si hubo un cambio de estado (conexión o desconexión).
    bool PollForAdapter();

    const DetectedBtDevice& GetCurrentDevice() const { return m_current; }

private:
    bool QueryUsbBluetoothDevice(u16& outVid, u16& outPid, u8& outPort);
    DetectedBtDevice m_current;
};
