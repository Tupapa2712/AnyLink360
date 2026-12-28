// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Suplicante WPA2-PSK y WPA3-SAE con CCMP (W3 y W8). Codigo puro: no transmite ni instala nada
// por si mismo, lo pide por WifiSuppOps.
//
// Comportamiento escrito tomando como referencia src/rsn_supp/wpa.c de
// hostap/wpa_supplicant (Copyright (c) 2003-2022, Jouni Malinen <j@w1.fi> y
// colaboradores, BSD-3-Clause; aviso en third_party/licenses/BSD-3-Clause-hostap.txt).
//
// Alcance: AKM 00-0F-AC:2 (descriptor 2: HMAC-SHA1-128), :6 (3) y :8 (0), estos
// dos con AES-128-CMAC y KDF SHA-256; AES Key Wrap; pareja y grupo CCMP-128 e
// IGTK de BIP-CMAC-128. Todo lo demas se rechaza. La PMK entra de fuera: PBKDF2
// o SAE (wifi_sae.h).

#include "wifi_hal.h"

static const u32 WIFI_PMK_LEN = 32u;
static const u32 WIFI_NONCE_LEN = 32u;
static const u32 WIFI_PTK_LEN = 48u;            // KCK 16, KEK 16, TK 16
static const u32 WIFI_MAX_RSNE = 128u;          // elemento completo
static const u32 WIFI_MAX_KEY_DATA = 512u;      // ya descifrado
static const u32 WIFI_EAPOL_KEY_MIN = 99u;      // cabecera EAPOL y EAPOL-Key sin datos
static const u32 WIFI_MAX_RSNXE = 8u;           // elemento completo
static const u32 WIFI_MAX_EAPOL_TX = WIFI_EAPOL_KEY_MIN + WIFI_MAX_RSNE + WIFI_MAX_RSNXE;

enum WifiAkm {                  // ultimo byte de 00-0F-AC:x
    WIFI_AKM_PSK = 2,
    WIFI_AKM_PSK_SHA256 = 6,
    WIFI_AKM_SAE = 8
};

enum WifiEapolProtection {
    WIFI_EAPOL_PLAIN = 0,
    WIFI_EAPOL_ENCRYPTED,
    WIFI_EAPOL_UNKNOWN      // un fullMAC que no lo dice
};

enum WifiSuppState {
    WIFI_SUPP_IDLE = 0,
    WIFI_SUPP_WAIT_M1,
    WIFI_SUPP_WAIT_M3,
    WIFI_SUPP_DONE
};

enum WifiSuppEvent {
    WIFI_SUPP_EV_COMPLETED = 0,     // PTK y GTK instaladas: puerto abierto
    WIFI_SUPP_EV_REKEYED,           // claves nuevas con el enlace en marcha
    WIFI_SUPP_EV_FAILED             // hay que desconectar; ver WifiSuppRx del aviso
};

enum WifiSuppRx {
    WIFI_SUPP_RX_OK = 0,
    WIFI_SUPP_RX_RETRANSMISSION,    // mensaje repetido: contestado, sin reinstalar
    WIFI_SUPP_RX_NOT_KEY,           // EAPOL que no es EAPOL-Key
    WIFI_SUPP_RX_BAD_LENGTH,
    WIFI_SUPP_RX_UNSUPPORTED,
    WIFI_SUPP_RX_UNEXPECTED,
    WIFI_SUPP_RX_REPLAY,
    WIFI_SUPP_RX_BAD_MIC,
    WIFI_SUPP_RX_PLAINTEXT,         // sin cifrar con las claves ya puestas
    WIFI_SUPP_RX_BAD_KEY_DATA,
    WIFI_SUPP_RX_RSNE_MISMATCH,     // la RSNE (o la RSNXE) del saludo no es la del beacon
    WIFI_SUPP_RX_INTERNAL           // no se pudo enviar, instalar o generar
};

struct WifiSuppOps {
    void* ctx;
    // Trama EAPOL completa (desde el byte de version). encrypted: con la PTK actual.
    bool (*send_eapol)(void* ctx, const u8* eapol, u32 len, bool encrypted);
    bool (*install_key)(void* ctx, const WifiKey* key);
    bool (*random)(void* ctx, u8* out, u32 len);
    void (*event)(void* ctx, u8 event, u8 cause);
};

struct WifiSupplicant {
    WifiSuppOps ops;
    u8   state;
    u8   aa[6];                 // punto de acceso
    u8   spa[6];                // esta estacion
    u8   pmk[WIFI_PMK_LEN];
    u8   ownRsne[WIFI_MAX_RSNE];
    u32  ownRsneLen;
    u8   apRsne[WIFI_MAX_RSNE];
    u32  apRsneLen;
    u8   akm;                   // WifiAkm
    bool mfp;                   // se espera IGTK
    u8   ownRsnxe[WIFI_MAX_RSNXE];
    u32  ownRsnxeLen;
    u8   apRsnxe[WIFI_MAX_RSNXE];
    u32  apRsnxeLen;
    u8   pmkid[16];

