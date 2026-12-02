#ifndef BT360_IPC_H
#define BT360_IPC_H

#include <xtl.h>
#include <stdint.h>

/*
 * BT360 Resident Plugin <-> bt360_manager.xex IPC ABI (exported by ordinal 1..24)
 * bt360_manager.xex resolves these exports dynamically from XexGetModuleHandle("bt360.xex")
 * via XexGetProcedureAddress(hMod, ordinal, &fn).
 */
#define BT360_IPC_ABI_VERSION    0x00020100u
#define BT360_IPC_MAX_DEVICES    16u
#define BT360_IPC_NAME_LEN       48u
#define BT360_REMAP_MAX_PROFILES 16u
#define BT360_REMAP_INPUT_COUNT  17u

#define BT360_ADDR_CLASSIC       0u
#define BT360_ADDR_LE_PUBLIC     1u
#define BT360_ADDR_LE_RANDOM     2u

/* Device class bit in deviceClass */
#define BT360_DEV_CLASS_GAMEPAD  0u
#define BT360_DEV_CLASS_AUDIO    1u

/* Official Xbox 360 Guide bit (used in GetRawPortState wButtons for UI/capture) */
#define BT360_XINPUT_GUIDE_BIT   0x0400u

/* Remap logical input indices (0..16, or 0xFF = disabled/none) */
#define BT360_IN_DPAD_UP         0u
#define BT360_IN_DPAD_DOWN       1u
#define BT360_IN_DPAD_LEFT       2u
#define BT360_IN_DPAD_RIGHT      3u
#define BT360_IN_START           4u
#define BT360_IN_BACK            5u
#define BT360_IN_LTHUMB          6u
#define BT360_IN_RTHUMB          7u
#define BT360_IN_LB              8u
#define BT360_IN_RB              9u
#define BT360_IN_A               10u
#define BT360_IN_B               11u
#define BT360_IN_X               12u
#define BT360_IN_Y               13u
#define BT360_IN_LT              14u
#define BT360_IN_RT              15u
#define BT360_IN_GUIDE           16u
#define BT360_IN_NONE            0xFFu

/* Remap flags */
#define BT360_REMAP_FLAG_SWAP_STICKS 0x01u
#define BT360_REMAP_FLAG_INVERT_LX   0x02u
#define BT360_REMAP_FLAG_INVERT_LY   0x04u
#define BT360_REMAP_FLAG_INVERT_RX   0x08u
#define BT360_REMAP_FLAG_INVERT_RY   0x10u
#define BT360_REMAP_FLAG_NO_RUMBLE   0x20u

/* Quick presets */
#define BT360_PRESET_STANDARD        0u
#define BT360_PRESET_SWITCH_ABXY     1u
#define BT360_PRESET_SWAP_SHOULDERS  2u

/* A2DP audio connection state */
#define BT360_AUDIO_STATE_IDLE       0u
#define BT360_AUDIO_STATE_CONNECTING 1u
#define BT360_AUDIO_STATE_CONNECTED  2u
#define BT360_AUDIO_STATE_STREAMING  3u

/* Audio output routing mode (Bluetooth A2DP + USB Audio UAC 1.0 coexistence) */
#define BT360_AUDIO_OUT_AUTO         0u
#define BT360_AUDIO_OUT_BT           1u
#define BT360_AUDIO_OUT_USB          2u
#define BT360_AUDIO_OUT_OFF          3u

#pragma pack(push, 1)
typedef struct _BT360_IPC_STATUS {
    uint32_t abiVersion;       /* BT360_IPC_ABI_VERSION */
    uint32_t structSize;       /* sizeof(BT360_IPC_STATUS) */
    uint8_t  dongleReady;      /* 1 if USB BT dongle attached & open */
    uint8_t  btStackWorking;   /* 1 if BTstack HCI_STATE_WORKING */
    uint8_t  scanning;         /* 1 if Classic+BLE scan is active */
    uint8_t  scanRemainingSec; /* Seconds left in current scan */
    uint8_t  connectedPads;    /* Active virtual XInput controllers (0..4) */
    uint8_t  pairedCount;      /* Persistent TLV entries in /Hdd1/bt360_keys.bin */
    uint8_t  a2dpVolume;       /* Digital PCM volume 0..100 */
    uint8_t  a2dpState;        /* BT360_AUDIO_STATE_* */
    uint16_t dongleVid;
    uint16_t donglePid;
    uint16_t dongleRev;
    uint8_t  localBdAddr[6];   /* Standard MSB-first MAC */
} BT360_IPC_STATUS;

