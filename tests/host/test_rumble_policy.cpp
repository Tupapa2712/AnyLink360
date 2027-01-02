// SPDX-License-Identifier: GPL-3.0-or-later
// Politica de vibracion con reloj simulado: reintento creciente con tope, parada que
// siempre llega, mando mudo que no frena a los demas y reenvio por Bluetooth.
#include "x12a_test.h"
#include "src/rumble_proto.h"

struct Pad {
    int  submits, cancels, delivered;
    bool inFlight, cancelled;
    u8   via;
    u32  dueMs;
    int  mode;       // 0 acepta, 1 STALL, 2 no contesta nunca, 3 no se deja encolar
    int  slowCancel; // ms que tarda USBD en devolver un TRB cancelado
    RumbleStep last;
    u32  submitMs[4096];
    u16  onL, onR;   // lo que el mando tiene en marcha
};
static u32 g_now = 0;

static int Submit(void* c, const RumbleStep& st) {
    Pad& p = *static_cast<Pad*>(c);
    CHECK(!p.inFlight); // un TRB nunca se reutiliza en vuelo
    if (p.submits < 4096) p.submitMs[p.submits] = g_now;
    ++p.submits;
    if (p.mode == 3) return -1;
    p.inFlight = true;
    p.cancelled = false;
    p.via = st.via;
    p.last = st;
    p.dueMs = g_now + 4u;
    return 1;
}
static int Poll(void* c, u8 via) {
    Pad& p = *static_cast<Pad*>(c);
    CHECK(p.via == via);
    if (p.cancelled) {
        if (static_cast<int>(g_now - p.dueMs) < 0) return 0;
        p.inFlight = false;
        return -1;
    }
    if (p.mode == 2 || static_cast<int>(g_now - p.dueMs) < 0) return 0;
    p.inFlight = false;
    if (p.mode == 1) return -1;
    ++p.delivered;
    if (p.last.len == 8u) { p.onL = p.last.data[3]; p.onR = p.last.data[4]; }
    return 1;
}
static void Cancel(void* c, u8) {
    Pad& p = *static_cast<Pad*>(c);
    ++p.cancels;
    p.cancelled = true;
    p.dueMs = g_now + p.slowCancel;
}

struct Slot {
    UsbRumble q;
    Pad pad;
    u8  proto, dirty, seq;
    u16 l, r;
    u8  pl;
};
static void Init(Slot& s, u8 proto, int mode = 0) {
    memset(&s, 0, sizeof(s));
    s.q.Reset();
    s.proto = proto;
    s.pad.mode = mode;
}
static void Ask(Slot& s, u16 l, u16 r) { s.l = l; s.r = r; s.dirty = 1u; }

// El mismo orden que ServiceSlotRumble de usb_hid.cpp.
static UsbRumble::Event Service(Slot& s) {
    const RumbleIo io = { &s.pad, Submit, Poll, Cancel };
    UsbRumble::Event ev = s.q.Pump(io, g_now);
    if (ev != UsbRumble::kNothing || s.q.Busy()) return ev;
    if (s.dirty) { s.dirty = 0u; s.q.want = 1u; }
    if (!s.q.Due(g_now, s.l, s.r, s.pl, Rumble_UsbTiming(s.proto, false))) return ev;
    RumbleBuild b;
    memset(&b, 0, sizeof(b));
    b.proto = s.proto; b.hasOut = 1u; b.left = s.l; b.right = s.r; b.player = s.pl;
    b.playerChanged = (s.pl != s.q.player) ? 1u : 0u;
    b.outBits = 64u; b.gcMask = 1u; b.seq = &s.seq;
    if (!Rumble_BuildUsb(b, s.q.plan)) return ev;
    s.q.Start(g_now, s.l, s.r, s.pl);
    return s.q.Pump(io, g_now);
}
static void Run(Slot& s, u32 ms) {
    for (u32 t = 0; t < ms; t += 10u) { Service(s); g_now += 10u; }
}

