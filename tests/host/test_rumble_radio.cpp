// SPDX-License-Identifier: GPL-3.0-or-later
// Vibracion por Bluetooth y BLE con bt_hid.cpp y ble_hogp.cpp de verdad: bytes, reenvio,
// falta de creditos ACL, juego en pausa y parada.
#include "x12a_test.h"
#include "src/anylink_time.h"
static unsigned int g_now = 5000u;
static unsigned int FakeNow() { return g_now; }
#define AnyLink_NowMs FakeNow
#include "src/bt_hid.cpp"
#undef AnyLink_NowMs
#define private public
#include "src/ble_gatt.h"
#undef private

// ble_hogp.cpp repite nombres internos de bt_hid.cpp: se incluye con otros.
#define PutLe16 BlePutLe16
#define GetLe16 BleGetLe16
#define g_state g_bleState
#define g_handle g_bleHandle
#define g_pad g_blePad
#define L2CAP_CID_ATT kBleCidAtt
#include "src/ble_hogp.cpp"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

struct Tx { u16 handle; u16 cid; u16 len; u8 d[96]; u32 at; };
static Tx g_tx[4096];
static int g_n = 0;
static bool g_credits = true, g_spare = true;
static bool Send(u16 h, u16 cid, const u8* d, u16 len) {
    if (!g_credits) return false;
    if (g_n < 4096) { Tx& t = g_tx[g_n++]; t.handle = h; t.cid = cid; t.len = len; memcpy(t.d, d, len > 96 ? 96 : len); t.at = g_now; }
    return true;
}
static bool Spare() { return g_spare; }
static u32 Gap(int i) { return g_tx[i].at - g_tx[i - 1].at; }

static BtHidSlot& OpenBt(u8 family) {
    BtHidTransport tr;
    memset(&tr, 0, sizeof(tr));
    tr.sendL2capData = Send;
    tr.hasSpareCredit = Spare;
    BtHid_Reset();
    g_tr = tr;
    BtHidSlot& s = g_slots[0];
    s.active = 1; s.ready = 1; s.stage = BTHID_STAGE_READY; s.aclHandle = 0x42; s.intrDcid = 0x70;
    s.info.family = family; s.info.kind = HID_KIND_GAMEPAD; s.switchFull = 1; s.reports = 1;
    g_n = 0; g_credits = g_spare = true;
    return s;
}
static void Run(u32 ms) { for (u32 t = 0; t < ms; t += 20) { g_now += 20; BtHid_Tick(20); } }
static bool Is(const Tx& t, const u8* d, int len) { return t.len == len && memcmp(t.d, d, len) == 0; }

static void TestXbox() {
    OpenBt(HID_FAMILY_XBOX_BT);
    BtHid_SetSlotRumble(0, 0x8000, 0x4000, 0);
    Run(20);
    const u8 on[10] = { 0xA2, 3, 0x0F, 0, 0, 50, 25, 0xFF, 0, 1 };
    CHECK(g_n == 1 && Is(g_tx[0], on, 10)); // los bytes de siempre
    // El juego mantiene la fuerza sin volver a llamar: no se corta a los 2,5 s.
    Run(9000);
    CHECK(g_n == 5);
    for (int i = 1; i < g_n; ++i) CHECK(Is(g_tx[i], on, 10) && Gap(i) < 2550);
    Run(3000); // en pausa: a los 10 s se para
    const u8 off[10] = { 0xA2, 3, 0x0F, 0, 0, 0, 0, 0, 0, 1 };
    CHECK(g_n == 6 && Is(g_tx[5], off, 10));
    Run(20000);
    CHECK(g_n == 6);
    // Sin creditos: la parada queda pendiente y sale en cuanto hay sitio.
    BtHid_SetSlotRumble(0, 0x8000, 0, 0); Run(40);
    const int n = g_n;
    g_credits = false;
    BtHid_SetSlotRumble(0, 0, 0, 0); Run(2000);
    CHECK(g_n == n);
    g_credits = true; Run(40);
    CHECK(g_n == n + 1 && Is(g_tx[n], off, 10));
    // Con musica y sin sitio de sobra el reenvio cede, pero no deja caducar la orden.
    Run(100);
    BtHid_SetSlotRumble(0, 0x8000, 0, 0); Run(20);
    const int k = g_n;
    g_spare = false; Run(2380);
    CHECK(g_n == k);
    Run(60);
    CHECK(g_n == k + 1 && Gap(k) < 2550);
    // Titulo nuevo: UnbindSlot pide 0,0 y no hay mas reenvios.
    BtHid_SetSlotRumble(0, 0, 0, 0); Run(20);
    const int z = g_n;
    CHECK(Is(g_tx[z - 1], off, 10));
    Run(20000);
    CHECK(g_n == z);
}

