// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Mantiene conectado un WifiCore a las redes de wifi.ini (W5): busca, elige,
// conecta y reintenta con espera creciente. Sirve para cualquier driver y va en
// el hilo del Wi-Fi. Tambien mira pasar el DHCP para que el log diga si la
// consola llego a tener direccion.

#include "wifi_core.h"
#include "wifi_ini.h"
#include "wifi_ui_state.h"

void WifiUi_Set(u8 state);      // desde cualquier hilo
u8   WifiUi_Get();

enum WifiLinkEventType {
    WIFI_LE_SCAN = 0,           // termino una busqueda; core->table la tiene
    WIFI_LE_JOINED,             // connectMs, rssi
    WIFI_LE_FAILED,             // reason, detail; wrongKey
    WIFI_LE_LOST,               // reason, detail
    WIFI_LE_ADDRESS,            // la consola tiene direccion: ip, dhcpMs (0: fija)
    WIFI_LE_SIGNAL              // conectado, cada segundo: rssi
};
struct WifiLinkEvent {
    u8   type;
    u8   reason;                // WifiReason, o 0
    u16  detail;                // codigo 802.11 del punto de acceso
    bool wrongKey;
    s8   rssi;
    u32  connectMs, dhcpMs;
    u32  ip;                    // orden de red leido como numero: 192.168.1.2 = 0xC0A80102
    const WifiCore* core;
};

// Ordenes de la pantalla del Manager.
enum WifiLinkCommand {
    WIFI_LC_NONE = 0,
    WIFI_LC_RELOAD,             // cambio wifi.ini: volver a elegir si no hay conexion
    WIFI_LC_SCAN,               // buscar ahora; si hay conexion, se corta y se recupera
    WIFI_LC_JOIN,               // ssid: conectar a esa red guardada
    WIFI_LC_LEAVE               // soltar la red (se ha olvidado)
};

struct WifiLinkHost {
    void* ctx;
    bool (*load)(void* ctx, WifiIni* out);              // false: no hay archivo
    void (*log)(void* ctx, bool error, const char* line);
    // Los dos pueden ser NULL.
    u8   (*command)(void* ctx, u8 ssid[32], u8* ssidLen, bool* paused);     // paused: wifi apagado
    void (*event)(void* ctx, const WifiLinkEvent* e);
};

struct WifiLink {
    WifiCore* core;
    WifiLinkHost host;
    WifiIni ini;
    bool haveIni;
    u8   phase;
    u8   attempt;               // indice de espera
    u8   hiddenTurn;
    int  joining;               // red de ini en curso
    bool mixedSae;              // esa red es mixta y se intenta con WPA3
    bool toldNoIni;
    bool listed;                // la lista completa ya se escribio con este resultado
    u32  nextMs;
    u32  joinMs;
    u32  upMs;
    u32  signalMs;
    bool dhcpAsked;
    bool dhcpDone;
    bool ipSeen;
    bool ipTold;
    bool toldNoIp;
    u32  lostLinks;
    bool paused;
    bool scanAsked;             // el Manager pidio la lista: buscar aunque no haya redes guardadas
    u8   want[32];              // red elegida en el Manager; wantLen 0: ninguna
    u8   wantLen;
    u8   saeFails;              // seguidos, con la misma red y sin ser la clave
    u8   saeSsid[32];
    u8   saeSsidLen;
    bool saeOff;                // esa red va por WPA2 hasta reiniciar el enlace
};

void WifiLink_Init(WifiLink* l, WifiCore* core, const WifiLinkHost* host, u32 nowMs);
void WifiLink_Stop(WifiLink* l);                        // borra las claves
void WifiLink_Tick(WifiLink* l, u32 nowMs);             // despues de WifiCore_Tick
void WifiLink_NoteFrame(WifiLink* l, bool fromConsole, const u8* eth, u32 len);

// Nombre de red para el log: lo no imprimible sale como \xNN.
void Wifi_PrintableSsid(const u8* ssid, u8 len, char* out, size_t cap);
u32  WifiLink_RetryDelayMs(u8 attempt);
