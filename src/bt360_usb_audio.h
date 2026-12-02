#ifndef BT360_USB_AUDIO_H
#define BT360_USB_AUDIO_H

#include "bt360_ipc.h"
#include "krnl_usbd.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * BT360 Universal USB Audio Class 1.0 (UAC1) Driver (100% original, static, 0 CRT in DISPATCH_LEVEL!)
 * - Architectural inspiration: TimeoutTim/usb-audio-x360 (credits in README & Release)
 * - Parses full USB Configuration Descriptor via EP0: AudioControl Feature Units (Out + Mic),
 *   AudioStreaming Alt-Settings (16/24-bit, 48/44.1 kHz, 1/2ch), and CS_ENDPOINT Freq Control.
 * - Unmutes & sets hardware volume on Output Feature Unit (critical for Haylou S40 & USB headsets).
 * - Streams PCM via UsbdQueueIsochTransfer (ord 895) with strict Phase 1 OHCI inFlight==0 teardown.
 */
VOID BtUsbAudio_Init(VOID);
VOID BtUsbAudio_RememberAudioVidPid(USHORT vid, USHORT pid);
BOOL BtUsbAudio_IsKnownAudioDevice(USHORT vid, USHORT pid);
BOOL BtUsbAudio_MatchDevice(USHORT vid, USHORT pid, BYTE ifClass, BYTE ifSub, BYTE ifProto);
BOOL BtUsbAudio_AddDevice(PVOID device, USHORT vid, USHORT pid, BYTE ifNum);
BOOL BtUsbAudio_RemoveDevice(PVOID device);
VOID BtUsbAudio_TickPassive(VOID);

/* Shared Kernel MEC 48 kHz 16-bit stereo PCM feed (called from bt360_audio.c) */
BOOL BtUsbAudio_ShouldStream(VOID);
VOID BtUsbAudio_PushPcm48k(const int16_t* stereoPcm, ULONG numStereoFrames);

/* Output routing mode (0=Auto, 1=BT, 2=USB, 3=Off), Master Vol/Mute, and USB Mic Vol/Mute */
uint8_t BtUsbAudio_GetOutputMode(VOID);
BOOL    BtUsbAudio_SetOutputMode(DWORD mode);
VOID    BtUsbAudio_SyncMasterVolume(DWORD volPct, BOOL muted);
BOOL    BtUsbAudio_HasMic(VOID);
DWORD   BtUsbAudio_GetMicVolume(VOID);
BOOL    BtUsbAudio_GetMicMuted(VOID);
BOOL    BtUsbAudio_SetMicVolume(DWORD volPct);
BOOL    BtUsbAudio_SetMicMute(BOOL muted);

BOOL    BtUsbAudio_IsAttached(VOID);
VOID    BtUsbAudio_GetStatus(BT360_IPC_USB_AUDIO_STATUS* outStatus);

#ifdef __cplusplus
}
#endif

#endif /* BT360_USB_AUDIO_H */
