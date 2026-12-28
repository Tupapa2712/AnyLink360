// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Dominio regulatorio: que canales, con que potencia y si se puede transmitir
// sin haber oido antes un punto de acceso. Datos: wifi_regdb.h (wireless-regdb).
// Sin 6 GHz, sin canal 14 y, en 2.4 GHz, solo 20 MHz (el Bluetooth de los mandos
// comparte la banda).

#include "wifi_hal.h"

struct WifiRegEntry;

enum WifiCountrySource {
    WIFI_COUNTRY_WORLD = 0,     // ninguno conocido: dominio mundial
    WIFI_COUNTRY_CONFIG,        // wifi_country
    WIFI_COUNTRY_CONSOLE        // region de la consola
};

struct WifiRegDomain {
    char cc[3];                 // "00": mundial
    u8 source;                  // WifiCountrySource
    const WifiRegEntry* entry;
};

static const int WIFI_MAX_CHANNELS = 38;

// configured: dos letras, o vacio para usar el de la consola. consoleCountry:
// numero de pais de la consola (XONLINE_COUNTRY_*), 0 si no se sabe.
void WifiReg_Resolve(WifiRegDomain* out, const char* configured, u32 consoleCountry);

bool WifiReg_IsValidChannel(u8 band, u8 channel);
// Definicion de 20 MHz del canal en ese pais; false si no esta permitido.
bool WifiReg_Channel(const WifiRegDomain* reg, u8 band, u8 channel, WifiChanDef* out);
// Orden de escaneo: 1, 6 y 11, resto de 2.4 GHz, 5 GHz activos y luego pasivos.
int WifiReg_ScanList(const WifiRegDomain* reg, u32 halCaps, WifiChanDef* out, int cap);
// Mayor ancho permitido (hasta wantedMhz) que contiene ese canal primario.
void WifiReg_ApplyWidth(const WifiRegDomain* reg, WifiChanDef* chan, u8 wantedMhz);
