// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Hilo del Wi-Fi: mueve la fuente de red activa (un driver con WifiCore, desde
// W5, o la red simulada) y el puente con la consola. Quien llama a quien, en
// docs/wifi/ARQUITECTURA.md, "Hilo del Wi-Fi".

#include "net_prefer.h"
#include "wifi_core.h"

struct WifiThreadConfig {
    bool enabled;           // wifi o tether; false en modo seguro y en modo cloud
    bool wifi;              // wifi=1
    bool tether;            // usb_tether=1
    bool loopback;          // diag_net_loopback=1
    NetPreference prefer;   // net_prefer
};

// Una fuente de red. Todas las funciones se llaman desde el hilo del Wi-Fi.
struct WifiNetSource {
    const char* name;
    void* ctx;
    u8 mac[6];
    void (*start)(void* ctx, u32 nowMs);                            // puede ser NULL
    void (*tick)(void* ctx, u32 nowMs);                             // cada vuelta, 10 ms como mucho
    bool (*send)(void* ctx, const u8* eth, u32 len, u32 nowMs);     // trama de la consola
    void (*stop)(void* ctx);                                        // puede ser NULL
    bool yields;            // deja el sitio a otra que no lo haga: el movil por USB ante un Wi-Fi
};

// Si una fuente nueva puede ocupar el sitio de la actual.
inline bool WifiSource_MayReplace(bool taken, bool takenYields, bool newYields) {
    return !taken || (takenYields && !newYields);
}

// Antes de arrancar USB Ethernet: reserva o no los puntos de red compartidos.
void WifiThread_Configure(const WifiThreadConfig* cfg);
void WifiThread_TickPassive();              // bucle principal, cada 100 ms: crea el hilo si hace falta
void WifiThread_Shutdown();

// true: wifi=1, sin red simulada; un driver puede reclamar su adaptador.
bool WifiThread_WantsDriver();
bool WifiThread_WantsTether();              // lo mismo con usb_tether=1

// Desde cualquier hilo en PASSIVE_LEVEL (al conectar o quitar un adaptador).
// Una sola fuente a la vez; `source` debe seguir valida hasta que vuelva Detach.
bool WifiThread_Attach(const WifiNetSource* source);
bool WifiThread_IsAttached(const WifiNetSource* source);    // false tambien si otra la aparto
void WifiThread_Detach(const WifiNetSource* source);
bool WifiThread_Unavailable();              // el puente no se puede abrir en este arranque
// Desde cualquier contexto: hay trabajo para tick (callback USB terminado).
void WifiThread_RetrySoon();                 // la politica del USB dijo que no: volver en 2 ms
void WifiThread_Wake();

// --- Fuente hecha con WifiCore. El driver rellena WifiCoreHost::ctx, random y
// log; esto pone state y rx_eth, que no usan ctx. En `send` de la fuente: WifiCore_SendEthernet.
void WifiThread_FillCoreHost(WifiCoreHost* host);
