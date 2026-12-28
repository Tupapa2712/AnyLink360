// SPDX-License-Identifier: GPL-3.0-or-later
// Pantallas del probador y del asistente, con el mapeo del plugin de verdad detras: recorrido
// completo, guardado, borrado, exportacion, desconexion, y que ningun texto se corte ni se pise
// en los 7 idiomas a 1280x720 y 640x480. Con un segundo argumento guarda ahi las capturas.
#include "x12a_test.h"
#include <string>
#include "screen_shot.h"
#include "pad_screen.h"
#include "i18n.h"
#include "flow_shot.h"
#include "src/pad_modes.h"
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
static const char* const kDir = "build\\host_msvc\\test_pad_screen_dir";
static const char* g_shots = NULL;
static const u8 kDesc[] = { 0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,
    0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x33,0x09,0x34,0x09,0x35,0x75,0x08,0x95,0x06,0x81,0x02,0xC0 };
struct Rep { u32 btn; u8 hat; u8 ax[6]; };
static const Rep kRest = { 0, 8, { 128, 128, 128, 0, 0, 128 } };
static Rep Btn(u32 b) { Rep r = kRest; r.btn = b; return r; }
static Rep Hat(u8 h) { Rep r = kRest; r.hat = h; return r; }
static Rep Ax(int a, u8 v) { Rep r = kRest; r.ax[a] = v; return r; }

class Host : public PadHost {
public:
    HidDeviceInfo info; u8 players[24]; HidPadState out; Rep rep; bool silent; unsigned now; std::string toast, file, xml, fresh;
    PadArtState p1; bool hasP1; u8 p1sub; int titles;
    Host() : rep(kRest), silent(false), now(1000), hasP1(false), p1sub(1), titles(1) { memset(&info, 0, sizeof(info)); memset(players, 0xFF, 24); memset(&out, 0, sizeof(out)); memset(&p1, 0, sizeof(p1)); }
    void Feed() {
        if (silent) return;
        u8 d[9] = { static_cast<u8>(rep.btn), static_cast<u8>(rep.btn >> 8), rep.hat }; memcpy(d + 3, rep.ax, 6);
        memset(&out, 0, sizeof(out)); Hid_DecodeGamepad(info, d, 9, out); PadMap_Apply(1, 0, 0x55, info, d, 9, out);
        char n[24]; PadMap_Tick(n);
    }
    bool QueryPad(int i, u32 t, AnyLinkPadMapInfo& o) { memset(&o, 0, sizeof(o)); o.value = t; return PadOp(ANYLINK_PADMAP_QUERY, static_cast<u32>(i), o); }
    bool PadOp(u32 op, u32 a, AnyLinkPadMapInfo& io) { io.magic = ANYLINK_PADMAP_REQUEST_MAGIC; io.structSize = sizeof(io); return PadMap_Ipc(op, a, players, &io) != 0; }
    bool ReadPlayer(int p, PadArtState& s, PadArtDevice& d) {
        if (p == 1 && hasP1) { s = p1; d.vid = 0x045E; d.pid = 0x028E; d.xinputSubtype = p1sub; return true; }
        if (p != 0 || (players[0] != 0 && players[0] != 0xFE)) return false;
        s.buttons = out.buttons & ~0x0400u; s.lt = out.leftTrigger; s.rt = out.rightTrigger; s.lx = out.leftX; s.ly = out.leftY; s.rx = out.rightX; s.ry = out.rightY; d.vid = info.vid; d.pid = info.pid; return true;
    }
    const char* PlayerName(int p) { return p == 0 ? "Twin USB Gamepad" : ""; }
    bool NewDevice(char* o, int cap) { strncpy(o, fresh.c_str(), cap - 1); o[cap - 1] = 0; return !fresh.empty(); }
    unsigned NowMs() { return now; }
    void Toast(const char* t) { toast = t; }
    int TitleCount() { return titles; }
    u32 TitleAt(int) { return 0x4D5307E6u; }
    bool SaveExport(const char* f, const char* t, int len, char* shown, int cap) { file = f; xml.assign(t, len); _snprintf(shown, cap - 1, "Hdd1:\\Apps\\AnyLink 360\\export\\%s", f); return true; }
};
static Host g_h; static PadWizardScreen g_w; static PadTester g_t; static PadView g_v; static XboxClassicRenderer g_r;
static PadKeys Key(char c) { PadKeys k; memset(&k, 0, sizeof(k)); switch (c) { case 'u': k.up = 1; break; case 'd': k.down = 1; break; case 'l': k.left = 1; break; case 'r': k.right = 1; break; case 'A': k.a = 1; break; case 'B': k.b = 1; break; } return k; }
static bool Step(char c = 0) { g_h.now += 16; g_h.Feed(); return g_w.Update(g_h, Key(c), 16); }
static void Wait(int ms) { for (int t = 0; t < ms; t += 16) Step(); }
static void Go(int row) { while (g_w.Cursor() != row) Step('d'); }
static void Hold(const Rep& r, int ms) { g_h.rep = r; Wait(ms); g_h.rep = kRest; Wait(64); }
static void Fresh() { PadMap_Reset(); g_h.rep = kRest; g_h.Feed(); }

