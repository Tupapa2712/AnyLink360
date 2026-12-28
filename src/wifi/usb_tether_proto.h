// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Movil compartiendo su conexion por USB: que interfaz es y como van las tramas.
// Logica pura, sin USBD. Fuentes: Microsoft RNDIS (documentacion publica de Windows
// Drivers), USB CDC 1.2, CDC-ECM 1.2 y CDC-NCM 1.0 de USB-IF.
//
// Todo lo que entra viene de un aparato ajeno: cada longitud y cada desplazamiento se
// comprueba restando de lo que queda, nunca sumando, para que un valor de 32 bits
// enorme no de la vuelta.

#include "wifi_bytes.h"

enum TetherKind { TETHER_NONE = 0, TETHER_RNDIS, TETHER_NCM, TETHER_ECM };

static const u32 TETHER_RX_BYTES   = 16384u;    // una transferencia de recepcion
static const u32 TETHER_TX_BYTES   = 2048u;     // una trama de envio con su cabecera
static const u32 TETHER_CTL_BYTES  = 1024u;
static const u32 TETHER_MAX_FRAME  = 1514u;
static const u32 TETHER_BULK_PKT   = 512u;

struct TetherInfo {
    u8  kind;           // TetherKind
    u8  ctrlIf;
    u8  dataIf;
    u8  dataAlt;        // alternativa que tiene los endpoints
    u8  intrIn;         // endpoint de avisos de la interfaz de control
    u8  bulkIn, bulkOut;
    u8  macString;      // CDC: numero de la cadena con la MAC
    u16 maxPkt;
};

const char* Tether_KindName(u8 kind);

// Clase, subclase y protocolo exactos de una interfaz de control de red.
u8 Tether_KindOf(u8 cls, u8 sub, u8 proto);

// p: descriptor de la interfaz de control seguido del resto de su configuracion, hasta
// len bytes. Exige alternativa 0, su endpoint de avisos y, detras, la interfaz de datos
// CDC con un endpoint bulk de entrada y otro de salida.
bool Tether_ParseInterface(const u8* p, u32 len, TetherInfo* out);

// Cadena USB (UTF-16) con doce cifras hexadecimales. false: no es una MAC de equipo.
bool Tether_ParseMacString(const u8* d, u32 len, u8 mac[6]);
bool Tether_MacOk(const u8* mac);

// --- RNDIS: mensajes de control -----------------------------------------------
static const u32 RNDIS_OID_PACKET_FILTER = 0x0001010Eu;
static const u32 RNDIS_OID_MEDIA_STATUS  = 0x00010114u;
static const u32 RNDIS_OID_PERMANENT_MAC = 0x01010101u;
// Dirigidas, multicast y broadcast.
static const u32 RNDIS_FILTER = 0x01u | 0x02u | 0x04u | 0x08u;

u32 Rndis_BuildInitialize(u8* out, u32 cap, u32 id);
u32 Rndis_BuildQuery(u8* out, u32 cap, u32 id, u32 oid);
u32 Rndis_BuildSet32(u8* out, u32 cap, u32 id, u32 oid, u32 value);
u32 Rndis_BuildHalt(u8* out, u32 cap, u32 id);
u32 Rndis_BuildKeepaliveAnswer(u8* out, u32 cap, u32 id);

enum RndisReplyKind {
    RNDIS_NOTHING = 0,      // vacio, cortado o de otra peticion
    RNDIS_DONE,             // la respuesta que se esperaba, con exito
    RNDIS_REFUSED,          // la respuesta que se esperaba, con error
    RNDIS_KEEPALIVE,        // el movil pregunta si seguimos: hay que contestar con id
    RNDIS_LINK_UP,
    RNDIS_LINK_DOWN
};
struct RndisReply {
    u32 id;
    u32 status;
    const u8* data;         // consulta: valor pedido
    u32 dataLen;
    u32 maxTransfer;        // inicio: lo mas que admite por transferencia
};
// sent: mensaje que se envio (2 inicio, 4 consulta, 5 ajuste); id: su numero.
u8 Rndis_ParseReply(const u8* p, u32 len, u32 sent, u32 id, RndisReply* out);

// --- NCM: parametros -----------------------------------------------------------
struct NcmParams {
    u32 inMax, outMax;
    u16 divisor, remainder, align;
    bool has32;             // tambien admite bloques de 32 bits: hay que elegir los de 16
};
bool Ncm_ParseParams(const u8* p, u32 len, NcmParams* out);

// --- Tramas ----------------------------------------------------------------------
// Entrega cada trama Ethernet de una transferencia recibida. Devuelve cuantas; *bad
// suma lo que no cuadra. Lo valido que hubiera antes de un fallo se entrega.
typedef void (*TetherFrameFn)(void* ctx, const u8* eth, u32 len);
u32 Tether_Unpack(u8 kind, const u8* p, u32 len, TetherFrameFn fn, void* ctx, u32* bad);

// Una trama en una transferencia, lista para enviar. Nunca deja un multiplo exacto de
// 512, que pediria un paquete vacio detras. 0: no cabe o no es una trama.
u32 Tether_Pack(u8 kind, const NcmParams* ncm, u16 seq, const u8* eth, u32 len, u8* out, u32 cap);

// --- Arranque ----------------------------------------------------------------------
// Conversacion con el movil por el endpoint de control, sin saber de USBD.
struct TetherIo {
    void* ctx;
    // Peticion de control. Lo que no llegue de una lectura queda a cero en buf.
    bool (*control)(void* ctx, u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len);
    bool (*nap)(void* ctx, u32 ms);     // false: hay que dejarlo
};
struct TetherLink {
    TetherInfo info;
    NcmParams  ncm;
    u8   mac[6];            // la que debe usar la consola
    u32  nextId;
    u32  txMax;             // lo mas que admite el movil por transferencia
    bool up;                // el movil dice que hay conexion (RNDIS; en CDC siempre)
    int  misses;            // preguntas seguidas sin respuesta
};
// scratch: TETHER_CTL_BYTES. Devuelve NULL si todo fue bien, o que fallo.
const char* Tether_Start(TetherLink* l, const TetherInfo* info, const TetherIo* io, u8* scratch);
// Cada pocos segundos. false: el movil ha dejado de contestar.
bool Tether_Alive(TetherLink* l, const TetherIo* io, u8* scratch);
void Tether_Stop(TetherLink* l, const TetherIo* io, u8* scratch);
