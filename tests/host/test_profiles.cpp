// SPDX-License-Identifier: GPL-3.0-or-later
// Perfiles por juego: herencia, prioridad, archivos danados, cambio de titulo con cosas
// pulsadas, y que sin archivos la salida sea la misma de antes byte a byte.
#include <windows.h>
#include <string>
#include "src/title_gate.h"
#include "x12a_test.h"
#include "src/title_profile.h"
#include "src/hid_device_class_policy.h"
#include "src/pad_modes.h"
#include "src/periph.h"
#include "src/remap.h"
#include "src/xinput_virtual.h"

static std::string g_log;
static int g_errors = 0;
static void Log(const char* fmt, va_list a) { char b[512]; _vsnprintf(b, 511, fmt, a); b[511] = 0; if (strstr(b, "[PROFILE]")) { g_log += b; g_log += "\n"; } }
void LogInfo(const char* fmt, ...) { va_list a; va_start(a, fmt); Log(fmt, a); va_end(a); }
void LogError(const char* fmt, ...) { ++g_errors; va_list a; va_start(a, fmt); Log(fmt, a); va_end(a); }

enum { UP = 1, BACK = 0x20, LB = 0x100, RB = 0x200, GUIDE = 0x400, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
static const u32 GAME = 0x4D5307E6u, OTHER = 0x415607D1u, DASH = 0xFFFE07D1u;
static const char* const kDir = "build\\host_msvc\\test_profiles_dir";
static u32 g_seed = 5u;
static u32 Rnd() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

static const u8 kDesc[] = {
    0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,
    0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,0x75,0x08,0x95,0x04,0x81,0x02,0xC0 };
static HidDeviceInfo GoldenInfo(u16 vid, u16 pid) {
    HidDeviceInfo info; memset(&info, 0, sizeof(info));
    CHECK(Hid_ParseReportDescriptor(kDesc, sizeof(kDesc), info));
    info.vid = vid; info.pid = pid;
    return info;
}
#include "profile_golden.h"

static void PathOf(char* p, const char* n) { sprintf(p, "%s\\%s", kDir, n); }
static void Put(const char* n, const void* d, size_t len) { char p[300]; PathOf(p, n); FILE* f = fopen(p, "wb"); if (f) { fwrite(d, 1, len, f); fclose(f); } else CHECK(false); }
static void PutText(const char* n, const char* t) { Put(n, t, strlen(t)); }
static bool Have(const char* n) { char p[300]; PathOf(p, n); FILE* f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static std::string Get(const char* n) { char p[300], b[4096]; PathOf(p, n); FILE* f = fopen(p, "rb"); if (!f) return ""; size_t k = fread(b, 1, sizeof(b), f); fclose(f); return std::string(b, k); }
static void Wipe(const char* sub) {
    char p[300]; sprintf(p, "%s%s\\*", kDir, sub);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { sprintf(p, "%s%s\\%s", kDir, sub, fd.cFileName); remove(p); } } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static void Fresh() {
    char p[300];
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL);
    PathOf(p, "mappings"); CreateDirectoryA(p, NULL); PathOf(p, "profiles"); CreateDirectoryA(p, NULL);
    Wipe("\\mappings"); Wipe("\\profiles"); Wipe("");
    Remap_Reset(); PadModes_Init(kDir); PadModes_SetTitle(0); Periph_Init(kDir); Periph_SetTitle(0);
    PadMap_Init(kDir); Kbm_Init(kDir);
    TitleProfile_Shutdown(); TitleProfile_Init(kDir);
    g_log.clear(); g_errors = 0;
}
// Lo que hace el hilo principal al cambiar de titulo.
static bool Go(u32 title, bool on = true) {
    char n[24];
    Kbm_OnTitleChanged(title); Periph_SetTitle(title); PadModes_SetTitle(title);
    PadMap_Tick(n);
    if (!TitleProfile_Tick(PadModes_GetTitle(), on)) return false;
    Kbm_SetTitleOverlay(TitleProfile_Current());
    return true;
}
static HidPadState Raw(const HidDeviceInfo& info, u32 buttons, u8 lx = 128, u8 ly = 128, u8 z = 128, u8 rz = 128, u8 r[7] = NULL) {
    u8 own[7]; if (!r) r = own;
    const u8 v[7] = { static_cast<u8>(buttons), static_cast<u8>(buttons >> 8), 8, lx, ly, z, rz }; memcpy(r, v, 7);
    HidPadState st; memset(&st, 0, sizeof(st));
    CHECK(Hid_DecodeGamepad(info, r, 7, st));
    return st;
}
static HidPadState Run(u32 slot, const HidDeviceInfo& info, u32 buttons, u8 lx = 128, u8 ly = 128, u8 z = 128, u8 rz = 128) {
    u8 r[7]; HidPadState st = Raw(info, buttons, lx, ly, z, rz, r);
    TitleProfile_Chain(TPROF_USB, slot, 0u, info, r, 7, st);
    return st;
}
static void Settle(u32 slot, const HidDeviceInfo& info) { Run(slot, info, 0); Sleep(TPROF_RELEASE_MS + 20u); Run(slot, info, 0); }
static bool Parse(const char* t, TitleProfile& p) { return TitleProfile_Parse(t, static_cast<u32>(strlen(t)), p); }
static HidPadState Pad(u16 b, u8 lt = 0, u8 rt = 0) { HidPadState s; memset(&s, 0, sizeof(s)); s.valid = 1; s.buttons = b; s.leftTrigger = lt; s.rightTrigger = rt; return s; }

static void TestParser() {
    static TitleProfile p;
    CHECK(Parse("\xEF\xBB\xBFversion=1\r\nname = Halo 3 \r\n; nota\r\n[pads]\r\nbutton.a = b\r\nbutton.lb=none\r\nbutton.y=guide\r\ndeadzone.left = 15\r\n[type:guitar]\r\ncurve.left=2\r\n"
                "[045e:02FF]\r\nbutton.a=x\r\n[kbm]\r\nmouse_sensitivity_x=70\r\nmouse_curve=100\r\nkey_a=44\r\nkey2_b=5\r\nmouse_rt=2\r\nmh_sensitivity=300\r\n", p));
    CHECK(p.errors == 0 && p.count == 3 && strcmp(p.name, "Halo 3") == 0 && p.hasKbm && p.mouseCurve == 100);
    CHECK(p.sec[2].vid == 0x045E && p.sec[2].pid == 0x02FF && p.sec[1].cls == HID_CLASS_GUITAR);
    CHECK(p.kbm.mouseSensitivity == 70 && p.kbm.keyMap[KBM_A] == 44 && p.kbm.keyAltMap[KBM_B] == 5 && p.kbm.mouseMap[KBM_M_RT] == 2 && p.kbm.mhSensitivity == 300);
    CHECK(p.kbmMask.mouseSensitivityY == 0 && p.kbmMask.keyMap[KBM_A] == 0xFFFF && p.kbmMask.keyMap[KBM_B] == 0 && p.kbmMask.enabled == 0);
    // Herencia: todos los mandos, su tipo, ese modelo.
    PadTweaks t;
    TitleProfile_Resolve(p, 0x045E, 0x02FF, HID_CLASS_GAMEPAD, t);
    CHECK(t.map[KBM_A] == 1 + KBM_X && t.map[KBM_LB] == TPROF_NONE && t.map[KBM_Y] == 1 + KBM_GUIDE && t.set == 1u && t.val[TPV_DEAD_L] == 15);
    TitleProfile_Resolve(p, 0x1111, 0x2222, HID_CLASS_GUITAR, t);
    CHECK(t.map[KBM_A] == 1 + KBM_B && t.set == (1u << TPV_CURVE_L));      // [pads] no toca los sticks de una guitarra
    TitleProfile_Resolve(p, 0, 0, HID_CLASS_WHEEL, t);
    CHECK(t.map[KBM_A] == 1 + KBM_B && t.set == 0);
    // Lo que no vale se salta linea a linea.
    CHECK(Parse("name=x\n[pads]\nbutton.a=nada\nbutton.guide=a\nbutton.zz=a\ndeadzone.left=91\ntrigger.left.full=9\ncurve.left=\ncurve.left=-1\ncurve.left=99999\nturbo.a=1\nsuelto\nbutton.b=x\n[raro]\nbutton.x=y\n[type:nave]\n[12:34]\n", p));
    CHECK(p.errors == 14 && p.count == 1 && p.sec[0].t.map[KBM_B] == 1 + KBM_X && p.sec[0].t.map[KBM_X] == 0 && p.sec[0].t.set == 0);
    CHECK(Parse("[kbm]\nenabled=1\npreset=1\nmouse_curve=29\nmh_sensitivity=401\nmouse_l3=6\nkey_a=256\nmouse_up=1\n", p) && !p.hasKbm && p.errors == 7);
    // De una version posterior se usa lo que se entiende.
    CHECK(Parse("version=9\nname=x\nfuturo=1\n[pads]\nbutton.a=b\nnuevo.valor=3\n[mundo]\nq=1\n", p) && p.sec[0].t.map[KBM_A] == 1 + KBM_B && p.errors == 4);
    CHECK(!Parse("", p) && !Parse("\n\n; nada\n", p) && !Parse("\x7F" "ELF basura sin sentido\nmas = basura\n", p) && p.count == 0);
    CHECK(!TitleProfile_Parse("version=1\0[pads]\n", 17, p) && !TitleProfile_Parse(NULL, 0, p));
    std::string big = "[pads]\nbutton.a=b\n"; big.resize(TPROF_TEXT_MAX, '#');
    CHECK(TitleProfile_Parse(big.data(), TPROF_TEXT_MAX, p) && !TitleProfile_Parse((big + "#").data(), TPROF_TEXT_MAX + 1, p));
    std::string many;
    for (int i = 0; i < 20; ++i) { char s[60]; sprintf(s, "[1234:%04X]\nbutton.a=b\n", i); many += s; }
    CHECK(Parse(many.c_str(), p) && p.count == TPROF_SECTIONS && p.errors == 2 * (20 - TPROF_SECTIONS));
    CHECK(Parse("name=" "0123456789012345678901234567890123456\xC3\xB1\xC3\xB1\n", p) && strlen(p.name) == 39);
    CHECK(Parse("name=" "01234567890123456789012345678901234567\xC3\xB1\n", p) && strlen(p.name) == 38);
    for (int i = 0; i < 40000; ++i) {
        static const char* const kBits[] = { "[pads]", "\n", "=", "button.", "a", "b", "none", "[kbm]", "key_", "mouse_", "9", "[type:", "]", "deadzone.left", "\xFF", " ", "[", ":", "0000", "name", "curve.right", "2" };
        std::string s; const int n = static_cast<int>(Rnd() % 24u);
        for (int k = 0; k < n; ++k) s += kBits[Rnd() % 22u];
        char* exact = static_cast<char*>(malloc(s.size() + 1)); memcpy(exact, s.data(), s.size());
        TitleProfile_Parse(exact, static_cast<u32>(s.size()), p); free(exact);
        CHECK(p.count <= TPROF_SECTIONS && p.name[39] == 0);
    }
}

static void TestOutput() {
    static TitleProfile p; PadTweaks t;
    // Cadena e intercambio: cada boton mira lo que hizo el mando, no lo ya cambiado.
    CHECK(Parse("[pads]\nbutton.a=b\nbutton.b=a\nbutton.lt=rb\nbutton.x=rt\nbutton.rt=lt\nbutton.y=none\n", p));
    TitleProfile_Resolve(p, 1, 1, HID_CLASS_GAMEPAD, t);
    HidPadState s = Pad(A); TitleProfile_Output(t, 0, s); CHECK(s.buttons == B);
    s = Pad(A | B | Y | UP); TitleProfile_Output(t, 0, s); CHECK(s.buttons == (A | B | UP));
    s = Pad(X, 200, 90); TitleProfile_Output(t, 0, s); CHECK(s.buttons == RB && s.rightTrigger == 255 && s.leftTrigger == 90);
    s = Pad(0, 100, 0); TitleProfile_Output(t, 0, s); CHECK(s.buttons == 0 && s.leftTrigger == 0);
    CHECK(Parse("[pads]\ntrigger.left.start=20\ntrigger.left.full=60\ntrigger.right.full=50\n", p)); TitleProfile_Resolve(p, 1, 1, 0, t);
    s = Pad(0, 51, 64); TitleProfile_Output(t, 0, s); CHECK(s.leftTrigger == 0 && s.rightTrigger > 120 && s.rightTrigger < 135);
    s = Pad(0, 153, 127); TitleProfile_Output(t, 0, s); CHECK(s.leftTrigger == 255 && s.rightTrigger == 255);
    CHECK(Parse("[pads]\ntrigger.left.start=90\ntrigger.left.full=10\n", p)); TitleProfile_Resolve(p, 1, 1, 0, t);
    for (int v = 0, last = 0; v < 256; ++v) { s = Pad(0, static_cast<u8>(v)); TitleProfile_Output(t, 0, s); CHECK(s.leftTrigger >= last && (v < 230) == (s.leftTrigger == 0)); last = s.leftTrigger; }
    // La zona muerta escrita es la que hay: tras el margen fijo del mando virtual queda lo pedido.
    CHECK(Parse("[pads]\ndeadzone.left=0\n", p)); TitleProfile_Resolve(p, 1, 1, 0, t);
    for (int v = -32768; v <= 32767; v += 7) {
        s = Pad(0); s.leftX = static_cast<short>(v); s.rightX = static_cast<short>(v); TitleProfile_Output(t, 0, s);
        const int a = s.leftX, m = a < 0 ? -a : a, back = m > XV_STICK_DEADZONE ? (m - XV_STICK_DEADZONE) * 32767 / (32767 - XV_STICK_DEADZONE) : 0;
        CHECK(s.rightX == v && (v == 0 ? a == 0 : (a < 0) == (v < 0)) && abs(back - abs(v)) <= 2);
    }
    s = Pad(0); s.leftX = 100; TitleProfile_Output(t, HID_CLASS_WHEEL, s); CHECK(s.leftX == 100);
}

static void TestSame() {
    // El recorrido fijo: misma huella que el codigo anterior a los perfiles.
    Wipe("\\mappings"); Remap_Reset();
    GoldenRun("build\\host_msvc\\test_profiles_gold", [](u8 s, u32 sl, const HidDeviceInfo& in, const u8* r, HidPadState& st) {
        TitleProfile_Chain(static_cast<u8>(s - 1), sl, 0u, in, r, 7, st); });
    CHECK(g_gold == 0xAC52875Eu);
    // Sin archivo, o con uno que no cambia nada, el teclado y todo lo demas quedan igual.
    Fresh();
    CHECK(!Go(GAME) && !Go(DASH) && !Go(GAME, false) && g_log.empty());
    PutText("profiles\\415607D1.ini", "version=1\nname=Vacio\n");
    CHECK(Go(OTHER) && strstr(g_log.c_str(), "415607D1: perfil \"Vacio\"") && TitleProfile_Current());
    const HidDeviceInfo info = GoldenInfo(0x1234, 0x5678);
    for (int i = 0; i < 3000; ++i) {
        u8 r[7]; for (int k = 0; k < 7; ++k) r[k] = static_cast<u8>(Rnd()); r[2] %= 9;
        HidPadState a; memset(&a, 0, sizeof(a)); if (!Hid_DecodeGamepad(info, r, 7, a)) continue;
        HidPadState b = a;
        PadMap_Apply(1, 0, 0u, info, r, 7, a); Periph_Apply(1, 0, info, r, 7, a); Remap_Apply(a);
        TitleProfile_Chain(TPROF_USB, 1, 0u, info, r, 7, b);
        HidPadState c = b; TitleProfile_Fresh(c);
        CHECK(memcmp(&a, &b, sizeof(a)) == 0 && memcmp(&b, &c, sizeof(b)) == 0);
    }
    CHECK(Go(DASH) && TitleProfile_Current() == NULL);
}

static void TestSwitch() {
    Fresh();
    const HidDeviceInfo info = GoldenInfo(0x1234, 0x5678);
    // Que boton fisico es A en este mando.
    u32 btnA = 0, btnLb = 0;
    for (int i = 0; i < 13; ++i) { const u16 b = Raw(info, 1u << i).buttons; if (b == A) btnA = 1u << i; if (b == LB) btnLb = 1u << i; }
    CHECK(btnA && btnLb);
    PutText("profiles\\4D5307E6.ini", "version=1\nname=Halo 3\n[pads]\nbutton.a=b\ndeadzone.left=50\n");
    Go(DASH);
    HidPadState st = Run(0, info, btnA | btnLb, 255, 128);
    CHECK(st.buttons == (A | LB) && st.leftX > 32000 && st.epoch == 0);
    CHECK(Go(GAME) && strstr(g_log.c_str(), "[PROFILE] 4D5307E6: perfil \"Halo 3\" (mandos: 1"));
    // Lo publicado antes del cambio ya no vale aunque el mando no mande nada nuevo.
    TitleProfile_Fresh(st); CHECK(st.valid && st.buttons == 0 && st.leftX == 0 && st.epoch != 0);
    st = Run(0, info, btnA | btnLb, 255, 128); CHECK(st.buttons == 0 && st.leftX == 0);     // sigue pulsado: suelto
    st = Run(0, info, btnA, 255, 128); CHECK(st.buttons == 0);
    st = Run(0, info, btnA | btnLb, 255, 128); CHECK(st.buttons == LB);                      // LB se solto y se volvio a pulsar
    Sleep(TPROF_RELEASE_MS + 20u);
    st = Run(0, info, btnA, 255, 128); CHECK(st.buttons == 0 && st.leftX > 32000);           // A no se ha soltado aun
    Run(0, info, 0); st = Run(0, info, btnA); CHECK(st.buttons == B);
    st = Run(0, info, 0, 180); CHECK(st.leftX == 0);                                         // zona muerta del perfil
    HidPadState same = Run(0, info, btnA); TitleProfile_Fresh(same); CHECK(same.buttons == B);
    // Vuelta al menu con B pulsado: se suelta, y A vuelve a ser A.
    Run(0, info, btnA); g_log.clear(); CHECK(Go(DASH) && strstr(g_log.c_str(), "FFFE07D1: sin perfil; queda el global."));
    CHECK(Run(0, info, btnA).buttons == 0); Settle(0, info); CHECK(Run(0, info, btnA).buttons == A && Run(0, info, 0, 180).leftX > 10000);
    g_log.clear(); CHECK(!Go(OTHER) && g_log.empty());                                       // global a global: nada que decir
    // Gatillos: sueltos hasta que bajen, salvo en una guitarra, donde pueden ser un selector.
    HidPadState g = Pad(0, 255, 255); Go(GAME); TitleProfile_Direct(TPROF_AMPJACK, 0, 9, 9, HID_CLASS_GAMEPAD, g); CHECK(g.leftTrigger == 0);
    HidPadState gu = Pad(0, 255, 0); TitleProfile_Direct(TPROF_AMPJACK, 1, 9, 9, HID_CLASS_GUITAR, gu); CHECK(gu.leftTrigger == 0);
    Sleep(TPROF_RELEASE_MS + 20u);
    g = Pad(A, 255, 20); TitleProfile_Direct(TPROF_AMPJACK, 0, 9, 9, HID_CLASS_GAMEPAD, g); CHECK(g.leftTrigger == 0 && g.rightTrigger == 20 && g.buttons == B);
    gu = Pad(0, 255, 0); TitleProfile_Direct(TPROF_AMPJACK, 1, 9, 9, HID_CLASS_GUITAR, gu); CHECK(gu.leftTrigger == 255);
    g = Pad(0, 3, 0); TitleProfile_Direct(TPROF_AMPJACK, 0, 9, 9, HID_CLASS_GAMEPAD, g); g = Pad(0, 255, 0); TitleProfile_Direct(TPROF_AMPJACK, 0, 9, 9, HID_CLASS_GAMEPAD, g); CHECK(g.leftTrigger == 255);
    // Juego, menu, juego y otro juego sin un solo informe entre medias.
    PutText("profiles\\415607D1.ini", "[pads]\nbutton.a=x\n");
    for (int i = 0; i < 600; ++i) {
        const u32 to = i % 3 == 0 ? GAME : i % 3 == 1 ? DASH : OTHER;
        Go(to);
        if (i % 7 == 0) Go(i % 2 ? DASH : GAME), Go(to);
        CHECK((to == DASH) == (TitleProfile_Current() == NULL));
        Run(0, info, 0); CHECK(Run(0, info, btnA).buttons == (to == GAME ? B : to == DASH ? A : X));
    }
    // Apagado (profiles=0 o modo Cloud) y encendido sin salir del juego.
    Go(GAME); g_log.clear(); CHECK(Go(GAME, false) && strstr(g_log.c_str(), "perfiles apagados")); Run(0, info, 0); CHECK(Run(0, info, btnA).buttons == A);
    CHECK(!Go(GAME, false) && Go(GAME)); Run(0, info, 0); CHECK(Run(0, info, btnA).buttons == B);
    // Mandos distintos a la vez, y uno nuevo en el mismo hueco.
    PutText("profiles\\415607D1.ini", "[pads]\nbutton.a=x\n[4321:0009]\nbutton.a=y\n"); Go(OTHER);
    const HidDeviceInfo two = GoldenInfo(0x4321, 9); Run(0, info, 0); Run(1, two, 0);
    CHECK(Run(0, info, btnA).buttons == X && Run(1, two, btnA).buttons == Y); Run(0, two, 0); CHECK(Run(0, two, btnA).buttons == Y);
    TitleProfile_Chain(9, 0, 0, info, NULL, 0, st); TitleProfile_Direct(TPROF_AMPJACK, 99, 1, 1, 0, st);
}

static void TestPriority() {
    Fresh();
    const HidDeviceInfo info = GoldenInfo(0x1234, 0x5678);
    u32 btnA = 0; for (int i = 0; i < 13; ++i) if (Raw(info, 1u << i).buttons == A) btnA = 1u << i;
    int bit = 0; while (!((btnA >> bit) & 1u)) ++bit;
    char cfg[200]; sprintf(cfg, "deadzone.left = 5\n[title:4D5307E6]\ndeadzone.left = 70\ninvert.leftx = 1\nx = button %d\na = none\n", bit);
    PutText("mappings\\1234_5678.cfg", cfg);
    Run(0, info, 0); Go(GAME);
    CHECK(Run(0, info, btnA).buttons == X && Run(0, info, 0, 200).leftX == 0 && Run(0, info, 0, 255).leftX < -32000);   // .cfg del juego
    // El perfil va detras del .cfg: ve X, y sus valores de stick sustituyen a los del .cfg.
    PutText("profiles\\4D5307E6.ini", "[pads]\nbutton.x=y\ndeadzone.left=10\ninvert.leftx=0\n");
    Go(DASH); Go(GAME); Settle(0, info);
    CHECK(Run(0, info, btnA).buttons == Y && Run(0, info, 0, 200).leftX > 10000);
    // Solo lo que nombra: la zona del .cfg sigue si el perfil no la pone.
    PutText("profiles\\4D5307E6.ini", "[pads]\nbutton.x=y\n"); Go(DASH); Go(GAME); Settle(0, info);
    CHECK(Run(0, info, 0, 200).leftX == 0 && Run(0, info, 0, 255).leftX < -32000);
    // Y sobre el remapeo general.
    remove("build\\host_msvc\\test_profiles_dir\\mappings\\1234_5678.cfg"); PadMap_Init(kDir);
    Remap_SetSwapAB(true); PutText("profiles\\4D5307E6.ini", "[pads]\nbutton.b=lb\n"); Go(DASH); Go(GAME); Settle(0, info);
    CHECK(Run(0, info, btnA).buttons == LB); Go(DASH); Settle(0, info); CHECK(Run(0, info, btnA).buttons == B); Remap_Reset();
    // Lo mismo por BLE, que no pasa por volantes ni remapeo.
    Remap_SetSwapAB(true); Go(GAME); u8 r[7]; HidPadState st = Raw(info, 0, 128, 128, 128, 128, r); TitleProfile_Chain(TPROF_BLE, 0, 0, info, r, 7, st);
    st = Raw(info, btnA, 128, 128, 128, 128, r); TitleProfile_Chain(TPROF_BLE, 0, 0, info, r, 7, st); CHECK(st.buttons == A); Remap_Reset();
}

static void TestDamaged() {
    Fresh();
    static char big[TPROF_TEXT_MAX + 200]; memset(big, '#', sizeof(big)); memcpy(big, "[pads]\nbutton.a=b\n", 18);
    const struct { const char* d; size_t n; } kBad[] = { { "", 0 }, { "[pads]\nbutton.a=b\n\0\0\0\0", 22 }, { "\xFF\xFE[\0p\0", 6 }, { big, sizeof(big) }, { "Lorem ipsum\n", 12 } };
    const HidDeviceInfo info = GoldenInfo(0x1234, 0x5678);
    u32 btnA = 0; for (int i = 0; i < 13; ++i) if (Raw(info, 1u << i).buttons == A) btnA = 1u << i;
    PutText("profiles\\415607D1.ini", "[pads]\nbutton.a=x\n");
    for (int i = 0; i < 5; ++i) {
        Put("profiles\\4D5307E6.ini", kBad[i].d, kBad[i].n); g_errors = 0; g_log.clear();
        CHECK(!Go(GAME) && g_errors == 1 && strstr(g_log.c_str(), "perfil danado") && !TitleProfile_Current() && Run(0, info, btnA).buttons == A);
        CHECK(Go(OTHER) && Go(GAME) && !TitleProfile_Current()); Run(0, info, 0); CHECK(Run(0, info, btnA).buttons == A);     // desde un perfil bueno, al global
        CHECK(Go(DASH) == false);
    }
    // Corte entre quitar el viejo y poner el nuevo.
    char a[300], b[300]; PathOf(a, "profiles\\415607D1.ini"); PathOf(b, "profiles\\415607D1.ini.old"); CHECK(MoveFileA(a, b));
    CHECK(Go(OTHER) && TitleProfile_Current()); Go(DASH);
    // Sin unidad, y la unidad que aparece despues.
    TitleProfile_Shutdown(); CHECK(!Go(OTHER)); TitleProfile_Init(""); CHECK(!Go(OTHER)); TitleProfile_Init(kDir); CHECK(Go(OTHER) && TitleProfile_Current());
    // Fabrica
    PutText("profiles\\4D5307E6.ini", "[pads]\nbutton.a=b\n"); PutText("profiles\\notas.txt", "mio"); TitleProfile_Reset();
    CHECK(!Have("profiles\\4D5307E6.ini") && !Have("profiles\\415607D1.ini.old") && Have("profiles\\notas.txt") && Go(OTHER) && !TitleProfile_Current());
    TitleProfile_Shutdown(); CHECK(TitleProfile_Current() == NULL); HidPadState st = Pad(A); st.epoch = 3; TitleProfile_Fresh(st); CHECK(st.buttons == 0);
    TitleProfile_Init(kDir);
}

static void Key(u8 k) { HidKeyboardState kb; memset(&kb, 0, sizeof(kb)); kb.valid = 1; if (k) { kb.keys[0] = k; kb.keyCount = 1; } Kbm_UpdateKeyboard(kb); }
static void Mouse(int dx, u16 b) { HidMouseState m; memset(&m, 0, sizeof(m)); m.valid = 1; m.deltaX = static_cast<short>(dx); m.buttons = b; Kbm_UpdateMouse(m); }
static HidPadState KbmPad() { Kbm_Tick(100.0f); HidPadState p; CHECK(Kbm_GetPadState(p)); TitleProfile_Fresh(p); return p; }

static void TestKeyboard() {
    Fresh(); Kbm_SetEnabled(true); Go(DASH);
    PutText("profiles\\4D5307E6.ini", "[kbm]\nkey_a=5\nmouse_rt=2\nmouse_sensitivity_x=100\nmouse_curve=200\nmousehook=1\n[pads]\nbutton.a=y\n");
    Key(0x2C); Mouse(0, 1); HidPadState p = KbmPad(); CHECK(p.buttons == A && p.rightTrigger == 255);          // espacio y clic
    const std::string ini = Get("kbm.ini"), prof = Get("kbm_profiles.ini");
    Go(GAME); Kbm_GetPadState(p); TitleProfile_Fresh(p); CHECK(p.buttons == 0 && p.rightTrigger == 0);
    KbmConfig c; Kbm_GetEffectiveConfig(c); CHECK(c.keyMap[KBM_A] == 5 && c.mouseSensitivity == 100 && c.mouseSensitivityY == 50 && c.enabled && c.mousehook && c.keyMap[KBM_B] == 0xE0);
    int dx, dy; CHECK(Kbm_GetMouseHookDelta(dx, dy)); Kbm_SetCloudSession(true); CHECK(!Kbm_GetMouseHookDelta(dx, dy)); Kbm_SetCloudSession(false);
    Key(5); Mouse(0, 2); p = KbmPad(); CHECK(p.buttons == 0);                                                      // aun en reposo o recien visto
    Key(0); Mouse(0, 0); KbmPad(); Sleep(TPROF_RELEASE_MS + 20u); KbmPad();
    Key(5); Mouse(0, 2); p = KbmPad(); CHECK(p.buttons == A && p.rightTrigger == 255);                              // [pads] no toca al teclado
    Key(0x2C); Mouse(0, 1); p = KbmPad(); CHECK(p.buttons == 0 && p.rightTrigger == 0);
    Mouse(3, 0); Key(0); const int steep = KbmPad().rightX;
    // Lo guardado no se entera, ni siquiera si se cambia algo con el juego abierto.
    Kbm_GetConfig(c); CHECK(c.keyMap[KBM_A] == 0x2C && !c.mousehook && Get("kbm.ini") == ini && Get("kbm_profiles.ini") == prof);
    Kbm_SetSmoothing(35); CHECK(Get("kbm.ini") == ini);
    Go(DASH); Mouse(0, 0); KbmPad(); Sleep(TPROF_RELEASE_MS + 20u); KbmPad(); Mouse(6, 0); const int flat = KbmPad().rightX; CHECK(steep > 0 && flat > steep);
    Key(0x2C); CHECK(KbmPad().buttons == A);
    // Sobre un perfil antiguo de teclado del mismo juego: gana el nuevo, y lo demas se hereda.
    Go(GAME, false); CHECK(Kbm_SaveTitleProfile(GAME, "Viejo")); Kbm_SetKey(KBM_B, 0x10); Go(DASH); Go(GAME);
    Kbm_GetEffectiveConfig(c); CHECK(c.keyMap[KBM_A] == 5 && c.keyMap[KBM_B] == 0x10); Go(DASH); Kbm_GetEffectiveConfig(c); CHECK(c.keyMap[KBM_A] == 0x2C && c.keyMap[KBM_B] == 0xE0);
}

// Cambios sin parar con informes a la vez: cada salida es de un perfil entero.
static volatile LONG g_stop = 0; static LONG g_mixed = 0, g_seen = 0;
static HidDeviceInfo g_info;
static DWORD WINAPI Reports(LPVOID arg) {
    const u32 slot = static_cast<u32>(reinterpret_cast<size_t>(arg)); u32 n = 0;
    while (!g_stop) {
        HidPadState st = Pad((n & 1) ? static_cast<u16>(A | B | LB | RB) : 0u); ++n;
        TitleProfile_Direct(TPROF_AMPJACK, slot, static_cast<u16>(1 + (n >> 1) % 3), 1, 0, st);     // vid distinto: se resuelve de nuevo
        if (st.buttons != 0 && st.buttons != X && st.buttons != Y && st.buttons != (A | B | LB | RB)) InterlockedIncrement(&g_mixed);
        if (st.buttons == X || st.buttons == Y) InterlockedIncrement(&g_seen);
        TitleProfile_Fresh(st);
    }
    return 0;
}
static void TestThreads() {
    Fresh();
    PutText("profiles\\4D5307E6.ini", "[pads]\nbutton.a=x\nbutton.b=x\nbutton.lb=x\nbutton.rb=x\n");
    PutText("profiles\\415607D1.ini", "[pads]\nbutton.a=y\nbutton.b=y\nbutton.lb=y\nbutton.rb=y\n");
    Go(GAME); HANDLE h[3]; for (int i = 0; i < 3; ++i) h[i] = CreateThread(NULL, 0, Reports, reinterpret_cast<LPVOID>(static_cast<size_t>(i)), 0, NULL);
    const DWORD t0 = GetTickCount(); int n = 0;
    while (GetTickCount() - t0 < 1500u) { Go((n % 3) == 2 ? DASH : (n % 3) ? OTHER : GAME); if (++n % 50 == 0) Sleep(1); }
    g_stop = 1; WaitForMultipleObjects(3, h, TRUE, 5000); for (int i = 0; i < 3; ++i) CloseHandle(h[i]);
    CHECK(g_mixed == 0 && g_seen > 0 && n > 100);
}

// El editor ofrece primero el ultimo juego abierto.
static void TestSeen() {
    TitleGate_SetAppsDir(""); TitleGate_LoadSeen(); CHECK(TitleGate_SeenCount() == 0);
    for (unsigned i = 1; i <= 64; ++i) CHECK(TitleGate_MarkSeen(i));
    CHECK(!TitleGate_MarkSeen(10) && !TitleGate_MarkSeen(0) && TitleGate_SeenCount() == 64 && TitleGate_GetSeenAt(63) == 10u && TitleGate_GetSeenAt(9) == 11u && TitleGate_GetSeenAt(0) == 1u);
    CHECK(!TitleGate_MarkSeen(10) && TitleGate_SeenCount() == 64 && TitleGate_GetSeenAt(63) == 10u);
    CHECK(TitleGate_MarkSeen(99) && TitleGate_SeenCount() == 64 && TitleGate_GetSeenAt(0) == 2u && TitleGate_GetSeenAt(62) == 10u && TitleGate_GetSeenAt(63) == 99u && !TitleGate_IsSeen(1));
}
// "[pads]   ; comentario", como en el ejemplo de docs\\extra\\PERFILES.md, que se lee entero.
static void TestSectionComment() {
    FILE* f = fopen("docs\\extra\\PERFILES.md", "rb");
    CHECK(f != NULL);
    if (!f) return;
    std::string doc; char b[4096]; size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) != 0) doc.append(b, n);
    fclose(f);
    const size_t a = doc.find("```ini"), z = doc.find("```", a + 6u);
    CHECK(a != std::string::npos && z != std::string::npos);
    const size_t from = doc.find('\n', a) + 1u;
    const std::string sample = doc.substr(from, z - from);
    static TitleProfile p, q;
    CHECK(sample.find("[pads]  ") != std::string::npos && TitleProfile_Parse(sample.data(), static_cast<u32>(sample.size()), p));
    CHECK(p.errors == 0 && p.count == 3 && p.hasKbm);
    static const char* const kGood[] = { "[pads];x", "[pads] # x", "[pads]\t; [type:guitar]", "[type:guitar] ;x", "[045e:02ff]#x", "[kbm] ; x", "  [pads]  \r" };
    for (int i = 0; i < 7; ++i) {
        const std::string head = kGood[i];
        const std::string t = head + "\n" + (i == 5 ? "key_a=44\n" : "button.back=guide\n");
        std::string plain = head.substr(0, head.find(']') + 1u) + t.substr(head.size());
        CHECK(TitleProfile_Parse(t.data(), static_cast<u32>(t.size()), p) && p.errors == 0);
        CHECK(TitleProfile_Parse(plain.data(), static_cast<u32>(plain.size()), q) && memcmp(&p, &q, sizeof(p)) == 0);
    }
    static const char* const kBad[] = { "[pads] x", "[pads]x ; y", "[pads ; x", "[pads", "[]", "[pads]] ; x", "[otra] ; x" };
    for (int i = 0; i < 7; ++i) {
        const std::string t = std::string(kBad[i]) + "\nbutton.back=guide\n";
        CHECK(!TitleProfile_Parse(t.data(), static_cast<u32>(t.size()), p) && p.count == 0);
    }
}

int main() {
    TestSectionComment(); TestParser(); TestOutput(); Fresh(); TestSame(); TestSwitch(); TestPriority(); TestDamaged(); TestKeyboard(); TestThreads(); TestSeen();
    TitleProfile_Shutdown(); Kbm_SetTitleOverlay(NULL);
    char p[300]; Wipe("\\mappings"); Wipe("\\profiles"); Wipe("");
    PathOf(p, "mappings"); RemoveDirectoryA(p); PathOf(p, "profiles"); RemoveDirectoryA(p); RemoveDirectoryA(kDir);
    return Finish("test_profiles");
}
