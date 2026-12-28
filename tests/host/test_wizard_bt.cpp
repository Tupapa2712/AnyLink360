// SPDX-License-Identifier: GPL-3.0-or-later
// Asistente de emparejar (X5) con un adaptador y unos mandos simulados: estados del adaptador,
// recorrido completo, cancelar en cada paso, fallos, borrado solo con confirmacion, el menu
// principal con sus dos entradas nuevas y que nada se corte en los 7 idiomas a 1280x720 y
// 640x480. Con un segundo argumento guarda ahi las capturas.
#include "wizard_shot.h"
#include "wizard_bt.h"
#include "manager_layout.h"
#include "pad_draw.h"
#include <vector>
#include <algorithm>
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static AnyLinkIpcDevice Dev(const char* name, const char* mac, int kind, bool saved, bool connected = false) {
    AnyLinkIpcDevice d; memset(&d, 0, sizeof(d));
    strcpy(d.name, name); strcpy(d.macStr, mac); d.deviceKind = static_cast<unsigned char>(kind);
    d.isAudioDevice = kind == 1; d.isSaved = saved; d.isConnected = connected;
    return d;
}

class FakePads : public PadHost {
public:
    struct P { unsigned transport, vid, pid, tag, player; };
    std::vector<P> list; unsigned now; u16 buttons;
    FakePads() : now(1000), buttons(0) {}
    bool QueryPad(int i, u32, AnyLinkPadMapInfo& o) {
        memset(&o, 0, sizeof(o)); o.count = static_cast<unsigned>(list.size());
        if (i < 0 || i >= static_cast<int>(list.size())) return true;
        o.transport = list[i].transport; o.vid = static_cast<u16>(list[i].vid); o.pid = static_cast<u16>(list[i].pid); o.tag = list[i].tag; o.player = static_cast<u8>(list[i].player);
        return true;
    }
    bool PadOp(u32, u32, AnyLinkPadMapInfo&) { return false; }
    bool ReadPlayer(int, PadArtState& s, PadArtDevice& d) { memset(&s, 0, sizeof(s)); s.buttons = buttons; d.vid = 0x054C; d.pid = 0x09CC; return !list.empty(); }
    const char* PlayerName(int) { return "Wireless Controller"; }
    unsigned NowMs() { return now; }
    void Toast(const char*) {}
    int TitleCount() { return 0; }
    u32 TitleAt(int) { return 0; }
    bool SaveExport(const char*, const char*, int, char*, int) { return false; }
};

class Sim : public BtWizHost {
public:
    FakePads pads; AnyLinkIpcStatus st; bool online, connectOk; unsigned held;
    std::vector<std::string> log;
    Sim() { Reset(); }
    void Reset() {
        memset(&st, 0, sizeof(st)); st.dongleConnected = 1; st.hciReady = 1; st.vendorId = 0x0A12; st.productId = 1;
        strcpy(st.adapterName, "CSR8510 A10"); online = connectOk = true; held = 0; pads.list.clear(); log.clear();
    }
    void Add(const AnyLinkIpcDevice& d) { st.devices[st.deviceCount++] = d; }
    AnyLinkIpcDevice* Find(const char* mac) { for (unsigned i = 0; i < st.deviceCount; ++i) if (!strcmp(st.devices[i].macStr, mac)) return &st.devices[i]; return NULL; }
    int Count(const std::string& s) const { return static_cast<int>(std::count(log.begin(), log.end(), s)); }
    bool Status(AnyLinkIpcStatus& o) { o = st; return online; }
    bool Scan(bool start) { log.push_back(start ? "scan" : "stop"); st.isScanning = start; return true; }
    bool Connect(const char* m) { log.push_back(std::string("connect ") + m); return connectOk; }
    void Disconnect(const char* m) { log.push_back(std::string("disconnect ") + m); if (Find(m)) Find(m)->isConnected = 0; }
    void DisconnectAudio() { log.push_back("audio"); st.streamActive = 0; st.scoConnected = 0; }
    bool Forget(const char* m) { log.push_back(std::string("forget ") + m); if (Find(m)) Find(m)->isSaved = 0; return true; }
    void Save() { log.push_back("save"); }
    PadHost& Pads() { return pads; }
    unsigned Held() { return held; }
    unsigned NowMs() { return pads.now; }
};

