// SPDX-License-Identifier: GPL-3.0-or-later
// Guitarras Rock Band 4 por GIP (G1): gip.c de verdad, con reportes sinteticos, y
// la politica de subtipo y selector de efectos.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/config_store.h"
// En la consola las declara aj_msvc_compat.h.
static void* aj_malloc(size_t n) { return malloc(n); }
static void* aj_calloc(size_t a, size_t b) { return calloc(a, b); }
static void aj_free(void* p) { free(p); }
#include "../../src/ampjack/core/gip.c"

static int g_checks = 0, g_fails = 0;

static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

// Lo que gip.c pide a la plataforma.
int xa_debug = 0;
static u32 g_tilt = 48u << 8 | 24u;
void xa_log(const char*, ...) {}
u64 xa_now_ms(void) { return 1000u; }
int xa_random(void* p, int n) { memset(p, 7, n); return 0; }
u32 xa_guitar_tilt(void) { return g_tilt; }
int xa_dongle_send(struct xa_client*, const u8*, int, enum xa_dongle_queue) { return 0; }
int xa_dongle_set_key(struct xa_client*, const u8*, int) { return 0; }

static gip_gamepad_state g_last;
static int g_reports = 0, g_ready = 0, g_gone = 0, g_sent = 0;
static void OnReady(gip_client*) { ++g_ready; }
static void OnInput(gip_client*, const gip_gamepad_state* s) { g_last = *s; ++g_reports; }
static void OnGone(gip_client*) { ++g_gone; }
static int Send(void*, const u8*, int) { ++g_sent; return 0; }

static gip_transport g_tr;
static gip_ops g_ops;

static void Rx(gip_client* gc, u8 cmd, u8 opt, const u8* data, u8 len) {
    u8 pkt[160];
    pkt[0] = cmd; pkt[1] = opt; pkt[2] = 1; pkt[3] = len;
    memcpy(pkt + 4, data, len);
    gip_rx(gc, pkt, 4 + len);
}

static gip_client* Connect(const char* cls1, const char* cls2) {
    gip_client* gc = gip_client_new_transport(&g_tr, NULL, 0, &g_ops, NULL);
    u8 id[120];
    memset(id, 0, sizeof(id));
    put_le16(id + 26, 16);          // las clases empiezan en base + 16
    u8* p = id + 32;
    *p++ = cls2 ? 2 : 1;
    const char* names[2] = { cls1, cls2 };
    for (int i = 0; i < 2 && names[i]; ++i) {
        const u16 n = (u16)strlen(names[i]);
        put_le16(p, n);
        memcpy(p + 2, names[i], n);
        p += 2 + n;
    }
    Rx(gc, GIP_CMD_IDENTIFY, GIP_OPT_INTERNAL, id, (u8)(p - id));
    return gc;
}

static gip_client* g_gc;
static u8 g_r[28];
static void Clear() { memset(g_r, 0, sizeof(g_r)); }
static const gip_gamepad_state& Report(u8 len = 10) {
    Rx(g_gc, GIP_CMD_INPUT, 0, g_r, len);
    return g_last;
}
static void Joy(int x, int y) { put_le16(g_r + 10, (u16)x); put_le16(g_r + 12, (u16)y); }

