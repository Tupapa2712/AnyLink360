// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lectura y armado de tramas 802.11 (W3). Todo lo que llega por el aire pasa por
// aqui: cada funcion recibe la longitud real y no lee ni un byte fuera de ella.

#include "wifi_hal.h"
#include "wifi_supplicant.h"

static const u32 WIFI_MGMT_HDR = 24u;
static const u32 WIFI_MAX_MSDU = 2304u;
static const u32 WIFI_MAX_ETH = 14u + WIFI_MAX_MSDU;
static const u32 WIFI_MAX_MPDU = 32u + 8u + 8u + WIFI_MAX_MSDU + 8u;

enum WifiSubtype {                      // byte 0 del campo Frame Control
    WIFI_FC_ASSOC_REQ   = 0x00,
    WIFI_FC_ASSOC_RESP  = 0x10,
    WIFI_FC_PROBE_REQ   = 0x40,
    WIFI_FC_PROBE_RESP  = 0x50,
    WIFI_FC_BEACON      = 0x80,
    WIFI_FC_DISASSOC    = 0xA0,
    WIFI_FC_AUTH        = 0xB0,
    WIFI_FC_DEAUTH      = 0xC0,
    WIFI_FC_ACTION      = 0xD0
};

struct WifiRsnInfo {
    bool present;
    bool valid;
    u32  group;             // suite como 00-0F-AC:x en big-endian
    bool pairwiseCcmp;
    bool akmPsk;            // 00-0F-AC:2
    bool akmPskSha256;      // :6
    bool akmSae;            // :8
    bool akmSaeExt;         // :24; no se usa
    bool akmOther;          // empresa, FT, OWE...
    bool groupMgmtOk;       // BIP-CMAC-128, dicho o por omision
    bool mfpCapable;
    bool mfpRequired;
};

struct WifiBss {
    u8   bssid[6];
    u8   ssid[32];
    u8   ssidLen;           // 0: oculta
    u8   band;
    u8   channel;
    u8   widthMhz;          // lo que ofrece el punto de acceso
    s8   rssi;
    u16  beaconInterval;
    u16  capability;
    u8   dtimPeriod;        // 0: no visto (probe response)
    u8   rates[16];
    u8   rateCount;
    bool ht;
    bool vht;
    bool he;
    bool wmm;
    bool wpa1;
    bool saeH2eOnly;        // selector 123 en las tasas basicas
    // Capacidades del punto de acceso, para el driver softMAC. Solo con ht o vht.
    u16  htCap;             // HT Capabilities Info
    u8   htAmpdu;           // A-MPDU Parameters
    u8   htRxMask[4];       // MCS que recibe, un byte por flujo
    u32  vhtCap;            // VHT Capabilities Info
    u16  vhtRxMap;
    bool truncated;         // algun elemento declaraba mas bytes de los que habia
    char country[3];
    WifiRsnInfo rsn;
    u8   rsnIe[WIFI_MAX_RSNE];
    u8   rsnIeLen;          // 0 si no hay o no cabe
    u8   rsnxe[8];          // elemento completo
    u8   rsnxeLen;          // 0 si no hay o no cabe
    bool h2e;               // la RSNXE anuncia SAE con hash-to-element
    u32  lastSeenMs;
};

enum WifiSecurity {
    WIFI_SEC_OPEN = 0,
    WIFI_SEC_WPA2_PSK,
    WIFI_SEC_WPA3_SAE,
    // Lo que sigue no se puede usar; el motivo se ensena al usuario.
    WIFI_SEC_UNSUP_WEP,
    WIFI_SEC_UNSUP_WPA1,
    WIFI_SEC_UNSUP_WPA3_ONLY,       // pide WPA3 y el adaptador no puede
    WIFI_SEC_UNSUP_PMF_REQUIRED,    // pide PMF y el adaptador no puede
    WIFI_SEC_UNSUP_WPA3_NO_H2E,     // WPA3 antiguo, sin hash-to-element
    WIFI_SEC_UNSUP_POLICY,          // no ofrece lo que se fijo a mano
    WIFI_SEC_UNSUP_AKM,             // empresa y otros
    WIFI_SEC_UNSUP_CIPHER,          // grupo TKIP o pareja sin CCMP
    WIFI_SEC_UNSUP_INVALID
};

// Recorrido de elementos (id, longitud, cuerpo). false al acabar.
struct WifiElemIter {
    const u8* p;
    u32 left;
    bool truncated;
    u8 id;
    u8 len;
    const u8* body;
};
void WifiElem_Begin(WifiElemIter* it, const u8* ies, u32 len);
bool WifiElem_Next(WifiElemIter* it);

