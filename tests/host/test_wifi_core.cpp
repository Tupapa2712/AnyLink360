// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W3: tramas, tabla, paises y maquina de estados (wifi_frame, wifi_regdom,
// wifi_core) con un driver simulado. Tramas reales: wifi_vectors.h.
#include "wifi_sim_rig.h"
#include "wifi_vectors.h"
#include "../../src/config_store.h"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

// --- Tramas ------------------------------------------------------------------

static void TestFrames() {
    const Bytes b(kIndBeacon), pr(kIndProbeResp), sim(kSimBeacon);
    WifiRxInfo rx = Rx(0, 2);
    WifiBss s;
    ck(Wifi_ParseBeacon(b.d, b.n, &rx, &s), "beacon real");
    ck(s.ssidLen == 7 && memcmp(s.ssid, "Coherer", 7) == 0 && s.channel == 1, "beacon real: nombre y canal (oido desde el 2)");
    ck(s.rsn.present && s.rsn.valid && s.rsn.akmPsk && s.rsn.pairwiseCcmp && s.rsn.group == 0x000FAC02 && s.wpa1, "beacon real: RSN y WPA");
    ck(s.beaconInterval == 100 && s.dtimPeriod == 1 && !s.ht && s.widthMhz == 20 && s.rateCount == 12, "beacon real: resto");
    ck(Wifi_ParseBeacon(pr.d, pr.n, &rx, &s) && s.ssidLen == 7 && s.dtimPeriod == 0, "probe response real");
    ck(Wifi_ParseBeacon(sim.d, sim.n, &rx, &s) && s.ssidLen == 13 && memcmp(s.ssid, "Wireshark-pmf", 13) == 0, "beacon de hwsim");
    ck(s.rsn.mfpRequired && !s.rsn.akmPsk && Wifi_Security(&s) == WIFI_SEC_UNSUP_AKM, "beacon de hwsim: PMF y PSK-SHA256");

    // Construido: 5 GHz con HT, VHT y HE a 80 MHz.
    Frame f = Beacon(kAp, "casa5", 1, 36, g_rsne, 22);
    u8 ht[26] = { 0 }, hto[22] = { 36, 0x05 }, vht[12] = { 0 };
    const u8 vhto[5] = { 1, 42, 0, 0, 0 }, he[22] = { 35 };
    Ie(f, 45, ht, 26); Ie(f, 61, hto, 22); Ie(f, 191, vht, 12); Ie(f, 192, vhto, 5); Ie(f, 255, he, 22);
    rx = Rx(1, 40);
    ck(Wifi_ParseBeacon(&f[0], (u32)f.size(), &rx, &s) && s.ht && s.vht && s.he && s.widthMhz == 80 && s.channel == 36 &&
       Wifi_Security(&s) == WIFI_SEC_WPA2_PSK, "construido: HT/VHT/HE 80 MHz");

    // Truncado en cada byte y mutaciones, contra una pagina prohibida.
    static Guarded g;
    int odd = 0;
    const Bytes* src[3] = { &b, &pr, &sim };
    for (int k = 0; k < 3; ++k) {
        for (u32 n = 0; n <= src[k]->n; ++n) {
            rx = Rx(0, 1);
            if (Wifi_ParseBeacon(g.Put(src[k]->d, n), n, &rx, &s) && (s.ssidLen > 32 || s.rateCount > 16)) ++odd;
        }
    }
    Rng r(0x802u);
    for (int i = 0; i < 30000; ++i) {
        u8 x[1024];
        const Bytes& q = *src[r.Next() % 3];
        memcpy(x, q.d, q.n);
        for (int k = 1 + (int)(r.Next() % 8); k > 0; --k) x[(r.Next() & 1) ? r.Next() % q.n : 36 + r.Next() % (q.n - 36)] = (u8)r.Next();
        const u32 n = (r.Next() & 1) ? q.n : r.Next() % (q.n + 1);
        rx = Rx(r.Next() & 1, (u8)r.Next());
        if (Wifi_ParseBeacon(g.Put(x, n), n, &rx, &s)) {
            if (s.ssidLen > 32 || s.rateCount > 16 || !WifiReg_IsValidChannel(s.band, s.channel)) ++odd;
            if (s.rsnIeLen && s.rsnIe[1] + 2 != s.rsnIeLen) ++odd;
            Wifi_Security(&s);
        }
    }
    ck(odd == 0, "beacons truncados y mutados");
    f = Beacon(kAp, "123456789012345678901234567890123", 0, 6, NULL, 0);
    rx = Rx(0, 6);
    ck(!Wifi_ParseBeacon(&f[0], (u32)f.size(), &rx, &s), "SSID de 33 bytes");

    struct { const char* ie; bool valid; } rsn[] = {
        { "0100000fac040100000fac040100000fac020000", true }, { "0100", true }, { "01", false }, { "0000", false },
        { "0100000fac", false }, { "0100000fac04ffff000fac04", false }, { "0100000fac040100000fac040100000fac0200", false },
        { "0100000fac040100000fac040100000fac0200000100", false }, { "0100000fac040100000fac040100000fac028000000000", false },
        { "0100000fac040100000fac040100000fac0280000000000fac06", true },
    };
    for (u32 i = 0; i < sizeof(rsn) / sizeof(rsn[0]); ++i) {
        const Bytes e(rsn[i].ie);
        WifiRsnInfo info;
        Wifi_ParseRsn(g.Put(e.d, e.n), e.n, &info);
        ck(info.valid == rsn[i].valid, rsn[i].ie);
    }

    // Tipo de seguridad.
    memset(&s, 0, sizeof(s));
    ck(Wifi_Security(&s) == WIFI_SEC_OPEN, "abierta");
    s.capability = 0x10;
    ck(Wifi_Security(&s) == WIFI_SEC_UNSUP_WEP, "WEP");
    s.wpa1 = true;
    ck(Wifi_Security(&s) == WIFI_SEC_UNSUP_WPA1, "WPA1");
    const Bytes sae("0100000fac040100000fac040100000fac08c000"), mix("0100000fac040100000fac040200000fac02000fac088000");
    Wifi_ParseRsn(sae.d, sae.n, &s.rsn); s.rsnIeLen = 22;
    ck(Wifi_Security(&s) == WIFI_SEC_UNSUP_WPA3_ONLY, "solo WPA3");
    Wifi_ParseRsn(mix.d, mix.n, &s.rsn);
    ck(Wifi_Security(&s) == WIFI_SEC_WPA2_PSK, "WPA2/WPA3 mixta: por WPA2");
    s.rsn.mfpRequired = true;
    ck(Wifi_Security(&s) == WIFI_SEC_UNSUP_PMF_REQUIRED, "PMF obligatorio");
}

static void TestTable() {
    static WifiBssTable t;
    memset(&t, 0, sizeof(t));
    WifiBss b;
    memset(&b, 0, sizeof(b));
    b.ssidLen = 4; memcpy(b.ssid, "casa", 4);
    WifiTable_Update(&t, &b, NULL, 1);
    b.ssidLen = 0;
    WifiTable_Update(&t, &b, NULL, 2);
    ck(t.count == 1 && t.e[0].ssidLen == 4 && t.e[0].lastSeenMs == 2, "el beacon oculto conserva el nombre");
    const u8 keep[6] = { 0 };
    // Bloque con muchos vecinos: la de casa se oye pronto y despues llegan 150 debiles.
    const u8 home[6] = { 0, 0, 0, 0, 0, 1 }, late[6] = { 0, 0, 0, 0, 0, 151 }, loud[6] = { 0, 0, 0, 0, 0, 200 };
    for (int i = 1; i <= 151; ++i) {
        b.bssid[5] = (u8)i;
        b.rssi = (s8)(i == 1 ? -56 : -88);
        WifiTable_Update(&t, &b, keep, 2 + 20 * i);
    }
    ck(t.count == WIFI_MAX_BSS && WifiTable_Find(&t, keep) && WifiTable_Find(&t, home) && !WifiTable_Find(&t, late),
       "llena: la fuerte se queda aunque sea la mas antigua");
    b.bssid[5] = 200; b.rssi = -60;
    WifiTable_Update(&t, &b, keep, 3100);
    ck(t.count == WIFI_MAX_BSS && WifiTable_Find(&t, loud) && WifiTable_Find(&t, home), "llena: una fuerte entra por una debil");
    b.bssid[5] = 151; b.rssi = -90;
    WifiTable_Update(&t, &b, keep, 3100 + WIFI_BSS_FRESH_MS);
    ck(WifiTable_Find(&t, late) && WifiTable_Find(&t, keep), "las de una busqueda anterior dejan sitio");
    WifiTable_Expire(&t, 3100 + WIFI_BSS_FRESH_MS, 1);
    ck(t.count == 1, "caducan");
}

