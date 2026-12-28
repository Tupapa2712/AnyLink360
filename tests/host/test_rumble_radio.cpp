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

int main() {
    const u32 start[] = { 5000u, 0xFFFFFF00u, 0xFFFFFFFFu - 9000u };
    for (int i = 0; i < 3; ++i) {
        g_now = start[i];
        TestXbox();
        TestOthers();
        TestSwitch();
    }
    TestBle();
    return Finish("test_rumble_radio");
}