static void TestReport() {
    static const u16 kFret[5] = { GIP_GP_BTN_A, GIP_GP_BTN_B, GIP_GP_BTN_Y, GIP_GP_BTN_X, GIP_GP_BTN_BUMPER_L };
    ck(GUITAR_BTN_FRETS == (GIP_GP_BTN_A | GIP_GP_BTN_B | GIP_GP_BTN_X | GIP_GP_BTN_Y | GIP_GP_BTN_BUMPER_L) &&
       GUITAR_BTN_SOLO == GIP_GP_BTN_STICK_L && GUITAR_BTN_UP == GIP_GP_BTN_DPAD_U &&
       GUITAR_BTN_DOWN == GIP_GP_BTN_DPAD_D && GUITAR_BTN_LEFT == GIP_GP_BTN_DPAD_L &&
       GUITAR_BTN_RIGHT == GIP_GP_BTN_DPAD_R, "constantes de botones");

    for (int i = 0; i < 5; ++i) {
        Clear(); g_r[5] = (u8)(1 << i);
        ck(Report().buttons == kFret[i], "traste superior por byte 5");
        Clear(); put_le16(g_r, kFret[i]); g_r[5] = (u8)(1 << i);
        ck(Report().buttons == kFret[i], "traste superior con su flag");
        Clear(); put_le16(g_r, kFret[i]);
        ck(Report().buttons == kFret[i], "traste solo por flag");
        Clear(); g_r[6] = (u8)(1 << i);
        ck(Report().buttons == (kFret[i] | GIP_GP_BTN_STICK_L), "traste de solo: traste + flag");
    }
    Clear(); g_r[5] = 0x05;
    ck(Report().buttons == (GIP_GP_BTN_A | GIP_GP_BTN_Y), "acorde verde + amarillo");
    Clear(); put_le16(g_r, GIP_GP_BTN_DPAD_U);
    ck(Report().buttons == GIP_GP_BTN_DPAD_U, "rasgueo arriba");
    Clear(); put_le16(g_r, GIP_GP_BTN_DPAD_D); g_r[5] = 1;
    ck(Report().buttons == (GIP_GP_BTN_DPAD_D | GIP_GP_BTN_A), "rasgueo abajo con traste");
    Clear(); put_le16(g_r, GIP_GP_BTN_MENU | GIP_GP_BTN_VIEW);
    ck(Report().buttons == (GIP_GP_BTN_MENU | GIP_GP_BTN_VIEW), "menu y vista");

    Clear();
    ck(Report().stick_right_x == -32768, "whammy 0 = -32768");
    g_r[3] = 255;
    ck(Report().stick_right_x == 32767, "whammy 255 = 32767");
    g_r[3] = 128;
    ck(Report().stick_right_x == 128, "whammy al centro");
    ck(g_last.stick_left_x == 0 && g_last.stick_left_y == 0 && g_last.trigger_right == 0, "resto a cero");

    static const u8 kLt[5] = { 0x17, 0x4B, 0x79, 0xAB, 0xE0 };
    for (int i = 0; i < 5; ++i) {
        Clear(); g_r[4] = (u8)(i << 4);
        ck((Report().trigger_left >> 2) == kLt[i], "selector de efectos, 5 posiciones");
    }
    g_r[4] = 0xF0;
    ck((Report().trigger_left >> 2) == 0xE0, "selector fuera de rango: la ultima");
}

static void TestTilt() {
    Clear();
    g_r[2] = 47; ck(Report().stick_right_y == 0, "47 no enciende");
    g_r[2] = 48; ck(Report().stick_right_y == 32767, "48 enciende");
    g_r[2] = 30; ck(Report().stick_right_y == 32767, "30 sigue encendida");
    g_r[2] = 24; ck(Report().stick_right_y == 32767, "24 sigue encendida");
    g_r[2] = 23; ck(Report().stick_right_y == 0, "23 apaga");
    g_r[2] = 30; ck(Report().stick_right_y == 0, "30 no vuelve a encender");
    g_tilt = 100u << 8 | 90u;
    g_r[2] = 99; ck(Report().stick_right_y == 0, "umbral de encendido propio");
    g_r[2] = 100; ck(Report().stick_right_y == 32767, "umbral propio enciende");
    g_r[2] = 89; ck(Report().stick_right_y == 0, "umbral propio apaga");
    g_tilt = 48u << 8 | 24u;
}

static void TestRiffmaster() {
    Clear(); Joy(0, 30000);
    ck(Report(28).buttons == GIP_GP_BTN_DPAD_U, "joystick arriba");
    Joy(0, -30000); ck(Report(28).buttons == GIP_GP_BTN_DPAD_D, "joystick abajo");
    Joy(-32768, 0); ck(Report(28).buttons == GIP_GP_BTN_DPAD_L, "joystick izquierda");
    Joy(32767, 0); ck(Report(28).buttons == GIP_GP_BTN_DPAD_R, "joystick derecha");
    Joy(9000, -9000); ck(Report(28).buttons == 0, "joystick en zona muerta");
    Joy(20000, 30000); ck(Report(28).buttons == GIP_GP_BTN_DPAD_U, "diagonal: manda el eje mayor");
    Joy(0, 30000); ck(Report(10).buttons == 0, "10 bytes: sin joystick");
    put_le16(g_r, GIP_GP_BTN_DPAD_D);
    ck(Report(28).buttons == GIP_GP_BTN_DPAD_D, "el joystick no toca el rasgueo");
    Clear(); Joy(0, 30000); g_r[5] = 1;
    ck(Report(28).buttons == GIP_GP_BTN_A, "con un traste el joystick no rasguea");
    Clear(); put_le16(g_r, GIP_GP_BTN_STICK_L);
    ck(Report(28).buttons == GIP_GP_BTN_STICK_L, "click del joystick sin trastes");
    g_r[5] = 1;
    ck(Report(28).buttons == GIP_GP_BTN_A, "click con traste superior no es solo");
    Clear(); g_r[3] = 255; g_r[2] = 200; g_r[6] = 2;
    Report(28);
    ck(g_last.stick_right_x == 32767 && g_last.stick_right_y == 32767 &&
       g_last.buttons == (GIP_GP_BTN_B | GIP_GP_BTN_STICK_L), "28 bytes: el resto igual que con 10");
}