static void TestRegdom() {
    WifiRegDomain r;
    WifiChanDef c;
    WifiReg_Resolve(&r, "", 103);
    ck(strcmp(r.cc, "US") == 0 && r.source == WIFI_COUNTRY_CONSOLE, "region de la consola 103: US");
    WifiReg_Resolve(&r, "ES", 103);
    ck(strcmp(r.cc, "ES") == 0 && r.source == WIFI_COUNTRY_CONFIG, "wifi_country manda");
    WifiReg_Resolve(&r, "ZZ", 103);
    ck(strcmp(r.cc, "00") == 0 && r.source == WIFI_COUNTRY_WORLD, "pais desconocido: mundial, no el de la consola");
    int noEntry = 0;
    for (u32 v = 0; v < 300; ++v) { WifiReg_Resolve(&r, NULL, v); if (!r.entry || strlen(r.cc) != 2) ++noEntry; }
    ck(noEntry == 0, "cualquier region de consola da un dominio");
    WifiReg_Resolve(&r, "US", 0);
    ck(!WifiReg_Channel(&r, 0, 12, &c) && !WifiReg_Channel(&r, 0, 14, &c) && !WifiReg_Channel(&r, 1, 38, &c), "US: canales prohibidos");
    ck(WifiReg_Channel(&r, 1, 52, &c) && c.passive && WifiReg_Channel(&r, 1, 100, &c) && c.passive, "US: DFS solo escucha");
    ck(WifiReg_Channel(&r, 1, 36, &c) && !c.passive, "US: 36 activo");
    WifiReg_ApplyWidth(&r, &c, 80);
    ck(c.widthMhz == 80 && c.center == 42, "US: 36 a 80 MHz, centro 42");
    WifiReg_Channel(&r, 1, 161, &c);
    WifiReg_ApplyWidth(&r, &c, 40);
    ck(c.widthMhz == 40 && c.center == 159, "161 a 40 MHz, centro 159");
    WifiReg_Channel(&r, 1, 165, &c);
    WifiReg_ApplyWidth(&r, &c, 80);
    ck(c.widthMhz == 20 && c.center == 165, "165 solo a 20 MHz");
    WifiReg_Channel(&r, 0, 6, &c);
    WifiReg_ApplyWidth(&r, &c, 40);
    ck(c.widthMhz == 20, "2.4 GHz solo a 20 MHz");
    WifiReg_Resolve(&r, "ES", 0);
    ck(WifiReg_Channel(&r, 0, 13, &c) && !c.passive, "ES: canal 13");
    WifiReg_Resolve(&r, "", 0);
    WifiChanDef l[WIFI_MAX_CHANNELS];
    const int n = WifiReg_ScanList(&r, SOFT, l, WIFI_MAX_CHANNELS);
    int active5 = 0;
    for (int i = 0; i < n; ++i) if (l[i].band == 1 && !l[i].passive) ++active5;
    ck(n > 13 && l[0].primary == 1 && l[1].primary == 6 && l[2].primary == 11 && active5 == 0, "mundial: 5 GHz solo escucha");
}

static void TestLlc() {
    static Guarded g;
    u8 out[2400], back[2400], eth[1514];
    for (int i = 0; i < 1514; ++i) eth[i] = (u8)i;
    static const u16 types[] = { 0x0800, 0x86DD, 0x0806, 0x80F3, 0x8137, 0x0600 };
    for (int k = 0; k < 6; ++k) {
        WbPutBe16(eth + 12, types[k]);
        const u32 n = Wifi_EthernetToMsdu(g.Put(eth, 1514), 1514, out, sizeof(out));
        ck(n == 1508 && out[5] == (types[k] == 0x80F3 || types[k] == 0x8137 ? 0xF8 : 0), "Ethernet a LLC/SNAP");
        ck(Wifi_MsduToEthernet(eth, eth + 6, g.Put(out, n), n, back, sizeof(back)) == 1514 && memcmp(back, eth, 1514) == 0, "y vuelta");
    }
    WbPutBe16(eth + 12, 100);
    eth[14] = eth[15] = 0x42; eth[16] = 3;
    ck(Wifi_EthernetToMsdu(eth, 114, out, sizeof(out)) == 100, "802.3: sin SNAP");
    ck(Wifi_MsduToEthernet(eth, eth + 6, out, 100, back, sizeof(back)) == 114 && memcmp(back, eth, 114) == 0, "802.3 y vuelta");
    ck(Wifi_EthernetToMsdu(eth, 113, out, sizeof(out)) == 0, "802.3 con longitud falsa");
    ck(Wifi_EthernetToMsdu(eth, 13, out, sizeof(out)) == 0 && Wifi_MsduToEthernet(eth, eth, out, 2, back, sizeof(back)) == 0, "cortas");
    WbPutBe16(eth + 12, 0x0800);
    ck(Wifi_EthernetToMsdu(eth, 1514, out, 1507) == 0 && Wifi_EthernetToMsdu(eth, 1514, out, 1508) == 1508, "no cabe");

    // A-MSDU: dos subtramas con relleno, y longitudes falsas.
    u8 am[64];
    memset(am, 0, sizeof(am));
    WbPutBe16(am + 12, 9);
    WbPutBe16(am + 24 + 12, 10);
    u32 pos = 0, n, count = 0;
    const u8 *da, *sa, *m;
    while (Wifi_NextAmsdu(am, 48, &pos, &da, &sa, &m, &n)) ++count;
    ck(count == 2 && m == am + 38 && n == 10, "A-MSDU: dos subtramas");
    int bad = 0;
    Rng r(77);
    for (int i = 0; i < 20000; ++i) {
        u8 x[64];
        const u32 len = r.Next() % 65;
        for (u32 k = 0; k < len; ++k) x[k] = (u8)(r.Next() % 20);
        const u8* p = g.Put(x, len);
        pos = 0;
        for (int k = 0; k < 10 && Wifi_NextAmsdu(p, len, &pos, &da, &sa, &m, &n); ++k) if (m + n > p + len) ++bad;
        Wifi_MsduToEthernet(x, x, p, len, back, sizeof(back));
        Wifi_EthernetToMsdu(p, len, out, sizeof(out));
        if (len >= 2) Wifi_DataHeaderLen(p, len);
    }
    ck(bad == 0, "A-MSDU al azar: nada fuera");
}

// --- Maquina de estados ------------------------------------------------------

static void TestHal() {
    Rig a(WIFI_HAL_SOFTMAC, SOFT);
    WifiDriver d = a.drv;
    ck(WifiHal_Validate(&d), "driver valido");
    d.info.caps |= WIFI_CAP_FW_4WAY;
    ck(!WifiHal_Validate(&d), "softMAC no hace el saludo en firmware");
    d = a.drv; d.info.mac[0] |= 1;
    ck(!WifiHal_Validate(&d), "MAC de grupo");
    d = a.drv; d.info.style = WIFI_HAL_FULLMAC;
    ck(!WifiHal_Validate(&d), "fullMAC sin sus operaciones");
    d = a.drv; d.info.caps = 0;
    ck(!WifiHal_Validate(&d), "sin bandas");
    d = a.drv; d.info.caps |= WIFI_CAP_HW_SCAN;
    ck(!WifiHal_Validate(&d), "busqueda por firmware sin sus operaciones");
    ck(!WifiCore_Init(&a.c, &d, &a.host, &a.reg, 0) && a.c.state == WIFI_ST_OFF, "init con driver malo");
}

