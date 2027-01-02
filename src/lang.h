// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Idiomas: 0 EN (por defecto), 1 ES, 2 PT, 3 FR, 4 RU, 5 PL, 6 DE, 7 ZH (chino simplificado),
// 8 DA (danish / dansk).
// Un solo ajuste para avisos, panel de la Guia, HUD de AmpJack y Manager: la
// clave language= de config.ini (lang_setting.h). Mismo orden que ManagerLang.
// ---------------------------------------------------------------------------

enum Lang {
    LANG_EN = 0,
    LANG_ES = 1,
    LANG_PT = 2,
    LANG_FR = 3,
    LANG_RU = 4,
    LANG_PL = 5,
    LANG_DE = 6,
    LANG_ZH = 7,
    LANG_DA = 8,
    LANG_COUNT = 9
};

enum LangText {
    LT_LOADED = 0,
    LT_SAFE_MODE,
    LT_BT_ERROR,
    LT_USB_AUDIO_ON,
    LT_USB_AUDIO_OFF,
    LT_CONFLICT,
    LT_HID_CONNECTED,
    LT_HID_DISCONNECTED,
    LT_HID_FAILED,
    LT_HID_SLOT_LIMIT,
    LT_BT_DEVICE_DISCONNECTED,
    LT_BT_LIMIT,
    LT_BT_ACL_OK,
    LT_BT_ERROR_GENERIC,
    LT_BT_AUDIO_CLOSED,
    LT_BT_AUDIO_ACTIVE,
    LT_BT_HFP_FALLBACK,
    LT_BT_TIMEOUT,
    LT_ERR_PROTECTED,
    LT_BT_DISCONNECT_PADS,
    LT_FACTORY_RESTORED,
    LT_BT_ADAPTER_READY,
    LT_BT_SCAN_ERROR,
    LT_BT_SCAN_TIMEOUT,
    LT_BT_SCAN_DONE,
    LT_BT_FIRMWARE_MISSING,
    LT_BT_ADAPTER_DETECTED,
    LT_BT_ADAPTER_LOST,
    LT_SAFE_MODE_AUTO,
    LT_BT_RECONNECT_ADAPTER,
    LT_GP_SOUND,
    LT_GP_MIC,
    LT_GP_BT_UNAVAILABLE,
    LT_GP_NO_SAVED,
    LT_GP_DISCONNECT,
    LT_GP_CONNECT,
    LT_GP_CHANGE,
    LT_GP_DEVICE_FMT,
    LT_GP_CONNECTED,
    LT_GP_DISCONNECTED,
    LT_GP_TYPE_AUDIO,
    LT_GP_VOL_TITLE,
    LT_GP_VOL_UP,
    LT_GP_VOL_DOWN,
    LT_GP_MUTE,
    LT_GP_ON,
    LT_GP_MIC_FMT,
    LT_GP_MAIN_FMT,
    LT_GP_ST_CONNECTED,
    LT_GP_ST_READY,
    LT_GP_ST_NO_ADAPTER,
    LT_GP_DISCONNECT_PADS,
    LT_GP_AUDIO_MIC,
    LT_GP_OPEN_MANAGER,
    LT_GP_MGR_NOT_FOUND,
    LT_CLOUD_MODE,
    LT_HID_ERR_USB,
    LT_HID_ERR_DESC,
    LT_HID_ERR_NO_INPUT,
    LT_AJ_AUDIO,
    LT_AJ_XW_READY,
    LT_AJ_XW_NO_FW,
    LT_AJ_COPY_02FE,
    LT_AJ_COPY_02E6,
    LT_AJ_PAD_ON,
    LT_AJ_SLOTS_FULL,
    LT_AJ_MIC_OFF,
    LT_AJ_MIC_ON,
    LT_SAFE_BOOT,
    LT_SEC_MISSING,
    LT_PAD_AUTO_MAP,
    LT_PROFILE_ON,
    LT_UPDATE_UNDONE,
    LT_MEM_LOW_AUDIO,
    LT_MEM_LOW_WIFI,
    LT_MEM_LOW_ENET,
    LT_MEM_LOW_TETHER,
    LT_YIELD_GUIDE,
    LT_YIELD_PADS,
    // Panel de pestanas (guide_panel.cpp): se pinta con la fuente de hud_text.h, 36 letras de ancho.
    LT_PN_PANEL,
    LT_PN_OUTPUT,
    LT_PN_GAIN,
    LT_PN_LEVEL,
    LT_PN_INPUT,
    LT_PN_MORE,
    LT_PN_CONNECTING,
    LT_PN_CLOSING,
    LT_PN_FAILED,
    LT_PN_PRESS,
    LT_PN_PAIR,
    LT_PN_SEARCHING,
    LT_PN_AGAIN,
    LT_PN_REMOVE,
    LT_PN_ASK_OFF,
    LT_PN_ASK_DEL,
    LT_PN_YES,
    LT_PN_NO,
    LT_PN_OFF,
    LT_PN_EXIT,
    LT_PN_BACK,
    LT_PN_RECONNECT,
    LT_PN_NETWORK,
    LT_PN_SIGNAL,
    LT_PN_ADJUST,
    LT_PN_NONE,
    LT_PN_AUTO,
    LT_PN_RESTART,
    LT_PN_ALL,
    LT_PN_USB_AUDIO,
    LT_PN_USB_PADS,
    LT_PN_ASK_RST,
    LT_PN_WAIT,
    LT_PN_READY,
    LT_PN_SHARED,
    LT_PN_UNPLUG,
    LT_PN_NOT_CLOUD,
    LT_PN_NOT_UPDATE,
    LT_COUNT
};

// Solo a IRQL 0: la primera vez que se usa un idioma pide su bloque de textos (unos 8 KB).
// false: no habia memoria y siguen los textos anteriores.
bool Lang_Set(u8 lang);
u8   Lang_Get();
// Vale en cualquier hilo. El texto devuelto no se mueve ni se borra al cambiar de idioma.
const wchar_t* LT(LangText id);
// Al descargar: retira los bloques y los deja en out[LANG_COUNT] para devolverlos luego.
int  Lang_TakeMemory(void** out);
// Conversion de la tabla; aqui para probarla.
bool     Lang_Unpack(const unsigned char* in, unsigned bytes, char* out, unsigned rawBytes);
unsigned Lang_DecodeOne(const char** p, wchar_t* out);
unsigned Lang_Decode(const char* utf8, unsigned bytes, unsigned count, const wchar_t** index, wchar_t* out,
                     unsigned cap);
const char* Lang_Code(u8 lang);   // "EN", "ES", ...