static void TestUsb(u32 t0) {
    static Slot s;
    g_now = t0;
    // Camino normal: LED la primera vez, vibracion, reenvio a los 450 ms y parada.
    Init(s, RUMBLE_XINPUT);
    Ask(s, 0, 0);
    Run(s, 100);
    CHECK(s.pad.submits == 2 && s.pad.delivered == 2); // LED + parada, como antes
    Ask(s, 0x8000, 0x4000);
    Run(s, 1000);
    CHECK(s.pad.onL == 0x80 && s.pad.onR == 0x40);
    CHECK(s.pad.submits == 5); // 1 + 2 reenvios
    Ask(s, 0, 0);
    Run(s, 30);
    CHECK(s.pad.onL == 0 && s.pad.onR == 0 && !s.q.OwesStop());
    const int quiet = s.pad.submits;
    Run(s, 5000);
    CHECK(s.pad.submits == quiet); // parado no se reenvia

    // Minimo de 50 ms entre fuerzas; la parada no espera.
    Init(s, RUMBLE_XINPUT_HID);
    Ask(s, 100u << 8, 0); Run(s, 20);
    CHECK(s.pad.submits == 1);
    Ask(s, 200u << 8, 0); Run(s, 20);
    CHECK(s.pad.submits == 1);
    Ask(s, 0, 0); Run(s, 20);
    CHECK(s.pad.submits == 2 && s.pad.onL == 0);

    // HID generico: nada hasta que el juego vibre (Hitbox, PCB DInput).
    Init(s, RUMBLE_XINPUT_HID);
    Ask(s, 0, 0); s.pl = 2; Run(s, 3000);
    CHECK(s.pad.submits == 0);

    // STALL: espera creciente con tope y sin rendirse.
    Init(s, RUMBLE_XINPUT_HID, 1);
    Ask(s, 0x8000, 0x8000);
    Run(s, 60000);
    CHECK(s.pad.submits >= 10 && s.pad.submits <= 16);
    u32 prev = 0;
    for (int i = 1; i < s.pad.submits; ++i) {
        const u32 gap = s.pad.submitMs[i] - s.pad.submitMs[i - 1];
        CHECK(gap >= 100u && gap <= 8000u + 40u);
        CHECK(gap + 40u >= prev);
        prev = gap;
    }
    CHECK(prev >= 8000u);
    // El juego insiste en cada vuelta: no hay tormenta.
    const int before = s.pad.submits;
    for (int i = 0; i < 1000; ++i) { Ask(s, static_cast<u16>(0x8000 + i), 0); Run(s, 10); }
    CHECK(s.pad.submits - before <= 3);
    // Pide parar justo cuando el mando vuelve: llega antes de 1,1 s y no se repite.
    Ask(s, 0, 0);
    s.pad.mode = 0;
    s.pad.onL = 9;
    Run(s, 1100);
    CHECK(s.pad.onL == 0 && !s.q.OwesStop() && s.q.fails == 0);
    // Y despues vibra a la primera, sin espera heredada.
    Ask(s, 0x4000, 0); Run(s, 20);
    CHECK(s.pad.onL == 0x40);

    // La parada falla durante 30 s: se reintenta, como mucho una vez por segundo.
    s.pad.mode = 1;
    Ask(s, 0, 0);
    const int st0 = s.pad.submits;
    Run(s, 30000);
    CHECK(s.pad.submits - st0 >= 25 && s.pad.submits - st0 <= 36);
    s.pad.mode = 0;
    Run(s, 1100);
    CHECK(s.pad.onL == 0 && !s.q.OwesStop());

    // Parada que nadie necesita en un mando que falla siempre: se deja.
    Init(s, RUMBLE_XINPUT, 1);
    Ask(s, 0, 0);
    Run(s, 60000);
    CHECK(s.pad.submits <= UsbRumble::kIdleTries * 2);
    CHECK(s.q.want == 0u);
    s.pad.mode = 0;
    Ask(s, 0x9000, 0); Run(s, 1100); // pero si el juego vibra, se vuelve a intentar
    CHECK(s.pad.onL == 0x90);

    // LED rechazado: la vibracion sale igual.
    Init(s, RUMBLE_XINPUT, 1);
    Ask(s, 0x7000, 0);
    Service(s); g_now += 10u;
    s.pad.mode = 1; Service(s);
    s.pad.mode = 0; g_now += 10u; Service(s);
    CHECK(s.pad.onL == 0x70 && s.q.fails == 0);

    // No encolable: tambien con espera.
    Init(s, RUMBLE_XINPUT_HID, 3);
    Ask(s, 0x7000, 0); Run(s, 10000);
    CHECK(s.pad.submits >= 5 && s.pad.submits <= 9);

    // El juego cambia de idea con un envio en vuelo: gana lo ultimo.
    Init(s, RUMBLE_XINPUT_HID);
    Ask(s, 0x5000, 0); Service(s);
    CHECK(s.pad.inFlight);
    Ask(s, 0, 0);
    Run(s, 60);
    CHECK(s.pad.onL == 0 && !s.q.OwesStop() && s.pad.delivered == 2);

    // Switch: 30 ms de minimo, tambien para la parada, y refresco de 50 ms.
    Init(s, RUMBLE_SWITCH);
    Ask(s, 0x8000, 0x8000); Run(s, 1000);
    CHECK(s.pad.submits >= 16 && s.pad.submits <= 21);
    for (int i = 0; i < 100; ++i) { Ask(s, static_cast<u16>(i << 8), 0); Run(s, 10); }
    Ask(s, 0, 0); Run(s, 100);
    for (int i = 1; i < s.pad.submits; ++i) CHECK(s.pad.submitMs[i] - s.pad.submitMs[i - 1] >= 30u);
    CHECK(!s.q.OwesStop());
}

