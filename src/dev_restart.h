// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// "Reiniciar dispositivos" y el cierre antes de reiniciar la consola. Logica pura: quien
// toca el USB es usb_bt_driver.cpp (el unico hilo con el reset serializado) y las pruebas
// ponen un arbol simulado. Un puerto cada vez, y solo los que AnyLink tiene reclamados.

#include "bt_chipset_db.h"

enum DevKind { DK_ETH = 0, DK_WIFI, DK_AUDIO, DK_HID, DK_BT, DK_COUNT };
static const u32 DK_ALL = (1u << DK_COUNT) - 1u;

enum DevOutcome {
    DEV_IDLE = 0,       // no se ha pedido
    DEV_WAITING,
    DEV_ABSENT,         // no hay ninguno que lleve AnyLink
    DEV_OK,             // salio del bus y ha vuelto
    DEV_SHARED,         // tambien lleva algo que no es de AnyLink (una memoria): no se toca
    DEV_NO_ANSWER       // no volvio a tiempo: hay que desenchufarlo
};

enum DevBlock { DEV_FREE = 0, DEV_BLOCK_CLOUD, DEV_BLOCK_UPDATE, DEV_BLOCK_BOOT };

struct DevPort {
    void* hub;
    void* node;
    u32   port;
    u8    kinds;        // bits 1 << DevKind de lo que AnyLink tiene en ese puerto
    bool  shared;
};

#ifdef _XBOX
#pragma optimize("s", on)    // frio: importa el tamano
#endif

// Lo que hay en un nodo del arbol. Los hubs nunca son destino; tampoco una memoria, ni un
// dispositivo del que la consola u otro programa tenga una parte.
inline bool DevPort_MayReset(u8 devClass, bool isHub, bool treeOk, bool foreignPart, u8 kinds) {
    return kinds != 0u && !isHub && treeOk && !foreignPart && devClass != 0x08u && devClass != 0x09u;
}

class DevHost {
public:
    virtual int  Scan(DevPort* out, int cap) = 0;   // puertos con algo de AnyLink
    virtual void Look(DevPort& p) = 0;              // node, kinds y shared de ese puerto, ahora
    virtual bool ResetPort(const DevPort& p) = 0;       // false: ahora no se puede, repetir
    virtual bool Reoffer(const DevPort& p) = 0;     // volvio y nadie lo tomo
    virtual int  BtStart() = 0;                     // 1 en marcha, 0 repetir, -1 no hay
    virtual bool BtReady() = 0;
};

struct DevRestart {
    enum {
        kPorts = 8,
        kTurnMs = 6000,     // el USB esta ocupado
        kIgnoredMs = 3000,  // sigue ahi como si nada: el reset no hizo efecto
        kReofferMs = 2500,
        kBackMs = 9000,
        kBtMs = 35000       // con firmware y un ciclo de recuperacion propio
    };
    u8      out[DK_COUNT];
    u32     todo;           // bits que faltan
    u32     withBt;         // Wi-Fi de un adaptador doble: vuelve con el Bluetooth
    int     kind;           // el que esta en marcha; DK_COUNT = ninguno
    DevPort port[kPorts], done[kPorts];
    u8      doneOut[kPorts];
    int     ports, at, dones;
    bool    active;         // a cero, sin constructor
    bool    sent, gone, offered;
    u32     sinceMs;

    void Clear() { memset(this, 0, sizeof(*this)); kind = DK_COUNT; }
    bool Running() const { return active; }

    void Begin(u32 mask) {
        Clear();
        todo = mask & DK_ALL;
        active = todo != 0u;
        for (int i = 0; i < DK_COUNT; ++i) if (todo & (1u << i)) out[i] = DEV_WAITING;
    }

    // Cuatro bits por tipo.
    u32 Pack() const {
        u32 v = 0u;
        for (int i = 0; i < DK_COUNT; ++i) v |= static_cast<u32>(out[i]) << (i * 4);
        return v;
    }

    void Tick(DevHost& h, u32 now) {
        if (!active) return;
        Step(h, now);
        active = todo != 0u || kind != DK_COUNT;
    }

private:
    // Una sola llamada cada una: en linea ocupan menos.
    __forceinline void Step(DevHost& h, u32 now) {
        if (kind == DK_COUNT) {
            kind = 0;
            while ((todo & (1u << kind)) == 0u) ++kind;
            todo &= ~(1u << kind);
            ports = at = 0;
            Next(now);
            if (kind != DK_BT && !Collect(h)) return;
        }
        if (kind == DK_BT) TickBt(h, now);
        else TickPort(h, now);
    }