void Wifi_ParseRsn(const u8* body, u32 len, WifiRsnInfo* out);
// Elementos de un beacon ya separados de la trama (lo que da un fullMAC).
bool Wifi_ParseBssIes(const u8* ies, u32 len, u8 band, u8 rxChannel, WifiBss* out);
// Beacon o probe response completos.
bool Wifi_ParseBeacon(const u8* frame, u32 len, const WifiRxInfo* rx, WifiBss* out);
// Lo que se elige a mano para una red. En automatico, WPA3 si se puede y si no
// WPA2; con WPA3 fijado no se baja nunca a WPA2.
enum WifiSecPolicy { WIFI_POLICY_AUTO = 0, WIFI_POLICY_WPA2, WIFI_POLICY_WPA3, WIFI_POLICY_COUNT };
struct WifiSecChoice {
    WifiSecurity sec;
    u8   akm;               // WifiAkm
    bool mfp;
};
// caps: WifiHalCaps del driver. saeKey: la clave sirve para SAE.
void Wifi_ChooseSecurity(const WifiBss* b, u32 caps, u8 policy, bool saeKey, WifiSecChoice* out);
// Lo que se puede usar con un adaptador sin PMF ni WPA3.
WifiSecurity Wifi_Security(const WifiBss* b);
// Lo que ofrece la red, para la lista (WifiNetSecurity).
enum WifiNetSecurity {
    WIFI_NET_OPEN = 0, WIFI_NET_WEP, WIFI_NET_WPA1, WIFI_NET_WPA2, WIFI_NET_WPA2_WPA3, WIFI_NET_WPA3,
    WIFI_NET_ENTERPRISE, WIFI_NET_OTHER
};
u8 Wifi_NetSecurity(const WifiBss* b);
const char* Wifi_SecurityName(WifiSecurity s);

// --- Tabla de redes ---
static const int WIFI_MAX_BSS = 96;
static const u32 WIFI_BSS_FRESH_MS = 8000u;      // lo que puede durar una busqueda
struct WifiBssTable {
    WifiBss e[WIFI_MAX_BSS];
    int count;
};
// Anade o actualiza. keep (puede ser NULL) no se expulsa nunca.
void WifiTable_Update(WifiBssTable* t, const WifiBss* b, const u8* keep, u32 nowMs);
void WifiTable_Expire(WifiBssTable* t, u32 nowMs, u32 maxAgeMs);
const WifiBss* WifiTable_Find(const WifiBssTable* t, const u8 bssid[6]);

// --- Datos ---
// Longitud de la cabecera de una trama de datos; 0 si no cabe en len.
u32 Wifi_DataHeaderLen(const u8* frame, u32 len);
// LLC/SNAP a Ethernet. Devuelve la longitud escrita, 0 si no es valida.
u32 Wifi_MsduToEthernet(const u8 da[6], const u8 sa[6], const u8* msdu, u32 len, u8* out, u32 cap);
// Ethernet a MSDU (con LLC/SNAP si hace falta). 0 si no es valida.
u32 Wifi_EthernetToMsdu(const u8* eth, u32 len, u8* out, u32 cap);
// Siguiente subtrama de un A-MSDU. *pos avanza; false al acabar o si no cuadra.
bool Wifi_NextAmsdu(const u8* body, u32 len, u32* pos, const u8** da, const u8** sa,
                    const u8** msdu, u32* msduLen);

// --- Tramas que se envian ---
u32 Wifi_BuildProbeReq(u8* out, u32 cap, const u8 own[6], const u8* ssid, u8 ssidLen, u8 band, u16 seq);
u32 Wifi_BuildAuthOpen(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u16 seq);
// status y body: SAE. alg 0: sistema abierto; 3: SAE.
u32 Wifi_BuildAuth(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u16 alg, u16 step, u16 status,
                   const u8* body, u32 bodyLen, u16 seq);
// Respuesta a una peticion de Block Ack: params y timeout ya negociados.
u32 Wifi_BuildAddbaResp(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u8 token, u16 status, u16 params,
                        u16 timeout, u16 seq);
u32 Wifi_BuildSaQuery(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], bool response, u16 id, u16 seq);
u32 Wifi_BuildDeauth(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u16 reason, u16 seq);

struct WifiAssocReqParams {
    const u8* own;
    const WifiBss* bss;
    const u8* ssid;
    u8 ssidLen;
    WifiChanDef chan;
    const WifiBandCaps* caps;
    bool ht;
    bool vht;
    const u8* rsnIe;
    u32 rsnIeLen;
    const u8* rsnxe;
    u32 rsnxeLen;
    const WifiChanDef* supported;   // para puntos de acceso con gestion de espectro
    int supportedCount;
    u16 seq;
};
u32 Wifi_BuildAssocReq(u8* out, u32 cap, const WifiAssocReqParams* p);
// Tasas del punto de acceso que tambien valen en esa banda. 0: no hay comunes.
u8 Wifi_CommonRates(const WifiBss* b, u8 out[16], bool* basicOk);
