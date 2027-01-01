// SPDX-License-Identifier: GPL-3.0-or-later
// Cuenta de paquetes ACL en vuelo con varios enlaces (src/bt_stack.cpp real contra un
// adaptador simulado). Compila tambien con el codigo anterior a X12a (/DX12A_OLD).
#include "x12a_test.h"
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

// --- Adaptador simulado: buffers contados por enlace, como los reales ---------------
static const u16 kBuffers = 8u;
struct Dongle {
    u16 handle[8];
    int held[8];
    int total;
    int overflow;   // enviado con todos los buffers ocupados: aqui cae un firmware real
    u16 leHandle;
    u16 leLimit;
    u16 lastAclLen;
    u16 lastPb;
    int Slot(u16 h) {
        for (int i = 0; i < 8; ++i) if (handle[i] == h) return i;
        for (int i = 0; i < 8; ++i) if (handle[i] == 0u) { handle[i] = h; return i; }
        return 0;
    }
    void Take(u16 h) {
        const int leHeld = leLimit ? held[Slot(leHandle)] : 0;
        if (leLimit && h == leHandle) {
            if (leHeld >= leLimit) ++overflow;
        } else if (total - leHeld >= kBuffers) {
            ++overflow;
        }
        ++held[Slot(h)];
        ++total;
    }
};
static Dongle g_dongle;

static bool SendAcl(const u8* d, u16 len) {
    if (len < 4u) return false;
    u16 h, aclLen;
    memcpy(&h, d, 2);
    memcpy(&aclLen, d + 2, 2);
    g_dongle.lastPb = static_cast<u16>((BT_LE16(h) >> 12) & 3u);
    g_dongle.lastAclLen = BT_LE16(aclLen);
    g_dongle.Take(static_cast<u16>(BT_LE16(h) & 0x0FFFu));  // la macro da la vuelta tambien en PC
    return true;
}
static bool SendCmd(u16, const u8*, u8) { return true; }
static bool SendCmdWait(u16 op, const u8*, u8, u8* evt, u16 cap, u16* len, unsigned int) {
    if (evt && cap >= 6u) {
        const u8 e[6] = { 0x0Eu, 4u, 1u, static_cast<u8>(op), static_cast<u8>(op >> 8), 0u };
        memcpy(evt, e, 6);
        if (len) *len = 6u;
    }
    return true;
}
static void Bind(BtStack& s) {
    BtStackTransport t;
    t.sendHciCmd = SendCmd;
    t.sendAclData = SendAcl;
    t.sendHciCmdWait = SendCmdWait;
    s.BindTransport(t);
    s.SetControllerBufferLimits(310u, kBuffers);
    memset(&g_dongle, 0, sizeof(g_dongle));
}

// Un evento Number_Of_Completed_Packets con uno o dos enlaces, por pares.
static void Complete(BtStack& s, u16 h1, u16 n1, u16 h2 = 0u, u16 n2 = 0u) {
    u8 e[11];
    const u8 links = h2 ? 2u : 1u;
    e[0] = 0x13u; e[1] = static_cast<u8>(1u + links * 4u); e[2] = links;
    e[3] = static_cast<u8>(h1); e[4] = static_cast<u8>(h1 >> 8);
    e[5] = static_cast<u8>(n1); e[6] = static_cast<u8>(n1 >> 8);
    e[7] = static_cast<u8>(h2); e[8] = static_cast<u8>(h2 >> 8);
    e[9] = static_cast<u8>(n2); e[10] = static_cast<u8>(n2 >> 8);
    g_dongle.held[g_dongle.Slot(h1)] -= n1;
    g_dongle.total -= n1;
    if (h2) {
        g_dongle.held[g_dongle.Slot(h2)] -= n2;
        g_dongle.total -= n2;
    }
    s.OnHciEvent(e, static_cast<u16>(3u + links * 4u));
}
static void Disconnect(BtStack& s, u16 h) {
    const int i = g_dongle.Slot(h);
    g_dongle.total -= g_dongle.held[i];
    g_dongle.held[i] = 0;
    g_dongle.handle[i] = 0u;
    const u8 e[6] = { 0x05u, 4u, 0x00u, static_cast<u8>(h), static_cast<u8>(h >> 8), 0x13u };
    s.OnHciEvent(e, sizeof(e));
}
static bool Send(BtStack& s, u16 h, u16 cid = 0x0040u) {
    static const u8 data[20] = { 0 };
    return s.SendL2capDataOnHandle(h, cid, data, sizeof(data));
}
static int InFlight(const BtStack& s) { return kBuffers - s.GetAclCreditsAvailable(); }

