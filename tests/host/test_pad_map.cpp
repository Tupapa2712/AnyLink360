// SPDX-License-Identifier: GPL-3.0-or-later
// Mapeo por mando: archivo del usuario, base conocida, prioridad y uso desde el Manager.
#include <windows.h>
#include "x12a_test.h"
#include "src/pad_map.h"
#include "src/pad_modes.h"
#include "src/remap.h"
#include "src/periph.h"
#include "src/periph_profile.h"
static int g_errors = 0;
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) { ++g_errors; }

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, START = 0x10, BACK = 0x20, L3 = 0x40, R3 = 0x80, LB = 0x100, RB = 0x200,
       GUIDE = 0x400, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
static const char* const kDir = "build\\host_msvc\\test_pad_map_dir";
static u32 g_seed = 3u;
static u32 Rnd() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

// 13 botones, cruceta y X, Y, Z, Rz de 8 bits.
static const u8 kDesc[] = {
    0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,
    0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,0x75,0x08,0x95,0x04,0x81,0x02,0xC0 };

static HidDeviceInfo Info(u16 vid, u16 pid) {
    HidDeviceInfo info; memset(&info, 0, sizeof(info));
    CHECK(Hid_ParseReportDescriptor(kDesc, sizeof(kDesc), info));
    info.vid = vid; info.pid = pid;
    return info;
}
static HidPadState Run(u8 source, u32 slot, u16 tag, const HidDeviceInfo& info, u32 buttons, u8 hat = 8, u8 lx = 128, u8 ly = 128, u8 z = 128, u8 rz = 128) {
    u8 r[7] = { static_cast<u8>(buttons), static_cast<u8>(buttons >> 8), hat, lx, ly, z, rz };
    HidPadState st; memset(&st, 0, sizeof(st));
    CHECK(Hid_DecodeGamepad(info, r, 7, st));
    PadMap_Apply(source, slot, tag, info, r, 7, st);
    return st;
}
static bool Tick() { char n[24]; return PadMap_Tick(n); }

static void PathOf(char* p, const char* name) { sprintf(p, "%s\\%s", kDir, name); }
static void Put(const char* name, const void* d, size_t n) {
    char p[260]; PathOf(p, name); FILE* f = fopen(p, "wb"); if (f) { fwrite(d, 1, n, f); fclose(f); } else CHECK(false);
}
static void PutText(const char* name, const char* t) { Put(name, t, strlen(t)); }
static bool Have(const char* name) { char p[260]; PathOf(p, name); FILE* f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }
static void WipeDir(const char* sub) {
    char p[300]; sprintf(p, "%s%s\\*", kDir, sub);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(p, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { sprintf(p, "%s%s\\%s", kDir, sub, fd.cFileName); remove(p); } } while (FindNextFileA(h, &fd));
    FindClose(h);
}
static void Fresh() {
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL);
    char p[260]; PathOf(p, "mappings"); CreateDirectoryA(p, NULL);
    WipeDir("\\mappings"); WipeDir("");
    PadModes_Init(kDir); PadModes_SetTitle(0); PadMap_Init(kDir); Tick();
    WipeDir("\\mappings"); PadMap_Init(kDir);
}

static int Parse(const char* t, PadMap& m, u32 title = 0, bool only = false) { return PadMap_Parse(t, static_cast<u32>(strlen(t)), title, only, m); }

