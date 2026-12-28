// SPDX-License-Identifier: GPL-3.0-or-later
// Seleccion de driver y estado compartido del Wi-Fi (W8): orden, fallo y paso al
// siguiente, recuerdo por VID:PID, eleccion manual, wifi.ini en disco y ordenes de
// la pantalla, con el nucleo y el enlace de verdad sobre un driver simulado.
#include "wifi_sim_rig.h"
#include "../../src/wifi/wifi_store.h"
#include "../../src/wifi/wifi_thread.h"

#include <stdarg.h>

static std::string g_log;
static void Cap(const char* f, va_list a) { char l[1024]; _vsnprintf(l, sizeof(l) - 1, f, a); l[1023] = 0; g_log += l; g_log += '\n'; }
void LogInfo(const char* f, ...) { va_list a; va_start(a, f); Cap(f, a); va_end(a); }
void LogError(const char* f, ...) { va_list a; va_start(a, f); g_log += "[ERROR] "; Cap(f, a); va_end(a); }
static bool g_running = true;
bool WifiThread_WantsDriver() { return g_running; }

static std::string g_dir;
static std::string P(const char* n) { return g_dir + "\\" + n; }
static void Put(const char* n, const std::string& s) { FILE* f = fopen(P(n).c_str(), "wb"); fwrite(s.data(), 1, s.size(), f); fclose(f); }
static bool Has(const char* n) { FILE* f = fopen(P(n).c_str(), "rb"); if (f) fclose(f); return f != NULL; }
static std::string Get(const char* n) {
    std::string s; char b[512]; size_t k;
    FILE* f = fopen(P(n).c_str(), "rb");
    if (!f) return s;
    while ((k = fread(b, 1, sizeof(b), f)) != 0) s.append(b, k);
    fclose(f);
    return s;
}
static void Clean() { remove(P("wifi.ini").c_str()); remove(P("wifi.ini.new").c_str()); remove(P("wifi.ini.bak").c_str()); }

