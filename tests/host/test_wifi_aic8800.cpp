// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W5: driver del AIC8800D80 (aic_wifi), redes guardadas (wifi_ini) y
// conexion automatica (wifi_link) con un firmware simulado al otro lado del USB.
// El formato de los mensajes sale de docs/wifi/AIC8800_WIFI.md: la prueba
// comprueba coherencia, no que el firmware real se comporte igual.
#include "wifi_sim_ap.h"
#include "../../manager/i18n.h"
#include "../../manager/report_builder.h"
#include "../../src/wifi/aic8800/aic_usb_boot.h"
#include "../../src/wifi/aic8800/aic_wifi.h"
#include <deque>
#include <string>
#include <vector>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

typedef std::vector<u8> Frame;
static const u8 kMac[6]  = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };
static const u8 kAp[6]   = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const u8 kAp5[6]  = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x56 };
static const u8 kPc[6]   = { 0x02, 0x01, 0x02, 0x03, 0x04, 0x05 };
static const u8 kAll[6]  = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static const char kPass[] = "Zorro-Lunar_77";
static const u8 kRsne[22] = { 0x30, 20, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 2, 0, 0 };

static void Add(Frame& f, const void* p, u32 n) { const u8* b = (const u8*)p; f.insert(f.end(), b, b + n); }
static void Add16(Frame& f, u32 v) { f.push_back((u8)v); f.push_back((u8)(v >> 8)); }
static u32 L32(const u8* p) { return WbLe16(p) | ((u32)WbLe16(p + 2) << 16); }

static bool PskToPmk(const char* pass, u32 len, const u8* ssid, u8 ssidLen, u8 out[32]) {
    if (len == 64) { const Bytes b(pass); memcpy(out, b.d, 32); return b.n == 32; }
    WifiPbkdf2 j;
    if (!Wifi_Pbkdf2Begin(&j, (const u8*)pass, len, ssid, ssidLen, 4096, 32)) return false;
    while (!Wifi_Pbkdf2Step(&j, 4096)) {}
    memcpy(out, j.out, 32);
    return true;
}

struct Msg { u16 id; Frame p; };
struct Net { const char* ssid; const u8* bssid; u8 band; u16 freq; s8 rssi; bool secure; };

struct Rig {
    AicWifi* w;
    u32 now;
    // Firmware simulado
    std::vector<Msg> msgs;
    std::deque<Frame> toHost;
    std::vector<Frame> tx;
    std::vector<Net> air;
    int mute;               // mensaje que se queda sin respuesta
    int busyMsg;            // veces que el USB dice "ocupado"
    bool busyData, zeroMac, no5g, badFallback, refuseKey, refuseIf, dropCfm;
    u16 connectStatus;
    u8 nextKey;
    u32 pn[2];
    u16 seq;
    // Anfitrion
    std::string ini;
    bool haveIni;
    std::string log;
    std::vector<Frame> up;
    std::vector<u8> states;
    SimAp ap;

    Rig() {
        w = (AicWifi*)calloc(1, sizeof(AicWifi));
        now = 1000;
        mute = -1; busyMsg = 0;
        busyData = zeroMac = no5g = badFallback = refuseKey = refuseIf = dropCfm = haveIni = false;
        connectStatus = 0; nextKey = 1; pn[0] = pn[1] = 0; seq = 1;
        WifiUi_Set(WIFI_UI_NONE);
    }
    ~Rig() { free(w); }

