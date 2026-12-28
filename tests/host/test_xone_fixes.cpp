// SPDX-License-Identifier: GPL-2.0-or-later
// Adaptador inalambrico de Xbox: dongle.c y mt76.c de verdad con un chip simulado.
// Correcciones posteriores de dlundqvist/xone: a9a3aea, a12acfd, 3e0be1e, b41bd89, 3c2073b.
#include <windows.h>
#include "x12a_test.h"
#define AJ_MSVC_COMPAT_H
typedef signed char int8_t; typedef short int16_t; typedef int int32_t; typedef long long int64_t;
typedef unsigned char uint8_t; typedef unsigned short uint16_t; typedef unsigned int uint32_t; typedef unsigned long long uint64_t;
static unsigned int aj_ctz32(unsigned int v) { unsigned long i = 32; _BitScanForward(&i, v); return i; }
void* aj_malloc(size_t n) { // la reserva guarda punteros en un LONG
    static char* base = (char*)VirtualAlloc((void*)0x30000000, 16 << 20, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    static size_t used = 0;
    void* p = base + used; used += (n + 63) & ~(size_t)63;
    return used <= (16u << 20) ? p : NULL;
}
void* aj_calloc(size_t a, size_t b) { void* p = aj_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void aj_free(void*) {}
int aj_snprintf(char* b, size_t n, const char*, ...) { if (n) b[0] = 0; return 0; }
#include "../../src/ampjack/core/mt76.c"
#include "../../src/ampjack/core/dongle.c"

int xa_debug = 0;
static u64 g_ms = 1000;
static u32 g_reg[0x4000];             // 64 KB de registros
static int g_failReads, g_gone, g_failLed, g_reads, g_assocSent;
void xa_log(const char*, ...) {}
u64 xa_now_ms(void) { return g_ms; }
void xa_sleep_ms(unsigned int ms) { g_ms += ms; }

int xa_usb_ctrl(struct xa_usb*, u8 type, u8 req, u16 value, u16 index, void* data, u16 len) {
    if (g_gone) return -XA_ENODEV;
    if (type & USB_DIR_IN) {
        ++g_reads;
        if (g_failReads) { --g_failReads; return -XA_EIO; }
        u32 a = (u32)value << 16 | index;
        put_le32(data, req == MT_VEND_MULTI_READ && a < 0x10000 ? g_reg[a / 4] : 0);
        return len;
    }
    if (req == MT_VEND_MULTI_WRITE && len == 4) {
        u32 a = (u32)value << 16 | index, v = get_le32(data);
        if (a == MT_EFUSE_CTRL) v &= ~MT_EFUSE_CTRL_KICK;
        if (a < 0x10000) g_reg[a / 4] = v;
    }
    return len;
}
int xa_usb_bulk_out(struct xa_usb*, u8, const void* data, int len) {
    if (g_gone) return -XA_ENODEV;
    const u8* p = (const u8*)data;
    u32 info = get_le32(p);
    if (FIELD_GET(MT_MCU_MSG_CMD_TYPE, info) == MT_CMD_LED_MODE_OP && (info & MT_MCU_MSG_TYPE_CMD) && g_failLed) return -XA_EIO;
    if (len > 26 && !(info & MT_MCU_MSG_TYPE_CMD) && get_le16(p + 4 + XA_MT_TXWI_LEN) == IEEE80211_STYPE_ASSOC_RESP) ++g_assocSent;
    return 0;
}

static const u8 kPad[6] = { 0x62, 0x45, 0xB4, 1, 2, 3 };
static void Assoc(xa_dongle* d, const u8* to) {
    u8 f[IEEE80211_HDR_3ADDR_LEN + 4]; memset(f, 0, sizeof f);
    memcpy(f + 4, to, 6); memcpy(f + 10, kPad, 6); memcpy(f + 16, to, 6);
    process_frame(d, f, sizeof f, IEEE80211_HDR_3ADDR_LEN, 0);
}

int main() {
    static xa_dongle d;
    memset(&d, 0, sizeof d);
    for (int i = 0; i < 0x4000; ++i) g_reg[i] = 0xA5A5A5A5u; // RAM del chip tras encender
    g_reg[MT_EFUSE_CTRL / 4] = 0;

    // El LED no contesta: el emparejamiento ya ha cambiado y la radio arranca igual.
    g_failLed = 1;
    CHECK(xa_dongle_start(&d) == 0);
    CHECK(d.pairing);
    CHECK(xa_dongle_set_pairing(&d, false) == 0 && !d.pairing);
    g_failLed = 0;
    CHECK(xa_dongle_set_pairing(&d, true) == 0 && d.pairing);

    // Ningun hueco de cliente empieza con un cifrado heredado de la RAM.
    for (int i = 0; i <= 16; ++i) CHECK(g_reg[MT_WCID_ATTR(i) / 4] == 0);
    for (int b = 0; b < 8; ++b) CHECK(g_reg[MT_SKEY_MODE_0(b) / 4] == 0 && g_reg[MT_SKEY_MODE_1(b) / 4] == 0);
    CHECK(g_reg[(MT_WCID_ATTR(0) - 4) / 4] == 0xA5A5A5A5u); // solo esas tablas
    CHECK(g_reg[(MT_SKEY_MODE_0(0) + 16) / 4] == 0xA5A5A5A5u && g_reg[(MT_SKEY_MODE_1(0) + 16) / 4] == 0xA5A5A5A5u);

    // Asociacion justo al arrancar: sin respuesta; un segundo despues, si.
    g_assocSent = 0;
    Assoc(&d, d.mt.address);
    CHECK(d.client_count == 0 && g_assocSent == 0);
    g_ms += 1100;
    // Dirigida a otro adaptador cercano: no ocupa hueco.
    const u8 other[6] = { 0x62, 0x45, 0xBD, 9, 9, 9 };
    Assoc(&d, other);
    CHECK(d.client_count == 0 && g_assocSent == 0);
    Assoc(&d, d.mt.address);
    CHECK(d.client_count == 1 && g_assocSent == 1);

    // Una lectura fallida no es "el registro vale 0".
    g_reg[0x100] = 0x80;
    g_failReads = 3;
    CHECK(!poll_register(&d.mt, 0x400, 0x80, 0));
    g_reg[0x100] = 0; g_failReads = 3;
    CHECK(poll_register(&d.mt, 0x400, 0x80, 0));
    // Y con el adaptador fuera no se espera.
    g_gone = 1; u64 t = g_ms;
    CHECK(!poll_register(&d.mt, 0x400, 0x80, 0) && g_ms - t < 50);
    return Finish("test_xone_fixes");
}