static void TestShort() {
    Clear(); Report();
    const int n = g_reports;
    g_r[5] = 1;
    for (u8 len = 1; len < 10; ++len) Report(len);
    ck(g_reports == n, "reporte corto rechazado");
    ck(handle_input(g_gc, g_r, 9) == -XA_EINVAL, "reporte corto: error");
}

static void TestPolicy() {
    static const u32 kRb[] = { 0x45410829u, 0x45410869u, 0x45410914u, 0x4541891Bu, 0x45410889u, 0x454108B1u,
        0x454108E7u, 0x575207F0u, 0x45410881u, 0x454108B0u, 0x454108CAu, 0x4541092Cu, 0x454108CDu };
    static const u32 kGh[] = { 0x415607E7u, 0x415607F7u, 0x41560819u, 0x4156081Au, 0x41560830u,
        0x4156083Du, 0x4156083Eu, 0x41560840u, 0x4156085Cu, 0x41560883u };
    static const u32 kOther[] = { 0u, 0xFFFE07D1u, 0xF5D10000u, 0x5841122Du, 0x4156085Du };
    GuitarConfig c;
    Guitar_Defaults(&c);
    ck(c.pickup == 0 && c.subtype == 0 && c.tiltOn == 48 && c.tiltOff == 24, "valores por defecto");
    size_t i;
    for (i = 0; i < ARRAY_SIZE(kRb); ++i)
        ck(Guitar_XinputSubtype(&c, kRb[i], false) == 6u && Guitar_PickupToLt(&c, kRb[i]), "auto en Rock Band: 6 y LT");
    for (i = 0; i < ARRAY_SIZE(kGh); ++i)
        ck(Guitar_XinputSubtype(&c, kGh[i], false) == 7u && !Guitar_PickupToLt(&c, kGh[i]) &&
           Guitar_TitleFamily(kGh[i]) == GUITAR_TITLE_GUITAR_HERO, "auto en Guitar Hero: 7 y sin LT");
    for (i = 0; i < ARRAY_SIZE(kOther); ++i)
        ck(Guitar_XinputSubtype(&c, kOther[i], false) == 7u && !Guitar_PickupToLt(&c, kOther[i]), "auto en otro titulo");
    ck(Guitar_XinputSubtype(&c, kGh[0], true) == 6u, "el modo guitarra global gana en auto");
    c.subtype = 7;
    ck(Guitar_XinputSubtype(&c, kRb[0], false) == 7u, "subtipo 7 forzado");
    ck(Guitar_XinputSubtype(&c, kRb[0], true) == 6u, "el modo guitarra global gana a 7");
    c.subtype = 6;
    ck(Guitar_XinputSubtype(&c, kGh[0], false) == 6u, "subtipo 6 forzado");
    c.pickup = GUITAR_PICKUP_OFF;
    ck(!Guitar_PickupToLt(&c, kRb[0]), "selector off");
    c.pickup = GUITAR_PICKUP_LT;
    ck(Guitar_PickupToLt(&c, kGh[0]) && Guitar_PickupToLt(&c, 0u), "selector lt");

    GuitarConfig d;
    c.tiltOn = 200; c.tiltOff = 150;
    Guitar_Unpack(Guitar_Pack(&c), &d);
    ck(memcmp(&c, &d, sizeof(c)) == 0, "empaquetado");
    c.pickup = 9; c.subtype = 5; c.tiltOn = 0; c.tiltOff = 0;
    Guitar_Normalize(&c);
    ck(c.pickup == 0 && c.subtype == 0 && c.tiltOn == 48 && c.tiltOff == 24, "normalizar basura");
    c.tiltOn = 20; c.tiltOff = 20;
    Guitar_Normalize(&c);
    ck(c.tiltOn == 20 && c.tiltOff == 10, "apagado siempre por debajo del encendido");
    c.tiltOn = 2; c.tiltOff = 200;
    Guitar_Normalize(&c);
    ck(c.tiltOff == 1, "umbral minimo");
    for (u8 m = 0; m < 3; ++m) ck(Guitar_ParsePickup(Guitar_PickupName(m)) == m, "texto de guitar_pickup");
    ck(Guitar_ParseSubtype(Guitar_SubtypeName(6)) == 6 && Guitar_ParseSubtype(Guitar_SubtypeName(7)) == 7 &&
       Guitar_ParseSubtype("auto") == 0 && Guitar_ParseSubtype("67") == 0, "texto de guitar_subtype");
}