static void TestOthers() {
    OpenBt(HID_FAMILY_PS4);
    BtHid_SetSlotRumble(0, 0x8000, 0x4000, 0);
    Run(30000);
    CHECK(g_n == 1); // GameSir y demas clones: una vez por cambio, como siempre
    CHECK(g_tx[0].len == 79 && g_tx[0].d[1] == 0x11);
    BtHid_SetSlotRumble(0, 0, 0, 0); Run(20);
    CHECK(g_n == 2 && g_tx[1].len == 79);
    int diff = 0; // entre fuerza y parada solo cambian los dos motores y el CRC
    for (int i = 0; i < 75; ++i) if (g_tx[0].d[i] != g_tx[1].d[i]) ++diff;
    CHECK(diff == 2);

    OpenBt(HID_FAMILY_PS5);
    BtHid_SetSlotRumble(0, 0x8000, 0x4000, 1);
    Run(30000);
    CHECK(g_n == 1 && g_tx[0].d[1] == 0x31);

    OpenBt(HID_FAMILY_WII_REMOTE);
    BtHid_SetSlotRumble(0, 0x8000, 0, 0);
    Run(30000);
    CHECK(g_n == 1 && g_tx[0].len == 3 && g_tx[0].d[2] == 0x11);

    // DualShock 3: su orden dura unos 5 s.
    OpenBt(HID_FAMILY_PS3);
    BtHid_SetSlotRumble(0, 0x8000, 0x4000, 0);
    Run(9000);
    CHECK(g_n == 5);
    for (int i = 1; i < g_n; ++i) CHECK(!memcmp(g_tx[i].d, g_tx[0].d, 50));
    Run(3000);
    CHECK(g_n == 6 && memcmp(g_tx[5].d, g_tx[0].d, 50) != 0);
}

static void TestSwitch() {
    BtHidSlot& s = OpenBt(HID_FAMILY_SWITCH_PRO);
    BtHid_SetSlotRumble(0, 0x8000, 0x4000, 0);
    Run(1000);
    u8 hd[8];
    SwitchRumble_Encode(0x8000, 0x4000, hd); // vectores contra SDL en test_rumble_proto
    CHECK(g_n >= 15 && g_n <= 34);
    for (int i = 0; i < g_n; ++i) {
        CHECK(g_tx[i].len == 11 && g_tx[i].d[1] == 0x10 && g_tx[i].d[2] == (i & 15));
        CHECK(!memcmp(g_tx[i].d + 3, hd, 8));
        if (i) CHECK(Gap(i) >= 30);
    }
    // Un subcomando en medio no corta la vibracion.
    g_n = 0;
    CHECK(SendSwitchProSubcmd(s, 0x03, 0x30));
    CHECK(!memcmp(g_tx[0].d + 3, hd, 8) && g_tx[0].d[11] == 3 && g_tx[0].d[12] == 0x30);
    BtHid_SetSlotRumble(0, 0, 0, 0); Run(80);
    const u8 neutral[8] = { 0, 1, 0x40, 0x40, 0, 1, 0x40, 0x40 };
    CHECK(!memcmp(g_tx[g_n - 1].d + 3, neutral, 8));
    const int n = g_n;
    Run(5000);
    CHECK(g_n == n);
    CHECK(SendSwitchProSubcmd(s, 0x03, 0x30) && !memcmp(g_tx[n].d + 3, neutral, 8));
}

