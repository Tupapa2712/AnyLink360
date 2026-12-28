// SPDX-License-Identifier: GPL-3.0-or-later
// X10: reiniciar dispositivos (src\dev_restart.h) contra un arbol USB simulado: secuencias,
// plazos, el que no contesta, el que se quita a mitad, la memoria en el mismo hub y dos
// peticiones seguidas.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "dev_restart.h"

static int g_n = 0, g_bad = 0;
#define CK(c) do { ++g_n; if (!(c)) { ++g_bad; printf("FAIL linea %d: %s\n", __LINE__, #c); } } while (0)

enum { B_ETH = 1 << DK_ETH, B_WIFI = 1 << DK_WIFI, B_AUDIO = 1 << DK_AUDIO, B_HID = 1 << DK_HID, B_BT = 1 << DK_BT };

struct Slot {
    int   id;           // nodo; 0 = puerto vacio
    u8    kinds;        // lo que AnyLink toma cuando vuelve
    bool  shared;
    bool  owned;
    u32   backMs;       // lo que tarda en volver; 0 = no vuelve
    bool  ignores;      // el reset no hace nada
    bool  orphan;       // vuelve sin dueno hasta que se ofrece otra vez
    u32   backAt;
    int   resets, offers;
};

class Tree : public DevHost {
public:
    Slot s[8];
    int  nextId, busy, btStarts, btAnswer;
    u32  now, btReadyAt, btTakes;
    Tree() { memset(s, 0, sizeof(s)); nextId = 100; busy = btStarts = 0; btAnswer = 1; now = 1000u; btReadyAt = 0u; btTakes = 4000u; }
    void Put(int port, u8 kinds, u32 backMs) {
        memset(&s[port], 0, sizeof(s[port]));
        s[port].id = ++nextId; s[port].kinds = kinds; s[port].owned = kinds != 0u; s[port].backMs = backMs;
    }
    void Pass(u32 ms) {
        now += ms;
        for (int i = 0; i < 8; ++i) {
            Slot& t = s[i];
            if (t.backAt != 0u && now >= t.backAt) { t.backAt = 0u; t.id = ++nextId; t.owned = !t.orphan; }
        }
    }
    virtual void Look(DevPort& p) {
        const Slot& t = s[p.port];
        p.node = t.id ? reinterpret_cast<void*>(static_cast<size_t>(t.id)) : NULL;
        p.kinds = t.id && t.owned ? t.kinds : 0u;
        p.shared = p.kinds != 0u && t.shared;
    }
    virtual int Scan(DevPort* out, int cap) {
        int n = 0;
        for (u32 i = 0u; i < 8u && n < cap; ++i) {
            DevPort p;
            p.hub = this; p.port = i;
            Look(p);
            if (p.kinds) out[n++] = p;
        }
        return n;
    }
    virtual bool ResetPort(const DevPort& p) {
        if (busy > 0) { --busy; return false; }
        Slot& t = s[p.port];
        CK(t.owned && !t.shared && t.kinds != 0u);      // nunca otra cosa
        ++t.resets;
        if (t.ignores) return true;
        t.id = 0; t.owned = false;
        t.backAt = t.backMs ? now + t.backMs : 0u;
        return true;
    }
    virtual bool Reoffer(const DevPort& p) {
        Slot& t = s[p.port];
        if (t.id == 0) return false;
        ++t.offers; t.owned = true;
        return true;
    }
    virtual int BtStart() {
        if (busy > 0) { --busy; return 0; }
        ++btStarts;
        if (btAnswer > 0) btReadyAt = btTakes ? now + btTakes : 0u;
        return btAnswer;
    }
    virtual bool BtReady() { return btReadyAt != 0u && now >= btReadyAt; }
};

// Devuelve lo que tardo en ms; se rinde al minuto y medio.
static u32 Finish(DevRestart& d, Tree& t) {
    const u32 t0 = t.now;
    while (d.Running() && t.now - t0 < 90000u) { d.Tick(t, t.now); t.Pass(10u); }
    CK(!d.Running());
    for (int i = 0; i < DK_COUNT; ++i) CK(d.out[i] != DEV_WAITING);
    return t.now - t0;
}

