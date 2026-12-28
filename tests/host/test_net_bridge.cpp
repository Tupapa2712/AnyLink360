// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W4: colas, clientes, direcciones, enlace y turno del puente de red, y la
// red simulada. El kernel se sustituye por funciones de prueba.
#include "wifi_test_util.h"
#include "../../src/config_store.h"
#include "../../src/nic_turn.h"
#include "../../src/wifi/net_bridge_core.h"
#include "../../src/wifi/net_loopback.h"
#include "../../src/wifi/net_prefer.h"
#include "../../src/wifi/usb_tether_proto.h"
#include "../../src/wifi/wifi_core.h"
#include <vector>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

typedef std::vector<u8> Frame;
static const u8 kSta[6]     = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };
static const u8 kConsole[6] = { 0x00, 0x25, 0xAE, 0x01, 0x02, 0x03 };
static const u8 kPeer[6]    = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const u8 kAll[6]     = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static const u8 kGroup[6]   = { 0x01, 0x00, 0x5E, 0x01, 0x02, 0x03 };
static const u32 kRetail = 0x1Au;

struct Event { char kind; void* client; void* cookie; Frame data; u8 cls; };

struct Rig {
    NetBridgeCore* c;
    std::vector<Event> ev;
    std::vector<void*> marked;
    int depth, kicks, wakes;
    bool badCall;
    // Accion que un cliente hace desde dentro de su llamada.
    char reenter;
    void* reenterClient;
    bool reenterGone;

    static u32 Lock(void* x) { Rig* r = (Rig*)x; if (r->depth) r->badCall = true; ++r->depth; return 7u; }
    static void Unlock(void* x, u32 l) { Rig* r = (Rig*)x; --r->depth; if (r->depth || l != 7u) r->badCall = true; }
    static void Kick(void* x) { Rig* r = (Rig*)x; if (r->depth) r->badCall = true; ++r->kicks; }
    static void Wake(void* x) { Rig* r = (Rig*)x; if (r->depth) r->badCall = true; ++r->wakes; }
    static void Mark(void* x, void* cl, bool on) {
        Rig* r = (Rig*)x;
        if (!r->depth) r->badCall = true;
        for (size_t i = 0; i < r->marked.size(); ++i) {
            if (r->marked[i] == cl) { if (on) r->badCall = true; r->marked.erase(r->marked.begin() + i); return; }
        }
        if (!on) r->badCall = true;
        r->marked.push_back(cl);
    }
    static bool Joined(void*, const u8* g) { static const u8 k[6] = { 1, 0, 0x5E, 9, 9, 9 }; return memcmp(g, k, 6) == 0; }
    void Note(char k, void* cl, void* cookie, const u8* d, u32 n, u8 cls) {
        if (depth) badCall = true;
        Event e;
        e.kind = k; e.client = cl; e.cookie = cookie; e.cls = cls;
        if (d) e.data.assign(d, d + n);
        ev.push_back(e);
        if (reenter == k) {
            reenter = 0;
            NbCore_LeaveBegin(c, reenterClient);
            NbCore_DrainLeaving(c, reenterClient);
            reenterGone = NbCore_Gone(c, reenterClient, k == 'L', k != 'L');
            NbCore_LeaveEnd(c);
        }
    }
    static void OnFrame(void* x, void* cl, u8* d, u32 n, u8 cls) { ((Rig*)x)->Note('F', cl, NULL, d, n, cls); }
    static void OnDone(void* x, void* cl, void* k) { ((Rig*)x)->Note('D', cl, k, NULL, 0, 0); }
    static void OnLink(void* x, void* cl) { ((Rig*)x)->Note('L', cl, NULL, NULL, 0, 0); }

    Rig() : c(new NetBridgeCore), depth(0), kicks(0), wakes(0), badCall(false), reenter(0), reenterClient(NULL), reenterGone(false) {
        const NetBridgeHost h = { this, Lock, Unlock, Kick, Wake, Mark, Joined, OnFrame, OnDone, OnLink };
        NbCore_Init(c, &h);
        NbCore_SetMacs(c, kSta, kConsole);
    }
    ~Rig() { ck(!badCall && depth == 0, "ninguna llamada a clientes con el candado tomado"); delete c; }
    void Up() { NbCore_Activate(c); NbCore_SetLink(c, true); }
    void Add(void* cl, u32 filter = kRetail) { NbCore_ArriveBegin(c); NbCore_ArriveEnd(c, cl, filter); }
    int Count(char k, void* cl = NULL) {
        int n = 0;
        for (size_t i = 0; i < ev.size(); ++i) n += (ev[i].kind == k && (!cl || ev[i].client == cl)) ? 1 : 0;
        return n;
    }
    void Links() { while (NbCore_NotifyNext(c) == NB_NOTIFY_DONE) {} }
    void Dpc() { while (NbCore_Deliver(c, 64)) {} }
    NbStats Stats() { NbStats s; NbCore_GetStats(c, &s); return s; }
};

static void* const A = (void*)0x1000;
static void* const B = (void*)0x2000;
static void* const C = (void*)0x3000;
static void* Cookie(u32 n) { return (void*)(size_t)(0x100u + n); }

static Frame Eth(const u8* dst, const u8* src, u32 type, u32 len, u8 fill = 0x5A) {
    Frame f(len, fill);
    memcpy(&f[0], dst, 6);
    memcpy(&f[6], src, 6);
    WbPutBe16(&f[12], type);
    return f;
}
static bool Tx(Rig& r, void* cl, const Frame& f, u32 k) { return NbCore_Xmit(r.c, cl, &f[0], (u32)f.size(), Cookie(k)); }
static bool RxF(Rig& r, const Frame& f) { return NbCore_Receive(r.c, &f[0], (u32)f.size()); }
static Frame Pop(Rig& r) { u8 b[1514]; const u32 n = NbCore_PopTx(r.c, b, sizeof(b)); return Frame(b, b + n); }

static u32 Fold(const u8* p, u32 n, u32 s) {
    for (u32 i = 0; i + 1 < n; i += 2) s += WbBe16(p + i);
    if (n & 1) s += p[n - 1] << 8;
    while (s >> 16) s = (s & 0xFFFF) + (s >> 16);
    return s;
}
static bool UdpOk(const Frame& f) {
    const u32 ihl = (f[14] & 15) * 4, len = WbBe16(&f[14 + ihl + 4]);
    return Fold(&f[14], ihl, 0) == 0xFFFF && Fold(&f[14 + ihl], len, Fold(&f[26], 8, 17 + len)) == 0xFFFF;
}