static void TestScan() {
    Rig a(WIFI_HAL_SOFTMAC, SOFT);
    ck(WifiCore_StartScan(&a.c, (const u8*)"oculta", 6, a.now) == WIFI_OK && a.c.state == WIFI_ST_SCANNING, "empieza");
    ck(WifiCore_StartScan(&a.c, NULL, 0, a.now) == WIFI_ERR_STATE && a.Connect() == WIFI_ERR_STATE, "ocupado");
    ck(a.f.mgmt.size() == 2 && a.f.mgmt[0][0] == 0x40 && a.f.mgmt[0][25] == 0 && a.f.mgmt[1][25] == 6, "activo: probe general y dirigido");
    int wrong = 0, probesOnPassive = 0;
    bool answered = false;
    const u32 t0 = a.now;
    while (a.c.state == WIFI_ST_SCANNING && a.now - t0 < 20000) {
        const WifiChanDef ch = a.f.chans.back();
        const size_t before = a.f.mgmt.size(), chans = a.f.chans.size();
        a.Tick(10);
        if (a.f.chans.size() == chans && a.f.mgmt.size() != before) ++wrong;
        if (a.f.chans.size() > chans && a.f.chans.back().passive && a.f.mgmt.size() != before) ++probesOnPassive;
        if (!answered && ch.primary == 52 && a.f.chans.back().primary == 52) {
            const size_t m = a.f.mgmt.size();
            a.Send(Beacon(kAp, "", 1, 52, g_rsne, 22), 1, 52);
            ck(a.f.mgmt.size() == m + 2, "DFS: pregunta solo tras oir un beacon");
            answered = true;
        }
    }
    ck(answered && wrong == 0 && probesOnPassive == 0, "DFS: ninguna transmision antes de oir");
    ck(a.c.state == WIFI_ST_IDLE && (int)a.f.chans.size() == a.c.channelCount, "todos los canales");
    ck(a.now - t0 < 4000, "en menos de 4 s");
    ck(a.c.table.count == 1, "red en la tabla");
    WifiCore_StartScan(&a.c, NULL, 0, a.now);
    WifiCore_Disconnect(&a.c, a.now);
    ck(a.c.state == WIFI_ST_IDLE, "cancelada");
}

// softMAC cuyo firmware recorre los canales (MT7921).
static void TestHwScan() {
    Rig a(WIFI_HAL_SOFTMAC, SOFT);
    a.ops.scan = oScan;
    a.ops.scan_abort = oAbort;
    a.drv.info.caps |= WIFI_CAP_HW_SCAN;
    ck(WifiCore_Init(&a.c, &a.drv, &a.host, &a.reg, a.now), "init con busqueda por firmware");
    ck(WifiCore_StartScan(&a.c, (const u8*)"oculta", 6, a.now) == WIFI_OK && a.f.scans == 1 && (int)a.f.chans.size() == a.c.channelCount,
       "pide todos los canales de una vez");
    a.Send(Beacon(kAp, "", 1, 52, g_rsne, 22), 1, 52);
    a.Tick(500);
    ck(a.f.mgmt.empty() && (int)a.f.chans.size() == a.c.channelCount && a.c.state == WIFI_ST_SCANNING, "ni cambia de canal ni pregunta por su cuenta");
    WifiCore_OnFwScanDone(&a.c, a.now);
    ck(a.c.state == WIFI_ST_IDLE && a.c.table.count == 1, "acaba cuando lo dice el firmware");
    WifiCore_StartScan(&a.c, NULL, 0, a.now);
    WifiCore_Disconnect(&a.c, a.now);
    ck(a.c.state == WIFI_ST_IDLE && a.f.scanAborts == 1, "cancelada en el firmware");
    WifiCore_StartScan(&a.c, NULL, 0, a.now);
    a.Tick(60000);
    ck(a.c.state != WIFI_ST_SCANNING, "un firmware que no termina no la deja abierta");
    a.f.data.clear();
    ck(a.Join() && a.f.chans.back().primary == 6, "y se conecta como cualquier softMAC");
    // Al parar la busqueda, un softMAC normal no llama a operaciones que no tiene.
    Rig b(WIFI_HAL_SOFTMAC, SOFT);
    WifiCore_StartScan(&b.c, NULL, 0, b.now);
    WifiCore_OnFwScanDone(&b.c, b.now);
    ck(b.c.state == WIFI_ST_SCANNING, "fin de busqueda ajeno: se ignora");
}

// Un chip que reparte las partes de un A-MSDU en tramas con el mismo PN.
static void TestSameMpdu() {
    Rig a(WIFI_HAL_SOFTMAC, SOFT | WIFI_CAP_HW_CCMP);
    ck(a.Join(), "conectado");
    u8 p[14 + 8 + 20] = { 0 };
    memcpy(p, kSta, 6); memcpy(p + 6, kPc, 6); p[13] = 28;
    static const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, 8, 0 };
    memcpy(p + 14, llc, 8);
    const u32 HW = WIFI_RX_DECRYPTED, MORE = WIFI_RX_DECRYPTED | WIFI_RX_SAME_MPDU;
    Frame x;
    Mac(x, 0x88, 0x42, kSta, kAp, kPc, 900);
    Add8(x, 0x80); Add8(x, 0);
    const u8 iv[8] = { 1, 1, 0, 0x20, 0, 0, 0, 0 };
    Add(x, iv, 8);
    Add(x, p, sizeof(p));
    a.f.up.clear();
    a.Send(x, 0, 6, HW);
    a.Send(x, 0, 6, MORE);
    a.Send(x, 0, 6, MORE);
    ck(a.f.up.size() == 3 && a.f.up[2].size() == 34, "tres partes con el mismo PN");
    a.Send(x, 0, 6, HW);
    a.Send(x, 0, 6, MORE);
    ck(a.f.up.size() == 3, "repetida entera: ni la primera parte ni las demas");
    Frame y = x;
    y[26] = 2;
    a.Send(y, 0, 6, HW);
    y[26] = 1;
    a.Send(y, 0, 6, MORE);
    ck(a.f.up.size() == 4, "otra parte con un PN anterior: fuera");
    y[26] = 2;
    y[1] &= (u8)~0x40;
    a.Send(y, 0, 6, WIFI_RX_SAME_MPDU);
    ck(a.f.up.size() == 4, "en claro tras una cifrada: fuera");
    y[1] |= 0x40;
    a.Send(y, 0, 6, MORE);
    ck(a.f.up.size() == 4, "y corta la serie");
}

// --- Block Ack ---------------------------------------------------------------

static WifiRxBa g_ba[WIFI_BA_SESSIONS];

