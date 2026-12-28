// SPDX-License-Identifier: GPL-3.0-or-later
// Modos Xbox y Emulador, perfiles en los tres mapas, ajustes en disco y API nativa.
#include <windows.h>
#include "x12a_test.h"
#include "src/pad_modes.h"
#include "src/anylink_emu_api.h"
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, START = 0x10, BACK = 0x20, L3 = 0x40, R3 = 0x80, LB = 0x100, RB = 0x200,
       GUIDE = 0x400, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000, LT = 0x10000, RT = 0x20000 };
static const u32 kHarissa = 0x43584231u;
static const char* const kDir = "build\\host_msvc\\test_pad_modes_dir";

static WiiMotion g_m;
static HidPadState Wii(u32 buttons, u8 ext, u8 kind) {
    NativePad n; memset(&n, 0, sizeof(n));
    n.kind = kind; n.ext = ext; n.buttons = buttons; n.battery = 50; n.accelMg[2] = 1000; n.flags = NATIVE_HAS_ACCEL;
    HidPadState st; memset(&st, 0, sizeof(st));
    st.buttons = 0x5555; st.leftX = 123; st.rawButtons = 77; st.battery = 50; st.valid = 1; st.hat = 0xFF; // lo que diera el parser
    PadModes_ApplyWii(n, g_m, 1000, st);
    return st;
}
static u32 Mask(const HidPadState& s) {
    return s.buttons | (s.leftTrigger >= 250 ? LT : 0u) | (s.rightTrigger >= 250 ? RT : 0u);
}
struct Want { int nb; u32 out; };
static void Table(const Want* w, u8 ext, u8 kind) {
    for (; w->nb >= 0; ++w) {
        const u32 got = Mask(Wii(NB_BIT(w->nb), ext, kind));
        CHECK(got == w->out);
        if (got != w->out) printf("  ext %d boton %d: %X, se esperaba %X\n", ext, w->nb, got, w->out);
    }
}

static void TestMaps() {
    static const Want kV[] = { { NB_WM_A, A }, { NB_WM_B, RT }, { NB_WM_1, X }, { NB_WM_2, Y }, { NB_WM_MINUS, L3 },
        { NB_WM_PLUS, START }, { NB_WM_HOME, R3 }, { NB_C, LB }, { NB_Z, LT }, { NB_WM_UP, UP }, { NB_WM_DOWN, DOWN },
        { NB_WM_LEFT, LEFT }, { NB_WM_RIGHT, RIGHT }, { -1, 0 } };
    static const Want kH[] = { { NB_WM_2, A }, { NB_WM_1, X }, { NB_WM_A, Y }, { NB_WM_B, LB }, { NB_WM_MINUS, LT },
        { NB_WM_PLUS, START }, { NB_WM_HOME, R3 }, { NB_WM_RIGHT, UP }, { NB_WM_LEFT, DOWN }, { NB_WM_UP, LEFT },
        { NB_WM_DOWN, RIGHT }, { -1, 0 } };
    static const Want kC[] = { { NB_A, B }, { NB_B, A }, { NB_X, Y }, { NB_Y, X }, { NB_L, LT }, { NB_R, RT }, { NB_ZL, LB },
        { NB_ZR, RB }, { NB_PLUS, START }, { NB_MINUS, L3 }, { NB_HOME, R3 }, { NB_UP, UP }, { NB_RIGHT, RIGHT }, { -1, 0 } };
    PadModes_Init(NULL);
    PadModes_SetTitle(kHarissa);
    CHECK(PadModes_ActiveProfile() == 1u && strcmp(PadModes_ProfileName(1u), "HarissaCube") == 0);
    Table(kV, WII_EXT_NUNCHUK, NATIVE_WII);
    Table(kH, WII_EXT_NONE, NATIVE_WII);        // sin extension, tumbado
    Table(kC, WII_EXT_CLASSIC, NATIVE_WII);
    Table(kC, WII_EXT_CLASSIC_PRO, NATIVE_WII);
    Table(kC, WII_EXT_WIIU_PRO, NATIVE_WIIU_PRO);
    PadModes_SetOption(PADOPT_ORIENTATION, PADORI_VERTICAL);
    Table(kV, WII_EXT_NONE, NATIVE_WII);
    PadModes_SetOption(PADOPT_ORIENTATION, PADORI_AUTO);
    // Los botones que faltan salen por combinacion y no dejan pasar los suyos.
    CHECK(Mask(Wii(NB_BIT(NB_WM_MINUS) | NB_BIT(NB_WM_PLUS), WII_EXT_NONE, NATIVE_WII)) == BACK);
    CHECK(Mask(Wii(NB_BIT(NB_MINUS) | NB_BIT(NB_PLUS), WII_EXT_CLASSIC, NATIVE_WII)) == BACK);
    CHECK(Mask(Wii(NB_BIT(NB_WM_HOME) | NB_BIT(NB_WM_PLUS), WII_EXT_NONE, NATIVE_WII)) == GUIDE);
    CHECK(Mask(Wii(NB_BIT(NB_WM_MINUS) | NB_BIT(NB_WM_PLUS) | NB_BIT(NB_WM_2), WII_EXT_NONE, NATIVE_WII)) == (BACK | A));

    NativePad n; memset(&n, 0, sizeof(n)); n.kind = NATIVE_GAMECUBE;
    static const Want kG[] = { { NB_A, A }, { NB_B, B }, { NB_X, X }, { NB_Y, Y }, { NB_Z, RB }, { NB_PLUS, START },
        { NB_L, LT }, { NB_R, RT }, { NB_UP, UP }, { NB_LEFT, LEFT }, { -1, 0 } };
    for (const Want* w = kG; w->nb >= 0; ++w) {
        HidPadState st; memset(&st, 0, sizeof(st));
        n.buttons = NB_BIT(w->nb);
        CHECK(PadModes_ApplyGc(n, st) && Mask(st) == w->out);
    }
    HidPadState st; memset(&st, 0, sizeof(st));
    n.buttons = NB_BIT(NB_Z) | NB_BIT(NB_PLUS); n.lt = 255; n.lx = 16384;
    CHECK(PadModes_ApplyGc(n, st) && st.buttons == BACK && st.leftTrigger == 230);
    // El emulador resta 5000 de zona muerta: a medio recorrido le llega medio recorrido.
    const int seen = (st.leftX - 5000) * 127 / 27767;
    CHECK(seen >= 62 && seen <= 65);
}

