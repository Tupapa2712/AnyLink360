// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Driver y punto de acceso simulados para probar wifi_core (WPA2, WPA3 y PMF).
#include "wifi_sim_ap.h"
#include "../../src/wifi/wifi_core.h"
#include <string>
#include <vector>

typedef std::vector<u8> Frame;

static const u8 kAp[6]  = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const u8 kSta[6] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };
static const u8 kPc[6]  = { 0x02, 0x01, 0x02, 0x03, 0x04, 0x05 };
static const u8 kAll[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
static const char kPass[] = "clave de prueba";
static u8 g_pmk[32];
static u8 g_rsne[22];

static void Add(Frame& f, const void* p, u32 n) { const u8* b = (const u8*)p; f.insert(f.end(), b, b + n); }
static void Add8(Frame& f, u32 v) { f.push_back((u8)v); }
static void Ie(Frame& f, u8 id, const void* p, u32 n) { Add8(f, id); Add8(f, n); Add(f, p, n); }
static void Mac(Frame& f, u8 fc, u8 fc1, const u8* a1, const u8* a2, const u8* a3, u16 seq) {
    Add8(f, fc); Add8(f, fc1); Add8(f, 0); Add8(f, 0);
    Add(f, a1, 6); Add(f, a2, 6); Add(f, a3, 6);
    Add8(f, (seq << 4) & 0xFF); Add8(f, seq >> 4);
}

static WifiRxInfo Rx(u8 band, u8 ch, s8 rssi = -50) {
    WifiRxInfo r;
    memset(&r, 0, sizeof(r));
    r.band = band; r.channel = ch; r.rssi = rssi;
    return r;
}

// Beacon construido a mano (no es una captura).
static Frame Beacon(const u8* bssid, const char* ssid, u8 band, u8 ch, const u8* rsne, u32 rsneLen, bool wmm = true) {
    static const u8 r2[8] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x18, 0x30, 0x48 };
    static const u8 r5[8] = { 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
    static const u8 w[24] = { 0x00, 0x50, 0xF2, 0x02, 0x01, 0x01 };
    Frame f;
    Mac(f, 0x80, 0, kAll, bssid, bssid, 1);
    f.resize(32, 0);
    Add8(f, 100); Add8(f, 0);
    Add8(f, rsne ? 0x11 : 0x01); Add8(f, 0);
    Ie(f, 0, ssid, (u32)strlen(ssid));
    Ie(f, 1, band ? r5 : r2, 8);
    if (!band) Ie(f, 3, &ch, 1);
    if (rsne) Add(f, rsne, rsneLen);
    if (wmm) Ie(f, 221, w, 24);
    return f;
}

struct Fake {
    std::vector<Frame> mgmt, data, eth, up;
    std::vector<u32> dataFlags, ethFlags;
    std::vector<WifiChanDef> chans;
    std::vector<WifiKey> keys;
    std::vector<std::string> log;
    std::vector<u8> reasons;
    WifiAssocInfo assoc;
    int assocSet, assocCleared, cleared, scans, scanAborts, connects, disconnects, pmkSet;
    u8 bssid[6];
    WifiConnectRequest req;
    Frame reqRsn;
    bool failChannel, failTx, failKey;
};
static Fake* g_f;
static bool oKey(void*, const WifiKey* k) { if (g_f->failKey) return false; g_f->keys.push_back(*k); return true; }
static void oClear(void*) { ++g_f->cleared; }
static bool oChan(void*, const WifiChanDef* c) { if (g_f->failChannel) return false; g_f->chans.push_back(*c); return true; }
static bool oBssid(void*, const u8 b[6]) { memcpy(g_f->bssid, b, 6); return true; }
static bool oAssoc(void*, const WifiAssocInfo* i) { if (i) { g_f->assoc = *i; ++g_f->assocSet; } else ++g_f->assocCleared; return true; }
static bool oMgmt(void*, const u8* f, u32 n) { g_f->mgmt.push_back(Frame(f, f + n)); return true; }
static bool oData(void*, const u8* f, u32 n, u32 fl) {
    if (g_f->failTx) return false;
    g_f->data.push_back(Frame(f, f + n)); g_f->dataFlags.push_back(fl); return true;
}
static bool oScan(void*, const WifiScanRequest* r) { ++g_f->scans; g_f->chans.assign(r->channels, r->channels + r->channelCount); return true; }
static void oAbort(void*) { ++g_f->scanAborts; }
static bool oConnect(void*, const WifiConnectRequest* r) {
    ++g_f->connects; g_f->req = *r; g_f->reqRsn.assign(r->rsnIe, r->rsnIe + r->rsnIeLen); return true;
}
static void oDisc(void*, u16) { ++g_f->disconnects; }
static bool oPmk(void*, const u8*) { ++g_f->pmkSet; return true; }
static bool oEth(void*, const u8* e, u32 n, u32 fl) { g_f->eth.push_back(Frame(e, e + n)); g_f->ethFlags.push_back(fl); return true; }
static bool hRandom(void*, u8* o, u32 n) { static u8 v = 7; ++v; memset(o, v, n); return true; }
static void hState(void*, u8, u8 r) { g_f->reasons.push_back(r); }
static void hEth(void*, const u8* e, u32 n) { g_f->up.push_back(Frame(e, e + n)); }
static void hLog(void*, const char* s) { g_f->log.push_back(s); }

struct Rig {
    WifiCore c;
    Fake f;
    WifiHalOps ops;
    WifiDriver drv;
    WifiCoreHost host;
    WifiRegDomain reg;
    SimAp ap;
    u32 now;
    u16 seq;
    u64 apPn;

    Rig(u8 style, u32 caps, const char* cc = "US") : now(0xFFFFF000u), seq(100), apPn(0) {
        f.assocSet = f.assocCleared = f.cleared = f.scans = f.scanAborts = f.connects = f.disconnects = f.pmkSet = 0;
        f.failChannel = f.failTx = f.failKey = false;
        memset(f.bssid, 0, 6);
        g_f = &f;
        memset(&ops, 0, sizeof(ops));
        ops.set_key = oKey; ops.clear_keys = oClear;
        if (style == WIFI_HAL_SOFTMAC) {
            ops.set_channel = oChan; ops.set_bssid = oBssid; ops.set_assoc = oAssoc;
            ops.tx_mgmt = oMgmt; ops.tx_data = oData;
        } else {
            ops.scan = oScan; ops.scan_abort = oAbort; ops.connect = oConnect;
            ops.disconnect = oDisc; ops.set_pmk = oPmk; ops.tx_eth = oEth;
        }
        memset(&drv, 0, sizeof(drv));
        drv.ops = &ops;
        drv.info.name = "simulado";
        drv.info.style = style;
        drv.info.caps = caps;
        memcpy(drv.info.mac, kSta, 6);
        host.ctx = NULL; host.random = hRandom; host.state = hState; host.rx_eth = hEth; host.log = hLog;
        WifiReg_Resolve(&reg, cc, 0);
        ck(WifiCore_Init(&c, &drv, &host, &reg, now), "init");
        ap.Init(kAp, kSta, g_pmk, g_rsne, 22);
    }
    void Send(Frame x, u8 band = 0, u8 ch = 6, u32 flags = 0, u64 pn = 0) {
        WifiRxInfo r = Rx(band, ch);
        r.flags = flags; r.pn = pn;
        static Guarded g;
        WifiCore_OnRxFrame(&c, g.Put(&x[0], (u32)x.size()), (u32)x.size(), &r, now);
    }
    void Tick(u32 ms) { while (ms >= 10) { now += 10; ms -= 10; WifiCore_Tick(&c, now); } }
    WifiResult Connect(const char* ssid = "casa", const char* pass = kPass) {
        WifiConnectParams p;
        memset(&p, 0, sizeof(p));
        p.ssid = (const u8*)ssid; p.ssidLen = (u8)strlen(ssid);
        p.pass = pass; p.passLen = pass ? (u32)strlen(pass) : 0;
        return WifiCore_Connect(&c, &p, now);
    }
    Frame Mgmt(u8 fc, const u8* body, u32 n) {
        Frame x;
        Mac(x, fc, 0, kSta, kAp, kAp, ++seq);
        Add(x, body, n);
        return x;
    }
    void AuthOk() { const u8 b[6] = { 0, 0, 2, 0, 0, 0 }; Send(Mgmt(0xB0, b, 6)); }
    void AssocOk(u16 status = 0) {
        const u8 b[6] = { 0x11, 0, (u8)status, 0, 0x05, 0xC0 };
        static const u8 w[24] = { 0x00, 0x50, 0xF2, 0x02, 0x01, 0x01 };
        Frame x = Mgmt(0x10, b, 6);
        const u8 rates[2] = { 0x82, 0x84 };
        Ie(x, 1, rates, 2);
        Ie(x, 221, w, 24);
        Send(x);
    }
    // Datos del AP, con LLC/SNAP. key: cifrar con CCMP por software.
    Frame Data(const u8* da, const u8* sa, u16 type, const u8* p, u32 n, const u8* key, u8 keyId = 0) {
        Frame x;
        Mac(x, 0x88, (u8)(0x02 | (key ? 0x40 : 0)), da, kAp, sa, ++seq);
        Add8(x, 0); Add8(x, 0);
        if (key) x.resize(34, 0);
        const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, (u8)(type >> 8), (u8)type };
        Add(x, llc, 8);
        Add(x, p, n);
        if (key) {
            WifiAes a;
            Wifi_AesSetKey(&a, key, 16);
            x.resize(x.size() + 8);
            Wifi_CcmpEncrypt(&a, &x[0], 26, 8 + n, ++apPn, keyId);
        }
        return x;
    }
    void Eapol(const u8* e, u32 n, const u8* key = NULL) { Send(Data(kSta, kAp, 0x888E, e, n, key)); }
    // Ultimo EAPOL que envio la estacion en una trama de datos sin cifrar.
    const u8* LastEapol(u32* n) { Frame& x = f.data.back(); *n = (u32)x.size() - 34; return &x[34]; }
    bool Handshake() {
        u8 m[512];
        u32 n;
        Eapol(m, ap.M1(m));
        if (f.data.empty()) return false;
        const u8* e = LastEapol(&n);
        if (!ap.TakeM2(e, n, g_rsne, 22)) return false;
        Eapol(m, ap.M3(m));
        e = LastEapol(&n);
        return ap.TakeReply(e, n, 0x030A) && c.state == WIFI_ST_CONNECTED;
    }
    bool Join(bool secure = true) {
        Send(Beacon(kAp, "casa", 0, 6, secure ? g_rsne : NULL, 22));
        if (Connect("casa", secure ? kPass : NULL) != WIFI_OK) return false;
        for (int i = 0; i < 40 && c.state == WIFI_ST_KEY; ++i) Tick(10);
        AuthOk();
        AssocOk();
        return secure ? Handshake() : c.state == WIFI_ST_CONNECTED;
    }
};
static const u32 SOFT = WIFI_CAP_2G | WIFI_CAP_5G;
