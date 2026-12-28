// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

struct HidPadState;

// Lifecycle hooks called from AnyLink 360 main loop
void AmpJack_Initialize(bool safeMode);
void AmpJack_StartHooksAndThreads();
void AmpJack_TickPassive();
void AmpJack_Shutdown();
void AmpJack_LogTitleTransition(unsigned int oldTitleId, unsigned int newTitleId);
void AmpJack_SetCloudCompatibility(bool enabled);

// USBD routing (called on USBD DPC at DISPATCH_LEVEL from usb_bt_driver.cpp)
bool AmpJack_MatchDevice(const unsigned char* ifDesc, const unsigned char* devDesc);
int  AmpJack_ConsumePendingMatch(u16 vid, u16 pid); // 0 = none, 1 = wired GIP, 2 = wireless MT76
void AmpJack_AddDevice(void* deviceNode, int matchKind);
bool AmpJack_IsDevice(void* deviceNode);
void AmpJack_RemoveDevice(void* deviceNode);

/* Contrato estable entre el puente AnyLink y el modulo MT76 (g_xa.state). */
enum xa_link_state {
	XA_LINK_NONE = 0,
	XA_LINK_DETECTED = 1,
	XA_LINK_FW_MISSING = 2,
	XA_LINK_FW_ERROR = 3,
	XA_LINK_READY = 4
};

struct AmpJackWirelessStatus {
	int          initialized;
	unsigned int state;          // enum xa_link_state
	unsigned int xaState;        // estado interno del driver MT76
	int          attached;
	unsigned short vendorId;
	unsigned short productId;
	unsigned int firmwareSize;
	int          lastError;
	unsigned int clients;
	unsigned char mac[6];
	char         firmwareFile[32];
};

bool AmpJack_GetWirelessStatus(AmpJackWirelessStatus& out);

// Virtual XInput slot interface (slots 0..3)
bool AmpJack_IsSlotReady(int slot);
bool AmpJack_GetSlotPadState(int slot, HidPadState& out);
// Guitarra GIP (Riffmaster / RB4): subtipo XInput de esta ranura; 0 = no es guitarra.
unsigned char AmpJack_GetSlotGuitarSubtype(int slot, bool globalGuitar);
void AmpJack_SetTitle(unsigned int titleId);
void AmpJack_SetSlotRumble(int slot, u8 left, u8 right);
bool AmpJack_ConsumeSlotGuide(int slot);
void AmpJack_OnPadUnbinding(int slot);

// Game audio MEC tap interface (called from audio_capture.cpp MecAudioCallback)
bool AmpJack_NeedsMecAudio();
void AmpJack_OnMecFrame6ch(const unsigned int* planar6chBeF32);

#ifdef __cplusplus
extern "C" {
#endif
int AmpJack_IsIsochActive(void);
#ifdef __cplusplus
}
#endif
