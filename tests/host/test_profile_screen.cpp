// SPDX-License-Identifier: GPL-3.0-or-later
// Editor de perfiles por juego del Manager: cambios en el texto sin perder nada, archivos de
// verdad (crear, copiar, borrar, danados, apagon), recorrido con el mando, que la vista previa
// da lo mismo que el plugin dentro del juego, y que ningun texto se corte ni se pise en los 7
// idiomas a 1280x720 y 640x480. Con un segundo argumento guarda ahi las capturas.
#include "x12a_test.h"
#include <direct.h>
#include <string>
#include "screen_shot.h"
#include "i18n.h"
#include "flow_shot.h"
#include "profile_cfg.h"
#include "profile_screen.h"
#include "src/pad_modes.h"
#include "src/title_profile.h"
#include "src/xinput_virtual.h"
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
static const char* const kDir = "build\\host_msvc\\test_profile_screen_dir";
static const char* g_shots = NULL;
static const u8 kDesc[] = { 0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,
    0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x33,0x09,0x34,0x09,0x35,0x75,0x08,0x95,0x06,0x81,0x02,0xC0 };
struct Rep { u32 btn; u8 hat; u8 ax[6]; };
static const Rep kRest = { 0, 8, { 128, 128, 128, 0, 0, 128 } };
static const u32 kHalo = 0x4D5307E6u, kGears = 0x4D5307D5u, kAurora = 0xFFFF0123u;

