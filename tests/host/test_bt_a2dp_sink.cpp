// SPDX-License-Identifier: GPL-3.0-or-later
// Conectar un altavoz o auricular (issue #33) con src/bt_stack.cpp real contra un receptor
// simulado: anuncia los canales en cualquier orden, exige emparejar o abre el suyo a la vez.
#define ANYLINK_HOST_TEST 1     // los paquetes van con el orden de bytes real
#include <windows.h>
#include "x12a_test.h"
#include "src/bt_stack.cpp"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
void Remap_Apply(HidPadState&) {}
bool Remap_IsCustom() { return false; }
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

static const u16 kH = 0x15u;
struct Sep { u8 seid, inUse, video, source, codec, rejectCaps, rejectConf; };   // codec 0: SBC, 2: AAC
struct Sink {
    Sep sep[10]; int seps;
    u16 refuse;                 // motivo con el que rechaza el canal mientras no haya cifrado
    bool refuseAlways, ownChannel;
    // visto
    bool cipher; int auth, confSeid, confs, asked, connReqs;
};
static Sink g;
struct Pkt { u8 b[256]; u16 n; };
static Pkt g_q[128]; static int g_qn;
static BtStack g_s;

static bool SendAcl(const u8* d, u16 n) { if (g_qn < 128 && n <= 256) { memcpy(g_q[g_qn].b, d, n); g_q[g_qn++].n = n; } return true; }
static bool SendCmdWait(u16, const u8*, u8, u8*, u16, u16*, unsigned int) { return false; }
static bool g_authAsked, g_encAsked;
static bool SendCmd(u16 op, const u8*, u8) {
    if (op == HCI_OP_AUTH_REQUESTED) { ++g.auth; g_authAsked = true; }
    if (op == HCI_OP_SET_CONN_ENCRYPTION) g_encAsked = true;
    return true;
}
static void Put16(u8* p, u16 v) { p[0] = static_cast<u8>(v); p[1] = static_cast<u8>(v >> 8); }
static void Rx(u16 cid, const u8* d, u16 n) {
    u8 p[300];
    Put16(p, static_cast<u16>(kH | 0x2000u)); Put16(p + 2, static_cast<u16>(n + 4)); Put16(p + 4, n); Put16(p + 6, cid);
    memcpy(p + 8, d, n);
    g_s.OnAclPacket(p, static_cast<u16>(n + 8));
}
static void Sig(u8 code, u8 id, const u16* v, int n) {
    u8 p[32]; p[0] = code; p[1] = id; Put16(p + 2, static_cast<u16>(n * 2));
    for (int i = 0; i < n; ++i) Put16(p + 4 + i * 2, v[i]);
    Rx(1, p, static_cast<u16>(4 + n * 2));
}
static void Conf(u16 localCid) { const u16 v[2] = { localCid, 0 }; Sig(4, 9, v, 2); }
static void Avdtp(const u8* d) {
    const u8 tx = d[0] & 0xF0u, sig = d[1] & 0x3Fu;
    if (d[0] & 3u) return;      // respuesta a lo nuestro
    u8 r[40]; r[0] = static_cast<u8>(tx | 2u); r[1] = sig; u16 n = 2;
    const Sep* e = NULL;
    for (int i = 0; i < g.seps; ++i) if (g.sep[i].seid == (d[2] >> 2)) e = &g.sep[i];
    if (sig == 1) {
        for (int i = 0; i < g.seps; ++i) {
            r[n++] = static_cast<u8>((g.sep[i].seid << 2) | (g.sep[i].inUse << 1));
            r[n++] = static_cast<u8>((g.sep[i].video << 4) | (g.sep[i].source ? 0 : 8));
        }
    } else if (sig == 2) {
        ++g.asked;
        if (!e || e->rejectCaps) { r[0] |= 1u; r[n++] = 0x12; }
        else {
            const u8 sbc[10] = { 1, 0, 7, 6, 0, 0, 0xFF, 0xFF, 2, 53 }, aac[12] = { 1, 0, 7, 8, 0, 2, 0x80, 1, 0x8C, 0x84, 0xE2, 0 };
            memcpy(r + n, e->codec ? aac : sbc, e->codec ? 12 : 10); n = static_cast<u16>(n + (e->codec ? 12 : 10));
        }
    } else if (sig == 3) {
        ++g.confs;
        if (e && e->rejectConf) { r[0] |= 1u; r[n++] = 7; r[n++] = 0x13; }
        else g.confSeid = e ? e->seid : 0;
    }
    Rx(0x51, r, n);
}
static void Step() {            // el receptor contesta a todo lo que tiene pendiente
    for (int guard = 0; guard < 400; ++guard) {
        if (g_authAsked) {
            g_authAsked = false;
            const u8 e[5] = { 0x06, 3, 0, kH, 0 }; g_s.OnHciEvent(e, 5); continue;
        }
        if (g_encAsked) {
            g_encAsked = false; g.cipher = true;
            const u8 e[6] = { 0x08, 4, 0, kH, 0, 1 }; g_s.OnHciEvent(e, 6); continue;
        }
        if (g_qn == 0) return;
        const Pkt p = g_q[0];
        memmove(g_q, g_q + 1, sizeof(Pkt) * --g_qn);
        const u8 done[7] = { 0x13, 5, 1, kH, 0, 1, 0 }; g_s.OnHciEvent(done, 7);
        const u16 cid = BT_READ_LE16(p.b + 6);
        const u8* d = p.b + 8;
        if (cid == 0x70) { Avdtp(d); continue; }
        if (cid != 1) continue;
        if (d[0] == 2) {        // piden canal
            const u16 scid = BT_READ_LE16(d + 6);
            if (scid == 0x51) ++g.connReqs;
            if (scid == 0x51 && g.ownChannel) {
                const u16 own[2] = { 0x19, 0x70 }; Sig(2, 5, own, 2); Conf(0x51);
                const u16 no[4] = { 0, scid, 4, 0 }; Sig(3, d[1], no, 4);
            } else if (scid == 0x51 && g.refuse && (!g.cipher || g.refuseAlways)) {
                const u16 no[4] = { 0, scid, g.refuse, 0 }; Sig(3, d[1], no, 4);
            } else {
                const u16 ok[4] = { static_cast<u16>(scid == 0x51 ? 0x70 : 0x71), scid, 0, 0 };
                Sig(3, d[1], ok, 4); Conf(scid);
            }
        } else if (d[0] == 4) { // configuran
            const u16 theirs = BT_READ_LE16(d + 4);
            const u16 ok[3] = { static_cast<u16>(theirs == 0x70 ? 0x51 : 0x52), 0, 0 }; Sig(5, d[1], ok, 3);
        }
    }
    CHECK(!"no termina");
}
static void Clear() { memset(&g, 0, sizeof(g)); }
static void Add(u8 seid, u8 codec, u8 inUse = 0) { Sep& e = g.sep[g.seps++]; memset(&e, 0, sizeof(e)); e.seid = seid; e.codec = codec; e.inUse = inUse; }
static BtConnState Connect() {
    g_qn = 0; g_authAsked = g_encAsked = false;
    BtHid_OnAclDisconnected(kH);
    g_s.Reset(); g_s.ResetHidState(); g_s.OnControllerReset();
    const_cast<BtLinkCtl&>(g_s.LinkCtl()).ResetAll();
    BtStackTransport t; t.sendHciCmd = SendCmd; t.sendAclData = SendAcl; t.sendHciCmdWait = SendCmdWait;
    g_s.SetBleEnabled(false);
    g_s.BindTransport(t);
    g_s.SetControllerBufferLimits(1021u, 6u);
    BtDiscoveredDevice d; memset(&d, 0, sizeof(d));
    d.bdAddr[0] = 7; d.bdAddr[5] = 0x40; strcpy(d.macStr, "40:00:00:00:00:07"); strcpy(d.name, "Bose Mini");
    d.classOfDevice = 0x240414u; d.isAudioDevice = true;
    CHECK(g_s.BeginConnection(d, true));
    u8 e[13]; memset(e, 0, sizeof(e)); e[0] = 3; e[1] = 11; e[3] = kH; memcpy(e + 5, d.bdAddr, 6); e[11] = 1;
    g_s.OnHciEvent(e, 13);
    Step();
    return g_s.GetState();
}