// --- Reglas -------------------------------------------------------------------
static void TestRules() {
    WifiSelBoot boot;
    memset(&boot, 0, sizeof(boot));
    WifiSelector s;
    ck(WifiSel_Begin(&s, 0x0BDA, 0xB812, NULL) && s.count == 1 && WifiSel_Next(&s, &boot) == WIFI_DRV_RTW88, "conocido: el de la tabla");
    WifiSel_Fail(&s, &boot);
    ck(WifiSel_Next(&s, &boot) == WIFI_DRV_NONE && WifiSel_Next(&s, &boot) == WIFI_DRV_NONE, "si falla, no se repite");
    ck(WifiSel_Begin(&s, 0x0BDA, 0xB812, NULL) && WifiSel_Next(&s, &boot) == WIFI_DRV_NONE, "ni al volver a enchufarlo en este arranque");
    ck(!WifiSel_Failed(&boot, 0x0BDA, 0xC811, WIFI_DRV_RTW88), "otro adaptador no paga por el");

    // Desconocido de MediaTek: dos candidatos.
    ck(WifiSel_Begin(&s, 0x0E8D, 0x1234, NULL) && s.count == 2 && WifiSel_Next(&s, &boot) == WIFI_DRV_MT7921 && WifiSel_HasOther(&s, &boot), "desconocido: por fabricante, en orden");
    WifiSel_Fail(&s, &boot);
    ck(WifiSel_Next(&s, &boot) == WIFI_DRV_MT76X2 && !WifiSel_HasOther(&s, &boot), "falla el firmware: el siguiente");
    WifiSel_Fail(&s, &boot);
    ck(WifiSel_Next(&s, &boot) == WIFI_DRV_NONE, "y ninguno mas");
    ck(!WifiSel_Begin(&s, 0x046D, 0xC52B, NULL) && !WifiSel_Begin(&s, 0x0BDA, 0x8153, NULL) && !WifiSel_Begin(&s, 0x0BDA, 0x8771, NULL) &&
       !WifiSel_Begin(&s, 0x045E, 0x02E6, NULL), "ni raton, ni USB Ethernet, ni dongle Bluetooth, ni adaptador de mandos");

    // Recordado y manual.
    memset(&boot, 0, sizeof(boot));
    WifiIniAdapter a = { 0x0E8D, 0x1234, WIFI_DRV_MT76X2, false, -50, 900, 900 };
    ck(WifiSel_Begin(&s, 0x0E8D, 0x1234, &a) && WifiSel_Next(&s, &boot) == WIFI_DRV_MT76X2, "el recordado va primero");
    WifiSel_Fail(&s, &boot);
    ck(WifiSel_Next(&s, &boot) == WIFI_DRV_MT7921, "si falla, vuelve a la tabla");
    memset(&boot, 0, sizeof(boot));
    a.manual = true;
    ck(WifiSel_Begin(&s, 0x0E8D, 0x1234, &a) && s.manual && WifiSel_Next(&s, &boot) == WIFI_DRV_MT76X2, "manual");
    ck(!WifiSel_HasOther(&s, &boot), "manual gana: no hay otro al que pasar");
    WifiSel_Fail(&s, &boot);
    ck(WifiSel_Next(&s, &boot) == WIFI_DRV_NONE, "y si falla, no se cambia a escondidas");
    a.driver = WIFI_DRV_RTW88;
    ck(WifiSel_Begin(&s, 0x0E8D, 0x1234, &a) && !s.manual && s.count == 2 && s.order[0] == WIFI_DRV_MT7921, "un driver de otro fabricante escrito a mano no se usa");

    // Sin redes y sin conexion.
    memset(&boot, 0, sizeof(boot));
    WifiSel_Begin(&s, 0x0E8D, 0x1234, NULL);
    WifiSel_Next(&s, &boot);
    ck(!WifiSel_NoteScan(&s, &boot, 0) && !WifiSel_NoteScan(&s, &boot, 0) && !WifiSel_NoteScan(&s, &boot, 3) && !WifiSel_NoteScan(&s, &boot, 0) &&
       !WifiSel_NoteScan(&s, &boot, 0) && WifiSel_NoteScan(&s, &boot, 0), "tres busquedas seguidas sin nada");
    WifiSel_Next(&s, &boot);
    bool other = false;
    for (int i = 0; i < 10; ++i) other = other || WifiSel_NoteJoin(&s, &boot, false, true);
    ck(!other, "una clave mala no es culpa del driver");
    ck(!WifiSel_NoteJoin(&s, &boot, false, false) && !WifiSel_NoteJoin(&s, &boot, false, false) && !WifiSel_NoteJoin(&s, &boot, false, false) &&
       WifiSel_NoteJoin(&s, &boot, false, false), "cuatro conexiones fallidas");
    WifiSel_NoteJoin(&s, &boot, true, false);
    for (int i = 0; i < 20; ++i) other = other || WifiSel_NoteJoin(&s, &boot, false, false) || WifiSel_NoteScan(&s, &boot, 0);
    ck(!other, "el que ya conecto no se cambia por un mal rato");
    WifiSel_Begin(&s, 0x0BDA, 0xB812, NULL);
    WifiSel_Next(&s, &boot);
    for (int i = 0; i < 20; ++i) other = other || WifiSel_NoteJoin(&s, &boot, false, false) || WifiSel_NoteScan(&s, &boot, 0);
    ck(!other, "sin otro candidato se sigue intentando con el que hay");

    // Medida.
    WifiIniAdapter m;
    memset(&m, 0, sizeof(m));
    ck(WifiSel_Remember(&m, WIFI_DRV_MT7921, 1500, 1000, -60) && m.driver == WIFI_DRV_MT7921 && m.connectMs == 1500 && m.dhcpMs == 1000, "primera medida");
    ck(!WifiSel_Remember(&m, WIFI_DRV_MT7921, 1700, 1100, -61), "parecida: no se escribe el disco");
    ck(!WifiSel_Remember(&m, WIFI_DRV_MT76X2, 4000, 1000, -60) && m.driver == WIFI_DRV_MT7921, "otro peor no lo sustituye");
    ck(!WifiSel_Remember(&m, WIFI_DRV_MT76X2, 1400, 1000, -80), "ni uno con mucha peor senal");
    ck(!WifiSel_Remember(&m, WIFI_DRV_MT76X2, 500, 0, -50), "ni uno sin DHCP");
    ck(WifiSel_Remember(&m, WIFI_DRV_MT76X2, 700, 600, -55) && m.driver == WIFI_DRV_MT76X2, "otro mejor, si");
    m.manual = true;
    ck(!WifiSel_Remember(&m, WIFI_DRV_MT7921, 1, 1, -30) && m.driver == WIFI_DRV_MT76X2, "la eleccion manual no la cambia una medida");
}

