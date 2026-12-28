// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "lockfree_port.h"

// Cola de llamadas USBD: varios hilos escriben, el DPC de USBD lee. Entry debe tener
// un primer campo "volatile LONG ready". Una entrada sin leer nunca se pisa: si no
// hay hueco se devuelve FULL y quien llama decide.

enum UsbdCallPost {
    USBD_CALL_OK = 0,
    USBD_CALL_FULL,   // no hay hueco: despertar al DPC y reintentar
    USBD_CALL_RACE    // otro hilo se llevo el hueco: reintentar ya
};

template <class Entry, unsigned int Cap>
struct UsbdCallRing {
    Entry                  slots[Cap];
    volatile LONG          head;
    volatile unsigned int  tail;
    volatile LONG          dropped;    // llamadas perdidas por cola llena
    volatile LONG          highWater;

    UsbdCallPost TryPost(const Entry& in) {
        const LONG h = LfLoad(&head);
        const unsigned int used = static_cast<unsigned int>(h) - tail;
        if (used >= Cap) return USBD_CALL_FULL;
        Entry& c = slots[static_cast<unsigned int>(h) & (Cap - 1u)];
        if (LfLoad(&c.ready) != 0) return USBD_CALL_FULL;
        if (InterlockedCompareExchange(&head, h + 1, h) != h) return USBD_CALL_RACE;
        c.op = in.op;
        c.node = in.node;
        c.trb = in.trb;
        c.tag = in.tag;
        c.gen = in.gen;
        c.request = in.request;
        LF_BARRIER();
        InterlockedExchange(&c.ready, 1);
        if (static_cast<LONG>(used + 1u) > highWater) {
            InterlockedExchange(&highWater, static_cast<LONG>(used + 1u));
        }
        return USBD_CALL_OK;
    }

    // Un solo consumidor.
    bool TryPop(Entry& out) {
        if (tail == static_cast<unsigned int>(LfLoad(&head))) return false;
        Entry& c = slots[tail & (Cap - 1u)];
        if (LfLoad(&c.ready) == 0) return false;
        LF_BARRIER();
        out.op = c.op;
        out.node = c.node;
        out.trb = c.trb;
        out.tag = c.tag;
        out.gen = c.gen;
        out.request = c.request;
        LF_BARRIER();
        InterlockedExchange(&c.ready, 0);
        LF_BARRIER();
        tail = tail + 1u;
        return true;
    }
};