typedef struct _BT360_IPC_DEVICE {
    uint8_t  bdAddr[6];
    uint8_t  addrType;         /* BT360_ADDR_* */
    uint8_t  padType;          /* BT360_PAD_TYPE (or 0xFE for Audio) */
    int8_t   rssi;
    uint8_t  isConnected;
    uint8_t  isPaired;
    uint8_t  userIndex;        /* XInput player 0..3, or 0xFF if not bound */
    char     name[BT360_IPC_NAME_LEN];
    uint8_t  deviceClass;      /* BT360_DEV_CLASS_GAMEPAD / BT360_DEV_CLASS_AUDIO */
    uint8_t  reserved[3];
} BT360_IPC_DEVICE;

typedef struct _BT360_IPC_PORT_INFO {
    uint8_t  active;           /* 1 if virtual pad bound to this port */
    uint8_t  isUsb;            /* 1 if wired USB HID, 0 if Bluetooth */
    uint8_t  padType;          /* BT360_PAD_TYPE */
    uint8_t  userIndex;        /* XInput player 0..3 */
    uint8_t  deviceId[6];      /* BD_ADDR (BT) or {0xFE,0xED,vidHi,vidLo,pidHi,pidLo} (USB) */
    uint8_t  hasCustomRemap;   /* 1 if non-default remap profile exists */
    uint8_t  reserved;
    char     name[BT360_IPC_NAME_LEN];
} BT360_IPC_PORT_INFO;

typedef struct _BT360_REMAP_PROFILE {
    uint8_t  inUse;
    uint8_t  isUsb;
    uint8_t  deviceId[6];      /* Key: BD_ADDR or {0xFE,0xED,vidHi,vidLo,pidHi,pidLo} */
    uint8_t  btnMap[BT360_REMAP_INPUT_COUNT]; /* btnMap[physInput] = outInput (0..16, or 0xFF=none) */
    uint8_t  deadzonePct;      /* 0..30 (%) */
    uint8_t  flags;            /* BT360_REMAP_FLAG_* */
    uint8_t  reserved[1];
} BT360_REMAP_PROFILE;

typedef struct _BT360_IPC_AUDIO_STATUS {
    uint8_t  state;            /* BT360_AUDIO_STATE_* */
    uint8_t  volume;           /* 0..100 */
    uint8_t  muted;            /* 0 or 1 */
    uint8_t  captureEnabled;   /* 0 or 1 (user toggle) */
    uint8_t  captureActive;    /* 1 if kernel MEC hook registered and capturing */
    uint8_t  testToneActive;   /* 1 if 440 Hz test tone playing */
    uint8_t  bitpool;          /* Current negotiated SBC bitpool (32..38) */
    uint8_t  reserved;
    uint8_t  bdAddr[6];
    uint16_t sampleRate;       /* e.g. 48000 or 44100 */
    uint32_t framesSent;       /* SBC media packets sent */
    uint32_t mecCallbacks;     /* Kernel MEC frames captured */
    char     deviceName[BT360_IPC_NAME_LEN];
} BT360_IPC_AUDIO_STATUS;

typedef struct _BT360_IPC_USB_AUDIO_STATUS {
    uint8_t  attached;         /* 1 if UAC 1.0 USB headset/speaker attached */
    uint8_t  streaming;        /* 1 if actively streaming 48 kHz stereo PCM */
    uint8_t  outputMode;       /* BT360_AUDIO_OUT_* (0=Auto, 1=BT, 2=USB, 3=Off) */
    uint8_t  reserved;
    uint16_t vid;
    uint16_t pid;
    uint16_t sampleRate;       /* 48000 */
    uint16_t reserved2;
    uint32_t packetsSent;      /* 1 ms Isoch OUT packets sent */
    char     deviceName[BT360_IPC_NAME_LEN];
} BT360_IPC_USB_AUDIO_STATUS;
#pragma pack(pop)