static void TestModes() {
    PadModes_Init(NULL);
    PadModes_SetTitle(0x4D5307E6u);
    CHECK(PadModes_ActiveProfile() == 0u);
    HidPadState s = Wii(NB_BIT(NB_WM_A), WII_EXT_NONE, NATIVE_WII);
    CHECK(s.buttons == 0x5555 && s.leftX == 123 && s.rawButtons == 77);     // juego normal, de pie: intacto
    s = Wii(NB_BIT(NB_C), WII_EXT_NUNCHUK, NATIVE_WII);
    CHECK(s.buttons == 0x5555 && s.leftX == 123);
    s = Wii(NB_BIT(NB_B), WII_EXT_PENDING, NATIVE_WII);
    CHECK(s.buttons == 0x5555);
    s = Wii(NB_BIT(NB_B) | NB_BIT(NB_ZL) | NB_BIT(NB_UP), WII_EXT_WIIU_PRO, NATIVE_WIIU_PRO);
    CHECK(Mask(s) == (A | LT | UP) && s.hat == 0);
    NativePad g; memset(&g, 0, sizeof(g)); g.kind = NATIVE_GAMECUBE;
    CHECK(!PadModes_ApplyGc(g, s));
    // Horizontal en un juego normal.
    PadModes_SetOption(PADOPT_ORIENTATION, PADORI_HORIZONTAL);
    s = Wii(NB_BIT(NB_WM_2) | NB_BIT(NB_WM_UP), WII_EXT_NONE, NATIVE_WII);
    CHECK(s.buttons == (A | LEFT) && s.leftX == -30000 && s.leftY == 0);
    s = Wii(NB_BIT(NB_WM_2), WII_EXT_NUNCHUK, NATIVE_WII);
    CHECK(s.buttons == 0x5555);     // con Nunchuk no se tumba
    PadModes_SetOption(PADOPT_ORIENTATION, PADORI_AUTO);
    // Forzar y apagar por titulo.
    CHECK(PadModes_SetTitleMode(0x4D5307E6u, PADMODE_EMULATOR) && PadModes_ActiveProfile() == 1u);
    CHECK(PadModes_SetTitleMode(0x4D5307E6u, PADMODE_AUTO) && PadModes_ActiveProfile() == 0u);
    PadModes_SetTitle(kHarissa);
    CHECK(PadModes_ActiveProfile() == 1u);
    CHECK(PadModes_SetTitleMode(kHarissa, PADMODE_XBOX) && PadModes_ActiveProfile() == 0u);
    CHECK(PadModes_SetTitleMode(kHarissa, PADMODE_AUTO) && PadModes_ActiveProfile() == 1u);
    CHECK(PadModes_SetOption(PADOPT_MODE, PADMODE_XBOX) && PadModes_ActiveProfile() == 0u);
    CHECK(!PadModes_SetOption(PADOPT_MODE, 3) && !PadModes_SetOption(PADOPT_SHAKE, 12) && !PadModes_SetOption(PADOPT_SHAKE_LEVEL, 0) && !PadModes_SetOption(-1, 0) &&
          !PadModes_SetOption(PADOPT_COUNT, 0) && !PadModes_SetTitleMode(0, 1) && !PadModes_SetTitleMode(1, 9));
    PadModes_Init(NULL);
    // Agitar: apagado por defecto en juegos y encendido en el emulador.
    NativePad n; memset(&n, 0, sizeof(n)); n.kind = NATIVE_WII; n.ext = WII_EXT_NONE; n.flags = NATIVE_HAS_ACCEL; n.accelMg[0] = 3000;
    HidPadState st; memset(&st, 0, sizeof(st)); memset(&g_m, 0, sizeof(g_m));
    PadModes_SetTitle(1); PadModes_ApplyWii(n, g_m, 10, st); CHECK(st.buttons == 0);
    PadModes_SetOption(PADOPT_SHAKE, 1 + 13); PadModes_ApplyWii(n, g_m, 20, st); CHECK(st.buttons == B);
    PadModes_SetTitle(kHarissa); memset(&st, 0, sizeof(st)); memset(&g_m, 0, sizeof(g_m));
    PadModes_ApplyWii(n, g_m, 30, st); CHECK(st.buttons == RB);
    PadModes_SetOption(PADOPT_EMU_SHAKE, 0); memset(&st, 0, sizeof(st)); memset(&g_m, 0, sizeof(g_m));
    PadModes_ApplyWii(n, g_m, 40, st); CHECK(st.buttons == 0);
}