// --- Pantalla y enlace -----------------------------------------------------------
static void LinkLog(void*, bool e, const char* s) { g_log += e ? "[ERROR] " : ""; g_log += s; g_log += '\n'; }

// Red mixta WPA2/WPA3 con H2E, y otra WPA3 sin H2E.
static const u8 kMixed[] = { 0x30, 0x18, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, 2, 0, 0, 0x0F, 0xAC, 2, 0, 0x0F, 0xAC, 8, 0x80, 0,
                             0xF4, 1, 0x20 };
static const u8 kOldSae[] = { 0x30, 0x14, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 8, 0xC0, 0 };
static bool g_wpa3Air = false;

struct Net {
    Rig r;
    WifiLink l;
    u32 drivers;
    Net(u16 vid, u16 pid, u8 fixed = 0, u32 caps = SOFT | WIFI_CAP_MFP) : r(WIFI_HAL_SOFTMAC, caps) {
        WifiStore_Attach(vid, pid, fixed);
        WifiStore_NextDriver();
        WifiStore_DriverStarted();
        WifiLinkHost h;
        WifiStore_FillLinkHost(&h, LinkLog);
        WifiLink_Init(&l, &r.c, &h, r.now);
    }
    ~Net() { WifiLink_Stop(&l); WifiCore_Shutdown(&r.c); WifiStore_Detach(); }
    // air: redes que se oyen durante la busqueda
    void Run(u32 ms, bool air = true) {
        for (; ms >= 10; ms -= 10) {
            r.Tick(10);
            WifiStore_TickPassive(r.now);
            WifiLink_Tick(&l, r.now);
            if (r.c.state == WIFI_ST_SCANNING && air && r.f.chans.size() && r.f.chans.back().primary == 6) {
                if (g_wpa3Air) {
                    r.Send(Beacon(kAp, "casa", 0, 6, kMixed, sizeof(kMixed)));
                    r.Send(Beacon(kSta, "vieja", 0, 6, kOldSae, sizeof(kOldSae)));
                    continue;
                }
                r.Send(Beacon(kAp, "casa", 0, 6, g_rsne, 22));
                r.Send(Beacon(kPc, "vecina", 0, 6, NULL, 0));
            }
        }
    }
    bool Until(u8 st, u32 ms = 30000) { for (; ms >= 10 && r.c.state != st; ms -= 10) Run(10); return r.c.state == st; }
    bool Join() {
        if (!Until(WIFI_ST_AUTH)) return false;
        r.AuthOk();
        r.AssocOk();
        if (!r.Handshake()) return false;
        WifiLink_Tick(&l, r.now);
        return l.phase == 3;
    }
    void Dhcp(bool ack) {
        u8 e[14 + 20 + 8 + 244];
        memset(e, 0, sizeof(e));
        e[12] = 8; e[14] = 0x45; e[23] = 17;
        WbPutBe16(e + 34, ack ? 67 : 68); WbPutBe16(e + 36, ack ? 68 : 67);
        WbPutBe32(e + 42 + 16, 0xC0A80132u);
        WbPutBe32(e + 42 + 236, 0x63825363u);
        e[282] = 53; e[283] = 1; e[284] = ack ? 5 : 3; e[285] = 255;
        WifiLink_NoteFrame(&l, !ack, e, sizeof(e));
    }
};