struct BaRig : Rig {
    u64 pn;
    explicit BaRig(u32 caps = SOFT | WIFI_CAP_HW_CCMP) : Rig(WIFI_HAL_SOFTMAC, caps), pn(0) {
        memset(g_ba, 0xCD, sizeof(g_ba));
        for (int i = 0; i < WIFI_BA_SESSIONS; ++i) { g_ba[i].on = false; }
        c.drv.rxBa = g_ba;
        ck(Join(), "conectado");
        c.ht = true;
        f.up.clear();
        f.mgmt.clear();
    }
    Frame Make(u32 sn, u32 id, u32 tid = 0, u32 size = 60) {
        Frame x;
        Mac(x, 0x88, 0x42, kSta, kAp, kPc, (u16)(sn & 0xFFF));
        Add8(x, tid); Add8(x, 0);
        ++pn;
        const u8 iv[8] = { (u8)pn, (u8)(pn >> 8), 0, 0x20, (u8)(pn >> 16), (u8)(pn >> 24), 0, 0 };
        Add(x, iv, 8);
        const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, 8, 0 };
        Add(x, llc, 8);
        Add(x, &id, 4);
        x.resize(x.size() + size, 0x5A);
        return x;
    }
    void Hw(const Frame& x) { Send(x, 0, 6, WIFI_RX_DECRYPTED); }
    void Addba(u32 ssn, u32 tid = 0, u32 params = 0x1003, u8 token = 9) {
        params |= tid << 2;
        const u8 b[9] = { 3, 0, token, (u8)params, (u8)(params >> 8), 0x34, 0x12, (u8)(ssn << 4), (u8)(ssn >> 4) };
        Send(Mgmt(0xD0, b, 9));
    }
    void Bar(u32 ssn, u32 tid = 0) {
        const u32 ctl = 0x0004 | tid << 12;
        Frame x;
        Add8(x, 0x84); Add8(x, 0); Add8(x, 0); Add8(x, 0);
        Add(x, kSta, 6); Add(x, kAp, 6);
        Add8(x, ctl); Add8(x, ctl >> 8); Add8(x, ssn << 4); Add8(x, ssn >> 4);
        Send(x);
    }
    u32 Id(size_t i) { u32 v; memcpy(&v, &f.up[i][14], 4); return v; }
    bool Are(const char* ids) {     // cada letra, un identificador
        if (f.up.size() != strlen(ids)) return false;
        for (size_t i = 0; i < f.up.size(); ++i) if (Id(i) != (u32)ids[i]) return false;
        return true;
    }
};

static void TestBlockAck() {
    BaRig r;
    // Peticion y respuesta.
    r.Addba(4094);
    ck(r.f.mgmt.size() == 1 && r.f.mgmt[0].size() == 33, "Block Ack: contesta");
    if (r.f.mgmt.size() != 1) return;
    const u8* a = &r.f.mgmt[0][24];
    ck(r.f.mgmt[0][0] == 0xD0 && a[0] == 3 && a[1] == 1 && a[2] == 9 && WbLe16(a + 3) == 0 && WbLe16(a + 5) == (0x0002 | 32 << 6) &&
       WbLe16(a + 7) == 0x1234, "Block Ack: acepta 32 tramas, sin A-MSDU, con su testigo y su plazo");
    // Orden, con la vuelta del contador en medio.
    Frame A = r.Make(4094, 'a'), B = r.Make(4095, 'b'), C = r.Make(0, 'c'), D = r.Make(1, 'd'), E = r.Make(2, 'e');
    r.Hw(A); r.Hw(C); r.Hw(D);
    ck(r.Are("a") && r.c.stats.rxHeld == 2, "la que falta detiene a las siguientes");
    r.Hw(C);
    r.Hw(B);
    ck(r.Are("abcd"), "llega la que faltaba: salen todas en orden");
    r.Hw(B); r.Hw(D);
    ck(r.Are("abcd") && r.c.stats.rxDuplicates == 3, "repetidas: fuera");
    r.Hw(E);
    ck(r.Are("abcde") && r.c.stats.rxReplays == 0, "sigue en orden y ningun PN se da por repetido");

    // Una trama que no llega nunca: plazo, y peticion de Block Ack (BAR).
    r.f.up.clear();
    Frame lost = r.Make(3, 'x');
    r.Hw(r.Make(4, 'f'));
    r.Tick(40);
    ck(r.Are(""), "espera un poco a la perdida");
    r.Tick(20);
    ck(r.Are("f") && r.c.stats.rxGaps == 1, "vencido el plazo, sigue sin ella");
    r.Hw(lost);
    ck(r.Are("f"), "si llega tarde, fuera");
    r.Hw(r.Make(6, 'g'));
    r.Bar(6, 1);
    r.Bar(4);
    ck(r.Are("f"), "BAR de otro TID o atrasado: nada");
    r.Bar(6);
    ck(r.Are("fg"), "BAR: el AP dio por perdida la anterior");
    r.Hw(r.Make(7 + 40, 'h'));
    r.Hw(r.Make(7 + 41, 'i'));
    ck(r.Are("fg") && g_ba[0].head == 7 + 41 - 31, "un salto mayor que la ventana la mueve");
    r.Tick(60);
    ck(r.Are("fghi") && g_ba[0].held == 0, "y no se queda nada dentro");

    // Fuera de la sesion: otro TID, en claro, sin descifrar, grupo. No mueven la ventana.
    r.f.up.clear();
    const u32 head = g_ba[0].head;
    r.Hw(r.Make(700, 'j', 5));
    ck(r.Are("j") && g_ba[0].head == head, "otro TID va aparte");
    Frame bad = r.Make(head + 5, 'k');
    r.Send(bad);
    bad[1] &= (u8)~0x40;
    r.Hw(bad);
    ck(r.Are("j") && g_ba[0].head == head && g_ba[0].held == 0, "en claro o sin descifrar: no entra");
    r.Hw(r.Make(head + 1, 'k', 0, 2000));
    ck(g_ba[0].held == 0, "la que no cabe no se guarda");

    // Sesiones: dos a la vez, una tercera no; retrasada no; repetir la peticion empieza de nuevo.
    r.f.mgmt.clear();
    r.Addba(10, 5);
    r.Addba(10, 6);
    r.Addba(10, 6, 0x1001);
    ck(r.f.mgmt.size() == 3 && WbLe16(&r.f.mgmt[0][27]) == 0 && WbLe16(&r.f.mgmt[1][27]) == 37 && WbLe16(&r.f.mgmt[2][27]) == 38,
       "dos sesiones; a la tercera y a la de confirmacion retrasada, que no");
    r.f.up.clear();
    r.Hw(r.Make(head + 1, 'l'));
    r.Addba(200);
    ck(r.Are("l") && g_ba[0].head == 200, "peticion repetida: entrega lo que habia y empieza de nuevo");
    r.Hw(r.Make(198, 'm'));
    r.Hw(r.Make(200, 'n'));
    r.Hw(r.Make(199, 'o'));
    ck(r.Are("lmn"), "lo enviado antes de empezar entra; despues, no");
    r.Hw(r.Make(202, 'p'));
    const u8 mine[6] = { 3, 2, 0, 0x00, 1, 0 }, theirs[6] = { 3, 2, 0, 0x08, 1, 0 };
    r.Send(r.Mgmt(0xD0, mine, 6));
    ck(g_ba[0].on, "DELBA del que recibe: no es de esta sesion");
    r.Send(r.Mgmt(0xD0, theirs, 6));
    ck(!g_ba[0].on && r.Are("lmnp"), "DELBA: entrega lo guardado y cierra");
    r.Hw(r.Make(900, 'q'));
    ck(r.Are("lmnpq"), "sin sesion, como siempre");

    // Clave nueva con tramas guardadas: su PN no puede tapar los de la nueva.
    r.Addba(1000);
    r.f.up.clear();
    r.pn = 0x500000;
    r.Hw(r.Make(1001, 'r'));
    WifiKey k;
    memset(&k, 0, sizeof(k));
    k.type = WIFI_KEY_PAIRWISE; k.len = 16;
    ck(r.c.supp.ops.install_key(r.c.supp.ops.ctx, &k), "clave nueva");
    r.pn = 0;
    r.Hw(r.Make(1000, 's'));
    r.Hw(r.Make(1002, 't'));
    r.Tick(60);
    ck(r.Are("st") && r.c.stats.rxReplays == 0, "clave nueva: lo guardado con la vieja se tira");
    // El enlace se cierra: nada pasa a la conexion siguiente.
    r.Hw(r.Make(1005, 'u'));
    const u8 why[2] = { 3, 0 };
    r.Send(r.Mgmt(0xC0, why, 2));
    ck(r.c.state == WIFI_ST_IDLE && !g_ba[0].on && !g_ba[1].on && g_ba[0].held == 0, "al desconectar se cierran");
    WifiCore_Shutdown(&r.c);
    u8 any = 0;
    for (u32 i = 0; i < sizeof(g_ba); ++i) any |= ((const u8*)g_ba)[i];
    ck(any == 0, "apagado: sin restos de tramas");

    BaRig n;
    n.c.ht = false;
    n.Addba(1);
    n.c.ht = true;
    n.c.drv.rxBa = NULL;
    n.Addba(1);
    ck(n.f.mgmt.empty(), "sin HT, o con un driver que no lo admite, no contesta");
    n.c.drv.rxBa = g_ba;
    static const u8 cut[9] = { 3, 0, 1, 2, 0x10, 0, 0, 0, 0 };
    for (u32 i = 1; i < 9; ++i) n.Send(n.Mgmt(0xD0, cut, i));
    ck(n.f.mgmt.empty(), "peticion cortada: nada");
}