static Sim g_h;
static BtWizard g_w;
static PadKeys Key(char c) {
    PadKeys k; memset(&k, 0, sizeof(k));
    switch (c) { case 'u': k.up = 1; break; case 'd': k.down = 1; break; case 'A': k.a = 1; break; case 'B': k.b = 1; break; case 'X': k.x = 1; break; case 'Y': k.y = 1; break; }
    return k;
}
static bool Step(char c = 0) { g_h.pads.now += 300; g_w.Tick(g_h); return g_w.Update(g_h, Key(c)); }
static void Wait(int ms) { for (int t = 0; t < ms; t += 300) Step(); }
static void Open() { g_h.Reset(); g_w.Open(g_h); }
static void Choose(BtWizType t) { Step('A'); while (g_w.Cursor() != t) Step('d'); Step('A'); }
static const char* const M1 = "AA:00:00:00:00:01";
static const char* const M2 = "AA:00:00:00:00:02";
static const char* const M3 = "AA:00:00:00:00:03";
static const FakePads::P kNew = { 2u, 0x054C, 0x09CC, 7u, 0u };
static const FakePads::P kOld = { 2u, 0x057E, 0x2009, 3u, 1u };

static void AllLangs(const char* name) {
    for (int m = 0; m < 2; ++m) {
        g_v.Release(g_r); CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            Frame(name, MT_HUB_WIZ_BT,
                  [](float x, float y, float w, float h) { g_w.Draw(g_r, g_v, kSkin, g_h, x, y, w, h, 0.26f); },
                  [](char c) { return g_w.Prompt(c); });
        }
    }
    MSetLang(ML_EN);
}

static void TestAdapter() {
    AnyLinkIpcStatus s; memset(&s, 0, sizeof(s));
    CHECK(BtWiz_Adapter(NULL) == BTA_NO_PLUGIN);
    CHECK(BtWiz_Adapter(&s) == BTA_NO_DONGLE);
    s.dongleConnected = 1; CHECK(BtWiz_Adapter(&s) == BTA_LOADING);
    s.btDiagValid = 1; s.btDiagFirmwareState = 3; CHECK(BtWiz_Adapter(&s) == BTA_FW_MISSING);
    s.btDiagFirmwareState = 4; CHECK(BtWiz_Adapter(&s) == BTA_FW_FAILED);
    s.dongleConnected = 0; strcpy(s.btDiagFamily, "AIC8800D80 ROM"); strcpy(s.btDiagStatusText, "FIRMWARE MISSING"); CHECK(BtWiz_Adapter(&s) == BTA_FW_AIC);
    memset(&s, 0, sizeof(s)); s.dongleConnected = 1; s.hciReady = 1; CHECK(BtWiz_Adapter(&s) == BTA_READY);
    s.isScanning = 1; CHECK(BtWiz_Adapter(&s) == BTA_SEARCHING);
    s.streamActive = 1; CHECK(BtWiz_Adapter(&s) == BTA_AUDIO);

    static const struct { BtWizAdapter a; const char* name; } kCase[] = {
        { BTA_NO_PLUGIN, "bt_sin_plugin" }, { BTA_NO_DONGLE, "bt_sin_adaptador" }, { BTA_FW_MISSING, "bt_falta_fw" },
        { BTA_FW_AIC, "bt_falta_aic" }, { BTA_FW_FAILED, "bt_fw_fallo" }, { BTA_LOADING, "bt_cargando" },
        { BTA_AUDIO, "bt_ocupado" }, { BTA_SEARCHING, "bt_buscando_ya" }, { BTA_READY, "bt_listo" }
    };
    for (int i = 0; i < 9; ++i) {
        Open();
        AnyLinkIpcStatus& st = g_h.st;
        strcpy(st.btDiagFirmwareFile, "firmware\\rtl8761bu_fw.bin");
        switch (kCase[i].a) {
            case BTA_NO_PLUGIN: g_h.online = false; break;
            case BTA_NO_DONGLE: st.dongleConnected = 0; st.hciReady = 0; break;
            case BTA_FW_MISSING: st.hciReady = 0; st.btDiagValid = 1; st.btDiagFirmwareState = 3; break;
            case BTA_FW_AIC: st.dongleConnected = 0; st.hciReady = 0; st.btDiagValid = 1; strcpy(st.btDiagFamily, "AIC8800D80 ROM");
                strcpy(st.btDiagStatusText, "FIRMWARE MISSING"); strcpy(st.btDiagFirmwareFile, "fmacfw_8800d80_u02.bin"); break;
            case BTA_FW_FAILED: st.hciReady = 0; st.btDiagValid = 1; st.btDiagFirmwareState = 4; break;
            case BTA_LOADING: st.hciReady = 0; break;
            case BTA_AUDIO: st.streamActive = 1; break;
            case BTA_SEARCHING: st.isScanning = 1; break;
            default: break;
        }
        g_w.Open(g_h);
        CHECK(g_w.Adapter() == kCase[i].a);
        AllLangs(kCase[i].name);
        Step('A');
        CHECK(g_w.Step() == (kCase[i].a == BTA_READY ? BTW_TYPE : BTW_ADAPTER));
    }
    // Ocupado con audio: X lo desconecta y solo eso.
    Open(); g_h.st.streamActive = 1; g_w.Open(g_h); Step('X'); Step();
    CHECK(g_h.Count("audio") == 1 && g_w.Adapter() == BTA_READY && g_h.log.size() == 1);
    Open(); CHECK(!Step('B'));
}

