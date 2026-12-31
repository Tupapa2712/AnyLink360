// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Interfaz comun de los drivers Wi-Fi (W3).
//
//   softMAC (rtw88, mt76): wifi_core arma y lee las tramas 802.11.
//   fullMAC (aic8800): el firmware escanea y asocia; wifi_core dirige y, si el
//   firmware no hace el saludo WPA2, lo hace wifi_supplicant.
//
// Reglas para todos los drivers:
//  - Todo ocurre en un solo hilo, el del Wi-Fi: llamadas a las operaciones y
//    llamadas del driver a WifiCore_On*. Nunca desde DISPATCH_LEVEL ni desde el
//    hilo de mandos o Bluetooth. Un callback USB copia la trama y la encola.
//  - Una operacion no puede llamar a WifiCore_On* antes de volver.
//  - Los buffers que reciben las operaciones solo valen durante la llamada.
//  - Lo que se entrega a WifiCore_On* esta en memoria cacheable, sin FCS y con
//    su longitud real; el nucleo puede modificarlo (descifra en el sitio).
//  - Antes de encolar cada transferencia bulk, el driver pide permiso con
//    UsbBw_Request (usb_bandwidth_policy.h): HID y Bluetooth van primero.
//  - Las claves no se escriben en el log.

#include "wifi_bytes.h"

enum WifiHalStyle {
    WIFI_HAL_SOFTMAC = 1,
    WIFI_HAL_FULLMAC = 2
};

enum WifiHalCaps {
    WIFI_CAP_2G          = 1 << 0,
    WIFI_CAP_5G          = 1 << 1,
    WIFI_CAP_HW_CCMP     = 1 << 2,  // cifra y descifra; sin el, lo hace wifi_core
    WIFI_CAP_HW_CCMP_IV  = 1 << 3,  // ademas pone el la cabecera CCMP al enviar
    WIFI_CAP_FW_4WAY     = 1 << 4,  // fullMAC: el firmware hace el saludo WPA2 (set_pmk)
    WIFI_CAP_MFP         = 1 << 5,  // softMAC: vale para PMF y, con ello, para WPA3
    WIFI_CAP_EXT_AUTH    = 1 << 6,  // fullMAC: autenticacion SAE en el host. Ningun driver la tiene
    WIFI_CAP_HW_SCAN     = 1 << 7,  // softMAC cuyo firmware recorre los canales (scan, scan_abort)
    WIFI_CAP_HW_MGMT     = 1 << 8,  // cifra las tramas de gestion con el bit Protected; recibe la IGTK.
                                    // Sin el, las cifra wifi_core y el driver las envia tal cual
    WIFI_CAP_MFP_HOST_IV = 1 << 9   // con PMF, el contador de datos lo lleva wifi_core (WIFI_TX_HOST_IV)
};

enum WifiBand { WIFI_BAND_2G = 0, WIFI_BAND_5G = 1, WIFI_BAND_COUNT = 2 };

struct WifiChanDef {
    u8 band;            // WifiBand
    u8 primary;         // canal de 20 MHz
    u8 widthMhz;        // 20, 40 u 80
    u8 center;          // canal central del ancho completo
    u8 maxDbm;          // limite del pais
    u8 passive;         // no transmitir hasta oir un punto de acceso (DFS y similares)
};

struct WifiBandCaps {
    bool ht;
    bool vht;           // solo 5 GHz
    u8   maxWidthMhz;   // 20, 40 u 80
    u8   htCap[26];     // cuerpo del elemento HT Capabilities (45)
    u8   vhtCap[12];    // cuerpo del elemento VHT Capabilities (191)
};

struct WifiHalInfo {
    const char* name;
    u8   style;         // WifiHalStyle
    u32  caps;          // WifiHalCaps
    u8   mac[6];
    WifiBandCaps band[WIFI_BAND_COUNT];
};

enum WifiKeyType {
    WIFI_KEY_PAIRWISE = 0,
    WIFI_KEY_GROUP = 1,
    WIFI_KEY_IGTK = 2       // PMF, indice 4 o 5. Al driver solo le llega con WIFI_CAP_HW_MGMT
};

struct WifiKey {
    u8 type;            // WifiKeyType
    u8 index;           // 0 en la de pareja
    u8 len;             // 16 (CCMP-128)
    u8 key[16];
    u8 peer[6];         // BSSID
    u64 rxPn;           // ultimo PN ya usado: solo se aceptan mayores
};

struct WifiBss;             // wifi_frame.h

struct WifiAssocInfo {
    u8 bssid[6];
    u16 aid;
    u16 beaconInterval;
    u8 dtimPeriod;
    bool ht;
    bool vht;
    bool qos;
    WifiChanDef chan;
    u8 rates[16];       // en unidades de 500 kbit/s; bit 7 = basica
    u8 rateCount;
    const WifiBss* bss;     // lo que anuncia el punto de acceso
};

struct WifiScanRequest {
    const WifiChanDef* channels;    // .passive manda por canal
    int channelCount;
    const u8* ssid;                 // red oculta que se busca; NULL si ninguna
    u8 ssidLen;
};

struct WifiConnectRequest {
    u8 bssid[6];
    const u8* ssid;
    u8 ssidLen;
    WifiChanDef chan;
    const u8* rsnIe;                // elemento completo; NULL en redes abiertas
    u32 rsnIeLen;
};

enum WifiTxFlags {
    WIFI_TX_EAPOL     = 1 << 0,     // prioridad y tasa baja
    WIFI_TX_ENCRYPT   = 1 << 1,     // cifrar por hardware con la clave de pareja
    WIFI_TX_GROUP     = 1 << 2,     // destino final de grupo (al AP va en unicast)
    WIFI_TX_HOST_IV   = 1 << 3      // la trama trae cabecera CCMP aunque el chip sepa ponerla
};