// Un AP que agrupa, con perdidas, confirmaciones perdidas, reintentos y abandonos.
static void TestBlockAckAir() {
    BaRig r;
    Rng rnd(0xBA5Eu);
    const u32 N = 20000, first = 3000;
    std::vector<Frame> air(N);
    std::vector<u8> tries(N, 0), acked(N, 0), got(N, 0);
    r.Addba(first);
    for (u32 i = 0; i < N; ++i) air[i] = r.Make(first + i, i);
    u32 ws = 0, given = 0, rounds = 0;
    while (ws < N && ++rounds < 200000) {
        for (u32 i = ws; i < N && i < ws + 32; ++i) {
            if (acked[i]) continue;
            ++tries[i];
            if (rnd.Next() % 100 < 25) continue;                // no llega
            got[i] = 1;
            r.Hw(air[i]);
            if (rnd.Next() % 100 >= 5) acked[i] = 1;            // o llega y el AP no se entera
        }
        bool gaveUp = false;
        while (ws < N && (acked[ws] || tries[ws] >= 5)) { if (!acked[ws]) { ++given; gaveUp = true; } ++ws; }
        if (gaveUp && rnd.Next() % 100 < 70) r.Bar(first + ws);
        if (rounds % 5 == 0) r.Tick(10);
    }
    r.Tick(100);
    u32 want = 0, bad = 0;
    for (u32 i = 0; i < N; ++i) want += got[i];
    for (size_t i = 1; i < r.f.up.size(); ++i) if (r.Id(i) <= r.Id(i - 1)) ++bad;
    ck(ws == N && given > 5, "aire: hubo abandonos");
    ck(bad == 0, "aire: nunca desordenadas ni repetidas");
    ck(r.f.up.size() == want, "aire: todo lo recibido se entrega");
    ck(r.c.stats.rxReplays == 0 && g_ba[0].held == 0, "aire: sin PN atrasados ni restos");
    if (r.f.up.size() != want || bad) printf("  recibidas=%u entregadas=%u mal=%u abandonos=%u huecos=%u\n", want, (u32)r.f.up.size(), bad, given, r.c.stats.rxGaps);

    // Basura: numeros, control y acciones al azar.
    for (int i = 0; i < 60000; ++i) {
        const u32 what = rnd.Next() % 100;
        if (what < 80) r.Hw(r.Make(rnd.Next() % 8 ? g_ba[0].head + rnd.Next() % 40 : rnd.Next(), i, rnd.Next() % 3 ? 0 : rnd.Next() & 15, rnd.Next() % 1900));
        else if (what < 86) r.Bar(rnd.Next(), rnd.Next() & 15);
        else if (what < 90) r.Addba(rnd.Next(), rnd.Next() & 15, rnd.Next() & 0xFFC3);
        else if (what < 92) { const u8 d[6] = { 3, 2, 0, (u8)rnd.Next(), 0, 0 }; r.Send(r.Mgmt(0xD0, d, 6)); }
        else r.Tick(10);
        u32 held = 0;
        for (int s = 0; s < WIFI_BA_SESSIONS; ++s) for (u32 k = 0; k < WIFI_BA_WINDOW; ++k) if (g_ba[s].slot[k].len) ++held;
        if (held != (u32)g_ba[0].held + g_ba[1].held || r.c.state != WIFI_ST_CONNECTED) { ++bad; break; }
        if (r.f.up.size() > 1000) r.f.up.clear();
        if (r.f.mgmt.size() > 1000) r.f.mgmt.clear();
    }
    ck(bad == 0, "basura: las cuentas cuadran");
}

static void TestConnectChecks() {
    Rig a(WIFI_HAL_SOFTMAC, SOFT);
    ck(a.Connect() == WIFI_ERR_NOT_FOUND, "sin escanear");
    a.Send(Beacon(kAp, "casa", 0, 6, g_rsne, 22));
    ck(a.Connect("casa", NULL) == WIFI_ERR_KEY_NEEDED, "falta la clave");
    ck(a.Connect("casa", "corta") == WIFI_ERR_KEY_FORMAT, "clave corta");
    a.Send(Beacon(kPc, "libre", 0, 6, NULL, 0));
    ck(a.Connect("libre", kPass) == WIFI_ERR_OPEN_NETWORK, "clave en red abierta: posible suplantacion");
    const Bytes ind(kIndBeacon);
    a.Send(Frame(ind.d, ind.d + ind.n), 0, 1);
    ck(a.Connect("Coherer", "Induction") == WIFI_ERR_SECURITY, "beacon real con grupo TKIP");
    a.Send(Beacon(kPc, "casa", 1, 36, g_rsne, 22), 1, 36);
    ck(a.Connect() == WIFI_OK && a.c.chan.primary == 36, "mismo nombre: 5 GHz");
    WifiCore_Disconnect(&a.c, a.now);
    ck(a.f.mgmt.empty(), "sin asociar no se avisa a nadie");
}

