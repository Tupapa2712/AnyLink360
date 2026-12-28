// SPDX-License-Identifier: GPL-3.0-or-later
// Recuperacion del adaptador con una transferencia a medio copiar. Usa el reensamblador,
// los anillos y la cola de llamadas del plugin; un hilo hace de DPC de USBD y otro de
// worker. "viejo" repite el procedimiento anterior a X12a (el worker pone a cero desde
// otra CPU) para ver que la prueba lo detecta.
#include "x12a_test.h"
#include "src/bt_rx_path.h"
#include "src/usbd_call_ring.h"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

struct Call { volatile LONG ready; u32 op; void* node; void* trb; u32 tag; LONG gen; void* request; };
enum { OP_RESET_RX = 7 };

struct Guarded {
    BtRxPath rx;
    u8       guard[4096];
};
static Guarded g;
static UsbdCallRing<Call, 64u> g_calls;
static volatile LONG g_resetDone = 0;

// Lo que hace el DPC de USBD al vaciar la cola.
static void DrainCalls() {
    Call c;
    while (g_calls.TryPop(c)) {
        if (c.op == OP_RESET_RX) {
            BtRx_ResetFromProducer(g.rx);
            InterlockedIncrement(&g_resetDone);
        }
    }
}
static void AskReset() {
    Call c;
    memset(&c, 0, sizeof(c));
    c.op = OP_RESET_RX;
    while (g_calls.TryPost(c) != USBD_CALL_OK) SwitchToThread();
}

static void OnAcl(void*, const u8* pkt, u16 len) { BtRx_PushAcl(g.rx, pkt, len, 0u); }

// Paquete ACL: cabecera de 4, numero de orden y relleno derivado de el.
static u16 MakeAcl(u8* p, u32 seq) {
    const u16 data = static_cast<u16>(8u + (seq * 37u) % 600u);
    p[0] = 0x01u; p[1] = 0x20u;
    p[2] = static_cast<u8>(data); p[3] = static_cast<u8>(data >> 8);
    memcpy(p + 4, &seq, 4);
    for (u16 i = 4u; i < data; ++i) p[4 + i] = static_cast<u8>(seq + i);
    return static_cast<u16>(data + 4u);
}
static bool GoodAcl(const u8* p, u16 len, u32& seq) {
    if (len < 12u) return false;
    const u16 data = static_cast<u16>(p[2] | (p[3] << 8));
    if (data + 4u != len) return false;
    memcpy(&seq, p + 4, 4);
    for (u16 i = 4u; i < data; ++i) if (p[4 + i] != static_cast<u8>(seq + i)) return false;
    return true;
}

