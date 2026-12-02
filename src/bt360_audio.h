#ifndef BT360_AUDIO_H
#define BT360_AUDIO_H

#include "bt360_ipc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize A2DP Source + SDP record + SBC encoder + resolve kernel MEC exports (PASSIVE_LEVEL) */
VOID BtAudio_Init(VOID);

/* Called once BTstack reaches HCI_STATE_WORKING */
VOID BtAudio_OnBtStackReady(VOID);

/* Periodic 2 ms tick on Core 2 passive worker thread (drives SBC pacing & MEC enable/disable) */
VOID BtAudio_TickPassive(VOID);

/* Connect/disconnect A2DP audio sink (called from BTstack worker thread!) */
BOOL BtAudio_Connect(const uint8_t bdAddr[6], const char* optionalName);
BOOL BtAudio_Disconnect(VOID);

/* Volume (0..100), Mute, System MEC capture toggle, and 440 Hz 2s test tone */
DWORD BtAudio_GetVolume(VOID);
BOOL  BtAudio_SetVolume(DWORD volume0to100);
BOOL  BtAudio_SetMute(BOOL mute);
BOOL  BtAudio_SetCaptureEnabled(BOOL enable);
BOOL  BtAudio_PlayTestTone(VOID);

/* Snapshot current A2DP audio status for IPC */
VOID  BtAudio_GetStatus(BT360_IPC_AUDIO_STATUS* outStatus);
uint8_t BtAudio_GetState(VOID);

#ifdef __cplusplus
}
#endif

#endif /* BT360_AUDIO_H */