static void BleRun(u32 ms) { for (u32 t = 0; t < ms; t += 20) { g_now += 20; BleHogp_Tick(20); } }
static void TestBle() {
    BleHogp_SetTransport(0, Send, 0);
    BleHogp_Reset();
    g_bleState = BLE_READY;
    g_bleHandle = 0x10; g_padReady = true;
    g_gatt.m_outputValue = 0x25;
    g_gatt.m_outputWriteNoRsp = true;
    g_n = 0; g_credits = true;
    BleHogp_SetRumble(0x1234, 0x8000);
    CHECK(g_n == 0); // lo envia el hilo del Bluetooth
    BleRun(20);
    const u8 on[11] = { 0x52, 0x25, 0, 3, 0, 0, 7, 50, 0xFF, 0, 0 };
    CHECK(g_n == 1 && g_tx[0].cid == 4 && Is(g_tx[0], on, 11));
    for (int i = 0; i < 100; ++i) { BleHogp_SetRumble(0x1234, 0x8000); BleRun(20); }
    CHECK(g_n == 2 && Gap(1) < 2550); // repetir el valor no manda mas
    BleRun(12000);
    const u8 off[11] = { 0x52, 0x25, 0, 3, 0, 0, 0, 0, 0xFF, 0, 0 };
    CHECK(Is(g_tx[g_n - 1], off, 11));
    const int n = g_n;
    BleRun(10000);
    CHECK(g_n == n);
    BleHogp_SetRumble(0x1234, 0x8000); BleRun(20);
    CHECK(g_n == n + 1 && Is(g_tx[n], on, 11)); // vuelve de la pausa con la misma fuerza
    // Parada sin creditos, y con escritura que espera respuesta.
    g_credits = false;
    BleHogp_SetRumble(0, 0); BleRun(1000);
    g_credits = true; BleRun(40);
    CHECK(g_n == n + 2 && Is(g_tx[n + 1], off, 11));
    g_gatt.m_outputWriteNoRsp = false;
    BleHogp_SetRumble(0x8000, 0); BleRun(100);
    CHECK(g_n == n + 3 && g_tx[n + 2].d[0] == 0x12 && g_attPending);
    BleHogp_SetRumble(0, 0); BleRun(100);
    CHECK(g_n == n + 3); // una sola peticion ATT a la vez
    g_attPending = false; BleRun(40);
    CHECK(g_n == n + 4 && g_tx[n + 3].d[6] == 0);
}

// Stadia por Bluetooth (#76). Mapa rehecho con el orden de SDL y Linux: informe 3
// (cruceta, 15 botones, sticks, freno, acelerador, consumer) y salida 5 (2 x 16 bits).
static const u8 kStadiaMap[] = {
    0x05,0x01,0x09,0x05,0xA1,0x01,0x85,0x03,
    0x05,0x01,0x75,0x04,0x95,0x01,0x15,0x00,0x25,0x07,0x09,0x39,0x81,0x42,
    0x75,0x01,0x95,0x04,0x81,0x01,
    0x05,0x09,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0F,
    0x09,0x12,0x09,0x11,0x09,0x14,0x09,0x13,0x09,0x0D,0x09,0x0C,0x09,0x0B,0x09,0x0F,
    0x09,0x0E,0x09,0x08,0x09,0x07,0x09,0x05,0x09,0x04,0x09,0x02,0x09,0x01,0x81,0x02,
    0x75,0x01,0x95,0x01,0x81,0x01,
    0x05,0x01,0x15,0x01,0x26,0xFF,0x00,0x75,0x08,0x95,0x04,
    0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,0x81,0x02,
    0x05,0x02,0x15,0x00,0x26,0xFF,0x00,0x95,0x02,0x09,0xC5,0x09,0xC4,0x81,0x02,
    0x05,0x0C,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x03,0x09,0xE9,0x09,0xEA,0x09,0xCD,0x81,0x02,
    0x95,0x05,0x81,0x01,
    0x85,0x05,0x06,0x0F,0x00,0x09,0x97,0x75,0x10,0x95,0x02,0x27,0xFF,0xFF,0x00,0x00,0x91,0x02,0xC0 };