// PS4 y PS5: interrupt OUT y, solo si falla, SET_REPORT.
static void TestFallback() {
    static Slot s;
    Init(s, RUMBLE_PS4);
    Ask(s, 0x8000, 0); Run(s, 30);
    CHECK(s.pad.submits == 1 && s.pad.last.via == RUMBLE_VIA_INT && s.q.fails == 0);
    Init(s, RUMBLE_PS4, 1);
    Ask(s, 0x8000, 0);
    Service(s); g_now += 10u; Service(s);
    CHECK(s.pad.submits == 2 && s.pad.last.via == RUMBLE_VIA_CTRL && s.pad.last.wValue == 0x0205u);
    s.pad.mode = 0; g_now += 10u;
    CHECK(Service(s) == UsbRumble::kDelivered && s.q.fails == 0);
}

// Un mando que no contesta ocupa su propia maquina: ninguna llamada espera y los
// otros reciben su vibracion en el mismo plazo que si estuvieran solos.
static void TestDeadPad() {
    static Slot dead, live;
    Init(dead, RUMBLE_PS4, 2);
    dead.pad.slowCancel = 700;
    Init(live, RUMBLE_XINPUT_HID);
    Ask(dead, 0x8000, 0x8000);
    u32 worst = 0;
    for (int i = 0; i < 6000; ++i) {
        const u16 v = static_cast<u16>((i % 200 < 100) ? 0x6000 : 0);
        if (i % 100 == 0) {
            Ask(live, v, 0);
            const u32 t = g_now;
            u32 took = 0;
            while (live.pad.onL != (v >> 8) && took < 1000u) {
                Service(dead); Service(live); g_now += 10u; took = g_now - t;
            }
            if (took > worst) worst = took;
        }
        Service(dead); Service(live);
        g_now += 10u;
    }
    CHECK(worst <= 30u);
    CHECK(dead.pad.cancels >= 5 && dead.pad.submits <= 30); // ~60 s mudo
    CHECK(live.q.fails == 0);
    // Cuando contesta, se le entrega lo pendiente.
    dead.pad.mode = 0;
    Run(dead, 9000);
    CHECK(dead.pad.delivered > 0 && dead.q.fails == 0);
}

static void TestRadio(u32 t0) {
    const RumbleTiming xbox = Rumble_BtTiming(HID_FAMILY_XBOX_BT);
    const RumbleTiming ds4 = Rumble_BtTiming(HID_FAMILY_PS4);
    RadioRumble k;
    // El Xbox por BT se calla a los 2,55 s: el reenvio llega antes.
    k.Reset();
    u32 now = t0, last = 0;
    int keeps = 0;
    k.Ask(now, 0x8000, 0);
    for (u32 t = 0; t < 9000u; t += 25u, now += 25u) {
        const RadioRumble::What w = k.Due(now, 0, xbox);
        if (w == RadioRumble::kNone) continue;
        if (last != 0u) CHECK(now - last < 2550u);
        if (w == RadioRumble::kKeep) ++keeps;
        last = now;
        k.Sent(now, 0, true);
    }
    CHECK(keeps == 4);
    // Juego en pausa: 10 s sin llamadas y se manda una parada, una sola vez.
    int stops = 0;
    for (u32 t = 0; t < 30000u; t += 25u, now += 25u) {
        const RadioRumble::What w = k.Due(now, 0, xbox);
        if (w == RadioRumble::kNone) continue;
        k.Sent(now, 0, true);
        if (k.left == 0u && k.right == 0u) ++stops;
    }
    CHECK(stops == 1 && !k.maybeOn);
    CHECK(k.Due(now, 0, xbox) == RadioRumble::kNone);
    // Mientras el juego siga llamando no se corta.
    k.Ask(now, 0x8000, 0);
    for (u32 t = 0; t < 40000u; t += 25u, now += 25u) {
        if (t % 100u == 0u) k.Ask(now, 0x8000, 0);
        if (k.Due(now, 0, xbox) != RadioRumble::kNone) k.Sent(now, 0, true);
        CHECK(k.left == 0x8000);
    }
    // Sin creditos ACL durante 3 s: la parada no se pierde ni se repite sin freno.
    k.Ask(now, 0, 0);
    int tries = 0;
    for (u32 t = 0; t < 3000u; t += 5u, now += 5u) {
        if (k.Due(now, 0, xbox) != RadioRumble::kNone) { ++tries; k.Sent(now, 0, false); }
    }
    CHECK(tries > 100 && tries <= 151 && k.pending && k.maybeOn);
    now += 25u;
    CHECK(k.Due(now, 0, xbox) == RadioRumble::kNew);
    k.Sent(now, 0, true);
    CHECK(!k.pending && !k.maybeOn);
    // El reenvio cede al audio solo un rato: 2400 ms < 2550 ms.
    k.Ask(now, 0x8000, 0); k.Due(now, 0, xbox); k.Sent(now, 0, true);
    CHECK(!k.MustNotYield(now + 2399u, xbox) && k.MustNotYield(now + 2400u, xbox));
    // PS4: una vez y nada mas (los clones se cuelgan con envio continuo).
    k.Reset();
    k.Ask(now, 0x8000, 0);
    int sent = 0;
    for (u32 t = 0; t < 60000u; t += 25u, now += 25u) {
        if (k.Due(now, 0, ds4) != RadioRumble::kNone) { ++sent; k.Sent(now, 0, true); }
    }
    CHECK(sent == 1 && k.left == 0x8000);
}

