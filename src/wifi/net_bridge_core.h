// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Nucleo del puente Wi-Fi <-> pila de red de la consola: clientes, colas,
// direcciones y enlace. Sin kernel: net_bridge.cpp pone el candado, el DPC y las
// llamadas a los clientes. Hechos y diseno en docs/wifi/NET_BRIDGE.md.
//
// Contexto: P = solo PASSIVE_LEVEL; el resto vale hasta DISPATCH_LEVEL. Ninguna
// funcion espera ni llama a un cliente con el candado tomado.

#include "wifi_bytes.h"

static const u32 NB_MIN_FRAME = 14u;
static const u32 NB_MAX_FRAME = 1514u;      // MTU 1500 mas la cabecera Ethernet
static const u32 NB_PAD_FRAME = 60u;        // minimo que entrega una tarjeta Ethernet
static const u32 NB_QUEUE = 64u;
static const u32 NB_DONE_QUEUE = 256u;
static const int NB_CLIENTS = 16;
static const int NB_GROUPS = 32;
static const u8  NB_NO_CLIENT = 0xFFu;

// Clase de destino, tal como la numera el kernel.
enum NbClass { NB_PROMISCUOUS = 0, NB_UNICAST = 1, NB_ALT_UNICAST = 2, NB_MULTICAST = 3, NB_BROADCAST = 4, NB_CLASSES = 5 };

struct NetBridgeHost {
    void* ctx;
    u32  (*lock)(void* ctx);                // sube a DISPATCH; devuelve el nivel anterior
    void (*unlock)(void* ctx, u32 level);
    void (*kick)(void* ctx);                // que alguien llame pronto a NbCore_Deliver
    void (*wake)(void* ctx);                // hay tramas para NbCore_PopTx
    void (*mark)(void* ctx, void* client, bool attached);       // con el candado tomado
    bool (*joined)(void* ctx, const u8* group);                 // con el candado tomado
    void (*frame)(void* ctx, void* client, u8* eth, u32 len, u8 cls);
    void (*done)(void* ctx, void* client, void* cookie);
    void (*link)(void* ctx, void* client);  // solo desde NbCore_NotifyNext
};

struct NbFrame {
    u16 len;
    u8  cls;
    u8  unused[3];
    u8  data[NB_MAX_FRAME];                 // la cabecera IP queda alineada a 4
};

struct NbFrameQueue {
    NbFrame slot[NB_QUEUE];
    u32 head;
    u32 count;
};

struct NbDone {
    void* cookie;
    u8    client;                           // indice, o NB_NO_CLIENT si ya se atendio
};

enum NbClientState { NB_FREE = 0, NB_IN, NB_GOING };

struct NbClient {
    void* id;
    u32   filter;
    u8    state;
    bool  tellLink;                         // falta avisarle del enlace
    bool  inLink;                           // se le esta avisando ahora
    u32   busy;                             // llamadas en curso (tramas y avisos)
    u32   dones;                            // avisos en cola
};

struct NbGroup {
    u8  mac[6];
    u16 count;
};

struct NbStats {
    u64 txBytes, rxBytes[NB_CLASSES];
    u32 txFrames, txDropped, txOversize;
    u32 rxFrames[NB_CLASSES];
    u32 rxDropped, rxIgnored;               // sin sitio; no eran para la consola
    u32 doneInline;
};

struct NetBridgeCore {
    NetBridgeHost host;
    bool active;                            // la interfaz es nuestra
    bool linkUp;                            // lo que se dice a la consola
    bool linkBusy;                          // hay un aviso de enlace en curso
    bool frameBusy;                         // hay una trama en entrega
    bool delivering;
    bool stackMacKnown;
    u8   stationMac[6];                     // la del adaptador, en el aire
    u8   stackMac[6];                       // la que usa XNet
    int  arriving, leaving;                 // NicAttach y NicDetach en curso
    u32  scanLevel;
    NbClient client[NB_CLIENTS];
    NbGroup  group[NB_GROUPS];
    NbFrameQueue tx, rx;
    NbDone done[NB_DONE_QUEUE];
    u32  doneHead, doneCount;
    NbStats stats;
};

void NbCore_Init(NetBridgeCore* c, const NetBridgeHost* host);
void NbCore_SetMacs(NetBridgeCore* c, const u8 station[6], const u8* stack);    // stack puede ser NULL
void NbCore_Activate(NetBridgeCore* c);     // con el enlace abajo y sin clientes

// --- Clientes
bool NbCore_ScanBegin(NetBridgeCore* c);    // true: candado tomado hasta ScanEnd
void NbCore_ScanAdd(NetBridgeCore* c, void* client, u32 filter);
void NbCore_ScanEnd(NetBridgeCore* c);
void NbCore_ArriveBegin(NetBridgeCore* c);
void NbCore_ArriveEnd(NetBridgeCore* c, void* client, u32 filter);  // NULL: no adoptar
void NbCore_LeaveBegin(NetBridgeCore* c, void* client);
void NbCore_LeaveEnd(NetBridgeCore* c);
// Entrega lo que quede en cola de un cliente que se va. En DISPATCH_LEVEL.
void NbCore_DrainLeaving(NetBridgeCore* c, void* client);
// true: ya nadie lo usa y su hueco queda libre. own*: quien llama esta dentro de
// un aviso de enlace o de una entrega, que por tanto no hay que esperar.
bool NbCore_Gone(NetBridgeCore* c, void* client, bool ownLink, bool ownDelivery);
// Se agoto la espera: olvidarlo, con sus avisos pendientes. No se vuelve a tocar.
void NbCore_Abandon(NetBridgeCore* c, void* client);
int  NbCore_LeavingList(NetBridgeCore* c, void** out, int cap);
void NbCore_Deactivate(NetBridgeCore* c);   // todos los clientes pasan a irse
void NbCore_Group(NetBridgeCore* c, const u8 mac[6], bool add);

// --- Kernel -> Wi-Fi
// false: no es asunto del puente. true: copiada o descartada, y el aviso de fin
// queda en cola.
bool NbCore_Xmit(NetBridgeCore* c, void* client, const u8* eth, u32 len, void* cookie);
u32  NbCore_PopTx(NetBridgeCore* c, u8* out, u32 cap);     // 0: no hay

// --- Wi-Fi -> kernel
bool NbCore_Receive(NetBridgeCore* c, const u8* eth, u32 len);
bool NbCore_Deliver(NetBridgeCore* c, u32 budget);         // true: queda trabajo

// --- Enlace
void NbCore_SetLink(NetBridgeCore* c, bool up);
enum NbNotify { NB_NOTIFY_NONE = 0, NB_NOTIFY_DONE, NB_NOTIFY_LATER };
NbNotify NbCore_NotifyNext(NetBridgeCore* c);              // P

void NbCore_GetStats(NetBridgeCore* c, NbStats* out);
int  NbCore_ClientCount(NetBridgeCore* c);
bool NbCore_HasClient(NetBridgeCore* c, void* client);
