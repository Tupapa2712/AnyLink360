// SPDX-License-Identifier: GPL-3.0-or-later
// Desconectar y conectar (src/bt_link_ctl.cpp y src/bt_stack.cpp reales) contra un adaptador
// simulado que puede perder avisos, tardar o rechazar. Tiempos simulados.
#include <windows.h>
#include "src/config_store.h"
#include "x12a_test.h"
#include "src/ble_hogp.h"
#include "src/ble_link.h"
#include "src/bt_hid.h"
#include "src/bt_stack.h"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
void Remap_Apply(HidPadState&) {}
bool Remap_IsCustom() { return false; }
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

struct Cmd { u16 op; u8 p[32]; u8 n; };
static Cmd g_cmd[256];
static int g_cmds;
static int g_failNext;      // comandos que no llegan a salir

static bool SendAcl(const u8*, u16) { return true; }
static bool SendCmd(u16 op, const u8* p, u8 n) {
    if (g_failNext > 0) { --g_failNext; return false; }
    if (g_cmds < 256) {
        Cmd& c = g_cmd[g_cmds++];
        memset(&c, 0, sizeof(c));
        c.op = op; c.n = n;
        if (p && n) memcpy(c.p, p, n > 32 ? 32 : n);
    }
    return true;
}
static bool SendCmdWait(u16 op, const u8*, u8, u8* evt, u16 cap, u16* len, unsigned int) {
    if (evt && cap >= 12u) {
        memset(evt, 0, 12);
        evt[0] = 0x0Eu; evt[1] = 10u; evt[2] = 1u;
        evt[3] = static_cast<u8>(op); evt[4] = static_cast<u8>(op >> 8);
        evt[6] = 9u;
        if (len) *len = 12u;
    }
    return true;
}
static int Count(u16 op, int from = 0) {
    int n = 0;
    for (int i = from; i < g_cmds; ++i) n += g_cmd[i].op == op;
    return n;
}
static int CountDisc(u16 h, int from = 0) {
    int n = 0;
    u16 v;  // BT_LE16 da la vuelta tambien en PC
    for (int i = from; i < g_cmds; ++i) { memcpy(&v, g_cmd[i].p, 2); n += g_cmd[i].op == 0x0406u && BT_LE16(v) == h; }
    return n;
}

