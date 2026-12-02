#ifndef BT360_HID_PARSE_H
#define BT360_HID_PARSE_H

#include <xtl.h>
#include <stdint.h>

typedef enum _BT360_PAD_TYPE {
    BT_PAD_UNKNOWN = 0,
    BT_PAD_GENERIC_HID,
    BT_PAD_DS4,
    BT_PAD_DUALSENSE,
    BT_PAD_SWITCH_PRO,
    BT_PAD_DS3,
    BT_PAD_XBOX_BLE,
    BT_PAD_WII_REMOTE,
    BT_PAD_WIIU_PRO
} BT360_PAD_TYPE;

#ifdef __cplusplus
extern "C" {
#endif

/* Identify controller family from Bluetooth device name or USB/BT VID:PID */
BT360_PAD_TYPE BtHid_DetectPadType(const char* name, uint16_t vid, uint16_t pid, BOOL isBle);
const char*    BtHid_PadTypeName(BT360_PAD_TYPE type);

/* Parse incoming Classic or BLE HID report into native XINPUT_GAMEPAD + Guide flag */
BOOL BtHid_ParseReport(
    BT360_PAD_TYPE  padType,
    const uint8_t*  report,
    uint16_t        reportLen,
    const uint8_t*  hidDescriptor,
    uint16_t        hidDescriptorLen,
    XINPUT_GAMEPAD* outGamepad,
    BOOL*           outGuide
);

/* Build rumble output reports (returns payload length, or 0 if unsupported) */
uint16_t BtHid_BuildDs4Rumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right);
uint16_t BtHid_BuildDs4UsbRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right);
uint16_t BtHid_BuildDualSenseRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right);
uint16_t BtHid_BuildDualSenseUsbRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right);
uint16_t BtHid_BuildDs3LedRumble(uint8_t* outBuf, uint16_t cap, uint8_t playerIndex, uint8_t left, uint8_t right);
uint16_t BtHid_BuildXboxBleRumble(uint8_t* outBuf, uint16_t cap, uint8_t left, uint8_t right);

/* Build Switch Pro init subcommands (0x03 0x30 full report mode, 0x30 player LED) */
uint16_t BtHid_BuildSwitchProSubcmd(uint8_t* outBuf, uint16_t cap, uint8_t packetCounter,
                                    uint8_t subcmd, const uint8_t* arg, uint8_t argLen);
uint16_t BtHid_BuildSwitchProRumble(uint8_t* outBuf, uint16_t cap, uint8_t packetCounter,
                                    uint8_t left, uint8_t right);

#ifdef __cplusplus
}
#endif

#endif /* BT360_HID_PARSE_H */
