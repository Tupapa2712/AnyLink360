// SPDX-License-Identifier: GPL-3.0-or-later
// Arranque de los mandos Xbox One por cable de terceros: gip.c de verdad con reloj
// simulado y los paquetes que mandan xpad y SDL.
#include "x12a_test.h"
#include "../../src/config_store.h"
static void* aj_malloc(size_t n) { return malloc(n); }
static void* aj_calloc(size_t a, size_t b) { return calloc(a, b); }
static void aj_free(void* p) { free(p); }
#include "../../src/ampjack/core/gip.c"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
int xa_debug = 0;
static u64 g_now = 1000u;
void xa_log(const char*, ...) {}
u64 xa_now_ms(void) { return g_now; }
int xa_random(void* p, int n) { memset(p, 7, n); return 0; }
u32 xa_guitar_tilt(void) { return 0; }
int xa_dongle_send(struct xa_client*, const u8*, int, enum xa_dongle_queue) { return 0; }
int xa_dongle_set_key(struct xa_client*, const u8*, int) { return 0; }

struct Sent { u8 d[80]; int len; u64 at; };
static Sent g_tx[256];
static int g_n = 0;
static int Send(void*, const u8* d, int len) {
    if (g_n < 256) { memcpy(g_tx[g_n].d, d, len > 80 ? 80 : len); g_tx[g_n].len = len; g_tx[g_n].at = g_now; ++g_n; }
    return 0;
}
static void Ready(gip_client*) {}
static void Input(gip_client*, const gip_gamepad_state*) {}
static void Gone(gip_client*) {}
static gip_ops g_ops;
static gip_transport g_tr;

// Posicion del paquete (el numero de orden, byte 2, no cuenta) o -1.
static int Find(const u8* p, int len, int from = 0) {
    for (int i = from; i < g_n; ++i)
        if (g_tx[i].len == len && !memcmp(g_tx[i].d, p, 2) && !memcmp(g_tx[i].d + 3, p + 3, len - 3)) return i;
    return -1;
}
static const u8 kPower[] = { 0x05, 0x20, 0, 0x01, 0x00 };
static const u8 kLed[] = { 0x0A, 0x20, 0, 0x03, 0x00, 0x01, 0x14 };
static const u8 kAuthDone[] = { 0x06, 0x20, 0, 0x02, 0x01, 0x00 };
static const u8 kAck[] = { 0x01, 0x20, 0, 0x09, 0x00, 0x04, 0x20, 0x3A, 0x00, 0x00, 0x00, 0x80, 0x00 };
static const u8 kPulse[] = { 0x09, 0x00, 0, 0x09, 0x00, 0x0F, 0x00, 0x00, 0x1D, 0x1D, 0xFF, 0x00, 0x00 };
static const u8 kStop[] = { 0x09, 0x00, 0, 0x09, 0x00, 0x0F, 0x00, 0x00, 0x00, 0x00, 0xFF, 0x00, 0xEB };
static const u8 kIdentify[] = { 0x04, 0x20, 0, 0x00 };
#define FIND(p) Find(p, sizeof(p))
#define FIND_FROM(p, from) Find(p, sizeof(p), from)

static gip_client* Open(u16 vid, u16 pid) {
    g_n = 0;
    gip_client* gc = gip_client_new_transport(&g_tr, NULL, 0, &g_ops, NULL);
    gc->usb_vid = vid;
    gc->usb_pid = pid;
    return gc;
}
static void Poll(gip_client* gc, u32 ms) { for (u32 t = 0; t < ms; t += 5) { g_now += 5; gip_poll(gc); } }
static void Rx(gip_client* gc, u8 cmd, const u8* data, u8 len) {
    u8 pkt[160] = { cmd, GIP_OPT_INTERNAL, 1, len };
    memcpy(pkt + 4, data, len);
    gip_rx(gc, pkt, 4 + len);
}
static void Announce(gip_client* gc, u16 vid, u16 pid) {
    u8 a[28] = { 0 };
    put_le16(a + 8, vid); put_le16(a + 10, pid);
    Rx(gc, GIP_CMD_ANNOUNCE, a, 28);
}
static void Identify(gip_client* gc) {
    u8 id[64] = { 0 };
    put_le16(id + 26, 16);
    id[32] = 1; put_le16(id + 33, 26);
    memcpy(id + 35, "Windows.Xbox.Input.Gamepad", 26);
    Rx(gc, GIP_CMD_IDENTIFY, id, 61);
}