static void TestTypes() {
    CHECK(BtWiz_Matches(BTT_DS4, "Wireless Controller") && !BtWiz_Matches(BTT_DS4, "DualSense Wireless Controller") &&
          !BtWiz_Matches(BTT_DS4, "Xbox Wireless Controller"));
    CHECK(BtWiz_Matches(BTT_DS5, "DualSense Wireless Controller"));
    CHECK(BtWiz_Matches(BTT_WII, "Nintendo RVL-CNT-01-UC") && BtWiz_Matches(BTT_SWITCH, "Pro Controller") && BtWiz_Matches(BTT_JOYCON, "Joy-Con (L)"));
    CHECK(!BtWiz_Scans(BTT_XBOX) && !BtWiz_Scans(BTT_DS3) && !BtWiz_Scans(BTT_CABLE) && BtWiz_Scans(BTT_DS4));
    CHECK(BtWiz_Highlight(BTT_DS4) == 0x0420u && BtWiz_Highlight(BTT_SWITCH) == 0u);
    Open(); Step('A'); AllLangs("bt_tipos");
    static const char* const kName[BTT_COUNT] = { "ds4", "ds5", "switch", "joycon", "wii", "xbox", "ds3", "8bitdo", "otro", "cable" };
    for (int t = 0; t < BTT_COUNT; ++t) {
        Open(); Choose(static_cast<BtWizType>(t));
        CHECK(g_w.Step() == (t == BTT_CABLE ? BTW_CABLE : BTW_HOWTO));
        char n[40]; sprintf(n, "bt_como_%s", kName[t]); AllLangs(n);
        Step('B'); CHECK(g_w.Step() == BTW_TYPE && g_w.Cursor() == t);
        Step('B');
    }
}

