#ifndef BT360_USB_AUDIO_H
#define BT360_USB_AUDIO_H

#include "bt360_ipc.h"
#include "krnl_usbd.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * BT360 USB Audio Class 1.0 (UAC1) Output Driver (100% static, 0 CRT in DISPATCH_LEVEL!)
 * - Supports USB headphones & speakers (Interface Class 0x01, SubClass 0x02 AudioStreaming OUT)
 * - Streams 48 kHz 16-bit stereo PCM (192 bytes/ms) via UsbdQueueIsochTransfer (ord 895)
 * - Strict Phase 1 OHCI serialized teardown (cancel -> wait inFlight == 0 -> close -> RemoveDeviceComplete)
 */
VOID BtUsbAudio_Init(VOID);
BOOL BtUsbAudio_MatchDevice(USHORT vid, USHORT pid, BYTE ifClass, BYTE ifSub, BYTE ifProto);
BOOL BtUsbAudio_AddDevice(PVOID device, USHORT vid, USHORT pid, BYTE ifNum);
BOOL BtUsbAudio_RemoveDevice(PVOID device);
VOID BtUsbAudio_TickPassive(VOID);

/* Shared Kernel MEC 48 kHz 16-bit stereo PCM feed (called from bt360_audio.c) */
BOOL BtUsbAudio_ShouldStream(VOID);
VOID BtUsbAudio_PushPcm48k(const int16_t* stereoPcm, ULONG numStereoFrames);

/* Output routing mode (0=Auto, 1=BT, 2=USB, 3=Off) & IPC status */
uint8_t BtUsbAudio_GetOutputMode(VOID);
BOOL    BtUsbAudio_SetOutputMode(DWORD mode);
BOOL    BtUsbAudio_IsAttached(VOID);
VOID    BtUsbAudio_GetStatus(BT360_IPC_USB_AUDIO_STATUS* outStatus);

#ifdef __cplusplus
}
#endif

#endif /* BT360_USB_AUDIO_H */