// Peticion DHCP como la de la consola.
static Frame Dhcp(u8 type, bool broadcast, const u8* wanted, const u8* server, bool sum = true, u32 ipOpt = 0) {
    const u32 ihl = 20 + ipOpt;
    Frame f(14 + ihl + 8 + 300, 0);
    memset(&f[0], 0xFF, 6);
    memcpy(&f[6], kConsole, 6);
    WbPutBe16(&f[12], 0x0800);
    u8* ip = &f[14];
    ip[0] = (u8)(0x40 | (ihl / 4)); ip[8] = 64; ip[9] = 17;
    WbPutBe16(ip + 2, ihl + 308);
    memset(ip + 16, 0xFF, 4);
    WbPutBe16(ip + 10, ~Fold(ip, ihl, 0));
    u8* u = ip + ihl;
    WbPutBe16(u, 68); WbPutBe16(u + 2, 67); WbPutBe16(u + 4, 308);
    u8* m = u + 8;
    m[0] = 1; m[1] = 1; m[2] = 6;
    WbPutBe32(m + 4, 0xCAFE0001u);
    if (broadcast) m[10] = 0x80;
    memcpy(m + 28, kConsole, 6);
    WbPutBe32(m + 236, 0x63825363u);
    u8* o = m + 240;
    *o++ = 53; *o++ = 1; *o++ = type;
    if (wanted) { *o++ = 50; *o++ = 4; memcpy(o, wanted, 4); o += 4; }
    if (server) { *o++ = 54; *o++ = 4; memcpy(o, server, 4); o += 4; }
    *o = 255;
    if (sum) { const u32 s = ~Fold(u, 308, Fold(ip + 12, 8, 17 + 308)) & 0xFFFF; WbPutBe16(u + 6, s ? s : 0xFFFF); }
    return f;
}
static u8 DhcpType(const Frame& f) { return f.size() > 285 ? f[14 + 20 + 8 + 240 + 2] : 0; }

static void TestTx() {
    Rig r;
    const Frame f = Eth(kPeer, kConsole, 0x0800, 100);
    ck(!Tx(r, A, f, 0), "inactivo: deja pasar al original");
    NbCore_Activate(r.c);
    r.Add(A);
    ck(!Tx(r, A, f, 0), "enlace abajo: deja pasar al original");
    NbCore_SetLink(r.c, true);
    ck(!Tx(r, B, f, 0), "cliente ajeno: deja pasar al original");
    ck(!NbCore_Xmit(r.c, NULL, &f[0], 100, NULL), "cliente nulo: deja pasar");
    ck(Tx(r, A, f, 1) && r.kicks == 1 && r.wakes == 1, "envio atendido: despierta a los dos lados");
    ck(r.ev.empty(), "el aviso de fin nunca sale dentro del envio");
    const Frame g = Pop(r);
    ck(g.size() == 100 && memcmp(&g[0], kPeer, 6) == 0 && memcmp(&g[6], kSta, 6) == 0, "sale con la MAC del adaptador");
    ck(memcmp(&g[12], &f[12], 88) == 0, "el resto no cambia");
    ck(Pop(r).empty(), "cola vacia");
    r.Dpc();
    ck(r.Count('D') == 1 && r.ev[0].client == A && r.ev[0].cookie == Cookie(1), "aviso de fin con su marca");

    ck(Tx(r, A, Eth(kPeer, kConsole, 0x0800, 1514), 2) && Pop(r).size() == 1514, "1514 bytes: MTU 1500 justa");
    ck(Tx(r, A, Eth(kPeer, kConsole, 0x0800, 1515), 3) && Pop(r).empty(), "1515 bytes: descartada");
    ck(NbCore_Xmit(r.c, A, &f[0], 13, Cookie(4)) && NbCore_Xmit(r.c, A, NULL, 100, Cookie(5)) && Pop(r).empty(), "corta o nula: descartada");
    r.Dpc();
    ck(r.Count('D') == 5 && r.Stats().txOversize == 3, "las descartadas tambien se avisan");
}

static void TestTxLimits() {
    Rig r;
    r.Up();
    r.Add(A);
    const Frame f = Eth(kPeer, kConsole, 0x0800, 60);
    for (u32 i = 0; i < NB_QUEUE + 10; ++i) ck(Tx(r, A, f, i), "envio con cola llena: atendido");
    ck(r.Stats().txFrames == NB_QUEUE && r.Stats().txDropped == 10, "cola de envio acotada");
    r.Dpc();
    bool order = r.Count('D') == (int)NB_QUEUE + 10;
    for (u32 i = 0; order && i < r.ev.size(); ++i) order = r.ev[i].cookie == Cookie(i);
    ck(order, "un aviso por envio y en orden");
    u32 n = 0;
    while (!Pop(r).empty()) ++n;
    ck(n == NB_QUEUE, "salen las que cabian");

    r.ev.clear();
    for (u32 i = 0; i < NB_DONE_QUEUE + 3; ++i) Tx(r, A, f, i);
    ck(r.Count('D') == 3 && r.Stats().doneInline == 3, "lista de avisos llena: en el acto, ninguno perdido");
    r.Dpc();
    ck(r.Count('D') == (int)NB_DONE_QUEUE + 3, "todos avisados");
    ck(NbCore_Deliver(r.c, 0) == false, "sin trabajo");
    for (u32 i = 0; i < 5; ++i) Tx(r, A, f, i);
    ck(NbCore_Deliver(r.c, 2) && NbCore_Deliver(r.c, 2) && !NbCore_Deliver(r.c, 2), "la entrega se trocea");
}