static BtStack& Fresh(bool ble = false) {
    static BtStack s;
    BleHogp_Reset();
    BleLink_Reset();
    for (u16 h = 1u; h < 0x60u; ++h) BtHid_OnAclDisconnected(h);
    s.Reset();
    s.ResetHidState();
    s.OnControllerReset();
    const_cast<BtLinkCtl&>(s.LinkCtl()).ResetAll();
    BtStackTransport t;
    t.sendHciCmd = SendCmd; t.sendAclData = SendAcl; t.sendHciCmdWait = SendCmdWait;
    s.SetBleEnabled(false);
    s.BindTransport(t);
    s.SetControllerBufferLimits(310u, 8u);
    s.SetBleEnabled(ble);
    g_cmds = 0; g_failNext = 0;
    return s;
}
static void Run(BtStack& s, u32 ms) { for (u32 t = 0; t < ms; t += 25u) s.Tick(25u); }
static void Addr(int id, u8 a[6]) { memset(a, 0, 6); a[0] = static_cast<u8>(id); a[5] = 0x40u; }
static BtDiscoveredDevice Dev(int id, bool audio) {
    BtDiscoveredDevice d;
    memset(&d, 0, sizeof(d));
    Addr(id, d.bdAddr);
    sprintf(d.macStr, "40:00:00:00:00:%02X", id);
    strcpy(d.name, audio ? "Auriculares" : "Wireless Controller");
    d.classOfDevice = audio ? 0x240404u : 0x002508u;
    d.isAudioDevice = audio;
    return d;
}
static void EvReq(BtStack& s, int id, bool audio) {
    u8 e[12]; memset(e, 0, sizeof(e));
    e[0] = 4; e[1] = 10; Addr(id, &e[2]);
    const u32 cod = audio ? 0x240404u : 0x002508u;
    e[8] = static_cast<u8>(cod); e[9] = static_cast<u8>(cod >> 8); e[10] = static_cast<u8>(cod >> 16);
    e[11] = 1;
    s.OnHciEvent(e, sizeof(e));
}
static void EvConn(BtStack& s, int id, u16 h, u8 st = 0) {
    u8 e[13]; memset(e, 0, sizeof(e));
    e[0] = 3; e[1] = 11; e[2] = st; e[3] = static_cast<u8>(h); Addr(id, &e[5]); e[11] = 1;
    s.OnHciEvent(e, sizeof(e));
}
static void EvDisc(BtStack& s, u16 h, u8 st = 0, u8 reason = 0x16) {
    const u8 e[6] = { 5, 4, st, static_cast<u8>(h), 0, reason };
    s.OnHciEvent(e, sizeof(e));
}
static void EvStatus(BtStack& s, u16 op, u8 st) {
    const u8 e[6] = { 0x0F, 4, st, 1, static_cast<u8>(op), static_cast<u8>(op >> 8) };
    s.OnHciEvent(e, sizeof(e));
}
static void EvCancelDone(BtStack& s, int id, u8 st) {
    u8 e[12] = { 0x0E, 10, 1, 0x08, 0x04, st };
    Addr(id, &e[6]);
    s.OnHciEvent(e, sizeof(e));
}
static void Pad(BtStack& s, int id, u16 h) { EvReq(s, id, false); EvConn(s, id, h); }
static void EvLeConn(BtStack& s, int id, u16 h, u8 st = 0) {
    u8 e[21]; memset(e, 0, sizeof(e));
    e[0] = 0x3E; e[1] = 19; e[2] = 1; e[3] = st; e[4] = static_cast<u8>(h); e[7] = 0;
    if (st == 0) Addr(id, &e[8]);
    s.OnHciEvent(e, sizeof(e));
}
static void EvAdv(BtStack& s, int id) {
    static const char kName[] = "Xbox Wireless Controller";
    const u8 nlen = static_cast<u8>(sizeof(kName) - 1u);
    u8 e[64]; memset(e, 0, sizeof(e));
    e[0] = 0x3E; e[2] = 2; e[3] = 1; e[4] = 4; e[5] = 0;
    Addr(id, &e[6]);
    e[12] = static_cast<u8>(nlen + 2u); e[13] = static_cast<u8>(nlen + 1u); e[14] = 9;
    memcpy(&e[15], kName, nlen);
    e[15 + nlen] = 0xC0u;
    e[1] = static_cast<u8>(14u + nlen);
    s.OnHciEvent(e, static_cast<u16>(16u + nlen));
}
static int Level(BtStack& s, int id) { u8 a[6]; Addr(id, a); return s.LinkLevel(a); }
static bool Closing(BtStack& s, int id) { u8 a[6]; Addr(id, a); return s.LinkCtl().IsClosing(a); }
static bool Held(BtStack& s, int id) { u8 a[6]; Addr(id, a); return s.LinkCtl().IsHeld(a); }
static bool Drop(BtStack& s, int id) { u8 a[6]; Addr(id, a); return s.UserDisconnect(a); }
static u8 Result(BtStack& s, int id) { u8 a[6]; Addr(id, a); return s.LinkCtl().ResultOf(a); }

static void TestOnePadLeavesOthers() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11); Pad(s, 2, 0x12); Pad(s, 3, 0x13);
    CHECK(Level(s, 1) == 1 && Level(s, 2) == 1 && Level(s, 3) == 1);
    const int from = g_cmds;
    CHECK(Drop(s, 2));
    CHECK(CountDisc(0x12, from) == 1 && CountDisc(0x11, from) == 0 && CountDisc(0x13, from) == 0);
    CHECK(Closing(s, 2) && Level(s, 2) != 0);          // hasta el aviso no se da por hecho
    Run(s, 100);
    EvDisc(s, 0x12);
    CHECK(!Closing(s, 2) && Level(s, 2) == 0);
    Run(s, 10000);
    CHECK(CountDisc(0x12, from) == 1);
    CHECK(Level(s, 1) == 1 && Level(s, 3) == 1 && !Held(s, 1) && !Held(s, 3));
}

static void TestTwoAtOnce() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11); Pad(s, 2, 0x12); Pad(s, 3, 0x13);
    const int from = g_cmds;
    Drop(s, 1); Drop(s, 3);
    EvDisc(s, 0x13);
    CHECK(Closing(s, 1) && !Closing(s, 3) && Level(s, 3) == 0 && Level(s, 1) == 1);
    EvDisc(s, 0x11);
    CHECK(Level(s, 1) == 0 && Level(s, 2) == 1 && CountDisc(0x12, from) == 0);
}

