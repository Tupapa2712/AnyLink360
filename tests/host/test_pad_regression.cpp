// SPDX-License-Identifier: GPL-3.0-or-later
// Sin archivos nuevos, los mandos dan lo mismo que en 40d4c0e: suma de todo lo que sale por
// el parser y por la ruta Bluetooth para cada VID:PID conocido. Si se cambia a proposito como
// se lee un mando, hay que poner aqui la suma nueva.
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

// Sumas obtenidas compilando este mismo archivo con las fuentes de 40d4c0e.
static const u32 kParser = 0x3F54A98Fu;
static const u32 kBluetooth = 0x699495ECu;
// Los informes simples 0x3F de los mandos de Switch antes se tiraban y ahora se leen (#38):
// sin ellos tiene que salir la suma de siempre, y con ellos esta.
static const u32 kBluetoothSimple = 0x74C752E5u;

static const u16 kIds[][2] = {
    {0x054C,0x0268}, {0x054C,0x05C4}, {0x054C,0x05C5}, {0x054C,0x09CC}, {0x054C,0x0BA0}, {0x054C,0x0CE6},
    {0x054C,0x0DF2}, {0x054C,0x0CDA}, {0x054C,0x0000}, {0x28DE,0x1102}, {0x28DE,0x1142}, {0x057E,0x2009},
    {0x057E,0x2006}, {0x057E,0x2007}, {0x057E,0x0337}, {0x057E,0x0330}, {0x057E,0x0306}, {0x057E,0x0000},
    {0x045E,0x028E}, {0x045E,0x02AA}, {0x045E,0x02B8}, {0x045E,0x0202}, {0x045E,0x0285}, {0x045E,0x0287},
    {0x045E,0x0289}, {0x045E,0x02D1}, {0x045E,0x02DD}, {0x045E,0x02E3}, {0x045E,0x02EA}, {0x045E,0x0B00},
    {0x045E,0x0B05}, {0x045E,0x0B0A}, {0x045E,0x0B12}, {0x045E,0x0B13}, {0x045E,0x0B20}, {0x045E,0x0B21},
    {0x045E,0x0B22}, {0x045E,0x0000}, {0x0810,0x0001}, {0x0925,0x8866}, {0x0925,0x8888}, {0x0E8F,0x0003},
    {0x2563,0x0575}, {0x2563,0x0404}, {0x2DC8,0x0000}, {0x3537,0x100B}, {0x3537,0x0000}, {0x1949,0x0000},
    {0x0F0D,0x0000}, {0x20D6,0x0000}, {0x0E6F,0x0000}, {0x0738,0x0000}, {0x2563,0x0000}, {0x046D,0x0000},
    {0x12BA,0x0000}, {0x2E8A,0x0000}, {0x0C12,0x0000}, {0x04B4,0x2412}, {0x37D7,0x0000}, {0xD7D7,0x0041},
    {0x20BC,0x0000}, {0x11C1,0x0000}, {0x2F24,0x0000},
    {0x1234,0x5678}, {0x0079,0x0006}, {0x0810,0x0001}, {0x2563,0x0404}, {0x0000,0x0000}, {0x0F0D,0x0092}
};
// Cuatro ejes, cruceta y 13 botones; 14 botones con cruceta delante; seis ejes y 16 botones.
static const u8 kD1[] = {
    0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,
    0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,0x75,0x08,0x95,0x04,0x81,0x02,0xC0 };
static const u8 kD2[] = {
    0x05,0x01,0x09,0x04,0xA1,0x01,0x85,0x01,0x15,0x00,0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x25,0x01,0x75,0x01,0x95,0x10,
    0x05,0x09,0x19,0x01,0x29,0x10,0x81,0x02,0x05,0x01,0x16,0x01,0x80,0x26,0xFF,0x7F,0x75,0x10,0x95,0x06,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x33,
    0x09,0x34,0x09,0x35,0x81,0x02,0xC0 };
static const u8* const kDesc[2] = { kD1, kD2 };
static const u16 kDescLen[2] = { sizeof(kD1), sizeof(kD2) };