static void TestParser() {
    PadMap m;
    CHECK(Parse("", m) == 0 && PadMap_IsEmpty(m));
    CHECK(Parse("# nota\r\n; otra\r\n[global]\r\na = button 2\r\n  b=button 1 , hat 0 4\r\nhotkey = button 8 + button 9\r\ndeadzone.left = 12\r\n", m) == 0);
    CHECK(m.count == 4 && m.rule[0].target == PT_A && m.rule[0].src[0] == 3 && m.rule[3].src[1] == 10 && m.deadzone[0] == 12 && !m.title);
    CHECK(Parse("lefttrigger = axis 3 full\nleftanalogup = axis 1 -1\nrightanalogright = axis 2 fullinv\n", m) == 0 && m.count == 3);
    CHECK(m.rule[0].src[0] == PSRC_AXIS + 12 + PSRC_FULL && m.rule[1].src[0] == PSRC_AXIS + 4 + PSRC_NEG);
    CHECK(Parse("clave_de_otra_version = lo que sea\nseccion\n", m) == 1 && PadMap_IsEmpty(m));
    static const char* const kBad[] = { "a = button 32", "a = button", "a = button -1", "a = hat 1 1", "a = hat 0 3", "a = axis 12 1", "a = axis 0 2",
        "a = button 1 +", "a = button 1 button 2", "a = , button 1", "a =", "a = none, button 1", "deadzone.left = 91", "curve.left = 3", "invert.leftx = x", "complete = 2" };
    for (int i = 0; i < static_cast<int>(sizeof(kBad) / sizeof(kBad[0])); ++i) CHECK(Parse(kBad[i], m) == 1 && m.count == 0);
    // Herencia: el juego solo cambia lo que nombra.
    const char* t = "a = button 1\nb = button 2\n[title:4D5307E6]\na = button 5\n[title:00000001]\nb = button 6\n[seccion nueva]\nx = button 7\n";
    CHECK(Parse(t, m, 0x4D5307E6u) == 0 && m.title == 1 && m.count == 2);
    CHECK((m.rule[0].target == PT_B && m.rule[0].src[0] == 3) && (m.rule[1].target == PT_A && m.rule[1].src[0] == 6));
    CHECK(Parse(t, m, 7) == 0 && m.title == 0 && m.count == 2 && Parse(t, m, 0x4D5307E6u, true) == 0 && m.count == 1);
    CHECK(Parse("[title:4D5307E]\na = button 1\n", m, 0x4D5307E6u) == 1 && m.count == 0);
    // Demasiadas reglas: se avisa y no se sale de la tabla.
    char big[4096]; big[0] = 0;
    static const char* const kN[8] = { "a", "b", "x", "y", "start", "select", "up", "down" };
    for (int i = 0; i < 8; ++i) { strcat(big, kN[i]); strcat(big, "=button 1,button 2,button 3,button 4,button 5,button 6,button 7,button 8\n"); }
    CHECK(Parse(big, m) == 2 && m.count == PADMAP_MAX_RULES);
    for (int i = 0; i < 30000; ++i) {
        static const char kAl[] = "abxystartuplef=+, \n[]:0123456789buttonhataxis#-\xFF";
        char s[120]; const int n = static_cast<int>(Rnd() % 119u);
        for (int k = 0; k < n; ++k) s[k] = kAl[Rnd() % (sizeof(kAl))];
        char* exact = static_cast<char*>(malloc(n + 1)); memcpy(exact, s, n);
        PadMap_Parse(exact, static_cast<u32>(n), Rnd(), (i & 1) != 0, m);
        CHECK(m.count <= PADMAP_MAX_RULES);
        free(exact);
    }
}

static void TestEval() {
    Fresh();
    const HidDeviceInfo info = Info(0x1234, 0x5678);
    const HidPadState plain = Run(1, 0, 0, info, 1);
    PutText("mappings\\1234_5678.cfg", "a = button 9\nhotkey = button 0 + button 1\nlefttrigger = axis 5 full\nrightanalogup = button 3\nrightanalogdown = button 4\n"
                                      "invert.leftx = 1\ndeadzone.left = 20\nselect = none\n");
    PadMap_Init(kDir); Tick();
    CHECK((Run(1, 0, 0, info, 1u << 9).buttons & A) == A);
    CHECK((Run(1, 0, 0, info, 1).buttons & ~plain.buttons) == 0);   // lo no nombrado sigue igual
    CHECK(Run(1, 0, 0, info, 3).buttons == GUIDE);                  // la combinacion se traga sus botones
    HidPadState s = Run(1, 0, 0, info, 0, 8, 255);
    CHECK(s.leftX < -32000 && s.leftTrigger == 128);
    CHECK(Run(1, 0, 0, info, 0, 8, 140).leftX == 0);                // dentro de la zona muerta
    CHECK(Run(1, 0, 0, info, 0, 8, 128, 128, 128, 255).leftTrigger == 255);
    CHECK(Run(1, 0, 0, info, 8).rightY == 32767 && Run(1, 0, 0, info, 16).rightY == -32767 && Run(1, 0, 0, info, 24).rightY == 0);
    CHECK((Run(1, 0, 0, info, 1u << 8).buttons & BACK) == 0);
    // Curva: los extremos no cambian y el centro si.
    HidAxes ax; PadMap m; HidDeviceInfo none; memset(&none, 0, sizeof(none));
    Parse("curve.left = 1\ncurve.right = 2\n", m);
    HidPadState p; memset(&p, 0, sizeof(p)); p.valid = 1; p.leftX = 16384; p.rightY = -16384;
    PadMap_AxesFromPad(p, ax); PadMap_Eval(m, none, ax, p);
    CHECK(p.leftX > 8000 && p.leftX < 8400 && p.rightY < -24000 && p.rightY > -25000);
    p.leftX = 32767; p.leftY = 0; PadMap_Eval(m, none, ax, p); CHECK(p.leftX > 32700);
    p.leftX = -32768; p.leftY = -32768; PadMap_Eval(m, none, ax, p); CHECK(p.leftX < -20000 && p.leftY < -20000);
    // Reglas y estados al azar: sin salirse.
    for (int i = 0; i < 50000; ++i) {
        m.count = static_cast<u8>(Rnd() % (PADMAP_MAX_RULES + 1)); m.complete = Rnd() & 1u; m.invert = static_cast<u8>(Rnd());
        m.deadzone[0] = static_cast<u8>(Rnd() % 91u); m.curve[1] = static_cast<u8>(Rnd() % 3u);
        for (int k = 0; k < m.count; ++k) { m.rule[k].target = static_cast<u8>(Rnd() % PT_COUNT); m.rule[k].src[0] = static_cast<u8>(Rnd()); m.rule[k].src[1] = static_cast<u8>(Rnd()); }
        for (int k = 0; k < HID_AXIS_COUNT; ++k) { ax.value[k] = static_cast<int>(Rnd() * 256u); ax.lo[k] = static_cast<int>(Rnd() * 256u); ax.hi[k] = static_cast<int>(Rnd() * 256u); }
        ax.mask = Rnd(); p.rawButtons = Rnd(); p.hat = static_cast<u8>(Rnd()); p.leftX = static_cast<short>(Rnd()); p.leftY = static_cast<short>(Rnd());
        PadMap_Eval(m, info, ax, p);
    }
}