static void TestNoAnswer() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11); Pad(s, 2, 0x12);
    const int from = g_cmds;
    Drop(s, 1);
    Run(s, 1700);
    CHECK(CountDisc(0x11, from) == 1);
    Run(s, 300);
    CHECK(CountDisc(0x11, from) == 2);                 // se repite
    CHECK(Level(s, 1) == 1);
    Run(s, 3100);
    CHECK(Level(s, 1) == 0 && !Closing(s, 1));          // plazo agotado: lado de la consola cerrado
    CHECK(Level(s, 2) == 1);
    const int after = g_cmds;
    EvDisc(s, 0x11);                                    // aviso tardio
    Run(s, 3000);
    CHECK(CountDisc(0x11, after) == 0 && Level(s, 2) == 1);
}

static void TestSendFails() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11);
    const int from = g_cmds;
    g_failNext = 3;
    Drop(s, 1);
    CHECK(CountDisc(0x11, from) == 0 && Level(s, 1) == 1); // antes: mando olvidado y enlace vivo
    Run(s, 1000);
    CHECK(CountDisc(0x11, from) == 1);
    EvDisc(s, 0x11);
    CHECK(Level(s, 1) == 0);
}

static void TestTwicePlusGoneByItself() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11);
    const int from = g_cmds;
    CHECK(Drop(s, 1) && Drop(s, 1));
    CHECK(CountDisc(0x11, from) == 1);
    EvDisc(s, 0x11, 0, 0x13);                           // el mando se fue solo mientras se esperaba
    CHECK(Level(s, 1) == 0 && !Closing(s, 1));
    CHECK(!Drop(s, 1));
    Run(s, 8000);
    CHECK(CountDisc(0x11, from) == 1);

    // Error en vez de aviso: "ese enlace no existe" cierra; otro error repite.
    Pad(s, 1, 0x11);
    Run(s, 100);
    const int f2 = g_cmds;
    CHECK(Level(s, 1) == 1);
    Drop(s, 1);
    EvDisc(s, 0x11, 0x0C);
    CHECK(Level(s, 1) == 1 && Closing(s, 1));
    Run(s, 400);
    CHECK(CountDisc(0x11, f2) == 2);
    EvStatus(s, 0x0406u, 0x02);
    CHECK(Level(s, 1) == 0 && !Closing(s, 1));
}

static void TestDisconnectWhileConnecting() {
    BtStack& s = Fresh();
    // Mando: llamada en marcha.
    CHECK(s.BeginConnection(Dev(1, false)));
    CHECK(Level(s, 1) == 1 && Result(s, 1) == BtLinkCtl::kConnecting);
    int from = g_cmds;
    CHECK(Drop(s, 1));
    CHECK(Count(0x0408u, from) == 1 && Closing(s, 1));
    CHECK(!s.CanConnect(Dev(1, false).bdAddr) && !s.CanConnect(Dev(2, false).bdAddr));
    EvCancelDone(s, 1, 0);
    EvConn(s, 1, 0, 0x02);
    CHECK(!Closing(s, 1) && Level(s, 1) == 0 && s.CanConnect(Dev(2, false).bdAddr));

    // Se cruzan: la conexion se abrio a la vez que se cancelaba. Hay que cortarla.
    CHECK(s.BeginConnection(Dev(1, false)));
    from = g_cmds;
    Drop(s, 1);
    EvConn(s, 1, 0x11);
    CHECK(CountDisc(0x11, from) == 1 && Level(s, 1) == 0 && Closing(s, 1));
    EvDisc(s, 0x11);
    CHECK(!Closing(s, 1));

    // Lo mismo con auriculares (antes solo se olvidaba el intento y se conectaban despues).
    CHECK(s.BeginConnection(Dev(5, true)));
    from = g_cmds;
    s.UserDisconnectAudio();
    CHECK(Count(0x0408u, from) == 1 && Level(s, 5) == 0);
    EvConn(s, 5, 0x15);
    CHECK(CountDisc(0x15, from) == 1 && s.GetAclHandle() == 0u);
    EvDisc(s, 0x15);

    // El adaptador dice que ya no habia intento, o no dice nada: no se queda bloqueado.
    CHECK(s.BeginConnection(Dev(1, false)));
    Drop(s, 1);
    EvCancelDone(s, 1, 0x02);
    CHECK(s.CanConnect(Dev(1, false).bdAddr));
    CHECK(s.BeginConnection(Dev(1, false)));
    Drop(s, 1);
    Run(s, 2600);
    CHECK(s.CanConnect(Dev(1, false).bdAddr));
}

