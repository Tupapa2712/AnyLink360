// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Driver Wi-Fi fullMAC del AIC8800D80 (W5), con el firmware ya cargado por
// aic_fw_loader. Logica pura: el USB lo pone aic_wifi_usb.cpp en la consola y
// un simulador en las pruebas host.
//
// Procedencia: codigo propio. Los numeros de mensaje, la disposicion de sus
// campos, los formatos de trama y los valores de ajuste son hechos observados en
// aic8800_fdrv de https://github.com/radxa-pkg/aic8800 (AICSemi, empaquetado
// por Radxa); no se copia ni se traduce su codigo. Licencia sin aclarar, ver
// docs/LICENCIAS_v6.md. Solo se compila con ANYLINK_WIFI_AIC=1.
// Resumen del protocolo: docs/wifi/AIC8800_WIFI.md.
#if ANYLINK_WIFI_AIC

#include "aic_fw_loader.h"
#include "../wifi_usb_share.h"
#include "../wifi_link.h"

static const u32 AICW_RX_BYTES     = 20480u;    // una transferencia de datos agrupados
static const u32 AICW_MSG_RX_BYTES = 2048u;
static const u32 AICW_MSG_TX_BYTES = 512u;
static const u32 AICW_TX_BYTES     = 1600u;     // cabeceras + trama + relleno
static const int AICW_TX_QUEUE     = 64;
static const int AICW_MSG_QUEUE    = 16;
static const int AICW_REORDER_POOL = 48;
static const u32 AICW_MPDU_BYTES   = 4096u;
static const int AICW_WINDOW       = 64;

// Lo que pone quien mueve el driver. Todo se llama desde el hilo del driver.
struct AicWifiIo {
    void* user;
    bool (*sendMsg)(void* user, const u8* data, u32 len);   // false: ocupado, repetir luego
    bool (*sendData)(void* user, const u8* data, u32 len);  // false: ocupado o sin permiso
    void (*log)(void* user, bool error, const char* line);
    bool (*random)(void* user, u8* out, u32 len);
    bool (*fallbackMac)(void* user, u8 mac[6]);             // si el chip no trae MAC
};

enum AicWifiPhase {
    AICW_OFF = 0,
    AICW_BRINGUP,       // hablando con el firmware; todavia sin MAC
    AICW_READY,         // MAC conocida e interfaz creada
    AICW_FAILED         // hay que cerrar y volver a empezar; ver error
};

struct AicWifiMsg {
    u16 id;
    u16 cfm;            // respuesta que la termina
    u16 len;
    u16 keyGen;         // claves: a que conexion pertenece
    u8  keySlot;        // 0 pareja, 1..4 grupo
    bool open;          // SET_CONTROL_PORT: al terminar se puede enviar datos
    u8  params[AICW_MSG_TX_BYTES - 16u];
};

struct AicWifiTxFrame { u16 len; u8 data[AICW_TX_BYTES]; };

struct AicWifiTid {
    bool active;
    u16  head;                      // siguiente numero de secuencia esperado
    u8   held;
    u8   old;                       // seguidas por detras de la ventana
    u32  sinceMs;
    u8   slot[AICW_WINDOW];         // indice + 1 en la reserva
};

struct AicWifiHeld { bool used; u8 decr; u16 len; u8 data[AICW_MPDU_BYTES]; };

struct AicWifiStats {
    u32 rxFrames, rxBad, rxUndecrypted, rxReplays, rxFragments, rxOld, rxTimeouts;
    u32 txFrames, txFull, txCfm;
};

struct AicWifi {
    AicWifiIo io;
    WifiRegDomain reg;
    bool hasBt;
    bool gone;                      // se esta cerrando: no enviar nada mas
    u8   phase;
    u8   step;
    char error[96];
    u32  nowMs;

    u32  chipWord;
    char fwText[64];
    u8   mac[6];
    bool has5g;
    u8   vif;

    // Mensajes: uno en curso y el resto esperando.
    AicWifiMsg msg[AICW_MSG_QUEUE];
    int  msgHead, msgCount;
    bool msgSent;
    u32  msgSentMs;

    // Conexion
    bool linked;                    // el firmware dice que esta asociado
    bool leaving;                   // pedida la desconexion, falta el aviso
    u32  leavingMs;
    bool portOpen;
    u8   bssid[6];
    u8   apIdx;
    bool apQos;
    u16  keyGen;
    bool keySet[5];
    u8   keyIdx[5];
    u64  rxPn[5][17];
    u16  eapolSeq;
    bool eapolWait;                 // un EAPOL sin confirmar: las claves esperan
    u32  eapolMs;
    u8   early[512];                // EAPOL que llego antes que el aviso de asociacion
    u32  earlyLen;
    s8   rssi;

    AicWifiTxFrame tx[AICW_TX_QUEUE];
    int  txHead, txCount;
    AicWifiTid tid[8];
    AicWifiHeld pool[AICW_REORDER_POOL];
    AicWifiStats stats;

    WifiDriver drv;
    WifiCore core;
    WifiLink link;
    bool running;                   // core y link en marcha
    void (*netRx)(void* ctx, const u8* eth, u32 len);
    void (*netState)(void* ctx, u8 state, u8 reason);
    void* netCtx;
    WifiLinkHost linkHost;
    u8   out[AICW_MSG_TX_BYTES];
    u8   eth[14u + AICW_MPDU_BYTES];
};

void AicWifi_Init(AicWifi* w, const AicWifiIo* io, const WifiRegDomain* reg, bool hasBt, u32 nowMs);
// Mueve la cola de mensajes; con la red en marcha, tambien el nucleo.
void AicWifi_Tick(AicWifi* w, u32 nowMs);
// Lo recibido por cualquiera de los dos endpoints de entrada, en memoria normal.
void AicWifi_OnRx(AicWifi* w, const u8* data, u32 len, u32 nowMs);

// Con AICW_READY, desde el hilo del Wi-Fi. host trae state y rx_eth.
bool AicWifi_StartNet(AicWifi* w, const WifiCoreHost* host, const WifiLinkHost* link, u32 nowMs);
void AicWifi_StopNet(AicWifi* w);       // borra claves; el firmware queda como este
bool AicWifi_SendEthernet(AicWifi* w, const u8* eth, u32 len, u32 nowMs);

const char* AicWifi_StepName(u8 step);

// --- Interfaz USB (parte pura de aic_wifi_usb.cpp) ---------------------------
struct AicWifiEndpoints {
    u8  ifNum;
    u8  ifCount;
    u8  configValue;
    u8  dataIn, msgIn;              // msgIn y msgOut: 0 si solo hay uno
    u8  dataOut, msgOut;
    u16 maxPkt;
};
bool AicWifi_IsRunningId(u16 vid, u16 pid);
// WifiUiState mientras solo existe la ROM: AicBootState y cuanto hace que cambio.
// Tras arrancar el firmware se le da un tiempo para volver con su otra identidad.
u8 AicWifi_BootUi(u8 bootState, u32 ageMs);
// Descriptor de la interfaz seguido de sus endpoints, hasta len bytes.
bool AicWifi_ParseInterface(const u8* ifDesc, u32 len, AicWifiEndpoints* out);

typedef WifiUsbMatchState AicWifiMatchState;
typedef WifiUsbRxShare AicWifiRxShare;
#define AicWifi_IsOurNode WifiUsb_IsOurNode
#define AicWifi_MayArmRx WifiUsb_MayArmRx

#endif // ANYLINK_WIFI_AIC