static void TestTwoHandlesInOneEvent() {
    static BtStack s;
    Bind(s);
    CHECK(Send(s, 0x0001u) && Send(s, 0x0001u) && Send(s, 0x0001u));
    CHECK(Send(s, 0x0002u) && Send(s, 0x0002u));
    CHECK(InFlight(s) == 5);
    Complete(s, 0x0001u, 1u, 0x0002u, 1u);
    CHECK(InFlight(s) == 3);
    CHECK(InFlight(s) == g_dongle.total);
}

static BtDiscoveredDevice OffDevice() {
    BtDiscoveredDevice d;
    memset(&d, 0, sizeof(d));
    d.bdAddr[0] = 1u;
    strcpy(d.macStr, "00:00:00:00:00:01");
    strcpy(d.name, "apagado");
    d.classOfDevice = 0x240404u;
    d.isAudioDevice = true;
    return d;
}

// Un auricular apagado se reintenta una y otra vez con un mando conectado y ocupado.
// Miles de intentos: la cuenta tiene que ser siempre la del adaptador.
static void TestFailedAttemptsKeepOtherLinks() {
    static BtStack s;
    Bind(s);
    const BtDiscoveredDevice dev = OffDevice();
    const u16 pad = 0x0010u;
    int wrong = 0;
    for (int cycle = 0; cycle < 5000; ++cycle) {
        for (int i = 0; i < 6; ++i) Send(s, pad);
        s.BeginConnection(dev, false);
        for (int i = 0; i < 6; ++i) Send(s, pad);
        // Page Timeout del intento.
        u8 fail[13];
        memset(fail, 0, sizeof(fail));
        fail[0] = 0x03u; fail[1] = 11u; fail[2] = 0x04u;
        memcpy(&fail[5], dev.bdAddr, 6);
        fail[11] = 0x01u;
        s.OnHciEvent(fail, sizeof(fail));
        if (InFlight(s) != g_dongle.total) ++wrong;
        Complete(s, pad, static_cast<u16>(g_dongle.held[g_dongle.Slot(pad)]));
        if (InFlight(s) != 0) ++wrong;
    }
    CHECK(wrong == 0);
    CHECK(g_dongle.overflow == 0);
}

// Un mando que se va con paquetes pendientes no puede dejar sin turno a los demas.
static void TestDisconnectFreesOnlyItsLink() {
    static BtStack s;
    Bind(s);
    int wrong = 0;
    for (int cycle = 0; cycle < 3000; ++cycle) {
        CHECK(Send(s, 0x0021u) && Send(s, 0x0021u) && Send(s, 0x0021u));
        CHECK(Send(s, 0x0022u) && Send(s, 0x0022u));
        Disconnect(s, 0x0021u);
        if (InFlight(s) != 2) ++wrong;
        Complete(s, 0x0022u, 2u);
        if (InFlight(s) != 0) ++wrong;
    }
    CHECK(wrong == 0);
    CHECK(g_dongle.overflow == 0);
}

// Un enlace lento (mando dormido) retiene sus paquetes: a los 1,2 s no se puede enviar
// como si los buffers estuvieran libres.
static void TestSlowLinkIsNotForgotten() {
    static BtStack s;
    Bind(s);
    int sent = 0;
    for (int ms = 0; ms < 15000; ms += 100) {
        if (Send(s, 0x0031u)) ++sent;
        s.Tick(100u);
    }
    CHECK(sent <= kBuffers);
    CHECK(g_dongle.overflow == 0);
    Complete(s, 0x0031u, static_cast<u16>(g_dongle.total));
    CHECK(InFlight(s) == 0 && Send(s, 0x0031u));
}

#ifndef X12A_OLD
static u8 g_features[14];
static u8 g_leSize[9];
static u16 g_leSizeLen;
static int g_probeCommands;

static bool ProbeCmd(u16 op, const u8*, u8, u8* evt, u16 cap, u16* len, unsigned int) {
    ++g_probeCommands;
    const u8* reply = (op == 0x1003u) ? g_features : g_leSize;
    const u16 replyLen = (op == 0x1003u) ? sizeof(g_features) : g_leSizeLen;
    if (replyLen == 0u || cap < replyLen) return false;
    memcpy(evt, reply, replyLen);
    *len = replyLen;
    return true;
}