// Cada funcion devuelve false si no se pudo encolar o aplicar.
struct WifiHalOps {
    // --- Comunes
    bool (*set_key)(void* drv, const WifiKey* key);     // vaciar antes la cola de envio
    void (*clear_keys)(void* drv);
    // --- softMAC
    bool (*set_channel)(void* drv, const WifiChanDef* chan);
    bool (*set_bssid)(void* drv, const u8 bssid[6]);    // todo ceros: ninguno
    bool (*set_assoc)(void* drv, const WifiAssocInfo* info);    // NULL: se acabo
    bool (*tx_mgmt)(void* drv, const u8* frame, u32 len);
    bool (*tx_data)(void* drv, const u8* frame, u32 len, u32 flags);
    // --- fullMAC, y scan y scan_abort tambien con WIFI_CAP_HW_SCAN
    bool (*scan)(void* drv, const WifiScanRequest* req);
    void (*scan_abort)(void* drv);
    bool (*connect)(void* drv, const WifiConnectRequest* req);
    void (*disconnect)(void* drv, u16 reason);
    bool (*set_pmk)(void* drv, const u8 pmk[32]);       // solo con WIFI_CAP_FW_4WAY
    bool (*tx_eth)(void* drv, const u8* eth, u32 len, u32 flags);
};

// Datos de una trama recibida por un softMAC.
enum WifiRxFlags {
    WIFI_RX_DECRYPTED   = 1 << 0,   // el hardware descifro y comprobo el MIC (y lo quito)
    WIFI_RX_IV_STRIPPED = 1 << 1,   // ademas quito la cabecera CCMP
    WIFI_RX_PN_VALID    = 1 << 2,   // pn trae el numero de paquete de la trama
    WIFI_RX_SAME_MPDU   = 1 << 3    // otra parte del A-MSDU de la trama anterior: mismo PN y secuencia
};

struct WifiRxInfo {
    u8  band;
    u8  channel;
    s8  rssi;           // dBm
    u32 flags;          // WifiRxFlags
    u64 pn;
};

// Block Ack al recibir: el AP manda varias tramas de una vez y las que fallan
// llegan despues; wifi_core las guarda aqui para entregarlas en orden.
static const u32 WIFI_BA_WINDOW   = 32u;        // potencia de 2
static const u32 WIFI_BA_FRAME    = 1600u;      // sin A-MSDU: cabecera, CCMP y 1508
static const int WIFI_BA_SESSIONS = 2;          // TID a la vez; a los demas se les dice que no

struct WifiRxHeld {
    u16 len;            // 0: hueco
    u32 sinceMs;
    WifiRxInfo rx;
    u8  data[WIFI_BA_FRAME];
};

struct WifiRxBa {
    bool on;
    bool started;       // ya llego una trama de la sesion
    u8   tid;
    u8   held;
    u16  head;          // la siguiente que toca entregar
    WifiRxHeld slot[WIFI_BA_WINDOW];
};

struct WifiDriver {
    const WifiHalOps* ops;
    void* ctx;
    WifiHalInfo info;
    // WIFI_BA_SESSIONS, unos 100 KB. Solo de un softMAC cuyo chip confirma los A-MPDU
    // sin que nadie se lo pida; NULL: no se acepta Block Ack.
    WifiRxBa* rxBa;
};

// Un driver mal declarado no se usa: estilo unico, sus operaciones presentes y
// MAC valida.
inline bool WifiHal_Validate(const WifiDriver* d) {
    if (!d || !d->ops || !d->info.name) return false;
    const WifiHalOps& o = *d->ops;
    const WifiHalInfo& i = d->info;
    if (!o.set_key || !o.clear_keys) return false;
    if ((i.caps & (WIFI_CAP_2G | WIFI_CAP_5G)) == 0u) return false;
    if ((i.mac[0] & 1u) != 0u || (i.mac[0] | i.mac[1] | i.mac[2] | i.mac[3] | i.mac[4] | i.mac[5]) == 0u) return false;
    if ((i.caps & WIFI_CAP_HW_CCMP_IV) != 0u && (i.caps & WIFI_CAP_HW_CCMP) == 0u) return false;
    if ((i.caps & (WIFI_CAP_HW_MGMT | WIFI_CAP_MFP_HOST_IV)) != 0u && (i.caps & WIFI_CAP_MFP) == 0u) return false;
    if ((i.caps & WIFI_CAP_HW_SCAN) != 0u && (!o.scan || !o.scan_abort)) return false;
    if (i.style == WIFI_HAL_SOFTMAC) {
        return o.set_channel && o.set_bssid && o.set_assoc && o.tx_mgmt && o.tx_data &&
               (i.caps & (WIFI_CAP_FW_4WAY | WIFI_CAP_EXT_AUTH)) == 0u &&
               // Con PMF el contador tiene que ser uno solo.
               ((i.caps & WIFI_CAP_MFP) == 0u || (i.caps & WIFI_CAP_HW_CCMP_IV) == 0u ||
                (i.caps & (WIFI_CAP_HW_MGMT | WIFI_CAP_MFP_HOST_IV)) != 0u);
    }
    if (i.style == WIFI_HAL_FULLMAC) {
        return (i.caps & WIFI_CAP_MFP) == 0u && o.scan && o.scan_abort && o.connect && o.disconnect && o.tx_eth &&
               ((i.caps & WIFI_CAP_FW_4WAY) == 0u || o.set_pmk);
    }
    return false;
}
