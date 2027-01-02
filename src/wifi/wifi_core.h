// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Nucleo Wi-Fi (W3): escaneo, tabla de redes, conexion y datos, por encima de
// wifi_hal. Codigo puro: ni hilos, ni USB, ni reloj propio. Quien lo use lo
// mueve con WifiCore_Tick cada 10 ms o menos, desde el hilo del Wi-Fi (ver las
// reglas de wifi_hal.h). Ocupa ~55 KB: va en memoria reservada, no en la pila.
//
// La clave de la red se convierte en PMK a trozos, dentro de WifiCore_Tick
// (WIFI_PBKDF2_PER_TICK iteraciones cada vez). WPA3 hace lo mismo con SAE: una
// multiplicacion de punto por Tick (wifi_sae.h).

#include "wifi_crypto.h"
#include "wifi_frame.h"
#include "wifi_hal.h"
#include "wifi_regdom.h"
#include "wifi_sae.h"
#include "wifi_supplicant.h"

enum WifiState {
    WIFI_ST_OFF = 0,
    WIFI_ST_IDLE,
    WIFI_ST_SCANNING,
    WIFI_ST_KEY,            // calculando la PMK, o el commit de SAE
    WIFI_ST_AUTH,
    WIFI_ST_ASSOC,          // fullMAC: esperando al firmware
    WIFI_ST_HANDSHAKE,
    WIFI_ST_CONNECTED
};

enum WifiReason {
    WIFI_REASON_NONE = 0,
    WIFI_REASON_USER,
    WIFI_REASON_DRIVER,             // una operacion del driver fallo
    WIFI_REASON_AUTH_TIMEOUT,
    WIFI_REASON_AUTH_REJECTED,      // ver lastStatus
    WIFI_REASON_ASSOC_TIMEOUT,
    WIFI_REASON_ASSOC_REJECTED,
    WIFI_REASON_WRONG_KEY,          // casi seguro: el AP no acepto nuestro M2
    WIFI_REASON_HANDSHAKE_TIMEOUT,
    WIFI_REASON_HANDSHAKE_FAILED,
    WIFI_REASON_DEAUTH,             // el AP nos echo; ver lastStatus
    WIFI_REASON_BEACON_LOSS,
    WIFI_REASON_SAE_FAILED,         // WPA3 no termino y no parece la clave; ver lastStatus
    WIFI_REASON_SA_QUERY            // PMF: el AP ya no tiene nuestras claves
};

enum WifiResult {
    WIFI_OK = 0,
    WIFI_ERR_STATE,
    WIFI_ERR_PARAM,
    WIFI_ERR_NOT_FOUND,         // hay que escanear antes
    WIFI_ERR_KEY_FORMAT,        // clave de longitud o caracteres no validos
    WIFI_ERR_KEY_NEEDED,        // la red pide clave y no se dio
    WIFI_ERR_OPEN_NETWORK,      // se dio clave y la red es abierta: posible suplantacion
    WIFI_ERR_SECURITY,          // seguridad no admitida (Wifi_Security)
    WIFI_ERR_DRIVER
};

// Estas funciones no pueden llamar a WifiCore_*: apuntan lo que pasa y vuelven.
struct WifiCoreHost {
    void* ctx;
    bool (*random)(void* ctx, u8* out, u32 len);                // criptografico
    void (*state)(void* ctx, u8 state, u8 reason);              // WifiState, WifiReason
    void (*rx_eth)(void* ctx, const u8* eth, u32 len);          // hacia net_bridge (W4)
    void (*log)(void* ctx, const char* line);                   // nunca lleva claves
};

struct WifiConnectParams {
    const u8* ssid;
    u8 ssidLen;
    const u8* bssid;            // NULL: el mejor con ese nombre
    const char* pass;           // NULL en redes abiertas
    u32 passLen;
    u8 policy;                  // WifiSecPolicy
};

struct WifiCoreStats {
    u32 rxData, rxDropped, rxReplays, rxDecryptErrors, rxFragments, rxDuplicates;
    u32 txData, txDropped, eapolRejected;
    u32 baStarts;               // sesiones de Block Ack aceptadas
    u32 rxHeld, rxGaps;         // guardadas por llegar antes de tiempo; huecos que no se llenaron
    u32 mgmtRejected;           // PMF: tramas de gestion sin proteger o que no se pudieron comprobar
};

struct WifiSwKey {
    bool set;
    WifiAes aes;                // sin cifrado por hardware, o con PMF
    u64 rxPn[16];               // por TID
};

struct WifiCore {
    WifiDriver drv;
    WifiCoreHost host;
    WifiRegDomain reg;
    u8   state;
    u8   lastReason;
    u16  lastStatus;            // codigo de estado o motivo 802.11 del AP
    u32  nowMs;

    WifiBssTable table;
    WifiPmkCache pmkCache;

    WifiChanDef channels[WIFI_MAX_CHANNELS];
    int  channelCount;
    int  scanIndex;
    u32  dwellEndMs;
    u8   scanSsid[32];
    u8   scanSsidLen;
    bool scanProbed;