static bool Stadia(u8 hat, u8 b1, u8 b2, HidPadState& st, u8 lx = 128, u8 ly = 128, u8 rx = 128, u8 ry = 128,
                   u8 lt = 0, u8 rt = 0) {
    const u8 r[10] = { hat, b1, b2, lx, ly, rx, ry, lt, rt, 0 };
    const u32 before = g_reports;
    GattReportCb(r, sizeof(r));
    return BleHogp_GetPadState(st) && g_reports == before + 1u;
}

static void TestStadia() {
    BleHogp_SetTransport(0, Send, 0);
    BleHogp_Reset();
    strcpy(g_peerName, "Xbox Wireless Controller (BLE)");
    g_bleState = BLE_READY;
    g_bleHandle = 0x41;
    GattMapCb(kStadiaMap, sizeof(kStadiaMap));
    CHECK(g_bleHaveMap && g_bleMap.fieldCount >= 25 && g_blePadId == 3 && g_blePadBytes == 10 && g_stadia);
    CHECK(!strcmp(g_peerName, "Google Stadia Controller"));
    HidPadState st;
    // Recien conectado con la cruceta en abajo-derecha: su valor es igual al ID.
    static const u16 dpad[9] = { 1, 1 | 8, 8, 2 | 8, 2, 2 | 4, 4, 1 | 4, 0 };
    CHECK(Stadia(3, 0, 0, st) && st.buttons == dpad[3] && abs(st.leftX) < 300 && abs(st.rightY) < 300);
    for (u8 h = 0; h < 9; ++h) CHECK(Stadia(h, 0, 0, st) && st.buttons == dpad[h]);
    CHECK(Stadia(8, 0, 0, st) && st.buttons == 0 && abs(st.leftX) < 300 && abs(st.leftY) < 300 &&
          abs(st.rightX) < 300 && abs(st.rightY) < 300 && st.leftTrigger == 0 && st.rightTrigger == 0);
    static const struct { u8 b1, b2; u16 out; } btn[] = {
        { 0, 0x40, 0x1000 }, { 0, 0x20, 0x2000 }, { 0, 0x10, 0x4000 }, { 0, 0x08, 0x8000 },    // A B X Y
        { 0, 0x04, 0x0100 }, { 0, 0x02, 0x0200 }, { 0, 0x01, 0x0040 }, { 0x80, 0, 0x0080 },    // LB RB L3 R3
        { 0x40, 0, 0x0020 }, { 0x20, 0, 0x0010 }, { 0x10, 0, 0x0400 },                         // Back Start Guide
        { 0x01, 0, 0 }, { 0x02, 0, 0 } };                                                      // Captura y Asistente
    for (int i = 0; i < 13; ++i) CHECK(Stadia(8, btn[i].b1, btn[i].b2, st) && st.buttons == btn[i].out);
    CHECK(Stadia(8, 0, 0, st, 255, 1, 1, 255, 255, 128));
    CHECK(st.leftX > 32000 && st.leftY > 32000 && st.rightX < -32000 && st.rightY < -32000);
    CHECK(st.leftTrigger == 255 && st.rightTrigger == 128);

    g_gatt.m_outputValue = 0x25;
    g_gatt.m_outputWriteNoRsp = true;
    g_n = 0; g_credits = true;
    BleHogp_SetRumble(0x1234, 0x8000); BleRun(20);
    const u8 on[7] = { 0x52, 0x25, 0, 0x34, 0x12, 0x00, 0x80 };
    CHECK(g_n == 1 && Is(g_tx[0], on, 7));
    BleHogp_SetRumble(0, 0); BleRun(100);
    const u8 off[7] = { 0x52, 0x25, 0, 0, 0, 0, 0 };
    CHECK(g_n == 2 && Is(g_tx[1], off, 7));

    // Un mando que si manda el ID se lee como antes, aunque use el mismo mapa.
    BleHogp_Reset();
    GattMapCb(kStadiaMap, sizeof(kStadiaMap));
    const u8 withId[11] = { 3, 8, 0, 0x40, 128, 128, 128, 128, 0, 0, 0 };
    GattReportCb(withId, sizeof(withId));
    CHECK(BleHogp_GetPadState(st) && st.buttons == 0x1000 && abs(st.leftX) < 300);
    BleHogp_Reset();
    CHECK(!g_stadia && !g_bleNoId && g_blePadId == 0);
}

