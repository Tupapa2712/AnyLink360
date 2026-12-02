#ifndef BT360_GUIDE_UI_H
#define BT360_GUIDE_UI_H

#include <xtl.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * BT360 Native Xbox Guide Audio & Microphone Control Panel:
 * - Uses official xam.xex!XamShowMessageBoxUI (ord 714) with non-blocking XOVERLAPPED polling.
 * - ZERO hooks on hud.xex / GuideMain.xur -> 100% safe inside games, Aurora & stealth servers.
 * - Controls Output Mode (Auto/BT/USB/Off), Output Volume & Mute (BT+USB), and USB Mic Volume & Mute.
 * - Translated in 4 languages (EN / ES / PT / FR) reading /Hdd1/bt360_lang.cfg.
 */
VOID BtGuideUi_Init(VOID);
VOID BtGuideUi_Open(VOID);
VOID BtGuideUi_TickPassive(VOID);

#ifdef __cplusplus
}
#endif

#endif /* BT360_GUIDE_UI_H */