static void TestRx() {
    Rig r;
    ck(!RxF(r, Eth(kAll, kPeer, 0x0800, 60)), "inactivo: no recibe");
    r.Up();
    r.Add(A);
    r.Add(B, 0x10u);
    ck(RxF(r, Eth(kSta, kPeer, 0x0800, 1514)), "unicast de 1514");
    ck(!RxF(r, Eth(kSta, kPeer, 0x0800, 1515)), "1515 no");
    ck(!NbCore_Receive(r.c, kAll, 13) && !NbCore_Receive(r.c, NULL, 60), "corta o nula no");
    ck(r.ev.empty(), "nada se entrega desde Receive");
    r.Dpc();
    ck(r.Count('F') == 1 && r.ev[0].client == A && r.ev[0].cls == 1 && r.ev[0].data.size() == 1514, "solo a quien pide unicast");
    ck(memcmp(&r.ev[0].data[0], kConsole, 6) == 0, "llega con la MAC de la consola");
    r.ev.clear();
    RxF(r, Eth(kAll, kPeer, 0x0806, 42, 0));
    r.Dpc();
    ck(r.Count('F', A) == 1 && r.Count('F', B) == 1 && r.ev[0].cls == 4 && r.ev[0].data.size() == 60, "difusion a los dos, con relleno a 60");
    ck(!RxF(r, Eth(kPeer, kPeer, 0x0800, 60)), "para otra MAC: ignorada");
    ck(!RxF(r, Eth(kAll, kSta, 0x0800, 60)), "nuestra difusion devuelta por el AP: ignorada");
    ck(!RxF(r, Eth(kAll, kPeer, 0x0100, 60)), "802.3 sin tipo: ignorada");
    ck(!RxF(r, Eth(kGroup, kPeer, 0x0800, 60)), "multicast sin suscribir: ignorado");
    static const u8 kKernelGroup[6] = { 1, 0, 0x5E, 9, 9, 9 };
    ck(RxF(r, Eth(kKernelGroup, kPeer, 0x0800, 60)), "multicast de la tabla del kernel");
    NbCore_Group(r.c, kGroup, true);
    NbCore_Group(r.c, kGroup, true);
    NbCore_Group(r.c, kGroup, false);
    ck(RxF(r, Eth(kGroup, kPeer, 0x0800, 60)), "suscrito dos veces y quitado una: sigue");
    NbCore_Group(r.c, kGroup, false);
    ck(!RxF(r, Eth(kGroup, kPeer, 0x0800, 60)), "quitado del todo");
    NbCore_Group(r.c, kGroup, false);
    NbCore_Group(r.c, kPeer, true);
    r.ev.clear();
    r.Dpc();
    ck(r.Count('F') == 2 && r.ev[0].cls == 3 && r.Count('F', B) == 0, "multicast solo a quien lo pide");

    r.ev.clear();
    for (u32 i = 0; i < NB_QUEUE + 5; ++i) RxF(r, Eth(kSta, kPeer, 0x0800, 60, (u8)i));
    ck(r.Stats().rxDropped == 5, "cola de recepcion acotada");
    r.Dpc();
    bool order = r.Count('F') == (int)NB_QUEUE;
    for (u32 i = 0; order && i < NB_QUEUE; ++i) order = r.ev[i].data[20] == (u8)i;
    ck(order, "en orden y sin mezclar");
}

static void TestMacs() {
    Rig r;
    r.Up();
    r.Add(A);
    Frame arp(42, 0);
    static const u8 h[10] = { 0x08, 0x06, 0, 1, 8, 0, 6, 4, 0, 1 };
    memcpy(&arp[0], kAll, 6); memcpy(&arp[6], kConsole, 6); memcpy(&arp[12], h, 10);
    memcpy(&arp[22], kConsole, 6);
    Tx(r, A, arp, 0);
    Frame g = Pop(r);
    ck(memcmp(&g[6], kSta, 6) == 0 && memcmp(&g[22], kSta, 6) == 0, "ARP: tambien el emisor de dentro");
    Frame rep = arp;
    memcpy(&rep[0], kSta, 6); memcpy(&rep[6], kPeer, 6); rep[21] = 2;
    memcpy(&rep[22], kPeer, 6); memcpy(&rep[32], kSta, 6);
    RxF(r, rep);
    r.Dpc();
    const Frame& u = r.ev.back().data;
    ck(memcmp(&u[0], kConsole, 6) == 0 && memcmp(&u[32], kConsole, 6) == 0 && memcmp(&u[22], kPeer, 6) == 0, "respuesta ARP: destino cambiado, emisor no");

    for (int k = 0; k < 4; ++k) {
        const Frame d = Dhcp(1, k == 1, NULL, NULL, k != 2, k == 3 ? 4 : 0);
        Tx(r, A, d, 1);
        g = Pop(r);
        const u32 bootp = 14 + (g[14] & 15) * 4 + 8;
        ck(g.size() == d.size() && (g[bootp + 10] & 0x80), "DHCP: pide respuesta por difusion");
        ck(k == 2 ? WbBe16(&g[bootp - 2]) == 0 : UdpOk(g), "DHCP: suma UDP correcta");
        ck(memcmp(&g[bootp + 28], kConsole, 6) == 0, "DHCP: la identidad del cliente no cambia");
    }
    static Guarded page;
    Frame d = Dhcp(1, false, NULL, NULL);
    for (u32 n = 14; n <= d.size(); ++n) {
        NbCore_Xmit(r.c, A, page.Put(&d[0], n), n, NULL);
        Pop(r);
    }
    ck(true, "tramas cortadas: sin leer de mas");
    Rng rng(4);
    for (int i = 0; i < 20000; ++i) {
        u8 b[120];
        const u32 n = 14 + rng.Next() % 100;
        for (u32 j = 0; j < n; ++j) b[j] = (u8)rng.Next();
        if (i & 1) { WbPutBe16(b + 12, 0x0800); b[14] = (u8)(0x40 | (rng.Next() & 15)); b[23] = 17; }
        NbCore_Xmit(r.c, A, page.Put(b, n), n, NULL);
        Pop(r);
        NbCore_Receive(r.c, page.Put(b, n), n);
        NbCore_Deliver(r.c, 8);
    }
    ck(!r.badCall, "tramas al azar");

    // Si el driver usa la MAC de la consola no hay nada que cambiar.
    Rig s;
    NbCore_SetMacs(s.c, kConsole, kConsole);
    s.Up();
    s.Add(A);
    d = Dhcp(1, false, NULL, NULL);
    Tx(s, A, d, 0);
    ck(Pop(s) == d, "misma MAC: trama intacta");
    // La MAC que usa XNet se aprende si no se conocia.
    Rig t;
    NbCore_Init(t.c, &t.c->host);
    const NetBridgeHost h2 = { &t, Rig::Lock, Rig::Unlock, Rig::Kick, Rig::Wake, Rig::Mark, Rig::Joined, Rig::OnFrame, Rig::OnDone, Rig::OnLink };
    NbCore_Init(t.c, &h2);
    NbCore_SetMacs(t.c, kSta, NULL);
    t.Up();
    t.Add(A);
    Tx(t, A, Eth(kPeer, kConsole, 0x0800, 60), 0);
    RxF(t, Eth(kSta, kPeer, 0x0800, 60));
    t.Dpc();
    ck(memcmp(&t.ev.back().data[0], kConsole, 6) == 0, "MAC de la consola aprendida del trafico");
}