int main() {
    Clear(); Add(1, 0);                                  // lo de siempre: un canal SBC
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 1 && g.asked == 1 && g.auth == 0);
    Clear(); Add(1, 2); Add(2, 0);                       // AAC primero: antes daba Error
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 2 && g.asked == 2 && g.confs == 1);
    Clear(); Add(1, 0, 1); Add(2, 0);                    // el primero esta ocupado
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 2 && g.asked == 1);
    Clear(); Add(3, 0, 1);                               // solo hay uno y dice estar ocupado
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 3);
    Clear(); Add(1, 0); Add(2, 0); g.sep[0].rejectCaps = 1;
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 2);
    Clear(); Add(1, 0); Add(2, 0); g.sep[0].rejectConf = 1;
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 2 && g.confs == 2);
    Clear(); Add(1, 0); Add(2, 0); g.sep[0].video = 1;   // video y emisores no cuentan
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 2 && g.asked == 1);
    // Sin ninguno que sirva: error, sin dar vueltas.
    Clear(); Add(1, 2); Add(2, 2);
    CHECK(Connect() == BT_CONN_FAILED && g.asked == 2 && g.confs == 0);
    Clear(); Add(1, 0); g.sep[0].source = 1;
    CHECK(Connect() == BT_CONN_FAILED && g.asked == 0);
    Clear(); Add(1, 0); g.sep[0].rejectConf = 1;
    CHECK(Connect() == BT_CONN_FAILED && g.confs == 1);
    Clear(); for (u8 i = 1; i <= 10; ++i) Add(i, 2);     // mas de los que se guardan
    CHECK(Connect() == BT_CONN_FAILED && g.asked == 8);
    // Rechaza el canal hasta emparejar, con cualquier motivo.
    static const u16 kWhy[3] = { 3, 2, 4 };
    for (int i = 0; i < 3; ++i) {
        Clear(); Add(1, 0); g.refuse = kWhy[i];
        CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.auth == 1 && g.connReqs == 2);
    }
    Clear(); Add(1, 0); g.refuse = 2; g.refuseAlways = true;
    CHECK(Connect() == BT_CONN_FAILED && g.auth == 1 && g.connReqs == 2);
    // Abre su propio canal y rechaza el nuestro.
    Clear(); Add(1, 2); Add(2, 0); g.ownChannel = true;
    CHECK(Connect() == BT_CONN_A2DP_STREAMING && g.confSeid == 2 && g.auth == 0);
    return Finish("test_bt_a2dp_sink");
}