// ---- Base ----
static u32 Crc(const u8* p, size_t n) {
    u32 c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}
static u8 g_db[12 + 30 * 3 + 8];
static size_t MakeDb(const u8 rec[][30], int n) {
    memcpy(g_db, "APDB", 4); g_db[4] = 1; g_db[5] = 30; g_db[6] = 0; g_db[7] = static_cast<u8>(n);
    memcpy(g_db + 12, rec, n * 30);
    const u32 c = Crc(g_db + 12, n * 30);
    for (int i = 0; i < 4; ++i) g_db[8 + i] = static_cast<u8>(c >> (24 - 8 * i));
    return 12 + n * 30;
}
// 1234:5678: A = boton 5, B = boton 6, cruceta, sticks con el derecho en Z y Rz.
static const u8 kRec[3][30] = {
    { 0x12,0x34,0x56,0x78, 5,6,1,2,9,10,13, 0x40,0x42,0x43,0x41, 3,4,11,12,7,8, 0x85,0x84,0x81,0x80,0x8D,0x8C,0x89,0x88, 0 },
    { 0x12,0x34,0x56,0x79, 5,20,1,2,9,10,0, 0,0,0,0, 0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0 },
    { 0x0F,0x0D,0x00,0x92, 5,6,1,2,9,10,0, 0,0,0,0, 0,0,0,0,0,0, 0,0,0,0,0,0,0,0, 0 } };

static void TestBase() {
    Fresh();
    const HidDeviceInfo info = Info(0x1234, 0x5678), odd = Info(0x1234, 0x5679), known = Info(0x054C, 0x0268), other = Info(0x1234, 0x9999);
    const HidPadState plain = Run(1, 0, 0, info, 1u << 4);
    const size_t n = MakeDb(kRec, 3);
    Put("pads.db", g_db, n);
    PadMap_Init(kDir);
    CHECK(Tick());                                          // aviso, una sola vez
    HidPadState s = Run(1, 0, 0, info, 1u << 4);
    CHECK(s.buttons == A && s.buttons != plain.buttons);
    s = Run(1, 0, 0, info, 0, 2, 128, 0, 255, 128);
    CHECK(s.buttons == RIGHT && s.leftY == 32767 && s.rightX == 32767 && s.leftX == plain.leftX && s.rightY == plain.rightY);
    CHECK(Run(1, 0, 0, info, 1u << 12).buttons == GUIDE && Run(1, 0, 0, info, 1u << 6).leftTrigger == 255);
    PadMap_Init(kDir); CHECK(!Tick());
    CHECK(Run(1, 0, 0, info, 1u << 4).buttons == A);
    // Nombra un boton que el mando no tiene, no esta, o ya lo conoce AnyLink: como hoy.
    Run(1, 1, 0, odd, 0); Run(1, 2, 0, known, 0); Run(1, 3, 0, other, 0); CHECK(!Tick());
    CHECK(Run(1, 1, 0, odd, 1u << 4).buttons == plain.buttons && Run(1, 3, 0, other, 1u << 4).buttons == plain.buttons);
    HidPadState k; memset(&k, 0, sizeof(k)); const u8 rk[7] = { 0x10, 0, 8, 128, 128, 128, 128 };
    Hid_DecodeGamepad(known, rk, 7, k); CHECK(Run(1, 2, 0, known, 1u << 4).buttons == k.buttons);
    // Apagada desde los ajustes y vuelta a encender.
    PadModes_SetOption(PADOPT_KNOWN_BASE, 0); Tick(); CHECK(Run(1, 0, 0, info, 1u << 4).buttons == plain.buttons);
    PadModes_SetOption(PADOPT_KNOWN_BASE, 1); Tick(); CHECK(Run(1, 0, 0, info, 1u << 4).buttons == A);

    // Danada, cortada, con sobras, de otra version o de otro tamano de registro.
    char p[260]; PathOf(p, "pads.db"); PadMap m;
    for (size_t cut = 0; cut < n; ++cut) { Put("pads.db", g_db, cut); CHECK(PadBase_Find(p, 0x1234, 0x5678, 13, true, 0x27, m) == PADBASE_BAD && PadMap_IsEmpty(m)); }
    for (size_t at = 0; at < n; ++at) {
        u8 b[sizeof(g_db)]; memcpy(b, g_db, n); b[at] ^= static_cast<u8>(1u << (Rnd() & 7u));
        Put("pads.db", b, n); CHECK(PadBase_Find(p, 0x1234, 0x5678, 13, true, 0x27, m) == PADBASE_BAD);
    }
    { u8 b[sizeof(g_db)]; memcpy(b, g_db, n); b[n] = 0; Put("pads.db", b, n + 1); CHECK(PadBase_Find(p, 0x1234, 0x5678, 13, true, 0x27, m) == PADBASE_BAD); }
    { u8 b[sizeof(g_db)]; memcpy(b, g_db, n); b[4] = 2; Put("pads.db", b, n); CHECK(PadBase_Find(p, 0x1234, 0x5678, 13, true, 0x27, m) == PADBASE_BAD); }
    g_errors = 0; PadMap_Init(kDir); Run(1, 0, 0, info, 0); Tick();
    CHECK(g_errors >= 1 && Run(1, 0, 0, info, 1u << 4).buttons == plain.buttons);
    remove(p); PadMap_Init(kDir); Tick(); CHECK(Run(1, 0, 0, info, 1u << 4).buttons == plain.buttons);
    CHECK(PadBase_Find(p, 0x1234, 0x5678, 13, true, 0x27, m) == PADBASE_ABSENT);

    // Que descriptores valen: los del orden igual al de DirectInput.
    u8 mask = 0; HidDeviceInfo d = info;
    CHECK(PadBase_Eligible(info, mask) && mask == 0x27);
    d.family = HID_FAMILY_PS4; CHECK(!PadBase_Eligible(d, mask));
    d = info; d.vid = 0; CHECK(!PadBase_Eligible(d, mask));
    d = info; for (int i = 0; i < d.fieldCount; ++i) if (d.fields[i].usagePage == 9 && d.fields[i].usage == 3) d.fields[i].usage = 14;
    CHECK(!PadBase_Eligible(d, mask));          // hueco en los botones
    d = info; for (int i = 0; i < d.fieldCount; ++i) if (d.fields[i].usagePage == 1 && d.fields[i].usage == 0x35) d.fields[i].usage = 0x30;
    CHECK(!PadBase_Eligible(d, mask));          // dos ejes X
    static const u16 kKnown[][2] = { { 0x054C, 0x0268 }, { 0x057E, 0x0337 }, { 0x0079, 0x0006 }, { 0x0810, 0x0001 }, { 0x2563, 0x0575 }, { 0x046D, 0xC216 } };
    for (int i = 0; i < 6; ++i) CHECK(!PadBase_Eligible(Info(kKnown[i][0], kKnown[i][1]), mask));
}