static void TestLink() {
    Rig r;
    NbCore_Activate(r.c);
    r.Add(A);
    r.Links();
    ck(r.Count('L') == 1 && !r.c->linkUp, "al adoptarlo ve el enlace abajo");
    NbCore_SetLink(r.c, true);
    r.Add(B);
    r.Links();
    ck(r.Count('L', A) == 2 && r.Count('L', B) == 1, "enlace arriba: un aviso a cada uno");
    NbCore_SetLink(r.c, true);
    r.Links();
    ck(r.Count('L') == 3, "sin cambio no hay aviso");

    // Enlace abajo con trafico pendiente en los dos sentidos.
    r.ev.clear();
    const Frame f = Eth(kPeer, kConsole, 0x0800, 60);
    for (u32 i = 0; i < 8; ++i) { Tx(r, A, f, i); RxF(r, Eth(kSta, kPeer, 0x0800, 60)); }
    NbCore_SetLink(r.c, false);
    ck(Pop(r).empty(), "enlace abajo: no sale lo que quedaba");
    r.Dpc();
    ck(r.Count('F') == 0 && r.Count('D') == 8, "no llega nada viejo, pero cada envio se avisa");
    ck(r.Stats().txDropped == 8 && r.Stats().rxDropped == 8, "contadas como descartadas");
    ck(!Tx(r, A, f, 9) && !RxF(r, Eth(kSta, kPeer, 0x0800, 60)), "nada nuevo con el enlace abajo");
    r.Links();
    ck(r.Count('L') == 2, "se avisa la caida");
    NbCore_SetLink(r.c, true);
    ck(Tx(r, A, f, 10) && Pop(r).size() == 60, "vuelve a funcionar");
}

// Un cliente que en su aviso de enlace recibe trafico.
static NbNotify g_during;
static int g_framesDuring;
static NetBridgeCore* g_lc;
static bool g_moreDuring;
static void LinkWithTraffic(void* x, void*) {
    Rig* r = (Rig*)x;
    RxF(*r, Eth(kSta, kPeer, 0x0800, 60));
    g_moreDuring = NbCore_Deliver(g_lc, 8);
    g_framesDuring = r->Count('F');
}
static void FrameWithLink(void* x, void* cl, u8* d, u32 n, u8 cls) {
    Rig* r = (Rig*)x;
    NbCore_SetLink(g_lc, false);
    g_during = NbCore_NotifyNext(g_lc);
    r->Note('F', cl, NULL, d, n, cls);
}

static void TestLinkVsFrames() {
    Rig r;
    g_lc = r.c;
    r.c->host.link = LinkWithTraffic;
    r.Up();
    r.Add(A);
    r.Links();
    ck(g_framesDuring == 0 && !g_moreDuring, "ninguna trama durante el aviso de enlace");
    r.Dpc();
    ck(r.Count('F') == 1, "y no se pierde: sale despues");
    r.c->host.frame = FrameWithLink;
    RxF(r, Eth(kSta, kPeer, 0x0800, 60));
    RxF(r, Eth(kSta, kPeer, 0x0800, 60));
    r.Dpc();
    ck(g_during == NB_NOTIFY_LATER, "ningun aviso de enlace durante una trama");
    ck(r.Count('F') == 2 && r.c->rx.count == 0, "la trama en entrega termina; la otra se descarta");
}

static void Leave(Rig& r, void* cl) {
    NbCore_LeaveBegin(r.c, cl);
    NbCore_DrainLeaving(r.c, cl);
}

static void TestClients() {
    Rig r;
    r.Add(A);
    ck(NbCore_ClientCount(r.c) == 0 && r.marked.empty(), "inactivo: no adopta");
    ck(!NbCore_ScanBegin(r.c), "inactivo: no recorre la lista");
    r.Up();
    ck(NbCore_ScanBegin(r.c), "recorrido permitido");
    NbCore_ScanAdd(r.c, A, kRetail);
    NbCore_ScanAdd(r.c, A, kRetail);
    NbCore_ScanAdd(r.c, B, kRetail);
    NbCore_ScanEnd(r.c);
    ck(NbCore_ClientCount(r.c) == 2 && r.marked.size() == 2, "dos clientes, cada uno una vez");
    NbCore_ArriveBegin(r.c);
    ck(!NbCore_ScanBegin(r.c), "no se recorre mientras alguien entra");
    NbCore_ArriveEnd(r.c, NULL, 0);
    const Frame f = Eth(kPeer, kConsole, 0x0800, 60);
    Tx(r, A, f, 1); Tx(r, B, f, 2); Tx(r, A, f, 3);
    NbCore_LeaveBegin(r.c, A);
    ck(!NbCore_ScanBegin(r.c), "no se recorre mientras alguien sale");
    ck(!NbCore_Gone(r.c, A, false, false), "aun le debe dos avisos");
    ck(!Tx(r, A, f, 4), "el que sale ya no envia por aqui");
    NbCore_DrainLeaving(r.c, A);
    ck(r.Count('D', A) == 2 && r.Count('D', B) == 0, "sus avisos salen antes de irse");
    ck(NbCore_Gone(r.c, A, false, false) && NbCore_Gone(r.c, A, false, false), "ya no lo usa nadie");
    NbCore_LeaveEnd(r.c);
    r.Dpc();
    ck(r.Count('D') == 3 && r.ev.back().client == B, "el otro no pierde el suyo");
    ck(r.marked.size() == 1 && r.marked[0] == B, "marca quitada");
    RxF(r, Eth(kAll, kPeer, 0x0800, 60));
    r.Dpc();
    ck(r.Count('F', A) == 0 && r.Count('F', B) == 1, "no recibe tras irse");
    NbCore_LeaveBegin(r.c, C);
    ck(NbCore_Gone(r.c, C, false, false), "salida de un cliente desconocido");
    NbCore_LeaveEnd(r.c);

    for (int i = 0; i < 40; ++i) r.Add((void*)(size_t)(0x5000 + 16 * i));
    ck(NbCore_ClientCount(r.c) == NB_CLIENTS, "numero de clientes acotado");
}

static void TestReenter() {
    // NicDetach desde dentro de cada tipo de llamada: no espera a si mismo y su
    // hueco no se reutiliza hasta que esa llamada vuelve.
    const char kinds[3] = { 'L', 'F', 'D' };
    for (int k = 0; k < 3; ++k) {
        Rig r;
        r.Up();
        r.Add(A);
        r.Add(B);
        if (k) r.Links();
        r.ev.clear();
        r.reenter = kinds[k];
        r.reenterClient = A;
        if (k == 1) RxF(r, Eth(kAll, kPeer, 0x0800, 60));
        if (k == 2) { Tx(r, A, Eth(kPeer, kConsole, 0x0800, 60), 1); Tx(r, A, Eth(kPeer, kConsole, 0x0800, 60), 2); }
        if (k == 0) r.Links(); else r.Dpc();
        ck(r.reenterGone, "salida desde su propia llamada: sin espera");
        ck(r.Count(kinds[k], A) == (k == 2 ? 2 : 1), "ni avisos perdidos ni repetidos");
        if (k < 2) ck(r.Count(kinds[k], B) == 1, "el otro cliente recibe lo suyo");
        ck(r.c->client[0].state == NB_FREE, "hueco libre al volver");
        r.Add(A);
        ck(NbCore_ClientCount(r.c) == 2, "un cliente nuevo en la misma direccion entra");
    }
    Rig r;
    r.Up();
    r.Add(A);
    r.c->client[0].busy = 1;                // una llamada que no vuelve
    Tx(r, A, Eth(kPeer, kConsole, 0x0800, 60), 1);
    Leave(r, A);
    ck(!NbCore_Gone(r.c, A, false, false), "ocupado: hay que esperar");
    Tx(r, A, Eth(kPeer, kConsole, 0x0800, 60), 2);
    NbCore_Abandon(r.c, A);
    ck(NbCore_Gone(r.c, A, false, false), "espera agotada: olvidado");
    r.Add(A);
    ck(NbCore_ClientCount(r.c) == 1 && r.c->client[1].id == A, "la misma direccion, en otro hueco");
    r.c->client[0].busy = 0;
    r.Dpc();
    ck(r.c->client[0].state == NB_FREE, "el hueco se recupera cuando la llamada vuelve");
}

