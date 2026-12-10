#pragma once

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;

enum BtQuirkFlags {
    BT_QUIRK_NONE                   = 0,
    BT_QUIRK_CSR_FAKE_CLONE         = 1 << 0, // Clones CSR 4.0: omitir comandos HCI problemáticos
    BT_QUIRK_NEEDS_FIRMWARE_UPLOAD  = 1 << 1, // Requiere cargar firmware (.bin/.hcd) al iniciar
    BT_QUIRK_FIXUP_BUFFER_SIZE      = 1 << 2, // Limitar tamaño de paquetes ACL para evitar bloqueos
    BT_QUIRK_NO_SUSPEND             = 1 << 3  // Evitar suspensión USB selectiva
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