static void TestAcceptedJustBefore() {
    BtStack& s = Fresh();
    EvReq(s, 1, false);                 // aceptada, aun sin abrir
    CHECK(Count(0x0409u) == 1);
    Drop(s, 1);
    EvConn(s, 1, 0x11);
    CHECK(CountDisc(0x11) == 1);
}

static void TestAdapterPulled() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11); Pad(s, 2, 0x12);
    Drop(s, 1);
    // Lo que hace el driver al retirar el adaptador.
    s.Reset(); s.ResetHidState();
    BtHid_OnAclDisconnected(0x11); BtHid_OnAclDisconnected(0x12);
    const int from = g_cmds;
    Run(s, 8000);
    CHECK(Count(0x0406u, from) == 0 && !Closing(s, 1));
    CHECK(Held(s, 1) && !Held(s, 2));   // lo que se pidio desconectar no vuelve solo
    CHECK(!s.BeginConnection(Dev(1, false), false));
    CHECK(s.BeginConnection(Dev(2, false), false));
}

static void TestHoldAndButton() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11);
    Drop(s, 1);
    EvDisc(s, 0x11);
    CHECK(!s.BeginConnection(Dev(1, false), false));    // la reconexion automatica no lo toca
    int from = g_cmds;
    EvReq(s, 1, false);                                 // insiste nada mas cortarlo
    CHECK(Count(0x040Au, from) == 1 && Count(0x0409u, from) == 0);
    Run(s, 1000);
    EvReq(s, 1, false);
    CHECK(Count(0x040Au, from) == 2);                   // y no alarga el margen
    Run(s, 2100);
    EvReq(s, 1, false);                                 // boton del mando
    CHECK(Count(0x0409u, from) == 1 && !Held(s, 1));
    EvConn(s, 1, 0x14);
    CHECK(Level(s, 1) == 1 && CountDisc(0x14, from) == 0);

    // Otro mando entra sin esperar nada mientras uno esta retenido.
    Drop(s, 1); EvDisc(s, 0x14);
    from = g_cmds;
    EvReq(s, 2, false);
    CHECK(Count(0x0409u, from) == 1);

    // Conectar levanta la retencion al momento.
    CHECK(s.BeginConnection(Dev(1, false), true));
    CHECK(!Held(s, 1));
    EvConn(s, 1, 0x16);
    CHECK(Level(s, 1) == 1);
}

static void TestAudioHold() {
    BtStack& s = Fresh();
    EvReq(s, 5, true); EvConn(s, 5, 0x15);
    CHECK(s.GetAclHandle() == 0x15u);
    int from = g_cmds;
    s.UserDisconnectAudio();
    CHECK(CountDisc(0x15, from) == 1 && s.GetAclHandle() == 0u);
    EvDisc(s, 0x15);
    for (int i = 0; i < 6; ++i) { Run(s, 5000); EvReq(s, 5, true); } // insisten cada 5 s
    CHECK(Count(0x0409u, from) == 0);
    Run(s, 10100);                                      // se apagaron y vuelven
    EvReq(s, 5, true);
    CHECK(Count(0x0409u, from) == 1);
}

static void TestAudioKeepsPlaying() {
    // Con audio enlazado, desconectar un mando no manda nada al enlace de audio.
    BtStack& s = Fresh();
    EvReq(s, 5, true); EvConn(s, 5, 0x15);
    Pad(s, 1, 0x11);
    const int from = g_cmds;
    CHECK(s.UserDisconnectPads() == 1u);
    CHECK(CountDisc(0x11, from) == 1 && CountDisc(0x15, from) == 0 && s.GetAclHandle() == 0x15u);
    EvDisc(s, 0x11);
    CHECK(s.GetAclHandle() == 0x15u);
}

