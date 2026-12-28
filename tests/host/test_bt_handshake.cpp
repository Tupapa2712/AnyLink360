// SPDX-License-Identifier: GPL-3.0-or-later
// La orden de inicio de un mando Bluetooth que no cabe en los creditos ACL se repite, con limite.
#include "x12a_test.h"
#include "src/anylink_time.h"
static unsigned int g_now = 5000u;
static unsigned int FakeNow() { return g_now; }
#define AnyLink_NowMs FakeNow
#include "src/bt_hid.cpp"
#undef AnyLink_NowMs
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

static int g_try = 0, g_sent = 0, g_failFirst = 0;
static u8 g_last[96];
static bool Send(u16, u16, const u8* d, u16 len) {
    ++g_try;
    if (g_try <= g_failFirst) return false;
    ++g_sent; memcpy(g_last, d, len > 96 ? 96 : len);
    return true;
}
static bool Spare() { return true; }

static BtHidSlot& Open(u8 family, int failFirst) {
    BtHidTransport tr; memset(&tr, 0, sizeof(tr));
    tr.sendL2capData = Send; tr.hasSpareCredit = Spare;
    BtHid_Reset(); g_tr = tr;
    BtHidSlot& s = g_slots[0];
    s.active = 1; s.aclHandle = 0x42; s.intrDcid = 0x70; s.ctrlDcid = 0x71; s.stage = BTHID_STAGE_READY;
    s.intrLocalConf = s.intrRemoteConf = true; s.reports = 1; s.switchFull = 1; s.ready = 1;
    s.info.family = family; s.info.kind = HID_KIND_GAMEPAD;
    g_try = g_sent = 0; g_failFirst = failFirst;
    SendFamilyHandshake(s);
    return s;
}
static void Run(u32 ms) { for (u32 t = 0; t < ms; t += 20) { g_now += 20; BtHid_Tick(20); } }

int main() {
    // DualSense: la peticion Feature 0x05 pone el informe completo; un fallo la perdia para siempre.
    Open(HID_FAMILY_PS5, 3);
    CHECK(g_sent == 0);
    Run(1000);
    CHECK(g_sent == 1 && g_last[0] == 0x43 && g_last[1] == 0x05);
    Run(5000);
    CHECK(g_sent == 1);           // una vez entregada no se repite
    Open(HID_FAMILY_PS4, 2);
    Run(1000);
    CHECK(g_sent == 1 && g_last[1] == 0x11);
    Open(HID_FAMILY_SWITCH_PRO, 3); // los tres subcomandos fallan y salen juntos en la repeticion
    Run(1000);
    CHECK(g_sent == 3);
    Open(HID_FAMILY_PS5, 0);      // sin fallo: igual que siempre
    Run(5000);
    CHECK(g_try == 1);
    Open(HID_FAMILY_PS5, 1000000); // enlace que nunca acepta: no insiste sin fin
    Run(60000);
    CHECK(g_try == 41 && g_sent == 0);
    return Finish("test_bt_handshake");
}