static AnyLinkWifiInfo Info() { AnyLinkWifiInfo i; memset(&i, 0xEE, sizeof(i)); i.cbSize = sizeof(i); ck(WifiStore_Info(&i), "informacion"); return i; }
static AnyLinkWifiRequest Req(const char* ssid, const char* pass = NULL) {
    AnyLinkWifiRequest q;
    memset(&q, 0, sizeof(q));
    q.ssidLen = (u8)strlen(ssid); memcpy(q.ssid, ssid, q.ssidLen);
    q.autoConnect = 1;
    q.passMode = (u8)(pass ? ANYLINK_WIFI_PASS_SET : ANYLINK_WIFI_PASS_NONE);
    if (pass) { q.passLen = (u8)strlen(pass); memcpy(q.pass, pass, q.passLen); }
    return q;
}

static void TestStore() {
    Clean();
    AnyLinkWifiRequest q = Req("casa", kPass);
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_BAD, "antes de Init no hace nada");
    WifiStore_Init();
    WifiStore_SetAppsDir(g_dir.c_str());
    WifiStore_SetEnabled(true);
    g_running = false;
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_BUSY, "no se edita un archivo sin leer");
    // Corte a mitad de una escritura en el arranque anterior: solo quedo el .new.
    Put("wifi.ini.new", "; x\r\nssid=\"rescatada\"\r\npassword=\"12345678\"\r\n; fin\r\n");
    WifiStore_TickPassive(0);
    ck(Info().savedCount == 1 && Has("wifi.ini") && !Has("wifi.ini.new"), "se recupera el .new completo");
    Clean();
    WifiStore_SetAppsDir(g_dir.c_str());
    Info();
    WifiStore_TickPassive(0);
    AnyLinkWifiInfo i = Info();
    ck(!i.running && i.vid == 0 && i.driver == 0 && i.savedCount == 0 && i.ssidLen == 0, "sin adaptador");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SCAN, 0, NULL) == ANYLINK_WIFI_R_NO_ADAPTER && WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, 2, NULL) == ANYLINK_WIFI_R_NO_ADAPTER, "buscar o elegir driver pide un adaptador");
    AnyLinkWifiInfo shortInfo;
    shortInfo.cbSize = 8;
    ck(!WifiStore_Info(&shortInfo), "estructura de otro tamano");
    g_running = true;

    Net n(0x0E8D, 0x1234);
    n.Run(9000);
    i = Info();
    ck(i.running && i.vid == 0x0E8D && i.driver == WIFI_DRV_MT7921 && i.driverMask == ((1 << WIFI_DRV_MT7921) | (1 << WIFI_DRV_MT76X2)) && i.wpa3 &&
       i.listCount == 2 && i.ssidLen == 0, "adaptador, candidatos y redes a la vista");
    AnyLinkWifiNet w;
    ck(WifiStore_List(ANYLINK_WIFI_LIST_SEEN, 0, &w) == 2 && w.ssidLen != 0 && (w.flags & ANYLINK_WIFI_NET_USABLE) && w.bands == ANYLINK_WIFI_BAND_2G && w.channel == 6, "lista");
    ck(WifiStore_List(ANYLINK_WIFI_LIST_SEEN, 9, &w) == 2 && WifiStore_List(7, 0, &w) == 0, "fuera de la lista");
    ck(!Has("wifi.ini"), "sin guardar nada no se crea wifi.ini");

    // Guardar desde la pantalla: conecta, mide y escribe.
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_OK, "guardar");
    ck(n.Join(), "conecta a la red guardada");
    i = Info();
    ck(i.ssidLen == 4 && memcmp(i.ssid, "casa", 4) == 0 && i.rssi == -50 && i.akm == WIFI_AKM_PSK && i.ip == 0, "conectado, aun sin direccion");
    n.Run(800);
    n.Dhcp(false);
    n.Run(400);
    n.Dhcp(true);
    i = Info();
    ck(i.ip == 0xC0A80132u && i.dhcpMs >= 1000 && i.connectMs != 0, "direccion y tiempos medidos");
    n.Run(200);
    std::string f = Get("wifi.ini");
    ck(f.find("adapter=0E8D:1234 driver=mt7921 mode=auto") != std::string::npos && f.find("ssid=\"casa\"") != std::string::npos, "wifi.ini: red y driver por VID:PID");
    ck(!Has("wifi.ini.new") && !Has("wifi.ini.bak"), "sin copias sueltas con la clave");
    ck(g_log.find(kPass) == std::string::npos, "la clave no sale en el log");
    ck(WifiStore_List(ANYLINK_WIFI_LIST_SAVED, 0, &w) == 1 && (w.flags & ANYLINK_WIFI_NET_CURRENT) && (w.flags & ANYLINK_WIFI_NET_KEY) && (w.flags & ANYLINK_WIFI_NET_AUTO), "guardadas");
    WifiStore_SetRate(300);
    ck(Info().rateMbps == 300, "velocidad");

    // Buscar con la red puesta: se corta y vuelve sola.
    const u32 gen = Info().listGen;
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SCAN, 0, NULL) == ANYLINK_WIFI_R_OK, "buscar");
    ck(n.Join() && Info().listGen != gen, "lista nueva y otra vez conectado");

    // Apagar y encender.
    WifiStore_SetEnabled(false);
    n.Run(100);
    ck(n.r.c.state == WIFI_ST_IDLE && WifiUi_Get() == WIFI_UI_OFF && Info().ssidLen == 0, "apagado: suelta la red");
    n.Run(60000);
    ck(n.r.c.state == WIFI_ST_IDLE, "y no vuelve a buscar");
    WifiStore_SetEnabled(true);
    ck(n.Join(), "encendido: conecta");

    // Conexion automatica, seguridad y olvidar.
    q = Req("casa");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_POLICY, WIFI_POLICY_WPA3, &q) == ANYLINK_WIFI_R_OK && WifiStore_Do(ANYLINK_WIFI_DO_POLICY, 9, &q) == ANYLINK_WIFI_R_BAD, "fijar WPA3");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_JOIN, 0, &q) == ANYLINK_WIFI_R_OK, "conectar");
    n.Run(12000);
    ck(n.r.c.state != WIFI_ST_CONNECTED && WifiUi_Get() == WIFI_UI_SECURITY && g_log.find("sin la seguridad fijada para esta red") != std::string::npos,
       "WPA3 fijado y la red es WPA2: no baja, y dice por que");
    WifiStore_Do(ANYLINK_WIFI_DO_POLICY, WIFI_POLICY_AUTO, &q);
    ck(n.Join(), "en automatico, conecta");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_AUTO, 0, &q) == ANYLINK_WIFI_R_OK, "sin conexion automatica");
    n.Run(100);
    ck(n.r.c.state == WIFI_ST_CONNECTED, "la conexion en marcha sigue");
    ck(Get("wifi.ini").find("auto=0") != std::string::npos, "guardado");
    q = Req("otra");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_FORGET, 0, &q) == ANYLINK_WIFI_R_NOT_FOUND && WifiStore_Do(ANYLINK_WIFI_DO_JOIN, 0, &q) == ANYLINK_WIFI_R_NOT_FOUND, "red que no esta");
    q = Req("casa");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_FORGET, 0, &q) == ANYLINK_WIFI_R_OK, "olvidar");
    n.Run(200);
    ck(n.r.c.state != WIFI_ST_CONNECTED && Info().savedCount == 0 && Get("wifi.ini").find("password") == std::string::npos, "se suelta y la clave desaparece del disco");

    // Peticiones que no valen.
    q = Req("x", "corta"); q.policy = WIFI_POLICY_WPA2;
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_BAD_KEY, "clave corta para WPA2");
    q.passLen = 65;
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_BAD, "clave de 65");
    q = Req("x"); q.policy = WIFI_POLICY_WPA3;
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_BAD_KEY, "WPA3 sin clave");
    q.ssidLen = 33;
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_BAD && WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, NULL) == ANYLINK_WIFI_R_BAD && WifiStore_Do(99, 0, &q) == ANYLINK_WIFI_R_BAD, "basura");
    for (int k = 0; k < 8; ++k) { char s[2] = { (char)('0' + k), 0 }; q = Req(s, "12345678"); WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q); }
    q = Req("nueve", "12345678");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_FULL && Info().savedCount == 8, "lista llena");

    // Eleccion de driver.
    ck(WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, WIFI_DRV_RTW88, NULL) == ANYLINK_WIFI_R_BAD, "driver de otro fabricante");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, WIFI_DRV_MT7921, NULL) == ANYLINK_WIFI_R_OK && !WifiStore_SwitchPending() && Info().driverManual, "fijar el que ya va no lo reinicia");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, WIFI_DRV_NONE, NULL) == ANYLINK_WIFI_R_OK && !WifiStore_SwitchPending() && !Info().driverManual && Info().driver == WIFI_DRV_MT7921, "volver a automatico tampoco");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, WIFI_DRV_MT76X2, NULL) == ANYLINK_WIFI_R_OK && WifiStore_SwitchPending(), "elegir otro pide el cambio");
    WifiStore_TakeSwitch();
    ck(WifiStore_NextDriver() == WIFI_DRV_MT76X2 && !WifiStore_SwitchPending(), "y se usa");
    n.Run(100);
    ck(Get("wifi.ini").find("driver=mt76x2 mode=manual") != std::string::npos, "guardado como manual");
    ck(WifiStore_DriverFailed() && WifiStore_NextDriver() == WIFI_DRV_NONE && Info().driver == 0, "el manual falla: no se cambia solo");
    ck(Info().driverFailed == (1 << WIFI_DRV_MT76X2), "y se sabe cual fallo");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, WIFI_DRV_MT76X2, NULL) == ANYLINK_WIFI_R_TRIED, "un solo intento por arranque");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_DRIVER, WIFI_DRV_NONE, NULL) == ANYLINK_WIFI_R_OK && WifiStore_SwitchPending(), "automatico");
    WifiStore_TakeSwitch();
    ck(WifiStore_NextDriver() == WIFI_DRV_MT7921, "salta el que fallo");
    ck(!WifiStore_DriverFailed(), "uno que ya arranco en esta conexion se puede recuperar");
}

