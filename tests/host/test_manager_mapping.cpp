// SPDX-License-Identifier: GPL-3.0-or-later
// Asistente de mapeo: el usuario se simula con informes HID de verdad; se lee por la IPC del
// plugin, se guarda por ella y se comprueba lo que recibiria el juego.
#include <windows.h>
#include "x12a_test.h"
#include "pad_cfg.h"
#include "pad_wizard.h"
#include "src/pad_modes.h"
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, START = 0x10, BACK = 0x20, L3 = 0x40, R3 = 0x80, LB = 0x100, RB = 0x200, GUIDE = 0x400, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000 };
static const char* const kDir = "build\\host_msvc\\test_manager_mapping_dir";
// 13 botones, cruceta y X, Y, Z, Rx, Ry, Rz de 8 bits.
static const u8 kDesc[] = { 0x05,0x01,0x09,0x05,0xA1,0x01,0x15,0x00,0x25,0x01,0x75,0x01,0x95,0x0D,0x05,0x09,0x19,0x01,0x29,0x0D,0x81,0x02,0x95,0x03,0x81,0x01,0x05,0x01,
    0x25,0x07,0x75,0x04,0x95,0x01,0x09,0x39,0x81,0x42,0x81,0x01,0x26,0xFF,0x00,0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x33,0x09,0x34,0x09,0x35,0x75,0x08,0x95,0x06,0x81,0x02,0xC0 };
struct Rep { u32 btn; u8 hat; u8 ax[6]; };
static Rep g_rest = { 0, 8, { 128, 128, 128, 0, 0, 128 } };
static HidDeviceInfo g_info;
static u8 g_players[24];
static AnyLinkPadMapInfo g_io;
static PadWizard g_w;