    void Reply(u16 id, const Frame& p) {
        Frame f;
        Add16(f, 12 + (u32)p.size());
        f.push_back(0x11); f.push_back(0);
        Add16(f, id); Add16(f, 100); Add16(f, id >> 10); Add16(f, (u32)p.size());
        f.resize(f.size() + 4, 0);
        Add(f, p.empty() ? NULL : &p[0], (u32)p.size());
        while (f.size() & 3) f.push_back(0);
        toHost.push_back(f);
    }
    void ScanAnswer() {
        for (size_t i = 0; i < air.size(); ++i) {
            const Net& n = air[i];
            Frame f;
            f.push_back(0x80); f.push_back(0); Add16(f, 0);
            Add(f, kAll, 6); Add(f, n.bssid, 6); Add(f, n.bssid, 6); Add16(f, 0);
            f.resize(32, 0);
            Add16(f, 100); Add16(f, n.secure ? 0x11 : 0x01);
            f.push_back(0); f.push_back((u8)strlen(n.ssid)); Add(f, n.ssid, (u32)strlen(n.ssid));
            static const u8 r[10] = { 1, 8, 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x18, 0x30, 0x48 };
            static const u8 r5[10] = { 1, 8, 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
            Add(f, n.band ? r5 : r, 10);
            if (n.secure) Add(f, kRsne, 22);
            Frame p;
            Add16(p, (u32)f.size()); Add16(p, 0); Add16(p, n.freq);
            p.push_back(n.band); p.push_back(0); p.push_back(1); p.push_back((u8)n.rssi); Add16(p, 0);
            Add(p, &f[0], (u32)f.size());
            Reply(0x1004, p);
        }
        Reply(0x1001, Frame(1, 0));
    }
    static bool SendMsg(void* u, const u8* d, u32 len) {
        Rig* r = (Rig*)u;
        if (r->busyMsg) { --r->busyMsg; return false; }
        if (len < 16 || WbLe16(d) != len - 4 || d[2] != 0x11 || WbLe16(d + 14) > len - 16) { ck(false, "mensaje bien formado"); return true; }
        Msg m;
        m.id = WbLe16(d + 8);
        ck(WbLe16(d + 10) == (m.id >> 10) && WbLe16(d + 12) == 100, "tarea y origen del mensaje");
        m.p.assign(d + 16, d + 16 + WbLe16(d + 14));
        r->msgs.push_back(m);
        if (m.id == r->mute) return true;
        Frame p;
        switch (m.id) {
            case 0x0400: Add(p, &m.p[0], 4); Add16(p, 0); Add16(p, 0x0007); r->Reply(0x0401, p); break;
            case 123: p.push_back(r->no5g ? 0 : 1); p.push_back(0); r->Reply(124, p); break;
            case 128: p.push_back(6); Add(p, "v6.4.3", 6); p.resize(64, 0); r->Reply(129, p); break;
            case 115: if (r->zeroMac) p.resize(6, 0); else Add(p, kMac, 6); r->Reply(116, p); break;
            case 4: p.resize(28, 0); r->Reply(5, p); break;
            case 6: p.push_back(r->refuseIf ? 1 : 0); p.push_back(3); r->Reply(7, p); break;
            case 36: p.push_back(r->refuseKey ? 1 : 0); p.push_back(r->nextKey++); r->Reply(37, p); break;
            case 0x1000: r->ScanAnswer(); r->Reply(0x1009, Frame()); break;
            case 0x1800:
                r->Reply(0x1801, Frame(1, 0));
                Add16(p, r->connectStatus); Add(p, &m.p[34], 6); p.push_back(0); p.push_back(3);
                p.push_back(5); p.push_back(1); p.push_back(1); p.resize(40, 0);
                r->Reply(0x1802, p);
                break;
            case 0x1803: r->Reply(0x1804, Frame()); p.resize(4, 0); r->Reply(0x1805, p); break;
            default: r->Reply(m.id + 1, Frame()); break;
        }
        return true;
    }
    static bool SendData(void* u, const u8* d, u32 len) {
        Rig* r = (Rig*)u;
        if (r->busyData) return false;
        r->tx.push_back(Frame(d, d + len));
        if (d[8] | d[9] | d[10] | d[11]) if (!r->dropCfm) {
            Frame f;
            Add16(f, 8); f.push_back(0x12); f.push_back(0);
            Add16(f, 0); Add16(f, 0); Add(f, d + 8, 4);
            r->toHost.push_back(f);
        }
        return true;
    }
    static void Log(void* u, bool err, const char* line) {
        Rig* r = (Rig*)u;
        r->log += err ? "[ERROR] [1] [WIFI-AIC] " : "[INFO] [1] [WIFI-AIC] ";
        r->log += line;
        r->log += "\r\n";
    }
    static bool Random(void*, u8* o, u32 n) { for (u32 i = 0; i < n; ++i) o[i] = (u8)(i * 7 + 3); return true; }
    static bool Fallback(void* u, u8 m[6]) { memcpy(m, kMac, 6); m[5] = ((Rig*)u)->badFallback ? 0 : 0x77; if (((Rig*)u)->badFallback) m[0] = 1; return true; }
    static void State(void* u, u8 s, u8) { ((Rig*)u)->states.push_back(s); }
    static void RxEth(void* u, const u8* e, u32 n) { ((Rig*)u)->up.push_back(Frame(e, e + n)); }
    static bool Load(void* u, WifiIni* o) {
        Rig* r = (Rig*)u;
        if (!r->haveIni) return false;
        WifiIni_Parse(r->ini.c_str(), (u32)r->ini.size(), o);
        return true;
    }

    void Boot(bool combo = true) {
        AicWifiIo io;
        io.user = this; io.sendMsg = SendMsg; io.sendData = SendData; io.log = Log; io.random = Random; io.fallbackMac = Fallback;
        WifiRegDomain reg;
        WifiReg_Resolve(&reg, "MX", 0);
        AicWifi_Init(w, &io, &reg, combo, now);
    }
    void Step() {
        now += 5;
        // Lo que hay ahora; lo que se conteste sale en la vuelta siguiente.
        std::deque<Frame> batch;
        batch.swap(toHost);
        for (size_t i = 0; i < batch.size(); ++i) AicWifi_OnRx(w, &batch[i][0], (u32)batch[i].size(), now);
        AicWifi_Tick(w, now);
    }
    void Run(u32 ms) { for (u32 t = 0; t < ms; t += 5) Step(); }
    bool Until(u8 state, u32 ms) { for (u32 t = 0; t < ms && w->core.state != state; t += 5) Step(); return w->core.state == state; }
    bool Ready() { Boot(); Run(500); return w->phase == AICW_READY; }
    bool StartNet() {
        WifiCoreHost h; memset(&h, 0, sizeof(h));
        h.ctx = this; h.state = State; h.rx_eth = RxEth;
        WifiLinkHost l; memset(&l, 0, sizeof(l)); l.ctx = this; l.load = Load; l.log = Log;
        return AicWifi_StartNet(w, &h, &l, now);
    }
    int Count(u16 id) const { int n = 0; for (size_t i = 0; i < msgs.size(); ++i) n += msgs[i].id == id; return n; }
    int IndexOf(u16 id) const { for (size_t i = 0; i < msgs.size(); ++i) if (msgs[i].id == id) return (int)i; return -1; }
    const Msg* Last(u16 id) const { for (size_t i = msgs.size(); i-- > 0;) if (msgs[i].id == id) return &msgs[i]; return NULL; }
    bool Logged(const char* s) const { return log.find(s) != std::string::npos; }

    // Trama del punto de acceso con su cabecera de recepcion. enc: 0 en claro, 1 unicast, 2 grupo.
    Frame Air(const u8* da, const u8* sa, u16 type, const u8* p, u32 n, int enc, bool reord = false, bool amsdu = false) {
        Frame f;
        f.push_back(0x88); f.push_back(enc ? 0x42 : 0x02); Add16(f, 0);
        Add(f, da, 6); Add(f, w->bssid, 6); Add(f, sa, 6);
        Add16(f, (seq++ & 0xFFF) << 4); Add16(f, amsdu ? 0x80 : 0);
        if (enc) {
            const u32 v = ++pn[enc - 1];
            const u8 h[8] = { (u8)v, (u8)(v >> 8), 0, (u8)(0x20 | (enc == 2 ? 0x40 : 0)), (u8)(v >> 16), 0, 0, 0 };
            Add(f, h, 8);
        }
        if (!amsdu) {
            const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, (u8)(type >> 8), (u8)type };
            Add(f, llc, 8);
        }
        Add(f, p, n);
        if (enc) f.resize(f.size() + 8, 0xEE);      // MIC, que el firmware deja puesto
        return Wrap(f, enc ? 3 : 0, reord);
    }
    static Frame Wrap(const Frame& mpdu, u8 decr, bool reord) {
        Frame f(60, 0);
        WbPutLe16(&f[0], (u32)mpdu.size());
        f[14] = 1; f[17] = (u8)-47;
        f[36] = (u8)(decr << 2);
        f[48] = reord ? 0x20 : 0;
        Add(f, &mpdu[0], (u32)mpdu.size());
        return f;       // por USB no hay relleno: la siguiente empieza en el byte que toque
    }
    void Rx(const Frame& f) { AicWifi_OnRx(w, &f[0], (u32)f.size(), now); }

    // Ultimo EAPOL enviado; 0 si no lo es.
    u32 Eapol(u8* out) {
        for (size_t i = tx.size(); i-- > 0;) {
            const Frame& f = tx[i];
            if (f[24] != 0x88 || f[25] != 0x8E) continue;
            const u32 n = WbLe16(&f[4]);
            memcpy(out, &f[32], n);
            return n;
        }
        return 0;
    }
    bool Handshake(const char* pass) {
        u8 pmk[32], m[600], e[600];
        ck(PskToPmk(pass, (u32)strlen(pass), w->core.ssid, w->core.ssidLen, pmk), "PMK del punto de acceso");
        ap.Init(w->bssid, kMac, pmk, kRsne, 22);
        u32 n = ap.M1(m);
        Rx(Air(kMac, w->bssid, 0x888E, m, n, 0));
        Run(10);
        n = Eapol(e);
        if (!ap.TakeM2(e, n, w->core.rsne, w->core.rsneLen)) return false;
        n = ap.M3(m);
        Rx(Air(kMac, w->bssid, 0x888E, m, n, 0));
        Run(60);
        n = Eapol(e);
        return ap.TakeReply(e, n, 0x030A);
    }
    bool Join(const char* pass = kPass) {
        if (!Until(WIFI_ST_HANDSHAKE, 8000)) return false;
        return Handshake(pass) && w->core.state == WIFI_ST_CONNECTED && w->portOpen;
    }
};