static void TestFullFlow() {
    Open();
    g_h.Add(Dev("Xbox Wireless Controller", M2, 2, true, true));        // ya conectado: no se toca
    g_h.Add(Dev("BT Speaker", M3, 1, false));
    g_h.pads.list.push_back(kOld);
    Choose(BTT_DS4); Step('A');
    CHECK(g_w.Step() == BTW_SEARCH && g_h.Count("scan") == 1);
    AllLangs("bt_busqueda");
    Wait(3000);
    g_h.Add(Dev("Wireless Controller", M1, 2, false));
    g_h.st.isScanning = 0; Wait(600);
    CHECK(g_w.Step() == BTW_PICK && g_w.Found() == 1 && !strcmp(g_w.FoundAt(0).macStr, M1));
    AllLangs("bt_lista");
    Step('A');
    CHECK(g_w.Step() == BTW_CONNECT && g_h.Count(std::string("connect ") + M1) == 1);
    AllLangs("bt_conectando");
    g_h.Find(M1)->isConnected = 1; g_h.Find(M1)->isSaved = 1; g_h.pads.list.push_back(kNew); Step();
    CHECK(g_w.Step() == BTW_TEST && g_w.Testing() && g_w.OwnsGuide());
    g_h.pads.buttons = 0x1040 | 0x0100; Step();
    AllLangs("bt_prueba");
    // B suelto un momento no termina; mantenido 1 s si.
    g_h.held = 0; Step(); g_h.held = 0x2000; Step(); g_h.held = 0; Step(); CHECK(g_w.Step() == BTW_TEST);
    g_h.held = 0x2000; Wait(1800);
    CHECK(g_w.Step() == BTW_DONE && g_w.Saved() && g_h.Count("save") == 1);
    AllLangs("bt_guardado");
    CHECK(g_h.Find(M2)->isConnected && g_h.Count(std::string("disconnect ") + M2) == 0 && g_h.Count(std::string("forget ") + M1) == 0);
    g_h.held = 0;
    Step('A'); CHECK(g_w.Step() == BTW_TYPE);
    CHECK(!Step('B'));
}

static void ToPick(bool saved) {
    Open();
    g_h.Add(Dev("Xbox Wireless Controller", M2, 2, true, true));
    Choose(BTT_DS4); Step('A'); Step();
    g_h.Add(Dev("Wireless Controller", M1, 2, saved));
    g_h.st.isScanning = 0; g_w.Tick(g_h); Wait(600);
}

static void TestCancel() {
    // En la busqueda: se para, aunque el plugin aun no la hubiera empezado.
    Open(); Choose(BTT_DS4); Step('A'); Step('B');
    CHECK(g_w.Step() == BTW_HOWTO && g_h.Count("stop") == 1);
    g_h.st.isScanning = 1; Step(); CHECK(g_h.Count("stop") >= 2 && !g_h.st.isScanning);
    Wait(9000); const int stops = g_h.Count("stop"); g_h.st.isScanning = 1; Step(); CHECK(g_h.Count("stop") == stops);
    // Al conectar: un mando nuevo no queda conectado ni emparejado.
    ToPick(false); CHECK(g_w.Step() == BTW_PICK); Step('A'); g_h.Find(M1)->isSaved = 1; Step('B');
    CHECK(g_h.Count(std::string("disconnect ") + M1) == 1 && g_h.Count(std::string("forget ") + M1) == 1 && g_w.Step() == BTW_PICK);
    CHECK(g_h.Find(M2)->isConnected && g_h.Count(std::string("disconnect ") + M2) == 0 && g_h.Count(std::string("forget ") + M2) == 0);
    // Uno que ya estaba emparejado conserva su emparejamiento.
    ToPick(true); Step('A'); Step('B');
    CHECK(g_h.Count(std::string("disconnect ") + M1) == 1 && g_h.Count(std::string("forget ") + M1) == 0);
    // Salir del Manager a medias hace lo mismo.
    ToPick(false); Step('A'); g_w.Leave(g_h); CHECK(g_h.Count(std::string("forget ") + M1) == 1);
    Open(); Choose(BTT_DS4); Step('A'); g_w.Leave(g_h); CHECK(g_h.Count("stop") == 1);
    // En "como se pone" y en la lista, B vuelve sin ordenar nada.
    ToPick(false); const size_t n = g_h.log.size(); Step('B'); Step('B'); Step('B'); CHECK(g_h.log.size() == n);
}