static u32 g_crc;
static void Add(u32 v) {
    for (int b = 0; b < 4; ++b) {
        g_crc ^= (v >> (8 * b)) & 0xFFu;
        for (int k = 0; k < 8; ++k) g_crc = (g_crc >> 1) ^ (0xEDB88320u & (0u - (g_crc & 1u)));
    }
}
static void AddPad(bool ok, const HidPadState& s) {
    Add(ok ? 1u : 0u);
    if (!ok) return;
    Add(s.buttons); Add(s.rawButtons); Add((s.leftTrigger << 8) | s.rightTrigger);
    Add((static_cast<u16>(s.leftX) << 16) | static_cast<u16>(s.leftY));
    Add((static_cast<u16>(s.rightX) << 16) | static_cast<u16>(s.rightY));
    Add((s.hat << 16) | (s.battery << 8) | s.valid);
}
static u32 g_seed;
static u32 Rnd() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }
static u16 Report(u8* r) {
    static const u8 kFirst[14] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x07, 0x11, 0x20, 0x21, 0x30, 0x31, 0x32, 0x35, 0x3F };
    static const u8 kLen[12] = { 3, 7, 8, 9, 10, 12, 15, 21, 22, 37, 49, 64 };
    const u16 n = kLen[Rnd() % 12u];
    const u32 kind = Rnd() % 4u;
    for (int i = 0; i < 64; ++i) r[i] = static_cast<u8>(kind == 0u ? 0x80u : kind == 1u ? 0u : Rnd());
    r[0] = kFirst[Rnd() % 14u];
    r[1 + Rnd() % 12u] ^= static_cast<u8>(1u << (Rnd() & 7u));
    return n;
}
static void Info(HidDeviceInfo& info, u32 id, int d) {
    memset(&info, 0, sizeof(info));
    if (d < 2) CHECK(Hid_ParseReportDescriptor(kDesc[d], kDescLen[d], info));
    else info.kind = HID_KIND_GAMEPAD;
    info.vid = kIds[id][0]; info.pid = kIds[id][1];
    HidProfile p;
    if (Hid_LookupProfile(info.vid, info.pid, p)) {
        info.family = p.family; info.protocol = p.protocol; info.brand = p.brand; info.model = p.model;
    }
}

static u32 BluetoothSum(bool simple) {
    const u32 n = sizeof(kIds) / sizeof(kIds[0]);
    u8 r[72];
    g_crc = 0xFFFFFFFFu; g_seed = 2u;
    for (u32 id = 0; id < n; ++id) for (int d = 0; d < 3; ++d) {
        BtHid_Reset();
        BtHidSlot& s = g_slots[0];
        s.active = 1; s.stage = BTHID_STAGE_READY; s.ready = 1;
        Info(s.info, id, d);
        for (int k = 0; k < 400; ++k) {
            const u16 len = Report(r + 1);
            r[0] = 0xA1u;
            // Las respuestas de estado y de lectura no son del mando: ya no se leen como si lo fueran.
            if (s.info.family == HID_FAMILY_WII_REMOTE && r[1] >= 0x20u && r[1] <= 0x22u) r[1] = 0x35u;
            if (simple || s.info.family != HID_FAMILY_SWITCH_PRO || r[1] != 0x3Fu)
                HandleHidIntrData(0, s, r, static_cast<u16>(len + 1u));
            // La bateria del Wii Remote sale ahora de su informe de estado; antes no se sabia.
            if (s.info.family == HID_FAMILY_WII_REMOTE) s.pad.battery = 0xFFu;
            AddPad(s.pad.valid != 0u, s.pad);
        }
    }
    return g_crc;
}

int main() {
    const u32 n = sizeof(kIds) / sizeof(kIds[0]);
    u8 r[72];
    HidDeviceInfo info;
    g_crc = 0xFFFFFFFFu; g_seed = 1u;
    for (u32 id = 0; id < n; ++id) for (int d = 0; d < 3; ++d) {
        Info(info, id, d);
        for (int k = 0; k < 400; ++k) {
            const u16 len = Report(r);
            HidPadState s; memset(&s, 0, sizeof(s));
            AddPad(Hid_DecodeGamepad(info, r, len, s), s);
        }
    }
    const u32 a = g_crc;
    const u32 b = BluetoothSum(false), c = BluetoothSum(true);
    printf("parser 0x%08Xu bluetooth 0x%08Xu con 0x3F 0x%08Xu\n", a, b, c);
    CHECK(a == kParser);
    CHECK(b == kBluetooth);
    CHECK(c == kBluetoothSimple);
    return Finish("test_pad_regression");
}
