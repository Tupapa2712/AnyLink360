#ifndef BT360_REMAP_H
#define BT360_REMAP_H

#include "bt360_ipc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Build canonical 6-byte deviceId for USB VID:PID */
static __inline VOID BtRemap_MakeUsbId(USHORT vid, USHORT pid, uint8_t outId[6]) {
    outId[0] = 0xFEu;
    outId[1] = 0xEDu;
    outId[2] = (uint8_t)(vid >> 8);
    outId[3] = (uint8_t)(vid & 0xFFu);
    outId[4] = (uint8_t)(pid >> 8);
    outId[5] = (uint8_t)(pid & 0xFFu);
}

/* Load persistent remap profiles from /Hdd1/bt360_maps.bin (PASSIVE_LEVEL) */
VOID BtRemap_Init(VOID);

/* Initialize a profile struct to 1:1 Standard defaults */
VOID BtRemap_InitDefaultProfile(BT360_REMAP_PROFILE* prof, const uint8_t deviceId[6], uint8_t isUsb);

/* Find profile index (0..15) by 6-byte deviceId, or -1 if none stored */
int  BtRemap_FindProfileIndex(const uint8_t deviceId[6]);

/* Query/save/reset/preset profiles (thread-safe, persists immediately with FILE_WRITE_THROUGH) */
BOOL BtRemap_GetProfile(const uint8_t deviceId[6], BT360_REMAP_PROFILE* outProfile);
BOOL BtRemap_SetProfile(const BT360_REMAP_PROFILE* profile);
BOOL BtRemap_ResetProfile(const uint8_t deviceId[6]);
BOOL BtRemap_ApplyPreset(const uint8_t deviceId[6], uint8_t isUsb, DWORD presetId);

/* Interactive capture bypass mode (when TRUE, BtRemap_Apply outputs raw unmodified state) */
VOID BtRemap_SetBypass(BOOL enable);
BOOL BtRemap_GetBypass(VOID);
BOOL BtRemap_IsRumbleDisabled(const uint8_t deviceId[6]);

/* O(1) remap execution before XInputdReadState (ZERO CRT, safe at any IRQL!) */
VOID BtRemap_Apply(
    const uint8_t         deviceId[6],
    const XINPUT_GAMEPAD* inRaw,
    BOOL                  inGuide,
    XINPUT_GAMEPAD*       outMapped,
    BOOL*                 outGuide
);

#ifdef __cplusplus
}
#endif

#endif /* BT360_REMAP_H */