static bool LoadText(const char* dir, const char* text, AnyLinkConfig& cfg) {
    char path[300];
    _snprintf(path, sizeof(path) - 1, "%s\\config.ini", dir);
    path[sizeof(path) - 1] = '\0';
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return LoadAnyLinkConfig(dir, cfg);
}

static void TestConfig(const char* dir) {
    static AnyLinkConfig cfg;
    GuitarConfig live;
    ck(LoadText(dir, "guitar_pickup=lt\nguitar_subtype=6\nguitar_tilt_off=70\nguitar_tilt_on=90\nconfig_end=1\n", cfg),
       "config.ini leido");
    Guitar_Unpack(Config_GetGuitar(), &live);
    ck(live.pickup == GUITAR_PICKUP_LT && live.subtype == 6 && live.tiltOn == 90 && live.tiltOff == 70, "guitar_* de config.ini");
    LoadText(dir, "guitar_pickup=hola\nguitar_subtype=8\nguitar_tilt_on=999\nguitar_tilt_off=-3\nconfig_end=1\n", cfg);
    Guitar_Unpack(Config_GetGuitar(), &live);
    ck(live.pickup == 0 && live.subtype == 0 && live.tiltOn == 48 && live.tiltOff == 24, "guitar_* no validos: por defecto");
    LoadText(dir, "vibration_scale=50\nconfig_end=1\n", cfg);
    ck(cfg.guitar.pickup == 0 && cfg.guitar.subtype == 0 && cfg.guitar.tiltOn == 48 && cfg.guitar.tiltOff == 24,
       "config.ini de 5.3/6.0 sin guitar_*: por defecto");
}

static void TestGamepad() {
    gip_client* gc = Connect("Windows.Xbox.Input.Gamepad", NULL);
    ck(gc->identified && gc->gamepad && !gc->guitar, "mando normal: gamepad, no guitarra");
    u8 r[14] = { 0 };
    put_le16(r, GIP_GP_BTN_A | GIP_GP_BTN_STICK_L);
    put_le16(r + 2, 1023); put_le16(r + 4, 512);
    put_le16(r + 6, 1000); put_le16(r + 8, (u16)-2000); put_le16(r + 10, 3000); put_le16(r + 12, (u16)-4000);
    Rx(gc, GIP_CMD_INPUT, 0, r, 14);
    ck(g_last.buttons == (GIP_GP_BTN_A | GIP_GP_BTN_STICK_L) && g_last.trigger_left == 1023 &&
       g_last.trigger_right == 512 && g_last.stick_left_x == 1000 && g_last.stick_left_y == -2000 &&
       g_last.stick_right_x == 3000 && g_last.stick_right_y == -4000, "mando normal: reporte de siempre");
    const int n = g_reports;
    Rx(gc, GIP_CMD_INPUT, 0, r, 10);
    ck(g_reports == n, "mando normal: 10 bytes no valen");
    gip_client_free(gc);

    gc = Connect("Windows.Xbox.Input.NavigationController", NULL);
    ck(!gc->gamepad && !gc->guitar, "otra clase: ni mando ni guitarra");
    gip_client_free(gc);
}

int main(int argc, char** argv) {
    memset(&g_tr, 0, sizeof(g_tr));
    g_tr.send = Send;
    g_tr.wired = true;
    g_tr.no_auth = true;
    memset(&g_ops, 0, sizeof(g_ops));
    g_ops.ready = OnReady;
    g_ops.input = OnInput;
    g_ops.gone = OnGone;

    g_gc = Connect("PDP.Xbox.Guitar.Jaguar", "Windows.Xbox.Input.NavigationController");
    ck(g_gc->guitar && g_gc->gamepad && g_ready == 1 && g_sent > 0, "Riffmaster / Jaguar arranca como guitarra");
    TestReport();
    TestTilt();
    TestRiffmaster();
    TestShort();
    const u8 off[4] = { 0, 0, 0, 0 };
    Rx(g_gc, GIP_CMD_STATUS, GIP_OPT_INTERNAL, off, 4);
    ck(g_gone == 1 && !g_gc->guitar && !g_gc->gamepad, "al apagarse deja de ser guitarra");
    gip_client_free(g_gc);
    g_gc = Connect("MadCatz.Xbox.Guitar.Stratocaster", NULL);
    ck(g_gc->guitar, "Stratocaster es guitarra");
    gip_client_free(g_gc);

    TestGamepad();
    TestPolicy();
    TestConfig(argc > 1 ? argv[1] : ".");
    printf("test_gip_guitar: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