static void PutFile(const char* name, const char* text) {
    char p[200]; sprintf(p, "%s\\%s", kDir, name);
    FILE* f = fopen(p, "wb"); if (f) { fputs(text, f); fclose(f); }
}
static void Wipe() {
    static const char* const k[3] = { "pad_modes.ini", "pad_modes.tmp", "pad_modes.bak" };
    for (int i = 0; i < 3; ++i) { char p[200]; sprintf(p, "%s\\%s", kDir, k[i]); remove(p); }
}
static void TestFile() {
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL); Wipe();
    PadModes_Init(kDir);
    CHECK(PadModes_GetOption(PADOPT_KNOWN_BASE) == 1 && PadModes_GetOption(PADOPT_SHAKE) == 0 && !PadModes_ConsumeDirty());
    PadModes_SetOption(PADOPT_SHAKE, 5); PadModes_SetTitleMode(kHarissa, PADMODE_XBOX);
    CHECK(PadModes_ConsumeDirty() && !PadModes_ConsumeDirty() && PadModes_Save());
    PadModes_SetOption(PADOPT_TILT, 1); CHECK(PadModes_Save());     // segundo guardado: hay .bak
    PadModes_Init(kDir);
    CHECK(PadModes_GetOption(PADOPT_SHAKE) == 5 && PadModes_GetOption(PADOPT_TILT) == 1 && PadModes_GetTitleMode(kHarissa) == PADMODE_XBOX);
    { char p[200]; sprintf(p, "%s\\pad_modes.ini", kDir); remove(p); }     // corte entre los dos cambios de nombre
    PadModes_Init(kDir);
    CHECK(PadModes_GetOption(PADOPT_SHAKE) == 5 && PadModes_GetTitleMode(kHarissa) == PADMODE_XBOX);
    PutFile("pad_modes.ini", "mode=9\nshake=abc\nshake_level=-4\ntilt=2\nnueva_clave=3\ntitle.ZZZ=1\ntitle.=\n=\n\x01\xFF\xFE\ntitle.00000005=7\n");
    PadModes_Init(kDir);
    CHECK(PadModes_GetOption(PADOPT_MODE) == 0 && PadModes_GetOption(PADOPT_SHAKE_LEVEL) == 2 && PadModes_GetOption(PADOPT_TILT) == 2);
    CHECK(PadModes_GetTitleMode(5) == 0);
    for (u32 i = 0; i < PADMODES_MAX_TITLES; ++i) CHECK(PadModes_SetTitleMode(100 + i, 1));
    CHECK(!PadModes_SetTitleMode(999, 1) && PadModes_SetTitleMode(100, 2) && PadModes_SetTitleMode(101, 0) && PadModes_SetTitleMode(999, 1));
    Wipe(); RemoveDirectoryA(kDir); PadModes_Init(NULL);
}

