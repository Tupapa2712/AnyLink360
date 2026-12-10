#pragma once

#include "bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Idiomas: 0 EN (por defecto), 1 ES, 2 PT, 3 FR, 4 RU.
// Afecta a notificaciones de consola y al overlay. El Manager mantiene su
// propia tabla equivalente para que el idioma elegido sea coherente.
// ---------------------------------------------------------------------------

enum Lang {
    LANG_EN = 0,
    LANG_ES = 1,
    LANG_PT = 2,
    LANG_FR = 3,
    LANG_RU = 4,
    LANG_COUNT = 5
};

enum LangText {
    LT_LOADED = 0,
    LT_SAFE_MODE,
    LT_NO_STORAGE,
    LT_BT_DISCONNECTED,
    LT_BT_ERROR,
    LT_USB_AUDIO_ON,
    LT_USB_AUDIO_OFF,
    LT_CONFLICT,
    LT_ROUTE_AUTO,
    LT_ROUTE_BT,
    LT_ROUTE_USB,
    LT_ROUTE_OFF,
    LT_OVL_TITLE,
    LT_OVL_AUDIO,
    LT_OVL_CONTROLS,
    LT_OVL_CLOSE,
    LT_OVL_VIBRATE,
    LT_OVL_BACK,
    LT_OVL_OK,
    LT_OVL_ROUTE,
    LT_OVL_CHANGE_ROUTE,
    LT_OVL_ROUTE_CHANGED,
    LT_OVL_VIB_SENT,
    LT_OVL_NO_VIB,
    LT_OVL_NO_HID,
    LT_OVL_BATTERY,
    LT_OVL_BATTERY_NONE,
    LT_OVL_VIRTUAL,
    LT_OVL_VIRTUAL_OFF,
    LT_OVL_USB_AUDIO,
    LT_OVL_NOT_CONNECTED,
    LT_OVL_CHANGED_SAVED,
    LT_HID_CONNECTED,
    LT_HID_DISCONNECTED,
    LT_HID_FAILED,
    LT_HID_SLOT_LIMIT,
    LT_BT_SCAN_START,
    LT_BT_CONNECTED,
    LT_BT_DEVICE_DISCONNECTED,
    LT_BT_TEST_TONE,
    LT_BT_HEADSET_FIRST,
    LT_BT_CONNECTING,
    LT_BT_ADAPTER_NOT_READY,
    LT_BT_DRIVER_NOT_READY,
    LT_BT_MAC_INVALID,
    LT_BT_CONNECT_FAILED,
    LT_BT_FORGOTTEN,
    LT_BT_DISCONNECT_DEVICE,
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
    LT_BT_USB_ADAPTER,
    LT_BT_FIRMWARE_MISSING,
    LT_BT_ADAPTER_DETECTED,
    LT_BT_ADAPTER_LOST,
    LT_COUNT
};

void Lang_Set(u8 lang);
u8   Lang_Get();
const wchar_t* LT(LangText id);
const char* Lang_Code(u8 lang);   // "EN", "ES", ...
