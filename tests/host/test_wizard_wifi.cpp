// SPDX-License-Identifier: GPL-3.0-or-later
// Asistente de Wi-Fi (X5) con un plugin simulado: estados del adaptador, lista, clave, los
// fallos (clave, senal, seguridad, rechazo, DHCP, cable, DNS, sin respuesta, portal), cancelar
// sin dejar guardada la red ni la clave, la lectura de la respuesta HTTP y que nada se corte
// en los 7 idiomas a 1280x720 y 640x480. Con un segundo argumento guarda ahi las capturas.
#include "wizard_shot.h"
#include "wizard_wifi.h"
#include "wifi_text.h"
#include "src/wifi/wifi_core.h"
#include "src/wifi/wifi_frame.h"
#include "src/wifi/wifi_ui_state.h"
#include <vector>
#include <algorithm>
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static AnyLinkWifiNet Net(const char* name, int security, int rssi, unsigned flags = ANYLINK_WIFI_NET_USABLE) {
    AnyLinkWifiNet n; memset(&n, 0, sizeof(n));
    n.ssidLen = static_cast<unsigned char>(strlen(name)); memcpy(n.ssid, name, n.ssidLen);
    n.security = static_cast<unsigned char>(security); n.rssi = static_cast<signed char>(rssi);
    n.flags = static_cast<unsigned char>(flags); n.bands = 1; n.channel = 6;
    return n;
}

class Sim : public WifiWizHost {
public:
    AnyLinkWifiInfo info; std::vector<AnyLinkWifiNet> seen, saved; bool attached, has, cable, preferWifi;
    unsigned now, doResult; NetProbeResult probe; bool probeBusy;
    std::vector<std::string> log; std::string lastSsid, lastPass; int lastPassMode, asked, askedSsid, reboots, screens, probes, cancels;
    Sim() { Reset(); }
    void Reset() {
        memset(&info, 0, sizeof(info)); info.enabled = 1; info.running = 1; info.ui = WIFI_UI_PICK_NETWORK; info.vid = 0x0BDA; info.pid = 0x8179;
        info.driver = 1; seen.clear(); saved.clear(); attached = has = true; cable = preferWifi = false; now = 1000; doResult = ANYLINK_WIFI_R_OK;
        probe = NETPROBE_BUSY; probeBusy = false; log.clear(); lastSsid = lastPass = ""; lastPassMode = -1; asked = askedSsid = reboots = screens = probes = cancels = 0;
    }
    int Count(const std::string& s) const { return static_cast<int>(std::count(log.begin(), log.end(), s)); }
    bool HasWifi() { return has; }
    bool Attached() { return attached; }
    bool Info(AnyLinkWifiInfo& o) { o = info; return true; }
    int List(unsigned long kind, AnyLinkWifiNet* out, int cap) {
        const std::vector<AnyLinkWifiNet>& v = kind == ANYLINK_WIFI_LIST_SAVED ? saved : seen;
        int n = 0; for (; n < static_cast<int>(v.size()) && n < cap; ++n) out[n] = v[n];
        return n;
    }
    unsigned Do(unsigned long op, unsigned long value, const AnyLinkWifiRequest* r) {
        static const char* const kOp[] = { "enable", "scan", "save", "forget", "join" };
        const std::string name = r ? std::string(reinterpret_cast<const char*>(r->ssid), r->ssidLen) : "";
        log.push_back(op < 5 ? std::string(kOp[op]) + (op >= 2 ? " " + name : "") : "?");
        if (op == ANYLINK_WIFI_DO_ENABLE) { info.enabled = static_cast<unsigned char>(value); return ANYLINK_WIFI_R_OK; }
        if ((op == ANYLINK_WIFI_DO_SAVE) && r) { lastSsid = name; lastPass.assign(r->pass, r->passLen); lastPassMode = r->passMode; }
        return op == ANYLINK_WIFI_DO_SAVE || op == ANYLINK_WIFI_DO_JOIN ? doResult : ANYLINK_WIFI_R_OK;
    }
    bool ConsoleHasAddress() { return cable; }
    bool PreferWifi() { return preferWifi; }
    void AskSsid() { ++askedSsid; }
    void AskPassword(const AnyLinkWifiRequest& net, unsigned char) { ++asked; CHECK(net.passLen == 0 && net.pass[0] == 0); }
    bool ProbeStart() { if (probeBusy) return false; ++probes; return true; }
    void ProbeCancel() { ++cancels; }
    NetProbeResult ProbeState() { return probe; }
    void Reboot() { ++reboots; }
    void OpenWifiScreen() { ++screens; }
    unsigned NowMs() { return now; }
};

