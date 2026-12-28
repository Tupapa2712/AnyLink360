// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Une los MediaTek portados de mt76 con wifi_core (W7): elige el chip, lo
// arranca y ofrece las operaciones de wifi_hal. Logica pura: el USB lo pone
// mt_wifi_usb.cpp en la consola y un simulador en las pruebas host.

#include "mt7921.h"
#include "mt76x2.h"
#include "../wifi_link.h"

enum MtChip { MT_CHIP_MT7921 = 1, MT_CHIP_MT76X2 = 2 };

struct MtChipFiles {
    u8 chip;                    // MtChip
    const char* name;
    const char* patch;
    const char* ram;
};

// Archivos del chip de ese VID:PID; NULL si no es de los que se atienden.
const MtChipFiles* MtWifi_FilesFor(u16 vid, u16 pid);
const MtChipFiles* MtWifi_FilesForDriver(u8 driver);     // WifiDriverId

static const u32 MT_RX_BYTES = 5120u;       // una trama por transferencia
static const int MT_RX_HELD = 12;
static const int MT_TX_QUEUE = 32;

struct MtRxHeld { u32 len; u8 data[MT_RX_BYTES]; };
struct MtTxFrame { u16 len; u8 flags; u8 data[WIFI_MAX_MPDU]; };

struct MtWifiStats { u32 rxFrames, rxLost, txFrames, txFull, txLate; };

struct MtWifi {
    union { mt7921_dev c2; mt76x2_dev x2; } u;
    const MtChipFiles* files;
    mt76_io io;
    bool started;               // chip en marcha
    bool running;               // core y link en marcha
    bool authorized;
    s8   rssi;
    u8   mac[6];
    WifiDriver drv;
    WifiCore core;
    WifiLink link;
    void (*netRx)(void* ctx, const u8* eth, u32 len);
    void (*netState)(void* ctx, u8 state, u8 reason);
    bool (*netRandom)(void* ctx, u8* out, u32 len);
    void* netCtx;
    MtTxFrame tx[MT_TX_QUEUE];
    int  txHead, txCount;
    // Tramas que llegaron mientras se esperaba una respuesta del firmware.
    MtRxHeld held[MT_RX_HELD];
    int  heldHead, heldCount;
    bool draining;
    MtWifiStats stats;
};

// Arranca el chip. patch y ram solo hacen falta hasta que vuelva. Devuelve NULL
// o el motivo; en los dos casos hay que terminar con MtWifi_Close. *badFile: la
// culpa es de los archivos y reintentar no arregla nada.
const char* MtWifi_Open(MtWifi* w, const mt76_io* io, const MtChipFiles* files, const u8* patch, u32 patchLen,
                        const u8* ram, u32 ramLen, const WifiRegDomain* reg, const u8 fallbackMac[6],
                        bool* badFile);
void MtWifi_Close(MtWifi* w);
bool MtWifi_Failed(const MtWifi* w);
u32  MtWifi_RateMbps(const MtWifi* w);      // de envio; 0: no se sabe (MT7921)

// Desde aqui, con el chip en marcha y desde el hilo del Wi-Fi.
bool MtWifi_StartNet(MtWifi* w, const WifiCoreHost* host, const WifiLinkHost* link, const WifiRegDomain* reg,
                     u32 nowMs);
void MtWifi_StopNet(MtWifi* w);             // borra claves
void MtWifi_Tick(MtWifi* w, u32 nowMs);
void MtWifi_OnRx(MtWifi* w, u8* data, u32 len);
// Lo que entrega mt76_io::pump_rx: atiende los eventos y guarda las tramas.
void MtWifi_PumpedRx(MtWifi* w, u8* data, u32 len);
bool MtWifi_SendEthernet(MtWifi* w, const u8* eth, u32 len, u32 nowMs);
