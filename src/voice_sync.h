// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Sincronizacion minima entre la instalacion de hooks de voz de AmpJack
// (voice_360.c, hilo driver de AmpJack) y el sondeo/reset en frio del driver
// USB Bluetooth (usb_bt_driver.cpp, hilo worker). Sin dependencias C++ para
// poder incluirse desde voz/voice_360.c.
#ifdef __cplusplus
extern "C" {
#endif

void         AmpJack_NotifyVoiceHooksBegin(void);
void         AmpJack_NotifyVoiceHooksEnd(void);
int          AmpJack_IsVoiceHooksBusy(void);
unsigned int AmpJack_GetVoiceHooksDoneAtMs(void);

#ifdef __cplusplus
}
#endif