static void TestCreditsOnForcedClose() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11); Pad(s, 2, 0x12);
    static const u8 data[8] = { 0 };
    const int base = s.GetAclCreditsAvailable();
    s.SendL2capDataOnHandle(0x11, 0x40, data, 8);
    s.SendL2capDataOnHandle(0x12, 0x40, data, 8);
    CHECK(s.GetAclCreditsAvailable() == base - 2);
    Drop(s, 1);
    const int inFlight = 8 - s.GetAclCreditsAvailable();
    Run(s, 1000);
    EvDisc(s, 0x11);
    CHECK(8 - s.GetAclCreditsAvailable() < inFlight);   // solo vuelven los suyos
    CHECK(8 - s.GetAclCreditsAvailable() >= 1);
}

static void TestAttemptResult() {
    BtStack& s = Fresh();
    CHECK(s.BeginConnection(Dev(1, false)));
    Run(s, 3000);
    CHECK(Result(s, 1) == BtLinkCtl::kConnecting);
    EvConn(s, 1, 0, 0x04);                              // apagado: Page Timeout
    Run(s, 1000);
    CHECK(Result(s, 1) == BtLinkCtl::kFailed);
    CHECK(s.BeginConnection(Dev(1, false)));            // reintento
    CHECK(Result(s, 1) == BtLinkCtl::kConnecting);
    EvStatus(s, 0x0405u, 0x0C);
    Run(s, 1000);
    CHECK(Result(s, 1) == BtLinkCtl::kFailed);
    // Sin ningun aviso, a los 15 s se cancela la llamada en vez de dejarla viva.
    CHECK(s.BeginConnection(Dev(1, false)));
    const int from = g_cmds;
    Run(s, 15100);
    CHECK(Count(0x0408u, from) == 1);
    Run(s, 4000);
    CHECK(Result(s, 1) == BtLinkCtl::kFailed && s.CanConnect(Dev(1, false).bdAddr));
}

static void TestBle() {
    BtStack& s = Fresh(true);
    for (int i = 0; i < 400 && !BleLink_IsScanning(); ++i) Run(s, 25);
    CHECK(BleLink_IsScanning());
    EvAdv(s, 7);
    CHECK(BleHogp_IsConnecting() && Level(s, 7) == 1);
    EvLeConn(s, 7, 0x41);
    CHECK(BleHogp_IsHandle(0x41));
    Pad(s, 1, 0x11);
    int from = g_cmds;
    CHECK(Drop(s, 7));                                  // antes: por MAC no hacia nada en BLE
    CHECK(CountDisc(0x41, from) == 1 && CountDisc(0x11, from) == 0);
    EvDisc(s, 0x41);
    CHECK(Level(s, 7) == 0 && Level(s, 1) == 1);
    for (int i = 0; i < 40; ++i) { Run(s, 500); EvAdv(s, 7); }      // sigue anunciandose 20 s
    CHECK(Count(0x200Du, from) == 0 && Held(s, 7));
    bool listed = false;                                // y la busqueda del Manager lo sigue viendo
    for (int i = 0; i < BleLink_GetFoundCount(); ++i) {
        if (memcmp(BleLink_GetFound(i)->addr, Dev(7, false).bdAddr, 6) == 0) listed = true;
    }
    CHECK(listed);
    EvAdv(s, 8);                                        // otro mando BLE si entra
    CHECK(Level(s, 8) == 1);
    CHECK(Drop(s, 8));                                  // y se cancela a medio conectar
    CHECK(Count(0x200Eu, from) >= 1 && Level(s, 8) == 0);
    EvLeConn(s, 8, 0, 0x02);
    CHECK(s.CanConnect(Dev(8, false).bdAddr));
    const int f2 = g_cmds;
    Run(s, 20000);                                      // calla y vuelve con su boton
    EvAdv(s, 7);
    CHECK(Count(0x200Du, f2) == 1 && Level(s, 7) == 1);
    EvLeConn(s, 7, 0x42);

    // Cancelar cruzado con la conexion: se corta el enlace que llego a abrirse.
    Drop(s, 7); EvDisc(s, 0x42);
    BtDiscoveredDevice d = Dev(7, false);
    d.isBle = true;
    CHECK(s.BeginConnection(d));
    from = g_cmds;
    Drop(s, 7);
    EvLeConn(s, 7, 0x43);
    CHECK(CountDisc(0x43, from) == 1 && Level(s, 7) == 0);
    EvDisc(s, 0x43);

    // Sin aviso: el lado de la consola queda libre para otro mando.
    CHECK(s.BeginConnection(d));
    EvLeConn(s, 7, 0x44);
    Drop(s, 7);
    Run(s, 5200);
    CHECK(Level(s, 7) == 0 && !BleHogp_IsConnected());
}