static Net N(const char* s, const u8* b, u8 band, u16 freq, s8 rssi, bool sec) { Net n = { s, b, band, freq, rssi, sec }; return n; }
static std::string Ini(const char* ssid, const char* pass) {
    return std::string("ssid=") + ssid + "\r\n" + (pass ? std::string("password=") + pass + "\r\n" : std::string());
}
static bool HomeRig(Rig& r) {
    r.air.push_back(N("Casa", kAp, 0, 2437, -47, true));
    r.haveIni = true;
    r.ini = Ini("Casa", kPass);
    return r.Ready() && r.StartNet();
}
static Frame Eth(const u8* da, const u8* sa, u16 type, u32 payload, u8 fill) {
    Frame f;
    Add(f, da, 6); Add(f, sa, 6); f.push_back((u8)(type >> 8)); f.push_back((u8)type);
    f.resize(14 + payload, fill);
    return f;
}

static void TestBringUp() {
    Rig r;
    ck(r.Ready(), "el firmware simulado llega a listo");
    static const u16 order[] = { 0x0400, 123, 128, 119, 105, 115, 0, 4, 0x1400, 0x1402, 2, 101, 6 };
    bool same = r.msgs.size() == 13;
    for (int i = 0; same && i < 13; ++i) same = r.msgs[i].id == order[i];
    ck(same, "pasos en orden, uno cada vez");
    ck(memcmp(r.w->mac, kMac, 6) == 0 && r.w->vif == 3 && r.w->has5g, "MAC, interfaz y 5 GHz");
    ck(r.Logged("Version del firmware: v6.4.3.") && r.Logged("MAC 02:AA:BB:CC:DD:EE") && r.Logged("Chip 0x00070000"),
       "chip, version y MAC en el log");
    static const u32 sizes[][2] = { { 123, 4 }, { 119, 95 }, { 105, 24 }, { 0x1400, 110 }, { 0x1402, 254 }, { 2, 72 }, { 101, 16 }, { 6, 10 } };
    for (int i = 0; i < 8; ++i) ck(r.Last((u16)sizes[i][0]) && r.Last((u16)sizes[i][0])->p.size() == sizes[i][1], "tamano del mensaje");
    ck(r.Last(101)->p[0] == 1 && memcmp(&r.Last(6)->p[2], kMac, 6) == 0, "convivencia encendida y MAC en la interfaz");
    const Frame& ch = r.Last(0x1402)->p;
    ck(ch[252] == 11 || ch[252] == 13, "canales de 2.4 GHz");
    ck(ch[253] > 8 && WbLe16(&ch[84]) == 5180 && WbLe16(&ch[0]) == 2412, "canales de 5 GHz y sus frecuencias");
    const Frame& cfg = r.Last(0x1400)->p;
    bool he = false;
    for (int i = 44; i < 100; ++i) he = he || cfg[i] != 0;
    ck(!he && cfg[105] == 0 && cfg[107] == 0 && cfg[103] == 1 && cfg[104] == 1, "HT y VHT, sin HE ni ahorro de energia");

    Rig solo;
    solo.no5g = true; solo.busyMsg = 7;
    solo.Boot(false); solo.Run(800);
    ck(solo.w->phase == AICW_READY && !solo.w->has5g && solo.Last(0x1402)->p[253] == 0 && solo.Last(101)->p[0] == 0,
       "sin 5 GHz ni Bluetooth; el USB ocupado solo retrasa");

    Rig z;
    z.zeroMac = true;
    ck(z.Ready() && z.w->mac[5] == 0x77 && z.Logged("generada"), "sin MAC propia, la de reserva");
    Rig z2;
    z2.zeroMac = z2.badFallback = true;
    ck(!z2.Ready() && z2.w->phase == AICW_FAILED && z2.Logged("no tiene direccion MAC"), "sin ninguna MAC no sigue");
    Rig f;
    f.refuseIf = true;
    ck(!f.Ready() && f.w->phase == AICW_FAILED, "interfaz rechazada");
}

static void TestBringUpTimeouts() {
    static const u16 ids[] = { 0x0400, 123, 128, 119, 105, 115, 0, 4, 0x1400, 0x1402, 2, 101, 6 };
    for (int i = 0; i < 13; ++i) {
        Rig r;
        r.mute = ids[i];
        r.Boot();
        r.Run(ids[i] == 105 ? 11500 : 5500);
        const bool waiting = r.w->phase == AICW_BRINGUP;
        r.Run(1500);
        std::string want = std::string("sin respuesta al paso \"") + AicWifi_StepName((u8)i) + "\"";
        ck(waiting && r.w->phase == AICW_FAILED && r.Logged(want.c_str()), want.c_str());
        const size_t n = r.msgs.size();
        r.Run(200);
        ck(r.msgs.size() == n, "tras el fallo no envia nada mas");
    }
    Rig p;
    ck(p.Ready(), "listo");
    p.Reply(149, Frame(8, 0));
    p.Step();
    ck(p.w->phase == AICW_FAILED && p.Logged("se ha parado"), "el firmware se cae: hay que empezar de nuevo");
}

static void TestMissingFirmware() {
    ck(AicWifi_BootUi(AIC_BOOT_MISSING, 0) == WIFI_UI_FW_MISSING && AicWifi_BootUi(AIC_BOOT_CORRUPT, 0) == WIFI_UI_FW_CORRUPT &&
       AicWifi_BootUi(AIC_BOOT_FAILED, 0) == WIFI_UI_ADAPTER_ERROR && AicWifi_BootUi(AIC_BOOT_LOADING, 99999) == WIFI_UI_STARTING,
       "firmware ausente, danado o fallido: estado del Manager");
    ck(AicWifi_BootUi(AIC_BOOT_STARTED, 100) == WIFI_UI_STARTING && AicWifi_BootUi(AIC_BOOT_STARTED, 40000) == WIFI_UI_NONE &&
       AicWifi_BootUi(AIC_BOOT_IDLE, 0) == WIFI_UI_NONE, "arrancado: se espera un rato a que vuelva");
}

// El Manager elige el texto por el numero de estado.
static void TestTexts() {
    ck(MT_WIFI_CONNECTED - MT_WIFI_STARTING == WIFI_UI_CONNECTED - WIFI_UI_STARTING && WIFI_UI_COUNT == WIFI_UI_LOW_MEMORY + 1 &&
       MT_WIFI_LOW_MEMORY - MT_WIFI_STARTING == WIFI_UI_LOW_MEMORY - WIFI_UI_STARTING &&
       MT_WIFI_NO_DRIVER - MT_WIFI_STARTING == WIFI_UI_NO_DRIVER - WIFI_UI_STARTING &&
       MT_WIFI_FW_REPAIR - MT_WIFI_STARTING == WIFI_UI_FW_REPAIR - WIFI_UI_STARTING &&
       MT_WIFI_FW_MISSING - MT_WIFI_STARTING == WIFI_UI_FW_MISSING - WIFI_UI_STARTING &&
       MT_WIFI_WRONG_KEY - MT_WIFI_STARTING == WIFI_UI_WRONG_KEY - WIFI_UI_STARTING, "un texto por estado, en el mismo orden");
    for (int l = 0; l < ML_COUNT; ++l) {
        MSetLang(l);
        bool ok = true;
        for (int i = MT_WIFI_STARTING; i <= MT_WIFI_NO_DRIVER; ++i) {
            const char* t = MText((ManagerText)i);
            ok = ok && (strncmp(t, "WI-FI: ", 7) == 0 || strncmp(t, "WLAN: ", 6) == 0 || strncmp(t, "WI-FI\xEF\xBC\x9A", 8) == 0);
        }
        const char* fw = MText(MT_WIFI_FW_MISSING);
        ok = ok && strstr(fw, "AIC8800") && strstr(fw, "ANYLINK") && !strstr(fw, "Usb:");  // se instala solo: no se pide copiarlo
        ck(ok && !strstr(MText(MT_WIFI_NO_NETWORK), "wifi.ini"), "textos del Wi-Fi en este idioma");
    }
}