class FakePads : public PadHost {
public:
    HidDeviceInfo info; u8 players[24]; HidPadState out; Rep rep; unsigned now; std::string toast; bool gone;
    FakePads() : rep(kRest), now(1000), gone(false) { memset(&info, 0, sizeof(info)); memset(players, 0xFF, 24); memset(&out, 0, sizeof(out)); }
    void Feed() {
        u8 d[9]; Bytes(d);
        memset(&out, 0, sizeof(out)); Hid_DecodeGamepad(info, d, 9, out); PadMap_Apply(1, 0, 0x55, info, d, 9, out);
        char n[24]; PadMap_Tick(n);
    }
    void Bytes(u8* d) const { d[0] = static_cast<u8>(rep.btn); d[1] = static_cast<u8>(rep.btn >> 8); d[2] = rep.hat; memcpy(d + 3, rep.ax, 6); }
    bool QueryPad(int i, u32 t, AnyLinkPadMapInfo& o) { memset(&o, 0, sizeof(o)); o.value = t; return PadOp(ANYLINK_PADMAP_QUERY, static_cast<u32>(i), o); }
    bool PadOp(u32 op, u32 a, AnyLinkPadMapInfo& io) { io.magic = ANYLINK_PADMAP_REQUEST_MAGIC; io.structSize = sizeof(io); return !gone && PadMap_Ipc(op, a, players, &io) != 0; }
    bool ReadPlayer(int, PadArtState&, PadArtDevice&) { return false; }
    const char* PlayerName(int) { return ""; }
    unsigned NowMs() { return now; }
    void Toast(const char* t) { toast = t; }
    int TitleCount() { return 0; }
    u32 TitleAt(int) { return 0u; }
    bool SaveExport(const char*, const char*, int, char*, int) { return false; }
};
class Host : public ProfileHost {
public:
    FakePads pads; bool flags[2]; int games; u32 game[40]; bool asked, askedId; std::string askNow, dir; u32 wizard; unsigned seq, usage;
    Host() : games(3), asked(false), askedId(false), dir(kDir), wizard(0u), seq(5u), usage(0u) { flags[0] = true; flags[1] = false; game[0] = kAurora; game[1] = kHalo; game[2] = kGears; }
    PadHost& Pads() { return pads; }
    const char* Dir() { return dir.c_str(); }
    bool Flag(bool n) { return flags[n]; }
    void ToggleFlag(bool n) { flags[n] = !flags[n]; }
    int GameCount() { return games; }
    u32 GameAt(int i) { return game[i]; }
    const char* GameName(u32 t) { return t == kGears ? "Gears" : ""; }
    void Ask(bool id, const char* now) { asked = true; askedId = id; askNow = now; }
    bool LastKey(unsigned& s, unsigned& u) { s = seq; u = usage; return true; }
    const char* KeyName(unsigned u) { return u == 4u ? "A" : "K??"; }
    void OpenWizard(u32 t) { wizard = t; }
};
static Host g_h; static ProfileScreen g_p; static PadView g_v; static XboxClassicRenderer g_r;
static bool Step(char c = 0) {
    PadKeys k; memset(&k, 0, sizeof(k));
    switch (c) { case 'u': k.up = 1; break; case 'd': k.down = 1; break; case 'l': k.left = 1; break; case 'r': k.right = 1; break;
                 case 'A': k.a = 1; break; case 'B': k.b = 1; break; case 'X': k.x = 1; break; case 'Y': k.y = 1; break; }
    g_h.pads.now += 16; g_h.pads.Feed(); return g_p.Update(g_h, k);
}
static void Wait(int ms) { for (int t = 0; t < ms; t += 16) Step(); }
static void Go(int row) { for (int i = 0; i < 100 && g_p.Cursor() != row; ++i) Step('d'); CHECK(g_p.Cursor() == row); }
static std::string FileOf(u32 title, const char* ext = "") { char p[300]; sprintf(p, "%s\\profiles\\%08X.ini%s", kDir, title, ext); return p; }
static std::string Read(u32 title) { std::string s; char b[512]; size_t n; if (FILE* f = fopen(FileOf(title).c_str(), "rb")) { while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n); fclose(f); } return s; }
static void Write(u32 title, const std::string& s, const char* ext = "") { CreateDirectoryA((std::string(kDir) + "\\profiles").c_str(), NULL); FILE* f = fopen(FileOf(title, ext).c_str(), "wb"); CHECK(f != NULL); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static bool There(u32 title, const char* ext = "") { return GetFileAttributesA(FileOf(title, ext).c_str()) != INVALID_FILE_ATTRIBUTES; }
static void Clean() {
    WIN32_FIND_DATAA fd; const std::string d = std::string(kDir) + "\\profiles\\"; const HANDLE h = FindFirstFileA((d + "*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { DeleteFileA((d + fd.cFileName).c_str()); } while (FindNextFileA(h, &fd));
    FindClose(h);
}

static const PadSkin kSkin = { 0xFFC2EE2Au, 0xFF7FB514u, 0xFF0D1F06u, 0xFFE1FCCDu, 0xFFACE8A2u, 0xD70C3612u, 0xE6051A09u, 0xDC3EC444u, 0x46AFFF8Cu };
struct Painter {
    void operator()(float x, float y, float w, float h) const { g_p.Draw(g_r, g_v, kSkin, g_h, x, y, w, h, 0.26f); }
};
static void Frame(const char* name) {
    const float W = static_cast<float>(g_r.GetWidth()), H = static_cast<float>(g_r.GetHeight()), u = g_r.GetUiScale();
    const float px = g_r.GetSafeMarginX(), py = g_r.GetSafeMarginY(), pw = W - 2 * px, ph = H - 2 * py - 54.0f * u;
    const bool shot = g_shots && (MGetLang() == ML_ES || MGetLang() == ML_DE || MGetLang() == ML_RU);
    g_fakeRaster = shot;
    g_padTextCount = 0;
    g_r.BeginFrame(); g_r.SetOrtho2D(); g_r.SetBlendAlpha(); g_r.DrawRectGrad(0, 0, W, H, 0xFF021004u, 0xFF082B0Bu);
    if (!g_r.Compact()) g_r.DrawBeveledPanel(px, py, pw, ph, 22 * u, 22 * u, kSkin.panelTop, kSkin.panelBot, kSkin.panelEdge, kSkin.panelSheen);
    if (!g_r.Compact()) g_r.DrawTextFitted(px + 28 * u, py + 18 * u, pw - 90 * u, 2.4f * u < 1.45f ? 1.45f : 2.75f * u, 1, kSkin.limeTop, MText(MT_PROF_TITLE));
    float x = px + 20 * u, y = py + 62 * u, w = pw - 40 * u, h = ph - 74 * u;
    const Painter paint;
    if (g_r.Compact()) {
        const CompactBox safe = FlowShot(g_r, kSkin, MText(MT_PROF_TITLE), NULL, 0, 0.26f, paint);
        x = safe.x; y = safe.y; w = safe.w; h = safe.h;
    } else {
        paint(x, y, w, h);
    }
    g_r.EndFrame();
    for (int i = 0; i < g_padTextCount; ++i) {
        const PadTextProbe& a = g_padText[i];
        const bool in = a.x0 >= x - 1.5f && a.x1 <= x + w + 1.5f && a.y0 >= y - 1.5f && a.y1 <= y + h + 1.5f;
        if (a.cut) printf("  cortado %d/%s/%s: %s\n", g_r.GetHeight(), name, MLangCode(MGetLang()), a.text);
        if (!in) printf("  fuera %d/%s/%s: %s (%.0f %.0f %.0f %.0f)\n", g_r.GetHeight(), name, MLangCode(MGetLang()), a.text, a.x0, a.y0, a.x1, a.y1);
        CHECK(!a.cut); CHECK(in);
        for (int j = 0; j < i; ++j) {
            const PadTextProbe& b = g_padText[j];
            const bool hit = a.x0 < b.x1 - 1 && b.x0 < a.x1 - 1 && a.y0 < b.y1 - 1 && b.y0 < a.y1 - 1;
            if (hit) printf("  pisado %d/%s/%s: %s | %s\n", g_r.GetHeight(), name, MLangCode(MGetLang()), a.text, b.text);
            CHECK(!hit);
        }
    }
    if (shot) { char p[300]; sprintf(p, "%s\\%d_%s_%s.bmp", g_shots, g_r.GetHeight(), name, MLangCode(MGetLang())); CHECK(ShotSave(p)); }
}
static void AllLangs(const char* name) {
    static const int kSize[2][2] = { { 1280, 720 }, { 640, 480 } };
    for (int m = 0; m < 2; ++m) {
        g_v.Release(g_r); CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) { MSetLang(l); Frame(name); }
    }
    MSetLang(ML_EN);
}

static std::string SetIn(const std::string& s, const char* sec, const char* key, const char* v, bool ok = true, int cap = TPROF_TEXT_MAX + 1) {
    static char b[TPROF_TEXT_MAX + 1]; strcpy(b, s.c_str()); CHECK(ProfileCfg_Set(b, cap, sec, key, v) == ok); return b;
}
static void TestText() {
    const std::string a = "; nota\r\nversion=1\r\nname=Halo\r\n\r\n[pads]\r\n# mia\r\nbutton.a = b\r\nrara=9\r\n\r\n[045e:02ff]\r\nbutton.x=y\r\n";
    CHECK(SetIn(a, "[pads]", "button.a", "x") == "; nota\r\nversion=1\r\nname=Halo\r\n\r\n[pads]\r\n# mia\r\nbutton.a=x\nrara=9\r\n\r\n[045e:02ff]\r\nbutton.x=y\r\n");
    CHECK(SetIn(a, "[pads]", "button.b", "x") == "; nota\r\nversion=1\r\nname=Halo\r\n\r\n[pads]\r\n# mia\r\nbutton.a = b\r\nrara=9\r\nbutton.b=x\n\r\n[045e:02ff]\r\nbutton.x=y\r\n");
    CHECK(SetIn(a, "[045E:02FF]", "button.x", NULL) == "; nota\r\nversion=1\r\nname=Halo\r\n\r\n[pads]\r\n# mia\r\nbutton.a = b\r\nrara=9\r\n\r\n");
    CHECK(SetIn(a, "[pads]", "button.a", NULL).find("[pads]\r\n# mia\r\nrara=9") != std::string::npos);
    CHECK(SetIn(a, "", "name", "Reach").find("version=1\r\nname=Reach\n\r\n[pads]") != std::string::npos);
    CHECK(SetIn(a, "[kbm]", "smoothing", NULL) == a);
    CHECK(SetIn("", "[pads]", "button.a", "b") == "[pads]\nbutton.a=b\n");
    CHECK(SetIn("[pads]", "[pads]", "button.a", "b") == "[pads]\nbutton.a=b\n");
    CHECK(SetIn("[pads]\nbutton.b=x", "", "name", "Z") == "name=Z\n[pads]\nbutton.b=x");
    CHECK(SetIn("\xEF\xBB\xBF[pads]\n", "", "name", "Z") == "\xEF\xBB\xBFname=Z\n[pads]\n");
    CHECK(SetIn("[pads]   ; todos\nbutton.a=b\n", "[pads]", "button.a", "x") == "[pads]   ; todos\nbutton.a=x\n");
    CHECK(SetIn("[045e:02ff] # uno\nbutton.x=y\n", "[045E:02FF]", "button.y", "a") == "[045e:02ff] # uno\nbutton.x=y\nbutton.y=a\n");
    // Repetida en dos secciones iguales: antes ganaba la ultima y ahora hay una sola.
    const std::string d = SetIn("[pads]\nbutton.a=b\n[kbm]\ndeadzone=1\n[pads]\nbutton.a=x\nbutton.y=a\n", "[pads]", "button.a", "lb");
    CHECK(d == "[pads]\nbutton.a=lb\n[kbm]\ndeadzone=1\n[pads]\nbutton.y=a\n");
    // Poner y quitar no hace crecer el archivo.
    std::string g = "version=1\nname=Z\n"; for (int i = 0; i < 50; ++i) { g = SetIn(g, "[type:guitar]", "button.a", "b"); g = SetIn(g, "[type:guitar]", "button.a", NULL); } CHECK(g.size() < 20u);
    CHECK(SetIn("name=Z\n", "[pads]", "button.a", "b", false, 20) == "name=Z\n");
    // Cada clave que ofrece el editor la entiende el plugin, con sus extremos.
    TitleProfile p; std::string all = "version=1\n"; char n[16]; int keys = 1;
    for (int i = 0; TitleProfile_PadKey(i); ++i, ++keys) { const ProfileKey* k = TitleProfile_PadKey(i); sprintf(n, "%d", i & 1 ? k->hi : k->lo); all = SetIn(all, "[type:wheel]", k->name, n); }
    for (int i = 0; TitleProfile_KbmKey(i); ++i, ++keys) { const ProfileKey* k = TitleProfile_KbmKey(i); sprintf(n, "%d", i & 1 ? k->hi : k->lo); all = SetIn(all, "[kbm]", k->name, n);
        CHECK(TitleProfile_Parse(all.c_str(), static_cast<u32>(all.size()), p) && p.errors == 0 && TitleProfile_KbmValue(p, i) == (i & 1 ? k->hi : k->lo)); }
    CHECK(p.lines == keys + 2 && TitleProfile_KbmValue(p, 12) == -1);
    char nm[160]; strcpy(nm, "  \tA\nB  "); ProfileCfg_CleanName(nm); CHECK(strcmp(nm, "A B") == 0);
    std::string cyr; for (int i = 0; i < 30; ++i) cyr += "\xD0\x96"; strcpy(nm, cyr.c_str()); ProfileCfg_CleanName(nm); CHECK(strlen(nm) == 38u);
    CHECK(ProfileCfg_ParseId("4d5307e6") == kHalo && ProfileCfg_ParseId(" 0x4D5307E6 ") == kHalo && ProfileCfg_ParseId("4D5307E") == 0u && ProfileCfg_ParseId("4D5307E6F") == 0u && ProfileCfg_ParseId("4D5307G6") == 0u);
}

// Lo que da el plugin dentro del juego con ese archivo, visto por XInput.
static short Xv(short v) { const int m = v < 0 ? -v : v; if (m <= XV_STICK_DEADZONE) return 0; int o = (m - XV_STICK_DEADZONE) * 32767 / (32767 - XV_STICK_DEADZONE); if (o > 32767) o = 32767; return static_cast<short>(v < 0 ? -o : o); }
static void SameAsPlugin(u32 title) {
    TitleProfile_Init(kDir); CHECK(TitleProfile_Tick(title, true));
    HidPadState st; u8 d[9]; g_h.pads.Bytes(d);
    const Rep keep = g_h.pads.rep; Rep zero = kRest;
    for (int i = 0; i < 40; ++i) {      // en reposo hasta que pase el margen del cambio
        g_h.pads.rep = zero; u8 z[9]; g_h.pads.Bytes(z); memset(&st, 0, sizeof(st)); Hid_DecodeGamepad(g_h.pads.info, z, 9, st); TitleProfile_Chain(TPROF_USB, 0, 0x55, g_h.pads.info, z, 9, st); Sleep(8);
    }
    g_h.pads.rep = keep;
    memset(&st, 0, sizeof(st)); Hid_DecodeGamepad(g_h.pads.info, d, 9, st); TitleProfile_Chain(TPROF_USB, 0, 0x55, g_h.pads.info, d, 9, st);
    Step();
    const PadArtState& o = g_p.Preview();
    CHECK(o.buttons == st.buttons && o.lt == st.leftTrigger && o.rt == st.rightTrigger);
    CHECK(o.lx == Xv(st.leftX) && o.ly == Xv(st.leftY) && o.rx == Xv(st.rightX) && o.ry == Xv(st.rightY));
    TitleProfile_Shutdown();
}

static void TestFlow() {
    typedef ProfileScreen P;
    Clean(); g_p.Open(g_h); Wait(300); CHECK(g_p.Count() == 0 && g_p.Cursor() == P::ROW_NEW); AllLangs("lista_vacia");
    Go(P::ROW_ENABLE); Step('A'); CHECK(!g_h.flags[0]); Step('r'); CHECK(g_h.flags[0]); Go(P::ROW_NOTICE); Step('A'); CHECK(g_h.flags[1]); Step('Y'); Step('X'); CHECK(g_p.Where() == P::MODE_LIST);
    // Crear: el ultimo juego esta el primero, y se pide el nombre porque no se sabe.
    Go(P::ROW_NEW); Step('A'); CHECK(g_p.Where() == P::MODE_PICK && g_p.Rows(g_h) == 4); AllLangs("elegir"); Step('B'); CHECK(g_p.Where() == P::MODE_LIST && !There(kHalo));
    Step('A'); CHECK(g_p.Cursor() == 1); Step('A'); CHECK(g_p.Where() == P::MODE_EDIT && g_p.Title() == kHalo && g_h.asked && !g_h.askedId && Read(kHalo) == "version=1\nname=\n");
    g_p.Typed(g_h, "Halo 3", false); Wait(1300); CHECK(Read(kHalo) == "version=1\nname=Halo 3\n"); AllLangs("editor_vacio");
    // Cada valor de los mandos: sube, baja, se queda en sus limites y X lo devuelve.
    for (int i = 0; i < TPV_COUNT; ++i) {
        Go(P::EROW_FIRST + i); const ProfileKey* k = TitleProfile_PadKey(i);
        Step('r'); CHECK(g_p.Profile().count == 1 && (g_p.Profile().sec[0].t.set >> i & 1u));
        if (k->hi > 2u) { for (int j = 0; j < 40; ++j) Step('r'); CHECK(g_p.Profile().sec[0].t.val[i] == k->hi); for (int j = 0; j < 40; ++j) Step('l'); CHECK(g_p.Profile().sec[0].t.val[i] == k->lo); Step('X'); }
        else { for (int j = 0; j < k->hi + 1; ++j) Step('A'); }
        CHECK(g_p.Profile().count == 0);
    }
    Go(P::EROW_FIRST + TPV_DEAD_L); for (int j = 0; j < 4; ++j) Step('r'); CHECK(g_p.Profile().sec[0].t.val[TPV_DEAD_L] == 20);
    Go(P::EROW_FIRST + TPV_CURVE_R); Step('r'); Step('r'); Go(P::EROW_FIRST + TPV_INV_RY); Step('r'); Step('r'); Go(P::EROW_FIRST + TPV_RT_FULL); for (int j = 0; j < 8; ++j) Step('l');
    CHECK(g_p.Profile().sec[0].t.val[TPV_CURVE_R] == 1 && g_p.Profile().sec[0].t.val[TPV_INV_RY] == 1 && g_p.Profile().sec[0].t.val[TPV_RT_FULL] == 60);
    AllLangs("editor_valores");
    // Botones: global, cada uno, ninguno.
    const int b = P::EROW_FIRST + TPV_COUNT; Go(b); Step('r'); Step('r'); CHECK(g_p.Profile().sec[0].t.map[KBM_A] == KBM_B + 1); Go(b + 1); Step('l'); CHECK(g_p.Profile().sec[0].t.map[KBM_B] == TPROF_NONE); Step('r'); CHECK(g_p.Profile().sec[0].t.map[KBM_B] == 0);
    Step('l'); Go(b + KBM_X); for (int j = 0; j < 8; ++j) Step('r'); CHECK(g_p.Profile().sec[0].t.map[KBM_X] == KBM_RT + 1); Go(b + KBM_LT); Step('r'); AllLangs("editor_botones");
    // Se guarda solo y la vista previa es lo del plugin, con varios informes.
    Wait(1300); CHECK(Read(kHalo).find("deadzone.left=20\n") != std::string::npos && Read(kHalo).find("button.b=none\n") != std::string::npos);
    static const Rep kTry[5] = { { 0x0F, 8, { 200, 90, 250, 100, 90, 10 } }, { 0x31, 2, { 128, 160, 60, 0, 255, 200 } }, { 0, 8, { 255, 255, 0, 130, 0, 0 } }, { 0xC5, 5, { 140, 128, 100, 255, 120, 128 } }, { 0x02, 0, { 0, 128, 255, 40, 240, 90 } } };
    for (int i = 0; i < 5; ++i) { g_h.pads.rep = kTry[i]; Step(); SameAsPlugin(kHalo); }
    g_h.pads.rep = kTry[0]; Step(); AllLangs("vista_previa");
    // Prueba: los botones no mueven el menu; B mantenido (boton 1 del mando) acaba.
    g_h.pads.rep = kRest; Step(); const int row = g_p.Cursor(); Step('Y'); CHECK(g_p.Testing() && g_p.Prompt('A') == MT_COUNT); Step('d'); Step('A'); Step('B'); CHECK(g_p.Testing() && g_p.Cursor() == row);
    g_h.pads.rep.btn = 0x9; g_h.pads.rep.ax[0] = 230; Wait(300); AllLangs("prueba");
    u32 bB = 0; for (int i = 0; i < 13 && !bB; ++i) { g_h.pads.rep = kRest; g_h.pads.rep.btn = 1u << i; g_h.pads.Feed(); if (g_h.pads.out.buttons == 0x2000u) bB = 1u << i; } CHECK(bB != 0u);
    g_h.pads.rep.btn = bB; Wait(500); CHECK(g_p.Testing()); g_h.pads.rep = kRest; Wait(64); g_h.pads.rep.btn = bB; Wait(1100); CHECK(!g_p.Testing() && g_p.Where() == P::MODE_EDIT); g_h.pads.rep = kRest; Wait(500);
    Step('Y'); CHECK(g_p.Testing()); g_h.pads.gone = true; Wait(1000); CHECK(!g_p.Testing()); AllLangs("sin_mando"); g_h.pads.gone = false; Wait(1000);
    Step('Y'); Wait(31000); CHECK(!g_p.Testing()); Wait(500);
    // Secciones: tipos, el mando conectado, teclado; los del tipo heredan los botones.
    Go(P::EROW_SECTION); Step('r'); Step('r'); Go(b); AllLangs("editor_guitarra"); CHECK(g_p.Profile().count == 1);
    Step('l'); CHECK(g_p.Profile().count == 2 && g_p.Profile().sec[1].kind == TPS_TYPE && g_p.Profile().sec[1].cls == 1); Step('X'); CHECK(g_p.Profile().count == 1);
    Go(P::EROW_SECTION); for (int j = 0; j < 4; ++j) Step('r'); Go(P::EROW_FIRST + TPV_DEAD_L); Wait(500); AllLangs("editor_mando"); Step('r');
    CHECK(g_p.Profile().count == 2 && g_p.Profile().sec[1].vid == 0x1234 && g_p.Profile().sec[1].t.val[0] == 25);     // sigue desde lo heredado
    Go(P::EROW_SECTION); Step('r'); CHECK(g_p.Prompt('Y') == MT_COUNT); AllLangs("editor_teclado");
    Go(P::EROW_FIRST); Step('r'); Go(P::EROW_FIRST + 2); Step('l'); Go(P::EROW_FIRST + 8); Step('r'); Step('r'); Go(P::EROW_FIRST + 9); Step('r');
    CHECK(TitleProfile_KbmValue(g_p.Profile(), 0) == 55 && g_p.Profile().mouseCurve == 75 && TitleProfile_KbmValue(g_p.Profile(), 8) == 1 && TitleProfile_KbmValue(g_p.Profile(), 9) == 110);
    AllLangs("teclado_valores");
    // Captura de tecla: la que sea B del mando virtual no la cancela.
    const int key = P::EROW_FIRST + 12; Go(key); Step('A'); Step(); AllLangs("teclado_captura"); Step('B'); g_h.seq++; g_h.usage = 4; Step(); CHECK(g_p.Profile().kbm.keyMap[KBM_A] == 4 && g_p.Profile().kbmMask.keyMap[KBM_A]); Wait(500);
    Step('A'); Step('B'); Wait(250); g_h.seq++; g_h.usage = 9; Wait(300); CHECK(g_p.Profile().kbm.keyMap[KBM_A] == 4);
    Step('A'); g_h.seq++; g_h.usage = 0; Step(); Wait(8300); CHECK(g_p.Profile().kbm.keyMap[KBM_A] == 4); Wait(300);
    Go(key + 1); Step('r'); CHECK(g_p.Profile().kbmMask.keyMap[KBM_B] && g_p.Profile().kbm.keyMap[KBM_B] == 0); Step('r'); CHECK(!g_p.Profile().kbmMask.keyMap[KBM_B]);
    const int mouse = key + 2 * KBM_ACTION_COUNT; Go(mouse + KBM_M_RT); for (int j = 0; j < 2; ++j) Step('r'); CHECK(g_p.Profile().kbm.mouseMap[KBM_M_RT] == 1); AllLangs("teclado_raton"); Step('l'); Step('l'); Step('l'); CHECK(g_p.Profile().kbm.mouseMap[KBM_M_RT] == 5);
    CHECK(g_p.Rows(g_h) == mouse + KBM_MOUSE_ACTION_COUNT);
    // Todas las etiquetas del teclado y del mando caben en todos los idiomas.
    for (int r2 = P::EROW_FIRST + 7; r2 < g_p.Rows(g_h); r2 += 8) { Go(r2); AllLangs("filas_teclado"); }
    Go(P::EROW_SECTION); Step('r'); for (int r2 = P::EROW_FIRST + 5; r2 < g_p.Rows(g_h); r2 += 8) { Go(r2); AllLangs("filas_mando"); }
    // Asistente para este juego: antes guarda, y al volver sigue donde estaba.
    Go(P::EROW_FIRST + TPV_COUNT + TPROF_SOURCES); Step('A'); CHECK(g_h.wizard == kHalo); g_p.Resume(g_h); CHECK(g_p.Where() == P::MODE_EDIT && g_p.Title() == kHalo); Wait(300);
    Step('B'); CHECK(g_p.Where() == P::MODE_LIST && g_p.Count() == 1 && g_p.Cursor() == P::ROW_FIRST && Read(kHalo).find("[kbm]") != std::string::npos);
    { TitleProfile p; const std::string s = Read(kHalo); CHECK(TitleProfile_Parse(s.c_str(), static_cast<u32>(s.size()), p) && p.errors == 0 && strcmp(p.name, "Halo 3") == 0); }
    // Copiar: el nombre es el del otro juego, y sobre uno que existe pregunta.
    Step('X'); CHECK(g_p.Where() == P::MODE_PICK); Go(1); Step('A'); CHECK(g_p.Where() == P::MODE_PICK); Go(2); Step('A'); CHECK(g_p.Where() == P::MODE_EDIT && g_p.Title() == kGears); Step('B'); Wait(300); Step('B');
    CHECK(Read(kGears).find("name=Gears\n") != std::string::npos && Read(kGears).size() == Read(kHalo).size() - 1u);
    CHECK(g_p.Count() == 2 && g_p.Where() == P::MODE_LIST);
    { std::string s = Read(kGears); s += "\n[type:drums]\nbutton.a=b\nnada=1\n"; Write(kGears, s); }
    g_p.Open(g_h); Wait(300); AllLangs("lista"); Go(P::ROW_FIRST + 1); CHECK(g_p.Title() == kHalo); Step('X'); Go(2); Step('A'); CHECK(g_p.Where() == P::MODE_PICK && Read(kGears).find("drums") != std::string::npos); AllLangs("copiar_encima"); Step('A'); CHECK(g_p.Where() == P::MODE_EDIT && Read(kGears).find("drums") == std::string::npos && Read(kGears).find("name=Gears\n") != std::string::npos); Step('B'); Wait(300); Step('B');
    // Un ID escrito a mano; el malo no crea nada y el que ya existe se abre.
    Go(P::ROW_NEW); Step('A'); Go(3); g_h.asked = false; Step('A'); CHECK(g_h.asked && g_h.askedId); g_p.Typed(g_h, "HOLA", true); CHECK(g_p.Where() == P::MODE_PICK && g_h.pads.toast == MText(MT_PROF_ID_HINT)); Wait(400);
    g_p.Typed(g_h, "415607d1", true); CHECK(g_p.Where() == P::MODE_EDIT && There(0x415607D1u)); g_p.Typed(g_h, "Un nombre de treinta letras 12", false); AllLangs("nombre_largo"); Wait(400); Step('B');
    CHECK(g_p.Count() == 3); AllLangs("lista_tres");
    // Borrar pide confirmacion y moverse la cancela.
    Go(P::ROW_FIRST + 2); CHECK(g_p.Title() == 0x415607D1u); Step('Y'); AllLangs("borrar"); Step('u'); Step('d'); Step('Y'); CHECK(There(0x415607D1u)); Step('Y'); CHECK(!There(0x415607D1u) && g_p.Count() == 2 && g_h.pads.toast == MText(MT_PERIPH_DELETED));
}
static void TestFiles() {
    typedef ProfileScreen P;
    Clean();
    Write(kHalo, "basura sin nada\n"); Write(kGears, std::string("[pads]\nbutton.a=b\n\0x", 21)); Write(0x415607D1u, std::string(9000, ';')); Write(0x41560817u, "name=Vuelve\n[pads]\nbutton.a=b\n", ".old");
    { FILE* f = fopen((std::string(kDir) + "\\profiles\\notas.txt").c_str(), "wb"); if (f) fclose(f); f = fopen((std::string(kDir) + "\\profiles\\ZZZZZZZZ.ini").c_str(), "wb"); if (f) fclose(f); }
    g_p.Open(g_h); Wait(300); CHECK(g_p.Count() == 4); CHECK(There(0x41560817u) && !There(0x41560817u, ".old"));
    int bad = 0; for (int i = 0; i < 4; ++i) { Go(P::ROW_FIRST + i); Step('A'); if (g_p.Where() == P::MODE_LIST) { ++bad; CHECK(g_h.pads.toast == MText(MT_PROF_DAMAGED)); Step('X'); CHECK(g_p.Where() == P::MODE_LIST); } else { Step('B'); Wait(300); } }
    CHECK(bad == 3); Go(P::ROW_FIRST + 3); AllLangs("danado"); CHECK(Read(0x415607D1u).size() == 9000u);
    // Lleno: no cabe y el archivo no cambia.
    Clean(); std::string full = "name=Lleno\n[pads]\nbutton.a=b\n"; full += std::string(8190 - full.size(), ';') + "\n"; Write(kHalo, full); g_p.Open(g_h); Wait(300); Step('A'); Go(P::EROW_FIRST); Step('r'); CHECK(g_h.pads.toast == MText(MT_PROF_FULL)); Wait(1200); CHECK(Read(kHalo) == full); Step('B');
    // Doce secciones: la decimotercera se rechaza en vez de perderse.
    std::string many = "name=Muchas\n"; for (int i = 0; i < 12; ++i) { char s[40]; sprintf(s, "[1111:%04X]\nbutton.a=b\n", i + 1); many += s; } Write(kHalo, many); g_p.Open(g_h); Wait(300); Step('A'); Go(P::EROW_FIRST); g_h.pads.toast = ""; Step('r'); CHECK(g_h.pads.toast == MText(MT_PROF_FULL) && g_p.Profile().count == 12); Go(P::EROW_SECTION); for (int j = 0; j < 7; ++j) Step('r'); Go(P::EROW_FIRST); Step('r'); CHECK(g_p.Profile().count == 12 && g_p.Profile().errors == 0); Step('B');
    // Muchos perfiles y muchos juegos.
    Clean(); for (int i = 0; i < 140; ++i) { char s[60]; sprintf(s, "name=Juego %03d\n", i); Write(0x41560000u + i, s); } g_p.Open(g_h); CHECK(g_p.Count() == 128); Wait(300); Step('u'); Step('u'); Step('u'); Step('u'); AllLangs("lista_larga"); Clean();
    // Disco que no deja escribir: avisa, y no se sale a la primera con cambios.
    Write(kHalo, "name=Halo\n"); g_p.Open(g_h); Wait(300); Step('A'); Go(P::EROW_FIRST); Step('r'); g_h.dir = "build\\host_msvc\\no\\existe"; g_h.pads.toast = ""; Step('B'); CHECK(g_p.Where() == P::MODE_EDIT && g_h.pads.toast == MText(MT_M_WRITE_FAIL)); g_h.dir = kDir; Step('B'); CHECK(g_p.Where() == P::MODE_LIST && Read(kHalo).find("deadzone.left=5") != std::string::npos);
}
int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL);
    HidDeviceInfo& i = g_h.pads.info; CHECK(Hid_ParseReportDescriptor(kDesc, sizeof(kDesc), i)); i.vid = 0x1234; i.pid = 0x5678; g_h.pads.players[0] = 0;
    PadModes_Init(kDir); PadMap_Init(kDir); PadMap_Reset(); MSetLang(ML_EN);
    TestText(); TestFlow(); TestFiles();
    g_v.Release(g_r); g_r.Shutdown(); CHECK(g_fakeTextures == 0);
    Clean(); RemoveDirectoryA((std::string(kDir) + "\\profiles").c_str()); PadMap_Reset(); remove((std::string(kDir) + "\\mappings\\seen.txt").c_str()); RemoveDirectoryA((std::string(kDir) + "\\mappings").c_str()); RemoveDirectoryA(kDir);
    return Finish("test_profile_screen");
}