static HidPadState Send(const Rep& r) {
    u8 d[9] = { static_cast<u8>(r.btn), static_cast<u8>(r.btn >> 8), r.hat }; memcpy(d + 3, r.ax, 6);
    HidPadState st; memset(&st, 0, sizeof(st)); CHECK(Hid_DecodeGamepad(g_info, d, 9, st));
    PadMap_Apply(1, 0, 0, g_info, d, 9, st);
    return st;
}
static bool Ipc(u32 op) { g_io.magic = ANYLINK_PADMAP_REQUEST_MAGIC; g_io.structSize = sizeof(g_io); return PadMap_Ipc(op, 0, g_players, &g_io) != 0; }
static AnyLinkPadLive Live() { AnyLinkPadLive v; memset(&v, 0, sizeof(v)); if (Ipc(ANYLINK_PADMAP_LIVE)) memcpy(&v, g_io.text, sizeof(v)); return v; }
static PadWizEvent Hold(const Rep& r, unsigned ms) {
    PadWizEvent last = PADWIZ_EV_NONE;
    for (unsigned t = 0; t < ms; t += 16) { Send(r); const PadWizEvent e = g_w.Update(Live(), 16); if (e) last = e; }
    return last;
}
static PadWizEvent Tap(const Rep& r, unsigned ms = 160) { const PadWizEvent a = Hold(r, ms), b = Hold(g_rest, 64); return b ? b : a; }
static Rep Btn(u32 bits) { Rep r = g_rest; r.btn = bits; return r; }
static Rep Hat(u8 h) { Rep r = g_rest; r.hat = h; return r; }
static Rep Ax(int a, u8 v, u32 bits = 0) { Rep r = g_rest; r.ax[a] = v; r.btn = bits; return r; }
static void Fresh() { Live(); Send(g_rest); char n[24]; PadMap_Tick(n); }
static void Begin(int kind) { g_w.Start(kind); Hold(g_rest, 1200); CHECK(g_w.Phase() == PADWIZ_ASK && g_w.Step() == 0); }
static bool Save(u32 title, char* text, int cap) {
    PadMap m; char body[2048]; g_w.Result(NULL, title != 0, m);
    const int n = PadCfg_Body(m, title != 0, body, sizeof(body)); CHECK(n > 0);
    const int len = PadCfg_ReplaceSection(text, static_cast<int>(strlen(text)), title, body, text + 0, 0); CHECK(len == -1);     // sin sitio no escribe
    static char out[ANYLINK_PADMAP_TEXT]; const int k = PadCfg_ReplaceSection(text, static_cast<int>(strlen(text)), title, body, out, sizeof(out)); CHECK(k > 0 && k < cap);
    strcpy(text, out); memcpy(g_io.text, out, k + 1); g_io.textLen = k; g_io.value = 1; g_io.titleId = title;
    const bool ok = Ipc(ANYLINK_PADMAP_WRITE); char nm[24]; PadMap_Tick(nm);
    return ok;
}
// El mando de la prueba tiene los botones cambiados: A en el 3, B en el 2, X en el 1, Y en el 0;
// L2 y R2 mandan boton (6 y 7) y eje (Rx y Ry) a la vez.
static void AnswerPad(bool skipGuide) {
    CHECK(Tap(Btn(1u << 3)) == PADWIZ_EV_SET); Tap(Btn(1u << 2)); Tap(Btn(1u << 1)); Tap(Btn(1u << 0));
    Tap(Hat(0)); Tap(Hat(4)); Tap(Hat(6)); Tap(Hat(2));
    Tap(Btn(1u << 4)); Tap(Btn(1u << 5)); Tap(Ax(3, 255, 1u << 6)); Tap(Ax(4, 250, 1u << 7));
    CHECK(g_w.Target() == PT_LS_UP); Tap(Ax(1, 0)); CHECK(g_w.Target() == PT_LS_LEFT); Tap(Ax(0, 0)); CHECK(g_w.Target() == PT_LTHUMB);
    Tap(Btn(1u << 10)); Tap(Ax(5, 0)); Tap(Ax(2, 0)); Tap(Btn(1u << 11)); Tap(Btn(1u << 9)); Tap(Btn(1u << 8));
    CHECK(g_w.Target() == PT_HOTKEY);
    if (skipGuide) CHECK(Hold(Btn(1), 1200) == PADWIZ_EV_PHASE && (Hold(g_rest, 64), true));
    else CHECK(Tap(Btn((1u << 8) | (1u << 9))) == PADWIZ_EV_PHASE);
    CHECK(g_w.Phase() == PADWIZ_REVIEW);
}
static void TestPad() {
    Fresh(); Begin(PADWIZ_PAD); AnswerPad(false);
    CHECK(Hold(Btn(1u << 5), 1500) == PADWIZ_EV_NONE && Tap(Btn(1u << 3)) == PADWIZ_EV_NONE && Tap(Btn(1u << 2)) == PADWIZ_EV_NONE && g_w.Phase() == PADWIZ_REVIEW);   // probar no confirma
    PadArtState pv; Send(Ax(4, 255, 1u << 3)); g_w.Preview(Live(), pv); CHECK(pv.buttons == A && pv.rt == 255 && pv.lt == 0 && pv.lx == 0);
    Send(Ax(1, 255)); g_w.Preview(Live(), pv); CHECK(pv.ly < -32000 && pv.buttons == 0); Hold(g_rest, 64);
    CHECK(Hold(Btn(1u << 1), 1100) == PADWIZ_EV_BACK && g_w.Target() == PT_HOTKEY); Hold(g_rest, 64); CHECK(Tap(Btn((1u << 8) | (1u << 9))) == PADWIZ_EV_PHASE);
    CHECK(Hold(Btn(1u << 3), 1100) == PADWIZ_EV_PHASE && g_w.Phase() == PADWIZ_SAVE);    // el A nuevo confirma
    char text[4096] = ""; CHECK(Save(0, text, sizeof(text)));
    CHECK(strstr(text, "a = button 3\n") && strstr(text, "hotkey = button 8 + button 9\n") && strstr(text, "lefttrigger = axis 3 full\n") && strstr(text, "leftanalogdown = axis 1 1\n"));
    static const struct { u32 b; u16 x; } k[] = { { 3, A }, { 2, B }, { 1, X }, { 0, Y }, { 4, LB }, { 5, RB }, { 10, L3 }, { 11, R3 }, { 9, START }, { 8, BACK } };
    for (int i = 0; i < 10; ++i) CHECK(Send(Btn(1u << k[i].b)).buttons == k[i].x);
    CHECK(Send(Btn((1u << 8) | (1u << 9))).buttons == GUIDE && Send(Btn(1u << 12)).buttons == 0 && Send(Hat(1)).buttons == (UP | RIGHT));
    HidPadState st = Send(Ax(3, 128)); CHECK(st.leftTrigger > 120 && st.leftTrigger < 135 && st.rightTrigger == 0 && st.buttons == 0);
    st = Send(Ax(1, 0)); CHECK(st.leftY == 32767 && st.leftX > -400 && st.leftX < 400); st = Send(Ax(0, 255)); CHECK(st.leftX == 32767);
    st = Send(Ax(5, 255)); CHECK(st.rightY <= -32767); st = Send(Ax(2, 0)); CHECK(st.rightX <= -32767);
    // Para un juego: lo saltado no se hereda de lo comun.
    Begin(PADWIZ_PAD); AnswerPad(true); Hold(Btn(1u << 3), 1100); CHECK(g_w.Phase() == PADWIZ_SAVE);
    CHECK(Save(0x4D5307E6u, text, sizeof(text)) && strstr(text, "[title:4D5307E6]\n") && strstr(text, "hotkey = none\n") && strstr(text, "hotkey = button 8 + button 9\n"));
    PadModes_SetTitle(0x4D5307E6u); char n[24]; PadMap_Tick(n); CHECK(Send(Btn((1u << 8) | (1u << 9))).buttons == (START | BACK));
    PadModes_SetTitle(0); PadMap_Tick(n); CHECK(Send(Btn((1u << 8) | (1u << 9))).buttons == GUIDE);
    // Exportar a RetroBat: a/b y x/y por posicion de Nintendo, ejes por orden, GUID de DirectInput.
    PadMap m; CHECK(PadMap_Parse(text, static_cast<u32>(strlen(text)), 0, false, m) == 0);
    static char xml[4096]; int skipped; AnyLinkPadLive v = Live();
    CHECK(PadCfg_EsInput(m, v, 0x0F0D, 0x00C1, "Mando <1> & \"2\"", xml, sizeof(xml), skipped) == PADEXP_OK && skipped == 1);
    CHECK(strstr(xml, "deviceName=\"Mando &lt;1&gt; &amp; &quot;2&quot;\" deviceGUID=\"030000000d0f0000c100000000000000\">"));
    CHECK(strstr(xml, "<input name=\"b\" type=\"button\" id=\"3\" value=\"1\" />") && strstr(xml, "<input name=\"a\" type=\"button\" id=\"2\"") && strstr(xml, "name=\"y\" type=\"button\" id=\"1\"") && strstr(xml, "name=\"x\" type=\"button\" id=\"0\""));
    CHECK(strstr(xml, "name=\"down\" type=\"hat\" id=\"0\" value=\"4\"") && strstr(xml, "name=\"joystick1up\" type=\"axis\" id=\"1\" value=\"-1\"") && strstr(xml, "name=\"l2\" type=\"axis\" id=\"3\" value=\"1\"") && !strstr(xml, "joystick1down") && !strstr(xml, "hotkey"));
    v.axisMask &= ~4u; PadCfg_EsInput(m, v, 1, 2, "", xml, sizeof(xml), skipped); CHECK(strstr(xml, "name=\"l2\" type=\"axis\" id=\"2\""));
    CHECK(PadCfg_EsInput(m, v, 1, 2, "", xml, 200, skipped) == PADEXP_TOO_BIG);
    v.family = HID_FAMILY_PS4; CHECK(PadCfg_EsInput(m, v, 1, 2, "", xml, sizeof(xml), skipped) == PADEXP_KNOWN_PAD);
    memset(&m, 0, sizeof(m)); CHECK(PadCfg_EsInput(m, v, 1, 2, "", xml, sizeof(xml), skipped) == PADEXP_NO_MAP);
}
static void TestControl() {
    // Repetido, saltar, volver y cancelar.
    Begin(PADWIZ_PAD); Tap(Btn(1)); CHECK(g_w.Target() == PT_B);
    CHECK(Tap(Btn(1)) == PADWIZ_EV_USED && g_w.UsedBy() == PT_A && g_w.Target() == PT_B);
    CHECK(Tap(Btn(6)) == PADWIZ_EV_NONE && g_w.Target() == PT_B);                 // dos a la vez no es una respuesta
    CHECK(Hold(Btn(2), 1200) == PADWIZ_EV_SKIP && g_w.Target() == PT_X); Hold(Btn(2), 2000); CHECK(g_w.Target() == PT_X);  // un solo salto por pulsacion
    Hold(g_rest, 64); CHECK(Tap(Btn(2)) == PADWIZ_EV_SET && g_w.Target() == PT_Y);
    Hold(Btn(3), 1300); CHECK(Hold(Btn(1), 400) == PADWIZ_EV_BACK && g_w.Target() == PT_X); Hold(g_rest, 64); CHECK(g_w.Target() == PT_X);
    CHECK(Hold(Btn(3), 3200) == PADWIZ_EV_PHASE && g_w.Phase() == PADWIZ_CANCELLED);
    // Volver sobre un lado deducido lleva al que se pulso.
    Begin(PADWIZ_PAD); for (int i = 0; i < 12; ++i) g_w.Skip(); CHECK(g_w.Target() == PT_LS_UP); Tap(Ax(1, 0)); CHECK(g_w.Target() == PT_LS_LEFT); g_w.Back(); CHECK(g_w.Target() == PT_LS_UP);
    // Stick hecho con botones: se piden los cuatro lados.
    Tap(Btn(1)); CHECK(g_w.Target() == PT_LS_DOWN); Tap(Btn(2)); CHECK(g_w.Target() == PT_LS_LEFT);
    // El B nuevo, mantenido al final, cancela.
    Begin(PADWIZ_PAD); Tap(Btn(1)); Tap(Btn(2)); while (g_w.Phase() == PADWIZ_ASK) g_w.Skip(); Hold(g_rest, 64); Hold(Btn(2), 1100); CHECK(g_w.Phase() == PADWIZ_CANCELLED);
    Begin(PADWIZ_PAD);
    // Sin A no se puede confirmar con A: vale mantener.
    while (g_w.Phase() == PADWIZ_ASK) g_w.Skip(); Hold(g_rest, 64); CHECK(!g_w.HasConfirm()); Hold(Btn(16), 1200); CHECK(g_w.Phase() == PADWIZ_SAVE);
    // Nadie toca nada: se cancela solo. Tambien sin informes no avanza.
    Begin(PADWIZ_PAD); AnyLinkPadLive v = Live(); for (int i = 0; i < 1300; ++i) g_w.Update(v, 100); CHECK(g_w.Phase() == PADWIZ_CANCELLED);
    g_w.Start(PADWIZ_PAD); memset(&v, 0, sizeof(v)); for (int i = 0; i < 100; ++i) g_w.Update(v, 100); CHECK(g_w.Phase() == PADWIZ_REST);
    for (int i = 0; i < 210; ++i) g_w.Update(v, 100); CHECK(g_w.Phase() == PADWIZ_CANCELLED);      // mudo
}
static void TestAxes() {
    const Rep keep = g_rest;
    // Gatillo que reposa arriba, stick descentrado y un boton trabado.
    g_rest.ax[3] = 255; g_rest.ax[0] = 160; g_rest.btn = 1u << 12;
    g_w.Start(PADWIZ_PAD); Hold(g_rest, 2000); CHECK(g_w.Phase() == PADWIZ_REST); Hold(g_rest, 2200); CHECK(g_w.Phase() == PADWIZ_ASK);
    for (int i = 0; i < 10; ++i) g_w.Skip(); CHECK(g_w.Target() == PT_LTRIGGER); Tap(Ax(3, 0)); CHECK(g_w.RuleAt(10).src[0] == PSRC_AXIS + 12 + PSRC_FULL_INV);
    // Los dos gatillos en un eje: medio eje cada uno.
    Tap(Ax(2, 0)); CHECK(g_w.RuleAt(11).src[0] == PSRC_AXIS + 8 + PSRC_NEG);
    Tap(Ax(1, 0)); Tap(Ax(0, 0)); PadMap m; g_w.Result(NULL, false, m); CHECK(m.deadzone[0] >= 25 && m.deadzone[0] < 40 && m.deadzone[1] == 0 && m.complete == 1);
    g_rest = keep;
    // Un roce del stick no cuenta. Un gatillo entero ya usado no vale tambien como medio.
    Begin(PADWIZ_PAD); CHECK(Tap(Ax(0, 170)) == PADWIZ_EV_NONE && g_w.Target() == PT_A);
    for (int i = 0; i < 10; ++i) g_w.Skip(); Tap(Ax(3, 255)); CHECK(Tap(Ax(3, 255)) == PADWIZ_EV_USED && g_w.UsedBy() == PT_LTRIGGER);
    // Zona muerta y curva que ya tenia: se conservan.
    PadMap old; memset(&old, 0, sizeof(old)); old.deadzone[1] = 12; old.curve[0] = 2; old.invert = 3; g_w.Result(&old, false, m); CHECK(m.deadzone[1] == 12 && m.curve[0] == 2 && m.invert == 0);
    char body[1024]; CHECK(PadCfg_Body(m, true, body, sizeof(body)) > 0 && strstr(body, "invert.leftx = 0\n") && strstr(body, "deadzone.right = 12\n"));
}
static void TestInstruments() {
    // Bateria: el parche manda el color y una marca; el platillo, el color y otra.
    Begin(PADWIZ_DRUMS); Tap(Btn((1u << 1) | (1u << 10)), 60); CHECK(g_w.Target() == PT_DRUM_YELLOW);
    Tap(Btn((1u << 3) | (1u << 10)), 60); g_w.Skip(); g_w.Skip(); CHECK(g_w.Target() == PT_CYMBAL_YELLOW);
    Rep r = Btn((1u << 3) | (1u << 11)); r.hat = 0; Tap(r, 60); CHECK(g_w.Target() == PT_CYMBAL_BLUE);
    PadMap m; g_w.Result(NULL, false, m); CHECK(m.count == 3 && m.rule[2].src[0] == 4 && m.rule[2].src[1] == 12);
    HidPadState st; HidAxes ax; memset(&ax, 0, sizeof(ax)); memset(&st, 0, sizeof(st)); st.hat = 0; st.rawButtons = (1u << 3) | (1u << 11);
    PadMap_Eval(m, g_info, ax, st); CHECK(st.buttons == (Y | RB | UP));
    Begin(PADWIZ_GUITAR); for (int i = 0; i < 9; ++i) g_w.Skip(); CHECK(g_w.Target() == PT_WHAMMY); Tap(Ax(3, 255)); CHECK(g_w.RuleAt(9).src[0] == PSRC_AXIS + 12 + PSRC_FULL);
    Begin(PADWIZ_WHEEL); CHECK(g_w.Target() == PT_LS_LEFT); Tap(Ax(0, 0)); CHECK(g_w.Target() == PT_RTRIGGER);
    for (int k = 0; k < PADWIZ_KIND_COUNT; ++k) { g_w.Start(k); CHECK(g_w.StepCount() > 8 && g_w.StepCount() <= PADWIZ_MAX_STEPS); }
}
int main() {
    CreateDirectoryA("build\\host_msvc", NULL); CreateDirectoryA(kDir, NULL);
    CHECK(Hid_ParseReportDescriptor(kDesc, sizeof(kDesc), g_info)); g_info.vid = 0x1234; g_info.pid = 0x5678;
    memset(g_players, 0xFF, sizeof(g_players)); g_players[0] = 0;
    PadModes_Init(kDir); PadMap_Init(kDir); PadMap_Reset();
    TestPad(); TestControl(); TestAxes(); TestInstruments();
    PadMap_Reset(); char p[200]; sprintf(p, "%s\\mappings\\seen.txt", kDir); remove(p); sprintf(p, "%s\\mappings", kDir); RemoveDirectoryA(p); RemoveDirectoryA(kDir);
    return Finish("test_manager_mapping");
}