static Sim g_h;
static WifiWizard g_w;
static PadKeys Key(char c) {
    PadKeys k; memset(&k, 0, sizeof(k));
    switch (c) { case 'u': k.up = 1; break; case 'd': k.down = 1; break; case 'A': k.a = 1; break; case 'B': k.b = 1; break; case 'X': k.x = 1; break; case 'Y': k.y = 1; break; }
    return k;
}
static bool Step(char c = 0) { g_h.now += 600; return g_w.Update(g_h, Key(c)); }
static void Wait(int ms) { for (int t = 0; t < ms; t += 600) Step(); }
static void Open() { g_h.Reset(); g_w.Open(g_h); }

static void AllLangs(const char* name) {
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            Frame(name, MT_HUB_WIZ_WIFI,
                  [](float x, float y, float w, float h) { g_w.Draw(g_r, kSkin, g_h, x, y, w, h); },
                  [](char c) { return g_w.Prompt(c); });
        }
    }
    MSetLang(ML_EN);
}

static void TestHttp() {
    const char ok[] = "HTTP/1.1 200 OK\r\nContent-Length: 8\r\n\r\nsuccess\n";
    CHECK(NetProbe_Classify(ok, sizeof(ok) - 1) == NETPROBE_OK);
    CHECK(NetProbe_Classify(ok, sizeof(ok) - 4) == NETPROBE_NOREPLY);
    CHECK(NetProbe_Classify(NULL, 0) == NETPROBE_NOREPLY);
    CHECK(NetProbe_Classify("SSH-2.0-dropbear\r\n", 18) == NETPROBE_NOREPLY);
    const char redir[] = "HTTP/1.1 302 Found\r\nLocation: http://login.example/\r\n\r\n";
    CHECK(NetProbe_Classify(redir, sizeof(redir) - 1) == NETPROBE_PORTAL);
    const char page[] = "HTTP/1.0 200 OK\r\n\r\n<html>Sign in</html>";
    CHECK(NetProbe_Classify(page, sizeof(page) - 1) == NETPROBE_PORTAL);
    const char err[] = "HTTP/1.1 503 Unavailable\r\n\r\n";
    CHECK(NetProbe_Classify(err, sizeof(err) - 1) == NETPROBE_NOREPLY);
    // La peticion no lleva nada de la consola ni del usuario.
    CHECK(std::string(NETPROBE_REQUEST) == "GET /success.txt HTTP/1.1\r\nHost: detectportal.firefox.com\r\nConnection: close\r\n\r\n");
}