// Sin redes a la vista con dos candidatos: el enlace pide el otro driver.
static void TestSwitch() {
    WifiStore_TickPassive(90000);        // lo pendiente de la prueba anterior
    Clean();
    Put("wifi.ini", "ssid=casa\r\npassword=clave de prueba\r\n");
    WifiStore_SetAppsDir(g_dir.c_str());
    WifiStore_TickPassive(0);
    Net n(0x0E8D, 0x5678);
    n.Run(60000, false);
    ck(WifiStore_SwitchPending(), "sin ninguna red: hay que probar otro");
    WifiStore_TakeSwitch();
    ck(WifiStore_NextDriver() == WIFI_DRV_MT76X2, "el siguiente");
    n.Run(60000, false);
    ck(!WifiStore_SwitchPending(), "el ultimo se queda buscando");
    ck(Get("wifi.ini") == "ssid=casa\r\npassword=clave de prueba\r\n", "un wifi.ini hecho a mano no se toca sin motivo");
}

// El punto de acceso no contesta al SAE: en automatico se acaba usando WPA2 y se
// dice; con WPA3 fijado, nunca.
static void TestFallback() {
    for (int fixed = 0; fixed < 2; ++fixed) {
        Clean();
        Put("wifi.ini", fixed ? "ssid=casa\npassword=clave de prueba\nsecurity=wpa3\n" : "ssid=casa\npassword=clave de prueba\n");
        WifiStore_SetAppsDir(g_dir.c_str());
        WifiStore_TickPassive(0);
        g_wpa3Air = true;
        g_log.clear();
        Net n(0x0BDA, 0xC812);
        bool sae = false, psk = false;
        for (int k = 0; k < 12000; ++k) {
            n.Run(10);
            if (n.r.c.state != WIFI_ST_AUTH) continue;
            if (n.r.c.akm == WIFI_AKM_SAE) sae = true; else psk = true;
        }
        if (sae && psk != (fixed == 0)) printf("%s", g_log.c_str());
        ck(sae && psk == (fixed == 0), fixed ? "WPA3 fijado: no baja a WPA2" : "mixta en automatico: pasa a WPA2");
        ck((g_log.find("WPA2") != std::string::npos) == (fixed == 0), "y queda en el log");
        AnyLinkWifiNet w;
        bool blocked = false;
        for (u32 i = 0; i < 2; ++i) {
            WifiStore_List(ANYLINK_WIFI_LIST_SEEN, i, &w);
            if (w.ssidLen == 5) blocked = !(w.flags & ANYLINK_WIFI_NET_USABLE) && w.block == WIFI_SEC_UNSUP_WPA3_NO_H2E;
            else ck((w.flags & ANYLINK_WIFI_NET_USABLE) && w.block == 0 && w.security == WIFI_NET_WPA2_WPA3, "la mixta se puede usar");
        }
        ck(blocked, "WPA3 sin H2E: la lista trae el motivo");
        g_wpa3Air = false;
    }
}