static void TestScan() {
    Rig r;
    r.air.push_back(N("Casa", kAp, 0, 2437, -47, true));
    r.air.push_back(N("Casa 5G", kAp5, 1, 5180, -60, true));
    r.air.push_back(N("Caf\xC3\xA9 \"x\"", kPc, 0, 2412, -80, false));
    ck(r.Ready() && r.StartNet(), "red en marcha");
    r.Run(300);
    ck(r.Count(0x1000) == 1 && r.w->core.table.count == 3, "una busqueda, tres redes");
    ck(r.Logged("\"Casa\" 2.4 GHz canal 6, -47 dBm, ") && r.Logged("\"Casa 5G\" 5 GHz canal 36, -60 dBm, ") &&
       r.Logged("Caf\\xC3\\xA9 \\x22x\\x22"), "lista con banda, canal y senal; nombres raros escapados");
    ck(r.Logged("No hay wifi.ini") && WifiUi_Get() == WIFI_UI_NO_NETWORK_SET && r.Count(0x1800) == 0, "sin wifi.ini no conecta");
    const Msg* s = r.Last(0x1000);
    ck(s->p.size() == 376 && s->p[367] > 20 && s->p[368] == 1 && s->p[366] == 3 && s->p[352] == 0xFF, "peticion de busqueda");
    r.Run(16000);
    ck(r.Count(0x1000) == 1, "sin redes guardadas no sigue buscando");
    r.haveIni = true;
    r.ini = Ini("Casa 5G", kPass);
    r.Run(15500);
    ck(r.Logged("wifi.ini leido: 1 redes") && r.Count(0x1800) == 1, "el archivo se lee sin reiniciar");
    const Msg* c = r.Last(0x1800);
    ck(c->p.size() == 320 && c->p[0] == 7 && memcmp(&c->p[1], "Casa 5G", 7) == 0 && memcmp(&c->p[34], kAp5, 6) == 0 &&
       WbLe16(&c->p[40]) == 5180 && c->p[42] == 1 && L32(&c->p[48]) == 9 && c->p[52] == 0x88 && c->p[53] == 0x8E &&
       WbLe16(&c->p[54]) == 22 && c->p[61] == 3 && c->p[64] == 0x30, "peticion de conexion a 5 GHz");
    ck(r.Join(), "conectado a 5 GHz");

    Rig h;
    h.air.push_back(N("", kAp, 0, 2437, -47, true));
    h.haveIni = true;
    h.ini = "ssid=Secreta\nhidden=1\npassword=12345678\n";
    ck(h.Ready() && h.StartNet(), "red oculta: listo");
    h.Run(300);
    ck(h.Last(0x1000)->p[368] == 2 && h.Last(0x1000)->p[252 + 33] == 7 && memcmp(&h.Last(0x1000)->p[252 + 34], "Secreta", 7) == 0 &&
       WifiUi_Get() == WIFI_UI_NOT_FOUND, "red oculta: se pregunta por su nombre");
}

static void TestConnect() {
    Rig r;
    ck(HomeRig(r) && r.Until(WIFI_ST_HANDSHAKE, 8000), "asociado");
    ck(!r.w->portOpen && r.Count(0x1404) == 0 && r.Count(36) == 0, "sin claves ni puerto antes del saludo");
    Frame e = Eth(kPc, kMac, 0x0800, 60, 0x33);
    ck(!AicWifi_SendEthernet(r.w, &e[0], (u32)e.size(), r.now), "sin conexion no se envia");
    ck(r.Handshake(kPass) && r.w->core.state == WIFI_ST_CONNECTED, "saludo WPA2 completo");
    ck(r.Count(36) == 2 && r.Count(0x1404) == 1 && r.Last(0x1404) > r.Last(36) && r.w->portOpen, "dos claves y luego el puerto");
    int first = r.IndexOf(36);
    const Frame& pk = r.msgs[first].p;
    const Frame& gk = r.Last(36)->p;
    ck(pk.size() == 44 && pk[1] == 5 && pk[4] == 16 && memcmp(&pk[8], r.ap.ptk + 32, 16) == 0 && pk[40] == 2 && pk[41] == 3 && pk[43] == 1,
       "clave de pareja");
    ck(gk[0] == 1 && gk[1] == 0xFF && memcmp(&gk[8], r.ap.gtk, 16) == 0 && gk[43] == 0, "clave de grupo");
    ck(WifiUi_Get() == WIFI_UI_CONNECTED && r.Logged("Asociado") && r.Logged("Puerto abierto") && r.Logged("Enlace listo"), "log por pasos");
    for (size_t i = 0; i < r.tx.size(); ++i) {
        const Frame& f = r.tx[i];
        ck((f.size() & 3) == 0 && f[2] == 1 && (L32(&f[8]) & 0x80000000u) && f[28] == 3 && f[29] == 5 && memcmp(&f[12], kAp, 6) == 0,
           "saludo: alineado y con acuse");
    }

    // Datos
    r.tx.clear();
    ck(AicWifi_SendEthernet(r.w, &e[0], (u32)e.size(), r.now) && r.tx.size() == 1, "envio inmediato");
    const Frame& t = r.tx[0];
    ck(t.size() == 32 + 60 && WbLe16(&t[0]) == t.size() && WbLe16(&t[4]) == 60 && L32(&t[8]) == 0 &&
       memcmp(&t[12], &e[0], 14) == 0 && t[26] == 1 && t[27] == 0 && t[28] == 3 && t[29] == 5 && t[32] == 0x33, "descriptor de envio");
    for (u32 n = 46; n <= 1500; ++n) {
        Frame x = Eth(kPc, kMac, 0x0800, n, 1);
        r.tx.clear();
        const bool ok = AicWifi_SendEthernet(r.w, &x[0], (u32)x.size(), r.now) && r.tx.size() == 1;
        if (!ok || r.tx[0].size() % 512 == 0 || r.tx[0].size() < 32 + n || r.tx[0].size() > 33 + n) { ck(false, "tamano de envio"); break; }
    }
    ck(true, "ningun envio acaba en multiplo de 512");
    r.tx.clear();
    r.busyData = true;
    int ok = 0;
    for (int i = 0; i < 80; ++i) ok += AicWifi_SendEthernet(r.w, &e[0], (u32)e.size(), r.now) ? 1 : 0;
    ck(ok == AICW_TX_QUEUE && r.w->stats.txFull == 16, "cola llena: se descarta, no se bloquea");
    r.busyData = false;
    r.Step();
    ck(r.tx.size() == (size_t)AICW_TX_QUEUE, "la cola sale entera");

    u8 ip[46];
    memset(ip, 0, sizeof(ip));
    ip[0] = 0x45; ip[3] = 46; ip[9] = 17;
    r.up.clear();
    r.Rx(r.Air(kMac, kPc, 0x0800, ip, 46, 1));
    r.Rx(r.Air(kAll, kPc, 0x0800, ip, 46, 2));
    ck(r.up.size() == 2 && r.up[0].size() == 60 && memcmp(&r.up[0][0], kMac, 6) == 0 && memcmp(&r.up[0][6], kPc, 6) == 0 &&
       r.up[1][0] == 0xFF, "recepcion unicast y de grupo, sin el MIC");
}