// --- Turno y cambio entre cable y Wi-Fi --------------------------------------
static void TestTurn() {
    NicTurn t;
    NicTurn_Init(&t, false);
    NicTurn_SetWanted(&t, NIC_OWNER_WIFI);
    ck(NicTurn_MayRun(&t, NIC_OWNER_ENET) && NicTurn_Acquire(&t, NIC_OWNER_ENET), "wifi=0: USB Ethernet como siempre");
    ck(!NicTurn_MayRun(&t, NIC_OWNER_WIFI) && !NicTurn_Acquire(&t, NIC_OWNER_WIFI), "wifi=0: el Wi-Fi nunca");
    NicTurn_Release(&t, NIC_OWNER_ENET);
    ck(NicTurn_Acquire(&t, NIC_OWNER_ENET), "wifi=0: soltar no cambia nada");

    NicTurn_Init(&t, true);
    ck(!NicTurn_Acquire(&t, NIC_OWNER_WIFI) && NicTurn_Acquire(&t, NIC_OWNER_ENET), "compartido: empieza el cable");
    ck(NicTurn_Acquire(&t, NIC_OWNER_ENET), "pedirlo dos veces vale");
    NicTurn_SetWanted(&t, NIC_OWNER_WIFI);
    ck(!NicTurn_MayRun(&t, NIC_OWNER_ENET) && !NicTurn_Acquire(&t, NIC_OWNER_WIFI), "el Wi-Fi espera a que lo suelten");
    NicTurn_Release(&t, NIC_OWNER_WIFI);
    ck(NicTurn_Holder(&t) == NIC_OWNER_ENET, "nadie suelta el turno de otro");
    NicTurn_Release(&t, NIC_OWNER_ENET);
    ck(!NicTurn_Acquire(&t, NIC_OWNER_ENET) && NicTurn_Acquire(&t, NIC_OWNER_WIFI), "ahora si");
    NicTurn_SetWanted(&t, NIC_OWNER_ENET);
    ck(!NicTurn_Acquire(&t, NIC_OWNER_ENET), "y a la vuelta, igual");
    NicTurn_Release(&t, NIC_OWNER_WIFI);
    ck(NicTurn_Acquire(&t, NIC_OWNER_ENET), "vuelve el cable");
}

static bool Run(NetPreferState* s, NetPreference p, bool cable, bool wifi, u32* now, u32 ms) {
    bool r = s->wifi;
    for (u32 i = 0; i <= ms; i += 10) { r = NetPrefer_Step(s, p, cable, wifi, *now); *now += 10; }
    return r;
}

static void TestPrefer() {
    NetPreferState s;
    u32 now = 0xFFFFF800u;                  // el reloj da la vuelta en medio
    NetPrefer_Init(&s);
    ck(!Run(&s, NET_PREFER_ENET, false, false, &now, 10000), "sin nada: no cambia");
    ck(!Run(&s, NET_PREFER_ENET, true, true, &now, 10000), "enet: con los dos, cable");
    ck(!Run(&s, NET_PREFER_ENET, false, true, &now, 2900), "corte breve del cable: no cambia");
    ck(!Run(&s, NET_PREFER_ENET, true, true, &now, 100), "vuelve el cable a tiempo");
    ck(!Run(&s, NET_PREFER_ENET, false, true, &now, 2900), "el plazo empieza de cero");
    ck(Run(&s, NET_PREFER_ENET, false, true, &now, 200), "cable caido 3 s: Wi-Fi");
    ck(Run(&s, NET_PREFER_ENET, false, false, &now, 10000), "sin ninguno: se queda donde esta");
    ck(Run(&s, NET_PREFER_ENET, true, true, &now, 2900) && !Run(&s, NET_PREFER_ENET, true, true, &now, 200), "vuelve el cable: cable tras 3 s");
    ck(Run(&s, NET_PREFER_WIFI, true, true, &now, 3100), "wifi: con los dos, Wi-Fi");
    ck(!Run(&s, NET_PREFER_WIFI, true, false, &now, 3100), "wifi caido: cable");
    ck(Run(&s, NET_PREFER_WIFI, true, true, &now, 3100), "vuelve el Wi-Fi: Wi-Fi");
}