// --- Archivo ------------------------------------------------------------------------
static void Reload() { WifiStore_SetAppsDir(g_dir.c_str()); WifiStore_TickPassive(0); }

static void TestFile() {
    Clean();
    Put("wifi.ini", "ssid=casa\npassword=12345678\nesto no se entiende\n");
    Reload();
    ck(Info().savedCount == 1, "se lee lo que vale");
    AnyLinkWifiRequest q = Req("otra", "87654321");
    ck(WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q) == ANYLINK_WIFI_R_OK, "editar");
    WifiStore_TickPassive(100);
    ck(Get("wifi.ini.bak").find("esto no se entiende") != std::string::npos && Get("wifi.ini").find("\"otra\"") != std::string::npos &&
       Get("wifi.ini").find("\"casa\"") != std::string::npos, "lo que no se entiende queda en una copia");
    remove(P("wifi.ini.bak").c_str());
    q = Req("mas", "87654321");
    WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q);
    WifiStore_TickPassive(200);
    ck(!Has("wifi.ini.bak") && Info().savedCount == 3, "la siguiente ya no deja copia");

    // Editado por FTP mientras tanto.
    Put("wifi.ini", "ssid=desde el PC\n");
    { WifiLinkHost h; WifiIni i; WifiStore_FillLinkHost(&h, LinkLog); h.load(NULL, &i); }
    WifiStore_TickPassive(300);
    ck(Info().savedCount == 1, "un cambio de fuera se ve");

    // Sin sitio donde escribir.
    WifiStore_SetAppsDir("Z:\\no\\existe");
    WifiStore_TickPassive(400);
    q = Req("x", "12345678");
    WifiStore_Do(ANYLINK_WIFI_DO_SAVE, 0, &q);
    WifiStore_TickPassive(20000);
    ck(Info().fileError == 1 && Info().savedCount >= 1, "no se pudo guardar: se avisa y la red sigue en memoria");
    const size_t errs = g_log.size();
    WifiStore_TickPassive(20100);
    ck(g_log.size() == errs, "sin insistir en cada vuelta");
    // Aparece la unidad: se guarda.
    { WifiStore_SetAppsDir(g_dir.c_str()); WifiStore_TickPassive(40000); }
    ck(Info().fileError == 0 && Get("wifi.ini").find("\"x\"") != std::string::npos, "cuando se puede, se guarda");
    Clean();
}

int main(int argc, char** argv) {
    g_dir = argc > 1 ? argv[1] : ".";
    char full[MAX_PATH];
    if (_fullpath(full, g_dir.c_str(), sizeof(full))) g_dir = full;
    WifiSupp_BuildRsne(g_rsne, sizeof(g_rsne));
    WifiPbkdf2 j;
    Wifi_Pbkdf2Begin(&j, (const u8*)kPass, (u32)strlen(kPass), (const u8*)"casa", 4, 4096, 32);
    while (!Wifi_Pbkdf2Step(&j, 1000)) {}
    memcpy(g_pmk, j.out, 32);
    TestRules();
    TestStore();
    TestSwitch();
    TestFallback();
    TestFile();
    printf("test_wifi_selector: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