    void Next(u32 now) { sent = gone = offered = false; sinceMs = now; }
    void Merge(u8 what) { if (out[kind] == DEV_WAITING || what > out[kind]) out[kind] = what; }

    // false: no queda nada que hacer con este tipo.
    __forceinline bool Collect(DevHost& h) {
        DevPort all[kPorts];
        const int n = h.Scan(all, kPorts);
        for (int i = 0; i < n; ++i) {
            if ((all[i].kinds & (1u << kind)) == 0u) continue;
            int seen = 0;
            while (seen < dones && (done[seen].hub != all[i].hub || done[seen].port != all[i].port)) ++seen;
            if (seen < dones) Merge(doneOut[seen]);     // unos auriculares con botones: ya se reiniciaron
            else if (all[i].shared) Merge(DEV_SHARED);
            else if (all[i].kinds & (1u << DK_BT)) withBt |= 1u << kind;
            else port[ports++] = all[i];
        }
        if (ports != 0) return true;
        if (withBt & (1u << kind)) todo |= 1u << DK_BT;
        else if (out[kind] == DEV_WAITING) out[kind] = DEV_ABSENT;
        kind = DK_COUNT;
        return false;
    }

    void PortDone(u8 what, u32 now) {
        Merge(what);
        if (dones < kPorts) { done[dones] = port[at]; doneOut[dones++] = what; }
        Next(now);
        if (++at < ports) return;
        if (withBt & (1u << kind)) todo |= 1u << DK_BT;
        kind = DK_COUNT;
    }

    __forceinline void TickPort(DevHost& h, u32 now) {
        DevPort& p = port[at];
        DevPort cur = p;
        h.Look(cur);
        const bool ours = (cur.kinds & (1u << kind)) != 0u;
        const u32 ms = now - sinceMs;
        if (!sent) {
            // Se mira justo antes: en ese puerto puede haber ya otra cosa.
            if (!ours || cur.node != p.node) PortDone(DEV_ABSENT, now);
            else if (cur.shared) PortDone(DEV_SHARED, now);
            else if (h.ResetPort(p)) { sent = true; sinceMs = now; }
            else if (ms >= kTurnMs) PortDone(DEV_NO_ANSWER, now);
            return;
        }
        if (!ours || cur.node != p.node) gone = true;
        if (gone && ours) PortDone(DEV_OK, now);
        else if (!gone && ms >= kIgnoredMs) PortDone(DEV_NO_ANSWER, now);
        else if (ms >= kBackMs) PortDone(DEV_NO_ANSWER, now);
        else if (!ours && !offered && ms >= kReofferMs) offered = h.Reoffer(p);
    }

    __forceinline void TickBt(DevHost& h, u32 now) {
        const u32 ms = now - sinceMs;
        u8 what = DEV_WAITING;
        if (!sent) {
            const int r = h.BtStart();
            if (r > 0) { sent = true; sinceMs = now; return; }
            if (r < 0) what = DEV_ABSENT;
            else if (ms >= kTurnMs) what = DEV_NO_ANSWER;
        } else if (h.BtReady()) {
            what = DEV_OK;
        } else if (ms >= kBtMs) {
            what = DEV_NO_ANSWER;
        }
        if (what == DEV_WAITING) return;
        for (int i = 0; i < DK_COUNT; ++i) {
            if (i != DK_BT && (withBt & (1u << i)) == 0u) continue;
            if (out[i] == DEV_WAITING || what > out[i]) out[i] = what;
        }
        withBt = 0u;
        kind = DK_COUNT;
    }
};

#ifdef _XBOX
#pragma optimize("", on)
#endif

// Cierre antes de reiniciar la consola. El Manager espera esto como mucho y reinicia igual.
static const u32 DEV_CLOSE_WAIT_MS = 3500u;
static const u32 DEV_CLOSE_LINKS_MS = 900u;     // lo que se espera a que contesten los mandos
static const u32 DEV_CLOSE_HOLD_MS = 15000u;    // si el reinicio no llega, el Bluetooth vuelve solo
static const u32 DEV_BUSY_MAX_MS = 15000u;      // caduca: el Manager lo renueva mientras copia