// USB Ethernet y puente juntos: nunca los dos, nada perdido por el camino.
static void TestSwitch() {
    Rig r;
    NicTurn t;
    NicTurn_Init(&t, true);
    NetPreferState s;
    NetPrefer_Init(&s);
    bool enet = false, wifi = false, both = false, cable = true;
    int toWifi = 0, toEnet = 0;
    u32 now = 0;
    const Frame f = Eth(kPeer, kConsole, 0x0800, 60);
    u32 sent = 0;
    for (int step = 0; step < 6000; ++step, now += 10) {
        cable = (step / 1000) % 2 == 0;
        const bool mine = NetPrefer_Step(&s, NET_PREFER_ENET, cable, true, now);
        NicTurn_SetWanted(&t, mine ? NIC_OWNER_WIFI : NIC_OWNER_ENET);
        if (step % 2) {                     // hilo de USB Ethernet
            if (enet && !NicTurn_MayRun(&t, NIC_OWNER_ENET)) { enet = false; NicTurn_Release(&t, NIC_OWNER_ENET); }
            else if (!enet && NicTurn_Acquire(&t, NIC_OWNER_ENET)) { enet = true; ++toEnet; }
        }
        if (mine && !wifi && NicTurn_Acquire(&t, NIC_OWNER_WIFI)) {
            wifi = true; ++toWifi;
            NbCore_Activate(r.c);
            NbCore_ScanBegin(r.c); NbCore_ScanAdd(r.c, A, kRetail); NbCore_ScanEnd(r.c);
            r.Links();
            NbCore_SetLink(r.c, true);
            r.Links();
        }
        if (wifi) for (int k = 0; k < 3; ++k) sent += Tx(r, A, f, sent) ? 1 : 0;
        if (!mine && wifi) {                // con envios sin avisar en cola
            NbCore_SetLink(r.c, false);
            r.Links();
            NbCore_Deactivate(r.c);
            void* g[NB_CLIENTS];
            const int n = NbCore_LeavingList(r.c, g, NB_CLIENTS);
            for (int i = 0; i < n; ++i) { NbCore_DrainLeaving(r.c, g[i]); ck(NbCore_Gone(r.c, g[i], false, false), "cliente soltado"); }
            wifi = false;
            NicTurn_Release(&t, NIC_OWNER_WIFI);
        } else if (step % 7 == 0) {
            r.Dpc();
        }
        both = both || (enet && wifi);
    }
    r.Dpc();
    ck(!both, "nunca los dos a la vez");
    ck(toWifi == 3 && toEnet >= 3, "cambia y vuelve tres veces");
    ck(sent > 1000 && r.Count('D') == (int)sent, "cada envio, un aviso, tambien al cambiar");
    bool order = true;
    int last = -1;
    for (size_t i = 0; i < r.ev.size(); ++i) {
        if (r.ev[i].kind != 'D') continue;
        const int k = (int)(size_t)r.ev[i].cookie;
        order = order && k > last;
        last = k;
    }
    ck(order, "y en orden");
    ck(r.Count('L') == 3 * 2 + 3 - (wifi ? 1 : 0) || r.Count('L') == 3 * 3, "avisos de enlace: abajo, arriba, abajo");
    ck((int)r.marked.size() == (wifi ? 1 : 0), "sin clientes marcados de mas");
}

// --- Red simulada ------------------------------------------------------------
static void TestLoopback() {
    NetLoopback n;
    NetLoopback_Init(&n);
    u8 out[1514];
    static const u8 kOther[4] = { 10, 77, 0, 7 };
    Frame d = Dhcp(1, true, NULL, NULL);
    u32 len = NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out));
    Frame o(out, out + len);
    ck(DhcpType(o) == 2 && UdpOk(o) && memcmp(&o[0], kAll, 6) == 0 && memcmp(&o[30], kAll, 4) == 0, "DISCOVER -> OFFER por difusion");
    ck(memcmp(&o[42 + 16], kLoopClientIp, 4) == 0 && WbBe32(&o[42 + 4]) == 0xCAFE0001u && memcmp(&o[42 + 28], kConsole, 6) == 0, "IP, xid y cliente");
    d = Dhcp(1, false, NULL, NULL);
    len = NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out));
    ck(len && memcmp(out, kConsole, 6) == 0 && memcmp(out + 30, kLoopClientIp, 4) == 0, "sin bit de difusion: al cliente");
    d = Dhcp(3, true, kLoopClientIp, kLoopRouterIp);
    o.assign(out, out + NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out)));
    ck(DhcpType(o) == 5 && UdpOk(o), "REQUEST -> ACK");
    d = Dhcp(3, true, kOther, NULL);
    o.assign(out, out + NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out)));
    ck(DhcpType(o) == 6 && UdpOk(o) && n.naks == 1, "IP de otra red -> NAK");
    d = Dhcp(3, true, kLoopClientIp, kOther);
    ck(NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out)) == 0, "REQUEST a otro servidor: callado");
    d = Dhcp(7, true, NULL, NULL);
    ck(NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out)) == 0, "RELEASE: callado");
    d = Dhcp(8, false, NULL, NULL);
    memcpy(&d[42 + 12], kLoopClientIp, 4);
    o.assign(out, out + NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, sizeof(out)));
    ck(DhcpType(o) == 5 && WbBe32(&o[42 + 16]) == 0, "INFORM -> ACK sin asignar IP");
    ck(NetLoopback_Handle(&n, &d[0], (u32)d.size(), out, 100) == 0, "sin sitio para contestar: nada");

    Frame p(14 + 20 + 8 + 33, 0x31);
    memcpy(&p[0], kLoopRouterMac, 6); memcpy(&p[6], kConsole, 6); WbPutBe16(&p[12], 0x0800);
    memset(&p[14], 0, 28);
    p[14] = 0x45; WbPutBe16(&p[16], 61); p[22] = 64; p[23] = 1;
    memcpy(&p[26], kLoopClientIp, 4); memcpy(&p[30], kLoopRouterIp, 4);
    p[34] = 8; p[39] = 7;
    WbPutBe16(&p[36], ~Fold(&p[34], 41, 0));
    len = NetLoopback_Handle(&n, &p[0], (u32)p.size(), out, sizeof(out));
    ck(len == p.size() && out[34] == 0 && Fold(out + 34, 41, 0) == 0xFFFF && Fold(out + 14, 20, 0) == 0xFFFF && memcmp(out + 42, &p[42], 33) == 0, "ping contestado, longitud impar");

    static Guarded page;
    Rng rng(9);
    d = Dhcp(3, true, kLoopClientIp, kLoopRouterIp);
    for (u32 i = 0; i <= d.size(); ++i) NetLoopback_Handle(&n, page.Put(&d[0], i), i, out, sizeof(out));
    for (int i = 0; i < 30000; ++i) {
        Frame x = (i % 3 == 0) ? p : d;
        for (int k = 0; k < 4; ++k) x[12 + rng.Next() % (x.size() - 12)] = (u8)rng.Next();
        NetLoopback_Handle(&n, page.Put(&x[0], (u32)x.size()), (u32)x.size(), out, sizeof(out));
    }
    ck(true, "peticiones danadas: sin leer de mas");
}

// --- De punta a punta: consola -> puente -> WifiCore -> red simulada y vuelta ---
static NetBridgeCore* g_nb;
static NetLoopback g_net;
static std::vector<Frame> g_air;
static WifiConnectRequest g_req;
static bool eKey(void*, const WifiKey*) { return true; }
static void eClear(void*) {}
static bool eScan(void*, const WifiScanRequest*) { return true; }
static void eAbort(void*) {}
static bool eConnect(void*, const WifiConnectRequest* r) { g_req = *r; return true; }
static void eDisc(void*, u16) {}
static bool eTx(void*, const u8* e, u32 n, u32) { g_air.push_back(Frame(e, e + n)); return true; }
static bool eRandom(void*, u8* o, u32 n) { memset(o, 7, n); return true; }
static void eState(void*, u8 st, u8) { NbCore_SetLink(g_nb, st == WIFI_ST_CONNECTED); }
static void eEth(void*, const u8* e, u32 n) { NbCore_Receive(g_nb, e, n); }
static void eLog(void*, const char*) {}

