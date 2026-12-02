#ifndef BT360_XINPUT_H
#define BT360_XINPUT_H

#include <xtl.h>
#include <stdint.h>
#include "bt360_ipc.h"

#define BT360_MAX_VIRTUAL_PADS 4u

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize XAM/XInputd virtual controller hooks & XNotify (call at PASSIVE_LEVEL) */
BOOL BtXInput_Init(VOID);

/* Allocate/release a virtual XInput controller bound cleanly to a free XAM user slot (0..3) */
int  BtXInput_AttachSlot(uint8_t* outUserIndex);
VOID BtXInput_DetachSlot(int slot);

/* Associate device metadata (BD_ADDR or USB VID:PID, type, name) for remap & IPC */
VOID BtXInput_SetSlotMeta(int slot, const uint8_t deviceId[6], BOOL isUsb, uint8_t padType, const char* name);

/* Update latest gamepad state + guide button press from BTstack HID/BLE or USB HID report */
VOID BtXInput_UpdateState(int slot, const XINPUT_GAMEPAD* gamepad, BOOL guidePressed);

/* Poll pending rumble (returns TRUE if changed since last read) */
BOOL BtXInput_ConsumeRumble(int slot, uint8_t* outLeft, uint8_t* outRight);

/* IPC helpers: active virtual ports, raw/mapped state snapshot, and timed TestRumble */
VOID BtXInput_GetActivePorts(BT360_IPC_PORT_INFO outPorts[4]);
BOOL BtXInput_GetRawPortState(DWORD userIndex, XINPUT_GAMEPAD* outRaw, XINPUT_GAMEPAD* outMapped);
BOOL BtXInput_TriggerTestRumble(DWORD userIndex, uint8_t left, uint8_t right, DWORD durationMs);
VOID BtXInput_TickTestRumble(VOID);

/* Native Xbox 360 toast notification via XNotifyQueueUI (xam ord 656) */
VOID BtXInput_Notify(const WCHAR* message);

/* Check if LB + RB + BACK is held for >= 2000 ms on any connected Xbox 360 controller */
BOOL BtXInput_PollQuickScanCombo(VOID);

/* Global in-game / in-app audio hotkeys (works in games, Aurora, YouTube, etc.):
 * Hold LB + RB + DPAD_UP (+10%), DPAD_DOWN (-10%), DPAD_LEFT/RIGHT (Mute toggle).
 * Returns: 0 = none, 1 = Vol Up, -1 = Vol Down, 2 = Toggle Mute */
int  BtXInput_PollAudioHotkey(VOID);

#ifdef __cplusplus
}
#endif

#endif /* BT360_XINPUT_H */