static void TestAggregate() {
    Rig r;
    ck(HomeRig(r) && r.Join(), "conectado");
    u8 ip[47];
    memset(ip, 0, sizeof(ip));
    ip[0] = 0x45; ip[3] = 47;
    Frame all;
    for (int i = 0; i < 5; ++i) { Frame f = r.Air(kMac, kPc, 0x0800, ip, 47, 1); Add(all, &f[0], (u32)f.size()); }
    Frame m;
    Add16(m, 12); m.push_back(0x11); m.push_back(0); Add16(m, 67); m.resize(16, 0);
    Add(all, &m[0], 16);
    r.up.clear();
    Guarded g;
    AicWifi_OnRx(r.w, g.Put(&all[0], (u32)all.size()), (u32)all.size(), r.now);
    ck(r.up.size() == 5 && r.Logged("perdido la senal"), "varias tramas de tamano impar y un mensaje en la misma transferencia");
    Rng rng(77);
    for (u32 n = 0; n <= all.size(); ++n) AicWifi_OnRx(r.w, g.Put(&all[0], n), n, r.now);
    for (int i = 0; i < 20000; ++i) {
        Frame x = all;
        for (int k = 0; k < 4; ++k) x[rng.Next() % x.size()] = (u8)rng.Next();
        // Los avisos de fallo son validos aqui: solo importa no leer fuera.
        AicWifi_OnRx(r.w, g.Put(&x[0], (u32)x.size()), (u32)x.size(), r.now);
        if (r.w->phase == AICW_FAILED) r.w->phase = AICW_READY;
    }
    ck(true, "cortes y basura: ninguna lectura fuera del buffer");
}

// Descarga real: tramas TCP completas (1602 bytes con cabecera, no multiplo de
// 4) pegadas en una transferencia. Con relleno a 4 solo se leia la primera.
static void TestFullSizeAggregate() {
    Rig r;
    ck(HomeRig(r) && r.Join(), "conectado");
    u8 ip[1500];
    memset(ip, 0, sizeof(ip));
    ip[0] = 0x45; ip[2] = 1500 >> 8; ip[3] = 1500 & 0xFF; ip[9] = 6;
    r.up.clear();
    const u32 bad = r.w->stats.rxBad;
    int sent = 0;
    bool order = true;
    for (int t = 0; t < 20; ++t) {
        Frame all;
        for (;;) {
            ip[20] = (u8)sent;
            Frame f = r.Air(kMac, kPc, 0x0800, ip, 1500, 1, true);
            if (t == 0 && all.empty()) ck((f.size() & 3) != 0, "la trama completa no es multiplo de 4");
            if (all.size() + 2 * f.size() > AICW_RX_BYTES) { Add(all, &f[0], (u32)f.size()); ++sent; break; }
            Add(all, &f[0], (u32)f.size());
            ++sent;
        }
        AicWifi_OnRx(r.w, &all[0], (u32)all.size(), r.now);
    }
    r.Run(100);
    for (size_t i = 0; i < r.up.size(); ++i) order = order && r.up[i].size() == 1514 && r.up[i][34] == (u8)i;
    ck(sent >= 200 && r.up.size() == (size_t)sent && order, "llegan todas y en orden");
    ck(r.w->stats.rxBad == bad && r.w->stats.rxTimeouts == 0, "ni ilegibles ni huecos");
    ck(r.w->rssi == -47, "la senal sale de una cabecera de verdad");

    // USBD no toca la longitud pedida: detras de lo recibido siguen las tramas de
    // la vez anterior, y antes se volvian a procesar.
    Frame buf;
    for (int i = 0; i < 6; ++i) { Frame f = r.Air(kMac, kPc, 0x0800, ip, 1500, 1, true); Add(buf, &f[0], (u32)f.size()); }
    AicWifi_OnRx(r.w, &buf[0], (u32)buf.size(), r.now);
    const size_t before = r.up.size();
    const u32 old = r.w->stats.rxOld;
    Frame one = r.Air(kMac, kPc, 0x0800, ip, 1500, 1, true);
    memcpy(&buf[0], &one[0], one.size());
    buf.resize(AICW_RX_BYTES, 0);
    AicWifi_OnRx(r.w, &buf[0], WifiUsb_RxBytes((u32)one.size(), AICW_RX_BYTES), r.now);
    ck(r.up.size() == before + 1 && r.w->stats.rxOld == old && r.w->stats.rxBad == bad, "solo lo recibido: nada viejo detras");
    AicWifi_OnRx(r.w, &buf[0], WifiUsb_RxBytes(0u, AICW_RX_BYTES), r.now);
    ck(r.up.size() == before + 1 && r.w->stats.rxOld == old, "una transferencia vacia no entrega nada");
    ck(WifiUsb_RxBytes(0xFFFFFFFFu, AICW_RX_BYTES) == AICW_RX_BYTES, "nunca mas que el bufer");
}

