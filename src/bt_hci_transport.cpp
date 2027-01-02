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



void BtHciTransport::Shutdown() {
    if (m_ready) {
        SendHciCommand(HCI_OP_RESET, NULL, 0);
        m_ready = false;
    }
}


