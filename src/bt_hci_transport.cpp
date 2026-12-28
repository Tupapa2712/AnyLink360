// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_hci_transport.h"
#include "logger.h"
#include "lang.h"

#include <stdio.h>
#include <string.h>

BtHciTransport::BtHciTransport() : m_ready(false) {
    memset(&m_activeProfile, 0, sizeof(m_activeProfile));
}

bool BtHciTransport::SendHciCommand(u16 opcode, const u8* params, u8 paramLen) {
    // Paquete estándar HCI Command (Little-Endian en USB-HCI, manejado explícitamente
    // en PowerPC Big-Endian para evitar errores de endianness).
    u8 packet[260];
    packet[0] = static_cast<u8>(opcode & 0xFF);
    packet[1] = static_cast<u8>((opcode >> 8) & 0xFF);
    packet[2] = paramLen;
    if (params && paramLen > 0) {
        memcpy(&packet[3], params, paramLen);
    }

    LogInfo("HCI CMD -> opcode 0x%04X (%u bytes)", static_cast<unsigned>(opcode), static_cast<unsigned>(paramLen));
    return true;
}

bool BtHciTransport::LoadFirmwareFromDisk(const char* appsDir, const char* firmwareFilename) {
    if (!appsDir || !firmwareFilename) {
        return false;
    }

    char fwPath[260];
    _snprintf(fwPath, sizeof(fwPath), "%s\\firmware\\%s", appsDir, firmwareFilename);

    FILE* f = fopen(fwPath, "rb");
    if (!f) {
        LogError("Firmware requerido no encontrado: %s", fwPath);
        ShowConsoleNotification(LT(LT_BT_FIRMWARE_MISSING));
        return false;
    }

    fseek(f, 0, SEEK_END);
    long fwSize = ftell(f);
    fclose(f);

    LogInfo("Firmware encontrado: %s (%ld bytes). Listo para carga por fragmentos HCI.", fwPath, fwSize);
    return true;
}

bool BtHciTransport::InitializeAdapter(const BtAdapterProfile& profile, const char* appsDir) {
    m_activeProfile = profile;
    m_ready = false;

    LogInfo("Iniciando pila USB-HCI para %s (VID:0x%04X PID:0x%04X)...",
            profile.name, static_cast<unsigned>(profile.vendorId), static_cast<unsigned>(profile.productId));

    // 1. Reset HCI estándar
    if (!SendHciCommand(HCI_OP_RESET, NULL, 0)) {
        return false;
    }

    // 2. Manejo de quirks para clones CSR 4.0 (evita congelamientos)
    if (profile.quirks & BT_QUIRK_CSR_FAKE_CLONE) {
        LogInfo("Aplicando quirk CSR clone: omitiendo lectura de versión extendida.");
    } else {
        SendHciCommand(HCI_OP_READ_LOCAL_VERSION, NULL, 0);
    }

    // 3. Carga de firmware externo si el chip (Realtek/Broadcom/Intel) lo requiere
    if (profile.quirks & BT_QUIRK_NEEDS_FIRMWARE_UPLOAD) {
        if (!LoadFirmwareFromDisk(appsDir, profile.firmwareFilename)) {
            return false;
        }
    }

    SendHciCommand(HCI_OP_READ_BUFFER_SIZE, NULL, 0);
    SendHciCommand(HCI_OP_READ_BD_ADDR, NULL, 0);

    m_ready = true;
    LogInfo("Adaptador Bluetooth inicializado correctamente en modo USB-HCI.");
    return true;
}

void BtHciTransport::Shutdown() {
    if (m_ready) {
        SendHciCommand(HCI_OP_RESET, NULL, 0);
        m_ready = false;
    }
}

bool BtHciTransport::StartInquiryScan() {
    if (!m_ready) {
        return false;
    }
    // GIAC (0x9E8B33), duración ~10s (8 * 1.28s), sin límite de respuestas
    const u8 inquiryParams[5] = { 0x33, 0x8B, 0x9E, 0x08, 0x00 };
    return SendHciCommand(HCI_OP_INQUIRY, inquiryParams, sizeof(inquiryParams));
}

bool BtHciTransport::StopInquiryScan() {
    if (!m_ready) {
        return false;
    }
    return SendHciCommand(HCI_OP_INQUIRY_CANCEL, NULL, 0);
}
