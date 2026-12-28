// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W3: saludo WPA2 (src/wifi/wifi_supplicant.cpp).
//  - Una conexion real capturada por el aire y mensajes de hostap: wifi_vectors.h.
//  - Saludo completo contra un punto de acceso simulado (wifi_sim_ap.h), renovaciones,
//    reinstalacion de claves (KRACK), entradas truncadas y mutaciones.
#include "wifi_sim_ap.h"
#include "wifi_vectors.h"
#include "../../src/wifi/wifi_frame.h"

static const u8 kAa[6]  = { 0x02, 0x11, 0x22, 0x33, 0x44, 0x55 };
static const u8 kSpa[6] = { 0x02, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE };

struct Sta {
    WifiSupplicant s;
    u8 out[4][300];
    u32 outLen[4];
    bool outEnc[4];
    int sent;
    WifiKey keys[16];
    int installs;
    int sentAtInstall[16];
    int completed, rekeyed, failed;
    u8 nonceByte;
    bool failSend, failInstall, failRandom, countingNonce;
};
static bool OpSend(void* c, const u8* e, u32 n, bool enc) {
    Sta* t = (Sta*)c;
    if (t->failSend) return false;
    if (n <= 300) { memcpy(t->out[t->sent & 3], e, n); t->outLen[t->sent & 3] = n; t->outEnc[t->sent & 3] = enc; }
    ++t->sent;
    return true;
}
static bool OpInstall(void* c, const WifiKey* k) {
    Sta* t = (Sta*)c;
    if (t->failInstall) return false;
    t->sentAtInstall[t->installs & 15] = t->sent;
    t->keys[t->installs & 15] = *k;
    ++t->installs;
    return true;
}
static bool OpRandom(void* c, u8* o, u32 n) {
    Sta* t = (Sta*)c;
    if (t->failRandom) return false;
    ++t->nonceByte;
    for (u32 i = 0; i < n; ++i) o[i] = t->countingNonce ? (u8)i : t->nonceByte;
    return true;
}
static void OpEvent(void* c, u8 ev, u8) {
    Sta* t = (Sta*)c;
    if (ev == WIFI_SUPP_EV_COMPLETED) ++t->completed;
    else if (ev == WIFI_SUPP_EV_REKEYED) ++t->rekeyed;
    else ++t->failed;
}
static bool Begin(Sta* t, const u8* aa, const u8* spa, const u8* pmk, const u8* apRsne, u32 apLen,
                  const u8* own = NULL) {
    memset(t, 0, sizeof(*t));
    u8 rsne[64];
    WifiSuppOps o = { t, OpSend, OpInstall, OpRandom, OpEvent };
    WifiSuppParams p;
    memset(&p, 0, sizeof(p));
    p.akm = WIFI_AKM_PSK;
    memcpy(p.aa, aa, 6);
    memcpy(p.spa, spa, 6);
    p.pmk = pmk;
    p.ownRsne = rsne;
    p.ownRsneLen = WifiSupp_BuildRsne(rsne, sizeof(rsne));
    if (own) memcpy(rsne, own, p.ownRsneLen);
    p.apRsne = apRsne;
    p.apRsneLen = apLen;
    return WifiSupp_Start(&t->s, &o, &p);
}
static const u8* Last(const Sta& t) { return t.out[(t.sent - 1) & 3]; }
static u32 LastLen(const Sta& t) { return t.outLen[(t.sent - 1) & 3]; }
static bool LastEnc(const Sta& t) { return t.outEnc[(t.sent - 1) & 3]; }

static u8 g_rsne[22];
static u8 g_pmk[32];

static void Pair(SimAp* ap, Sta* t) {
    ap->Init(kAa, kSpa, g_pmk, g_rsne, 22);
    Begin(t, kAa, kSpa, g_pmk, g_rsne, 22);
}
static bool Handshake(SimAp* ap, Sta* t) {
    u8 m[512];
    Pair(ap, t);
    if (WifiSupp_RxEapol(&t->s, m, ap->M1(m), WIFI_EAPOL_PLAIN) != WIFI_SUPP_RX_OK) return false;
    if (!ap->TakeM2(Last(*t), LastLen(*t), g_rsne, 22)) return false;
    if (WifiSupp_RxEapol(&t->s, m, ap->M3(m), WIFI_EAPOL_PLAIN) != WIFI_SUPP_RX_OK) return false;
    return ap->TakeReply(Last(*t), LastLen(*t), 0x030A) && t->completed == 1;
}

