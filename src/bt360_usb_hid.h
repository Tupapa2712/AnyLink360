#ifndef BT360_USB_HID_H
#define BT360_USB_HID_H

#include <xtl.h>
#include <stdint.h>

/*
 * BT360 Wired USB HID Controller Engine (inspired by EinTim23/hiddriver360)
 *
 * - 100% static pools, ZERO CRT (malloc/free/_vsnprintf) in DISPATCH_LEVEL / CPU 2!
 * - Supports up to 4 simultaneous wired USB HID gamepads (Class=0x03, SubClass=0, Proto=0):
 *     * DualShock 3 (054C:0268) — USB gameplay + LED + Rumble + auto BT dongle MAC pairing!
 *     * DualShock 4 (054C:05C4 / 09CC / 0BA0) — USB gameplay + Lightbar + Rumble!
 *     * DualSense   (054C:0CE6 / 0DF2) — USB gameplay + Lightbar + Rumble!
 *     * Switch Pro  (057E:2009) — USB Nintendo handshake + Full Mode + HD Rumble!
 *     * Generic / Android USB HID Gamepads — USB HID report descriptor parser!
 * - All OUT transfers (rumble/LED/handshake) dispatched to CPU 2 via static KDPC_K (NO blocking DPC).
 */

VOID BtUsbHid_Init(VOID);
VOID BtUsbHid_SetLocalBtAddr(const uint8_t bdAddr[6], BOOL valid);
BOOL BtUsbHid_ConsumeDs4PairedKey(uint8_t outBdAddr[6], uint8_t outLinkKey[16]);

/* Called from UsbdRegisterDriverObject callbacks on CPU 2 @ DISPATCH_LEVEL */
BOOL BtUsbHid_MatchDevice(USHORT vid, USHORT pid, BYTE devClass, BYTE ifClass, BYTE ifSub, BYTE ifProto);
BOOL BtUsbHid_AddDevice(PVOID device, USHORT vid, USHORT pid, BYTE ifNum);
BOOL BtUsbHid_RemoveDevice(PVOID device);

/* Called from PASSIVE_LEVEL worker thread every 2 ms: attaches/detaches XInput slots, parses HID, sends rumble */
VOID BtUsbHid_TickPassive(VOID);

#endif /* BT360_USB_HID_H */