static void TestSecure(u32 caps) {
    Rig a(WIFI_HAL_SOFTMAC, SOFT | caps);
    a.Send(Beacon(kAp, "casa", 0, 6, g_rsne, 22));
    ck(a.Connect() == WIFI_OK && a.c.state == WIFI_ST_KEY, "calculando la clave");
    a.Tick(150);
    ck(a.c.state == WIFI_ST_KEY, "a trozos");
    a.Tick(200);
    ck(a.c.state == WIFI_ST_AUTH && memcmp(a.c.pmk, g_pmk, 32) == 0 && a.c.pass[0] == 0, "PMK lista y clave borrada");
    ck(a.f.mgmt.back()[0] == 0xB0 && memcmp(a.f.bssid, kAp, 6) == 0, "autenticacion");
    a.AuthOk();
    const Frame& as = a.f.mgmt.back();
    bool hasRsne = false;
    for (u32 i = 24; i + 22 <= as.size(); ++i) if (memcmp(&as[i], g_rsne, 22) == 0) hasRsne = true;
    ck(as[0] == 0x00 && hasRsne && a.c.state == WIFI_ST_ASSOC, "asociacion con RSNE");
    a.AssocOk();
    ck(a.c.state == WIFI_ST_HANDSHAKE && a.f.assoc.aid == 5 && a.f.assoc.qos, "asociado");
    u8 eth[114];
    memset(eth, 0x55, sizeof(eth));
    memcpy(eth, kPc, 6); memcpy(eth + 6, kSta, 6); WbPutBe16(eth + 12, 0x0800);
    ck(!WifiCore_SendEthernet(&a.c, eth, 114, a.now), "sin datos antes del saludo");
    ck(a.Handshake(), "saludo a traves del nucleo");
    const bool hw = (caps & WIFI_CAP_HW_CCMP) != 0, hwIv = (caps & WIFI_CAP_HW_CCMP_IV) != 0;
    ck(a.f.keys.size() == (hw ? 2u : 0u), "claves al hardware solo si cifra");

    ck(WifiCore_SendEthernet(&a.c, eth, 114, a.now), "envio");
    Frame tx = a.f.data.back();
    const u8* tk = a.ap.ptk + 32;
    WifiAes aes;
    Wifi_AesSetKey(&aes, tk, 16);
    u32 n = 0;
    ck((tx[1] & 0x41) == 0x41 && memcmp(&tx[16], kPc, 6) == 0, "hacia el AP y protegida");
    if (!hw) ck(tx.size() == 26 + 8 + 108 + 8 && Wifi_CcmpDecrypt(&aes, &tx[0], 26, (u32)tx.size(), &n) && n == 108 &&
                memcmp(&tx[34 + 8], eth + 14, 100) == 0, "cifrada por software");
    else ck(tx.size() == 26u + (hwIv ? 0 : 8) + 108 && (a.f.dataFlags.back() & WIFI_TX_ENCRYPT), "la cifra el hardware");
    if (!hwIv) {
        u64 p1 = 0, p2 = 0; u8 id;
        Wifi_CcmpParseHeader(&tx[26], &p1, &id);
        WifiCore_SendEthernet(&a.c, eth, 114, a.now);
        Wifi_CcmpParseHeader(&a.f.data.back()[26], &p2, &id);
        ck(p1 == 1 && p2 == 2, "PN creciente");
    }
    memcpy(eth + 6, kPc, 6);
    ck(!WifiCore_SendEthernet(&a.c, eth, 114, a.now), "origen ajeno: no sale");

    // Recepcion.
    const u8 pay[20] = { 9, 8, 7 };
    a.apPn = 10;
    if (!hw) {
        Frame x = a.Data(kSta, kPc, 0x0800, pay, 20, tk);
        a.Send(x);
        ck(a.f.up.size() == 1 && a.f.up[0].size() == 34 && memcmp(&a.f.up[0][6], kPc, 6) == 0 && a.f.up[0][14] == 9, "recepcion descifrada");
        a.Send(x);
        ck(a.f.up.size() == 1 && a.c.stats.rxReplays == 1, "repetida: PN viejo");
        x[1] |= 0x08;
        a.Send(x);
        ck(a.c.stats.rxDuplicates == 1, "reintento duplicado");
        x = a.Data(kSta, kPc, 0x0800, pay, 20, tk);
        x[40] ^= 1;
        a.Send(x);
        ck(a.f.up.size() == 1 && a.c.stats.rxDecryptErrors == 1, "alterada");
        a.Send(a.Data(kAll, kPc, 0x0806, pay, 20, a.ap.gtk, 1));
        ck(a.f.up.size() == 2, "difusion con la GTK");
        a.Send(a.Data(kAll, kPc, 0x0806, pay, 20, a.ap.gtk, 2));
        ck(a.f.up.size() == 2, "GTK que no existe");
        a.Send(a.Data(kAll, kSta, 0x0806, pay, 20, a.ap.gtk, 1));
        ck(a.f.up.size() == 2, "eco propio");
        x = a.Data(kSta, kPc, 0x0800, pay, 20, tk);
        x[1] |= 0x04;
        a.Send(x);
        ck(a.f.up.size() == 2 && a.c.stats.rxFragments == 1, "fragmento");
    } else {
        Frame x = a.Data(kSta, kPc, 0x0800, pay, 20, NULL);
        x[1] |= 0x40;
        a.Send(x, 0, 6, WIFI_RX_DECRYPTED | WIFI_RX_IV_STRIPPED | WIFI_RX_PN_VALID, 5);
        ck(a.f.up.size() == 1 && a.f.up[0].size() == 34, "descifrada por el hardware, sin cabecera");
        a.Send(x, 0, 6, WIFI_RX_DECRYPTED | WIFI_RX_IV_STRIPPED | WIFI_RX_PN_VALID, 5);
        a.Send(x, 0, 6, WIFI_RX_DECRYPTED | WIFI_RX_IV_STRIPPED, 6);
        ck(a.f.up.size() == 1 && a.c.stats.rxReplays == 2, "repetida, o sin PN");
        x = a.Data(kSta, kPc, 0x0800, pay, 20, tk);
        a.Send(x);
        ck(a.f.up.size() == 1 && a.c.stats.rxDecryptErrors == 1, "sin descifrar: descartada");
    }
    const size_t ups = a.f.up.size();
    a.Send(a.Data(kSta, kPc, 0x0800, pay, 20, NULL));
    a.Send(a.Data(kAll, kPc, 0x0800, pay, 20, NULL));
    ck(a.f.up.size() == ups, "en claro: descartadas");

    // Reinstalacion rechazada de punta a punta: el PN no vuelve a cero.
    const u64 pn = a.c.txPn, rxPn = a.c.ptk.rxPn[0];
    u8 m[512];
    a.Eapol(m, a.ap.M3(m));
    ck(a.c.supp.reinstallsRefused == 2 && a.c.txPn >= pn && a.c.ptk.rxPn[0] == rxPn && a.f.keys.size() == (hw ? 2u : 0u),
       "M3 repetido: contadores intactos");

    // Renovacion de la GTK, cifrada.
    if (!hw) {
        memset(a.ap.gtk, 0x77, 16);
        a.ap.gtkIndex = 2;
        a.apPn = 1000;
        a.Eapol(m, a.ap.G1(m), tk);
        a.Send(a.Data(kAll, kPc, 0x0806, pay, 20, a.ap.gtk, 2));
        ck(a.f.up.size() == ups + 1, "difusion con la GTK renovada");
        // A-MSDU valida, y la del ataque CVE-2020-24588.
        for (int evil = 0; evil < 2; ++evil) {
            Frame x;
            Mac(x, 0x88, 0x42, kSta, kAp, kAp, ++a.seq);
            Add8(x, 0x80); Add8(x, 0);
            x.resize(34, 0);
            if (evil) { const u8 llc[6] = { 0xAA, 0xAA, 3, 0, 0, 0 }; Add(x, llc, 6); } else Add(x, kSta, 6);
            Add(x, kPc, 6); Add8(x, 0); Add8(x, 28);
            const u8 llc[8] = { 0xAA, 0xAA, 3, 0, 0, 0, 8, 0 };
            Add(x, llc, 8); Add(x, pay, 20);
            const u32 body = (u32)x.size() - 34;
            x.resize(x.size() + 8);
            Wifi_CcmpEncrypt(&aes, &x[0], 26, body, ++a.apPn, 0);
            a.Send(x);
            ck(a.f.up.size() == ups + 2, evil ? "A-MSDU falsa: descartada" : "A-MSDU");
        }
    }

    // El log no lleva la clave ni nada que salga de ella.
    char hex[9];
    _snprintf(hex, sizeof(hex), "%02x%02x%02x%02x", g_pmk[0], g_pmk[1], g_pmk[2], g_pmk[3]);
    bool leak = false;
    for (size_t i = 0; i < a.f.log.size(); ++i) {
        std::string s = a.f.log[i];
        if (s.find(kPass) != std::string::npos) leak = true;
        for (size_t k = 0; k < s.size(); ++k) s[k] = (char)tolower((u8)s[k]);
        if (s.find(hex) != std::string::npos) leak = true;
    }
    ck(!leak && !a.f.log.empty(), "log sin claves");

    // Desconexion y reconexion con la PMK en cache.
    WifiCore_Disconnect(&a.c, a.now);
    ck(a.f.mgmt.back()[0] == 0xC0 && a.c.state == WIFI_ST_IDLE && a.f.assocCleared == 1 && !a.c.ptk.set, "desconexion avisada");
    ck(a.Connect() == WIFI_OK && a.c.state == WIFI_ST_AUTH, "PMK de la cache: directo");
    WifiCore_Shutdown(&a.c);
    u8 any = 0;
    for (u32 i = 0; i < sizeof(a.c); ++i) any |= ((const u8*)&a.c)[i];
    ck(any == 0, "apagado: nada en memoria");
}