    WifiBss bss;                // copia de la red elegida
    WifiChanDef chan;
    u8   ssid[32];
    u8   ssidLen;
    bool secure;
    u8   pmk[WIFI_PMK_LEN];
    WifiPbkdf2 pbkdf2;
    char pass[64];              // solo mientras se calcula la PMK; sin terminador
    u32  passLen;
    u8   akm;                   // WifiAkm de la conexion; 0 en abiertas
    bool mfp;                   // PMF pactado
    WifiSae sae;
    u8   pmkid[16];             // el de SAE
    u8   saeTokens;             // peticiones de token contestadas
    u8   saeEarly[WIFI_SAE_CONFIRM_LEN];    // confirm que llego mientras se calculaba
    bool saeEarlySet;
    u8   rsne[WIFI_MAX_RSNE];
    u32  rsneLen;
    u32  deadlineMs;
    u8   tries;
    bool qos;
    bool ht;                    // pactado con el AP
    bool joined;                // el driver tiene BSSID o conexion que soltar

    WifiSupplicant supp;
    u8   pendingFail;           // WifiReason que se aplica al volver del suplicante
    u8   eapolAcked, eapolLost; // del saludo: respuestas que el AP confirmo recibir, y las que no
    u8   eapolPending, eapolResent; // sin aviso todavia; repetidas por perderse
    bool eapolBadMic;           // el AP paso al M3, pero no se pudo comprobar
    WifiSwKey ptk;
    WifiSwKey gtk[4];
    WifiSwKey igtk[2];          // indices 4 y 5
    u64  mgmtRxPn;              // contador propio de las tramas de gestion
    bool saActive;
    u16  saId;
    u32  saStartMs, saLastMs, saDoneMs;
    bool saDone;
    u64  txPn;

    u32  lastRxMs;              // ultima senal de vida del AP
    u32  lastProbeMs;
    u8   lossProbes;
    u32  lastTxMs;
    u16  mgmtSeq;
    u16  dataSeq;
    u16  rxSeq[17];             // por TID; el 16, sin QoS. 0xFFFF: ninguna
    bool rxMpduOk;              // la ultima trama de datos se acepto (WIFI_RX_SAME_MPDU)
    WifiCoreStats stats;
    u8   txBuf[WIFI_MAX_MPDU];
    u8   ethBuf[WIFI_MAX_ETH];
};

static const u32 WIFI_PBKDF2_PER_TICK = 256u;

// false si el driver no esta bien declarado o falta una funcion del anfitrion.
bool WifiCore_Init(WifiCore* c, const WifiDriver* drv, const WifiCoreHost* host,
                   const WifiRegDomain* reg, u32 nowMs);
void WifiCore_Shutdown(WifiCore* c);        // suelta el enlace y borra claves
void WifiCore_Tick(WifiCore* c, u32 nowMs);

// El driver sabe si el AP confirmo una trama WIFI_TX_EAPOL. Opcional: sin avisos no se supone nada.
void WifiCore_OnEapolSent(WifiCore* c, bool acked);

// Solo sin conexion. hiddenSsid: nombre de una red oculta, o NULL.
WifiResult WifiCore_StartScan(WifiCore* c, const u8* hiddenSsid, u8 hiddenLen, u32 nowMs);
WifiResult WifiCore_Connect(WifiCore* c, const WifiConnectParams* p, u32 nowMs);
void WifiCore_Disconnect(WifiCore* c, u32 nowMs);
// Trama Ethernet de la consola. false: descartada (sin conexion o cola llena).
bool WifiCore_SendEthernet(WifiCore* c, const u8* eth, u32 len, u32 nowMs);

// --- Del driver al nucleo (nunca desde dentro de una operacion) --------------
void WifiCore_OnRxFrame(WifiCore* c, u8* frame, u32 len, const WifiRxInfo* rx, u32 nowMs);     // softMAC
struct WifiFwBss {
    u8 bssid[6];
    u8 band;
    u8 channel;
    s8 rssi;
    u16 beaconInterval;
    u16 capability;
    const u8* ies;
    u32 iesLen;
};
void WifiCore_OnFwScanResult(WifiCore* c, const WifiFwBss* b, u32 nowMs);
void WifiCore_OnFwScanDone(WifiCore* c, u32 nowMs);
// status 0: asociado (y con WIFI_CAP_FW_4WAY, tambien con las claves puestas).
void WifiCore_OnFwConnected(WifiCore* c, const u8 bssid[6], u16 status, u32 nowMs);
void WifiCore_OnFwDisconnected(WifiCore* c, u16 reason, u32 nowMs);
void WifiCore_OnFwRxEthernet(WifiCore* c, const u8* eth, u32 len, WifiEapolProtection prot, u32 nowMs);

const char* WifiCore_StateName(u8 state);
const char* WifiCore_ReasonName(u8 reason);
