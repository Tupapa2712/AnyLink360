// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Une el rtw88 portado con wifi_core (W6): elige el chip, lo arranca y ofrece
// las operaciones softMAC de wifi_hal. Logica pura: el USB lo pone
// rtw_wifi_usb.cpp en la consola y un simulador en las pruebas host.

#include "rtw_sta.h"
#include "rtw_usb.h"
// Los min y max del nucleo de Linux no deben salir de rtw88.
#undef min
#undef max
#undef swap
#undef clamp

#include "../wifi_link.h"

struct RtwChipFiles {
    u8 chip;                    // enum rtw_chip_type
    const char* name;
    const char* firmware;
    const char* tables;
};

// Archivos del chip de ese VID:PID; NULL si no es de los que se atienden. Con
// *ambiguous, dos chips comparten el VID:PID: ver RtwWifi_FilesForChipId.
const RtwChipFiles* RtwWifi_FilesFor(u16 vid, u16 pid, bool* ambiguous);
const RtwChipFiles* RtwWifi_FilesForChip(u8 chip);
// Registro SYS_CFG2 (0xFC) del adaptador; NULL si no se reconoce.
const RtwChipFiles* RtwWifi_FilesForChipId(u8 id);

// Lo que pone quien mueve el driver. Todo se llama desde el hilo del driver.
struct RtwWifiIo {
    void* user;
    bool (*control)(void* user, bool in, u16 addr, u8* buf, u16 len);
    bool (*bulkOut)(void* user, u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad, bool isData);
    void (*peekRx)(void* user);             // llama a RtwWifi_PeekRx con lo recibido y no entregado
    bool (*gone)(void* user);
    void (*log)(void* user, bool error, const char* line);
    bool (*fallbackMac)(void* user, u8 mac[6]);
};

static const int RTW_TX_QUEUE = 32;
struct RtwTxFrame { u16 len; u8 flags; u8 data[WIFI_MAX_MPDU]; };

struct RtwWifiStats { u32 rxFrames, rxBad, txFrames, txFull, txLate; };

struct RtwWifi {
    struct rtw_dev dev;
    RtwWifiIo io;
    const RtwChipFiles* files;
    bool started;               // chip en marcha
    bool running;               // core y link en marcha
    bool sendingData;
    s8   rssi;
    u8   mac[6];
    WifiDriver drv;
    WifiCore core;
    WifiRxBa rxBa[WIFI_BA_SESSIONS];
    WifiLink link;
    void (*netRx)(void* ctx, const u8* eth, u32 len);
    void (*netState)(void* ctx, u8 state, u8 reason);
    bool (*netRandom)(void* ctx, u8* out, u32 len);
    void* netCtx;
    RtwTxFrame tx[RTW_TX_QUEUE];
    int  txHead, txCount;
    RtwWifiStats stats;
};

// Arranca el chip: efuse, firmware, radio y MAC. fw y tables deben seguir vivos:
// fw hasta que vuelva, tables hasta RtwWifi_Close. Devuelve NULL o el motivo;
// en los dos casos hay que terminar con RtwWifi_Close.
const char* RtwWifi_Open(RtwWifi* w, const RtwWifiIo* io, const RtwChipFiles* files, const u8* fw, u32 fwSize,
                         u8* tables, u32 tablesSize, const WifiRegDomain* reg, u8 bulkOuts);
void RtwWifi_Close(RtwWifi* w);
bool RtwWifi_Failed(const RtwWifi* w);

// Desde aqui, con el chip en marcha y desde el hilo del Wi-Fi.
bool RtwWifi_StartNet(RtwWifi* w, const WifiCoreHost* host, const WifiLinkHost* link, const WifiRegDomain* reg,
                      u32 nowMs);
void RtwWifi_StopNet(RtwWifi* w);           // borra claves
void RtwWifi_Tick(RtwWifi* w, u32 nowMs);
void RtwWifi_OnRx(RtwWifi* w, u8* data, u32 len);
void RtwWifi_PeekRx(RtwWifi* w, u8* data, u32 len);
bool RtwWifi_SendEthernet(RtwWifi* w, const u8* eth, u32 len, u32 nowMs);
