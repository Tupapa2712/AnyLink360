// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// wifi.ini, junto a config.ini: redes guardadas (W5) y driver de cada adaptador
// (W8). Va aparte para que la clave no pase nunca por config.ini, que se copia y
// se comparte. Se puede escribir a mano; el unico programa que lo escribe es el
// plugin (wifi_store).
//
//   adapter=0E8D:7961 driver=mt7921 mode=auto connect_ms=900 dhcp_ms=1200 signal=-52
//
//   ssid=MiRed            <- cada ssid= empieza una red nueva, por preferencia
//   password=mi clave
//   hidden=1              <- solo si no anuncia su nombre
//   security=wpa3         <- auto (por defecto), wpa2 o wpa3
//   auto=0                <- 0: solo se usa si se elige en el Manager
//
// Sin password= la red es abierta. Un valor entre comillas conserva los espacios
// de los extremos; solo se quitan las dos de fuera, asi que dentro puede haber
// comillas o '='. ssid_hex= y password_hex= sirven para bytes que no caben en una
// linea. Claves desconocidas y [secciones] se ignoran.
// Nada de este modulo escribe en el log.

#include "wifi_bytes.h"

static const int WIFI_INI_MAX_NETS = 8;
static const int WIFI_INI_MAX_ADAPTERS = 8;
static const u32 WIFI_INI_MAX_BYTES = 4096u;    // lo que escribe Serialize cabe siempre

struct WifiIniNet {
    u8   ssid[32];
    u8   ssidLen;
    bool hidden;
    bool hasPass;
    bool badPass;           // no cabe: ninguna clave valida es tan larga
    bool manual;            // auto=0
    u8   policy;            // WifiSecPolicy
    u8   passLen;
    char pass[65];
};

struct WifiIniAdapter {
    u16  vid, pid;
    u8   driver;            // WifiDriverId: el mejor medido o, con manual, el elegido
    bool manual;
    s8   rssi;              // 0: sin medir
    u16  connectMs, dhcpMs; // 0: sin medir
};

struct WifiIni {
    WifiIniNet net[WIFI_INI_MAX_NETS];
    int count;
    WifiIniAdapter adapter[WIFI_INI_MAX_ADAPTERS];
    int adapterCount;
    bool lossy;             // el archivo traia algo que no cabe o no se entiende
};

void WifiIni_Parse(const char* text, u32 len, WifiIni* out);
bool WifiIni_Same(const WifiIni* a, const WifiIni* b);          // solo las redes
// Longitud escrita, sin terminador; 0 si no cabe.
u32  WifiIni_Serialize(const WifiIni* ini, char* out, u32 cap);
bool WifiIni_IsComplete(const char* text, u32 len);             // lo escribio Serialize y esta entero

int  WifiIni_Find(const WifiIni* ini, const u8* ssid, u8 len);  // -1: no esta
bool WifiIni_Put(WifiIni* ini, const WifiIniNet* net);          // la primera; false si no hay sitio
bool WifiIni_Forget(WifiIni* ini, int index);                   // borra tambien su clave
void WifiIni_Prefer(WifiIni* ini, int index);                   // pasa a ser la primera
// create: si no hay sitio, ocupa el de la entrada automatica mas antigua. NULL si no esta.
WifiIniAdapter* WifiIni_Adapter(WifiIni* ini, u16 vid, u16 pid, bool create);

const char* WifiIni_DriverName(u8 driver);                      // "" si no es ninguno