static void TestLeBufferProbe() {
    HciAclBufferSize classic = { 310u, 10u };
    g_features[10] = 0x40u;
    g_leSize[6] = 27u;
    g_leSize[8] = 2u;
    g_leSizeLen = sizeof(g_leSize);
    HciLeAclProbe le = HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd);
    CHECK(le.mode == HCI_LE_ACL_DEDICATED && le.read && !le.error);
    CHECK(le.reported.len == 27u && le.reported.count == 2u);

    g_leSize[6] = 0u;
    g_leSize[8] = 0u;
    le = HciUsb_ProbeLeAclBuffers(6u, BT_QUIRK_FIXUP_BUFFER_SIZE, classic, ProbeCmd);
    CHECK(le.mode == HCI_LE_ACL_SHARED && le.read && !le.error && le.reported.count == 0u);
    g_leSize[6] = 27u; // El contador selecciona el pool incluso si el MTU LE no es cero.
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_SHARED);

    classic.len = 26u;
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);
    classic.len = 27u;
    classic.count = 0u;
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);
    classic.count = 1u;
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_SHARED);

    g_features[10] = 0u;
    g_probeCommands = 0;
    le = HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd);
    CHECK(le.mode == HCI_LE_ACL_UNAVAILABLE && !le.read && le.error && g_probeCommands == 1);
    g_features[10] = 0x40u;
    g_probeCommands = 0;
    le = HciUsb_ProbeLeAclBuffers(6u, BT_QUIRK_DISABLE_BLE, classic, ProbeCmd);
    CHECK(le.mode == HCI_LE_ACL_UNAVAILABLE && le.error && g_probeCommands == 0);
    CHECK(HciUsb_ProbeLeAclBuffers(5u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);
    CHECK(g_probeCommands == 0);

    g_leSize[5] = 1u;
    g_leSizeLen = 6u;
    le = HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd);
    CHECK(le.mode == HCI_LE_ACL_UNAVAILABLE && le.status == 1 && !le.read);
    g_leSize[5] = 0u;
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);
    g_leSizeLen = 0u;
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);

    g_leSizeLen = sizeof(g_leSize);
    g_features[10] = 0x60u; // Controlador LE-only: no hay pool BR/EDR compartible.
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);
    g_leSize[6] = 26u;
    g_leSize[8] = 1u;
    CHECK(HciUsb_ProbeLeAclBuffers(6u, 0u, classic, ProbeCmd).mode == HCI_LE_ACL_UNAVAILABLE);
}

static void OpenLe(BtStack& s, u16 h, bool enhanced = false) {
    u8 e[33] = { 0x3Eu, 19u, 0x01u, 0u, static_cast<u8>(h), static_cast<u8>(h >> 8) };
    if (enhanced) {
        e[1] = 31u;
        e[2] = 0x0Au;
    }
    s.OnHciEvent(e, static_cast<u16>(e[1] + 2u));
}

static void TestSharedLeCredits() {
    static BtStack s;
    Bind(s);
    s.SetControllerBufferLimits(310u, kBuffers, HCI_LE_ACL_SHARED);
    const u16 classic = 0x0010u, le = 0x0020u;
    OpenLe(s, le);
    for (u16 i = 0; i < kBuffers / 2; ++i) {
        CHECK(Send(s, classic) && Send(s, le, 0x0004u));
    }
    CHECK(g_dongle.total == kBuffers && g_dongle.overflow == 0);
    CHECK(!Send(s, classic) && !Send(s, le, 0x0006u));
    s.OnHciEventsLost();
    s.OnAclTxDropped(le, true);
    s.Tick(1300u);
    CHECK(s.GetAclCreditsAvailable() == 0u && !s.NeedsAclReset());
    Complete(s, classic, 1u, le, 1u);
    CHECK(s.GetAclCreditsAvailable() == 2u);
    CHECK(Send(s, le, 0x0005u) && Send(s, classic));
    Disconnect(s, le);
    CHECK(s.GetAclCreditsAvailable() == kBuffers / 2 && g_dongle.total == kBuffers / 2);
    s.Tick(22000u);
    CHECK(s.NeedsAclReset());
    CHECK(s.GetAclCreditsAvailable() == kBuffers / 2);
    s.OnControllerReset();
    CHECK(!s.NeedsAclReset() && s.GetAclCreditsAvailable() == kBuffers);
}