// --- Conexion real -----------------------------------------------------------

static void TestRealCapture() {
    u8 pmk[32], ptk[48], mic[16], id[16], kd[512];
    WifiPbkdf2 j;
    Wifi_Pbkdf2Begin(&j, (const u8*)"Induction", 9, (const u8*)"Coherer", 7, 4096, 32);
    while (!Wifi_Pbkdf2Step(&j, 512)) {}
    memcpy(pmk, j.out, 32);
    const Bytes m1(kIndM1), m2(kIndM2), m3(kIndM3), m4(kIndM4), beacon(kIndBeacon);
    const u8* aa = m1.d + 10;
    const u8* spa = m1.d + 4;
    const u8 *e1 = m1.d + 32, *e2 = m2.d + 32, *e3 = m3.d + 32, *e4 = m4.d + 32;
    WifiSupp_DerivePtk(pmk, aa, spa, e1 + 17, e2 + 17, ptk);
    WifiSupp_Mic(ptk, e2, m2.n - 32, mic);
    ck(memcmp(mic, e2 + 81, 16) == 0, "captura: MIC del M2");
    WifiSupp_Mic(ptk, e3, m3.n - 32, mic);
    ck(memcmp(mic, e3 + 81, 16) == 0, "captura: MIC del M3");
    WifiSupp_Mic(ptk, e4, m4.n - 32, mic);
    ck(memcmp(mic, e4 + 81, 16) == 0, "captura: MIC del M4");
    WifiKeyData k;
    ck(WifiSupp_ParseKeyData(e1 + 99, WbBe16(e1 + 97), &k) && k.pmkid, "captura: PMKID en el M1");
    // El PMKID que manda este punto de acceso no sale de la clave, aunque los tres
    // MIC demuestran que es la buena: por eso pmkidMismatch solo es una pista.
    WifiSupp_Pmkid(pmk, aa, spa, id);
    ck(k.pmkid && memcmp(id, k.pmkid, 16) != 0, "captura: PMKID que no cuadra con la clave buena");
    const u32 n = WbBe16(e3 + 97);
    ck(Wifi_KeyUnwrap(ptk + 16, 16, e3 + 99, n, kd), "captura: datos de clave del M3");
    ck(WifiSupp_ParseKeyData(kd, n - 8, &k) && k.rsne && k.gtk, "captura: RSNE y GTK");
    WifiRxInfo rx;
    memset(&rx, 0, sizeof(rx));
    rx.channel = 1;
    WifiBss b;
    ck(Wifi_ParseBeacon(beacon.d, beacon.n, &rx, &b), "captura: beacon");
    ck(k.rsneLen == b.rsnIeLen && memcmp(k.rsne, b.rsnIe, k.rsneLen) == 0, "captura: RSNE del M3 igual a la del beacon");
    ck(k.gtkLen == 32, "captura: su clave de grupo es TKIP");

    // Trafico real cifrado con CCMP, en los dos sentidos.
    const char* frames[3] = { kIndDown261, kIndDown293, kIndUp107 };
    WifiAes a;
    Wifi_AesSetKey(&a, ptk + 32, 16);
    for (int i = 0; i < 3; ++i) {
        Bytes f(frames[i]);
        u32 len = 0;
        const bool ok = Wifi_CcmpDecrypt(&a, f.d, 24, f.n, &len);
        static const u8 snap[3] = { 0xAA, 0xAA, 0x03 };
        ck(ok && len > 8 && (memcmp(f.d + 32, snap, 3) == 0 || i == 2), "captura: trama de datos real descifrada");
        u8 eth[1600];
        if (i < 2) ck(Wifi_MsduToEthernet(f.d + 4, f.d + 16, f.d + 32, len, eth, sizeof(eth)) == len + 6 &&
                      eth[12] == 0x08, "captura: a Ethernet");
    }

    // El suplicante entero no la acepta: la clave de grupo TKIP no esta admitida.
    ck(Wifi_Security(&b) == WIFI_SEC_UNSUP_CIPHER, "captura: grupo TKIP, no admitida");
    static Sta t;
    Begin(&t, aa, spa, pmk, b.rsnIe, b.rsnIeLen);
    ck(WifiSupp_RxEapol(&t.s, e1, m1.n - 32, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK && t.s.pmkidMismatch, "captura: M1 aceptado aun asi");
    memcpy(t.s.snonce, e2 + 17, 32);
    memcpy(t.s.tptk, ptk, 48);          // el SNonce real salio de otro equipo
    ck(WifiSupp_RxEapol(&t.s, e3, m3.n - 32, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_BAD_KEY_DATA && t.failed == 1 &&
       t.installs == 0, "captura: con grupo TKIP no se instala nada");
}

// --- Mensajes de hostap ------------------------------------------------------

static void TestHostap() {
    // Direcciones y PMK de eapol-key-auth.c; con TEST_FUZZ los nonces son 0..31.
    u8 aa[6], spa[6], pmk[32], anonce[32], m[512];
    memset(aa, 0x12, 6);
    memset(spa, 0x32, 6);
    memset(pmk, 0x44, 32);
    for (int i = 0; i < 32; ++i) anonce[i] = (u8)i;
    const char* pairs[2][2] = { { kHapM2a, kHapM4a }, { kHapM2b, kHapM4b } };
    for (int i = 0; i < 2; ++i) {
        const Bytes m2(pairs[i][0]), m4(pairs[i][1]);
        static Sta t;
        SimAp ap;
        ap.Init(aa, spa, pmk, g_rsne, 22);
        memcpy(ap.anonce, anonce, 32);
        // Su RSNE declara PMF opcional (80 00); la nuestra todavia no.
        const u8* own = m2.d + 99;
        ck(m2.n == 121 && memcmp(own, g_rsne, 20) == 0 && own[20] == 0x80, "hostap: su RSNE");
        Begin(&t, aa, spa, pmk, g_rsne, 22, own);
        t.countingNonce = true;
        ap.replay = WbBe32(m2.d + 13) - 1;
        const u32 n = ap.M1(m);
        ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK && LastLen(t) == m2.n && Same(Last(t), m2),
           "hostap: nuestro M2 es identico al suyo");
        ck(ap.TakeM2(m2.d, m2.n, own, 22), "hostap: el MIC de su M2 cuadra");
        ap.replay = WbBe32(m4.d + 13) - 1;
        const u32 n3 = ap.M3(m);
        ck(WifiSupp_RxEapol(&t.s, m, n3, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK && LastLen(t) == m4.n && Same(Last(t), m4),
           "hostap: nuestro M4 es identico al suyo");
    }
    const Bytes hm1(kHapAuthM1), hm3(kHapAuthM3);
    static Sta t;
    Begin(&t, aa, spa, pmk, g_rsne, 22);
    ck(WifiSupp_RxEapol(&t.s, hm1.d, hm1.n, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK, "hostap: M1 de su punto de acceso");
    // El SNonce de esa sesion no viene en el corpus, asi que el MIC no puede cuadrar.
    ck(WifiSupp_RxEapol(&t.s, hm3.d, hm3.n, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_BAD_MIC && t.installs == 0, "hostap: M3 de otra sesion");
}

// --- Simulado ----------------------------------------------------------------

static void TestHandshake() {
    static SimAp ap;
    static Sta t;
    ck(Handshake(&ap, &t), "saludo completo");
    ck(t.installs == 2 && t.keys[0].type == WIFI_KEY_PAIRWISE && memcmp(t.keys[0].key, ap.ptk + 32, 16) == 0 &&
       t.keys[0].rxPn == 0 && t.keys[0].index == 0, "PTK instalada");
    ck(t.keys[1].type == WIFI_KEY_GROUP && t.keys[1].index == 1 && memcmp(t.keys[1].key, ap.gtk, 16) == 0, "GTK instalada");
    ck(t.sentAtInstall[0] == 2, "el M4 sale antes de instalar la PTK");
    ck(!LastEnc(t), "M4 en claro, como el M3");
    u8 z = 0;
    for (int i = 0; i < 16; ++i) z |= t.s.ptk[32 + i];
    ck(z == 0, "la TK no se queda en el suplicante");

    ap.Init(kAa, kSpa, g_pmk, g_rsne, 22);
    const u8 rsc[8] = { 0x06, 0x05, 0x04, 0x03, 0x02, 0x01, 0, 0 };
    memcpy(ap.rsc, rsc, 8);
    Begin(&t, kAa, kSpa, g_pmk, g_rsne, 22);
    u8 m[512];
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    ap.TakeM2(Last(t), LastLen(t), g_rsne, 22);
    WifiSupp_RxEapol(&t.s, m, ap.M3(m), WIFI_EAPOL_PLAIN);
    ck(t.keys[1].rxPn == 0x010203040506ull && t.keys[0].rxPn == 0, "RSC de la GTK");

    WifiSupp_Stop(&t.s);
    const u8* raw = (const u8*)&t.s;
    u8 any = 0;
    for (u32 i = 0; i < sizeof(t.s); ++i) any |= raw[i];
    ck(any == 0, "al parar no queda ninguna clave");
}

static void TestWrongKey() {
    static SimAp ap;
    static Sta t;
    u8 other[32], m[512];
    memset(other, 0x99, 32);
    ap.Init(kAa, kSpa, other, g_rsne, 22);
    Begin(&t, kAa, kSpa, g_pmk, g_rsne, 22);
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    ck(!ap.TakeM2(Last(t), LastLen(t), g_rsne, 22), "clave distinta: el AP rechaza el M2");
    ck(WifiSupp_RxEapol(&t.s, m, ap.M3(m), WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_BAD_MIC && t.installs == 0 && t.failed == 0,
       "M3 con MIC de otra clave: descartado");
    u8 kd[22] = { 0xDD, 20, 0, 0x0F, 0xAC, 4 };
    WifiSupp_Pmkid(other, kAa, kSpa, kd + 6);
    WifiSupp_RxEapol(&t.s, m, ap.Build(m, 0x008A, ++ap.replay, ap.anonce, kd, 22, false), WIFI_EAPOL_PLAIN);
    ck(t.s.pmkidMismatch, "el PMKID del M1 delata la clave");
}

// Reinstalacion de claves (CVE-2017-13077, 13078 y 13080).
static void TestReinstall() {
    static SimAp ap;
    static Sta t;
    u8 m[512], old[512];
    Handshake(&ap, &t);
    u32 n = ap.M3(m);
    memcpy(old, m, n);
    const u32 oldLen = n;
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_RETRANSMISSION, "M3 repetido: retransmision");
    ck(t.installs == 2 && t.s.reinstallsRefused == 2, "M3 repetido: ni PTK ni GTK se reinstalan");
    ck(ap.TakeReply(Last(t), LastLen(t), 0x030A) && !LastEnc(t), "M3 repetido en claro: se contesta en claro");
    n = ap.M3(m);
    WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED);
    ck(LastEnc(t) && t.installs == 2, "M3 repetido cifrado: se contesta cifrado");
    const int sent = t.sent;
    ck(WifiSupp_RxEapol(&t.s, old, oldLen, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_REPLAY && t.sent == sent,
       "M3 viejo reenviado: contador repetido, sin respuesta");
    ck(t.completed == 1 && t.failed == 0, "sin eventos de mas");

    // M1 en claro de un tercero con las claves puestas.
    n = ap.M1(m);
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_PLAINTEXT && t.sent == sent, "M1 en claro: descartado");

    // Dos M1 seguidos antes del M3: la PTK sale del mismo SNonce y hay una instalacion.
    Pair(&ap, &t);
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    u8 first[32];
    memcpy(first, Last(t) + 17, 32);
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    ck(memcmp(first, Last(t) + 17, 32) == 0, "M1 repetido: mismo SNonce");
    ap.TakeM2(Last(t), LastLen(t), g_rsne, 22);
    ck(WifiSupp_RxEapol(&t.s, m, ap.M3(m), WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK && t.installs == 2, "y el saludo termina");
}

static void TestRekey() {
    static SimAp ap;
    static Sta t;
    u8 m[512], old[512];
    Handshake(&ap, &t);
    memset(ap.gtk, 0x62, 16);
    ap.gtkIndex = 2;
    ap.rsc[0] = 7;
    u32 n = ap.G1(m);
    memcpy(old, m, n);
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_PLAINTEXT && t.installs == 2, "grupo en claro: descartado");
    n = ap.G1(m);
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED) == WIFI_SUPP_RX_OK && t.rekeyed == 1, "GTK renovada");
    ck(t.installs == 3 && t.keys[2].index == 2 && t.keys[2].rxPn == 7 && memcmp(t.keys[2].key, ap.gtk, 16) == 0, "GTK nueva instalada");
    ck(ap.TakeReply(Last(t), LastLen(t), 0x0302) && LastEnc(t), "respuesta del grupo");
    n = ap.G1(m);
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED) == WIFI_SUPP_RX_RETRANSMISSION && t.installs == 3 &&
       ap.TakeReply(Last(t), LastLen(t), 0x0302), "grupo repetido: contestado, sin reinstalar");
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED) == WIFI_SUPP_RX_REPLAY, "grupo con contador repetido");
    ap.gtkIndex = 3;
    n = ap.G1(m);
    WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED);
    ck(t.installs == 3, "la misma GTK con otro indice tampoco se instala");

    // PTK nueva con el enlace en marcha.
    memset(ap.anonce, 0xB2, 32);
    n = ap.M1(m);
    const u8 oldNonce = t.s.snonce[0];
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED) == WIFI_SUPP_RX_OK && LastEnc(t), "renovacion de PTK: M1 cifrado");
    ck(Last(t)[17] != oldNonce, "SNonce nuevo");
    ck(ap.TakeM2(Last(t), LastLen(t), g_rsne, 22), "renovacion de PTK: M2");
    memset(ap.gtk, 0x64, 16);
    n = ap.M3(m);
    ck(WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED) == WIFI_SUPP_RX_OK && t.rekeyed == 2 && t.installs == 5 &&
       memcmp(t.keys[3].key, ap.ptk + 32, 16) == 0, "renovacion de PTK: claves nuevas");
    n = ap.M3(m);
    WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_ENCRYPTED);
    ck(t.installs == 5, "renovacion de PTK: el M3 repetido no reinstala");
}

