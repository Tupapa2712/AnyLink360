// SPDX-License-Identifier: GPL-3.0-or-later
// Extra X12b: reset de un adaptador doble con los dos lados en marcha. Dos hilos
// con las funciones reales de usb_combo_hold.h; "reset" con el Wi-Fi abierto es el
// fallo que se busca.
#include <stdio.h>
#include <windows.h>

#include "../../src/wifi/usb_combo_hold.h"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}

static UsbComboHold g_h;
static const LONG kKey = UsbCombo_Key(0x0E8D, 0x7961);

static void TestSteps() {
    UsbComboHold h = { 0, 0, 0 };
    const LONG other = UsbCombo_Key(0x0BDA, 0xC820);
    ck(!UsbComboHold_Begin(h, kKey, 1000), "sin Wi-Fi abierto el Bluetooth no espera");
    ck(!UsbComboHold_WifiMayOpen(h, kKey, 1000) && !UsbComboHold_WifiOpen(h, kKey), "durante el reset el Wi-Fi no abre");
    ck(UsbComboHold_WifiMayOpen(h, other, 1000), "otro adaptador no se ve afectado");
    UsbComboHold_WifiClosed(h);
    UsbComboHold_End(h);
    ck(UsbComboHold_WifiMayOpen(h, kKey, 1001) && !UsbComboHold_Active(h, kKey, 1001), "Bluetooth listo: el Wi-Fi abre");
    ck(UsbComboHold_Begin(h, kKey, 2000) && UsbComboHold_Active(h, kKey, 2000), "Wi-Fi abierto: hay que esperarlo");
    UsbComboHold_WifiClosed(h);
    ck(!UsbComboHold_WifiOpen(h, kKey), "cerrado: adelante con el reset");
    ck(!UsbComboHold_WifiMayOpen(h, kKey, 2000 + USB_COMBO_HOLD_MS - 1) &&
       UsbComboHold_WifiMayOpen(h, kKey, 2000 + USB_COMBO_HOLD_MS), "si el Bluetooth no vuelve, vence el plazo");
    UsbComboHold_WifiClosed(h);
    UsbComboHold_Begin(h, kKey, 0xFFFFFF00u);
    ck(UsbComboHold_Active(h, kKey, 0xFFFFFFF0u) && UsbComboHold_Active(h, kKey, 100u) &&
       !UsbComboHold_Active(h, kKey, 0xFFFFFF00u + USB_COMBO_HOLD_MS), "vuelta del reloj de 32 bits");
    ck(!UsbComboHold_Active(h, 0, 100u), "un adaptador solo Wi-Fi nunca espera");
}

static volatile LONG g_open = 0, g_bad = 0, g_stop = 0, g_sessions = 0, g_resets = 0;

static DWORD WINAPI WifiSide(LPVOID) {
    while (!g_stop) {
        if (!UsbComboHold_WifiMayOpen(g_h, kKey, GetTickCount())) { SwitchToThread(); continue; }
        InterlockedExchange(&g_open, 1);
        InterlockedIncrement(&g_sessions);
        for (int i = 0; i < 50 && !UsbComboHold_Active(g_h, kKey, GetTickCount()); ++i) YieldProcessor();
        InterlockedExchange(&g_open, 0);
        UsbComboHold_WifiClosed(g_h);
    }
    return 0;
}

static void TestRace() {
    HANDLE t = CreateThread(NULL, 0, WifiSide, NULL, 0, NULL);
    const DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 2000u) {
        const DWORD w0 = GetTickCount();
        if (UsbComboHold_Begin(g_h, kKey, w0)) {
            while (UsbComboHold_WifiOpen(g_h, kKey) && GetTickCount() - w0 < USB_COMBO_CLOSE_MS) SwitchToThread();
        }
        for (int i = 0; i < 20; ++i) if (g_open) InterlockedIncrement(&g_bad);      // aqui va el reset
        InterlockedIncrement(&g_resets);
        UsbComboHold_End(g_h);
        for (int i = 0; i < 200; ++i) YieldProcessor();
    }
    g_stop = 1;
    ck(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0, "el Wi-Fi no se queda esperando");
    CloseHandle(t);
    ck(g_bad == 0 && g_resets > 100 && g_sessions > 100, "ningun reset con el Wi-Fi abierto");
    printf("  %ld resets, %ld sesiones Wi-Fi\n", g_resets, g_sessions);
}

int main() {
    TestSteps();
    TestRace();
    printf("Adaptadores dobles: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