static void PumpCore(Rig& r, WifiCore* core, u32 now) {
    u8 b[1514];
    for (u32 n; (n = NbCore_PopTx(r.c, b, sizeof(b))) != 0;) WifiCore_SendEthernet(core, b, n, now);
    std::vector<Frame> air;
    air.swap(g_air);
    for (size_t i = 0; i < air.size(); ++i) {
        ck(memcmp(&air[i][6], kSta, 6) == 0, "en el aire, siempre la MAC del adaptador");
        const u32 n = NetLoopback_Handle(&g_net, &air[i][0], (u32)air[i].size(), b, sizeof(b));
        if (n) WifiCore_OnFwRxEthernet(core, b, n, WIFI_EAPOL_PLAIN, now);
    }
    r.Dpc();
}

static void TestEndToEnd() {
    Rig r;
    g_nb = r.c;
    NetLoopback_Init(&g_net);
    WifiHalOps ops;
    memset(&ops, 0, sizeof(ops));
    ops.set_key = eKey; ops.clear_keys = eClear; ops.scan = eScan; ops.scan_abort = eAbort;
    ops.connect = eConnect; ops.disconnect = eDisc; ops.tx_eth = eTx;
    WifiDriver drv;
    memset(&drv, 0, sizeof(drv));
    drv.ops = &ops;
    drv.info.name = "simulado";
    drv.info.style = WIFI_HAL_FULLMAC;
    drv.info.caps = WIFI_CAP_2G;
    memcpy(drv.info.mac, kSta, 6);
    const WifiCoreHost host = { NULL, eRandom, eState, eEth, eLog };
    WifiRegDomain reg;
    WifiReg_Resolve(&reg, "US", 0);
    static WifiCore core;
    u32 now = 1000;
    ck(WifiCore_Init(&core, &drv, &host, &reg, now), "WifiCore en marcha");
    NbCore_Activate(r.c);
    r.Add(A);
    r.Links();
    ck(!Tx(r, A, Dhcp(1, false, NULL, NULL), 0), "sin asociar: nada por el Wi-Fi");
    ck(WifiCore_StartScan(&core, NULL, 0, now) == WIFI_OK, "escaneo");
    static const u8 kIes[] = { 0, 4, 'c', 'a', 's', 'a', 1, 4, 0x82, 0x84, 0x8B, 0x96, 3, 1, 6 };
    const WifiFwBss bss = { { 2, 0x11, 0x22, 0x33, 0x44, 0x55 }, WIFI_BAND_2G, 6, -40, 100, 0x0001, kIes, sizeof(kIes) };
    WifiCore_OnFwScanResult(&core, &bss, now);
    WifiCore_OnFwScanDone(&core, now);
    WifiConnectParams p;
    memset(&p, 0, sizeof(p));
    p.ssid = (const u8*)"casa"; p.ssidLen = 4;
    ck(WifiCore_Connect(&core, &p, now) == WIFI_OK, "conectar");
    WifiCore_OnFwConnected(&core, bss.bssid, 0, now);
    ck(core.state == WIFI_ST_CONNECTED && r.c->linkUp, "asociado: enlace arriba para la consola");
    r.Links();
    r.ev.clear();
    ck(Tx(r, A, Dhcp(1, false, NULL, NULL), 1), "DISCOVER");
    PumpCore(r, &core, now);
    Frame offer;
    for (size_t i = 0; i < r.ev.size(); ++i) if (r.ev[i].kind == 'F') offer = r.ev[i].data;
    ck(DhcpType(offer) == 2 && memcmp(&offer[42 + 16], kLoopClientIp, 4) == 0, "la consola recibe la oferta");
    ck(Tx(r, A, Dhcp(3, false, kLoopClientIp, kLoopRouterIp), 2), "REQUEST");
    PumpCore(r, &core, now);
    ck(DhcpType(r.ev.back().data) == 5 && r.Count('D') == 2, "confirmada: la consola tiene IP");
    Tx(r, A, Eth(kPeer, kConsole, 0x0800, 60), 3);
    WifiCore_OnFwDisconnected(&core, 3, now);
    ck(!r.c->linkUp && Pop(r).empty(), "desasociado: enlace abajo y sin restos");
    r.Dpc();
    ck(r.Count('D') == 3, "el envio pendiente se avisa");
    WifiCore_Shutdown(&core);
}

// --- Varios hilos ------------------------------------------------------------
struct Slot { volatile LONG alive; volatile LONG inside; };
struct Stress {
    NetBridgeCore* c;
    SRWLOCK lock;
    Slot slot[4];
    volatile LONG stop, bad, sent, done, frames;
};
static Stress g_s;
static u32 sLock(void*) { AcquireSRWLockExclusive(&g_s.lock); return 0; }
// --- Lo mismo con el movil por USB: consola -> puente -> RNDIS/NCM/ECM -> red y vuelta ---
static std::vector<Frame> g_usbGot;
static void uTake(void*, const u8* e, u32 n) { g_usbGot.push_back(Frame(e, e + n)); }

static void TestTether() {
    for (u8 kind = TETHER_RNDIS; kind <= TETHER_ECM; ++kind) {
        Rig r;
        NetLoopback net;
        NetLoopback_Init(&net);
        NcmParams ncm;
        memset(&ncm, 0, sizeof(ncm));
        ncm.divisor = 4; ncm.align = 4; ncm.outMax = 16384;
        r.Up();
        r.Add(A);
        r.Links();
        u32 bad = 0;
        const Frame ask[2] = { Dhcp(1, false, NULL, NULL), Dhcp(3, false, kLoopClientIp, kLoopRouterIp) };
        for (u32 i = 0; i < 2; ++i) {
            ck(Tx(r, A, ask[i], i), "la consola envia");
            u8 b[1514], usb[TETHER_TX_BYTES];
            const u32 n = NbCore_PopTx(r.c, b, sizeof(b));
            u32 t = Tether_Pack(kind, &ncm, static_cast<u16>(i), b, n, usb, sizeof(usb));
            g_usbGot.clear();
            ck(Tether_Unpack(kind, usb, t, uTake, NULL, &bad) == 1 && memcmp(&g_usbGot[0][6], kSta, 6) == 0, "al movil, con la MAC que dio");
            const Frame up = g_usbGot[0];
            const u32 back = NetLoopback_Handle(&net, &up[0], (u32)up.size(), b, sizeof(b));
            t = Tether_Pack(kind, &ncm, static_cast<u16>(i), b, back, usb, sizeof(usb));
            g_usbGot.clear();
            ck(back != 0 && Tether_Unpack(kind, usb, t, uTake, NULL, &bad) == 1, "respuesta del movil");
            ck(RxF(r, g_usbGot[0]), "la acepta el puente");
            r.Dpc();
        }
        int offers = 0, acks = 0;
        for (size_t i = 0; i < r.ev.size(); ++i) {
            if (r.ev[i].kind != 'F') continue;
            offers += DhcpType(r.ev[i].data) == 2 ? 1 : 0;
            acks += DhcpType(r.ev[i].data) == 5 ? 1 : 0;
        }
        ck(offers == 1 && acks == 1 && bad == 0 && r.Count('D', A) == 2, "la consola obtiene IP por el movil");
    }
}