static void TestDedicatedLeCredits() {
    static BtStack s;
    Bind(s);
    const u16 classic = 0x0010u, le = 0x0020u;
    s.SetControllerBufferLimits(310u, kBuffers, HCI_LE_ACL_DEDICATED, 27u, 2u);
    g_dongle.leHandle = le;
    g_dongle.leLimit = 2u;
    OpenLe(s, le, true);
    for (u16 i = 1; i < kBuffers; ++i) CHECK(Send(s, classic));
    CHECK(!Send(s, classic));
    const u8 pdu[24] = { 0 };
    CHECK(s.SendL2capDataOnHandle(le, 0x0004u, pdu, sizeof(pdu)));
    CHECK(g_dongle.held[g_dongle.Slot(le)] == 2 && g_dongle.lastAclLen == 1u && g_dongle.lastPb == 1u);
    CHECK(!Send(s, le, 0x0004u));
    Complete(s, classic, 1u);
    CHECK(!Send(s, le, 0x0004u) && Send(s, classic));
    Complete(s, le, 1u);
    CHECK(!s.SendL2capDataOnHandle(le, 0x0004u, pdu, sizeof(pdu))); // requiere dos creditos
    CHECK(Send(s, le, 0x0006u) && g_dongle.lastPb == 0u);
    CHECK(g_dongle.overflow == 0 && s.GetAclCreditsAvailable() == 1u);
}

static void TestOneSharedCredit() {
    static BtStack s;
    Bind(s);
    s.SetControllerBufferLimits(27u, 1u, HCI_LE_ACL_SHARED);
    OpenLe(s, 0x0020u);
    CHECK(s.GetMaxAclDataLen() == 27u && s.GetAclCreditsMax() == 1u);
    CHECK(Send(s, 0x0020u, 0x0004u));
    CHECK(!Send(s, 0x0010u) && s.GetAclCreditsAvailable() == 0u);
    Complete(s, 0x0020u, 1u);
    CHECK(Send(s, 0x0010u));
}

static void TestLostEventStillRecovers() {
    static BtStack s;
    Bind(s);
    while (Send(s, 0x0041u)) {}
    s.OnHciEventsLost();        // la cola de eventos se lleno: falta un aviso
    for (int ms = 0; ms < 1300; ms += 100) s.Tick(100u);
    CHECK(InFlight(s) == 0);
    // Sin indicios tampoco se queda atascado para siempre.
    while (Send(s, 0x0041u)) {}
    for (int ms = 0; ms < 22000; ms += 100) s.Tick(100u);
    CHECK(InFlight(s) == 0);
    // Un envio que USBD no llego a hacer devuelve su credito.
    CHECK(Send(s, 0x0041u));
    s.OnAclTxDropped(0x0041u);
    CHECK(InFlight(s) == 0);
    CHECK(Send(s, 0x0041u));
    s.OnControllerReset();
    CHECK(InFlight(s) == 0);
}

// Orden al azar con 20 enlaces (mas de los que caben en la tabla).
static void TestRandomWalk() {
    AclCredits c;
    c.ResetAll();
    int real[21];
    memset(real, 0, sizeof(real));
    srand(12);
    int bad = 0;
    for (int n = 0; n < 200000; ++n) {
        const int h = 1 + rand() % 12;
        const int op = rand() % 10;
        if (op < 5) { c.OnSent(static_cast<u16>(h)); ++real[h]; }
        else if (op < 9) {
            const int k = real[h] > 0 ? 1 + rand() % real[h] : 0;
            if (k) { c.OnCompleted(static_cast<u16>(h), static_cast<u16>(k)); real[h] -= k; }
        } else { c.LinkClosed(static_cast<u16>(h)); real[h] = 0; }
        int sum = 0;
        for (int i = 1; i <= 12; ++i) sum += real[i];
        if (sum != c.total) ++bad;
    }
    CHECK(bad == 0);
    c.ResetAll();
    for (u16 h = 1; h <= 20u; ++h) c.OnSent(h);
    CHECK(c.total == 20u);
    for (u16 h = 1; h <= 20u; ++h) c.OnCompleted(h, 1u);
    CHECK(c.total == 0u);
    // Un aviso de un enlace que no existe no quita nada a los demas.
    c.OnSent(5u);
    c.OnCompleted(0x0EFFu, 3u);
    CHECK(c.total == 1u && c.unknownHandle == 1u);
}
#endif

int main(int, char**) {
    TestTwoHandlesInOneEvent();
    TestFailedAttemptsKeepOtherLinks();
    TestDisconnectFreesOnlyItsLink();
    TestSlowLinkIsNotForgotten();
#ifndef X12A_OLD
    TestLeBufferProbe();
    TestSharedLeCredits();
    TestDedicatedLeCredits();
    TestOneSharedCredit();
    TestLostEventStillRecovers();
    TestRandomWalk();
#endif
    return Finish("test_acl_credits");
}
