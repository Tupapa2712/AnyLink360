// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_chipset_db.h"

namespace {

// Tabla inicial de adaptadores Bluetooth USB comunes (4.0 a 5.4/6.0).
// Los dongles no listados igualmente funcionan mediante el perfil genérico USB-HCI.
const BtAdapterProfile kKnownAdapters[] = {
    // CSR 4.0 (originales y clones genéricos muy comunes)
    { 0x0A12, 0x0001, CHIPSET_CSR, "CSR8510 A10 / Clon Genérico BT 4.0",
      BT_QUIRK_CSR_FAKE_CLONE | BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr },

    // Realtek BT 5.0 / 5.1 / 5.3 / 5.4 (USB: rtl8761bu_fw.bin + rtl8761bu_config.bin)
    { 0x0BDA, 0x8771, CHIPSET_REALTEK, "Realtek RTL8761B BT 5.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x0BDA, 0xA725, CHIPSET_REALTEK, "Realtek RTL8761BU BT 5.3",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
       { 0x2357, 0x0604, CHIPSET_REALTEK, "TP-Link UB500 / UB500 Plus / UB600 (Realtek RTL8761BU)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x2357, 0x0605, CHIPSET_REALTEK, "TP-Link UB600 (Realtek RTL8761BUV)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x37AD, 0x0600, CHIPSET_REALTEK, "TP-Link UB600 (Realtek RTL8761BUV)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x2C4E, 0x0115, CHIPSET_REALTEK, "Mercusys MA530 (Realtek RTL8761BU)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x2B89, 0x6275, CHIPSET_REALTEK, "UGREEN Bluetooth 5.0 (Realtek RTL8761BU)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x0B05, 0x190E, CHIPSET_REALTEK, "ASUS USB-BT500 (Realtek RTL8761BU)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x0BDA, 0x8761, CHIPSET_REALTEK, "Realtek RTL8761BU BT 5.x (clon 0BDA:8761)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x2550, 0x8761, CHIPSET_REALTEK, "Realtek RTL8761BU BT 5.1 (0x2550:8761)",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    { 0x0BDA, 0xB851, CHIPSET_REALTEK, "Realtek RTL8851BU BT 5.3",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8851bu_fw.bin" },
    { 0x0BDA, 0x8760, CHIPSET_REALTEK, "Realtek RTL8761A BT 4.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761a_fw.bin" },

    // Realtek BT 4.0 / 4.2 (8723)
    { 0x0BDA, 0x8723, CHIPSET_REALTEK, "Realtek RTL8723A BT 4.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8723a_fw.bin" },
    { 0x0BDA, 0xB001, CHIPSET_REALTEK, "Realtek RTL8723B BT 4.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8723b_fw.bin" },
    // Realtek BT 5.3 (8761BU alt)
    { 0x0BDA, 0xA729, CHIPSET_REALTEK, "Realtek RTL8761BU BT 5.3",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8761bu_fw.bin" },
    // Realtek BT 5.1 (8822C)
    { 0x0BDA, 0xC822, CHIPSET_REALTEK, "Realtek RTL8822C BT 5.1",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8822cu_fw.bin" },
    // Realtek BT 5.2 (8852A)
    { 0x0BDA, 0x2852, CHIPSET_REALTEK, "Realtek RTL8852A BT 5.2",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8852au_fw.bin" },
    // Realtek BT 5.2/5.3 (8852C)
    { 0x0BDA, 0xC852, CHIPSET_REALTEK, "Realtek RTL8852C BT 5.2/5.3",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8852cu_fw.bin" },
    { 0x0BDA, 0x4852, CHIPSET_REALTEK, "Realtek RTL8852C BT 5.2/5.3",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD | BT_QUIRK_NO_SUSPEND,
      "rtl8852cu_fw.bin" },

    // Broadcom BT 4.0
    { 0x0A5C, 0x21E8, CHIPSET_BROADCOM, "Broadcom BCM20702A0 BT 4.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD,
      "BCM20702A1-0a5c-21e8.hcd" },
    { 0x0A5C, 0x21E6, CHIPSET_BROADCOM, "Broadcom BCM20702A1 BT 4.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD,
      "BCM20702A1-0a5c-21e6.hcd" },
    { 0x0A5C, 0x21D7, CHIPSET_BROADCOM, "Broadcom BCM43142A0 BT 4.0",
      BT_QUIRK_NEEDS_FIRMWARE_UPLOAD,
      "BCM43142A0-0a5c-21d7.hcd" },

    // Intel BT 5.x (AX200/AX201/9260/9560 integrados y USB)
    { 0x8087, 0x0A2B, CHIPSET_INTEL, "Intel Wireless Bluetooth 5.1 (AX200/AX201)",
      BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr },
    { 0x8087, 0x0026, CHIPSET_INTEL, "Intel Bluetooth 4.0 (7260/7265)",
      BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr },
    { 0x8087, 0x0AAA, CHIPSET_INTEL, "Intel Bluetooth 5.2",
      BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr },

    // Barrot BT 5.0/5.3/5.4 basados en ROM (no requieren firmware externo)
    { 0x33FA, 0x0001, CHIPSET_BARROT, "Barrot BR8041/BR8651 BT 5.x",
      BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr },
    { 0x33FA, 0x0010, CHIPSET_BARROT, "UGREEN CM748 BT 5.4 (Barrot BR8554)",
      BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr },
    // Sin probar: identidad publica en docs/extra/SIN_DATOS.md.
    { 0x33FA, 0x0012, CHIPSET_BARROT, "UGREEN BT 6.0 (Barrot, sin probar)",
      BT_QUIRK_FIXUP_BUFFER_SIZE | BT_QUIRK_NO_SUSPEND,
      nullptr }
};

} // namespace

bool IsKnownBtAdapter(u16 vendorId, u16 productId) {
    const unsigned int count = sizeof(kKnownAdapters) / sizeof(kKnownAdapters[0]);
    for (unsigned int i = 0; i < count; ++i) {
        if (kKnownAdapters[i].vendorId == vendorId &&
            kKnownAdapters[i].productId == productId) {
            return true;
        }
    }
    return false;
}

BtAdapterProfile ResolveBtAdapterProfile(u16 vendorId, u16 productId) {
    const unsigned int count = sizeof(kKnownAdapters) / sizeof(kKnownAdapters[0]);
    for (unsigned int i = 0; i < count; ++i) {
        if (kKnownAdapters[i].vendorId == vendorId &&
            kKnownAdapters[i].productId == productId) {
            return kKnownAdapters[i];
        }
    }

    // Fallback universal para cualquier dongle estándar USB-HCI (4.0 a 6.0)
    BtAdapterProfile genericProfile = {
        vendorId,
        productId,
        CHIPSET_UNKNOWN_GENERIC,
        "Adaptador Bluetooth USB-HCI Genérico",
        BT_QUIRK_NO_SUSPEND,
        nullptr
    };
    return genericProfile;
}

const char* BtChipsetFamilyToString(BtChipsetFamily family) {
    switch (family) {
        case CHIPSET_CSR:      return "CSR";
        case CHIPSET_REALTEK:  return "Realtek";
        case CHIPSET_BROADCOM: return "Broadcom";
        case CHIPSET_INTEL:    return "Intel";
        case CHIPSET_BARROT:   return "Barrot";
        default:               return "Genérico HCI";
    }
}