static void TestFailures() {
    ToPick(false); Step('A'); Wait(31000);
    CHECK(g_w.Step() == BTW_HELP && g_w.Fail() == BTF_CONNECT && g_h.Count(std::string("forget ") + M1) == 1);
    AllLangs("bt_fallo_conexion");
    ToPick(false); g_h.connectOk = false; Step('A'); CHECK(g_w.Step() == BTW_HELP && g_w.Fail() == BTF_CONNECT);
    // Nada encontrado: nunca empieza, o acaba vacia.
    Open(); Choose(BTT_DS4); Step('A'); g_h.st.isScanning = 0; g_w.Open(g_h); g_h.log.clear();
    Open(); Choose(BTT_DS5); Step('A'); Wait(36000);
    CHECK(g_w.Step() == BTW_HELP && g_w.Fail() == BTF_NONE_FOUND && !g_h.st.isScanning);
    AllLangs("bt_no_encontrado");
    // Borrar: solo con confirmacion.
    g_h.Add(Dev("Pro Controller", M3, 2, true));
    Step('Y'); CHECK(g_w.Step() == BTW_OLD && g_w.Found() == 1); AllLangs("bt_viejos");
    Step('A'); CHECK(g_w.Step() == BTW_CONFIRM && g_h.Count(std::string("forget ") + M3) == 0); AllLangs("bt_confirmar");
    Step('B'); CHECK(g_w.Step() == BTW_OLD && g_h.Count(std::string("forget ") + M3) == 0 && g_h.Find(M3)->isSaved);
    Step('A'); Step('A'); CHECK(g_h.Count(std::string("forget ") + M3) == 1 && g_w.Step() == BTW_OLD && g_w.Found() == 0);
    AllLangs("bt_sin_viejos");
    Step('B'); CHECK(g_w.Step() == BTW_HELP); Step('A'); CHECK(g_w.Step() == BTW_HOWTO);
    // Olvidar desde la lista tambien confirma.
    ToPick(true); Step('Y'); CHECK(g_w.Step() == BTW_CONFIRM && g_h.Count(std::string("forget ") + M1) == 0); Step('B'); CHECK(g_w.Step() == BTW_PICK);
    // Se quita el adaptador en plena busqueda.
    Open(); Choose(BTT_DS4); Step('A'); g_h.st.dongleConnected = 0; g_h.st.hciReady = 0; Wait(600);
    CHECK(g_w.Step() == BTW_ADAPTER && g_w.Adapter() == BTA_NO_DONGLE && g_h.Count("stop") >= 1);
}

static void TestIncoming() {
    // Xbox y PS3 no buscan: se espera a que el mando entre solo.
    static const BtWizType kT[2] = { BTT_XBOX, BTT_DS3 };
    for (int i = 0; i < 2; ++i) {
        Open(); g_h.pads.list.push_back(kOld); Choose(kT[i]); Step('A');
        CHECK(g_w.Step() == BTW_SEARCH && g_h.Count("scan") == 0);
        if (i == 0) AllLangs("bt_esperando");
        const FakePads::P usb = { 1u, 0x054C, 0x0268, 9u, 1u }; g_h.pads.list.push_back(usb); Wait(900); CHECK(g_w.Step() == BTW_SEARCH);   // por cable no cuenta
        g_h.pads.list.push_back(kNew); Wait(900); CHECK(g_w.Step() == BTW_TEST);
        g_h.pads.list.clear(); Wait(4500); CHECK(g_w.Step() == BTW_HELP && g_w.Fail() == BTF_LOST);
        if (i == 0) AllLangs("bt_perdido");
        Open(); Choose(kT[i]); Step('A'); Wait(61000); CHECK(g_w.Step() == BTW_HELP && g_w.Fail() == BTF_NONE_FOUND && g_h.log.empty());
    }
    // Conectado pero sin mandar nada: pasa a la prueba igualmente. Un teclado, no.
    Open(); Choose(BTT_XBOX); Step('A'); g_h.Add(Dev("BT Keyboard", M3, 3, false, true)); Wait(4500); CHECK(g_w.Step() == BTW_SEARCH);
    g_h.Add(Dev("Xbox Wireless Controller", M1, 2, true, true)); Wait(1200); CHECK(g_w.Step() == BTW_SEARCH); Wait(3000); CHECK(g_w.Step() == BTW_TEST);
    // Dos mandos iguales: el segundo tambien se ve.
    Open(); g_h.pads.list.push_back(kNew); Choose(BTT_DS4); g_h.pads.list.push_back(kNew); Wait(900); CHECK(g_w.Step() == BTW_TEST);
    // Un teclado se conecta y no pasa por la prueba de mando.
    Open(); Choose(BTT_OTHER); Step('A'); Step(); g_h.Add(Dev("BT Keyboard", M1, 3, false)); g_h.st.isScanning = 0; Wait(600);
    CHECK(g_w.Step() == BTW_PICK); Step('A'); g_h.Find(M1)->isConnected = 1; Wait(600); CHECK(g_w.Step() == BTW_DONE && !g_w.Saved());
    AllLangs("bt_conectado");
}

