// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../bt_chipset_db.h"

#ifdef _XBOX
#include <xtl.h>
#include <PPCIntrinsics.h>
#define USB_COMBO_FENCE() __sync()
#else
#include <windows.h>
#define USB_COMBO_FENCE() MemoryBarrier()
#endif

// ---------------------------------------------------------------------------
// Adaptadores dobles: el reset del puerto y el SET_CONFIGURATION afectan a los
// dos lados, y solo los pide el Bluetooth. Antes avisa aqui; el Wi-Fi cierra sus
// endpoints, espera y vuelve a abrirlos cuando el Bluetooth esta listo o vence el
// plazo. Un solo adaptador doble a la vez (key = VID << 16 | PID).
//
// Los dos escriben lo suyo, ponen la barrera y miran lo del otro: al menos uno ve
// al otro, asi que nunca se reinicia con el Wi-Fi abriendose a la vez.
// ---------------------------------------------------------------------------
static const u32 USB_COMBO_HOLD_MS = 30000u;
static const u32 USB_COMBO_CLOSE_MS = 5000u;    // lo que el Bluetooth espera al Wi-Fi

struct UsbComboHold {
    volatile LONG holdKey;      // 0: nadie espera
    volatile LONG untilMs;
    volatile LONG wifiKey;      // adaptador con los endpoints del Wi-Fi abiertos
};

inline LONG UsbCombo_Key(u16 vid, u16 pid) {
    return static_cast<LONG>((static_cast<u32>(vid) << 16) | pid);
}

// --- Bluetooth ---------------------------------------------------------------
inline bool UsbComboHold_WifiOpen(const UsbComboHold& h, LONG key) { return key != 0 && h.wifiKey == key; }

// true: el Wi-Fi esta abierto y hay que esperar a que cierre.
inline bool UsbComboHold_Begin(UsbComboHold& h, LONG key, u32 nowMs) {
    InterlockedExchange(&h.untilMs, static_cast<LONG>(nowMs + USB_COMBO_HOLD_MS));
    USB_COMBO_FENCE();
    InterlockedExchange(&h.holdKey, key);
    USB_COMBO_FENCE();
    return UsbComboHold_WifiOpen(h, key);
}

inline void UsbComboHold_End(UsbComboHold& h) { InterlockedExchange(&h.holdKey, 0); }

// --- Wi-Fi -------------------------------------------------------------------
inline bool UsbComboHold_Active(const UsbComboHold& h, LONG key, u32 nowMs) {
    if (key == 0 || h.holdKey != key) return false;
    USB_COMBO_FENCE();
    return static_cast<LONG>(static_cast<u32>(h.untilMs) - nowMs) > 0;
}

inline void UsbComboHold_WifiClosed(UsbComboHold& h) {
    USB_COMBO_FENCE();
    InterlockedExchange(&h.wifiKey, 0);
}

// false: hay que esperar; no se ha abierto nada.
inline bool UsbComboHold_WifiMayOpen(UsbComboHold& h, LONG key, u32 nowMs) {
    InterlockedExchange(&h.wifiKey, key);
    USB_COMBO_FENCE();
    if (!UsbComboHold_Active(h, key, nowMs)) return true;
    UsbComboHold_WifiClosed(h);
    return false;
}

extern UsbComboHold g_usbComboHold;     // usb_combo_owner.cpp