// --- 1. El reinicio cae justo mientras se extrae un paquete ------------------------
static bool g_old = false;
static int  g_midCount = 0;
static void OnAclMidReset(void*, const u8* pkt, u16 len) {
    BtRx_PushAcl(g.rx, pkt, len, 0u);
    if (g_midCount++ != 0) return;
    // Aqui, con Feed a medias en la CPU 2, el worker de la CPU 5 recupera el adaptador.
    if (g_old) {
        memset(&g.rx.aclReasm, 0, sizeof(g.rx.aclReasm));
        InterlockedExchange(&g.rx.aclProd, 0);
        InterlockedExchange(&g.rx.aclCons, 0);
    } else {
        AskReset();
    }
}
static int FeedCatch(const u8* chunk, u16 n) {
    __try {
        HciUsb_AclReasmFeed(&g.rx.aclReasm, chunk, n, OnAclMidReset, NULL);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}
static void TestResetMidFeed() {
    memset(&g.rx, 0, sizeof(g.rx));
    memset(g.guard, 0xA5, sizeof(g.guard));
    // Memoria vecina con contenido reconocible: un memmove de 64 KB la desplaza.
    for (int i = 1; i < kHciEvtRingCap; ++i) memset(g.rx.evtRing[i].data, 0x40 + i, kHciEvtMaxBytes);
    u8 chunk[2 * kAclMaxBytes];
    u16 n = 0u;
    // Un paquete entero y el principio de otro en la misma transferencia.
    n = MakeAcl(chunk, 0u);
    n = static_cast<u16>(n + (MakeAcl(chunk + n, 1u), 20u));
    const int crashed = FeedCatch(chunk, n);
    CHECK(crashed == 0);
    int touched = 0;
    for (size_t i = 0; i < sizeof(g.guard); ++i) touched += g.guard[i] != 0xA5u;
    for (int i = 1; i < kHciEvtRingCap; ++i) {
        const HciEvtSlot& s = g.rx.evtRing[i];
        touched += s.len != 0u || s.stampUs != 0u;
        for (size_t k = 0; k < kHciEvtMaxBytes; ++k) touched += s.data[k] != static_cast<u8>(0x40 + i);
    }
    if (touched) printf("memoria vecina cambiada: %d bytes\n", touched);
    CHECK(touched == 0);
    CHECK(g.rx.aclReasm.len <= sizeof(g.rx.aclReasm.buf));
    if (g_old) return;
    DrainCalls();
    u8 out[kAclMaxBytes];
    u16 len = 0u;
    u32 stamp = 0u;
    CHECK(!BtRx_PopAcl(g.rx, out, len, sizeof(out), stamp));    // lo anterior se descarta
    n = MakeAcl(chunk, 9u);
    HciUsb_AclReasmFeed(&g.rx.aclReasm, chunk, n, OnAcl, NULL);
    u32 seq = 0u;
    CHECK(BtRx_PopAcl(g.rx, out, len, sizeof(out), stamp) && GoodAcl(out, len, seq) && seq == 9u);
}

// --- 2. Miles de recuperaciones con el trafico en marcha ----------------------------
static volatile LONG g_stop = 0;
static volatile LONG g_lastSeq = 0;
static DWORD WINAPI DpcThread(LPVOID) {
    u8 pkt[kAclMaxBytes];
    u32 seq = 1u;
    while (LfLoad(&g_stop) == 0) {
        const u16 n = MakeAcl(pkt, seq);
        InterlockedExchange(&g_lastSeq, static_cast<LONG>(seq));
        ++seq;
        for (u16 off = 0u; off < n;) {
            const u16 part = static_cast<u16>((n - off) < 64u ? (n - off) : 64u);
            HciUsb_AclReasmFeed(&g.rx.aclReasm, pkt + off, part, OnAcl, NULL);
            off = static_cast<u16>(off + part);
            // Una recuperacion puede cortar un paquete por la mitad: el resto se tira.
            const LONG before = LfLoad(&g_resetDone);
            DrainCalls();
            if (LfLoad(&g_resetDone) != before) break;
        }
        const u8 evt[6] = { 0x0Eu, 4u, 1u, static_cast<u8>(seq), 0u, static_cast<u8>(seq ^ 0x5Au) };
        BtRx_PushEvt(g.rx, evt, sizeof(evt), 0u);
        if (BtRx_AclCount(g.rx) > kAclRxRingCap - 2) SwitchToThread();
    }
    DrainCalls();
    return 0u;
}
static void TestManyRecoveries() {
    memset(&g.rx, 0, sizeof(g.rx));
    // Los contadores de los anillos dan la vuelta a mitad de la prueba.
    g.rx.aclProd = g.rx.aclCons = g.rx.aclDiscardTo = 0x7FFFFF00;
    g.rx.evtProd = g.rx.evtCons = g.rx.evtDiscardTo = static_cast<LONG>(0xFFFFFF00u);
    g_calls.head = 0x7FFFFFF0;
    g_calls.tail = 0x7FFFFFF0u;
    InterlockedExchange(&g_resetDone, 0);
    HANDLE t = CreateThread(NULL, 0, DpcThread, NULL, 0, NULL);
    u8 out[kAclMaxBytes];
    u16 len = 0u;
    u32 stamp = 0u, last = 0u, got = 0u, evts = 0u;
    int bad = 0, stale = 0;
    for (int cycle = 0; cycle < 20000; ++cycle) {
        for (int k = 0; k < 4; ++k) {
            u32 seq = 0u;
            if (BtRx_PopAcl(g.rx, out, len, sizeof(out), stamp)) {
                if (!GoodAcl(out, len, seq) || seq <= last) ++bad;
                last = seq;
                ++got;
            }
            if (BtRx_PopEvt(g.rx, out, len, sizeof(out), stamp)) {
                if (len != 6u || out[5] != static_cast<u8>(out[3] ^ 0x5Au)) ++bad;
                ++evts;
            }
        }
        const LONG want = LfLoad(&g_resetDone) + 1;
        const LONG seqAtAsk = LfLoad(&g_lastSeq);
        AskReset();
        while (LfLoad(&g_resetDone) - want < 0) SwitchToThread();
        u32 seq = 0u;
        if (BtRx_PopAcl(g.rx, out, len, sizeof(out), stamp)) {
            if (!GoodAcl(out, len, seq) || seq <= last) ++bad;
            if (static_cast<LONG>(seq) < seqAtAsk) ++stale;   // datos de antes de la recuperacion
            last = seq;
            ++got;
        }
    }
    InterlockedExchange(&g_stop, 1);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    CHECK(bad == 0);
    CHECK(stale == 0);
    CHECK(got > 1000u && evts > 1000u);
    CHECK(LfLoad(&g_resetDone) == 20000);
    printf("20000 recuperaciones: %u paquetes ACL y %u eventos, %d malos\n", got, evts, bad);
}

// --- 3. Anillo lleno: se cuenta y se frena, no se pisa ------------------------------
static void TestFull() {
    memset(&g.rx, 0, sizeof(g.rx));
    u8 p[kAclMaxBytes];
    for (u32 i = 0u; i < 70u; ++i) {
        const u16 n = MakeAcl(p, i);
        BtRx_PushAcl(g.rx, p, n, i);
    }
    CHECK(g.rx.aclDropped == 6 && g.rx.aclBackpressure == 1);
    u16 len = 0u;
    u32 stamp = 0u, seq = 0u;
    for (u32 i = 0u; i < 64u; ++i) {
        CHECK(BtRx_PopAcl(g.rx, p, len, sizeof(p), stamp) && GoodAcl(p, len, seq) && seq == i && stamp == i);
    }
    CHECK(!BtRx_PopAcl(g.rx, p, len, sizeof(p), stamp));
}

int main(int argc, char** argv) {
    g_old = argc > 1 && strcmp(argv[1], "viejo") == 0;
    TestResetMidFeed();
    if (!g_old) {
        TestManyRecoveries();
        TestFull();
    }
    return Finish("test_bt_rx_path");
}