// El archivo que se reparte: ordenado, sano y con todos sus registros convertibles.
static void TestShippedBase() {
    FILE* f = fopen("pads.db", "rb"); CHECK(f != NULL); if (!f) return;
    static u8 b[70000]; const size_t n = fread(b, 1, sizeof(b), f); fclose(f);
    const int count = (b[6] << 8) | b[7];
    CHECK(n == static_cast<size_t>(12 + count * 30) && count > 800);
    u32 last = 0; int applied = 0;
    for (int i = 0; i < count; ++i) {
        const u8* r = b + 12 + i * 30;
        const u32 key = (static_cast<u32>(r[0]) << 24) | (r[1] << 16) | (r[2] << 8) | r[3];
        CHECK(key > last); last = key;
        PadMap m; CHECK(PadBase_Convert(r, 32, true, 0x7F, m) && m.complete && m.count <= PT_COUNT);
        PadMap few; if (PadBase_Convert(r, 1, false, 0, few)) CHECK(false);
        u8 mask; if (PadBase_Eligible(Info(static_cast<u16>(key >> 16), static_cast<u16>(key)), mask)) ++applied;
    }
    printf("base: %d mandos, %d no los conoce AnyLink\n", count, applied);
    PadMap m; CHECK(PadBase_Find("pads.db", 0x0079, 0x0011, 16, true, 0x7F, m) == PADBASE_OK);
}