static void TestReorder() {
    Rig r;
    ck(HomeRig(r) && r.Join(), "conectado");
    u8 ip[50];
    memset(ip, 0, sizeof(ip));
    ip[0] = 0x45; ip[3] = 50;
    std::vector<Frame> f;
    for (int i = 0; i < 200; ++i) { ip[20] = (u8)i; f.push_back(r.Air(kMac, kPc, 0x0800, ip, 50, 1, true)); }
    r.up.clear();
    r.Rx(f[0]); r.Rx(f[2]); r.Rx(f[3]);
    ck(r.up.size() == 1, "un hueco retiene lo siguiente");
    r.Rx(f[1]);
    ck(r.up.size() == 4 && r.up[1][34] == 1 && r.up[2][34] == 2 && r.up[3][34] == 3, "en orden al llegar la que faltaba");
    r.Rx(f[2]);
    ck(r.up.size() == 4, "repetida: descartada");
    r.Rx(f[5]);
    r.Run(30);
    ck(r.up.size() == 4, "espera");
    r.Run(60);
    ck(r.up.size() == 5 && r.w->stats.rxTimeouts == 1, "el hueco vence a los 50 ms");
    r.Rx(f[4]);
    ck(r.up.size() == 5, "llega tarde: descartada");
    r.Rx(f[6]); r.Rx(f[100]);
    ck(r.up.size() == 6, "salto grande: la ventana avanza");
    r.Run(80);
    ck(r.up.size() == 7 && r.up[6][34] == 100, "y no se queda nada dentro");
    for (int i = 199; i > 100; --i) r.Rx(f[i]);
    r.Run(200);
    int used = 0;
    for (int i = 0; i < AICW_REORDER_POOL; ++i) used += r.w->pool[i].used;
    ck(used == 0, "la reserva queda libre");

    const u64 pn = r.pn[0];
    const size_t before = r.up.size();
    r.pn[0] = 5;
    r.Rx(r.Air(kMac, kPc, 0x0800, ip, 50, 1));
    ck(r.up.size() == before && r.w->stats.rxReplays != 0, "numero de paquete repetido: descartada");
    r.pn[0] = (u32)pn + 500;
    Frame bad = r.Air(kMac, kPc, 0x0800, ip, 50, 1);
    bad[36] = 0;
    r.Rx(bad);
    ck(r.up.size() == before && r.w->stats.rxUndecrypted == 1, "sin descifrar: descartada");
    Frame frag = r.Air(kMac, kPc, 0x0800, ip, 50, 1);
    frag[60 + 1] |= 4;
    r.Rx(frag);
    ck(r.up.size() == before && r.w->stats.rxFragments == 1, "fragmento: descartado");
    r.Rx(r.Air(kMac, kPc, 0x0800, ip, 50, 0));
    ck(r.up.size() == before, "datos en claro en una red WPA2: descartados");

    Frame a;
    for (int i = 0; i < 2; ++i) {
        Add(a, kMac, 6); Add(a, kPc, 6); a.push_back(0); a.push_back(58);
        const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, 8, 0 };
        Add(a, llc, 8); Add(a, ip, 50);
        while (i == 0 && a.size() & 3) a.push_back(0);
    }
    r.Rx(r.Air(kMac, kPc, 0, &a[0], (u32)a.size(), 1, false, true));
    ck(r.up.size() == before + 2, "A-MSDU: dos tramas");
    const u8 evil[40] = { 0xAA, 0xAA, 3, 0, 0, 0, 8, 0 };
    r.Rx(r.Air(kMac, kPc, 0, evil, 40, 1, false, true));
    ck(r.up.size() == before + 2, "A-MSDU falsificado: descartado");
}

static void TestDisconnect() {
    Rig r;
    ck(HomeRig(r) && r.Join(), "conectado");
    Frame why; Add16(why, 7); why.resize(4, 0);
    r.Reply(0x1805, why);
    r.Run(20);
    ck(r.w->core.state != WIFI_ST_CONNECTED && !r.w->linked && WifiUi_Get() == WIFI_UI_RETRYING && r.Logged("motivo 7") &&
       r.Logged("Conexion perdida") && r.Logged("Nuevo intento en 1 s"), "el punto de acceso corta");
    ck(r.Count(38) == 2, "claves borradas en el firmware");
    Frame e = Eth(kPc, kMac, 0x0800, 60, 1);
    ck(!AicWifi_SendEthernet(r.w, &e[0], (u32)e.size(), r.now), "sin enlace no se envia");
    ck(r.Join() && WifiUi_Get() == WIFI_UI_CONNECTED && r.Count(0x1800) == 2 && r.Count(36) == 4, "vuelve a conectar solo");
    u8 ip[46]; memset(ip, 0, sizeof(ip)); ip[0] = 0x45; ip[3] = 46;
    r.pn[0] = r.pn[1] = 0;
    r.up.clear();
    r.Rx(r.Air(kMac, kPc, 0x0800, ip, 46, 1));
    ck(r.up.size() == 1, "con claves nuevas la cuenta empieza de cero");

    // Una red que desaparece: esperas crecientes.
    r.air.clear();
    r.Reply(0x1805, why);
    r.Run(60000);
    ck(WifiUi_Get() == WIFI_UI_NOT_FOUND && r.Logged("Nuevo intento en 30 s") && r.Count(0x1000) < 12, "sin la red a la vista espera cada vez mas");
    u32 prev = 0;
    bool grows = true;
    for (int i = 0; i < 12; ++i) { const u32 d = WifiLink_RetryDelayMs((u8)i); grows = grows && d >= prev && d <= 60000; prev = d; }
    ck(grows, "tope de un minuto");

    // Retirada del dongle con el enlace en marcha.
    Rig u;
    ck(HomeRig(u) && u.Join(), "conectado");
    const size_t msgs = u.msgs.size();
    AicWifi_StopNet(u.w);
    u.Run(100);
    ck(u.msgs.size() == msgs && !u.w->running && u.w->link.ini.count == 0 && !AicWifi_SendEthernet(u.w, &e[0], (u32)e.size(), u.now),
       "al retirarlo no se envia nada y se borran las claves");
    AicWifi_StopNet(u.w);
    ck(true, "cerrar dos veces es inocuo");
}

