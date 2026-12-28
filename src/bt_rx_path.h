// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "lockfree_port.h"
#include "usb_hci_core.h"
#include <string.h>

// Recepcion Bluetooth: reensambladores (solo los toca el productor, que es el DPC
// de USBD) y anillos SPSC hacia el worker.
//
// Reglas que evitan corromper memoria:
//  - prod solo lo escribe el productor y cons solo el consumidor; nunca se ponen a
//    cero con el otro lado vivo. Un reinicio marca "descartar hasta aqui".
//  - Los reensambladores se reinician siempre en el contexto del productor: ponerlos
//    a cero desde otra CPU mientras Feed extrae un paquete hace negativa la resta
//    "len - total" y el memmove posterior se sale del buffer.

// Con dos o mas enlaces ACL el dongle emite rafagas de eventos HCI; 64 da margen.
static const int    kHciEvtRingCap  = 64;
static const size_t kHciEvtMaxBytes = 260u;
// 64 x 1028 B: ACL de hasta 1024 B de datos sin truncar.
static const int    kAclRxRingCap   = 64;
static const size_t kAclMaxBytes    = HCI_USB_MAX_ACL_PACKET_BYTES;

struct HciEvtSlot {
    u16 len;
    u8  data[kHciEvtMaxBytes];
    u32 stampUs;
};

struct AclRxSlot {
    u16 len;
    u8  data[kAclMaxBytes];
    u32 stampUs;
};

struct BtRxPath {
    HciUsbEvtReassembler evtReasm;
    HciUsbAclReassembler aclReasm;

    HciEvtSlot    evtRing[kHciEvtRingCap];
    volatile LONG evtProd;
    volatile LONG evtCons;
    volatile LONG evtDiscardTo;
    volatile LONG evtDropped;

    AclRxSlot     aclRing[kAclRxRingCap];
    volatile LONG aclProd;
    volatile LONG aclCons;
    volatile LONG aclDiscardTo;
    volatile LONG aclDropped;
    volatile LONG aclBackpressure;
};

// Posicion de lectura efectiva: salta lo que un reinicio mando descartar.
static __forceinline LONG BtRx_Skip(LONG cons, LONG discardTo) {
    return (discardTo - cons) > 0 ? discardTo : cons;
}

// --- Productor (DPC) -------------------------------------------------------

static bool BtRx_PushEvt(BtRxPath& rx, const u8* data, u16 len, u32 stampUs) {
    if (!data || len < 2u || len > kHciEvtMaxBytes) return false;
    const LONG prod = rx.evtProd;
    const LONG cons = LfLoad(&rx.evtCons);
    LF_BARRIER();
    if ((prod - cons) >= kHciEvtRingCap) {
        InterlockedIncrement(&rx.evtDropped);
        return false;
    }
    HciEvtSlot& s = rx.evtRing[prod & (kHciEvtRingCap - 1)];
    memcpy(s.data, data, len);
    s.len = len;
    s.stampUs = stampUs;
    LF_BARRIER();
    InterlockedExchange(&rx.evtProd, prod + 1);
    return true;
}

static bool BtRx_PushAcl(BtRxPath& rx, const u8* data, u16 len, u32 stampUs) {
    if (!data || len == 0u || len > kAclMaxBytes) {
        InterlockedIncrement(&rx.aclDropped);
        return false;
    }
    const LONG prod = rx.aclProd;
    const LONG cons = LfLoad(&rx.aclCons);
    LF_BARRIER();
    if ((prod - cons) >= kAclRxRingCap) {
        // Nunca silencioso: el worker lo registra y frena el Bulk IN.
        InterlockedIncrement(&rx.aclDropped);
        InterlockedExchange(&rx.aclBackpressure, 1);
        return false;
    }
    AclRxSlot& s = rx.aclRing[prod & (kAclRxRingCap - 1)];
    memcpy(s.data, data, len);
    s.len = len;
    s.stampUs = stampUs;
    LF_BARRIER();
    InterlockedExchange(&rx.aclProd, prod + 1);
    return true;
}

// Solo en el contexto del productor, o sin ninguna transferencia de entrada viva.
static void BtRx_ResetFromProducer(BtRxPath& rx) {
    memset(&rx.evtReasm, 0, sizeof(rx.evtReasm));
    memset(&rx.aclReasm, 0, sizeof(rx.aclReasm));
    LF_BARRIER();
    InterlockedExchange(&rx.evtDiscardTo, rx.evtProd);
    InterlockedExchange(&rx.aclDiscardTo, rx.aclProd);
    InterlockedExchange(&rx.aclBackpressure, 0);
}

static __forceinline void BtRx_ClearDropCounters(BtRxPath& rx) {
    InterlockedExchange(&rx.evtDropped, 0);
    InterlockedExchange(&rx.aclDropped, 0);
}

// --- Consumidor (worker) ---------------------------------------------------

static bool BtRx_PopEvt(BtRxPath& rx, u8* out, u16& outLen, u16 cap, u32& stampUs) {
    const LONG cons = BtRx_Skip(rx.evtCons, LfLoad(&rx.evtDiscardTo));
    const LONG prod = LfLoad(&rx.evtProd);
    LF_BARRIER();
    if ((prod - cons) <= 0) {
        InterlockedExchange(&rx.evtCons, cons);
        return false;
    }
    const HciEvtSlot& s = rx.evtRing[cons & (kHciEvtRingCap - 1)];
    u16 len = s.len;
    if (len > cap) len = cap;
    memcpy(out, s.data, len);
    outLen = len;
    stampUs = s.stampUs;
    LF_BARRIER();
    InterlockedExchange(&rx.evtCons, cons + 1);
    return true;
}

static bool BtRx_PopAcl(BtRxPath& rx, u8* out, u16& outLen, u16 cap, u32& stampUs) {
    const LONG cons = BtRx_Skip(rx.aclCons, LfLoad(&rx.aclDiscardTo));
    const LONG prod = LfLoad(&rx.aclProd);
    LF_BARRIER();
    if ((prod - cons) <= 0) {
        InterlockedExchange(&rx.aclCons, cons);
        return false;
    }
    const AclRxSlot& s = rx.aclRing[cons & (kAclRxRingCap - 1)];
    u16 len = s.len;
    if (len > cap) len = cap;
    memcpy(out, s.data, len);
    outLen = len;
    stampUs = s.stampUs;
    LF_BARRIER();
    InterlockedExchange(&rx.aclCons, cons + 1);
    return true;
}

static __forceinline LONG BtRx_AclCount(BtRxPath& rx) {
    return LfLoad(&rx.aclProd) - LfLoad(&rx.aclCons);
}