static void TestCheck() {
    AnyLinkWifiInfo i; memset(&i, 0, sizeof(i));
    CHECK(WifiWiz_Adapter(false, true, &i) == WWA_NO_PLUGIN && WifiWiz_Adapter(true, false, &i) == WWA_OLD_PLUGIN);
    CHECK(WifiWiz_Adapter(true, true, &i) == WWA_OFF);
    i.enabled = 1; CHECK(WifiWiz_Adapter(true, true, &i) == WWA_RESTART);
    i.running = 1; CHECK(WifiWiz_Adapter(true, true, &i) == WWA_NO_ADAPTER);
    static const struct { WifiWizAdapter a; const char* name; } kCase[] = {
        { WWA_NO_PLUGIN, "wifi_sin_plugin" }, { WWA_OLD_PLUGIN, "wifi_plugin_viejo" }, { WWA_OFF, "wifi_apagado" }, { WWA_RESTART, "wifi_reiniciar" },
        { WWA_NO_ADAPTER, "wifi_sin_adaptador" }, { WWA_NO_DRIVER, "wifi_sin_driver" }, { WWA_FW, "wifi_falta_fw" }, { WWA_ERROR, "wifi_error" },
        { WWA_MEMORY, "wifi_sin_memoria" },
        { WWA_STARTING, "wifi_cargando" }, { WWA_READY, "wifi_listo" }
    };
    for (int c = 0; c < 11; ++c) {
        g_h.Reset();
        AnyLinkWifiInfo& s = g_h.info;
        switch (kCase[c].a) {
            case WWA_NO_PLUGIN: g_h.attached = false; break;
            case WWA_OLD_PLUGIN: g_h.has = false; break;
            case WWA_OFF: s.enabled = 0; break;
            case WWA_RESTART: s.running = 0; break;
            case WWA_NO_ADAPTER: s.ui = WIFI_UI_NONE; s.vid = 0; break;
            case WWA_NO_DRIVER: s.ui = WIFI_UI_NO_DRIVER; break;
            case WWA_FW: s.ui = WIFI_UI_FW_MISSING; break;
            case WWA_ERROR: s.ui = WIFI_UI_ADAPTER_ERROR; break;
            case WWA_MEMORY: s.ui = WIFI_UI_LOW_MEMORY; break;
            case WWA_STARTING: s.ui = WIFI_UI_STARTING; break;
            default: break;
        }
        g_w.Open(g_h); CHECK(g_w.Adapter() == kCase[c].a && g_w.Step() == WW_CHECK);
        AllLangs(kCase[c].name);
    }
    g_h.preferWifi = true; AllLangs("wifi_listo_prioridad");
    // Activar no hace efecto hasta reiniciar, y solo se reinicia al pedirlo.
    g_h.Reset(); g_h.info.enabled = 0; g_h.info.running = 0; g_w.Open(g_h); Step('A');
    CHECK(g_h.Count("enable") == 1 && g_w.Adapter() == WWA_RESTART && g_h.reboots == 0);
    Step('A'); CHECK(g_h.reboots == 1);
    Open(); Step('Y'); CHECK(g_h.screens == 1);
    Open(); CHECK(!Step('B') && g_h.log.empty());
}

static void Lists() {
    g_h.seen.push_back(Net("Casa", WIFI_NET_WPA2, -52));
    g_h.seen.push_back(Net("Una red con un nombre de 32 cars", WIFI_NET_WPA2_WPA3, -71));
    g_h.seen.push_back(Net("Cafe libre", WIFI_NET_OPEN, -66));
    g_h.seen.push_back(Net("Oficina", WIFI_NET_ENTERPRISE, -60, 0));
}
static void ToNets() { Open(); Lists(); Step('A'); }
static void ToConnect() { ToNets(); Step('A'); g_w.PassTyped(g_h, L"una-clave-larga"); }
static void Joined(unsigned ip) {
    g_h.info.ui = WIFI_UI_CONNECTED; g_h.info.ssidLen = 4; memcpy(g_h.info.ssid, "Casa", 4); g_h.info.ip = ip; g_h.info.rssi = -55;
}

