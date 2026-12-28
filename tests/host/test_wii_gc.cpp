// SPDX-License-Identifier: GPL-3.0-or-later
// Mandos de Wii por Bluetooth (con un mando simulado) y adaptador de GameCube de cuatro puertos.
#include "x12a_test.h"
#include "src/anylink_time.h"
static unsigned int g_now = 5000u;
static unsigned int FakeNow() { return g_now; }
#define AnyLink_NowMs FakeNow
#include "src/bt_hid.cpp"
#undef AnyLink_NowMs
#include "src/gc_ports.h"
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

static u32 g_seed = 7u;
static u32 Rnd() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

// ---- Wii Remote simulado: hace lo que documenta WiiBrew. ----
static const u8 kNoId[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static const u8 kNunId[6] = { 0x00, 0x00, 0xA4, 0x20, 0x00, 0x00 };
static const u8 kClaId[6] = { 0x00, 0x00, 0xA4, 0x20, 0x01, 0x01 };
static const u8 kProId[6] = { 0x01, 0x00, 0xA4, 0x20, 0x01, 0x01 };
static const u8 kUProId[6] = { 0x00, 0x00, 0xA4, 0x20, 0x01, 0x20 };
static const u8 kGtrId[6] = { 0x00, 0x00, 0xA4, 0x20, 0x01, 0x03 };
static const u8 kAccel[10] = { 0x82, 0x82, 0x82, 0x15, 0x9C, 0x9C, 0x9E, 0x38, 0x40, 0x3E };

struct FakeWii {
    const u8* id;       // extension enchufada
    bool started;       // recibio 0x55 y 0x00
    bool half;
    bool reporting;
    bool dead;          // no contesta a las lecturas
    u8 mode, leds, rumble;
    u8 queue[64][24];
    int qLen[64];
    int queued;
    int ledWrites, bad, sent, rumbleLost;
    bool wantRumble;
};
static FakeWii W;

static void Reply(const u8* r, int n) {
    if (W.queued >= 64) return;
    W.queue[W.queued][0] = 0xA1u;
    memcpy(W.queue[W.queued] + 1, r, n);
    W.qLen[W.queued++] = n + 1;
}
static void Status() {
    const u8 r[7] = { 0x20, 0, 0, static_cast<u8>(W.leds | (W.id != kNoId ? 2 : 0)), 0, 0, 0x90 };
    Reply(r, 7);
    W.reporting = false;    // no manda datos hasta el siguiente 0x12
}
static void Plug(const u8* id) { W.id = id; W.started = W.half = false; Status(); }

static bool Send(u16, u16, const u8* d, u16 n) {
    ++W.sent;
    if (n < 3u || d[0] != 0xA2u) { ++W.bad; return true; }
    W.rumble = d[2] & 1u;
    if (W.wantRumble && !W.rumble) ++W.rumbleLost;
    switch (d[1]) {
        case 0x11: W.leds = d[2] & 0xF0u; ++W.ledWrites; break;
        case 0x12: W.mode = d[3]; W.reporting = true; break;
        case 0x15: Status(); break;
        case 0x16:
            if (d[5] == 0xF0u && d[7] == 0x55u) W.half = true;
            if (d[5] == 0xFBu && d[7] == 0x00u && W.half) W.started = true;
            { const u8 r[5] = { 0x22, 0, 0, 0x16, 0 }; Reply(r, 5); }
            break;
        case 0x17: {
            if (W.dead) break;
            const u32 addr = (static_cast<u32>(d[3]) << 16) | (d[4] << 8) | d[5];
            const int size = d[7];
            for (int at = 0; at < size; at += 16) {
                u8 r[22]; memset(r, 0, sizeof(r));
                const int k = size - at > 16 ? 16 : size - at;
                r[0] = 0x21;
                r[3] = static_cast<u8>((k - 1) << 4);
                r[4] = static_cast<u8>((addr + at) >> 8);
                r[5] = static_cast<u8>(addr + at);
                if ((addr >> 16) == 0u) {
                    if (addr == 0x16u) memcpy(r + 6, kAccel, 10);
                } else if (W.id == kNoId) {
                    r[3] = 0xF7u;
                } else if (addr == 0xA400FAu) {
                    memcpy(r + 6, W.started ? W.id : kNoId, 6);
                } else if (addr == 0xA40020u) {
                    u8 b[16] = { 128, 128, 128, 0, 178, 178, 178, 0, 224, 32, 126, 219, 36, 132, 0, 0 };
                    u8 s = 0; for (int i = 0; i < 14; ++i) s = static_cast<u8>(s + b[i]);
                    b[14] = static_cast<u8>(s + 0x55); b[15] = static_cast<u8>(s + 0xAA);
                    memcpy(r + 6, b, 16);
                }
                Reply(r, 22);
                if (r[3] == 0xF7u) break;
            }
            break;
        }
        default: ++W.bad;
    }
    return true;
}
static bool Spare() { return true; }

static BtHidSlot& Open(const u8* id, bool uPro) {
    BtHidTransport tr; memset(&tr, 0, sizeof(tr));
    tr.sendL2capData = Send; tr.hasSpareCredit = Spare;
    BtHid_Reset(); g_tr = tr;
    memset(&W, 0, sizeof(W)); W.id = id;
    BtHidSlot& s = g_slots[0];
    s.active = 1; s.aclHandle = 0x42; s.intrDcid = 0x70; s.ctrlDcid = 0x71; s.stage = BTHID_STAGE_READY;
    s.intrLocalConf = s.intrRemoteConf = true; s.ready = 1;
    const u8 mac[6] = { 1, 2, 3, 4, 5, 6 }; memcpy(s.bdAddr, mac, 6);
    s.info.family = HID_FAMILY_WII_REMOTE; s.info.kind = HID_KIND_GAMEPAD;
    s.info.vid = 0x057E; s.info.pid = uPro ? 0x0330 : 0x0306;
    s.info.model = uPro ? HID_MODEL_WIIU_PRO : HID_MODEL_WII_REMOTE;
    SendFamilyHandshake(s);
    return s;
}
static void Input(const u8* r, int n) {
    u8 b[72]; b[0] = 0xA1u; memcpy(b + 1, r, n);
    HandleHidIntrData(0, g_slots[0], b, static_cast<u16>(n + 1));
}
static void Run(u32 ms) {
    for (u32 t = 0; t < ms; t += 10) {
        g_now += 10; BtHid_Tick(10);
        const int n = W.queued; W.queued = 0;
        for (int i = 0; i < n; ++i) {
            u8 b[24]; memcpy(b, W.queue[i], 24);
            HandleHidIntrData(0, g_slots[0], b, static_cast<u16>(W.qLen[i]));
        }
    }
}
static const HidPadState& Pad() { return g_slots[0].pad; }

// Informes 0x35 en reposo: botones, acelerometro en plano (1 g en Z) y extension.
static void Core(u8* r, u8 b1, u8 b2, const u8* ext, int n) {
    memset(r, 0xFF, 22);
    r[0] = 0x35; r[1] = b1; r[2] = b2; r[3] = 0x82; r[4] = 0x82; r[5] = 0x9E;
    if (ext) { memset(r + 6, 0, 16); memcpy(r + 6, ext, n); }
}
static const u8 kNunRest[6] = { 126, 132, 128, 128, 178, 0x03 };
static const u8 kClaRest[6] = { 0xA0, 0x20, 0x10, 0x00, 0xFF, 0xFF };

static void TestRemote() {
    u8 r[22];
    PadModes_Init(NULL);
    // Sin extension: se identifica, se rearma y A sigue siendo A.
    BtHidSlot& s = Open(kNoId, false);
    Run(4000);
    CHECK(s.wiiLink.ext == WII_EXT_NONE && s.wiiLink.step == WII_STEP_IDLE);
    CHECK(W.reporting && W.mode == 0x35 && W.leds == 0x10 && W.bad == 0);
    CHECK(s.wiiLink.battery == 72 && s.wiiSet.hasAccel == 1);
    Core(r, 0, 0x08, NULL, 0); Input(r, 22);
    CHECK(Pad().buttons == 0x1000 && Pad().battery == 72 && Pad().leftX == 0);
    const int quiet = W.sent;
    Run(60000);
    CHECK(W.sent == quiet);         // en reposo no manda nada

    // Se enchufa un Nunchuk en marcha.
    Plug(kNunId); Run(3000);
    CHECK(s.wiiLink.ext == WII_EXT_NUNCHUK && W.reporting && s.wiiHasCal == 1 && s.wiiSet.hasExtAccel == 1);
    Core(r, 0, 0, kNunRest, 6); Input(r, 22);
    CHECK(Pad().buttons == 0 && Pad().leftX == 0 && Pad().leftY == 0);
    u8 n[6]; memcpy(n, kNunRest, 6); n[0] = 224; n[1] = 36; n[5] = 0x01;    // derecha, abajo, C
    Core(r, 0, 0, n, 6); Input(r, 22);
    CHECK(Pad().leftX == 32767 && Pad().leftY < -32000 && Pad().buttons == 0x0100);
    NativePad np;
    CHECK(PadModes_ReadNative(XV_SRC_BT, 0, np) && np.ext == WII_EXT_NUNCHUK && np.battery == 72);
    CHECK((np.flags & (NATIVE_HAS_ACCEL | NATIVE_ACCEL_CALIBRATED | NATIVE_HAS_EXT_ACCEL)) ==
          (NATIVE_HAS_ACCEL | NATIVE_ACCEL_CALIBRATED | NATIVE_HAS_EXT_ACCEL));
    CHECK(np.accelMg[2] > 900 && np.accelMg[2] < 1100 && np.accelMg[0] > -80 && np.accelMg[0] < 80);
    CHECK(np.extAccelMg[2] > 900 && np.extAccelMg[2] < 1100);

    // Se quita y se pone un Classic; luego un Classic Pro.
    Plug(kNoId); Run(1500);
    CHECK(s.wiiLink.ext == WII_EXT_NONE && W.reporting && s.wiiHasCal == 0);
    Core(r, 0, 0, NULL, 0); Input(r, 22);
    CHECK(Pad().buttons == 0 && Pad().leftX == 0 && Pad().leftY == 0);
    Plug(kClaId); Run(3000);
    CHECK(s.wiiLink.ext == WII_EXT_CLASSIC && W.reporting);
    Core(r, 0, 0, kClaRest, 6); Input(r, 22);
    CHECK(Pad().buttons == 0 && Pad().leftX == 0 && Pad().rightX == 0 && Pad().leftTrigger == 0);
    u8 c[6]; memcpy(c, kClaRest, 6);
    c[0] = 0xBF; c[5] = static_cast<u8>(~0x40);     // stick izquierdo a la derecha y B
    Core(r, 0, 0, c, 6); Input(r, 22);
    CHECK(Pad().leftX > 32000 && Pad().leftY == 0 && Pad().buttons == 0x1000);
    memcpy(c, kClaRest, 6); c[4] = static_cast<u8>(~(0x40 | 0x20 | 0x04)); c[2] |= 0x60; c[3] |= 0xE0;
    Core(r, 0, 0, c, 6); Input(r, 22);              // abajo, L a fondo y START
    CHECK(Pad().buttons == (0x0002 | 0x0100 | 0x0010));
    Plug(kNoId); Run(1500); Plug(kProId); Run(3000);
    CHECK(s.wiiLink.ext == WII_EXT_CLASSIC_PRO);

    // Una guitarra no tiene decodificador: no mueve nada, pero el mando sigue.
    Plug(kNoId); Run(1500); Plug(kGtrId); Run(4000);
    CHECK(s.wiiLink.ext == WII_EXT_OTHER && W.reporting);
    Core(r, 0, 0x08, kNunRest, 6); r[11] = 0; Input(r, 22);
    CHECK(Pad().buttons == 0x1000 && Pad().leftX == 0 && Pad().leftY == 0);
    CHECK(W.ledWrites == 1 && W.bad == 0);          // el LED no se ha tocado

    // Con el motor en marcha, ninguna orden lo para.
    s.lastLeftMotor = 60000; s.targetLeftMotor = 60000; W.wantRumble = true;
    Plug(kNoId); Run(900); Plug(kNunId); Run(900);
    CHECK(W.rumbleLost == 0);
    W.wantRumble = false;

    // Extensiones a mala idea: quitar y poner en cualquier momento.
    static const u8* const kIds[5] = { kNoId, kNunId, kClaId, kProId, kGtrId };
    static const u8 kWant[5] = { WII_EXT_NONE, WII_EXT_NUNCHUK, WII_EXT_CLASSIC, WII_EXT_CLASSIC_PRO, WII_EXT_OTHER };
    for (int i = 0; i < 300; ++i) {
        const u32 changes = 1u + Rnd() % 4u;
        u32 k = 0;
        for (u32 j = 0; j < changes; ++j) {
            Plug(kNoId); Run(10u + Rnd() % 300u);
            k = Rnd() % 5u; Plug(kIds[k]); Run(10u + Rnd() % 300u);
        }
        Run(5000);
        CHECK(s.wiiLink.ext == kWant[k] && W.reporting && s.wiiLink.step == WII_STEP_IDLE);
    }
}

static void TestSilentAndPending() {
    // No contesta a las lecturas: decodifica como siempre y deja de insistir.
    BtHidSlot& s = Open(kNunId, false); W.dead = true; W.queued = 0; s.wiiHasCal = 0;
    Run(20000);
    CHECK(W.reporting && s.wiiLink.step == WII_STEP_IDLE && W.sent < 40);
    u8 r[22]; Core(r, 0, 0, kNunRest, 6); r[6] = 255; r[11] = 0x02;    // Z
    Input(r, 22);
    HidPadState old; memset(&old, 0, sizeof(old));
    CHECK(DecodeWiiRemote(r, 22, old) && old.buttons == Pad().buttons && old.leftX == Pad().leftX);
}

static void TestWiiUPro() {
    BtHidSlot& s = Open(kUProId, true);
    CHECK(W.mode == 0x3D);
    Run(4000);
    CHECK(s.wiiLink.ext == WII_EXT_WIIU_PRO && W.mode == 0x3D && W.reporting);
    // LX, RX, LY, RY de 12 bits, botones a 1 = suelto; bateria 4, sin cable.
    u8 r[22]; memset(r, 0xFF, sizeof(r));
    const u8 rest[11] = { 0x00, 0x08, 0x10, 0x08, 0xF0, 0x07, 0x00, 0x08, 0xFF, 0xFF, 0x4F };
    r[0] = 0x3D; memcpy(r + 1, rest, 11); Input(r, 22);
    CHECK(Pad().valid && Pad().buttons == 0 && Pad().leftX == 0 && Pad().rightX == 0 && Pad().battery == 100);
    r[1] = 0xE8; r[2] = 0x0B; r[10] = static_cast<u8>(~0x80); r[11] = 0x4D; Input(r, 22);
    CHECK(Pad().leftX > 32000 && Pad().leftTrigger == 255 && Pad().buttons == 0x0040);  // ZL y L3
    r[0] = 0x3D; Input(r, 5);       // truncado: se queda como estaba
    CHECK(Pad().leftX > 32000);
}

static void TestGarbage() {
    static const u8* const kIds[6] = { kNoId, kNunId, kClaId, kProId, kGtrId, kUProId };
    for (int e = 0; e < 6; ++e) {
        BtHidSlot& s = Open(kIds[e], e == 5);
        Run(3000);
        for (int i = 0; i < 20000; ++i) {
            u8 r[64];
            for (int k = 0; k < 64; ++k) r[k] = static_cast<u8>(Rnd());
            if (Rnd() & 3u) r[0] = static_cast<u8>(0x20u + Rnd() % 0x20u);
            const int n = 1 + static_cast<int>(Rnd() % 63u);
            // Copia de tamano justo: una lectura de mas la ve el depurador de memoria.
            u8* exact = static_cast<u8*>(malloc(n + 1));
            exact[0] = 0xA1u; memcpy(exact + 1, r, n);
            HandleHidIntrData(0, s, exact, static_cast<u16>(n + 1));
            free(exact);
            if ((i & 63) == 0) Run(20);
        }
        CHECK(W.bad == 0);
        Plug(kIds[e]); Run(30000);
        CHECK(W.reporting);
    }
}

static void TestMotion() {
    WiiMotion m; memset(&m, 0, sizeof(m));
    const short rest[3] = { 0, 0, 1000 }, hit[3] = { 0, 0, 2600 }, mid[3] = { 0, 0, 1700 }, weak[3] = { 0, 0, 2000 };
    CHECK(!WiiMotion_Shake(m, 0, rest, 2, 1000) && !WiiMotion_Shake(m, 0, weak, 2, 1010));
    CHECK(WiiMotion_Shake(m, 0, hit, 2, 1020));
    CHECK(WiiMotion_Shake(m, 0, mid, 2, 1100));     // histeresis: no se suelta por encima de 1,4 g
    CHECK(WiiMotion_Shake(m, 0, rest, 2, 1200));    // duracion minima
    CHECK(!WiiMotion_Shake(m, 0, rest, 2, 1300));
    CHECK(WiiMotion_Shake(m, 1, weak, 1, 1300) && !WiiMotion_Shake(m, 0, hit, 3, 1300));
    memset(&m, 0, sizeof(m));
    CHECK(WiiMotion_Shake(m, 0, hit, 2, 0xFFFFFFF0u) && WiiMotion_Shake(m, 0, rest, 2, 0x20u) &&
          !WiiMotion_Shake(m, 0, rest, 2, 0x100u));  // vuelta del reloj
    short x = 0, y = 0;
    const short tilt[3] = { 0, 900, 300 };
    for (int i = 0; i < 40; ++i) WiiMotion_Tilt(m, tilt, true, false, x, y);
    CHECK(x < -30000 && y == 0);
    for (int i = 0; i < 40; ++i) WiiMotion_Tilt(m, rest, true, false, x, y);
    CHECK(x == 0 && y == 0);
}

// ---- GameCube ----
static void GcPad(u8* r, int port, u8 st) {
    u8* d = r + 1 + port * 9;
    d[0] = st; d[1] = d[2] = 0; d[3] = d[4] = d[5] = d[6] = 128; d[7] = d[8] = 0;
}

static void TestGcSame() {
    // Un solo mando centrado: lo mismo que daba el parser de siempre.
    HidDeviceInfo info; memset(&info, 0, sizeof(info));
    info.kind = HID_KIND_GAMEPAD; info.family = HID_FAMILY_GAMECUBE; info.vid = 0x057E; info.pid = 0x0337;
    for (int port = 0; port < 4; ++port) {
        GcPorts g; GcPorts_Reset(g);
        u8 r[37]; memset(r, 0, sizeof(r)); r[0] = 0x21;
        GcPad(r, port, 0x14);
        CHECK(GcPorts_Update(g, r, 37) == (1u << port) && g.primary == port && GcPorts_Ready(g) == 1u);
        for (int i = 0; i < 3000; ++i) {
            u8* d = r + 1 + port * 9;
            for (int k = 1; k < 9; ++k) d[k] = static_cast<u8>(Rnd());
            HidPadState a, b; memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
            CHECK(GcPorts_Update(g, r, 37) == (1u << port));
            u8 c[9]; GcPorts_Calibrated(g, port, r, c);
            const bool ra = Hid_DecodeGamepad(info, r, 37, a), rb = Hid_DecodeGameCubePort(c, b);
            CHECK(ra && rb && memcmp(&a, &b, sizeof(a)) == 0);
        }
    }
}

static void TestGcRandom() {
    GcPorts g; GcPorts_Reset(g);
    u8 r[37]; memset(r, 0, sizeof(r)); r[0] = 0x21;
    bool in[4] = { false, false, false, false };
    int owner = -1;
    for (int i = 0; i < 20000; ++i) {
        if (Rnd() % 20u == 0u) { const u32 p = Rnd() % 4u; in[p] = !in[p]; }
        for (int p = 0; p < 4; ++p) {
            if (in[p]) GcPad(r, p, static_cast<u8>(p == 2 ? 0x24 : 0x14)); else GcPad(r, p, 0x04);
            r[1 + p * 9 + 1] = static_cast<u8>(1u << p);
        }
        for (int k = 0; k < 7; ++k) GcPorts_Update(g, r, 37);
        const u32 ready = GcPorts_Ready(g);
        int n = 0;
        for (int p = 0; p < 4; ++p) {
            CHECK((g.port[p].present != 0u) == in[p]);
            if (in[p]) ++n;
            if (in[p] && p != g.primary) CHECK(ready & (1u << (4 + p)));
        }
        CHECK((n != 0) == (g.primary < 4u) && ((ready & 1u) != 0u) == (g.primary < 4u && in[g.primary]));
        // El primero no cambia de jugador mientras quede alguien.
        if (owner >= 0 && n != 0) CHECK(g.primary == owner);
        owner = n ? g.primary : -1;
        const bool all[4] = { true, true, true, true };
        const u8 mask = GcPorts_RumbleMask(g, all);
        for (int p = 0; p < 4; ++p) CHECK(((mask >> p) & 1u) == (in[p] && p != 2 ? 1u : 0u)); // WaveBird no vibra
    }
    CHECK(GcPorts_Update(g, r, 36) == 0u && GcPorts_Update(g, NULL, 37) == 0u);
    const GcPorts keep = g; r[0] = 0x22;
    CHECK(GcPorts_Update(g, r, 37) == 0u && memcmp(&keep, &g, sizeof(g)) == 0);
}

static void TestGcCalibration() {
    GcPorts g; GcPorts_Reset(g);
    u8 r[37]; memset(r, 0, sizeof(r)); r[0] = 0x21;
    r[1] = 0x14;        // conectado pero todavia a cero: se espera
    CHECK(GcPorts_Update(g, r, 37) == 0u && GcPorts_Ready(g) == 0u);
    GcPad(r, 0, 0x14); r[4] = 136; r[5] = 121; r[8] = 28; r[9] = 31;
    CHECK(GcPorts_Update(g, r, 37) == 1u);
    u8 c[9]; GcPorts_Calibrated(g, 0, r, c);
    CHECK(c[3] == 128 && c[4] == 128 && c[7] == 0 && c[8] == 0);
    r[8] = 255; r[4] = 255; GcPorts_Calibrated(g, 0, r, c);
    CHECK(c[7] == 255 && c[3] == 247);
    // Conectado con el stick a fondo: vale el centro nominal.
    GcPorts_Reset(g); GcPad(r, 0, 0x14); r[4] = 230;
    GcPorts_Update(g, r, 37); GcPorts_Calibrated(g, 0, r, c);
    CHECK(c[3] == 230);
    NativePad n; r[2] = 0x81; r[3] = 0x03; GcPorts_Calibrated(g, 0, r, c); GcPorts_Native(c, true, n);
    CHECK(n.buttons == (NB_BIT(NB_A) | NB_BIT(NB_UP) | NB_BIT(NB_PLUS) | NB_BIT(NB_Z)) && (n.flags & NATIVE_WIRELESS));
}

int main() {
    TestRemote();
    TestSilentAndPending();
    TestWiiUPro();
    TestGarbage();
    TestMotion();
    TestGcSame();
    TestGcRandom();
    TestGcCalibration();
    return Finish("test_wii_gc");
}