int main() {
    g_tr.send = Send;
    g_tr.wired = true;
    g_ops.ready = Ready; g_ops.input = Input; g_ops.gone = Gone;

    // Microsoft: como antes. Espera 1,5 s, pregunta, y despues arranca a ciegas.
    gip_client* gc = Open(0x045E, 0x02EA);
    Poll(gc, 1495); CHECK(g_n == 0);
    Poll(gc, 20); CHECK(FIND(kIdentify) == 0);
    Poll(gc, 1600);
    CHECK(FIND(kPower) == 1 && FIND(kLed) == 2 && FIND(kStop) > 2);
    CHECK(FIND(kAuthDone) < 0 && FIND(kPulse) < 0 && FIND(kAck) < 0);
    CHECK(gip_has_trigger_motors(gc));
    gip_client_free(gc);

    // Microsoft que se anuncia: saludo largo, sin nada nuevo.
    gc = Open(0x045E, 0x0B12);
    Announce(gc, 0x045E, 0x0B12); Identify(gc);
    CHECK(gc->ready && !gc->fallback && FIND(kAuthDone) < 0 && FIND(kPulse) < 0 && FIND(kStop) > 0);
    gip_client_free(gc);

    // PDP mudo: se le pregunta a los 0,5 s y recibe el saludo corto de xpad y SDL.
    gc = Open(0x0E6F, 0x0246);
    Poll(gc, 520); CHECK(FIND(kIdentify) == 0);
    Poll(gc, 1600);
    const int pw = FIND(kPower), led = FIND(kLed), au = FIND(kAuthDone), st = FIND(kStop);
    CHECK(pw == 1 && led == 2 && au == 3 && st == 4 && gc->ready);
    CHECK(FIND(kAck) < 0 && !gip_has_trigger_motors(gc));
    // Si despues se anuncia (estaba apagado), arranque normal con el saludo largo.
    g_n = 0;
    Announce(gc, 0x0E6F, 0x0246);
    CHECK(!gc->auth.done);
    Identify(gc);
    CHECK(gc->ready && !gc->fallback && FIND(kAuthDone) < 0 && FIND(kPower) >= 0);
    gip_client_free(gc);

    // PDP que contesta: igual que antes.
    gc = Open(0x0E6F, 0x02AB);
    Announce(gc, 0x0E6F, 0x02AB); Identify(gc);
    CHECK(gc->ready && FIND(kAuthDone) < 0);
    gip_client_free(gc);

    // Titanfall 2 (PDP 0165) y Hori 0067: primero el acuse de la identificacion.
    const u16 ackIds[2][2] = { { 0x0E6F, 0x0165 }, { 0x0F0D, 0x0067 } };
    for (int i = 0; i < 2; ++i) {
        gc = Open(ackIds[i][0], ackIds[i][1]);
        Poll(gc, 3200);
        CHECK(FIND(kAck) == 1 && FIND(kPower) == 2);
        gip_client_free(gc);
    }

    // PowerA: impulso de motores y parada pasados 10 ms (el mando pierde los seguidos).
    const u16 pulse[3] = { 0x541A, 0x542A, 0x543A };
    for (int i = 0; i < 3; ++i) {
        gc = Open(0x24C6, pulse[i]);
        Announce(gc, 0x24C6, pulse[i]); Identify(gc);
        const int p = FIND(kPulse);
        CHECK(p > 0 && FIND(kStop) < 0);
        Poll(gc, 100);
        int stop = -1; // la parada de gip_poll puede llevar otra duracion: bastan los motores a 0
        for (int k = p + 1; k < g_n; ++k)
            if (g_tx[k].d[0] == 0x09 && !g_tx[k].d[6] && !g_tx[k].d[7] && !g_tx[k].d[8] && !g_tx[k].d[9]) { stop = k; break; }
        CHECK(stop > p && g_tx[stop].at >= g_tx[p].at + 10 && g_tx[stop].at <= g_tx[p].at + 20);
        gip_client_free(gc);
    }
    gc = Open(0x24C6, 0x561A);
    Announce(gc, 0x24C6, 0x561A); Identify(gc);
    CHECK(FIND(kPulse) < 0 && FIND(kStop) > 0);
    gip_client_free(gc);

    // Razer Wolverine V2: su saludo corto de siempre.
    gc = Open(0x1532, 0x0A29);
    gc->simple_auth = true;
    Announce(gc, 0x1532, 0x0A29); Identify(gc);
    CHECK(FIND(kAuthDone) > 0 && gc->auth.done);
    gip_client_free(gc);

    // Por el adaptador inalambrico no hay VID:PID de USB: manda el del anuncio.
    gc = Open(0, 0);
    Announce(gc, 0x045E, 0x0B12);
    CHECK(gip_has_trigger_motors(gc));
    gip_client_free(gc);
    return Finish("test_gip_start");
}