static void TestFailures() {
    const u8 deauth[2] = { 7, 0 };
    {
        Rig a(WIFI_HAL_SOFTMAC, SOFT);
        a.Send(Beacon(kAp, "casa", 0, 6, NULL, 0));
        a.Connect("casa", NULL);
        a.Tick(1000);
        ck(a.f.mgmt.size() == 3 && a.c.lastReason == WIFI_REASON_AUTH_TIMEOUT, "autenticacion: 3 intentos");
        a.Connect("casa", NULL);
        a.AuthOk();
        a.Tick(1000);
        ck(a.c.lastReason == WIFI_REASON_ASSOC_TIMEOUT, "asociacion sin respuesta");
        a.Connect("casa", NULL);
        a.AuthOk();
        a.AssocOk(17);
        ck(a.c.lastReason == WIFI_REASON_ASSOC_REJECTED && a.c.lastStatus == 17, "asociacion rechazada");
        a.Connect("casa", NULL);
        const u8 rej[6] = { 0, 0, 2, 0, 1, 0 };
        a.Send(a.Mgmt(0xB0, rej, 6));
        ck(a.c.lastReason == WIFI_REASON_AUTH_REJECTED, "autenticacion rechazada");
        a.f.failChannel = true;
        ck(a.Connect("casa", NULL) == WIFI_ERR_DRIVER && a.c.state == WIFI_ST_IDLE, "canal que falla");
        a.f.failChannel = false;
    }
    {
        Rig a(WIFI_HAL_SOFTMAC, SOFT);
        ck(a.Join(false), "red abierta");
        const u8 pay[20] = { 1 };
        a.Send(a.Data(kSta, kPc, 0x0800, pay, 20, NULL));
        ck(a.f.up.size() == 1, "red abierta: datos");
        Frame other = a.Mgmt(0xC0, deauth, 2);
        memcpy(&other[10], kPc, 6);
        a.Send(other);
        ck(a.c.state == WIFI_ST_CONNECTED, "desautenticacion de otro: ignorada");
        a.Send(a.Mgmt(0xC0, deauth, 2));
        ck(a.c.state == WIFI_ST_IDLE && a.c.lastReason == WIFI_REASON_DEAUTH && a.c.lastStatus == 7, "desautenticados");
        ck(a.Join(false), "otra vez");
        a.Send(a.Mgmt(0xA0, deauth, 2));
        ck(a.c.lastReason == WIFI_REASON_DEAUTH, "desasociados");

        ck(a.Join(false), "perdida de beacons: conectado");
        for (int i = 0; i < 50; ++i) { a.Tick(100); a.Send(Beacon(kAp, "casa", 0, 6, NULL, 0)); }
        ck(a.c.state == WIFI_ST_CONNECTED, "con beacons sigue");
        const size_t m = a.f.mgmt.size();
        a.Tick(1700);
        ck(a.c.state == WIFI_ST_CONNECTED && a.f.mgmt.size() > m && memcmp(&a.f.mgmt.back()[4], kAp, 6) == 0, "sin beacons pregunta al AP");
        a.Send(a.Data(kSta, kPc, 0x0800, pay, 20, NULL));
        a.Tick(1000);
        ck(a.c.state == WIFI_ST_CONNECTED && a.c.lossProbes == 0, "una trama del AP lo da por vivo");
        a.Tick(4000);
        ck(a.c.state == WIFI_ST_IDLE && a.c.lastReason == WIFI_REASON_BEACON_LOSS, "enlace perdido");
        ck(a.Join(false), "vida: conectado");
        const size_t d = a.f.data.size();
        for (int i = 0; i < 310; ++i) { a.Tick(100); a.Send(Beacon(kAp, "casa", 0, 6, NULL, 0)); }
        ck(a.f.data.size() == d + 1 && a.f.data.back()[0] == 0x48, "senal de vida a los 30 s");
    }
    {
        // Clave equivocada: el AP no acepta el M2 y nunca manda M3.
        Rig a(WIFI_HAL_SOFTMAC, SOFT);
        a.ap.pmk[0] ^= 1;
        ck(!a.Join(true) && a.c.state == WIFI_ST_HANDSHAKE, "clave equivocada");
        a.Tick(9000);
        ck(a.c.lastReason == WIFI_REASON_WRONG_KEY, "clave equivocada: se dice");
        Rig b(WIFI_HAL_SOFTMAC, SOFT);
        b.ap.pmk[0] ^= 1;
        b.Join(true);
        b.Send(b.Mgmt(0xC0, deauth, 2));
        ck(b.c.lastReason == WIFI_REASON_WRONG_KEY, "clave equivocada: el AP corta");
        for (int lost = 0; lost < 3; ++lost) {                  // 0: llego; 1: no; 2: unas si y otras no
            Rig x(WIFI_HAL_SOFTMAC, SOFT);
            x.ap.pmk[0] ^= 1;
            x.Join(true);
            WifiCore_OnEapolSent(&x.c, lost == 0);
            if (lost == 2) WifiCore_OnEapolSent(&x.c, true);
            x.Send(x.Mgmt(0xC0, deauth, 2));
            ck(x.c.lastReason == (lost == 1 ? WIFI_REASON_HANDSHAKE_TIMEOUT : WIFI_REASON_WRONG_KEY),
               "el M2 no llego: no se culpa a la clave");
        }
        {
            // Un M2 perdido se repite igual y sin esperar al AP, con tope y sin acumularse.
            Rig x(WIFI_HAL_SOFTMAC, SOFT);
            x.ap.pmk[0] ^= 1;
            x.Join(true);
            const size_t n = x.f.data.size();
            const Frame first = x.f.data.back();
            WifiCore_OnEapolSent(&x.c, false);
            ck(x.f.data.size() == n + 1 && x.f.data.back().size() == first.size() && x.f.data.back()[22] != first[22] &&
               memcmp(&x.f.data.back()[24], &first[24], first.size() - 24) == 0, "M2 perdido: se repite");
            u8 m[600];
            x.Eapol(m, x.ap.M1(m));
            ck(x.f.data.size() == n + 2, "otro M1: otra respuesta");
            WifiCore_OnEapolSent(&x.c, false);
            ck(x.f.data.size() == n + 2, "con otra de camino no se repite");
            WifiCore_OnEapolSent(&x.c, true);
            ck(x.f.data.size() == n + 2, "recibida: no se repite");
            for (int i = 0; i < 40; ++i) WifiCore_OnEapolSent(&x.c, false);
            ck(x.f.data.size() == n + 13 && x.c.state == WIFI_ST_HANDSHAKE, "12 repeticiones como mucho");
        }
        Rig d(WIFI_HAL_SOFTMAC, SOFT);
        d.ap.rsne[20] ^= 0x80;
        ck(!d.Join(true) && d.c.lastReason == WIFI_REASON_HANDSHAKE_FAILED && d.f.mgmt.back()[24] == 17, "RSNE distinta en el M3: fuera, motivo 17");
        Rig e(WIFI_HAL_SOFTMAC, SOFT | WIFI_CAP_HW_CCMP);
        e.f.failKey = true;
        ck(!e.Join(true) && e.c.state == WIFI_ST_IDLE, "el hardware rechaza la clave: no hay conexion");
    }
}