/* Exported ordinal numbers (match src/bt360.def) */
#define BT360_ORD_GET_STATUS          1u
#define BT360_ORD_START_SCAN          2u
#define BT360_ORD_STOP_SCAN           3u
#define BT360_ORD_GET_DISCOVERED      4u
#define BT360_ORD_GET_PAIRED          5u
#define BT360_ORD_CONNECT_DEVICE      6u
#define BT360_ORD_DISCONNECT_DEVICE   7u
#define BT360_ORD_FORGET_DEVICE       8u
#define BT360_ORD_GET_VOLUME          9u
#define BT360_ORD_SET_VOLUME          10u
#define BT360_ORD_GET_ACTIVE_PORTS    11u
#define BT360_ORD_TEST_RUMBLE         12u
#define BT360_ORD_GET_REMAP_PROFILE   13u
#define BT360_ORD_SET_REMAP_PROFILE   14u
#define BT360_ORD_RESET_REMAP_PROFILE 15u
#define BT360_ORD_APPLY_REMAP_PRESET  16u
#define BT360_ORD_SET_REMAP_BYPASS    17u
#define BT360_ORD_GET_RAW_PORT_STATE  18u
#define BT360_ORD_GET_AUDIO_STATUS    19u
#define BT360_ORD_CONNECT_AUDIO       20u
#define BT360_ORD_DISCONNECT_AUDIO    21u
#define BT360_ORD_SET_MUTE            22u
#define BT360_ORD_SET_AUDIO_CAPTURE   23u
#define BT360_ORD_PLAY_TEST_TONE      24u
#define BT360_ORD_GET_USB_AUDIO_STATUS 25u
#define BT360_ORD_SET_AUDIO_OUT_MODE  26u

#ifdef __cplusplus
extern "C" {
#endif

BOOL  Bt360Ipc_GetStatus(BT360_IPC_STATUS* outStatus);
BOOL  Bt360Ipc_StartScan(DWORD durationSec);
BOOL  Bt360Ipc_StopScan(VOID);
BOOL  Bt360Ipc_GetDiscoveredDevices(BT360_IPC_DEVICE* outList, DWORD maxCount, DWORD* outCount);
BOOL  Bt360Ipc_GetPairedDevices(BT360_IPC_DEVICE* outList, DWORD maxCount, DWORD* outCount);
BOOL  Bt360Ipc_ConnectDevice(const BYTE bdAddr[6], BYTE addrType);
BOOL  Bt360Ipc_DisconnectDevice(const BYTE bdAddr[6]);
BOOL  Bt360Ipc_ForgetDevice(const BYTE bdAddr[6]);
DWORD Bt360Ipc_GetVolume(VOID);
BOOL  Bt360Ipc_SetVolume(DWORD volume0to100);

BOOL  Bt360Ipc_GetActivePorts(BT360_IPC_PORT_INFO outPorts[4]);
BOOL  Bt360Ipc_TestRumble(DWORD userIndex, BYTE leftMotor, BYTE rightMotor, DWORD durationMs);
BOOL  Bt360Ipc_GetRemapProfile(const BYTE deviceId[6], BT360_REMAP_PROFILE* outProfile);
BOOL  Bt360Ipc_SetRemapProfile(const BT360_REMAP_PROFILE* profile);
BOOL  Bt360Ipc_ResetRemapProfile(const BYTE deviceId[6]);
BOOL  Bt360Ipc_ApplyRemapPreset(const BYTE deviceId[6], BYTE isUsb, DWORD presetId);
BOOL  Bt360Ipc_SetRemapBypass(BOOL enable);
BOOL  Bt360Ipc_GetRawPortState(DWORD userIndex, XINPUT_GAMEPAD* outRaw, XINPUT_GAMEPAD* outMapped);

BOOL  Bt360Ipc_GetAudioStatus(BT360_IPC_AUDIO_STATUS* outStatus);
BOOL  Bt360Ipc_ConnectAudio(const BYTE bdAddr[6]);
BOOL  Bt360Ipc_DisconnectAudio(VOID);
BOOL  Bt360Ipc_SetMute(BOOL mute);
BOOL  Bt360Ipc_SetAudioCapture(BOOL enable);
BOOL  Bt360Ipc_PlayTestTone(VOID);
BOOL  Bt360Ipc_GetUsbAudioStatus(BT360_IPC_USB_AUDIO_STATUS* outStatus);
BOOL  Bt360Ipc_SetAudioOutputMode(DWORD mode);

#ifdef __cplusplus
}
#endif

#endif /* BT360_IPC_H */