// ---- API nativa ----
static volatile LONG g_stop = 0;
static DWORD WINAPI Writer(LPVOID) {
    NativePad n; memset(&n, 0, sizeof(n)); n.kind = NATIVE_WII;
    u32 v = 0;
    while (!g_stop) {
        ++v;
        n.buttons = v; n.lx = static_cast<short>(v); n.rx = static_cast<short>(v); n.accelRaw[0] = static_cast<u16>(v);
        n.extAccelMg[2] = static_cast<short>(v);
        PadModes_Publish(2, 3, n);
    }
    return 0;
}
static void TestApi() {
    u8 players[2][8]; memset(players, 0xFF, sizeof(players));
    CHECK(sizeof(AnyLinkEmuPad) == 76 && sizeof(AnyLinkEmuPads) == 320);
    u8 raw[512]; memset(raw, 0xCC, sizeof(raw));
    AnyLinkEmuPads* o = reinterpret_cast<AnyLinkEmuPads*>(raw);
    CHECK(PadModes_FillApi(NULL, sizeof(*o), players) == 0);
    o->structSize = sizeof(*o); o->version = 1;
    CHECK(PadModes_FillApi(o, 0, players) == 0 && PadModes_FillApi(o, sizeof(*o) - 1, players) == 0 &&
          PadModes_FillApi(o, 0xFFFFFFFFu, players) == 0);
    o->structSize = 12; CHECK(PadModes_FillApi(o, sizeof(*o), players) == 0);
    o->structSize = sizeof(*o); o->version = 0; CHECK(PadModes_FillApi(o, sizeof(*o), players) == 0);
    CHECK(o->magic == 0xCCCCCCCCu);         // rechazado: sin tocar
    o->version = 9;                         // un cliente futuro recibe la 1
    players[0][5] = 2; players[1][0] = 0; players[1][1] = 200;
    NativePad n; memset(&n, 0, sizeof(n)); n.kind = NATIVE_GAMECUBE; n.buttons = NB_BIT(NB_Z); n.battery = 255; n.lt = 9;
    PadModes_Publish(1, 5, n);
    n.kind = NATIVE_WII; n.ext = WII_EXT_NUNCHUK; n.accelMg[1] = -500; n.battery = 40; PadModes_Publish(2, 0, n); PadModes_Publish(2, 1, n);
    CHECK(PadModes_FillApi(o, sizeof(raw), players) == 1);
    CHECK(o->magic == ANYLINK_EMU_MAGIC && o->version == 1 && o->structSize == sizeof(*o) && raw[sizeof(*o)] == 0xCC);
    CHECK(o->pad[0].kind == ANYLINK_EMU_WII && o->pad[0].ext == ANYLINK_EMU_EXT_NUNCHUK && o->pad[0].accelMg[1] == -500 && o->pad[0].battery == 40);
    CHECK(o->pad[2].kind == ANYLINK_EMU_GAMECUBE && o->pad[2].buttons == ANYLINK_EMU_Z && o->pad[2].lt == 9);
    CHECK(o->pad[1].kind == 0 && o->pad[3].kind == 0);
    PadModes_Clear(1, 5);
    CHECK(PadModes_FillApi(o, sizeof(*o), players) == 1 && o->pad[2].kind == 0);
    PadModes_Publish(3, 0, n); PadModes_Publish(0, 0, n); PadModes_Publish(1, 8, n);   // fuera de rango: nada
    // Lector y escritor a la vez: nunca una mezcla de dos lecturas.
    HANDLE h = CreateThread(NULL, 0, Writer, NULL, 0, NULL);
    int got = 0;
    for (int i = 0; i < 400000; ++i) {
        NativePad r;
        if (!PadModes_ReadNative(2, 3, r)) continue;
        ++got;
        const u16 v = static_cast<u16>(r.buttons);
        CHECK(static_cast<u16>(r.lx) == v && static_cast<u16>(r.rx) == v && r.accelRaw[0] == v && static_cast<u16>(r.extAccelMg[2]) == v);
    }
    g_stop = 1; WaitForSingleObject(h, INFINITE); CloseHandle(h);
    CHECK(got > 1000);
}

int main() {
    TestMaps();
    TestModes();
    TestFile();
    TestApi();
    return Finish("test_pad_modes");
}