static void TestPriority() {
    Fresh();
    const HidDeviceInfo info = Info(0x1234, 0x5678);
    Put("pads.db", g_db, MakeDb(kRec, 3));
    Run(1, 0, 0xABCD, info, 0); Tick();
    CHECK(Run(1, 0, 0xABCD, info, 1u << 4).buttons == A);
    PutText("mappings\\1234_5678.cfg", "x = button 4\n");
    PadMap_Init(kDir); Tick(); CHECK((Run(1, 0, 0xABCD, info, 1u << 4).buttons & X) && !(Run(1, 0, 0xABCD, info, 1u << 4).buttons & A));
    PutText("mappings\\1234_5678_usb.cfg", "y = button 4\n");
    PadMap_Init(kDir); Tick(); CHECK((Run(1, 0, 0xABCD, info, 1u << 4).buttons & Y) != 0);
    Run(2, 0, 0xABCD, info, 0); Tick(); CHECK((Run(2, 0, 0xABCD, info, 1u << 4).buttons & X) != 0);    // por Bluetooth, el general
    PutText("mappings\\1234_5678_usb_ABCD.cfg", "start = button 4\n[title:4D5307E6]\nselect = button 4\n");
    PadMap_Init(kDir); Run(1, 1, 0x1111, info, 0); Tick();
    CHECK((Run(1, 0, 0xABCD, info, 1u << 4).buttons & START) && (Run(1, 1, 0x1111, info, 1u << 4).buttons & Y)); // el gemelo, el suyo
    PadModes_SetTitle(0x4D5307E6u); Tick();
    CHECK((Run(1, 0, 0xABCD, info, 1u << 4).buttons & (START | BACK)) == (START | BACK));
    PadModes_SetTitle(5); Tick(); CHECK((Run(1, 0, 0xABCD, info, 1u << 4).buttons & (START | BACK)) == START);
    // Un archivo ilegible no se queda con el sitio de la base.
    remove("build\\host_msvc\\test_pad_map_dir\\mappings\\1234_5678_usb_ABCD.cfg");
    remove("build\\host_msvc\\test_pad_map_dir\\mappings\\1234_5678_usb.cfg");
    PutText("mappings\\1234_5678.cfg", "\x01\x02 basura\nmas basura\n"); g_errors = 0;
    PadMap_Init(kDir); Tick(); CHECK(g_errors >= 1 && Run(1, 0, 0xABCD, info, 1u << 4).buttons == A);
    // En modo Emulador, un mando de GameCube solo hace caso a lo de ese juego.
    HidDeviceInfo gc; memset(&gc, 0, sizeof(gc)); gc.kind = HID_KIND_GAMEPAD; gc.family = HID_FAMILY_GAMECUBE; gc.vid = 0x057E; gc.pid = 0x0337;
    PutText("mappings\\057E_0337.cfg", "a = none\n[title:43584231]\nb = none\n");
    HidPadState st;
    for (int pass = 0; pass < 2; ++pass) {
        PadModes_SetTitle(pass ? 0x43584231u : 9u);
        for (int k = 0; k < 2; ++k) { memset(&st, 0, sizeof(st)); st.valid = 1; st.buttons = A | B; PadMap_Apply(1, 4, 1, gc, NULL, 0, st); Tick(); }
        CHECK(st.buttons == (pass ? A : B));
    }
}