static void sUnlock(void*, u32) { ReleaseSRWLockExclusive(&g_s.lock); }
static void sNop(void*) {}
static void sMark(void*, void* x, bool) { if (!((Slot*)x)->alive) InterlockedIncrement(&g_s.bad); }
static bool sJoined(void*, const u8*) { return false; }
static void sCall(void* x) {
    Slot* s = (Slot*)x;
    InterlockedIncrement(&s->inside);
    if (!s->alive) InterlockedIncrement(&g_s.bad);
    for (volatile int i = 0; i < 50; ++i) {}
    if (!s->alive) InterlockedIncrement(&g_s.bad);
    InterlockedDecrement(&s->inside);
}
static void sFrame(void*, void* x, u8*, u32, u8) { sCall(x); InterlockedIncrement(&g_s.frames); }
static void sDone(void*, void* x, void*) { sCall(x); InterlockedIncrement(&g_s.done); }
static void sLink(void*, void* x) { sCall(x); }
static DWORD WINAPI sDeliver(void*) { while (!g_s.stop) NbCore_Deliver(g_s.c, 16); return 0; }
static DWORD WINAPI sWifi(void*) {
    u8 b[1514];
    const Frame f = Eth(kAll, kPeer, 0x0800, 200);
    for (u32 i = 0; !g_s.stop; ++i) {
        NbCore_PopTx(g_s.c, b, sizeof(b));
        NbCore_Receive(g_s.c, &f[0], 200);
        if (i % 64 == 0) NbCore_SetLink(g_s.c, (i / 64) % 4 != 0);
        NbCore_NotifyNext(g_s.c);
        if (NbCore_ScanBegin(g_s.c)) {      // solo los que estan en la lista del kernel
            for (int k = 0; k < 4; ++k) if (g_s.slot[k].alive == 2) NbCore_ScanAdd(g_s.c, &g_s.slot[k], kRetail);
            NbCore_ScanEnd(g_s.c);
        }
    }
    return 0;
}
static DWORD WINAPI sClient(void* p) {
    Slot* s = &g_s.slot[(size_t)p];
    const Frame f = Eth(kPeer, kConsole, 0x0800, 200);
    while (!g_s.stop) {
        s->alive = 1;
        NbCore_ArriveBegin(g_s.c);
        InterlockedExchange(&s->alive, 2);
        NbCore_ArriveEnd(g_s.c, s, kRetail);
        for (int i = 0; i < 40; ++i) if (NbCore_Xmit(g_s.c, s, &f[0], 200, NULL)) InterlockedIncrement(&g_s.sent);
        NbCore_LeaveBegin(g_s.c, s);
        do NbCore_DrainLeaving(g_s.c, s); while (!NbCore_Gone(g_s.c, s, false, false));
        InterlockedExchange(&s->alive, 1);  // el NicDetach original lo saca de la lista
        InterlockedExchange(&s->alive, 0);
        NbCore_LeaveEnd(g_s.c);
        if (s->inside) InterlockedIncrement(&g_s.bad);
    }
    return 0;
}
static void TestThreads() {
    memset(&g_s, 0, sizeof(g_s));
    InitializeSRWLock(&g_s.lock);
    g_s.c = new NetBridgeCore;
    const NetBridgeHost h = { NULL, sLock, sUnlock, sNop, sNop, sMark, sJoined, sFrame, sDone, sLink };
    NbCore_Init(g_s.c, &h);
    NbCore_SetMacs(g_s.c, kSta, kConsole);
    NbCore_Activate(g_s.c);
    HANDLE t[6];
    t[0] = CreateThread(NULL, 0, sDeliver, NULL, 0, NULL);
    t[1] = CreateThread(NULL, 0, sWifi, NULL, 0, NULL);
    for (size_t i = 0; i < 4; ++i) t[2 + i] = CreateThread(NULL, 0, sClient, (void*)i, 0, NULL);
    Sleep(2000);
    InterlockedExchange(&g_s.stop, 1);
    ck(WaitForMultipleObjects(6, t, TRUE, 10000) == WAIT_OBJECT_0, "hilos: sin bloqueos");
    ck(g_s.bad == 0, "hilos: ningun cliente usado tras irse");
    ck(g_s.sent > 0 && g_s.sent == g_s.done, "hilos: un aviso por envio");
    ck(g_s.frames > 0, "hilos: hubo recepcion");
}

static void TestConfig(const char* dir) {
    static const struct { const char* text; u8 prefer; bool loop; } c[] = {
        { "wifi=1\nconfig_end=1\n", 0, false }, { "net_prefer=wifi\nconfig_end=1\n", 1, false },
        { "net_prefer=enet\nconfig_end=1\n", 0, false }, { "net_prefer=wifi2\nconfig_end=1\n", 0, false },
        { "net_prefer=\nconfig_end=1\n", 0, false }, { "net_prefer=wifi \ndiag_net_loopback=1\nconfig_end=1\n", 1, true },
        { "diag_net_loopback=2\nconfig_end=1\n", 0, false }
    };
    char path[600];
    _snprintf(path, sizeof(path) - 1, "%s\\config.ini", dir);
    path[sizeof(path) - 1] = 0;
    AnyLinkConfig cfg;
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); ++i) {
        FILE* f = fopen(path, "wb");
        if (f) { fputs(c[i].text, f); fclose(f); }
        ck(f && LoadAnyLinkConfig(dir, cfg) && cfg.netPrefer == c[i].prefer && cfg.netLoopback == c[i].loop, c[i].text);
    }
    DeleteFileA(path);
    LoadAnyLinkConfig(dir, cfg);
    ck(cfg.netPrefer == 0 && !cfg.netLoopback && !cfg.wifiEnabled, "por defecto: enet y sin red simulada");
}

int main(int argc, char** argv) {
    TestTx();
    TestTxLimits();
    TestRx();
    TestMacs();
    TestLink();
    TestLinkVsFrames();
    TestClients();
    TestReenter();
    TestTurn();
    TestPrefer();
    TestSwitch();
    TestLoopback();
    TestEndToEnd();
    TestTether();
    TestThreads();
    TestConfig(argc > 1 ? argv[1] : ".");
    printf("test_net_bridge: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
