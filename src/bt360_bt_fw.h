#ifndef BT360_BT_FW_H
#define BT360_BT_FW_H

#include "krnl_usbd.h"
#include <stdint.h>

/*
 * Lightweight optional RAM firmware helper for flashless BT 4.0/5.x/6.0 dongles
 * (Realtek RTL8761B/BUV/BW, Broadcom BCM20702/20703, Barrot, Actions).
 * Runs strictly at PASSIVE_LEVEL; 100% static memory; never crashes if firmware file is absent.
 */
BOOL BtFw_IsKnownVendorDongle(USHORT vid, USHORT pid);
const char* BtFw_GetExpectedFile(USHORT vid, USHORT pid);
VOID BtFw_CheckAndLogPassive(USHORT vid, USHORT pid);

#endif /* BT360_BT_FW_H */