static void TestIpc() {
    Fresh();
    const HidDeviceInfo info = Info(0x1234, 0x5678);
    u8 pl[24]; memset(pl, 0xFF, sizeof(pl)); pl[2] = 1; pl[8] = 0xFE;
    Run(1, 2, 7, info, 0); Run(2, 0, 0x55, info, 0); Tick();
    static AnyLinkPadMapInfo io;
    CHECK(PadMap_Ipc(0, 0, pl, NULL) == 0);
    memset(&io, 0, sizeof(io)); CHECK(PadMap_Ipc(0, 0, pl, &io) == 0);
#define REQ() (io.magic = ANYLINK_PADMAP_REQUEST_MAGIC, io.structSize = sizeof(io))
    REQ(); io.structSize = 100; CHECK(PadMap_Ipc(0, 0, pl, &io) == 0 && io.magic == ANYLINK_PADMAP_REQUEST_MAGIC);
    REQ(); CHECK(PadMap_Ipc(0, 0, pl, &io) == 1 && io.count == 2 && io.vid == 0x1234 && io.transport == 1 && io.slot == 2 && io.player == 1 && io.source == 0 && io.battery == 255);
    REQ(); CHECK(PadMap_Ipc(0, 1, pl, &io) == 1 && io.transport == 2 && io.player == 0xFE && io.tag == 0x55);
    REQ(); CHECK(PadMap_Ipc(0, 9, pl, &io) == 1 && io.count == 2 && io.vid == 0);
    REQ(); CHECK(PadMap_Ipc(99, 0, pl, &io) == 0);
    // Guardar: solo si se entiende entero. Queda un archivo y ningun resto.
    const char* t = "a = button 4\n[title:4D5307E6]\na = button 3\n";
    REQ(); io.value = 1; strcpy(io.text, t); io.textLen = static_cast<unsigned>(strlen(t));
    CHECK(PadMap_Ipc(ANYLINK_PADMAP_WRITE, 0, pl, &io) == 1); Tick();
    CHECK(Have("mappings\\1234_5678.cfg") && !Have("mappings\\1234_5678.tmp") && !Have("mappings\\1234_5678.bak"));
    CHECK((Run(1, 2, 7, info, 1u << 4).buttons & A) && (Run(2, 0, 0x55, info, 1u << 4).buttons & A));
    REQ(); io.value = 1; strcpy(io.text, "a = patata\n"); io.textLen = 11; CHECK(PadMap_Ipc(ANYLINK_PADMAP_WRITE, 0, pl, &io) == 0);
    REQ(); io.value = 4; CHECK(PadMap_Ipc(ANYLINK_PADMAP_WRITE, 0, pl, &io) == 0);
    REQ(); io.value = 1; io.textLen = 0xFFFFFFFFu; CHECK(PadMap_Ipc(ANYLINK_PADMAP_WRITE, 0, pl, &io) == 0);
    REQ(); CHECK(PadMap_Ipc(ANYLINK_PADMAP_READ, 0, pl, &io) == 1 && strcmp(io.text, t) == 0 && io.value == 1);
    REQ(); io.value = 3; strcpy(io.text, "b = button 4\n"); io.textLen = 13;
    CHECK(PadMap_Ipc(ANYLINK_PADMAP_WRITE, 1, pl, &io) == 1 && Have("mappings\\1234_5678_bt_0055.cfg")); Tick();
    CHECK((Run(2, 0, 0x55, info, 1u << 4).buttons & B) && (Run(1, 2, 7, info, 1u << 4).buttons & A));
    REQ(); PadMap_Ipc(0, 1, pl, &io); CHECK(io.hasFile == 3 && io.source == ANYLINK_PADMAP_USER);
    // Corte entre borrar y renombrar: vale la copia.
    rename("build\\host_msvc\\test_pad_map_dir\\mappings\\1234_5678.cfg", "build\\host_msvc\\test_pad_map_dir\\mappings\\1234_5678.bak");
    PadMap_Init(kDir); Tick(); CHECK((Run(1, 2, 7, info, 1u << 4).buttons & A) != 0);
    REQ(); CHECK(PadMap_Ipc(ANYLINK_PADMAP_RESET, 1, pl, &io) == 1); Tick();
    CHECK(!Have("mappings\\1234_5678.bak") && !Have("mappings\\1234_5678_bt_0055.cfg"));
    REQ(); io.value = 7; CHECK(PadMap_Ipc(ANYLINK_PADMAP_SET_OPTION, PADOPT_SHAKE, pl, &io) == 1 && PadModes_GetOption(PADOPT_SHAKE) == 7);
    REQ(); io.value = 77; CHECK(PadMap_Ipc(ANYLINK_PADMAP_SET_OPTION, PADOPT_SHAKE, pl, &io) == 0);
    REQ(); io.value = 2; CHECK(PadMap_Ipc(ANYLINK_PADMAP_SET_TITLE_MODE, 0x1234, pl, &io) == 1 && PadModes_GetTitleMode(0x1234) == 2);
    // Un archivo enorme se ignora.
    static char huge[PADMAP_TEXT_MAX + 50]; memset(huge, '#', sizeof(huge)); Put("mappings\\1234_5678.cfg", huge, sizeof(huge));
    PadMap_Init(kDir); Tick(); REQ(); PadMap_Ipc(0, 0, pl, &io); CHECK(io.source == 0);
    PutText("mappings\\AAAA_BBBB.cfg", "a = none\n"); PadMap_Reset();
    CHECK(!Have("mappings\\AAAA_BBBB.cfg") && !Have("mappings\\1234_5678.cfg") && Have("mappings\\seen.txt"));
    const u8 m1[6] = { 1, 2, 3, 4, 5, 6 }, m2[6] = { 1, 2, 3, 4, 5, 7 }, m0[6] = { 0 };
    CHECK(PadMap_MacTag(m1) != PadMap_MacTag(m2) && PadMap_MacTag(m1) != 0 && PadMap_MacTag(m0) == 0);
}

// La configuracion de la 5.3 y la 6.0 (remap.ini y periph.ini) se lee igual, manda encima del
// mapeo y no se reescribe por usar los archivos nuevos.
static HidPadState Full(const HidDeviceInfo& info, u32 buttons) {
    HidPadState st = Run(1, 0, 0, info, buttons);
    const u8 r[7] = { static_cast<u8>(buttons), static_cast<u8>(buttons >> 8), 8, 128, 128, 128, 128 };
    Periph_Apply(1, 0, info, r, 7, st);
    Remap_Apply(st);
    return st;
}
static void TestOldConfig() {
    Fresh();
    const HidDeviceInfo info = Info(0x1234, 0x5678);
    Put("pads.db", g_db, MakeDb(kRec, 3));
    PutText("remap.ini", "a=6\nswap_ab=0\naxis_lx=2\n");
    const HidPadState before = Run(1, 0, 0, info, 1u << 5);     // sin mapeo todavia
    Remap_Reset(); CHECK(!Remap_IsCustom() && Remap_Load(kDir) && Remap_Get(REMAP_A) == 6 && Remap_IsCustom());
    PadMap_Init(kDir); Tick();
    HidPadState want = before; Remap_Apply(want);
    HidPadState got = Full(info, 1u << 5);
    CHECK((got.buttons & A) && got.buttons == want.buttons && got.leftX == want.leftX);  // la base no se mete
    PutText("mappings\\1234_5678.cfg", "b = button 0\n"); PadMap_Init(kDir); Tick();
    got = Full(info, 1u | (1u << 5)); CHECK((got.buttons & (A | B)) == (A | B));          // cada uno pone lo suyo
    CHECK(Have("remap.ini") && Remap_Get(REMAP_A) == 6);
    Remap_Reset(); Tick(); remove("build\\host_msvc\\test_pad_map_dir\\mappings\\1234_5678.cfg"); PadMap_Init(kDir); Tick();
    CHECK(Full(info, 1u << 4).buttons == A);
    // Un periph.ini anterior se lee y se queda como estaba.
    AnyLinkPeriphProfile p; memset(&p, 0, sizeof(p)); char line[512];
    p.vid = 0x1234; p.pid = 0x5678; Periph_FormatLine(p, line, sizeof(line)); PutText("periph.ini", line);
    Periph_Init(kDir); got = Full(info, 1u << 4); CHECK(got.buttons == A && Have("periph.ini"));
}

