// SPDX-License-Identifier: GPL-3.0-or-later
// X9B: el panel de pestanas de la Guia, entero: src\guide_tabs.cpp y hud_panel.c de verdad, con
// la consola simulada en las funciones del IPC. Con --bmp <carpeta> guarda las pantallas.
//   cl /EHsc /I. /Isrc tests\host\test_guide_tabs.cpp src\lang.cpp
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#define _Static_assert(c, m) static_assert(c, m)
static inline unsigned aj_ctz32(unsigned v) { unsigned n = 0; while (v && !(v & 1u)) { v >>= 1; ++n; } return n; }
static inline unsigned short aj_bswap16(unsigned short v) { return (unsigned short)(v << 8 | v >> 8); }
#define HP_HOST_TEST 1
#include "src/ampjack/xbox360/hud_panel.c"
#undef text
#include "src/guide_tabs.cpp"

static int g_checks = 0, g_fails = 0;
#define CK(c) do { ++g_checks; if (!(c) && ++g_fails < 40) printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } while (0)

// --- la consola simulada ---------------------------------------------------------------------
static AnyLinkIpcStatus s_st;
static AnyLinkUsbAudioStatus s_usb;
static AnyLinkWifiInfo s_wifi;
static std::vector<AnyLinkBtDevice> s_dev;
static std::vector<AnyLinkWifiNet> s_net;
static char s_log[512];
static unsigned long s_rst = 0x80000000u;
static void Log(const char* what, const char* arg) {
    const size_t n = strlen(s_log);
    _snprintf(s_log + n, sizeof(s_log) - n - 1, "%s(%s) ", what, arg);
}
static void LogN(const char* what, unsigned long v) { char b[16]; sprintf(b, "%lu", v); Log(what, b); }

