#ifndef BT360_HCI_TRANSPORT_XB360_H
#define BT360_HCI_TRANSPORT_XB360_H

#include <xtl.h>
#include <stdint.h>
#include "hci_transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Register Xbox 360 USBD Bluetooth driver (EP0 + INT IN + BULK IN + BULK OUT + DS3 USB pairing) */
VOID BtUsb_RegisterDriver(VOID);
VOID BtUsb_TryDeferredBootRetry(BOOL btStackWorking);

/* Return BTstack hci_transport_t singleton backed by static queues + non-blocking CPU 2 KDPC */
const hci_transport_t* BtUsb_GetTransport(VOID);

/* Query dongle attachment & hot-plug generation (polled by PASSIVE_LEVEL worker thread) */
BOOL BtUsb_IsDongleReady(VOID);
ULONG BtUsb_GetAttachGeneration(VOID);
VOID BtUsb_GetDongleInfo(USHORT* vid, USHORT* pid, USHORT* rev, BYTE* epInt, BYTE* epBulkIn, BYTE* epBulkOut);

/* Store local dongle BD_ADDR (big-endian standard display order) for DS3 USB pairing */
VOID BtUsb_SetLocalBdAddr(const uint8_t bdAddr[6]);
BOOL BtUsb_ConsumeDs3PairedFlag(VOID);

/* Pump RX packets & TX-complete events into BTstack (called strictly at PASSIVE_LEVEL!) */
VOID BtUsb_PollPassive(VOID);

#ifdef __cplusplus
}
#endif

#endif /* BT360_HCI_TRANSPORT_XB360_H */