// Fase X2: cruceta por usages 0x90..0x93, Home de la pagina Consumer junto a un boton 15,
// paquetes XInput, entradas de guitarra y bateria y lectura en vivo.
static const u8 kDescDpad[] = {
    0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0F,0x05,0x09,0x19,0x01,0x29,0x0F,0x81,0x02,0x95,0x01,0x81,0x01,
    0x05,0x01,0x09,0x90,0x09,0x91,0x09,0x92,0x09,0x93,0x95,0x04,0x81,0x02, 0x05,0x0C,0x0A,0x23,0x02,0x0A,0x24,0x02,0x95,0x02,0x81,0x02,0x95,0x02,0x81,0x01,
    0x05,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x75,0x08,0x95,0x02,0x81,0x02,0xC0 };
static HidPadState RunDpad(const HidDeviceInfo& info, u32 buttons, u8 extra) {
    const u8 r[5] = { static_cast<u8>(buttons), static_cast<u8>(buttons >> 8), extra, 128, 128 };
    HidPadState st; memset(&st, 0xAA, sizeof(st));
    CHECK(Hid_DecodeGamepad(info, r, 5, st));
    PadMap_Apply(1, 0, 0, info, r, 5, st);
    return st;
}
static void Load(const char* name, const char* text) { PutText(name, text); PadMap_Init(kDir); Tick(); }
static void TestX2() {
    Fresh();
    HidDeviceInfo d; memset(&d, 0, sizeof(d));
    CHECK(Hid_ParseReportDescriptor(kDescDpad, sizeof(kDescDpad), d) && d.buttonCount == 15);
    d.vid = 0x1111; d.pid = 0x2222;
    // Sin archivo la salida es la de siempre.
    CHECK((RunDpad(d, 0, 1).buttons & 15) == UP && (RunDpad(d, 0, 2 | 4).buttons & 15) == (DOWN | RIGHT) && (RunDpad(d, 0, 0x10).buttons & GUIDE));
    CHECK(RunDpad(d, 0, 0).hat == 0xFF && RunDpad(d, 0, 1).hat == 0 && RunDpad(d, 0, 8).hat == 6);
    Load("mappings\\1111_2222.cfg", "complete = 1\nup = hat 0 1\nleft = hat 0 8\nx = button 14\nhotkey = button 31\nselect = button 30\n");
    CHECK(RunDpad(d, 0, 1).buttons == UP && RunDpad(d, 0, 8).buttons == LEFT);
    CHECK(RunDpad(d, 1u << 14, 0).buttons == X && RunDpad(d, 0, 0x10).buttons == GUIDE && RunDpad(d, 0, 0x20).buttons == BACK);
    // Con menos de 15 botones, un archivo escrito con "button 14" para Home sigue valiendo.
    HidDeviceInfo few = d; few.buttonCount = 12;
    PadMap m; HidAxes ax; memset(&ax, 0, sizeof(ax));
    HidPadState st; memset(&st, 0, sizeof(st)); st.hat = 0xFF; st.consumer = 1; st.rawButtons = HID_RAW_HOME_BIT;
    CHECK(Parse("hotkey = button 14\n", m) == 0); PadMap_Eval(m, few, ax, st); CHECK(st.buttons == GUIDE);
    // Paquete XInput: Guia no pulsa X, y las combinaciones limpian lo suyo.
    HidDeviceInfo xi; memset(&xi, 0, sizeof(xi)); xi.family = HID_FAMILY_XINPUT;
    u8 xr[20] = { 0, 0x14, 0, 0x04 };
    CHECK(Hid_DecodeGamepad(xi, xr, 20, st) && st.rawOrder == HID_RAW_ORDER_XINPUT);
    CHECK(Parse("y = button 14\nhotkey = button 10\n", m) == 0); PadMap_Eval(m, xi, ax, st); CHECK(st.buttons == GUIDE);
    xr[2] = 0x30; xr[3] = 0; CHECK(Hid_DecodeGamepad(xi, xr, 20, st));
    CHECK(Parse("hotkey = button 4 + button 5\n", m) == 0); PadMap_Eval(m, xi, ax, st); CHECK(st.buttons == GUIDE);
    // Bateria: varios colores comparten bits y no se borran entre si.
    CHECK(Parse("complete = 1\na = button 0\ndrumgreen = button 1\ncymbalgreen = button 2\ncymbalyellow = button 3\ncymbalblue = button 4\ndrumred = button 5\ndrumyellow = button 6\ndrumblue = button 7\n", m) == 0);
    static const u32 kDrum[8] = { A, A | R3, A | RB, Y | RB | UP, X | RB | DOWN, B | R3, Y | R3, X | R3 };
    HidDeviceInfo g = Info(0x1234, 0x5678);
    for (int i = 0; i < 8; ++i) { memset(&st, 0, sizeof(st)); st.hat = 0xFF; st.rawButtons = 1u << i; PadMap_Eval(m, g, ax, st); CHECK(st.buttons == kDrum[i]); }
    memset(&st, 0, sizeof(st)); st.hat = 0xFF; st.rawButtons = 2 | 8; PadMap_Eval(m, g, ax, st); CHECK(st.buttons == (A | R3 | Y | RB | UP));
    // Palanca de tremolo: recorrido entero, y en reposo a la izquierda del todo.
    CHECK(Parse("whammy = axis 2 full\n", m) == 0);
    ax.mask = 4; ax.lo[2] = 0; ax.hi[2] = 255;
    for (int v = 0; v <= 255; v += 51) { ax.value[2] = v; memset(&st, 0, sizeof(st)); PadMap_Eval(m, g, ax, st); CHECK(abs(st.rightX - (v * 65535 / 255 - 32768)) <= 2); }
    // Lectura en vivo.
    WipeDir("\\mappings"); PadMap_Init(kDir);
    const HidDeviceInfo info = Info(0x1234, 0x5678);
    u8 pl[24]; memset(pl, 0xFF, sizeof(pl)); pl[2] = 1;
    static AnyLinkPadMapInfo io; AnyLinkPadLive v;
#define LIVE() (io.magic = ANYLINK_PADMAP_REQUEST_MAGIC, io.structSize = sizeof(io), PadMap_Ipc(ANYLINK_PADMAP_LIVE, 0, pl, &io))
    CHECK(sizeof(AnyLinkPadLive) <= sizeof(io.text) && LIVE() == 0);
    Run(1, 2, 0, info, 0); Tick();
    CHECK(LIVE() == 1); memcpy(&v, io.text, sizeof(v)); CHECK(v.magic == ANYLINK_PADLIVE_MAGIC && v.structSize == sizeof(v) && v.reports == 0);
    Run(1, 2, 0, info, (1u << 4) | 1u, 2, 255); CHECK(LIVE() == 1); memcpy(&v, io.text, sizeof(v));
    CHECK(v.reports == 1 && v.rawButtons == 0x11 && v.hat == 2 && v.rawAxes == 1 && v.axisMask == 0x27 && v.axisValue[0] == 255 && v.axisHi[0] == 255 && v.buttonCount == 13 && v.hasHat == 1);
    CHECK((v.mappedButtons & RIGHT) && v.leftX == 32767);
    const u32 keep = v.mappedButtons;
    CHECK(Run(1, 2, 0, info, (1u << 4) | 1u, 2, 255).buttons == keep);      // mirar no cambia nada
    // Borrar un solo alcance.
    PutText("mappings\\1234_5678.cfg", "a = button 1\n"); PutText("mappings\\1234_5678_usb.cfg", "b = button 1\n");
    io.magic = ANYLINK_PADMAP_REQUEST_MAGIC; io.value = 2; io.textLen = 0; io.text[0] = 0;
    CHECK(PadMap_Ipc(ANYLINK_PADMAP_WRITE, 0, pl, &io) == 1 && Have("mappings\\1234_5678.cfg") && !Have("mappings\\1234_5678_usb.cfg"));
}