static WifiSuppRx M3With(const u8* kd, u32 kdLen, u16 info, int* installs, int* failed, int keyLen = 16) {
    static SimAp ap;
    static Sta t;
    u8 m[900];
    Pair(&ap, &t);
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    ap.TakeM2(Last(t), LastLen(t), g_rsne, 22);
    const u32 n = ap.Build(m, info, ++ap.replay, ap.anonce, kd, kdLen, (info & 0x1000) != 0);
    if (keyLen != 16) {
        WbPutBe16(m + 7, keyLen);
        WifiSupp_Mic(ap.ptk, m, n, m + 81);
    }
    const WifiSuppRx r = WifiSupp_RxEapol(&t.s, m, n, WIFI_EAPOL_PLAIN);
    *installs = t.installs;
    *failed = t.failed;
    return r;
}

static void TestBadM3() {
    static SimAp ap;
    ap.Init(kAa, kSpa, g_pmk, g_rsne, 22);
    u8 kd[600];
    int inst, fail;
    memcpy(kd, g_rsne, 22);
    const u32 g = ap.GtkKde(kd + 22, 16);
    ck(M3With(kd, 22 + g, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_OK && inst == 2, "control: M3 bueno");
    ck(M3With(kd, 22, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_BAD_KEY_DATA && inst == 0 && fail == 1, "sin GTK");
    ck(M3With(kd + 22, g, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_RSNE_MISMATCH && inst == 0 && fail == 1, "sin RSNE");
    kd[21] ^= 0x80;
    ck(M3With(kd, 22 + g, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_RSNE_MISMATCH && inst == 0, "RSNE distinta a la del beacon");
    kd[21] ^= 0x80;
    ck(M3With(kd, 22 + g, 0x03CA, &inst, &fail) != WIFI_SUPP_RX_OK && inst == 0, "datos de clave sin cifrar");
    ck(M3With(kd, 22 + g, 0x138A, &inst, &fail) != WIFI_SUPP_RX_OK && inst == 0, "sin bit de instalar");
    ck(M3With(kd, 22 + g, 0x13CA, &inst, &fail, 32) != WIFI_SUPP_RX_OK && inst == 0, "longitud de clave TKIP");
    const u32 g32 = ap.GtkKde(kd + 22, 32);
    ck(M3With(kd, 22 + g32, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_BAD_KEY_DATA && inst == 0, "GTK de 32 bytes");
    const u32 g5 = ap.GtkKde(kd + 22, 5);
    ck(M3With(kd, 22 + g5, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_BAD_KEY_DATA && inst == 0, "GTK de 5 bytes");
    memset(kd + 22, 0, 100);
    kd[22] = 0xDD; kd[23] = 0xF0;
    ck(M3With(kd, 40, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_BAD_KEY_DATA && inst == 0, "KDE que se sale");
    memset(kd, 0xDD, sizeof(kd));
    ck(M3With(kd, 520, 0x13CA, &inst, &fail) == WIFI_SUPP_RX_BAD_KEY_DATA && inst == 0, "datos de clave enormes");
}

static void TestFailures() {
    static SimAp ap;
    static Sta t;
    u8 m[512];
    Pair(&ap, &t);
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    ap.TakeM2(Last(t), LastLen(t), g_rsne, 22);
    t.failSend = true;
    ck(WifiSupp_RxEapol(&t.s, m, ap.M3(m), WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_INTERNAL && t.installs == 0, "M4 que no sale: nada instalado");
    t.failSend = false;
    ck(WifiSupp_RxEapol(&t.s, m, ap.M3(m), WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK && t.installs == 2 && t.completed == 1,
       "y el M3 siguiente termina el saludo");
    ck(memcmp(t.keys[0].key, ap.ptk + 32, 16) == 0, "con la TK buena");
    Pair(&ap, &t);
    t.failRandom = true;
    ck(WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_INTERNAL && t.sent == 0 && t.failed == 1, "sin azar no hay saludo");
    Pair(&ap, &t);
    WifiSupp_RxEapol(&t.s, m, ap.M1(m), WIFI_EAPOL_PLAIN);
    ap.TakeM2(Last(t), LastLen(t), g_rsne, 22);
    t.failInstall = true;
    ck(WifiSupp_RxEapol(&t.s, m, ap.M3(m), WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_INTERNAL && t.failed == 1 && t.completed == 0,
       "driver que rechaza la clave: fallo, no conectado");
}

static void TestMalformed() {
    static SimAp ap;
    static Sta t, base;
    static Guarded g;
    u8 m1[512], m3[512];
    // Descriptores que no son los nuestros.
    Pair(&ap, &t);
    u32 n1 = ap.M1(m1);
    static const struct { u32 off; u8 val; WifiSuppRx want; const char* what; } bad[] = {
        { 1, 0, WIFI_SUPP_RX_NOT_KEY, "EAP, no clave" },
        { 3, 94, WIFI_SUPP_RX_BAD_LENGTH, "longitud corta" },
        { 2, 1, WIFI_SUPP_RX_BAD_LENGTH, "longitud mayor que la trama" },
        { 98, 1, WIFI_SUPP_RX_BAD_LENGTH, "datos de clave fuera de la trama" },
        { 4, 254, WIFI_SUPP_RX_UNSUPPORTED, "descriptor WPA1" },
        { 6, 0x89, WIFI_SUPP_RX_UNSUPPORTED, "version 1 (TKIP)" },
        { 6, 0x8B, WIFI_SUPP_RX_UNSUPPORTED, "version 3 (SHA-256)" },
        { 6, 0x88, WIFI_SUPP_RX_UNSUPPORTED, "version 0 (SAE)" },
        { 6, 0x0A, WIFI_SUPP_RX_UNEXPECTED, "sin ACK" },
        { 5, 0x08, WIFI_SUPP_RX_UNEXPECTED, "peticion" },
        { 6, 0x82, WIFI_SUPP_RX_UNEXPECTED, "grupo sin MIC" },
    };
    for (u32 i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        u8 m[512];
        memcpy(m, m1, n1);
        m[bad[i].off] = bad[i].val;
        ck(WifiSupp_RxEapol(&t.s, m, n1, WIFI_EAPOL_PLAIN) == bad[i].want && t.sent == 0, bad[i].what);
    }
    u8 m[512];
    memcpy(m, m1, n1);
    memset(m + 17, 0, 32);
    ck(WifiSupp_RxEapol(&t.s, m, n1, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_UNEXPECTED, "ANonce nulo");

    // Truncado byte a byte, contra una pagina prohibida.
    WifiSupp_RxEapol(&t.s, m1, n1, WIFI_EAPOL_PLAIN);
    ap.TakeM2(Last(t), LastLen(t), g_rsne, 22);
    const u32 n3 = ap.M3(m3);
    base = t;
    int accepted = 0;
    for (u32 len = 0; len < n3; ++len) {
        t = base;
        t.s.ops.ctx = &t;
        if (WifiSupp_RxEapol(&t.s, g.Put(m3, len), len, WIFI_EAPOL_PLAIN) == WIFI_SUPP_RX_OK || t.installs) ++accepted;
    }
    ck(accepted == 0, "M3 truncado en cualquier punto: rechazado");

    // Mutaciones con semilla fija: un M3 alterado nunca instala claves; un M1 alterado, tampoco.
    Rng r(0x360A11CEu);
    int installs = 0;
    for (int i = 0; i < 20000; ++i) {
        const bool three = (i & 1) != 0;
        u8 x[600];
        const u32 n = three ? n3 : n1;
        memcpy(x, three ? m3 : m1, n);
        const int flips = 1 + (int)(r.Next() % 6u);
        for (int k = 0; k < flips; ++k) x[r.Next() % n] ^= (u8)(1u + r.Next() % 255u);
        if (memcmp(x, three ? m3 : m1, n) == 0) continue;
        const u32 len = (r.Next() & 7u) == 0 ? r.Next() % (n + 1) : n;
        t = base;
        t.s.ops.ctx = &t;
        const u32 before = t.installs;
        WifiSupp_RxEapol(&t.s, g.Put(x, len), len, (WifiEapolProtection)(r.Next() % 3u));
        if ((u32)t.installs != before) ++installs;
    }
    ck(installs == 0, "20000 mutaciones: ninguna instala claves");

    // Datos de clave ya descifrados pero sin sentido.
    int crazy = 0;
    for (int i = 0; i < 20000; ++i) {
        u8 x[128];
        const u32 n = r.Next() % sizeof(x);
        for (u32 k = 0; k < n; ++k) x[k] = (r.Next() & 3u) ? (u8)(r.Next() % 24u) : (u8)((r.Next() & 1u) ? 0xDD : 0x30);
        WifiKeyData kd;
        const u8* p = g.Put(x, n);
        if (WifiSupp_ParseKeyData(p, n, &kd)) {
            if (kd.rsne && (kd.rsne < p || kd.rsne + kd.rsneLen > p + n)) ++crazy;
            if (kd.gtk && (kd.gtk < p || kd.gtk + kd.gtkLen > p + n)) ++crazy;
            if (kd.pmkid && (kd.pmkid < p || kd.pmkid + 16 > p + n)) ++crazy;
        }
    }
    ck(crazy == 0, "KDE al azar: nada apunta fuera");
}

// Ejemplo publicado del modo 22000 de hashcat (src/modules/module_22000.c, MIT).
static void TestPmkid() {
    WifiPbkdf2 j;
    Wifi_Pbkdf2Begin(&j, (const u8*)"hashcat!", 8, (const u8*)"hashcat-essid", 13, 4096, 32);
    while (!Wifi_Pbkdf2Step(&j, 1000)) {}
    const Bytes ap("fc690c158264"), sta("f4747f87f9f4"), want("4d4fe7aac3a2cecab195321ceb99a7d0");
    u8 id[16];
    WifiSupp_Pmkid(j.out, ap.d, sta.d, id);
    ck(Same(id, want), "PMKID del ejemplo de hashcat");
}

static void TestPmkCache() {
    static WifiPmkCache c;
    WifiPmk_Init(&c);
    u8 pmk[32], got[32];
    memset(pmk, 0x5A, 32);
    const u8* net = (const u8*)"casa";
    ck(!WifiPmk_Find(&c, net, 4, "clave-uno", 9, got), "cache vacia");
    WifiPmk_Store(&c, net, 4, "clave-uno", 9, pmk);
    ck(WifiPmk_Find(&c, net, 4, "clave-uno", 9, got) && memcmp(got, pmk, 32) == 0, "misma red y clave: de la cache");
    ck(!WifiPmk_Find(&c, net, 4, "clave-dos", 9, got), "otra clave: se recalcula");
    ck(!WifiPmk_Find(&c, (const u8*)"casb", 4, "clave-uno", 9, got), "otra red: se recalcula");
    char name[2] = { 'a', 0 };
    for (int i = 0; i < 3; ++i, ++name[0]) WifiPmk_Store(&c, (const u8*)name, 1, "12345678", 8, pmk);
    WifiPmk_Find(&c, net, 4, "clave-uno", 9, got);
    WifiPmk_Store(&c, (const u8*)"z", 1, "12345678", 8, pmk);
    ck(WifiPmk_Find(&c, net, 4, "clave-uno", 9, got) && !WifiPmk_Find(&c, (const u8*)"a", 1, "12345678", 8, got), "llena: sale la mas antigua");
    const char* raw = (const char*)&c;
    bool leaked = false;
    for (u32 i = 0; i + 9 <= sizeof(c); ++i) if (memcmp(raw + i, "clave-uno", 9) == 0) leaked = true;
    ck(!leaked, "la cache no guarda la clave en claro");
    WifiPmk_Forget(&c, net, 4);
    ck(!WifiPmk_Find(&c, net, 4, "clave-uno", 9, got), "olvidada");

    ck(WifiPmk_Classify("1234567", 7) == WIFI_PASS_INVALID && WifiPmk_Classify("12345678", 8) == WIFI_PASS_PHRASE, "8 caracteres");
    char l[66];
    memset(l, 'g', sizeof(l));
    ck(WifiPmk_Classify(l, 63) == WIFI_PASS_PHRASE && WifiPmk_Classify(l, 64) == WIFI_PASS_INVALID, "63, y 64 no hexadecimales");
    memset(l, 'a', 64);
    ck(WifiPmk_FromHex(l, 64, got) && got[0] == 0xAA && got[31] == 0xAA, "64 hexadecimales: es la PMK");
    ck(WifiPmk_Classify("clave\xF1u\xF1u", 8) == WIFI_PASS_INVALID && WifiPmk_Classify("a\nbcdefgh", 9) == WIFI_PASS_INVALID, "fuera de ASCII");
}

int main() {
    WifiSupp_BuildRsne(g_rsne, 22);
    memset(g_pmk, 0x37, 32);
    TestRealCapture();
    TestHostap();
    TestHandshake();
    TestWrongKey();
    TestReinstall();
    TestRekey();
    TestBadM3();
    TestFailures();
    TestMalformed();
    TestPmkid();
    TestPmkCache();
    printf("test_wifi_wpa2: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