static void TestNets() {
    ToNets();
    CHECK(g_w.Step() == WW_NETS && g_w.Nets() == 4 && g_h.Count("scan") == 1);
    AllLangs("wifi_redes");
    // La busqueda corta la conexion: estando conectado no se lanza sola.
    g_h.Reset(); Joined(0xC0A80132u); g_w.Open(g_h); Step('A'); CHECK(g_h.Count("scan") == 0);
    Step('X'); CHECK(g_h.Count("scan") == 1);
    ToNets(); Step('d'); Step('d'); Step('d'); Step('A');
    CHECK(g_w.Step() == WW_NETS && g_w.Notice() != MT_COUNT && g_h.Count("save Oficina") == 0);
    AllLangs("wifi_no_compatible");
    // Red abierta: sin teclado.
    ToNets(); Step('d'); Step('d'); Step('A');
    CHECK(g_h.asked == 0 && g_w.Step() == WW_CONNECT && g_h.lastPassMode == ANYLINK_WIFI_PASS_NONE);
    // Red oculta: nombre y clave.
    ToNets(); for (int i = 0; i < 4; ++i) Step('d'); Step('A'); CHECK(g_h.askedSsid == 1);
    g_w.SsidTyped(g_h, L"Oculta"); CHECK(g_h.asked == 1);
    g_w.PassTyped(g_h, L"una-clave-larga"); CHECK(g_w.Step() == WW_CONNECT && g_h.lastSsid == "Oculta" && g_w.Added());
    // Cancelar el teclado no guarda nada.
    ToNets(); Step('A'); CHECK(g_h.asked == 1); Wait(1200); Step('B'); CHECK(g_h.Count("save Casa") == 0 && g_h.Count("forget Casa") == 0);
    // Una red guardada se une sin pedir clave.
    ToNets(); g_h.seen[0].flags |= ANYLINK_WIFI_NET_SAVED; g_h.saved.push_back(g_h.seen[0]); Wait(600); Step('A');
    CHECK(g_h.Count("join Casa") == 1 && g_h.asked == 0 && !g_w.Added());
    Step('B'); CHECK(g_h.Count("forget Casa") == 0 && g_w.Step() == WW_NETS);
    // Sin sitio.
    ToNets(); g_h.doResult = ANYLINK_WIFI_R_FULL; Step('A'); g_w.PassTyped(g_h, L"una-clave-larga");
    CHECK(g_w.Step() == WW_NETS && g_w.Notice() == MT_WIFI_FULL && !g_w.Added());
}

static void Fails(const char* shot, WifiWizResult want, unsigned ui, unsigned reason, int wait) {
    ToConnect(); g_h.info.ui = ui; g_h.info.reason = static_cast<unsigned char>(reason); g_h.info.detail = 17; Wait(wait);
    CHECK(g_w.Step() == WW_RESULT && g_w.Result() == want);
    if (g_w.Result() != want) printf("  %s: resultado %d\n", shot, g_w.Result());
    AllLangs(shot);
    Step('B'); CHECK(g_w.Step() == WW_NETS && g_h.Count("forget Casa") == 1);
}

static void TestConnect() {
    ToConnect();
    CHECK(g_w.Step() == WW_CONNECT && g_h.Count("save Casa") == 1 && g_h.lastPass == "una-clave-larga" && g_w.Added());
    AllLangs("wifi_conectando");
    // Un fallo de antes no cuenta en los primeros instantes.
    g_h.info.ui = WIFI_UI_WRONG_KEY; Step(); CHECK(g_w.Step() == WW_CONNECT);
    Fails("wifi_clave_mala", WWR_KEY, WIFI_UI_WRONG_KEY, WIFI_REASON_WRONG_KEY, 3600);
    Fails("wifi_no_esta", WWR_SIGNAL, WIFI_UI_NOT_FOUND, 0, 31000);
    Fails("wifi_sin_senal", WWR_SIGNAL, WIFI_UI_RETRYING, WIFI_REASON_ASSOC_TIMEOUT, 31000);
    Fails("wifi_seguridad", WWR_SECURITY, WIFI_UI_SECURITY, 0, 3600);
    Fails("wifi_rechazo", WWR_REJECTED, WIFI_UI_RETRYING, WIFI_REASON_ASSOC_REJECTED, 31000);
    Fails("wifi_tarde", WWR_TIMEOUT, WIFI_UI_CONNECTING, 0, 31000);
    ToConnect(); g_h.info.vid = 0; Wait(3600); CHECK(g_w.Result() == WWR_ADAPTER); AllLangs("wifi_sin_adaptador_a_medias");
    // Reintentar con la clave mal vuelve a pedirla.
    ToConnect(); g_h.info.ui = WIFI_UI_WRONG_KEY; Wait(3600); Step('A'); CHECK(g_h.asked == 2);
    g_w.PassTyped(g_h, L"otra-clave-larga"); CHECK(g_w.Step() == WW_CONNECT && g_h.lastPass == "otra-clave-larga");
    g_h.info.ui = WIFI_UI_PICK_NETWORK; g_w.Leave(g_h); CHECK(g_h.Count("forget Casa") == 1);
    // Cancelar mientras se une.
    ToConnect(); Step('B'); CHECK(g_w.Step() == WW_NETS && g_h.Count("forget Casa") == 1);
}