// Comentario detras de la seccion, tambien en la de un juego.
static void TestSectionComment() {
    static const char kText[] = "[global] ; todos\na = button 1\n[title:4D5307E6]  # Halo 3\nb = button 2\n";
    static const char kPlain[] = "[global]\na = button 1\n[title:4D5307E6]\nb = button 2\n";
    PadMap m, q;
    CHECK(PadMap_Parse(kText, sizeof(kText) - 1u, 0x4D5307E6u, false, m) == 0 && m.count == 2 && m.title);
    CHECK(PadMap_Parse(kPlain, sizeof(kPlain) - 1u, 0x4D5307E6u, false, q) == 0 && memcmp(&m, &q, sizeof(m)) == 0);
    CHECK(PadMap_Parse(kText, sizeof(kText) - 1u, 1u, false, m) == 0 && m.count == 1 && !m.title);
    CHECK(Parse("[title:4D5307E6 ; x\n", m) == 1 && Parse("[title:4D5307E6] x\n", m) == 1);
}

int main() {
    TestX2();
    TestSectionComment();
    TestParser();
    TestEval();
    TestBase();
    TestShippedBase();
    TestPriority();
    TestIpc();
    TestOldConfig();
    WipeDir("\\mappings"); WipeDir("");
    RemoveDirectoryA("build\\host_msvc\\test_pad_map_dir\\mappings"); RemoveDirectoryA(kDir);
    return Finish("test_pad_map");
}