// #35: un pulso mas corto que el minimo entre envios se perdia entero.
static void TestPulse(u32 t0) {
    const RumbleTiming ds4 = Rumble_BtTiming(HID_FAMILY_PS4);
    for (int resend = 0; resend < 2; ++resend) {
        RadioRumble k;
        k.Reset();
        u32 now = t0, onAt = 0, offAt = 0;
        int on = 0, off = 0;
        k.Ask(now, 0, 0); CHECK(k.Due(now, 0, ds4) == RadioRumble::kNew); k.Sent(now, 0, true);
        // 10 ms despues: encendido de 15 ms y el juego repite la parada sin descanso.
        for (u32 t = 5; t < 400u; t += 5u) {
            now = t0 + t;
            const u16 v = (t >= 10u && t < 25u) ? 0xC000 : 0;
            k.Poll(now, v, v, true, resend != 0);
            if (k.Due(now, 0, ds4) == RadioRumble::kNone) continue;
            if (k.left) { ++on; onAt = now; CHECK(k.left == 0xC000); }
            else if (on && !off) { ++off; offAt = now; }
            k.Sent(now, 0, true);
        }
        if (resend) continue; // ahi la parada repetida sale siempre: solo se exige que acabe parado
        CHECK(on == 1 && off == 1);
        CHECK(onAt - t0 == ds4.gapMs && offAt - onAt == ds4.gapMs);
        CHECK(!k.maybeOn && !k.pending);
    }
    RadioRumble k;
    // El juego vuelve a encender antes de que salga el pulso: no se cuela una parada.
    k.Reset();
    k.Ask(t0, 0, 0); k.Sent(t0, 0, true);
    k.Poll(t0 + 5u, 0x8000, 0, true, false); k.Poll(t0 + 10u, 0, 0, true, false); k.Poll(t0 + 15u, 0x8000, 0, true, false);
    CHECK(!k.stopAfter && k.Due(t0 + 50u, 0, ds4) == RadioRumble::kNew && k.left == 0x8000);
    k.Sent(t0 + 50u, 0, true);
    CHECK(k.maybeOn && !k.pending && k.left == 0x8000);
    // Una parada normal sigue saliendo al momento.
    k.Ask(t0 + 55u, 0, 0);
    CHECK(k.Due(t0 + 55u, 0, ds4) == RadioRumble::kNew && k.left == 0);
    k.Sent(t0 + 55u, 0, true);
    // Si el pulso no puede salir, no se guarda para mas tarde: queda la parada.
    k.Ask(t0 + 60u, 0x8000, 0); k.Ask(t0 + 65u, 0, 0);
    CHECK(k.Due(t0 + 105u, 0, ds4) == RadioRumble::kNew);
    k.Sent(t0 + 105u, 0, false);
    CHECK(k.left == 0 && k.pending && k.Due(t0 + 130u, 0, ds4) == RadioRumble::kNew);
    k.Sent(t0 + 130u, 0, true);
    CHECK(!k.maybeOn && !k.pending);
}

static void TestScale() {
    CHECK(Rumble_Scale(0, 200) == 0 && Rumble_Scale(65535, 0) == 0);
    CHECK(Rumble_Scale(65535, 100) == 65535 && Rumble_Scale(1000, 100) == 1000 && Rumble_Scale(1000, 40) == 400);
    CHECK(Rumble_Scale(20000, 200) == 40000 && Rumble_Scale(32767, 200) == 65534);
    CHECK(Rumble_Scale(32768, 200) == 65535 && Rumble_Scale(65535, 200) == 65535);
}

int main() {
    TestScale();
    const u32 kStart[] = { 1000u, 0u, 0xFFFFFF00u, 0xFFFFFFFFu - 45000u, 0x7FFFF000u };
    for (int i = 0; i < 5; ++i) {
        TestUsb(kStart[i]);
        TestRadio(kStart[i]);
        TestPulse(kStart[i]);
    }
    g_now = 0xFFFFF000u;
    TestFallback();
    TestDeadPad();
    return Finish("test_rumble_policy");
}