// El menu principal con 9 y 10 entradas: las filas caben y sus nombres se leen enteros. En HD;
// el de 640x480 (RenderCompactHub) lo pinta test_manager_screens.
static void TestHub() {
    static const ManagerText kHub[10] = { MT_HUB_BT, MT_HUB_WIZ_BT, MT_HUB_AUDIO_BT, MT_HUB_AUDIO_USB, MT_HUB_CONTROLS,
        MT_WIFI_TITLE, MT_HUB_WIZ_WIFI, MT_HUB_DIAG, MT_SPEEDTEST, MT_HUB_CONFIG };
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, m ? 1920 : 1280, m ? 1080 : 720));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            const float W = static_cast<float>(g_r.GetWidth()), H = static_cast<float>(g_r.GetHeight()), u = g_r.GetUiScale();
            const float safeL = g_r.GetSafeMarginX(), safeT = g_r.GetSafeMarginY(), safeW = W - 2 * safeL, safeH = H - 2 * safeT;
            const float menuLeft = safeL + safeW * (g_r.Is4x3() ? 0.42f : 0.44f), menuW = safeL + safeW - menuLeft;
            const float badgeY = safeT + safeH - 46.0f * u - 30.0f * u - 8.0f * u;
            const ManagerHubBars b = Manager_HubBars(safeT, safeH, u, badgeY, 10, true);
            float scale = 2.55f * u; if (scale < 1.25f) scale = 1.25f;
            CHECK(b.top + 10 * b.height + 9 * b.gap <= badgeY - 7.0f * u);
            CHECK(b.height >= 8.0f * g_r.EffectiveTextScale(scale) + 4.0f * u);
            g_fakeRaster = WantShot(); g_padTextCount = 0;
            g_r.BeginFrame(); g_r.SetOrtho2D(); g_r.SetBlendAlpha(); g_r.DrawRectGrad(0, 0, W, H, 0xFF021004u, 0xFF082B0Bu);
            float sub = 1.65f * u; if (sub < 0.95f) sub = 0.95f;
            float title = 3.3f * u; if (title < 1.6f) title = 1.6f;
            g_r.DrawTextTruncated(menuLeft, safeT + 6.0f * u, menuW, title, kSkin.limeTop, "ANYLINK 360 MANAGER");
            g_r.DrawTextTruncated(menuLeft, safeT + 6.0f * u + title * 10.5f, menuW, sub, kSkin.textDim, MText(MT_HUB_SUBTITLE));
            CHECK(safeT + 6.0f * u + title * 10.5f + 8.0f * g_r.EffectiveTextScale(sub) <= b.top + 1.0f);
            for (int i = 0; i < 10; ++i) {
                const float by = b.top + i * (b.height + b.gap);
                g_r.DrawBeveledPanel(menuLeft, by, menuW, b.height, 16 * u, 16 * u, kSkin.panelTop, kSkin.panelBot, kSkin.panelEdge, kSkin.panelSheen);
                paddraw::Put(g_r, menuLeft + 26.0f * u, by + (b.height - g_r.EffectiveTextScale(scale) * 8.0f) * 0.5f, menuW - 40.0f * u,
                             scale, scale * 0.72f, kSkin.textLight, MText(kHub[i]));
            }
            const Box box = { 0, 0, W, H };
            Probes("menu", box);
            g_r.EndFrame();
            Save("menu");
        }
    }
    MSetLang(ML_EN);
}

int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    MSetLang(ML_EN);
    TestHub(); TestAdapter(); TestTypes(); TestFullFlow(); TestCancel(); TestFailures(); TestIncoming();
    g_v.Release(g_r); g_r.Shutdown(); CHECK(g_fakeTextures == 0);
    return Finish("test_wizard_bt");
}