static void TestFullMac(bool fw4) {
    Rig a(WIFI_HAL_FULLMAC, SOFT | WIFI_CAP_HW_CCMP | (fw4 ? WIFI_CAP_FW_4WAY : 0));
    ck(WifiCore_StartScan(&a.c, NULL, 0, a.now) == WIFI_OK && a.f.scans == 1, "escaneo del firmware");
    Frame b = Beacon(kAp, "casa", 0, 6, g_rsne, 22);
    WifiFwBss r;
    memset(&r, 0, sizeof(r));
    memcpy(r.bssid, kAp, 6);
    r.channel = 6; r.rssi = -40; r.beaconInterval = 100; r.capability = 0x11;
    r.ies = &b[36]; r.iesLen = (u32)b.size() - 36;
    WifiCore_OnFwScanResult(&a.c, &r, a.now);
    WifiCore_OnFwScanDone(&a.c, a.now);
    ck(a.c.state == WIFI_ST_IDLE && a.c.table.count == 1, "resultado");
    ck(a.Connect() == WIFI_OK, "conectar");
    a.Tick(400);
    ck(a.c.state == WIFI_ST_ASSOC && a.f.connects == 1 && a.f.pmkSet == (fw4 ? 1 : 0) && a.f.reqRsn == Frame(g_rsne, g_rsne + 22), "orden al firmware");
    WifiCore_OnFwConnected(&a.c, kAp, 0, a.now);
    const u8 pay[60] = { 0 };
    Frame e;
    if (!fw4) {
        u8 m[600];
        memcpy(m, kSta, 6); memcpy(m + 6, kAp, 6); WbPutBe16(m + 12, 0x888E);
        u32 n = a.ap.M1(m + 14);
        WifiCore_OnFwRxEthernet(&a.c, m, 14 + n, WIFI_EAPOL_UNKNOWN, a.now);
        ck(a.f.eth.size() == 1 && a.ap.TakeM2(&a.f.eth[0][14], (u32)a.f.eth[0].size() - 14, g_rsne, 22), "M2 por el firmware");
        n = a.ap.M3(m + 14);
        WifiCore_OnFwRxEthernet(&a.c, m, 14 + n, WIFI_EAPOL_UNKNOWN, a.now);
        ck(a.f.keys.size() == 2 && a.f.ethFlags.back() == WIFI_TX_EAPOL, "claves al firmware");
    }
    ck(a.c.state == WIFI_ST_CONNECTED, "conectado");
    Add(e, kPc, 6); Add(e, kSta, 6); Add8(e, 8); Add8(e, 0); Add(e, pay, 60);
    ck(WifiCore_SendEthernet(&a.c, &e[0], 74, a.now) && a.f.eth.back() == e && (a.f.ethFlags.back() & WIFI_TX_ENCRYPT), "envio");
    memcpy(&e[0], kSta, 6); memcpy(&e[6], kPc, 6);
    WifiCore_OnFwRxEthernet(&a.c, &e[0], 74, WIFI_EAPOL_UNKNOWN, a.now);
    WifiCore_OnFwRxEthernet(&a.c, &e[0], 74, WIFI_EAPOL_PLAIN, a.now);
    WifiCore_OnFwRxEthernet(&a.c, &e[0], 13, WIFI_EAPOL_ENCRYPTED, a.now);
    ck(a.f.up.size() == 1, "recepcion; en claro y corta, no");
    WifiCore_OnFwDisconnected(&a.c, 8, a.now);
    ck(a.c.state == WIFI_ST_IDLE && a.c.lastReason == WIFI_REASON_DEAUTH && a.f.disconnects == 0, "corte del firmware");
    a.Connect();
    a.Tick(11000);
    ck(a.c.lastReason == WIFI_REASON_ASSOC_TIMEOUT && a.f.disconnects == 1, "firmware que no contesta");
    WifiCore_StartScan(&a.c, NULL, 0, a.now);
    a.Tick(16000);
    ck(a.c.state == WIFI_ST_IDLE && a.f.scanAborts == 1, "escaneo que no acaba");
}

static void TestHostile() {
    // Basura y tramas mutadas en cada estado: ni lee fuera ni entrega datos falsos.
    Rng r(0x5EEDu);
    for (int secure = 0; secure < 2; ++secure) {
        Rig a(WIFI_HAL_SOFTMAC, SOFT);
        ck(a.Join(secure != 0), "enlace para tramas hostiles");
        const u8 pay[40] = { 0 };
        const u8 b2[2] = { 1, 0 };
        const u8* tk = secure ? a.ap.ptk + 32 : NULL;
        for (int i = 0; i < 20000; ++i) {
            Frame x;
            switch (r.Next() % 4) {
                case 0: x = a.Data(kSta, kPc, 0x0800, pay, 40, tk); break;
                case 1: x = a.Data(kAll, kPc, 0x888E, pay, 40, NULL); break;
                case 2: x = Beacon(kAp, "casa", 0, 6, g_rsne, 22); break;
                default: x = a.Mgmt((u8)((r.Next() % 16) << 4), b2, 2); break;
            }
            for (int k = 1 + (int)(r.Next() % 4); k > 0; --k) x[r.Next() % x.size()] = (u8)r.Next();
            if (r.Next() & 1) x.resize(1 + r.Next() % x.size());
            const size_t up = a.f.up.size();
            a.Send(x, (u8)(r.Next() % 3), (u8)r.Next(), 0, 0);
            if (secure && a.f.up.size() != up && (x.size() < 34 || !(x[1] & 0x40))) { ck(false, "en claro entregada"); break; }
            if (a.c.state == WIFI_ST_IDLE) { a.apPn = 0; a.f.data.clear(); a.ap.replay = 0; a.Join(secure != 0); tk = secure ? a.ap.ptk + 32 : NULL; }
            if ((i & 1023) == 0) { a.f.up.clear(); a.f.mgmt.clear(); a.f.log.clear(); }
        }
        ck(true, "20000 tramas hostiles");
    }
}

static void TestConfig(const char* dir) {
    static AnyLinkConfig cfg;
    static const struct { const char* text; const char* cc; } c[] = {
        { "wifi=1\nconfig_end=1\n", "" }, { "wifi_country=mx\nconfig_end=1\n", "MX" },
        { "wifi_country=auto\nconfig_end=1\n", "" }, { "wifi_country=E5\nconfig_end=1\n", "" },
        { "wifi_country=\nconfig_end=1\n", "" }, { "wifi_country=JP \nconfig_end=1\n", "JP" }
    };
    for (int i = 0; i < 6; ++i) {
        const std::string path = std::string(dir) + "/config.ini";
        FILE* f = fopen(path.c_str(), "wb");
        if (f) { fputs(c[i].text, f); fclose(f); }
        ck(f && LoadAnyLinkConfig(dir, cfg) && strcmp(cfg.wifiCountry, c[i].cc) == 0, c[i].text);
    }
    ResetDefaultConfig(cfg);
    ck(cfg.wifiCountry[0] == 0 && !cfg.wifiEnabled, "por defecto: auto y wifi=0");
    ck(!cfg.usbTether && !cfg.a2dpAdaptiveBitpool, "por defecto: usb_tether=0 y a2dp_adaptive_bitpool=0");
    FILE* f = fopen((std::string(dir) + "/config.ini").c_str(), "wb");
    if (f) { fputs("usb_tether=1\na2dp_adaptive_bitpool=1\nconfig_end=1\n", f); fclose(f); }
    ck(f && LoadAnyLinkConfig(dir, cfg) && cfg.usbTether && cfg.a2dpAdaptiveBitpool, "usb_tether=1 y a2dp_adaptive_bitpool=1 se leen");
}

int main(int argc, char** argv) {
    WifiSupp_BuildRsne(g_rsne, 22);
    WifiPbkdf2 j;
    Wifi_Pbkdf2Begin(&j, (const u8*)kPass, (u32)strlen(kPass), (const u8*)"casa", 4, 4096, 32);
    while (!Wifi_Pbkdf2Step(&j, 1000)) {}
    memcpy(g_pmk, j.out, 32);
    TestFrames();
    TestTable();
    TestRegdom();
    TestLlc();
    TestHal();
    TestScan();
    TestHwScan();
    TestSameMpdu();
    TestBlockAck();
    TestBlockAckAir();
    TestConnectChecks();
    TestSecure(0);
    TestSecure(WIFI_CAP_HW_CCMP);
    TestSecure(WIFI_CAP_HW_CCMP | WIFI_CAP_HW_CCMP_IV);
    TestFailures();
    TestFullMac(false);
    TestFullMac(true);
    TestHostile();
    TestConfig(argc > 1 ? argv[1] : ".");
    printf("test_wifi_core: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