static const PadSkin kSkin = { 0xFFC2EE2Au, 0xFF7FB514u, 0xFF0D1F06u, 0xFFE1FCCDu, 0xFFACE8A2u, 0xD70C3612u, 0xE6051A09u, 0xDC3EC444u, 0x46AFFF8Cu };
// El mismo hueco que da RenderSubmenuLayer a una pantalla a todo el ancho.
struct Painter {
    int what;
    void operator()(float x, float y, float w, float h) const {
        if (what == 0) g_t.Draw(g_r, g_v, kSkin, 0, g_t.Online(), g_h.PlayerName(0), x, y, w, h, 0.26f);
        else g_w.Draw(g_r, g_v, kSkin, g_h, x, y, w, h, 0.26f);
    }
};
static void Frame(int what, const char* name) {
    const float W = static_cast<float>(g_r.GetWidth()), H = static_cast<float>(g_r.GetHeight()), u = g_r.GetUiScale();
    const float px = g_r.GetSafeMarginX(), py = g_r.GetSafeMarginY(), pw = W - 2 * px, ph = H - 2 * py - 54.0f * u;
    const bool shot = g_shots && (MGetLang() == ML_ES || (MGetLang() == ML_DE && H < 700));
    g_fakeRaster = shot;
    g_padTextCount = 0;
    g_r.BeginFrame(); g_r.SetOrtho2D(); g_r.SetBlendAlpha(); g_r.DrawRectGrad(0, 0, W, H, 0xFF021004u, 0xFF082B0Bu);
    if (!g_r.Compact()) g_r.DrawBeveledPanel(px, py, pw, ph, 22 * u, 22 * u, kSkin.panelTop, kSkin.panelBot, kSkin.panelEdge, kSkin.panelSheen);
    if (!g_r.Compact()) g_r.DrawTextFitted(px + 28 * u, py + 18 * u, pw - 90 * u, 2.4f * u < 1.45f ? 1.45f : 2.75f * u, 1, kSkin.limeTop, MText(what == 0 ? MT_TESTER_TITLE : MT_PADWIZ_TITLE));
    float x = px + 20 * u, y = py + (what == 0 ? 92 : 62) * u, w = pw - 40 * u, h = ph - (what == 0 ? 92 + 48 : 62 + 12) * u;
    const Painter paint = { what };
    if (g_r.Compact()) {
        const CompactBox safe = FlowShot(g_r, kSkin, MText(what == 0 ? MT_TESTER_TITLE : MT_PADWIZ_TITLE), NULL, 0, 0.26f, paint);
        x = safe.x; y = safe.y; w = safe.w; h = safe.h;
    } else {
        paint(x, y, w, h);
    }
    g_r.EndFrame();
    for (int i = 0; i < g_padTextCount; ++i) {
        const PadTextProbe& a = g_padText[i];
        const bool in = a.x0 >= x - 1.5f && a.x1 <= x + w + 1.5f && a.y0 >= y - 1.5f && a.y1 <= y + h + 1.5f;
        if (a.cut) printf("  cortado %s/%s: %s\n", name, MLangCode(MGetLang()), a.text);
        if (!in) printf("  fuera %s/%s: %s (%.0f %.0f %.0f %.0f)\n", name, MLangCode(MGetLang()), a.text, a.x0, a.y0, a.x1, a.y1);
        CHECK(!a.cut); CHECK(in);
        for (int j = 0; j < i; ++j) {
            const PadTextProbe& b = g_padText[j];
            const bool hit = a.x0 < b.x1 - 1 && b.x0 < a.x1 - 1 && a.y0 < b.y1 - 1 && b.y0 < a.y1 - 1;
            if (hit) printf("  pisado %s/%s: %s | %s\n", name, MLangCode(MGetLang()), a.text, b.text);
            CHECK(!hit);
        }
    }
    if (shot) { char p[300]; sprintf(p, "%s\\%d_%s_%s.bmp", g_shots, g_r.GetHeight(), name, MLangCode(MGetLang())); CHECK(ShotSave(p)); }
}
static void AllLangs(int what, const char* name) {
    static const int kSize[2][2] = { { 1280, 720 }, { 640, 480 } };
    for (int m = 0; m < 2; ++m) {
        g_v.Release(g_r); CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) { MSetLang(l); Frame(what, name); }
    }
    MSetLang(ML_EN);
}

