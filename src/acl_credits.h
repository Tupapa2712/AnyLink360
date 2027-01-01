// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include <string.h>

// Paquetes ACL en vuelo hacia el adaptador, por enlace y en total. El adaptador
// tiene pocos buffers (4-8) compartidos por todos los enlaces: si la cuenta se pone a
// cero con paquetes de otro enlace pendientes, se envia de mas y su firmware puede
// caerse; si un enlace se va sin devolver los suyos, los demas se quedan sin turno.
//
// Un paquete solo sale de la cuenta por: Number_Of_Completed_Packets de su enlace, la
// desconexion de ese enlace, un envio que no llego al adaptador, HCI_Reset o un evento
// perdido (con indicios a los 1,2 s; sin ellos, pasado el limite de supervision).
struct AclCredits {
    enum { kMaxLinks = 12 };
    enum { kHintMs = 1200, kNoHintMs = 21000 }; // supervision del enlace: 20 s

    struct Link {
        bool used;
        bool rxAfterTx;   // el otro lado contesto despues del ultimo envio
        u16  handle;
        u16  inFlight;
        u32  waitMs;
    };

    Link link[kMaxLinks + 1]; // la ultima junta los enlaces que no caben
    u16  total;
    u32  completed;
    u32  recovered;
    u32  unknownHandle;
    bool lossHint;            // se perdio algun evento: vale el plazo corto
    bool lossy;               // el adaptador se come eventos: plazo corto siempre

    void ResetAll() {
        memset(this, 0, sizeof(*this));
    }

    int Find(u16 handle) const {
        for (int i = 0; i < kMaxLinks; ++i) {
            if (link[i].used && link[i].handle == handle) return i;
        }
        return -1;
    }

    int FindFree() const {
        int i = 0;
        while (i < kMaxLinks && link[i].used) ++i;
        return i;
    }

    void Release(Link& l, u16 n) {
        if (n > l.inFlight) n = l.inFlight;
        l.inFlight = static_cast<u16>(l.inFlight - n);
        total = (n < total) ? static_cast<u16>(total - n) : 0u;
        l.waitMs = 0u;
    }

    void OnSent(u16 handle) {
        int i = Find(handle);
        if (i < 0) {
            i = FindFree();
            if (i < kMaxLinks) memset(&link[i], 0, sizeof(link[i]));
            link[i].used = true;
            link[i].handle = (i < kMaxLinks) ? handle : 0xFFFFu;
        }
        Link& l = link[i];
        if (l.inFlight == 0u) l.waitMs = 0u;
        ++l.inFlight;
        ++total;
        l.rxAfterTx = false;
    }

    void OnCompleted(u16 handle, u16 count) {
        completed += count;
        const int i = Find(handle);
        if (i >= 0) {
            Release(link[i], count);
        } else if (link[kMaxLinks].inFlight > 0u) {
            Release(link[kMaxLinks], count);
        } else if (count > 0u && total > 0u) {
            ++unknownHandle; // no se quita a otro enlace; se acorta su espera
            lossHint = true;
        }
    }

    // Enlace nuevo: solo se limpia lo que quedara de ese mismo handle.
    void LinkOpened(u16 handle) { LinkClosed(handle); }

    void LinkClosed(u16 handle) {
        const int i = Find(handle);
        if (i < 0) return;
        Release(link[i], link[i].inFlight);
        link[i].used = false;
    }

    // El paquete no llego a salir hacia el adaptador.
    void OnDropped(u16 handle) {
        const int i = Find(handle);
        if (i >= 0) Release(link[i], 1u);
    }

    void NoteRx(u16 handle) {
        const int i = Find(handle);
        if (i >= 0 && link[i].inFlight > 0u) link[i].rxAfterTx = true;
    }

    // En modo estricto avisa del atasco sin dar por completados los paquetes.
    u16 Tick(u32 ms, u16& outHandle, bool recover = true) {
        u16 got = 0u;
        for (int i = 0; i <= kMaxLinks; ++i) {
            Link& l = link[i];
            if (l.inFlight == 0u) {
                l.waitMs = 0u;
                continue;
            }
            l.waitMs += ms;
            const bool hint = recover && (lossy || lossHint || l.rxAfterTx);
            if (l.waitMs < static_cast<u32>(hint ? kHintMs : kNoHintMs)) continue;
            outHandle = l.handle;
            if (!recover) return l.inFlight;
            if (!hint) lossy = true;
            got = static_cast<u16>(got + l.inFlight);
            recovered += l.inFlight;
            Release(l, l.inFlight);
        }
        if (total == 0u) lossHint = false;
        return got;
    }
};
