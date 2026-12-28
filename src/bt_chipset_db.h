// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

enum BtQuirkFlags {
    BT_QUIRK_NONE                   = 0,
    BT_QUIRK_CSR_FAKE_CLONE         = 1 << 0, // Clones CSR 4.0: omitir comandos HCI problematicos
    BT_QUIRK_NEEDS_FIRMWARE_UPLOAD  = 1 << 1, // Requiere cargar firmware (.bin/.hcd) al iniciar
    BT_QUIRK_FIXUP_BUFFER_SIZE      = 1 << 2, // Limitar tamano de paquetes ACL para evitar bloqueos
    BT_QUIRK_NO_SUSPEND             = 1 << 3, // Evitar suspension USB selectiva
    BT_QUIRK_HCI_CMD_BULK_OUT       = 1 << 4, // Usar Bulk OUT como ruta de comandos HCI
    BT_QUIRK_HCI_CMD_VENDOR_REQ     = 1 << 5, // Comandos HCI por peticion vendor EP0 (0x40)
    BT_QUIRK_SLOW_CMD               = 1 << 6, // Timeouts HCI ampliados (clones lentos)
    BT_QUIRK_NO_SET_INTERFACE       = 1 << 7, // No enviar SET_INTERFACE ni con alt != 0
    BT_QUIRK_STANDARD_INQUIRY       = 1 << 8, // Forzar Standard Inquiry (sin RSSI/EIR) en clones CSR
    BT_QUIRK_ACTIONS_ATS2851        = 1 << 9, // Actions ATS2851 (limites ACL/buffer/LE seguros)
    BT_QUIRK_BARROT_CLONE           = 1 << 10,// Barrot BR8041/BR8651 (buffer/LE conservador)
    BT_QUIRK_NO_FILTER_CLEAR        = 1 << 12,// Clon CSR probado: Set_Event_Filter puede dejarlo colgado
    BT_QUIRK_DISABLE_BLE            = 1 << 11 // Desactivar BLE/HOGP (evita comandos LE que cuelgan clones)
};

enum BtChipsetFamily {
    CHIPSET_UNKNOWN_GENERIC = 0,
    CHIPSET_CSR,
    CHIPSET_REALTEK,
    CHIPSET_BROADCOM,
    CHIPSET_INTEL,
    CHIPSET_BARROT
};

struct BtAdapterProfile {
    u16 vendorId;
    u16 productId;
    BtChipsetFamily family;
    const char* name;
    u32 quirks;
    const char* firmwareFilename; // NULL si no requiere firmware externo
};

// Busca un perfil conocido por VID/PID; si no existe, devuelve un perfil genérico HCI seguro.
BtAdapterProfile ResolveBtAdapterProfile(u16 vendorId, u16 productId);
// True solo para VID/PID en la tabla de adaptadores Bluetooth conocidos.
// Se usa para el reset en frio: nunca resetear un dispositivo desconocido
// (el modulo Wi-Fi interno tambien puede presentar clase 0xE0/0x01/0x01).
bool IsKnownBtAdapter(u16 vendorId, u16 productId);
const char* BtChipsetFamilyToString(BtChipsetFamily family);
