// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// Opcodes estándar Bluetooth HCI (BT 4.0 a 6.0)
static const u16 HCI_OP_INQUIRY             = 0x0401;
static const u16 HCI_OP_INQUIRY_CANCEL      = 0x0402;
static const u16 HCI_OP_RESET               = 0x0C03;
static const u16 HCI_OP_READ_LOCAL_VERSION  = 0x1001;
static const u16 HCI_OP_READ_BUFFER_SIZE    = 0x1005;
static const u16 HCI_OP_READ_BD_ADDR        = 0x1009;

// Transporte USB-HCI genérico + cargador de firmware externo (.bin/.hcd)
// desde <Unidad>:\Apps\AnyLink 360\firmware
class BtHciTransport {
public:
    BtHciTransport();

    void Shutdown();

    bool IsReady() const { return m_ready; }

private:
    bool SendHciCommand(u16 opcode, const u8* params, u8 paramLen);

    bool m_ready;
    BtAdapterProfile m_activeProfile;
};