static void TestFailures() {
    Rig r;
    r.air.push_back(N("Casa", kAp, 0, 2437, -47, true));
    r.haveIni = true;
    r.ini = Ini("Casa", "otra clave mala");
    ck(r.Ready() && r.StartNet() && r.Until(WIFI_ST_HANDSHAKE, 8000), "asociado con clave mala");
    u8 m[600], pmk[32];
    ck(PskToPmk(kPass, sizeof(kPass) - 1, (const u8*)"Casa", 4, pmk), "PMK");
    r.ap.Init(kAp, kMac, pmk, kRsne, 22);
    for (int i = 0; i < 4 && r.w->core.state == WIFI_ST_HANDSHAKE; ++i) {
        const u32 n = r.ap.M1(m);
        r.Rx(r.Air(kMac, kAp, 0x888E, m, n, 0));
        r.Run(1000);
    }
    Frame why; Add16(why, 15); why.resize(4, 0);
    if (r.w->core.state == WIFI_ST_HANDSHAKE) r.Reply(0x1805, why);
    r.Run(50);
    ck(WifiUi_Get() == WIFI_UI_WRONG_KEY && r.Count(36) == 0 && r.Logged("Nuevo intento en 60 s"), "clave mala: aviso y espera larga");
    r.Run(300);
    ck(r.Count(0x1803) >= 1 || !r.w->linked, "suelta el enlace");

    Rig s;
    s.connectStatus = 1;
    ck(HomeRig(s), "listo");
    s.Run(4000);
    ck(s.Logged("Asociacion rechazada") && WifiUi_Get() == WIFI_UI_RETRYING, "asociacion rechazada");

    Rig k;
    k.refuseKey = true;
    ck(HomeRig(k), "listo");
    k.Join();
    k.Run(200);
    ck(k.w->phase == AICW_FAILED && k.Logged("no acepto la clave"), "el firmware rechaza la clave: se reinicia el adaptador");

    Rig d;
    d.dropCfm = true;
    ck(HomeRig(d) && d.Until(WIFI_ST_HANDSHAKE, 8000), "sin acuse de envio");
    d.Handshake(kPass);
    d.Run(200);
    ck(d.w->core.state == WIFI_ST_CONNECTED && d.w->portOpen, "la clave espera 100 ms como mucho");

    // Con el firmware sin confirmar el puerto, los datos esperan en la cola.
    Rig c;
    c.mute = 0x1404;
    ck(HomeRig(c) && c.Until(WIFI_ST_HANDSHAKE, 8000) && c.Handshake(kPass), "saludo con el puerto pendiente");
    c.Run(200);
    c.tx.clear();
    Frame y = Eth(kPc, kMac, 0x0800, 60, 1);
    ck(AicWifi_SendEthernet(c.w, &y[0], (u32)y.size(), c.now) && c.tx.empty() && !c.w->portOpen, "puerto cerrado: no sale nada");
    c.Reply(0x1405, Frame());
    c.Run(10);
    ck(c.w->portOpen && c.tx.size() == 1, "puerto abierto: sale lo que esperaba");

    // M1 antes que el aviso de asociacion.
    Rig q;
    q.mute = 0x1800;
    ck(HomeRig(q) && q.Until(WIFI_ST_ASSOC, 8000), "asociando");
    q.Run(20);
    PskToPmk(kPass, sizeof(kPass) - 1, (const u8*)"Casa", 4, pmk);
    q.ap.Init(kAp, kMac, pmk, kRsne, 22);
    u32 n = q.ap.M1(m);
    q.Rx(q.Air(kMac, kAp, 0x888E, m, n, 0));
    ck(q.tx.empty(), "M1 adelantado: se guarda");
    q.Reply(0x1801, Frame(1, 0));
    Frame ind; Add16(ind, 0); Add(ind, kAp, 6); ind.push_back(0); ind.push_back(3); ind.push_back(5); ind.push_back(1); ind.push_back(1); ind.resize(40, 0);
    q.Reply(0x1802, ind);
    q.Run(20);
    u8 e[600];
    n = q.Eapol(e);
    ck(q.ap.TakeM2(e, n, q.w->core.rsne, q.w->core.rsneLen), "y se contesta al asociarse");

    // Abierta, y abierta con password en el archivo.
    Rig o;
    o.air.push_back(N("Plaza", kAp, 0, 2412, -50, false));
    o.haveIni = true;
    o.ini = Ini("Plaza", NULL);
    ck(o.Ready() && o.StartNet() && o.Until(WIFI_ST_CONNECTED, 3000), "red abierta");
    o.Run(20);
    ck(o.w->portOpen && o.Count(36) == 0 && L32(&o.Last(0x1800)->p[48]) == 8, "red abierta: puerto sin claves");
    o.up.clear();
    u8 ip[46]; memset(ip, 0, sizeof(ip)); ip[0] = 0x45; ip[3] = 46;
    o.Rx(o.Air(kMac, kPc, 0x0800, ip, 46, 0));
    ck(o.up.size() == 1, "red abierta: recepcion");
    Rig o2;
    o2.air.push_back(N("Plaza", kAp, 0, 2412, -50, false));
    o2.haveIni = true;
    o2.ini = Ini("Plaza", kPass);
    ck(o2.Ready() && o2.StartNet(), "listo");
    o2.Run(500);
    ck(o2.Count(0x1800) == 0 && WifiUi_Get() == WIFI_UI_SECURITY, "abierta con el nombre de una red con clave: no se conecta");
    Rig o3;
    o3.air.push_back(N("Casa", kAp, 0, 2437, -50, true));
    o3.haveIni = true;
    o3.ini = Ini("Casa", "corta");
    ck(o3.Ready() && o3.StartNet(), "listo");
    o3.Run(500);
    ck(o3.Count(0x1800) == 0 && WifiUi_Get() == WIFI_UI_WRONG_KEY, "clave con formato imposible");
}

static Frame Dhcp(bool fromConsole, u8 type) {
    Frame f = Eth(fromConsole ? kAll : kMac, fromConsole ? kMac : kPc, 0x0800, 20 + 8 + 240 + 8, 0);
    f[14] = 0x45; WbPutBe16(&f[16], 276); f[23] = 17;
    WbPutBe16(&f[34], fromConsole ? 68 : 67); WbPutBe16(&f[36], fromConsole ? 67 : 68);
    WbPutBe32(&f[42 + 236], 0x63825363);
    f[42 + 240] = 53; f[42 + 241] = 1; f[42 + 242] = type; f[42 + 243] = 255;
    return f;
}

static void TestDhcp() {
    Rig r;
    ck(HomeRig(r) && r.Join(), "conectado");
    Frame d = Dhcp(true, 1);
    AicWifi_SendEthernet(r.w, &d[0], (u32)d.size(), r.now);
    ck(r.Logged("DHCP: la consola pide direccion"), "peticion DHCP en el log");
    Frame a = Dhcp(false, 5);
    r.Rx(r.Air(kMac, kPc, 0x0800, &a[14], (u32)a.size() - 14, 1));
    ck(r.Logged("DHCP: la consola tiene direccion"), "respuesta DHCP en el log");
    Rig q;
    ck(HomeRig(q) && q.Join(), "conectado");
    // Balizas de vida para que el nucleo no de el enlace por perdido.
    q.Run(26000);
    ck(q.Logged("no ha pedido direccion"), "sin DHCP lo dice");
}

static void TestIni() {
    WifiIni i;
    const char a[] = "\xEF\xBB\xBF; comentario\r\n[Red]\r\n SSID = Mi Red \r\nPassword=  con espacios dentro \r\nhidden=1\r\n\r\n"
                     "ssid=\" borde \"\r\npassword=\"a=b;c#d\"\r\notra=1\r\nssid=Libre\n";
    WifiIni_Parse(a, sizeof(a) - 1, &i);
    ck(i.count == 3 && i.net[0].ssidLen == 6 && memcmp(i.net[0].ssid, "Mi Red", 6) == 0 && i.net[0].hidden &&
       strcmp(i.net[0].pass, "con espacios dentro") == 0, "BOM, comentarios, secciones y mayusculas");
    ck(i.net[1].ssidLen == 7 && i.net[1].ssid[0] == ' ' && strcmp(i.net[1].pass, "a=b;c#d") == 0 && !i.net[1].hidden, "comillas");
    ck(!i.net[2].hasPass && i.net[2].ssidLen == 5, "sin password: abierta");
    WifiIni j = i;
    ck(WifiIni_Same(&i, &j), "iguales");
    j.net[1].pass[0] = 'z';
    ck(!WifiIni_Same(&i, &j), "una clave distinta cuenta como cambio");
    std::string b = "password=suelta\nssid=" + std::string(33, 'x') + "\npassword=perdida\nssid=ok\npassword=" + std::string(65, 'k') + "\n";
    WifiIni_Parse(b.c_str(), (u32)b.size(), &i);
    ck(i.count == 1 && i.net[0].badPass && i.net[0].passLen == 0, "nombre o clave imposibles");
    std::string c;
    for (int k = 0; k < 12; ++k) c += "ssid=r\npassword=12345678\n";
    WifiIni_Parse(c.c_str(), (u32)c.size(), &i);
    ck(i.count == WIFI_INI_MAX_NETS, "tope de redes");
    Guarded g;
    Rng rng(5);
    for (u32 n = 0; n < sizeof(a); ++n) WifiIni_Parse((const char*)g.Put((const u8*)a, n), n, &i);
    for (int k = 0; k < 5000; ++k) {
        u8 x[200];
        for (int q = 0; q < 200; ++q) x[q] = "sid=pawor\"\n\r x"[rng.Next() % 14];
        WifiIni_Parse((const char*)g.Put(x, 200), 200, &i);
    }
    ck(true, "archivo cortado o con basura");
}

