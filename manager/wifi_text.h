// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Parte de la pantalla Wi-Fi que no dibuja ni habla con la consola: nombres de
// red, comprobacion de la clave, paises y textos fijos. Probado en host.

#include "i18n.h"
#include "../src/anylink_ipc.h"
#include <stddef.h>
#include <wchar.h>

// Nombre de red para la pantalla: UTF-8 valido y sin caracteres de control; lo
// demas sale como '?'. out nunca queda mas largo que el original.
void WifiText_Ssid(const unsigned char* ssid, unsigned int len, char* out, size_t cap);
// Bytes escritos en out, sin cero final; -1 si no cabe, esta vacio o no es UTF-16.
int  WifiText_WideToUtf8(const wchar_t* in, unsigned char* out, int cap);
void WifiText_Utf8ToWide(const char* in, wchar_t* out, int cap);

// La clave escrita, a la peticion. security: WifiNetSecurity; una red que solo
// ofrece WPA3 acepta claves de menos de 8. false: no vale y no se copia nada.
bool WifiText_Password(const wchar_t* in, unsigned char security, AnyLinkWifiRequest* out);
void WifiText_Wipe(void* p, size_t n);

const char* WifiText_Security(unsigned char security);      // en el idioma activo
const char* WifiText_Band(unsigned char bands);             // "2.4G", "5G", "2.4/5G"
const char* WifiText_Bars(signed char rssi);                // "||||" a "|..."
const char* WifiText_Driver(unsigned char driver);          // WifiDriverId
// Aviso para una red con la que este adaptador no puede. block: WifiSecurity.
ManagerText WifiText_Blocked(unsigned char block);

// Internet del movil por USB: que decir con el ajuste y el estado del plugin (TetherUiState).
ManagerText WifiText_Tether(bool on, unsigned int state);

// Eleccion siguiente de driver: 0 es automatico; se saltan los que ya fallaron.
unsigned char WifiText_NextDriver(unsigned char mask, unsigned char failed, unsigned char now, int step);

// Paises con reglas propias en el plugin; el 0 es automatico ("").
int WifiText_CountryCount();
void WifiText_CountryAt(int i, char cc[3]);
int WifiText_CountryFind(const char* cc);