static void TestTableIsBounded() {
    static BtLinkCtl c;
    c.ResetAll();
    u8 a[6];
    for (int i = 0; i < 40; ++i) { Addr(i + 1, a); c.Hold(a, false, false); }
    Addr(40, a); CHECK(c.IsHeld(a));
    Addr(1, a); CHECK(!c.IsHeld(a));
    int ok = 0;
    for (int i = 0; i < 12; ++i) { Addr(i + 1, a); ok += c.Begin(static_cast<u16>(i + 1), a, false); }
    CHECK(ok == BtLinkCtl::kMaxCloses);
}

// La hora de uso se guarda, un valor antiguo sin ella vale, y no se escribe a cada momento.
static void TestLastUsed() {
    CHECK(RecentTime_WorthSaving(0u, 1000000u) && RecentTime_WorthSaving(1000000u, 1003600u));
    CHECK(!RecentTime_WorthSaving(1000000u, 1003599u) && !RecentTime_WorthSaving(1000000u, 1000000u));
    CHECK(!RecentTime_WorthSaving(1000000u, 0u));      // consola sin hora
    CHECK(RecentTime_WorthSaving(1000000u, 500000u));  // la hora se corrigio hacia atras
    CreateDirectoryA("build\\x9b_cfg", NULL);
    FILE* f = fopen("build\\x9b_cfg\\config.ini", "wb");
    CHECK(f != NULL);
    if (!f) return;
    fputs("saved_count=2\nsaved_0_mac=11:22:33:44:55:66\nsaved_0_used=1798000000\n"
          "saved_1_mac=11:22:33:44:55:77\n", f);
    fclose(f);
    static AnyLinkConfig cfg;
    LoadAnyLinkConfig("build\\x9b_cfg", cfg);
    CHECK(cfg.savedDeviceCount == 2 && cfg.savedDevices[0].lastUsed == 1798000000u && cfg.savedDevices[1].lastUsed == 0u);
    DeleteFileA("build\\x9b_cfg\\config.ini");
    RemoveDirectoryA("build\\x9b_cfg");
}

// #35: al apagar la consola los mandos tardaban 20 s en apagarse.
static u32 Supervision(u16 h) {
    u32 v = 0;
    for (int i = 0; i < g_cmds; ++i) {
        const Cmd& c = g_cmd[i];
        u16 w[2];  // BT_LE16 da la vuelta tambien en PC
        memcpy(w, c.p, 4);
        if (c.op == 0x0C37u && c.n == 4 && BT_LE16(w[0]) == h) v = BT_LE16(w[1]);
    }
    return v;
}
static void TestSupervision() {
    BtStack& s = Fresh();
    Pad(s, 1, 0x11);                                    // el mando llama
    CHECK(Supervision(0x11) == 8000u);                  // 5 s
    Fresh();
    CHECK(s.BeginConnection(Dev(2, false)));            // lo llama la consola
    EvConn(s, 2, 0x12);
    CHECK(Supervision(0x12) == 8000u);
    Fresh();
    CHECK(s.BeginConnection(Dev(3, true)));             // audio: sigue en 20 s
    EvConn(s, 3, 0x13);
    CHECK(Supervision(0x13) == 32000u);
}

int main() {
    TestSupervision();
    TestOnePadLeavesOthers();
    TestTwoAtOnce();
    TestNoAnswer();
    TestSendFails();
    TestTwicePlusGoneByItself();
    TestDisconnectWhileConnecting();
    TestAcceptedJustBefore();
    TestAdapterPulled();
    TestHoldAndButton();
    TestAudioHold();
    TestAudioKeepsPlaying();
    TestCreditsOnForcedClose();
    TestAttemptResult();
    TestBle();
    TestTableIsBounded();
    TestLastUsed();
    return Finish("test_bt_link_ctl");
}