static void ToTest(unsigned ip) { ToConnect(); Joined(ip); Wait(3600); }

static void TestInternet() {
    ToTest(0xC0A80132u);
    CHECK(g_w.Step() == WW_TEST && g_h.probes == 1); AllLangs("wifi_probando");
    g_h.probe = NETPROBE_OK; Step(); CHECK(g_w.Result() == WWR_OK); AllLangs("wifi_bien");
    CHECK(!Step('A') && g_h.Count("forget Casa") == 0);
    g_w.Leave(g_h); CHECK(g_h.Count("forget Casa") == 0);
    static const struct { NetProbeResult p; WifiWizResult r; const char* shot; } kP[3] = {
        { NETPROBE_DNS, WWR_DNS, "wifi_dns" }, { NETPROBE_NOREPLY, WWR_NOREPLY, "wifi_sin_respuesta" }, { NETPROBE_PORTAL, WWR_PORTAL, "wifi_portal" } };
    for (int i = 0; i < 3; ++i) {
        ToTest(0xC0A80132u); g_h.probe = kP[i].p; Step(); CHECK(g_w.Result() == kP[i].r); AllLangs(kP[i].shot);
        CHECK(!Step('A') && g_h.Count("forget Casa") == 0);                         // guardar la red
        ToTest(0xC0A80132u); g_h.probe = kP[i].p; Step(); Step('B'); CHECK(g_h.Count("forget Casa") == 1 && g_w.Step() == WW_NETS);
    }
    // El servidor no contesta nunca: hay un limite.
    ToTest(0xC0A80132u); Wait(27000); CHECK(g_w.Result() == WWR_NOREPLY && g_h.cancels == 1);
    // Sin direccion: DHCP; con 169.254 tambien.
    ToTest(0); CHECK(g_h.probes == 0); Wait(21000); CHECK(g_w.Result() == WWR_DHCP); AllLangs("wifi_dhcp");
    ToTest(0xA9FE0105u); g_h.cable = true; Wait(21000); CHECK(g_w.Result() == WWR_DHCP);
    ToTest(0); g_h.info.rssi = -88; Wait(21000); CHECK(g_w.Result() == WWR_SIGNAL);
    // Manda el cable: se dice, y no se prueba internet por el Wi-Fi.
    ToTest(0); g_h.cable = true; Wait(21000); CHECK(g_w.Result() == WWR_CABLE && g_h.probes == 0); AllLangs("wifi_cable");
    g_h.cable = false; g_h.info.ip = 0xC0A80132u; Step('X'); Wait(600); CHECK(g_w.Step() == WW_TEST && g_h.probes == 1);
    // Cancelar la prueba no deja la red guardada.
    ToTest(0xC0A80132u); Step('B'); CHECK(g_h.cancels == 1 && g_h.Count("forget Casa") == 1 && g_w.Step() == WW_NETS);
    ToTest(0xC0A80132u); g_w.Leave(g_h); CHECK(g_h.cancels == 1 && g_h.Count("forget Casa") == 1);
    // La anterior prueba aun se esta cerrando: se espera.
    ToConnect(); g_h.probeBusy = true; Joined(0xC0A80132u); Wait(3000); CHECK(g_h.probes == 0 && g_w.Step() == WW_TEST); g_h.probeBusy = false; Step(); CHECK(g_h.probes == 1);
}

int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    MSetLang(ML_EN);
    TestHttp(); TestCheck(); TestNets(); TestConnect(); TestInternet();
    g_v.Release(g_r); g_r.Shutdown(); CHECK(g_fakeTextures == 0);
    return Finish("test_wizard_wifi");
}