    u8   anonce[WIFI_NONCE_LEN];
    u8   snonce[WIFI_NONCE_LEN];
    bool renewSnonce;
    u8   tptk[WIFI_PTK_LEN];    // la del saludo en curso
    bool tptkSet;
    u8   ptk[WIFI_PTK_LEN];     // confirmada por un MIC del punto de acceso
    u8   ptkAnonce[WIFI_NONCE_LEN];
    bool ptkSet;
    bool tkInstalled;           // la TK de ptk ya esta en el driver
    bool completed;

    u8   replay[8];
    bool replaySet;
    u8   gtk[4][16];
    bool gtkSet[4];
    u8   igtk[2][16];           // indices 4 y 5
    bool igtkSet[2];
    // M1 trajo un PMKID que no sale de nuestra PMK. Solo es una pista: hay puntos
    // de acceso que lo mandan mal con la clave buena.
    bool pmkidMismatch;
    bool sentM2;
    u32  reinstallsRefused;
    u8   keyData[WIFI_MAX_KEY_DATA];
    u8   tx[WIFI_MAX_EAPOL_TX];
};

struct WifiSuppParams {
    u8 aa[6];
    u8 spa[6];
    const u8* pmk;              // 32 bytes
    const u8* ownRsne;          // la misma que fue en la asociacion
    u32 ownRsneLen;
    const u8* apRsne;           // la del beacon o probe response
    u32 apRsneLen;
    u8 akm;                     // WifiAkm
    bool mfp;
    const u8* pmkid;            // el de SAE; NULL: se calcula
    const u8* ownRsnxe;         // la que fue en la asociacion; NULL si ninguna
    u32 ownRsnxeLen;
    const u8* apRsnxe;
    u32 apRsnxeLen;
};

bool WifiSupp_Start(WifiSupplicant* s, const WifiSuppOps* ops, const WifiSuppParams* p);
void WifiSupp_Stop(WifiSupplicant* s);          // borra todas las claves
WifiSuppRx WifiSupp_RxEapol(WifiSupplicant* s, const u8* data, u32 len, WifiEapolProtection prot);

// RSNE propia: CCMP, CCMP y un AKM. Con PMF anade el cifrado de grupo de gestion
// (BIP-CMAC-128). Devuelve su longitud.
u32 WifiSupp_BuildRsne(u8* out, u32 cap, u8 akm = WIFI_AKM_PSK, bool mfp = false, bool mfpRequired = false);

// Piezas sueltas, para las pruebas y para drivers que hagan parte del trabajo.
void WifiSupp_DerivePtk(const u8 pmk[32], const u8 aa[6], const u8 spa[6],
                        const u8 anonce[32], const u8 snonce[32], u8 ptk[WIFI_PTK_LEN],
                        u8 akm = WIFI_AKM_PSK);
void WifiSupp_Pmkid(const u8 pmk[32], const u8 aa[6], const u8 spa[6], u8 pmkid[16], u8 akm = WIFI_AKM_PSK);
// MIC de una trama EAPOL-Key, contando su campo MIC como ceros. len >= 99.
void WifiSupp_Mic(const u8 kck[16], const u8* eapol, u32 len, u8 mic[16], u8 akm = WIFI_AKM_PSK);

struct WifiKeyData {
    const u8* rsne;             // elemento completo
    u32 rsneLen;
    const u8* gtk;
    u32 gtkLen;
    u8  gtkIndex;
    const u8* pmkid;
    const u8* rsnxe;            // elemento completo
    u32 rsnxeLen;
    const u8* igtk;             // 16 bytes
    u8  igtkIndex;              // 4 o 5
    const u8* ipn;              // 6 bytes, el menor primero
};
bool WifiSupp_ParseKeyData(const u8* data, u32 len, WifiKeyData* out);

// --- Clave de la red ---------------------------------------------------------

// Cache de PMK por SSID: PBKDF2 solo se repite si cambia la clave.
struct WifiPmkEntry {
    bool used;
    u8   ssid[32];
    u8   ssidLen;
    u8   check[20];             // HMAC de la clave con el SSID; no la clave
    u8   pmk[WIFI_PMK_LEN];
    u32  age;
};
static const int WIFI_PMK_CACHE = 4;
struct WifiPmkCache {
    WifiPmkEntry e[WIFI_PMK_CACHE];
    u32 clock;
};
void WifiPmk_Init(WifiPmkCache* c);
bool WifiPmk_Find(WifiPmkCache* c, const u8* ssid, u8 ssidLen, const char* pass, u32 passLen, u8 pmk[32]);
void WifiPmk_Store(WifiPmkCache* c, const u8* ssid, u8 ssidLen, const char* pass, u32 passLen, const u8 pmk[32]);
void WifiPmk_Forget(WifiPmkCache* c, const u8* ssid, u8 ssidLen);

enum WifiPassKind {
    WIFI_PASS_INVALID = 0,
    WIFI_PASS_PHRASE,           // 8 a 63 caracteres ASCII imprimibles
    WIFI_PASS_HEX               // 64 digitos hexadecimales: es la PMK
};
WifiPassKind WifiPmk_Classify(const char* pass, u32 len);
bool WifiPmk_FromHex(const char* pass, u32 len, u8 pmk[32]);