extern "C" {
unsigned long ANYLINK_IPC_CALL AnyLink360_GetStatus(AnyLinkIpcStatus* o) { *o = s_st; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_GetUsbAudioStatus(AnyLinkUsbAudioStatus* o) { *o = s_usb; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_SetVolume(unsigned long v) { LogN("vol", v); s_st.volumePercent = (u8)v; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_SetMute(unsigned long v) { LogN("mute", v); s_st.muted = (u8)v; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbAudioVolume(unsigned long v) { LogN("uvol", v); s_usb.volumePercent = (u8)v; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbAudioMute(unsigned long v) { LogN("umute", v); s_usb.muted = (u8)v; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_SetMicControl(unsigned long v, unsigned long m) {
    LogN("mic", v * 10 + m); s_st.micVolumePercent = (u8)v; s_st.micMuted = (u8)m; return 1;
}
unsigned long ANYLINK_IPC_CALL AnyLink360_SetAudioOutputMode(unsigned long v) { LogN("out", v); s_usb.outputMode = (u8)v; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_StartScan() { Log("scan", ""); s_st.isScanning = 1; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_StopScan() { Log("stop", ""); s_st.isScanning = 0; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_ConnectDevice(const char* m) { Log("connect", m); return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectControllers() { Log("alloff", ""); return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_ForgetDeviceByMac(const char* m) { Log("forget", m); return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_BtDevice(unsigned long op, unsigned long arg, AnyLinkBtDevice* io) {
    if (io->cbSize != sizeof(*io)) return 0;
    if (op == ANYLINK_BT_DISCONNECT) { Log("off", io->mac); return 0x100; }
    if (arg < s_dev.size()) *io = s_dev[arg];
    io->cbSize = sizeof(*io);
    return 0x100u | (unsigned long)s_dev.size();
}
unsigned long ANYLINK_IPC_CALL AnyLink360_DevRestart(unsigned long op, unsigned long arg) {
    if (op == ANYLINK_DEV_START) { LogN("restart", arg); s_rst |= 0x40000000u; }
    return s_rst;
}
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiInfo(AnyLinkWifiInfo* o) { *o = s_wifi; return 1; }
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiList(unsigned long, unsigned long i, AnyLinkWifiNet* o) {
    if (i < s_net.size()) *o = s_net[i];
    return 0x100u | (unsigned long)s_net.size();
}
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiDo(unsigned long op, unsigned long, const AnyLinkWifiRequest* q) {
    char t[40]; sprintf(t, "%lu %.*s", op, (int)q->ssidLen, (const char*)q->ssid); Log("wifi", t); return 0x100;
}
}

static void Dev(const char* mac, const char* name, u8 kind, u8 link, u32 used, u8 battery) {
    AnyLinkBtDevice d;
    memset(&d, 0, sizeof(d));
    d.cbSize = sizeof(d);
    strcpy(d.mac, mac); strcpy(d.name, name);
    d.kind = kind; d.link = link; d.lastUsed = used; d.battery = battery;
    s_dev.push_back(d);
}
static void Net(const char* ssid, u8 flags) {
    AnyLinkWifiNet n; memset(&n, 0, sizeof(n));
    n.ssidLen = (u8)strlen(ssid); memcpy(n.ssid, ssid, n.ssidLen); n.flags = flags; n.rssi = -61;
    s_net.push_back(n);
}
static const char* const A1 = "11:11:11:11:11:11"; // auriculares
static const char* const M1 = "22:22:22:22:22:22"; // mando conectado
static const char* const M2 = "33:33:33:33:33:33"; // mando que no contesta
static const char* const K1 = "44:44:44:44:44:44"; // teclado

static void World() {
    memset(&s_st, 0, sizeof(s_st)); memset(&s_usb, 0, sizeof(s_usb)); memset(&s_wifi, 0, sizeof(s_wifi));
    s_dev.clear(); s_net.clear();
    s_st.dongleConnected = s_st.hciReady = s_st.streamActive = 1;
    s_st.volumePercent = 65; s_st.micVolumePercent = 80; s_st.micLevel = 9000;
    s_usb.volumePercent = 40; s_usb.micReady = 1; s_usb.attached = s_usb.ready = 1;
    Dev(A1, "WH-1000XM4", BT_KIND_AUDIO, BT_LINK_CONNECTED, 900, 0xFF);
    Dev(K1, "Keyboard K380", BT_KIND_KEYBOARD, 0, 0, 0xFF);
    Dev(M2, "8BitDo Pro 2", BT_KIND_GAMEPAD, BT_LINK_FAILED, 700, 0xFF);
    Dev(M1, "DualSense Wireless Controller", BT_KIND_GAMEPAD, BT_LINK_CONNECTED, 800, 85);
    s_wifi.enabled = 1; s_wifi.ui = WIFI_UI_CONNECTED; s_wifi.rssi = -61;
    s_wifi.ssidLen = 4; memcpy(s_wifi.ssid, "Casa", 4);
    Net("Casa", ANYLINK_WIFI_NET_CURRENT); Net("Movil", 0);
}

// --- el usuario ------------------------------------------------------------------------------
static GuideTabs g;
static u32 g_now = 100000;
static GpResult Run(u16 b, u32 ms) {
    GpResult r = GP_STAY;
    for (u32 t = 0; t < ms && r == GP_STAY; t += 16) { r = g.Frame(b, 0, g_now); g_now += 16; }
    return r;
}
static GpResult Tap(u16 b) {
    s_log[0] = '\0';
    const GpResult r = Run(b, 48);
    return r != GP_STAY ? r : Run(0, 48);
}
static void Start(int tab) { World(); g_nav.Reset(); g.Open(g_now, tab); s_log[0] = '\0'; Run(0, 32); }

// --- dibujo ----------------------------------------------------------------------------------
struct Box { int kind, x, y, w, h; char what[64]; };
static Box g_box[256];
static int g_boxes = 0;
void hp_test_box(int kind, int x, int y, int w, int h, const char* what) {
    if (g_boxes >= 256) return;
    Box& b = g_box[g_boxes++];
    b.kind = kind; b.x = x; b.y = y; b.w = w; b.h = h;
    _snprintf(b.what, sizeof(b.what) - 1, "%s", what); b.what[sizeof(b.what) - 1] = '\0';
}
static struct hp_canvas g_c;
static struct hud_state g_s;
static bool Shown(const wchar_t* w) {
    char t[64] = ""; HudFont_Add(t, sizeof(t), w);
    for (int i = 0; i < g_boxes; ++i) if (strcmp(g_box[i].what, t) == 0) return true;
    return false;
}
static void Draw() {
    g.Compose(&g_s);
    g_boxes = 0;
    hp_build(&g_c, &g_s);
    CK(g_c.w == 240 && g_c.h == 148); // la altura no cambia: nada viejo queda en el juego
    for (int i = 0; i < g_boxes; ++i) {
        const Box& a = g_box[i];
        const bool in = a.x >= 0 && a.y >= 0 && a.x + a.w <= g_c.w && a.y + a.h <= g_c.h;
        if (!in) printf("fuera: '%s' x=%d y=%d w=%d lang=%d\n", a.what, a.x, a.y, a.w, (int)Lang_Get());
        CK(in);
        if (a.kind == HP_T_TEXT) for (const char* p = a.what; *p; ++p) { if (han(p) >= 0) ++p; else CK(*p == ' ' || glyph(*p) >= 0); }
        for (int j = i + 1; j < g_boxes; ++j) {
            const Box& b = g_box[j];
            const bool apart = a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y;
            if (!apart) printf("se pisan: '%s' y '%s' lang=%d\n", a.what, b.what, (int)Lang_Get());
            CK(apart);
        }
    }
    u16 xy[4][2];
    hp_sentinels(&g_s, xy);
    for (int k = 0; k < 4; ++k) CK(g_c.px[xy[k][1] * HP_W + xy[k][0]] == HP_BRIGHT);
}

// Como geometry() de hud_360.c: escala, centrado y a un 10 % del borde de abajo.
static void Bmp(const char* dir, const char* name, int W, int H) {
    int f = (H + 180) / 360; if (f > 3) f = 3; if (f < 2) f = 2;
    const int sw = W - 2 * (W / 10), sh = H - 2 * (H / 10);
    while (f > 1 && (g_c.w * f > sw || g_c.h * f > sh)) --f;
    const int x0 = (W - g_c.w * f) / 2, y0 = H - H / 10 - g_c.h * f;
    std::vector<unsigned char> px((size_t)W * H * 3);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        unsigned char* q = &px[(size_t)((H - 1 - y) * W + x) * 3];
        unsigned c = 0x202830u + (unsigned)((x / 40 + y / 40) % 2) * 0x181818u; // el juego
        const int cx = (x - x0) / f, cy = (y - y0) / f;
        if (x >= x0 && y >= y0 && cx < g_c.w && cy < g_c.h && g_c.px[cy * HP_W + cx] < HP_COLOURS)
            c = hp_palette[g_c.px[cy * HP_W + cx]];
        q[0] = (unsigned char)c; q[1] = (unsigned char)(c >> 8); q[2] = (unsigned char)(c >> 16);
    }
    char path[600]; _snprintf(path, 599, "%s\\%s_%dx%d.bmp", dir, name, W, H); path[599] = 0;
    FILE* fp = fopen(path, "wb"); if (!fp) { printf("no se pudo abrir %s\n", path); return; }
    unsigned char h[54] = { 'B', 'M' };
    const unsigned size = (unsigned)px.size(), total = 54 + size;
    const unsigned v[] = { total, 0, 54, 40, (unsigned)W, (unsigned)H, 1 | 24 << 16, 0, size };
    memcpy(h + 2, v, sizeof(v)); fwrite(h, 1, 54, fp); fwrite(&px[0], 1, size, fp); fclose(fp);
}

static void TestPure() {
    GpNav n; n.Reset();
    n.MoveTab(-1); CK(n.tab == GP_TAB_WIFI); n.MoveTab(1); CK(n.tab == GP_TAB_SOUND);
    for (int rows = 1; rows <= 20; ++rows) {
        n.Reset();
        for (int i = 0; i < 50; ++i) {
            n.MoveRow(i % 7 == 6 ? -1 : 1, rows);
            const int r = n.row[0], t = n.top[0];
            CK(r >= 0 && r < rows && t >= 0 && r >= t && r < t + GP_VISIBLE_ROWS && (t == 0 || t + GP_VISIBLE_ROWS <= rows));
        }
    }
    n.row[0] = 19; n.top[0] = 13; n.Fit(3); CK(n.row[0] == 2 && n.top[0] == 0);
    GpRepeat r; r.Reset();
    int steps = 0;
    for (u32 t = 1000; t < 2000; t += 16) steps += r.Step(1, t, 240, 90);
    CK(steps >= 8 && steps <= 10);
    CK(r.Step(0, 2000, 240, 90) == 0); CK(r.Step(-1, 2016, 240, 90) == -1); CK(r.Step(1, 2032, 240, 90) == 1);
    CK(GpBarStep(98, 1) == 100 && GpBarStep(3, -1) == 0 && GpBarStep(50, 1) == 55);
    GpEdges e; e.Reset(); CK(e.Pressed(kA) == 0); CK(e.Pressed(0) == 0); CK(e.Pressed(kA) == kA); CK(e.Pressed(kA) == 0);
    const uint32_t used[5] = { 5, 0, 9, 0, 9 }; int o[GP_LIST_MAX];
    CK(GpSortRecent(used, 5, o) == 5 && o[0] == 2 && o[1] == 4 && o[2] == 0 && o[3] == 1 && o[4] == 3);
    uint32_t many[40]; for (int i = 0; i < 40; ++i) many[i] = i;
    CK(GpSortRecent(many, 40, o) == GP_LIST_MAX && o[0] == 15);
    CK(GpSignalPercent(-50) == 100 && GpSignalPercent(-90) == 0 && GpSignalPercent(-70) == 50 && GpSignalPercent(0) == 0);
}

// La tabla de hud_font_map.h y los dibujos de hud_text.h van en el mismo orden.
static void TestFont() {
    FILE* f = fopen("src/ampjack/xbox360/hud_text.h", "rb"); CK(f != NULL); if (!f) return;
    char line[400]; int k = 0; bool in = false;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "HT_FONT[][7]")) { in = true; continue; }
        if (in && line[0] == '}') break;
        const char* c = in ? strstr(line, "/* ") : NULL;
        if (!c) continue;
        wchar_t w[8]; char u[8] = "";
        const size_t len = strcspn(c + 3, " "); memcpy(u, c + 3, len < 7 ? len : 7);
        Utf8ToWideSafe(w, 8, u);
        CK(HudFont_Code(w[0]) == 0x80 + k); ++k;
    }
    fclose(f);
    CK(k == HT_FONT_N);
    CK(HudFont_Code(L'a') == 'A' && HudFont_Code(0x43D) == 'H' && HudFont_Code(0x4E2D) == 0xAF && HudFont_Code(0xF1) == HudFont_Code(0xD1));
    CK(HudFont_Code(0x15B) == HudFont_Code(0x15A) && HudFont_Code(0x142) == HudFont_Code(0x141) && HudFont_Code(0x17C) == HudFont_Code(0x17B));
}

static void TestUse() {
    // Barra: un paso al pulsar, repeticion al mantener, y nunca pasa de 100.
    Start(GP_TAB_SOUND);
    Tap(kRight); CK(strcmp(s_log, "vol(70) ") == 0); CK(g.notice[0] != 0);
    Run(0, 1100); CK(g.notice[0] == 0);
    Run(kRight, 2500); CK(s_st.volumePercent == 100);
    Run(0, 32); Tap(kA); CK(strcmp(s_log, "mute(1) ") == 0);
    Tap(kLeft); CK(strcmp(s_log, "vol(95) ") == 0); Tap(kRight); CK(strcmp(s_log, "mute(0) vol(100) ") == 0);
    Tap(kDown); Tap(kLeft); CK(strcmp(s_log, "uvol(35) ") == 0);
    Tap(kDown); Tap(kRight); CK(strcmp(s_log, "out(1) ") == 0); Tap(kLeft); Tap(kLeft); CK(strcmp(s_log, "out(3) ") == 0);
    Tap(kDown); Tap(kA); CK(strcmp(s_log, "mute(1) umute(1) ") == 0);
    // X silencia el microfono en cualquier pestana.
    for (int t = 0; t < 4; ++t) { Tap(kX); CK(strcmp(s_log, (t & 1) ? "mic(800) " : "mic(801) ") == 0); Tap(kRB); }
    // Recuerda pestana y fila.
    Tap(kLB); Tap(kLB); CK(g_nav.tab == GP_TAB_BT); Tap(kRB); Tap(kRB); CK(g_nav.tab == GP_TAB_SOUND && g_nav.row[0] == 3);
    CK(Tap(kB) == GP_CLOSE); g.Open(g_now, -1); CK(g_nav.tab == GP_TAB_SOUND && g_nav.row[0] == 3);
    // Bluetooth: del mas reciente al mas antiguo; el teclado sin hora, el ultimo.
    Start(GP_TAB_BT);
    CK(g.devCount == 4 && !strcmp(g.dev[0].mac, A1) && !strcmp(g.dev[1].mac, M1) && !strcmp(g.dev[2].mac, M2) && !strcmp(g.dev[3].mac, K1));
    // Desconectar pide confirmacion y empieza en No.
    Tap(kDown); Tap(kA); CK(s_log[0] == 0 && g.view == GuideTabs::VIEW_CONFIRM); Tap(kA); CK(s_log[0] == 0 && g.view == GuideTabs::VIEW_TABS);
    Tap(kA); Tap(kB); CK(g.view == GuideTabs::VIEW_TABS && s_log[0] == 0);
    Tap(kA); Tap(kDown); Tap(kA); CK(strcmp(s_log, "off(22:22:22:22:22:22) ") == 0);
    // Conectar un mando: directo, y dice que pulse su boton.
    Tap(kDown); Tap(kA); CK(strcmp(s_log, "connect(33:33:33:33:33:33) ") == 0);
    Draw(); CK(Shown(LT(LT_PN_PRESS)));
    // Quitar: a los lados, y dice que borra el emparejamiento.
    Run(0, 32); Tap(kRight); CK(g.view == GuideTabs::VIEW_CONFIRM); Draw(); CK(Shown(LT(LT_PN_ASK_DEL)));
    Tap(kDown); Tap(kA); CK(strcmp(s_log, "forget(33:33:33:33:33:33) ") == 0);
    // La fila sigue al dispositivo cuando la lista se reordena, y lo confirmado no cambia.
    Start(GP_TAB_BT); Tap(kDown); Tap(kDown); Tap(kRight);
    s_dev[2].lastUsed = 5000; Run(0, 500); CK(g_nav.row[GP_TAB_BT] == 0 && !strcmp(g.dev[0].mac, M2));
    Tap(kDown); Tap(kA); CK(strcmp(s_log, "forget(33:33:33:33:33:33) ") == 0);
    // Y reconecta el ultimo que no esta conectado.
    Start(GP_TAB_WIFI); Tap(kY); CK(strcmp(s_log, "connect(33:33:33:33:33:33) ") == 0);
    for (size_t i = 0; i < s_dev.size(); ++i) s_dev[i].link = BT_LINK_CONNECTED;
    Run(0, 500); Tap(kY); CK(s_log[0] == 0);
    // Con un cierre en marcha no se pide nada mas.
    Start(GP_TAB_BT); s_dev[0].link = BT_LINK_CLOSING; Run(0, 500); Tap(kA); CK(s_log[0] == 0 && g.view == GuideTabs::VIEW_TABS);
    // Emparejar: solo lo que no esta guardado; B vuelve y para la busqueda.
    Start(GP_TAB_BT); for (int i = 0; i < 4; ++i) Tap(kDown);
    Tap(kA); CK(strcmp(s_log, "scan() ") == 0 && g.view == GuideTabs::VIEW_SEARCH);
    s_st.deviceCount = 2; strcpy(s_st.devices[0].macStr, A1); s_st.devices[0].isSaved = 1;
    strcpy(s_st.devices[1].macStr, "55:55:55:55:55:55"); strcpy(s_st.devices[1].name, "Xbox Wireless Controller");
    Run(0, 300); CK(g.rows == 2); Tap(kDown); Tap(kA); CK(strcmp(s_log, "stop() connect(55:55:55:55:55:55) ") == 0);
    Tap(kA); Tap(kB); CK(strcmp(s_log, "stop() ") == 0 && g.view == GuideTabs::VIEW_TABS);
    s_st.dongleConnected = 0; Run(0, 300); Tap(kA); CK(s_log[0] == 0 && g.view == GuideTabs::VIEW_TABS);
    // Desconectar todos, con confirmacion.
    Tap(kDown); Tap(kA); Tap(kDown); Tap(kA); CK(strcmp(s_log, "alloff() ") == 0);
    Tap(kDown); Tap(kDown); CK(Tap(kA) == GP_MANAGER);
    // Reiniciar dispositivos: pregunta siempre, empieza en No y no repite mientras dura.
    Start(GP_TAB_WIFI); for (int i = 0; i < 4; ++i) Tap(kDown); Tap(kA); CK(g.view == GuideTabs::VIEW_RESTART && g.rows == 6);
    Tap(kDown); Tap(kA); CK(g.view == GuideTabs::VIEW_CONFIRM && s_log[0] == 0); Draw(); CK(Shown(LT(LT_PN_ASK_RST)));
    Tap(kA); CK(g.view == GuideTabs::VIEW_RESTART && s_log[0] == 0);
    Tap(kDown); Tap(kA); Tap(kDown); Tap(kA); CK(strcmp(s_log, "restart(16) ") == 0 && g.view == GuideTabs::VIEW_RESTART);
    Tap(kA); CK(g.view == GuideTabs::VIEW_RESTART && s_log[0] == 0);
    s_rst = 0x80000000u | (5u << 16) | (3u << 0) | (4u << 12); Run(0, 300); Draw();
    CK(Shown(LT(LT_PN_UNPLUG)) && Shown(LT(LT_PN_READY)) && Shown(LT(LT_PN_SHARED)));
    s_rst = 0x80000000u | (2u << 20); Run(0, 300); Tap(kA); CK(g.view == GuideTabs::VIEW_RESTART && g.notice[0]);
    s_rst = 0x80000000u; Run(0, 300); Tap(kA); Tap(kDown); Tap(kA); CK(strcmp(s_log, "restart(31) ") == 0);
    s_rst = 0x80000000u; Tap(kB); CK(g.view == GuideTabs::VIEW_TABS);
    Start(GP_TAB_BT); Tap(kA); CK(g.view == GuideTabs::VIEW_CONFIRM && g.askRestart == 0u); // la siguiente pregunta es otra
    // Wi-Fi: cambiar a una red guardada.
    Start(GP_TAB_WIFI); for (int i = 0; i < 3; ++i) Tap(kDown); Tap(kA); CK(strcmp(s_log, "wifi(4 Movil) ") == 0);
    // La A del dialogo anterior, aun pulsada, no hace nada; quieto, se cierra a los 15 s.
    World(); g_nav.Reset(); g.Open(g_now, 0); s_log[0] = 0; Run(kA, 500); CK(s_log[0] == 0);
    CK(Run(0, 14000) == GP_STAY); CK(Run(0, 2000) == GP_CLOSE);
    // 16 guardados: caben, se recorren y ninguno se sale de la ventana.
    World(); s_dev.clear(); g_nav.Reset();
    for (int i = 0; i < 16; ++i) { char m[18]; sprintf(m, "AA:00:00:00:00:%02X", i); Dev(m, "Pad", BT_KIND_GAMEPAD, 0, 100 + i, 0xFF); }
    g.Open(g_now, GP_TAB_BT); Run(0, 32); CK(g.devCount == 16 && g.rows == 20 && !strcmp(g.dev[0].mac, "AA:00:00:00:00:0F"));
    for (int i = 0; i < 21; ++i) { Tap(kDown); Draw(); }
}

static void TestDraw(const char* dir) {
    static const char* const names[4] = { "sonido", "microfono", "bluetooth", "wifi" };
    for (int lang = 0; lang < LANG_COUNT; ++lang) {
        Lang_Set(static_cast<u8>(lang));
        for (int id = LT_PN_PANEL; id < LT_COUNT; ++id) {
            CK(LT(static_cast<LangText>(id))[0] != 0);
            char t[80] = ""; HudFont_Add(t, sizeof(t), LT(static_cast<LangText>(id)));
            const int most = (id == LT_PN_PRESS || id == LT_PN_ASK_DEL || id == LT_PN_ASK_OFF || id == LT_PN_ASK_RST) ? 36
                           : (id == LT_PN_CONNECTING || id == LT_PN_CLOSING || id == LT_PN_FAILED) ? 15
                           : (id == LT_PN_WAIT || id == LT_PN_READY || id == LT_PN_SHARED || id == LT_PN_UNPLUG) ? 15
                           : (id == LT_PN_GAIN || id == LT_PN_LEVEL) ? 15 : 27;
            if ((int)strlen(t) > most) printf("largo: idioma %d texto %d: %d\n", lang, id, (int)strlen(t));
            CK((int)strlen(t) <= most);
        }
        for (int tab = 0; tab < 4; ++tab) {
            Start(tab); Draw();
            CK(g_s.al.tab == tab);
            if (dir) {
                char n[40]; sprintf(n, "%s_%d", names[tab], lang);
                if (lang < 2 || lang == 4 || lang == 7) { Bmp(dir, n, 1280, 720); Bmp(dir, n, 640, 480); }
            }
            for (int r = 0; r < g.rows; ++r) {
                Tap(kDown); Draw();
                // Ninguna ayuda se corta.
                CK(strlen(g_s.al.help[0]) <= 36 && strlen(g_s.al.help[1]) <= 36);
                if (strlen(g_s.al.help[0]) > 36 || strlen(g_s.al.help[1]) > 36) printf("ayuda larga lang=%d tab=%d fila=%d\n", lang, tab, r);
            }
        }
        const u8 links[6] = { 0, 1, 2, 4, 8, 0x14 };
        for (int l = 0; l < 6; ++l) { Start(2); s_dev[3].link = links[l]; s_dev[3].battery = 100; Run(0, 500); Tap(kDown); Draw(); }
        Start(2); Tap(kDown); Tap(kRight); Draw(); if (dir && lang == 1) { Bmp(dir, "quitar_1", 1280, 720); Bmp(dir, "quitar_1", 640, 480); }
        Start(2); for (int i = 0; i < 4; ++i) Tap(kDown); Tap(kA); Draw(); s_st.isScanning = 0; Run(0, 4000); Draw();
        // Reiniciar dispositivos: la pregunta, en marcha y con resultados.
        Start(3); for (int i = 0; i < 4; ++i) Tap(kDown); Tap(kA); Tap(kA); Draw();
        CK(strlen(g_s.al.help[0]) <= 36);
        if (dir) { char n[40]; sprintf(n, "reiniciar_pregunta_%d", lang); Bmp(dir, n, 1280, 720); Bmp(dir, n, 640, 480); }
        Tap(kDown); Tap(kA); Draw();
        for (unsigned long v = 0; v < 6; ++v) {
            s_rst = 0x80000000u | v * 0x11111u; Run(0, 300);
            for (int r = 0; r < 6; ++r) { Tap(kDown); Draw(); }
        }
        s_rst = 0x80000000u | (5u << 16) | (3u << 0) | (2u << 4) | (4u << 12) | (1u << 8); Run(0, 300); Draw();
        if (dir) { char n[40]; sprintf(n, "reiniciar_%d", lang); Bmp(dir, n, 1280, 720); Bmp(dir, n, 640, 480); }
        s_rst = 0x80000000u;
        for (unsigned long b = 1; b < 4; ++b) { s_rst = 0x80000000u | (b << 20); Run(0, 300); Tap(kA); Draw(); }
        s_rst = 0x80000000u;
        Start(0); s_st.muted = 1; s_st.volumePercent = 100; s_usb.volumePercent = 0; Run(0, 300); Tap(kDown); Tap(kRight); Draw();
        if (dir && lang == 1) Bmp(dir, "aviso_1", 640, 480);
        World(); s_dev.clear(); s_net.clear(); memset(&s_st, 0, sizeof(s_st)); memset(&s_wifi, 0, sizeof(s_wifi));
        for (int tab = 0; tab < 4; ++tab) { g.Open(g_now, tab); Run(0, 32); Draw(); }
    }
    Lang_Set(LANG_EN);
}

int main(int argc, char** argv) {
    TestPure();
    TestFont();
    Lang_Set(LANG_EN);
    TestUse();
    TestDraw(argc > 2 && strcmp(argv[1], "--bmp") == 0 ? argv[2] : NULL);
    printf("test_guide_tabs: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