static void TestUsb() {
    const u8 d[] = { 9, 4, 2, 0, 4, 0xFF, 0xFF, 0xFF, 0, 7, 5, 0x83, 2, 0, 2, 0, 7, 5, 0x03, 2, 0, 2, 0,
                     7, 5, 0x84, 2, 0, 2, 0, 7, 5, 0x04, 2, 0, 2, 0 };
    AicWifiEndpoints e;
    ck(AicWifi_ParseInterface(d, sizeof(d), &e) && e.ifNum == 2 && e.dataIn == 0x83 && e.msgIn == 0x84 && e.dataOut == 3 &&
       e.msgOut == 4 && e.maxPkt == 512, "interfaz Wi-Fi con cuatro endpoints");
    ck(AicWifi_ParseInterface(d, 23, &e) && e.msgIn == 0 && e.msgOut == 0, "con dos, datos y mensajes juntos");
    ck(!AicWifi_ParseInterface(d, 16, &e) && !AicWifi_ParseInterface(d, 8, &e), "sin salida o cortada");
    u8 bt[sizeof(d)];
    memcpy(bt, d, sizeof(d));
    bt[5] = 0xE0;
    ck(!AicWifi_ParseInterface(bt, sizeof(bt), &e), "la interfaz Bluetooth no es suya");
    int n = 0;
    static const u16 vids[] = { 0xA69C, 0x368B, 0x0BDA, 0x0A12, 0x045E };
    for (int v = 0; v < 5; ++v) for (u32 p = 0; p < 0x10000; ++p) n += AicWifi_IsRunningId(vids[v], (u16)p);
    ck(n == 3 && !AicWifi_IsRunningId(0xA69C, 0x8D80), "solo las tres identidades en marcha; la ROM no");

    // De quien es el nodo de AddDevice, en los dos ordenes posibles.
    AicWifiMatchState m = { true, true, true, false };
    ck(AicWifi_IsOurNode(&m, 0x83, 0x83) && !AicWifi_IsOurNode(&m, 0x82, 0x83), "el endpoint decide");
    m.lastWasOurs = false;
    ck(AicWifi_IsOurNode(&m, 0x83, 0x83) && !AicWifi_IsOurNode(&m, 0, 0x83), "Bluetooth ofrecido el ultimo");
    m.lastWasOurs = true;
    ck(!AicWifi_IsOurNode(&m, 0, 0x83), "en la duda, para el Bluetooth");
    m.otherAdd = true;
    ck(AicWifi_IsOurNode(&m, 0, 0x83), "el Bluetooth ya tiene el suyo");
    m.pending = false;
    ck(!AicWifi_IsOurNode(&m, 0x83, 0x83), "con wifi=0 nunca se reclama");

    // Reparto del USB
    UsbBwState s;
    UsbBwLoad l;
    memset(&l, 0, sizeof(l));
    l.highSpeed = true;
    AicWifiRxShare share = { 0 };
    UsbBw_Init(&s, 0);
    ck(AicWifi_MayArmRx(&share, &s, l, 0, 0) && AicWifi_MayArmRx(&share, &s, l, 0, 3) && !AicWifi_MayArmRx(&share, &s, l, 0, 4),
       "sin nadie mas, cuatro transferencias a la vez");
    l.hciTxPending = true;
    ck(!AicWifi_MayArmRx(&share, &s, l, 0, 1) && AicWifi_MayArmRx(&share, &s, l, 0, 0), "con HCI pendiente, solo una");
    share.debt = 20480;
    ck(!AicWifi_MayArmRx(&share, &s, l, 1, 0), "y sin pagar lo recibido no se pide mas");
    l.hciTxPending = false; l.btAudioActive = true;
    u32 got = 0;
    for (u32 t = 100; t < 1100; ++t) { if (share.debt == 0) { share.debt = 20480; got += 20480; } AicWifi_MayArmRx(&share, &s, l, t, 0); }
    ck(got > 8000000 && got < 13000000, "con audio Bluetooth queda sitio para los dos");
}

static bool Contains(const std::string& s, const void* p, u32 n) { return s.find(std::string((const char*)p, n)) != std::string::npos; }

// La clave no aparece en ninguna linea, tampoco en el informe de problema.
static void TestSecrets() {
    static const char* const kPasses[] = { "Zorro-Lunar_77", "contrasena1", "0123456789ABCDEF0123456789abcdef0123456789ABCDEF0123456789abcdef" };
    for (int k = 0; k < 3; ++k) {
        for (int mode = 0; mode < 4; ++mode) {
            Rig r;
            r.air.push_back(N("Casa", kAp, 0, 2437, -47, mode != 2));
            r.haveIni = true;
            r.ini = Ini(mode == 3 ? "NoEsta" : "Casa", kPasses[k]);
            ck(r.Ready() && r.StartNet(), "listo");
            if (mode == 0) ck(r.Join(kPasses[k]), "conecta con cada forma de clave");
            if (mode == 1) r.connectStatus = 17;
            r.Run(6000);
            u8 pmk[32];
            PskToPmk(kPasses[k], (u32)strlen(kPasses[k]), (const u8*)"Casa", 4, pmk);
            char hex[65];
            for (int i = 0; i < 32; ++i) sprintf(hex + 2 * i, "%02X", pmk[i]);
            ck(r.log.size() > 500 && !Contains(r.log, kPasses[k], (u32)strlen(kPasses[k])) && !Contains(r.log, kPasses[k], 8) &&
               !Contains(r.log, pmk, 8) && !Contains(r.log, hex, 12), "ni la clave ni la PMK en el log");
            ReportInput in;
            memset(&in, 0, sizeof(in));
            in.build = "x"; in.managerVersion = "6.0";
            std::string cfg = "[AnyLink360]\r\nwifi=1\r\n" + r.ini;     // aunque alguien la pegue en config.ini
            in.configText = cfg.c_str();
            std::string log = r.log + "[ERROR] [2] password=" + kPasses[k] + "\r\n";
            in.logText = log.c_str();
            char out[4001];
            const size_t n = Report_Build(in, kReportFile, out, sizeof(out));
            const std::string rep(out, n);
            ck(n != 0 && !Contains(rep, kPasses[k], 8) && rep.find("Casa") == std::string::npos && rep.find("NoEsta") == std::string::npos,
               "ni la clave ni el nombre de la red en el informe");
            // Tampoco queda en la cola de mensajes ni en el buffer de salida.
            bool clean = true;
            for (int i = 0; i < AICW_MSG_QUEUE; ++i) if (i >= r.w->msgCount) {
                const AicWifiMsg& m = r.w->msg[(r.w->msgHead + i) % AICW_MSG_QUEUE];
                for (u32 b = 0; b < sizeof(m.params); ++b) clean = clean && m.params[b] == 0;
            }
            for (u32 b = 0; b < sizeof(r.w->out); ++b) clean = clean && r.w->out[b] == 0;
            ck(clean, "mensajes con clave borrados al enviarlos");
        }
    }
}

int main() {
    TestBringUp();
    TestBringUpTimeouts();
    TestMissingFirmware();
    TestTexts();
    TestScan();
    TestConnect();
    TestAggregate();
    TestFullSizeAggregate();
    TestReorder();
    TestDisconnect();
    TestFailures();
    TestDhcp();
    TestIni();
    TestUsb();
    TestSecrets();
    printf("test_wifi_aic8800: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