int main() {
    static DevRestart zero;     // a cero, sin constructor, como en el plugin
    Tree z;
    CK(!zero.Running());
    zero.Tick(z, 5u);
    CK(zero.Pack() == 0u);

    {   // Todos: uno detras de otro, el Bluetooth el ultimo y nunca dos puertos a la vez.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 600u); t.Put(1, B_WIFI, 900u); t.Put(2, B_AUDIO | B_HID, 500u); t.Put(3, B_HID, 300u); t.Put(4, B_BT, 0u);
        t.Put(5, 0u, 0u);       // memoria en el mismo hub
        const int memory = t.s[5].id;
        d.Begin(DK_ALL);
        CK(d.Running() && d.Pack() == 0x11111u);
        const u32 t0 = t.now;
        while (d.Running() && t.now - t0 < 90000u) {
            d.Tick(t, t.now);
            int away = 0;
            for (int i = 0; i < 6; ++i) if (t.s[i].id == 0) ++away;
            CK(away <= 1 && (t.btStarts == 0 || away == 0));
            t.Pass(10u);
        }
        CK(d.Pack() == 0x33333u);
        CK(t.s[0].resets == 1 && t.s[1].resets == 1 && t.s[3].resets == 1 && t.s[4].resets == 0 && t.btStarts == 1);
        CK(t.s[2].resets == 1);                         // auriculares con botones: una sola vez
        CK(t.s[5].resets == 0 && t.s[5].id == memory);
    }
    {   // Solo uno: los demas ni se miran.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 600u); t.Put(1, B_HID, 600u);
        d.Begin(B_HID); Finish(d, t);
        CK(d.out[DK_HID] == DEV_OK && d.out[DK_ETH] == DEV_IDLE && t.s[0].resets == 0 && t.btStarts == 0);
    }
    {   // No hay ninguno.
        Tree t; DevRestart d;
        t.btAnswer = -1; t.Put(5, 0u, 0u);
        d.Begin(DK_ALL);
        CK(Finish(d, t) < 200u && d.Pack() == 0x22222u && t.s[5].resets == 0);
    }
    {   // Una parte no es de AnyLink (una memoria dentro del mismo dispositivo): no se toca.
        Tree t; DevRestart d;
        t.Put(0, B_WIFI, 500u); t.s[0].shared = true; t.Put(1, B_HID, 500u); t.Put(2, B_HID, 500u); t.s[2].shared = true;
        d.Begin(B_WIFI | B_HID); Finish(d, t);
        CK(d.out[DK_WIFI] == DEV_SHARED && t.s[0].resets == 0);
        CK(d.out[DK_HID] == DEV_SHARED && t.s[1].resets == 1 && t.s[2].resets == 0);
    }
    {   // No vuelve, y el siguiente no se queda sin su turno.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 0u); t.Put(1, B_AUDIO, 500u);
        d.Begin(B_ETH | B_AUDIO);
        const u32 ms = Finish(d, t);
        CK(d.out[DK_ETH] == DEV_NO_ANSWER && d.out[DK_AUDIO] == DEV_OK);
        CK(ms >= DevRestart::kBackMs && ms < DevRestart::kBackMs + 2000u && t.s[0].resets == 1);
    }
    {   // El reset no hace nada: no se dice que esta listo.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 500u); t.s[0].ignores = true;
        d.Begin(B_ETH);
        CK(Finish(d, t) < 4000u && d.out[DK_ETH] == DEV_NO_ANSWER);
    }
    {   // Vuelve sin dueno: se ofrece una vez y ya es de AnyLink.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 400u); t.s[0].orphan = true;
        d.Begin(B_ETH); Finish(d, t);
        CK(d.out[DK_ETH] == DEV_OK && t.s[0].offers == 1 && t.s[0].resets == 1);
    }
    {   // Lo quitan antes de su turno, y otro lo quitan y ponen una memoria en su puerto.
        Tree t; DevRestart d;
        t.Put(0, B_HID, 500u); t.Put(1, B_HID, 500u); t.Put(2, B_HID, 500u);
        d.Begin(B_HID);
        d.Tick(t, t.now); t.Pass(10u);
        t.s[1].id = 0; t.s[1].owned = false;
        t.Put(2, 0u, 0u);
        Finish(d, t);
        CK(d.out[DK_HID] == DEV_OK && t.s[0].resets == 1 && t.s[1].resets == 0 && t.s[2].resets == 0);
    }
    {   // Lo quitan con el reset ya hecho.
        Tree t; DevRestart d;
        t.Put(0, B_WIFI, 2000u);
        d.Begin(B_WIFI);
        for (int i = 0; i < 20; ++i) { d.Tick(t, t.now); t.Pass(10u); }
        t.s[0].backAt = 0u;
        Finish(d, t);
        CK(d.out[DK_WIFI] == DEV_NO_ANSWER && t.s[0].resets == 1);
    }
    {   // El USB esta ocupado: espera su turno, y si no llega se rinde.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 500u); t.busy = 100;
        d.Begin(B_ETH); Finish(d, t);
        CK(d.out[DK_ETH] == DEV_OK && t.s[0].resets == 1);
        t.busy = 1 << 30;
        d.Begin(B_ETH | B_BT);
        CK(Finish(d, t) < 2u * DevRestart::kTurnMs + 500u && d.Pack() == (0x5u | 0x50000u) && t.s[0].resets == 1);
    }
    {   // Adaptador doble: el Wi-Fi vuelve con el Bluetooth, con un solo reinicio.
        Tree t; DevRestart d;
        t.Put(0, B_WIFI | B_BT, 500u);
        d.Begin(B_WIFI); Finish(d, t);
        CK(d.out[DK_WIFI] == DEV_OK && t.btStarts == 1 && t.s[0].resets == 0);
        d.Begin(DK_ALL); Finish(d, t);
        CK(d.out[DK_WIFI] == DEV_OK && d.out[DK_BT] == DEV_OK && t.btStarts == 2);
    }
    {   // El adaptador Bluetooth no vuelve a estar listo.
        Tree t; DevRestart d;
        t.btTakes = 0u;
        d.Begin(B_BT);
        const u32 ms = Finish(d, t);
        CK(d.out[DK_BT] == DEV_NO_ANSWER && ms >= DevRestart::kBtMs && ms < DevRestart::kBtMs + 1000u && t.btStarts == 1);
    }
    {   // Dos peticiones seguidas: la segunda empieza limpia.
        Tree t; DevRestart d;
        t.Put(0, B_ETH, 500u);
        d.Begin(B_ETH); Finish(d, t);
        d.Begin(B_ETH); CK(d.out[DK_ETH] == DEV_WAITING); Finish(d, t);
        CK(d.out[DK_ETH] == DEV_OK && t.s[0].resets == 2);
        d.Begin(0u); CK(!d.Running());
    }
    {   // El reloj da la vuelta.
        Tree t; DevRestart d;
        t.now = 0xFFFFFF00u; t.btAnswer = -1; t.Put(0, B_ETH, 0u); t.s[0].ignores = true;
        d.Begin(B_ETH);
        u32 ms = 0u;
        while (d.Running() && ms < 20000u) { d.Tick(t, t.now); t.now += 10u; ms += 10u; }
        CK(d.out[DK_ETH] == DEV_NO_ANSWER && ms < 4000u);
    }
    // Que se puede reiniciar: nunca un hub, una memoria ni un arbol que no cuadra.
    CK(DevPort_MayReset(0xFFu, false, true, false, B_ETH));
    CK(!DevPort_MayReset(0x08u, false, true, false, B_WIFI) && !DevPort_MayReset(0x09u, false, true, false, B_HID));
    CK(!DevPort_MayReset(0u, true, true, false, B_HID) && !DevPort_MayReset(0u, false, false, false, B_HID));
    CK(!DevPort_MayReset(0u, false, true, true, B_HID) && !DevPort_MayReset(0u, false, true, false, 0u));

    printf("test_dev_restart: %d comprobaciones, %d fallos\n", g_n, g_bad);
    return g_bad ? 1 : 0;
}
