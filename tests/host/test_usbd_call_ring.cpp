// SPDX-License-Identifier: GPL-3.0-or-later
// Cola de llamadas USBD (src/usbd_call_ring.h): llena, con varios hilos y con los
// contadores dando la vuelta. Que quien llama se entere de una perdida lo comprueba la
// firma: UsbdDpc_QueueAsync devolvia void antes de X12a.
#include "x12a_test.h"
#include "src/usbd_call_ring.h"
#include "src/usb_bt_driver.h"

typedef bool (*QueueAsyncFn)(void*, void*);
template <QueueAsyncFn F> struct MustReturnBool {};
typedef MustReturnBool<&UsbdDpc_QueueAsync> assert_queue_async_returns_bool;

struct Call { volatile LONG ready; u32 op; void* node; void* trb; u32 tag; u32 gen; void* request; };
typedef UsbdCallRing<Call, 64u> Ring;
static Ring g_ring;

static Call Make(u32 tag) {
    Call c;
    memset(&c, 0, sizeof(c));
    c.op = tag * 3u;
    c.tag = tag;
    c.gen = ~tag;
    return c;
}
static bool Good(const Call& c) { return c.op == c.tag * 3u && c.gen == ~c.tag; }

static void TestFull(LONG start) {
    memset(&g_ring, 0, sizeof(g_ring));
    g_ring.head = start;
    g_ring.tail = static_cast<unsigned int>(start);
    for (u32 i = 0u; i < 64u; ++i) CHECK(g_ring.TryPost(Make(i)) == USBD_CALL_OK);
    // Llena: se rechaza y las 64 entradas siguen como estaban.
    for (u32 i = 0u; i < 1000u; ++i) CHECK(g_ring.TryPost(Make(5000u + i)) == USBD_CALL_FULL);
    CHECK(g_ring.highWater == 64);
    Call c;
    for (u32 i = 0u; i < 64u; ++i) CHECK(g_ring.TryPop(c) && Good(c) && c.tag == i);
    CHECK(!g_ring.TryPop(c));
    CHECK(g_ring.TryPost(Make(7u)) == USBD_CALL_OK && g_ring.TryPop(c) && c.tag == 7u);
}

static const u32 kThreads = 3u, kPerThread = 200000u;
static DWORD WINAPI Producer(LPVOID p) {
    const u32 id = static_cast<u32>(reinterpret_cast<size_t>(p));
    for (u32 i = 0u; i < kPerThread;) {
        const UsbdCallPost r = g_ring.TryPost(Make((id << 24) | i));
        if (r == USBD_CALL_OK) ++i;
        else if (r == USBD_CALL_FULL) SwitchToThread();
    }
    return 0u;
}
static void TestProducers() {
    memset(&g_ring, 0, sizeof(g_ring));
    g_ring.head = 0x7FFFF000;       // cambia de signo durante la prueba
    g_ring.tail = 0x7FFFF000u;
    HANDLE t[kThreads];
    for (u32 i = 0u; i < kThreads; ++i) t[i] = CreateThread(NULL, 0, Producer, reinterpret_cast<LPVOID>(static_cast<size_t>(i)), 0, NULL);
    u32 next[kThreads];
    memset(next, 0, sizeof(next));
    u32 got = 0u, bad = 0u;
    Call c;
    while (got < kThreads * kPerThread) {
        if (!g_ring.TryPop(c)) { SwitchToThread(); continue; }
        const u32 id = c.tag >> 24;
        if (!Good(c) || id >= kThreads || (c.tag & 0xFFFFFFu) != next[id]) ++bad;
        else ++next[id];
        ++got;
    }
    WaitForMultipleObjects(kThreads, t, TRUE, INFINITE);
    for (u32 i = 0u; i < kThreads; ++i) CloseHandle(t[i]);
    CHECK(bad == 0u);
    CHECK(!g_ring.TryPop(c));
    CHECK(g_ring.highWater <= 64);
}

int main(int, char**) {
    TestFull(0);
    TestFull(0x7FFFFFE0);
    TestFull(-32);
    TestProducers();
    return Finish("test_usbd_call_ring");
}