// --- #38: mandos que conectaban por Bluetooth y no daban botones ---
// Raton (ID 3) y mando (ID 1, 14 bytes), con relleno: pasa de dos lecturas con MTU 23.
static const u8 kComboMap[] = {
    0x05,0x01,0x09,0x02,0xA1,0x01,0x85,0x03,0x09,0x30,0x09,0x31,0x15,0x81,0x25,0x7F,0x75,0x08,0x95,0x02,0x81,0x06,0xC0,
    0x05,0x01,0x09,0x05,0xA1,0x01,0x85,0x01,
    0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,0x15,0x80,0x25,0x7F,0x75,0x08,0x95,0x04,0x81,0x02,
    0x05,0x02,0x09,0xC5,0x09,0xC4,0x15,0x00,0x26,0xFF,0x00,0x75,0x08,0x95,0x02,0x81,0x02,
    0x75,0x08,0x95,0x02,0x81,0x01,
    0x05,0x01,0x09,0x39,0x15,0x01,0x25,0x08,0x75,0x04,0x95,0x01,0x81,0x42,
    0x05,0x09,0x19,0x01,0x29,0x0C,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0C,0x81,0x02,
    0x75,0x08,0x95,0x04,0x81,0x01,0xC0 };
struct FakePad { int reports; bool refFirst; bool noMtu; int writes[32]; int nWrites; int reads; };
static FakePad g_fp;
static void Rx(const u8* d, int n) {
    u8 p[300];
    p[0] = (u8)n; p[1] = (u8)(n >> 8); p[2] = 4; p[3] = 0;
    memcpy(p + 4, d, n);
    BleHogp_OnAclPacket(0x41, 2u, p, (u16)(n + 4));
}
static void Err(u8 op, u16 h, u8 code) { const u8 e[5] = { 1, op, (u8)h, (u8)(h >> 8), code }; Rx(e, 5); }
// Informes: caracteristica en 10+4i, valor 11+4i, CCCD y referencia detras (orden segun refFirst).
static void Serve() {
    for (int i = 0; i < g_n && i < 400; ++i) {
        const Tx t = g_tx[i];
        if (t.cid != 4u) continue;
        const u16 h = (u16)(t.d[1] | (t.d[2] << 8));
        const int last = 10 + 4 * g_fp.reports;
        if (t.d[0] == 0x02) {
            if (g_fp.noMtu) Err(2, 0, 6);
            else { const u8 r[3] = { 3, 23, 0 }; Rx(r, 3); }
        } else if (t.d[0] == 0x08) {
            u8 r[9] = { 9, 7 };
            int at = h <= 2 ? 2 : h <= 5 ? 5 : 10 + 4 * ((h - 10 + 3) / 4);
            if (h > 5 && h <= 10) at = 10;
            u16 uuid = at == 2 ? 0x2A4B : at == 5 ? 0x2A19 : 0x2A4D;
            if (at > 5 && at >= last) { Err(8, h, 0x0A); continue; }
            r[2] = (u8)at; r[4] = uuid == 0x2A4D ? 0x12 : 0x02; r[5] = (u8)(at + 1); r[7] = (u8)uuid; r[8] = (u8)(uuid >> 8);
            Rx(r, 9);
        } else if (t.d[0] == 0x12) {
            const int k = (h - 11) % 4;
            if (h > 11 && h < last && k == (g_fp.refFirst ? 2 : 1)) {
                g_fp.writes[g_fp.nWrites++] = h;
                const u8 r[1] = { 0x13 }; Rx(r, 1);
            } else Err(0x12, h, 3);
        } else if (t.d[0] == 0x0A || t.d[0] == 0x0C) {
            ++g_fp.reads;
            u8 r[23] = { (u8)(t.d[0] + 1) };
            if (h == 3) {
                const int off = t.d[0] == 0x0C ? (t.d[3] | (t.d[4] << 8)) : 0;
                int n = (int)sizeof(kComboMap) - off; if (n > 22) n = 22; if (n < 0) n = 0;
                memcpy(r + 1, kComboMap + off, n); Rx(r, n + 1);
            } else if (h == 6) { r[1] = 73; Rx(r, 2); }
            else if (h > 11 && h < last && (h - 11) % 4 == (g_fp.refFirst ? 1 : 2)) {
                r[1] = (h - 11) / 4 == 0 ? 3 : 1; r[2] = 1; Rx(r, 3);   // el primero es el raton
            } else Err(t.d[0], h, 2);
        }
    }
}
static void Notify(u16 h, const u8* d, int n) { u8 p[40] = { 0x1B, (u8)h, (u8)(h >> 8) }; memcpy(p + 3, d, n); Rx(p, n + 3); }
static void Connect(int reports, bool refFirst, bool noMtu) {
    memset(&g_fp, 0, sizeof(g_fp));
    g_fp.reports = reports; g_fp.refFirst = refFirst; g_fp.noMtu = noMtu;
    BleHogp_SetTransport(0, Send, 0);
    BleHogp_Reset();
    strcpy(g_peerName, "Flydigi VADER4P");
    g_bleHandle = 0x41; g_n = 0; g_credits = true;
    StartGatt();
    Serve();
}
static void TestCombo() {
    HidPadState st;
    for (int v = 0; v < 4; ++v) {
        const bool refFirst = (v & 1) != 0;
        Connect(2, refFirst, (v & 2) != 0);
        CHECK(g_gatt.IsReady() && g_gatt.ReportCount() == 2 && g_fp.nWrites == 2);  // los dos activados
        CHECK(g_gatt.m_mapLen == sizeof(kComboMap) && memcmp(g_gatt.m_map, kComboMap, sizeof(kComboMap)) == 0);
        CHECK(g_bleHaveMap && g_blePadId == 1 && g_blePadBytes >= 10);              // el mando, no el raton
        const u8 mouse[2] = { 1, 90 };
        Notify(11, mouse, 2);
        CHECK(!BleHogp_GetPadState(st));
        u8 pad[14] = { 0 };                                                           // sin ID
        Notify(15, pad, 14);
        CHECK(BleHogp_GetPadState(st) && st.buttons == 0 && abs(st.leftX) < 300 && abs(st.leftY) < 300);
        pad[0] = 127; pad[8] = 0x10;
        Notify(15, pad, 14);
        CHECK(BleHogp_GetPadState(st) && st.leftX > 32000 && (st.buttons & 0xF000) != 0);
        pad[11] = 0x80;                                                              // Home
        Notify(15, pad, 14);
        CHECK(BleHogp_GetPadState(st) && (st.buttons & 0x0400) != 0 && BleHogp_ConsumeGuidePressed());
        const u32 n = g_reports;
        Notify(11, mouse, 2);
        CHECK(g_reports == n && BleHogp_GetPadState(st) && st.leftX > 32000);
        // Bateria: a los 2 s y luego una vez por minuto.
        CHECK(BleHogp_GetBattery() == 0xFF);
        g_n = 0; BleRun(2100); Serve();
        CHECK(g_n == 1 && BleHogp_GetBattery() == 73);
        g_n = 0;
        for (int i = 0; i < 100; ++i) { Notify(15, pad, 14); BleRun(500); }
        CHECK(g_n == 0);
        BleHogp_Reset();
        CHECK(BleHogp_GetBattery() == 0xFF && g_gatt.ReportCount() == 0);
    }
    // Un solo informe: los mismos envios de siempre, sin leer referencias.
    Connect(1, false, false);
    CHECK(g_gatt.IsReady() && g_fp.nWrites == 1 && g_fp.reads == (int)(sizeof(kComboMap) / 22 + 1));
    // Sin mapa: el formato fijo de Flydigi, con ID y sin el.
    BleHogp_Reset(); strcpy(g_peerName, "Flydigi VADER4P");
    u8 r[15] = { 1, 0, 0, 0, 0, 0, 0, 0, 0, 0x10, 0, 0, 0x80, 0, 0 };
    GattReportCb(r, 15);
    CHECK(BleHogp_GetPadState(st) && (st.buttons & 0x1400) == 0x1400);
    GattReportCb(r + 1, 14);
    CHECK(BleHogp_GetPadState(st) && (st.buttons & 0x1400) == 0x1400);
    BleHogp_Reset();
}
static void TestSwitchSimple() {
    BtHidSlot& s = OpenBt(HID_FAMILY_SWITCH_PRO);
    s.switchFull = 0; s.info.vid = 0x057E; s.info.pid = 0x2009; s.info.model = HID_MODEL_SWITCH_PRO;
    s.info.hasReportIds = 1;
    static const struct { u8 a, b, c3, c4, c5; } m[] = {     // simple -> el mismo boton del completo
        { 1, 0, 4, 0, 0 }, { 2, 0, 8, 0, 0 }, { 4, 0, 1, 0, 0 }, { 8, 0, 2, 0, 0 }, { 0x10, 0, 0, 0, 0x40 },
        { 0x20, 0, 0x40, 0, 0 }, { 0x40, 0, 0, 0, 0x80 }, { 0x80, 0, 0x80, 0, 0 }, { 0, 1, 0, 1, 0 }, { 0, 2, 0, 2, 0 },
        { 0, 4, 0, 8, 0 }, { 0, 8, 0, 4, 0 }, { 0, 0x10, 0, 0x10, 0 } };
    static const u8 hat[9] = { 2, 6, 4, 5, 1, 9, 8, 10, 0 };
    for (int i = 0; i < 13 + 9; ++i) {
        const u8 a = i < 13 ? m[i].a : 0, b = i < 13 ? m[i].b : 0, h = i < 13 ? 8 : (u8)(i - 13);
        const u8 p[13] = { 0xA1, 0x3F, a, b, h, 0, 0x80, 0, 0x80, 0, 0x80, 0, 0x80 };
        u8 f[14] = { 0xA1, 0x30, 0, 0, 0, 0, 0, 0, 8, 0x80, 0, 8, 0x80, 0 };
        if (i < 13) { f[4] = m[i].c3; f[5] = m[i].c4; f[6] = m[i].c5; } else f[6] = hat[i - 13];
        s.switchFull = 0; HandleHidIntrData(0, s, p, sizeof(p));
        const HidPadState x = s.pad;
        CHECK(!s.switchFull && x.battery == 0xFF);           // se sigue pidiendo el modo completo
        HandleHidIntrData(0, s, f, sizeof(f));
        CHECK(s.switchFull && x.buttons == s.pad.buttons && x.leftTrigger == s.pad.leftTrigger &&
              x.rightTrigger == s.pad.rightTrigger && (i == 21 ? x.buttons == 0 : (x.buttons || x.leftTrigger || x.rightTrigger)));
        CHECK(abs(x.leftX) < 300 && abs(x.leftY) < 300 && abs(x.rightX) < 300 && abs(x.rightY) < 300);
    }
    s.switchFull = 0;
    const u8 up[13] = { 0xA1, 0x3F, 0, 0, 8, 0xFF, 0xFF, 0, 0, 0, 0, 0xFF, 0xFF }; // izq: derecha y arriba; der: lo contrario
    HandleHidIntrData(0, s, up, sizeof(up));
    CHECK(s.pad.leftX > 30000 && s.pad.leftY > 30000 && s.pad.rightX < -30000 && s.pad.rightY < -30000);
    // Cortado, de un Joy-Con o ya en modo completo: se ignora, como antes.
    const LONG n = s.reports;
    HandleHidIntrData(0, s, up, 8);
    s.switchFull = 1; HandleHidIntrData(0, s, up, sizeof(up));
    s.switchFull = 0; s.info.model = HID_MODEL_JOYCON; HandleHidIntrData(0, s, up, sizeof(up));
    CHECK(s.reports == n);
}

int main() {
    const u32 start[] = { 5000u, 0xFFFFFF00u, 0xFFFFFFFFu - 9000u };
    for (int i = 0; i < 3; ++i) {
        g_now = start[i];
        TestXbox();
        TestOthers();
        TestSwitch();
    }
    TestBle();
    TestStadia();
    TestCombo();
    TestSwitchSimple();
    return Finish("test_rumble_radio");
}