static void TestTester() {
    Fresh(); g_t.Open(); g_t.Update(g_h, 0); g_h.now += 16; g_h.Feed(); g_t.Update(g_h, 0);
    for (int i = 0; i < 40; ++i) { g_h.now += 16; g_h.rep = Ax(0, static_cast<u8>(40 + i * 4)); g_h.Feed(); g_t.Update(g_h, 0); }
    g_h.rep = Ax(1, 0); g_h.rep.btn = 0x1041; g_h.rep.hat = 0; g_h.Feed(); g_t.Update(g_h, 0);
    CHECK(g_t.Online() && g_t.OwnsGuide() && g_t.State().ly == 32767);
    AllLangs(0, "probador");
    g_t.Update(g_h, 1); CHECK(!g_t.Online() && !g_t.OwnsGuide()); AllLangs(0, "probador_sin_mando");
    // [DIAG-NEWDEV]: lo enchufado que no esta en las tablas, con el texto mas largo que admite.
    g_h.fresh = "1234:5678 rev=0x0105 clase=0x00/0x00/0x00; interfaz 0.0 0x03/0x00/0x00 0x81/int/32 0x02/int/32; interfaz 1.0 0x03/0x01/0x01 0x83/int/16 0x04/int/16 ... - HID sin reclamar: si es un mando, prueba hid_generic=1";
    CHECK(g_h.fresh.size() < 220); g_h.now += 1000; g_t.Update(g_h, 1); AllLangs(0, "probador_nuevo");
    g_h.hasP1 = true; g_h.now += 1000; g_t.Update(g_h, 1); AllLangs(0, "probador_nuevo_xinput"); g_h.hasP1 = false; g_h.fresh = ""; g_h.now += 1000; g_t.Update(g_h, 1);
    g_h.hasP1 = true; g_h.p1.buttons = 0x9000; g_t.Update(g_h, 1); CHECK(g_t.Online() && g_t.Art() == PAD_ART_XBOX360); AllLangs(0, "probador_xinput");
    g_h.p1sub = 7; g_t.Update(g_h, 1); CHECK(g_t.Art() == PAD_ART_GUITAR); g_h.hasP1 = false; g_h.p1sub = 1; memset(&g_h.p1, 0, sizeof(g_h.p1));
    g_h.rep = kRest;
}
static void Answer() {
    for (int i = 0; i < 4; ++i) Hold(Btn(1u << (3 - i)), 120);
    Hold(Hat(0), 120); Hold(Hat(4), 120); Hold(Hat(6), 120); Hold(Hat(2), 120);
    Hold(Btn(16), 120); Hold(Btn(32), 120); Hold(Ax(3, 255), 120); Hold(Ax(4, 255), 120);
}
static void TestWizard() {
    Fresh(); g_w.Open(g_h); Wait(500); AllLangs(1, "inicio");
    Go(PadWizardScreen::ROW_EXPORT); Step('A'); CHECK(g_h.toast == MText(MT_PADWIZ_EXP_NO_MAP) && g_h.xml.empty());
    Go(PadWizardScreen::ROW_START); Step('A'); CHECK(g_w.Running()); AllLangs(1, "reposo");
    Wait(900); CHECK(g_w.Wizard().Phase() == PADWIZ_ASK); AllLangs(1, "paso_a");
    Answer(); CHECK(g_w.Wizard().Target() == PT_LS_UP);
    g_h.rep = Btn(8); Wait(200); g_h.rep = kRest; Wait(64); CHECK(g_w.Wizard().UsedBy() == PT_A); AllLangs(1, "repetido");
    Hold(Ax(1, 0), 120); Hold(Ax(0, 0), 120);
    // Otro mando: X salta, Y vuelve; mantenerlo pulsado no repite.
    CHECK(g_w.Wizard().Target() == PT_LTHUMB); g_h.hasP1 = true; Wait(32); g_h.p1.buttons = 0x4000; Wait(300); CHECK(g_w.Wizard().Target() == PT_RS_UP); g_h.p1.buttons = 0; Wait(32); g_h.p1.buttons = 0x8000; Wait(32); CHECK(g_w.Wizard().Target() == PT_LTHUMB); g_h.p1.buttons = 0; Wait(32);
    Hold(Btn(1024), 120); Hold(Ax(5, 0), 120); Hold(Ax(2, 0), 120); Hold(Btn(2048), 120); Hold(Btn(512), 120); Hold(Btn(256), 120);
    CHECK(g_w.Wizard().Target() == PT_HOTKEY); AllLangs(1, "guia"); Hold(Btn(768), 120); CHECK(g_w.Wizard().Phase() == PADWIZ_REVIEW); AllLangs(1, "final");
    g_h.p1.buttons = 0x1000; Wait(32); g_h.p1.buttons = 0; CHECK(!g_w.Running() && g_h.toast == MText(MT_PADWIZ_SAVED)); g_h.hasP1 = false;
    g_h.rep = Btn(8); g_h.Feed(); CHECK(g_h.out.buttons == 0x1000); g_h.rep = Btn(768); g_h.Feed(); CHECK(g_h.out.buttons == 0x0400); g_h.rep = kRest;
    Wait(900); AllLangs(1, "guardado");
    Go(PadWizardScreen::ROW_EXPORT); Step('A'); CHECK(g_h.file == "1234_5678_es_input.cfg" && g_h.xml.find("<input name=\"b\" type=\"button\" id=\"3\"") != std::string::npos);
    // Para un juego y solo este mando: copia lo comun y anade su seccion.
    Go(PadWizardScreen::ROW_GAME); Step('r'); Go(PadWizardScreen::ROW_SCOPE); Step('r'); Step('r'); Go(PadWizardScreen::ROW_START); Step('A'); Wait(900); Answer();
    while (g_w.Wizard().Phase() == PADWIZ_ASK) { g_h.rep = Btn(4096); Wait(1100); g_h.rep = kRest; Wait(64); }
    g_h.rep = Btn(8); Wait(1100); g_h.rep = kRest; CHECK(!g_w.Running() && g_h.toast == MText(MT_PADWIZ_SAVED)); Wait(900);
    AnyLinkPadMapInfo io; memset(&io, 0, sizeof(io)); CHECK(g_h.PadOp(ANYLINK_PADMAP_READ, 0, io) && io.value == 3 && strstr(io.text, "[title:4D5307E6]\n") && strstr(io.text, "[global]\n") && strstr(io.text, "hotkey = none\n"));
    Go(PadWizardScreen::ROW_SCOPE); Step('r'); AllLangs(1, "alcance");      // el modelo ya no se ofrece: lo taparia
    Go(PadWizardScreen::ROW_DELETE); Step('A'); CHECK(g_h.PadOp(ANYLINK_PADMAP_READ, 0, io) && strstr(io.text, "[title:")); AllLangs(1, "borrar"); Step('A'); CHECK(g_h.toast == MText(MT_PADWIZ_DELETED) && g_h.PadOp(ANYLINK_PADMAP_READ, 0, io) && !strstr(io.text, "[title:") && strstr(io.text, "[global]"));
    Go(PadWizardScreen::ROW_GAME); Step('l'); Go(PadWizardScreen::ROW_DELETE); Step('A'); Step('A'); Wait(32); CHECK(g_h.PadOp(ANYLINK_PADMAP_READ, 0, io) && io.value == 1);   // vuelve a mandar el del modelo
    Step('A'); Step('A'); Wait(32); memset(&io, 0, sizeof(io)); g_h.QueryPad(0, 0, io); CHECK(io.hasFile == 0);
    // Cancelar y desconectar no escriben nada.
    Go(PadWizardScreen::ROW_START); Step('A'); Wait(900); g_h.rep = Btn(3); Wait(3200); CHECK(!g_w.Running() && g_h.toast == MText(MT_PADWIZ_CANCELLED)); g_h.rep = kRest; Wait(900);
    Step('A'); Wait(900); g_h.players[0] = 0xFF; Wait(300); CHECK(!g_w.Running() && g_h.toast == MText(MT_PADWIZ_LOST)); Wait(600); AllLangs(1, "sin_mando");
    CHECK(Step('A') && !g_w.Running()); CHECK(!Step('B')); g_h.players[0] = 0; g_h.Feed(); g_h.QueryPad(0, 0, io); CHECK(io.hasFile == 0);
    // Sin jugador asignado: se ve en el probador, y su propio B no cancela el asistente.
    g_h.players[0] = 0xFE; g_h.Feed(); g_t.Open(); g_h.now += 300; g_t.Update(g_h, 0); CHECK(g_t.Online() && g_t.OwnsGuide());
    g_w.Open(g_h); Wait(500); Go(PadWizardScreen::ROW_START); Step('A'); Wait(900); for (int b = 0; b < 4; ++b) Hold(Btn(1u << b), 120); CHECK(g_w.Running() && g_w.Wizard().Target() == PT_UP);
    g_h.rep = Btn(3); Wait(3200); g_h.rep = kRest; Wait(900); CHECK(!g_w.Running()); g_h.players[0] = 0;
    // Un mando que no manda nada no deja la pantalla bloqueada.
    g_h.silent = true; Wait(3000); g_h.players[0] = 0xFF; Wait(600); g_h.players[0] = 0; Wait(600); Go(PadWizardScreen::ROW_START); Step('A'); CHECK(g_w.Running()); g_h.silent = true; Wait(125000); CHECK(!g_w.Running()); g_h.silent = false; Wait(900);
    // Cada tipo, en su primer paso.
    static const char* const kN[4] = { "", "guitarra", "bateria", "volante" };
    for (int k = 1; k < 4; ++k) {
        g_w.Open(g_h); Wait(500); Go(PadWizardScreen::ROW_KIND); for (int i = 0; i < k; ++i) Step('r'); Go(PadWizardScreen::ROW_START); Step('A'); Wait(900);
        for (int s = 0; g_w.Wizard().Phase() == PADWIZ_ASK; ++s) { char nm[40]; sprintf(nm, "%s_%02d", kN[k], s); AllLangs(1, nm); g_h.rep = Btn(4096); Wait(1100); g_h.rep = kRest; Wait(64); }
        g_h.rep = Btn(4096); Wait(3200); g_h.rep = kRest; Wait(64); CHECK(!g_w.Running()); PadMap_Reset();
    }
}
int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL);
    CHECK(Hid_ParseReportDescriptor(kDesc, sizeof(kDesc), g_h.info)); g_h.info.vid = 0x1234; g_h.info.pid = 0x5678; g_h.players[0] = 0;
    PadModes_Init(kDir); PadMap_Init(kDir); PadMap_Reset(); MSetLang(ML_EN);
    TestTester(); TestWizard();
    g_v.Release(g_r); g_r.Shutdown(); CHECK(g_fakeTextures == 0);
    PadMap_Reset(); char p[260]; sprintf(p, "%s\\mappings\\seen.txt", kDir); remove(p); sprintf(p, "%s\\mappings", kDir); RemoveDirectoryA(p); RemoveDirectoryA(kDir);
    return Finish("test_pad_screen");
}
