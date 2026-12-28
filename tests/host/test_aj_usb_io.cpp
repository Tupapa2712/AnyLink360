// SPDX-License-Identifier: GPL-3.0-or-later
// Transferencias USB de AmpJack con platform_360.c de verdad y un USBD simulado:
// errores repetidos en IN, y paso de la cola OUT asincrona a la sincrona.
#include <windows.h>
#include "x12a_test.h"
#define AJ_SHIM_XBOXKRNL_H
#define AJ_MSVC_COMPAT_H
// msvc_inc/stdint.h cede los tipos a aj_msvc_compat.h, que aqui no entra.
typedef signed char int8_t; typedef short int16_t; typedef int int32_t; typedef long long int64_t;
typedef unsigned char uint8_t; typedef unsigned short uint16_t; typedef unsigned int uint32_t; typedef unsigned long long uint64_t;
typedef LONG NTSTATUS;
static unsigned long long g_ms = 1000;
#define __lwsync() ((void)0)
static unsigned int aj_ctz32(unsigned int v) { unsigned long i = 32; _BitScanForward(&i, v); return i; }
static unsigned long long aj_mftb64() { return g_ms * 50000ULL; }
static void* ExAllocatePool(ULONG n) { // punteros de 32 bits, como en la consola
    static char* base = (char*)VirtualAlloc((void*)0x20000000, 4 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    static ULONG used = 0;
    void* p = base + used; used += (n + 4095) & ~4095u;
    return used <= (4u << 20) ? p : NULL;
}
static void ExFreePool(void*) {}
static void XeCryptRandom(void* p, ULONG n) { memset(p, 1, n); }
static void Pump();
static void KeDelayExecutionThread(int, int, long long* t) { g_ms += (unsigned long long)(-*t / 10000); Pump(); }
void* aj_malloc(size_t size); void* aj_calloc(size_t n, size_t size); void aj_free(void* p);
void xa_log(const char* fmt, ...);
unsigned char Aj_UsbdProcessor(void) { return 3; }
#include "../../src/ampjack/xbox360/platform_360.c"

static struct xa_usb g_u;
static kdpc360* g_dpc;
static int g_dpcQueued, g_inQueued, g_double, g_inline, g_depth, g_maxDepth, g_cancels;
static struct xa_xfer* g_outNow;      // OUT que tiene USBD
static int g_outFinish;               // 1: el OUT termina al siguiente paso
static long g_inStatus;               // respuesta inmediata del IN; 1 = se queda pendiente
static struct xa_xfer* g_inNow;

static void Init(kdpc360* d, void*, void*) { g_dpc = d; }
static uint32_t Insert(kdpc360*, void*, void*) { g_dpcQueued = 1; return 1; }
static void Queue(void*, void* t) {
    struct xa_xfer* x = (struct xa_xfer*)t;
    if (x == &g_u.bulk_out) { if (g_outNow) ++g_double; g_outNow = x; return; }
    ++g_inQueued;
    g_inNow = x;
    if (g_inStatus == 1) return;
    if (g_inQueued > 2000) return;    // con el codigo viejo no acaba nunca
    ++g_depth; if (g_depth > g_maxDepth) g_maxDepth = g_depth;
    g_inNow = NULL;
    XaInDone(&x->c.t, g_inStatus);
    --g_depth;
}
static void Cancel(void* t) { ++g_cancels; struct xa_xfer* x = (struct xa_xfer*)t; if (g_outNow == x) { g_outNow = NULL; XaTransferDone(&x->c.t, (long)0xC0000120); } }
static void Pump() {
    if (g_dpcQueued) { g_dpcQueued = 0; XaCallDpc(g_dpc, 0, 0, 0); }
    if (g_outNow && g_outFinish) { struct xa_xfer* x = g_outNow; g_outNow = NULL; XaTransferDone(&x->c.t, 0); }
}
#ifdef X12D_OLD
static void xa_usb_in_service(struct xa_usb*, u32) {}
#endif

int main() {
    ke_dpc.initialize = (void (*)(kdpc360*, void*, void*))Init; ke_dpc.insert = Insert; ke_dpc.usbd_processor = 3;
    usbd.queue_async_transfer = Queue; usbd.cancel_async_transfer = Cancel;
    xa_usbd_calls_init();
    g_u.node = &g_u;
    static __declspec(align(4096)) u8 bigbuf[0x1000];
    memset(bigbuf, 0, sizeof bigbuf);

    // El dispositivo contesta con error a todo: el DPC no puede girar sin fin.
    g_inStatus = (long)0xC0050002;
    CHECK(xa_usb_start_in(&g_u, &g_u.in_cmd[0], 0x85, bigbuf, 0x1000) == 0);
    Pump();
    CHECK(g_inQueued <= 16);
    CHECK(g_u.in_cmd[0].done == 1);
    // El hilo la rearma despacio, sin dejar de intentarlo.
    int before = g_inQueued;
    for (int i = 0; i < 1000; ++i) { g_ms += 1; xa_usb_in_service(&g_u, (u32)g_ms); Pump(); }
    CHECK(g_inQueued - before >= 3 && g_inQueued - before <= 5);
    // Se recupera: vuelve al reenvio inmediato.
    g_inStatus = 1;
    for (int i = 0; i < 300 && !g_inNow; ++i) { g_ms += 1; xa_usb_in_service(&g_u, (u32)g_ms); Pump(); }
    CHECK(g_inNow == &g_u.in_cmd[0] && !g_u.in_cmd[0].done);
    if (g_inNow) {
        for (int i = 0; i < 100; ++i) { struct xa_xfer* x = g_inNow; g_inNow = NULL; if (!x) break; XaInDone(&x->c.t, 0); }
        CHECK(g_inNow != NULL);
        // Un error suelto entre lecturas buenas no la aparca.
        for (int i = 0; i < 100 && g_inNow; ++i) { struct xa_xfer* x = g_inNow; g_inNow = NULL; XaInDone(&x->c.t, (i % 4) ? (long)0xC0050002 : 0); }
        CHECK(g_inNow != NULL);
        // Cancelada: ni reenvio ni rearme.
        struct xa_xfer* x = g_inNow; g_inNow = NULL; before = g_inQueued;
        if (x) XaInDone(&x->c.t, (long)0xC0000120);
        for (int i = 0; i < 600; ++i) { g_ms += 1; xa_usb_in_service(&g_u, (u32)g_ms); Pump(); }
        CHECK(g_inQueued == before);
    }

    // Parada con un OUT asincrono todavia en USBD: la via sincrona usa el mismo bloque.
    const u8 pkt[4] = { 1, 2, 3, 4 };
    g_outFinish = 0;
    xa_usb_out_async(1);
    xa_usb_bulk_out(&g_u, 4, pkt, 4); xa_usb_bulk_out(&g_u, 4, pkt, 4);
    Pump();
    CHECK(g_outNow != NULL);
    xa_usb_out_async(0);
    CHECK(g_outNow == NULL);
    g_outFinish = 1;
    CHECK(xa_usb_bulk_out(&g_u, 4, pkt, 4) == 0);
    CHECK(g_double == 0);
    CHECK(g_u.broken == 0);
    // Y si termina sola, no se cancela nada.
    xa_usb_out_async(1); xa_usb_bulk_out(&g_u, 4, pkt, 4); g_dpcQueued = 0; XaCallDpc(g_dpc, 0, 0, 0);
    g_cancels = 0; xa_usb_out_async(0);
    CHECK(g_cancels == 0 && g_outNow == NULL);
    return Finish("test_aj_usb_io");
}
