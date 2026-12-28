// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W8: P-256, SAE con hash-to-element, AES-CMAC, BIP, saludo de claves con
// AKM 6 y 8 y PMF en wifi_core, con un punto de acceso simulado.
//
// Vectores (hostap ce40133626f1, BSD-3-Clause):
//  - src/common/common_module_tests.c, sae_tests(): IEEE 802.11-2020, J.10
//    (rand, mask, commit, KCK, PMK, PMKID; con hunting-and-pecking, que solo esta
//    aqui) y PWE del grupo 19 por hash-to-element.
//  - src/crypto/crypto_module_tests.c, omac1_vector: AES-CMAC (NIST SP 800-38B).
//  - wlantest/test_vectors.c, test_vector_bip y test_vector_ccmp_mgmt: las tramas
//    de IEEE 802.11-2012 M.9. hostap no trae ahi el resultado: se calculo aparte
//    con la biblioteca cryptography de Python (CMAC y AESCCM).
#include "wifi_sim_rig.h"
#include "../../src/wifi/wifi_sae.h"
#include "../../src/ampjack/micro-ecc/uECC.h"
#include "../../src/ampjack/micro-ecc/uECC_vli.h"

static const char k_local_rand[] =
    "992465fd3daa3c60aa6565b7f62a2a7f2e12dd12f198faf4fbed89d7ff1ace94";
static const char k_local_mask[] =
    "9507a90f777a044d6a0830b91ea3d5dd70bece44e1acffb86983b5e1bf9fb322";
static const char k_local_commit[] =
    "13002e2c0f0db52440ad146d967114ce005ce1eab0aa2c2e5c2871b774f6c2575c65d5ad9e00829707aa36ba8b859738"
    "fc961d08243505f47c035376d7ac4bc8d7b95083bf43827d0fc31ed778dd3671fd21a46d1091d64b6f9a1e1272621325"
    "dbe1";
static const char k_peer_commit[] =
    "1300591b96f3397fb945100848e7b550543b6720d88337ee93fc49fd6df7e08b5223e71b9bb048d3873f20556953a96c"
    "91536fd8ee6ca9b4a68a148b056a909be03e83ae208f60f8ef5537858074db06687032399862999b511e0a1552a5fea3"
    "17c2";
static const char k_kck[] =
    "1e733f6d9bd53256287304338831b09a39406d121017073a5c30db36f36cb81a";
static const char k_pmk[] =
    "4e4dfab1a2dd8ac1a91790f953faaa452ae5c6873ab75b63605ba663f8a7fe59";
static const char k_pmkid[] =
    "8747a600eea3f9f22475df58ca1e5498";
static const char k_pwe_19_x[] =
    "c93049b9e64000f848201649e999f2b5c22dea69b5632c9df4d633b8aa1f6c1e";
static const char k_pwe_19_y[] =
    "73634e94b53d82e7383a8d258199d9dc1a5ee8269d060382ccbf33e614ff59a0";

static Rng g_rng(0x1234567);
static bool RngFill(void*, u8* o, u32 n) { for (u32 i = 0; i < n; ++i) o[i] = (u8)(g_rng.Next() >> 11); return true; }
static bool NoRandom(void*, u8*, u32) { return false; }

static const u8 kGen[64] = {
    0x6B, 0x17, 0xD1, 0xF2, 0xE1, 0x2C, 0x42, 0x47, 0xF8, 0xBC, 0xE6, 0xE5, 0x63, 0xA4, 0x40, 0xF2,
    0x77, 0x03, 0x7D, 0x81, 0x2D, 0xEB, 0x33, 0xA0, 0xF4, 0xA1, 0x39, 0x45, 0xD8, 0x98, 0xC2, 0x96,
    0x4F, 0xE3, 0x42, 0xE2, 0xFE, 0x1A, 0x7F, 0x9B, 0x8E, 0xE7, 0xEB, 0x4A, 0x7C, 0x0F, 0x9E, 0x16,
    0x2B, 0xCE, 0x33, 0x57, 0x6B, 0x31, 0x5E, 0xCE, 0xCB, 0xB6, 0x40, 0x68, 0x37, 0xBF, 0x51, 0xF5
};
static const char kOrder[] = "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551";
static const char kPrime[] = "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff";

static void TestCurve() {
    ck(WifiP256_ValidPoint(kGen), "G esta en la curva");
    u8 bad[64], sum[64], mul[64], k[32];
    memcpy(bad, kGen, 64); bad[63] ^= 1;
    ck(!WifiP256_ValidPoint(bad), "punto fuera de la curva");
    memset(bad, 0, 64);
    ck(!WifiP256_ValidPoint(bad), "punto (0, 0)");
    // La misma x mas p sigue siendo congruente, pero no es una coordenada valida.
    memset(bad, 0xFF, 64);
    ck(!WifiP256_ValidPoint(bad), "coordenadas mayores que p");
    // k*G por sumas contra la multiplicacion, con la duplicacion incluida.
    memcpy(sum, kGen, 64);
    bool ok = true;
    for (u8 i = 2; i <= 20; ++i) {
        ok = WifiP256_Add(sum, kGen, sum) && ok;
        memset(k, 0, 32); k[31] = i;
        ok = WifiP256_Mul(k, kGen, mul) && memcmp(mul, sum, 64) == 0 && ok;
    }
    ck(ok, "k*G igual que sumar G k veces");
    memcpy(bad, kGen, 64);
    WifiP256_Negate(bad);
    ck(WifiP256_ValidPoint(bad) && !WifiP256_Add(kGen, bad, sum), "P + (-P): infinito, rechazado");
    Bytes n(kOrder);
    u8 s[32];
    memset(s, 0, 32);
    ck(!WifiP256_ScalarInRange(s), "escalar 0");
    s[31] = 1; ck(!WifiP256_ScalarInRange(s), "escalar 1");
    s[31] = 2; ck(WifiP256_ScalarInRange(s), "escalar 2");
    ck(!WifiP256_ScalarInRange(n.d), "escalar n");
    n.d[31]--; ck(WifiP256_ScalarInRange(n.d), "escalar n - 1");
    // (a+b)*P == a*P + b*P con valores al azar
    ok = true;
    for (int i = 0; i < 20; ++i) {
        u8 a[32], b[32], c[32], pa[64], pb[64], pc[64];
        RngFill(NULL, a, 32); RngFill(NULL, b, 32); a[0] &= 0x7F; b[0] &= 0x7F;
        WifiP256_ScalarAdd(a, b, c);
        ok = WifiP256_Mul(a, kGen, pa) && WifiP256_Mul(b, kGen, pb) && WifiP256_Mul(c, kGen, pc) &&
             WifiP256_Add(pa, pb, sum) && memcmp(sum, pc, 64) == 0 && ok;
    }
    ck(ok, "distributiva con escalares al azar");
    // Hash a curva: valores extremos (0 y p hacen m = 0) y al azar, siempre valido.
    u8 v[48], pt[64];
    memset(v, 0, 48);
    ck(WifiP256_HashToPoint(v, pt), "SSWU con u = 0");
    memcpy(v + 16, Bytes(kPrime).d, 32);
    u8 pt2[64];
    ck(WifiP256_HashToPoint(v, pt2) && memcmp(pt, pt2, 64) == 0, "SSWU con u = p: igual que 0");
    memset(v, 0xFF, 48);
    ck(WifiP256_HashToPoint(v, pt), "SSWU con el mayor valor");
    ok = true;
    for (int i = 0; i < 200; ++i) { RngFill(NULL, v, 48); ok = WifiP256_HashToPoint(v, pt) && ok; }
    ck(ok, "SSWU con 200 valores al azar");
}

static void TestCrypto() {
    static const struct { u32 n; const char* mac; } kC[] = {
        { 0, "bb1d6929e95937287fa37d129b756746" }, { 16, "070a16b46b4d4144f79bdd9dd04a287c" },
        { 40, "dfa66747de9ae63030ca32611497c827" }, { 64, "51f0bebf7e3b9d92fc49741779363cfe" }
    };
    const Bytes key("2b7e151628aed2a6abf7158809cf4f3c"), msg(
        "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e51"
        "30c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710");
    WifiAes a;
    Wifi_AesSetKey(&a, key.d, 16);
    for (int i = 0; i < 4; ++i) {
        u8 mac[16];
        WifiPart p[3] = { { msg.d, kC[i].n / 3 }, { msg.d + kC[i].n / 3, 0 }, { msg.d + kC[i].n / 3, kC[i].n - kC[i].n / 3 } };
        Wifi_AesCmac(&a, p, 3, mac);
        ck(Same(mac, Bytes(kC[i].mac)), "AES-CMAC de NIST, en trozos");
    }
    // BIP: 802.11-2012 M.9.1
    const Bytes igtk("4ea9543e09cf2b1eca66ffc58bdecbcf");
    Bytes bip("c0000000ffffffffffff020000000000020000000000090002004c10040004000000000048dfbfa7b8278872");
    Wifi_AesSetKey(&a, igtk.d, 16);
    u8 id; u64 ipn;
    ck(Wifi_BipParse(bip.d, 24, bip.n, &id, &ipn) && id == 4 && ipn == 4, "BIP: MME leido");
    ck(Wifi_BipVerify(&a, bip.d, 24, bip.n), "BIP: MIC de M.9.1");
    bip.d[1] = 0x38; ck(Wifi_BipVerify(&a, bip.d, 24, bip.n), "BIP: reintento, ahorro y mas datos no cuentan"); bip.d[1] = 0;
    int accepted = 0;
    for (u32 i = 0; i < bip.n; ++i) {
        if (i == 1 || i == 2 || i == 3 || i == 22 || i == 23) continue;     // fuera de la AAD
        bip.d[i] ^= 0x01;
        if (Wifi_BipVerify(&a, bip.d, 24, bip.n)) ++accepted;
        bip.d[i] ^= 0x01;
    }
    ck(accepted == 0, "BIP: cualquier otro cambio se nota");
    ck(!Wifi_BipParse(bip.d, 24, 41, &id, &ipn), "BIP: trama corta");
    // CCMP de una trama de gestion: M.9.2
    const Bytes tk("66ed21042f9f26d7115706e40414cf2e"),
        enc("c0400000020000000100020000000000020000000000600001000020000000001d07cafd0409bb8bafef");
    Bytes f("c0400000020000000100020000000000020000000000600000000000000000000200");
    f.n = 24 + 8 + 2 + 8;
    Wifi_AesSetKey(&a, tk.d, 16);
    ck(Wifi_CcmpEncrypt(&a, f.d, 24, 2, 1, 0) && Same(f.d, enc), "CCMP de gestion de M.9.2");
    u32 n;
    ck(Wifi_CcmpDecrypt(&a, f.d, 24, f.n, &n) && n == 2 && f.d[32] == 2 && f.d[33] == 0, "y vuelta");
}

// Hunting-and-pecking (802.11-2020, 12.4.4.2.2), solo para usar el vector J.10.
static bool PeckPwe(const u8* a, const u8* b, const char* pw, u8 pwe[64]) {
    const uECC_Curve curve = uECC_secp256r1();
    const wordcount_t n = (wordcount_t)uECC_curve_num_words(curve);
    const bool first = memcmp(a, b, 6) > 0;
    u8 key[12];
    memcpy(key, first ? a : b, 6); memcpy(key + 6, first ? b : a, 6);
    for (u8 c = 1; c < 100; ++c) {
        u8 seed[32], value[32], cand[64];
        WifiPart p[2] = { { (const u8*)pw, (u32)strlen(pw) }, { &c, 1 } };
        Wifi_HmacSha256(key, 12, p, 2, seed);
        const Bytes prime(kPrime);
        Wifi_PrfSha256(seed, 32, "SAE Hunting and Pecking", prime.d, 32, value, 32);
        if (memcmp(value, prime.d, 32) >= 0) continue;
        uECC_word_t x[8], y[8], three[8];
        uECC_vli_bytesToNative(x, value, 32);
        uECC_vli_clear(three, n); three[0] = 3;
        uECC_vli_modSquare_fast(y, x, curve);
        uECC_vli_modSub(y, y, three, uECC_curve_p(curve), n);
        uECC_vli_modMult_fast(y, y, x, curve);
        uECC_vli_modAdd(y, y, uECC_curve_b(curve), uECC_curve_p(curve), n);
        uECC_vli_mod_sqrt(y, curve);
        memcpy(cand, value, 32);
        uECC_vli_nativeToBytes(cand + 32, 32, y);
        if (!WifiP256_ValidPoint(cand)) continue;
        if ((cand[63] & 1) != (seed[31] & 1)) WifiP256_Negate(cand);
        memcpy(pwe, cand, 64);
        return true;
    }
    return false;
}

struct Fixed { u8 d[64]; int pos; };
static bool FixedRandom(void* ctx, u8* o, u32 n) {
    Fixed* f = (Fixed*)ctx;
    if (n != 32 || f->pos >= 64) return false;
    memcpy(o, f->d + f->pos, 32);
    f->pos += 32;
    return true;
}

static void TestVectors() {
    const u8 a1[6] = { 0x4D, 0x3F, 0x2F, 0xFF, 0xE3, 0x87 }, a2[6] = { 0xA5, 0xD8, 0xAA, 0x95, 0x8E, 0x3C };
    const u8 b1[6] = { 0x00, 0x09, 0x5B, 0x66, 0xEC, 0x1E }, b2[6] = { 0x00, 0x0B, 0x6B, 0xD9, 0x02, 0x46 };
    // H2E: el identificador de clave va detras de la clave, asi que se da ya unido.
    const char* joined = "mekmitasdigoatpsk4internet";
    WifiSae s;
    WifiSae_Clear(&s);
    ck(WifiSae_Begin(&s, (const u8*)"byteme", 6, (const u8*)joined, (u32)strlen(joined), b1, b2, RngFill, NULL), "empieza");
    WifiSae_Step(&s); WifiSae_Step(&s); WifiSae_Step(&s);
    ck(Same(s.pwe, Bytes(k_pwe_19_x)) && Same(s.pwe + 32, Bytes(k_pwe_19_y)), "PWE por hash-to-element del vector");

    Fixed f;
    f.pos = 0;
    memcpy(f.d, Bytes(k_local_rand).d, 32); memcpy(f.d + 32, Bytes(k_local_mask).d, 32);
    WifiSae_Clear(&s);
    WifiSae_Begin(&s, (const u8*)"byteme", 6, (const u8*)"mekmitasdigoat", 14, a1, a2, FixedRandom, &f);
    WifiSae_Step(&s); WifiSae_Step(&s); WifiSae_Step(&s);
    ck(PeckPwe(a1, a2, "mekmitasdigoat", s.pwe), "PWE del vector J.10");
    ck(WifiSae_Step(&s) == WIFI_SAE_COMMIT_READY, "commit listo");
    u8 out[WIFI_SAE_MAX_COMMIT];
    const Bytes local(k_local_commit), peer(k_peer_commit);
    ck(WifiSae_BuildCommit(&s, out, sizeof(out)) == 98 && local.n == 98 && Same(out, local), "J.10: commit");
    ck(WifiSae_RxCommit(&s, peer.d, peer.n) == WIFI_SAE_RX_OK, "J.10: commit del otro lado");
    while (s.state == WIFI_SAE_DERIVING) WifiSae_Step(&s);
    ck(s.state == WIFI_SAE_CONFIRM_READY && Same(s.kck, Bytes(k_kck)), "J.10: KCK");
    ck(Same(s.pmk, Bytes(k_pmk)) && Same(s.pmkid, Bytes(k_pmkid)), "J.10: PMK y PMKID");
}

static void Prepare(WifiSae* s, const char* pw, const u8* own, const u8* peer, const char* ssid = "casa") {
    WifiSae_Clear(s);
    WifiSae_Begin(s, (const u8*)ssid, (u32)strlen(ssid), (const u8*)pw, (u32)strlen(pw), own, peer, RngFill, NULL);
    while (s->state == WIFI_SAE_PREPARING) WifiSae_Step(s);
}
static void Derive(WifiSae* s) { while (s->state == WIFI_SAE_DERIVING) WifiSae_Step(s); }

static void TestExchange() {
    static Guarded g;
    WifiSae a, b;
    u8 ca[400], cb[400], fa[40], fb[40];
    Prepare(&a, "clave", kSta, kAp); Prepare(&b, "clave", kAp, kSta);
    ck(a.state == WIFI_SAE_COMMIT_READY && memcmp(a.pwe, b.pwe, 64) == 0, "los dos lados calculan la misma PWE");
    const u32 n = WifiSae_BuildCommit(&a, ca, sizeof(ca));
    WifiSae_BuildCommit(&b, cb, sizeof(cb));
    ck(n == 98 && WifiSae_BuildCommit(&a, ca, 97) == 0, "commit de 98 bytes; no cabe en 97");
    ck(WifiSae_BuildConfirm(&a, fa, sizeof(fa)) == 0, "sin clave no hay confirm");
    ck(WifiSae_RxCommit(&a, ca, 98) == WIFI_SAE_RX_IGNORE, "reflejo de lo propio: se ignora");
    u8 x[98];
    memcpy(x, cb, 98); memcpy(x + 2, ca + 2, 32);
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_IGNORE, "escalar reflejado");
    memcpy(x, cb, 98); x[0] = 20;
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_REJECT, "otro grupo");
    memcpy(x, cb, 98); memset(x + 2, 0, 32);
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_REJECT, "escalar 0");
    memcpy(x + 2, Bytes(kOrder).d, 32);
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_REJECT, "escalar n");
    memcpy(x, cb, 98); x[97] ^= 1;
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_REJECT, "elemento fuera de la curva");
    memcpy(x, cb, 98); memset(x + 34, 0xFF, 64);
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_REJECT, "elemento con coordenadas mayores que p");
    memcpy(x, cb, 98); memset(x + 34, 0, 64);
    ck(WifiSae_RxCommit(&a, x, 98) == WIFI_SAE_RX_REJECT, "elemento nulo");
    int bad = 0;
    for (u32 i = 0; i < 98; ++i) if (WifiSae_RxCommit(&a, g.Put(cb, i), i) != WIFI_SAE_RX_REJECT) ++bad;
    ck(bad == 0 && a.state == WIFI_SAE_COMMIT_READY, "commit cortado");

    // Token: vuelve el mismo commit con el contenedor detras.
    const u8 tok[] = { 19, 0, 255, 5, 93, 1, 2, 3, 4 };
    ck(WifiSae_RxToken(&a, tok, 8) == WIFI_SAE_RX_REJECT, "token cortado");
    const u8 tok20[] = { 20, 0, 255, 5, 93, 1, 2, 3, 4 }, raw[] = { 19, 0, 1, 2, 3, 4, 5, 6 };
    ck(WifiSae_RxToken(&a, tok20, 9) == WIFI_SAE_RX_REJECT && WifiSae_RxToken(&a, raw, 8) == WIFI_SAE_RX_REJECT, "token de otro grupo o sin contenedor");
    ck(WifiSae_RxToken(&a, g.Put(tok, 9), 9) == WIFI_SAE_RX_OK, "token");
    u8 ct[400];
    ck(WifiSae_BuildCommit(&a, ct, sizeof(ct)) == 105 && memcmp(ct, ca, 98) == 0 && memcmp(ct + 98, tok + 2, 7) == 0, "mismo commit con el token");
    u8 big[260] = { 19, 0, 255, 255, 93 };
    ck(WifiSae_RxToken(&a, g.Put(big, 259), 259) == WIFI_SAE_RX_OK && WifiSae_BuildCommit(&a, ct, sizeof(ct)) == WIFI_SAE_MAX_COMMIT, "token de 254 bytes");

    ck(WifiSae_RxCommit(&a, cb, 98) == WIFI_SAE_RX_OK && WifiSae_RxCommit(&a, cb, 98) == WIFI_SAE_RX_IGNORE, "commit valido y repetido");
    ck(WifiSae_RxCommit(&b, ca, 98) == WIFI_SAE_RX_OK, "y el otro lado");
    const u8 early[34] = { 1 };
    ck(WifiSae_RxConfirm(&a, early, 34) == WIFI_SAE_RX_IGNORE, "confirm antes de tener clave");
    Derive(&a); Derive(&b);
    ck(memcmp(a.pmk, b.pmk, 32) == 0 && memcmp(a.kck, b.kck, 32) == 0 && memcmp(a.pmkid, b.pmkid, 16) == 0, "misma PMK");
    ck(memcmp(a.pmk, a.kck, 32) != 0, "PMK y KCK distintas");
    ck(WifiSae_BuildConfirm(&a, fa, sizeof(fa)) == 34 && fa[0] == 1 && WifiSae_BuildConfirm(&b, fb, sizeof(fb)) == 34, "confirm");
    ck(WifiSae_RxConfirm(&a, g.Put(fb, 33), 33) == WIFI_SAE_RX_REJECT, "confirm cortado");
    ck(WifiSae_RxConfirm(&a, fa, 34) == WIFI_SAE_RX_REJECT, "confirm propio reflejado");
    fb[33] ^= 1; ck(WifiSae_RxConfirm(&a, fb, 34) == WIFI_SAE_RX_REJECT, "confirm alterado"); fb[33] ^= 1;
    ck(WifiSae_RxConfirm(&a, fb, 34) == WIFI_SAE_RX_OK && a.state == WIFI_SAE_ACCEPTED, "aceptado");
    ck(WifiSae_RxConfirm(&b, fa, 34) == WIFI_SAE_RX_OK, "aceptado por el otro lado");

    // Clave distinta
    Prepare(&a, "clave", kSta, kAp); Prepare(&b, "clavE", kAp, kSta);
    WifiSae_BuildCommit(&a, ca, sizeof(ca)); WifiSae_BuildCommit(&b, cb, sizeof(cb));
    WifiSae_RxCommit(&a, cb, 98); WifiSae_RxCommit(&b, ca, 98);
    Derive(&a); Derive(&b);
    WifiSae_BuildConfirm(&b, fb, sizeof(fb));
    ck(WifiSae_RxConfirm(&a, fb, 34) == WIFI_SAE_RX_REJECT, "otra clave: el confirm no cuadra");

    // Limites de entrada y fallo del generador
    u8 pw[65]; memset(pw, 0xE1, 65);
    ck(!WifiSae_Begin(&a, (const u8*)"r", 1, pw, 0, kSta, kAp, RngFill, NULL) && !WifiSae_Begin(&a, (const u8*)"r", 1, pw, 65, kSta, kAp, RngFill, NULL), "clave vacia o de 65 bytes");
    ck(WifiSae_Begin(&a, (const u8*)"r", 1, pw, 64, kSta, kAp, RngFill, NULL) && WifiSae_Begin(&a, (const u8*)"r", 1, pw, 1, kSta, kAp, RngFill, NULL), "claves de 1 y 64 bytes cualesquiera");
    ck(!WifiSae_Begin(&a, (const u8*)"r", 1, pw, 8, kSta, kSta, RngFill, NULL) && !WifiSae_Begin(&a, pw, 33, pw, 8, kSta, kAp, RngFill, NULL), "misma MAC o SSID de 33");
    WifiSae_Clear(&a);
    WifiSae_Begin(&a, (const u8*)"r", 1, pw, 8, kSta, kAp, NoRandom, NULL);
    while (a.state == WIFI_SAE_PREPARING) WifiSae_Step(&a);
    ck(a.state == WIFI_SAE_FAILED && !a.kck[0], "sin aleatorios no hay intercambio");
    // El PT se guarda y el resto se borra
    Prepare(&a, "clave", kSta, kAp);
    WifiSae_Reset(&a);
    u8 any = 0;
    for (u32 i = 0; i < 32; ++i) any |= a.rand[i] | a.mask[i] | a.kck[i] | a.pmk[i] | a.pwe[i] | a.pwe[32 + i] | a.work[i];
    ck(any == 0 && a.havePt, "al soltar: solo queda el PT");
    WifiSae_Clear(&a);
    for (u32 i = 0; i < sizeof(a); ++i) any |= ((u8*)&a)[i];
    ck(any == 0, "al borrar: nada");
}

static void TestCost() {
    WifiSae a, b;
    u8 cb[98];
    Prepare(&b, "clave", kAp, kSta);
    WifiSae_BuildCommit(&b, cb, 98);
    g_wifiP256Mults = 0;
    WifiSae_Clear(&a);
    WifiSae_Begin(&a, (const u8*)"casa", 4, (const u8*)"clave", 5, kSta, kAp, RngFill, NULL);
    int steps = 0; u32 worst = 0, before;
    while (a.state == WIFI_SAE_PREPARING) { before = g_wifiP256Mults; WifiSae_Step(&a); ++steps; if (g_wifiP256Mults - before > worst) worst = g_wifiP256Mults - before; }
    const u32 commit = g_wifiP256Mults;
    WifiSae_RxCommit(&a, cb, 98);
    while (a.state == WIFI_SAE_DERIVING) { before = g_wifiP256Mults; WifiSae_Step(&a); ++steps; if (g_wifiP256Mults - before > worst) worst = g_wifiP256Mults - before; }
    ck(commit == 2 && g_wifiP256Mults == 4 && worst == 1 && steps == 6, "4 multiplicaciones en 6 pasos, una por paso como mucho");
    printf("SAE: %d pasos, %u multiplicaciones de punto (%u antes del commit), maximo %u por paso\n", steps, g_wifiP256Mults, commit, worst);
    g_wifiP256Mults = 0;
    Prepare(&a, "clave", kSta, kAp);
    WifiSae_Reset(&a);
    WifiSae_Begin(&a, (const u8*)"casa", 4, (const u8*)"clave", 5, kSta, kAp, RngFill, NULL);
    steps = 0;
    while (a.state == WIFI_SAE_PREPARING) { WifiSae_Step(&a); ++steps; }
    ck(steps == 2, "reconexion: el PT ya estaba");
    WifiSae_Reset(&a);
    WifiSae_Begin(&a, (const u8*)"casa", 4, (const u8*)"clavf", 5, kSta, kAp, RngFill, NULL);
    ck(!a.havePt, "otra clave: PT nuevo");
}

// --- Dentro del nucleo ---------------------------------------------------------

static const u32 PMF = SOFT | WIFI_CAP_MFP;
enum { AP_WPA3, AP_MIXED, AP_WPA3_OLD, AP_PSK_PMF, AP_PSK256 };

struct SaeRig : Rig {
    WifiSae peer;
    u8 rsne3[40];
    u32 rsne3Len;
    int kind;
    u64 mgmtPn, ipn;
    std::string pass;

    SaeRig(u32 caps, int k) : Rig(WIFI_HAL_SOFTMAC, caps), kind(k), mgmtPn(0), ipn(10), pass(kPass) {
        static const u8 head[8] = { 0x30, 0, 1, 0, 0x00, 0x0F, 0xAC, 4 };
        memcpy(rsne3, head, 8);
        u8* p = rsne3 + 8;
        *p++ = 1; *p++ = 0; *p++ = 0; *p++ = 0x0F; *p++ = 0xAC; *p++ = 4;
        const bool two = k == AP_MIXED;
        *p++ = two ? 2 : 1; *p++ = 0;
        if (k == AP_MIXED || k == AP_PSK_PMF) { *p++ = 0; *p++ = 0x0F; *p++ = 0xAC; *p++ = 2; }
        if (k == AP_PSK256) { *p++ = 0; *p++ = 0x0F; *p++ = 0xAC; *p++ = 6; }
        if (k == AP_MIXED || k == AP_WPA3 || k == AP_WPA3_OLD) { *p++ = 0; *p++ = 0x0F; *p++ = 0xAC; *p++ = 8; }
        *p++ = k == AP_MIXED ? 0x80 : 0xC0; *p++ = 0;
        rsne3Len = (u32)(p - rsne3);
        rsne3[1] = (u8)(rsne3Len - 2);
        ap.Init(kAp, kSta, g_pmk, rsne3, rsne3Len);
        ap.igtkIndex = 4;
        memset(ap.igtk, 0x77, 16);
        ap.ipn[0] = 9;
        WifiSae_Clear(&peer);
    }
    Frame BeaconSae() {
        Frame f = Beacon(kAp, "casa", 0, 6, rsne3, rsne3Len);
        if (kind == AP_WPA3 || kind == AP_MIXED) { const u8 x = 0x20; Ie(f, 244, &x, 1); }
        return f;
    }
    WifiResult Go(u8 policy = WIFI_POLICY_AUTO) {
        Send(BeaconSae());
        WifiConnectParams p;
        memset(&p, 0, sizeof(p));
        p.ssid = (const u8*)"casa"; p.ssidLen = 4;
        p.pass = pass.data(); p.passLen = (u32)pass.size(); p.policy = policy;
        const WifiResult r = WifiCore_Connect(&c, &p, now);
        for (int i = 0; i < 60 && c.state == WIFI_ST_KEY; ++i) Tick(10);
        return r;
    }
    void Auth(u16 step, u16 status, const u8* body, u32 n) {
        u8 b[400];
        WbPutLe16(b, 3); WbPutLe16(b + 2, step); WbPutLe16(b + 4, status);
        if (n) memcpy(b + 6, body, n);
        Send(Mgmt(0xB0, b, 6 + n));
    }
    const Frame& Last() { return f.mgmt.back(); }
    // El AP contesta al commit que ya se envio.
    void PeerCommit(const char* pw) {
        Prepare(&peer, pw, kAp, kSta);
        u8 x[400];
        WifiSae_BuildCommit(&peer, x, sizeof(x));
        WifiSae_RxCommit(&peer, &Last()[30], 98);
        Derive(&peer);
        Auth(1, WIFI_SAE_STATUS_H2E, x, 98);
    }
    bool Sae(const char* pw = kPass) {
        const Frame& cm = Last();
        if (cm[0] != 0xB0 || cm[24] != 3 || cm[26] != 1 || cm[28] != 126 || cm.size() != 30 + 98) return false;
        PeerCommit(pw);
        Tick(20);
        const Frame& cf = Last();
        if (cf[26] != 2 || cf[28] != 0 || cf.size() != 30 + 34) return false;
        if (WifiSae_RxConfirm(&peer, &cf[30], 34) != WIFI_SAE_RX_OK) return false;
        u8 x[40];
        WifiSae_BuildConfirm(&peer, x, sizeof(x));
        Auth(2, 0, x, 34);
        memcpy(ap.pmk, peer.pmk, 32);
        ap.akm = WIFI_AKM_SAE;
        ap.rsnxe[0] = 244; ap.rsnxe[1] = 1; ap.rsnxe[2] = 0x20; ap.rsnxeLen = 3;
        return c.state == WIFI_ST_ASSOC;
    }
    // La RSNE y la RSNXE que la estacion puso en la asociacion.
    Frame OwnIes() {
        const Frame& a = Last();
        Frame out;
        WifiElemIter it;
        WifiElem_Begin(&it, &a[28], (u32)a.size() - 28);
        while (WifiElem_Next(&it)) if (it.id == 48 || it.id == 244) Add(out, it.body - 2, it.len + 2u);
        return out;
    }
    bool Keys() {
        const Frame ies = OwnIes();
        AssocOk();
        u8 m[512]; u32 n;
        Eapol(m, ap.M1(m));
        if (f.data.empty()) return false;
        const u8* e = LastEapol(&n);
        if (!ap.TakeM2(e, n, &ies[0], (u32)ies.size())) return false;
        Eapol(m, ap.M3(m));
        e = LastEapol(&n);
        return ap.TakeReply(e, n, 0x030A) && c.state == WIFI_ST_CONNECTED;
    }
    bool Up() { return Go() == WIFI_OK && c.state == WIFI_ST_AUTH && Sae() && Keys(); }
    // Trama de gestion dirigida y cifrada por el AP.
    void Secret(u8 fc, const u8* b, u32 n, u64 pn = 0, bool hw = false) {
        Frame x = Mgmt(fc, NULL, 0);
        x[1] |= 0x40;
        x.resize(24 + 8 + n + 8);
        memcpy(&x[32], b, n);
        WifiAes a;
        Wifi_AesSetKey(&a, ap.ptk + 32, 16);
        const u64 use = pn ? pn : ++mgmtPn;
        if (hw) { Wifi_CcmpHeader(&x[24], use, 0); x.resize(32 + n); }
        else Wifi_CcmpEncrypt(&a, &x[0], 24, n, use, 0);
        Send(x, 0, 6, hw ? WIFI_RX_DECRYPTED : 0);
    }
    void Group(u8 fc, const u8* b, u32 n, u64 pn, bool good = true) {
        Frame x;
        Mac(x, fc, 0, kAll, kAp, kAp, ++seq);
        Add(x, b, n);
        u8 mme[18] = { 76, 16, 4, 0 };
        for (int i = 0; i < 6; ++i) mme[4 + i] = (u8)(pn >> (8 * i));
        Add(x, mme, 18);
        WifiAes a;
        Wifi_AesSetKey(&a, ap.igtk, 16);
        WifiPart p[3] = { { &x[0], 2 }, { &x[4], 18 }, { &x[24], n + 18 } };
        u8 mic[16];
        Wifi_AesCmac(&a, p, 3, mic);
        memcpy(&x[x.size() - 8], mic, 8);
        if (!good) x[x.size() - 1] ^= 1;
        Send(x);
    }
    // Descifra con la TK del AP lo ultimo que envio la estacion.
    bool OpenLast(u8 fc, u8* body, u32* n) {
        Frame x = Last();
        if (x[0] != fc || !(x[1] & 0x40)) return false;
        WifiAes a;
        Wifi_AesSetKey(&a, ap.ptk + 32, 16);
        if (!Wifi_CcmpDecrypt(&a, &x[0], 24, (u32)x.size(), n)) return false;
        memcpy(body, &x[32], *n);
        return true;
    }
};

static void TestChoice() {
    WifiSecChoice o;
    WifiBss b;
    WifiRxInfo rx = Rx(0, 6);
    static const struct { int kind; u32 caps; u8 policy; WifiSecurity sec; u8 akm; bool mfp; const char* what; } kT[] = {
        { AP_WPA3,     PMF,  0, WIFI_SEC_WPA3_SAE, 8, true, "WPA3" },
        { AP_WPA3,     SOFT, 0, WIFI_SEC_UNSUP_WPA3_ONLY, 0, false, "WPA3 con un adaptador sin PMF" },
        { AP_WPA3,     PMF,  1, WIFI_SEC_UNSUP_POLICY, 0, false, "WPA2 fijado y red solo WPA3" },
        { AP_WPA3_OLD, PMF,  0, WIFI_SEC_UNSUP_WPA3_NO_H2E, 0, false, "WPA3 sin H2E" },
        { AP_MIXED,    PMF,  0, WIFI_SEC_WPA3_SAE, 8, true, "mixta: WPA3" },
        { AP_MIXED,    SOFT, 0, WIFI_SEC_WPA2_PSK, 2, false, "mixta sin PMF: WPA2" },
        { AP_MIXED,    PMF,  1, WIFI_SEC_WPA2_PSK, 2, false, "mixta con WPA2 fijado" },
        { AP_MIXED,    SOFT, 2, WIFI_SEC_UNSUP_WPA3_ONLY, 0, false, "mixta con WPA3 fijado y sin PMF: no baja" },
        { AP_PSK_PMF,  PMF,  0, WIFI_SEC_WPA2_PSK, 2, true, "WPA2 con PMF obligatorio" },
        { AP_PSK_PMF,  SOFT, 0, WIFI_SEC_UNSUP_PMF_REQUIRED, 0, false, "PMF obligatorio sin PMF" },
        { AP_PSK_PMF,  PMF,  2, WIFI_SEC_UNSUP_POLICY, 0, false, "WPA3 fijado y red WPA2: no baja" },
        { AP_PSK256,   PMF,  0, WIFI_SEC_WPA2_PSK, 6, true, "PSK-SHA256" },
        { AP_PSK256,   SOFT, 0, WIFI_SEC_UNSUP_AKM, 0, false, "PSK-SHA256 sin PMF" }
    };
    for (int i = 0; i < (int)(sizeof(kT) / sizeof(kT[0])); ++i) {
        SaeRig r(kT[i].caps, kT[i].kind);
        Frame f = r.BeaconSae();
        ck(Wifi_ParseBeacon(&f[0], (u32)f.size(), &rx, &b), "beacon");
        Wifi_ChooseSecurity(&b, kT[i].caps, kT[i].policy, true, &o);
        ck(o.sec == kT[i].sec && o.akm == kT[i].akm && o.mfp == kT[i].mfp, kT[i].what);
    }
    SaeRig r(PMF, AP_MIXED);
    Frame f = r.BeaconSae();
    f.resize(f.size() - 3);     // sin RSNXE
    Wifi_ParseBeacon(&f[0], (u32)f.size(), &rx, &b);
    Wifi_ChooseSecurity(&b, PMF, 0, true, &o);
    ck(o.sec == WIFI_SEC_WPA2_PSK && !o.mfp, "mixta sin H2E: WPA2 en automatico");
    Wifi_ChooseSecurity(&b, PMF, 2, true, &o);
    ck(o.sec == WIFI_SEC_UNSUP_WPA3_NO_H2E, "y con WPA3 fijado, no");
    ck(Wifi_NetSecurity(&b) == WIFI_NET_WPA2_WPA3, "lo que se ensena en la lista");
    // Otro cifrado de gestion de grupo (BIP-GMAC-256, 00-0F-AC:12): no se puede.
    u8 body[64] = { 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 4, 1, 0, 0, 0x0F, 0xAC, 8, 0xC0, 0, 0, 0, 0, 0x0F, 0xAC, 12 };
    WifiRsnInfo info;
    Wifi_ParseRsn(body, 26, &info);
    ck(info.valid && !info.groupMgmtOk, "BIP-GMAC-256");
    body[25] = 6; Wifi_ParseRsn(body, 26, &info);
    ck(info.valid && info.groupMgmtOk, "BIP-CMAC-128");
}

static void TestJoinWpa3(u32 extra) {
    SaeRig r(PMF | extra, AP_WPA3);
    const bool hw = (extra & WIFI_CAP_HW_CCMP) != 0, hwMgmt = (extra & WIFI_CAP_HW_MGMT) != 0;
    ck(r.Up(), "WPA3: conectado");
    ck(r.c.mfp && r.c.akm == 8, "con PMF");
    const Frame ies = r.OwnIes();
    ck(ies.size() == 31 && ies[19] == 8 && ies[20] == 0xC0 && ies[28] == 244 && ies[30] == 0x20, "RSNE con SAE y PMF, y RSNXE con H2E");
    if (hw) ck(r.f.keys.size() == (hwMgmt ? 3u : 2u) && (!hwMgmt || (r.f.keys[2].type == WIFI_KEY_IGTK && r.f.keys[2].index == 4)), "la IGTK solo al chip que la necesita");
    u8 z = 0;
    for (u32 i = 0; i < 32; ++i) z |= r.c.sae.kck[i] | r.c.sae.pmk[i] | r.c.sae.rand[i] | r.c.sae.pwe[i];
    ck(z == 0, "nada de SAE queda en memoria tras conectar");
    // Datos
    u8 e[60] = { 0 };
    memcpy(e, kPc, 6); memcpy(e + 6, kSta, 6); e[12] = 8;
    ck(WifiCore_SendEthernet(&r.c, e, 60, r.now), "envia datos");
    const bool hostIv = (extra & WIFI_CAP_MFP_HOST_IV) != 0;
    ck(((r.f.dataFlags.back() & WIFI_TX_HOST_IV) != 0) == hostIv, "quien pone el contador");
    const bool ivInFrame = !hw || !(extra & WIFI_CAP_HW_CCMP_IV) || hostIv;
    if (ivInFrame) ck(r.f.data.back()[26] == 1 && (r.f.data.back()[29] & 0x20), "contador de datos: 1");

    // SA Query del AP
    const u8 query[4] = { 8, 0, 0x34, 0x12 };
    const size_t before = r.f.mgmt.size();
    r.Send(r.Mgmt(0xD0, query, 4));
    ck(r.f.mgmt.size() == before && r.c.stats.mgmtRejected == 1, "consulta en claro: ni caso");
    r.Secret(0xD0, query, 4, 0, hw);
    ck(r.f.mgmt.size() == before + 1, "consulta cifrada: contesta");
    u8 b[64]; u32 n;
    if (hwMgmt) ck((r.Last()[1] & 0x40) && r.Last().size() == 28 && r.Last()[25] == 1 && r.Last()[26] == 0x34, "la cifra el chip");
    else {
        ck(r.OpenLast(0xD0, b, &n) && n == 4 && b[1] == 1 && b[2] == 0x34 && b[3] == 0x12, "respuesta cifrada");
        ck(r.Last()[24] == (ivInFrame ? 2 : 1), "con el mismo contador que los datos");
    }
    r.Secret(0xD0, query, 4, 1, hw);
    ck(r.f.mgmt.size() == before + 1, "repetida: descartada");

    // Desconexion falsa
    const u8 why3[2] = { 3, 0 }, why7[2] = { 7, 0 };
    r.Send(r.Mgmt(0xC0, why3, 2));
    r.Send(r.Mgmt(0xA0, why3, 2));
    ck(r.c.state == WIFI_ST_CONNECTED && !r.c.saActive, "desautenticacion en claro: ignorada");
    { Frame x; Mac(x, 0xC0, 0, kAll, kAp, kAp, 77); Add(x, why3, 2); r.Send(x); }
    r.Group(0xC0, why3, 2, 11, false);
    r.Group(0xC0, why3, 2, 9);
    ck(r.c.state == WIFI_ST_CONNECTED, "de grupo sin MME, con MIC malo o repetida: ignoradas");
    r.Send(r.Mgmt(0xC0, why7, 2));
    ck(r.c.saActive && r.c.state == WIFI_ST_CONNECTED, "motivo 7: pregunta al AP");
    u16 id;
    if (hwMgmt) id = WbLe16(&r.Last()[26]);
    else { ck(r.OpenLast(0xD0, b, &n) && b[1] == 0, "consulta cifrada"); id = WbLe16(b + 2); }
    u8 answer[4] = { 8, 1, (u8)(id + 1), (u8)(id >> 8) };
    r.Secret(0xD0, answer, 4, 0, hw);
    ck(r.c.saActive, "respuesta de otra consulta: no vale");
    answer[2] = (u8)id;
    r.Secret(0xD0, answer, 4, 0, hw);
    r.Tick(2000);
    ck(!r.c.saActive && r.c.state == WIFI_ST_CONNECTED, "el AP contesta: sigue conectado");
    r.Send(r.Mgmt(0xC0, why7, 2));
    ck(!r.c.saActive, "no se repite la consulta sin parar");
    // Desconexion de verdad: cifrada, o de grupo con BIP
    r.Group(0xC0, why3, 2, 12);
    ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_DEAUTH, "desautenticacion de grupo con BIP");
}

static void TestLeave() {
    SaeRig r(PMF, AP_WPA3);
    ck(r.Up(), "conectado");
    const u8 why3[2] = { 3, 0 }, why7[2] = { 7, 0 };
    r.Send(r.Mgmt(0xC0, why7, 2));
    const size_t m = r.f.mgmt.size();
    r.Send(r.BeaconSae());
    r.Tick(1100);
    ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_SA_QUERY, "sin respuesta en 1 s: desconecta");
    ck(r.f.mgmt.size() - m == 5, "4 repeticiones y la despedida");
    u8 b[64]; u32 n;
    ck(r.OpenLast(0xC0, b, &n) && n == 2, "despedida cifrada");
    SaeRig s(PMF, AP_WPA3);
    s.Up();
    s.Secret(0xC0, why3, 2);
    ck(s.c.state == WIFI_ST_IDLE && s.c.lastReason == WIFI_REASON_DEAUTH, "desautenticacion cifrada");
    // Vuelta a conectar: con otra clave de sesion, y sin recalcular el PT
    s.f.data.clear();
    s.ap.replay = 0; s.mgmtPn = 0;
    ck(s.Up(), "otra vez");
}

static void TestSaeFailures() {
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        const Frame first = r.Last();
        const size_t m = r.f.mgmt.size();
        r.Tick(1050);
        ck(r.f.mgmt.size() == m + 1 && r.Last().size() == first.size() && memcmp(&r.Last()[30], &first[30], 98) == 0, "sin respuesta: repite el mismo commit");
        r.Tick(3000);
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_AUTH_TIMEOUT, "y acaba");
    }
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        r.PeerCommit("otra clave");
        r.Tick(20);
        r.Auth(2, 15, NULL, 0);
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_WRONG_KEY && r.c.lastStatus == 15, "clave mala: estado 15");
    }
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        r.PeerCommit("otra clave");
        r.Tick(4000);
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_WRONG_KEY, "clave mala: el AP se calla");
    }
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        r.PeerCommit("otra clave");
        u8 x[40];
        WifiSae_BuildConfirm(&r.peer, x, sizeof(x));
        r.Auth(2, 0, x, 34);            // antes de que acabemos de calcular
        ck(r.c.state == WIFI_ST_AUTH && r.c.saeEarlySet, "confirm adelantado: se guarda");
        r.Tick(20);
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_WRONG_KEY, "y se comprueba despues");
    }
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        r.Auth(1, 0, &r.Last()[30], 98);
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_SAE_FAILED, "AP que contesta sin H2E");
    }
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        r.Auth(1, 77, NULL, 0);
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_SAE_FAILED && r.c.lastStatus == 77, "grupo rechazado");
    }
    {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        const u8 tok[] = { 19, 0, 255, 4, 93, 7, 8, 9 };
        r.Auth(1, 76, tok, sizeof(tok));
        ck(r.c.state == WIFI_ST_AUTH && r.Last().size() == 30 + 98 + 6 && r.Last()[30 + 98 + 3] == 7, "token: reenvia el commit con el");
        for (int i = 0; i < 3; ++i) r.Auth(1, 76, tok, sizeof(tok));
        ck(r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_SAE_FAILED, "tokens sin fin: se deja");
    }
    {   // M3 sin la RSNXE: alguien la quito del saludo o del beacon
        SaeRig r(PMF, AP_WPA3);
        r.Go(); r.Sae();
        r.ap.rsnxeLen = 0;
        ck(!r.Keys() && r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_HANDSHAKE_FAILED, "RSNXE distinta: no conecta");
    }
    {   // Clave que solo vale para SAE
        SaeRig r(PMF, AP_WPA3);
        r.pass = "corta";
        ck(r.Go() == WIFI_OK && r.Sae("corta") && r.Keys(), "WPA3 con clave de 5 caracteres");
        SaeRig m(PMF, AP_PSK_PMF);
        m.pass = "corta";
        ck(m.Go() == WIFI_ERR_KEY_FORMAT, "WPA2 con esa clave: formato");
        SaeRig x(PMF, AP_MIXED);
        x.pass.assign(64, 'a');
        ck(x.Go() == WIFI_OK && x.c.akm == 2, "PSK en hexadecimal: WPA2 en automatico");
        SaeRig y(PMF, AP_MIXED);
        ck(y.Go(WIFI_POLICY_WPA2) == WIFI_OK && y.c.akm == 2 && !y.c.mfp, "WPA2 fijado");
        SaeRig w(SOFT, AP_MIXED);
        ck(w.Go(WIFI_POLICY_WPA3) == WIFI_ERR_SECURITY, "WPA3 fijado: no baja a WPA2");
    }
}

static void TestPskPmf(int kind) {
    SaeRig r(PMF, kind);
    ck(r.Go() == WIFI_OK && r.c.state == WIFI_ST_AUTH, "WPA2 con PMF obligatorio");
    r.AuthOk();
    r.ap.akm = kind == AP_PSK256 ? WIFI_AKM_PSK_SHA256 : WIFI_AKM_PSK;
    ck(r.Keys() && r.c.mfp, "conectado con PMF");
    const u8 why3[2] = { 3, 0 };
    r.Send(r.Mgmt(0xC0, why3, 2));
    ck(r.c.state == WIFI_ST_CONNECTED, "desautenticacion en claro: ignorada");
    // Renovacion de la GTK con otra IGTK
    u8 m[512];
    memset(r.ap.gtk, 0x62, 16); r.ap.gtkIndex = 2; memset(r.ap.igtk, 0x78, 16); r.ap.igtkIndex = 5;
    r.Eapol(m, r.ap.G1(m), r.ap.ptk + 32);
    ck(r.c.igtk[1].set, "IGTK nueva en el indice 5");
}

// Tramas al azar con el enlace WPA3 en marcha y a medias.
static void TestHostile() {
    Rng rnd(99);
    int crashes = 0;
    for (int phase = 0; phase < 3; ++phase) {
        SaeRig r(PMF, AP_WPA3);
        r.Go();
        if (phase > 0) r.Sae();
        if (phase > 1) r.Keys();
        for (int i = 0; i < 6000; ++i) {
            static const u8 fcs[] = { 0xB0, 0xC0, 0xA0, 0xD0, 0x10, 0x80 };
            Frame x;
            Mac(x, fcs[rnd.Next() % 6], (u8)((rnd.Next() & 3) ? 0 : 0x40), (rnd.Next() & 1) ? kSta : kAll, kAp, kAp, (u16)i);
            const u32 n = rnd.Next() % 160;
            for (u32 k = 0; k < n; ++k) Add8(x, k < 6 ? rnd.Next() % 9 : rnd.Next() >> 9);
            r.Send(x, 0, 6, (rnd.Next() & 7) ? 0 : WIFI_RX_DECRYPTED);
            if ((i & 15) == 0) r.Tick(10);
            if (r.c.state == WIFI_ST_IDLE && r.c.lastReason == WIFI_REASON_NONE) ++crashes;
        }
        if (phase == 2) ck(r.c.lastReason != WIFI_REASON_WRONG_KEY, "conectado: nada de fuera cambia la clave");
    }
    ck(crashes == 0, "tramas al azar");
}

int main() {
    LARGE_INTEGER hz, t0, t1;
    QueryPerformanceFrequency(&hz);
    WifiSupp_BuildRsne(g_rsne, 22);
    WifiPbkdf2 j;
    Wifi_Pbkdf2Begin(&j, (const u8*)kPass, (u32)strlen(kPass), (const u8*)"casa", 4, 4096, 32);
    while (!Wifi_Pbkdf2Step(&j, 1000)) {}
    memcpy(g_pmk, j.out, 32);
    TestCurve();
    TestCrypto();
    TestVectors();
    TestExchange();
    TestCost();
    TestChoice();
    TestJoinWpa3(0);
    TestJoinWpa3(WIFI_CAP_HW_CCMP);
    TestJoinWpa3(WIFI_CAP_HW_CCMP | WIFI_CAP_HW_CCMP_IV | WIFI_CAP_MFP_HOST_IV);
    TestJoinWpa3(WIFI_CAP_HW_CCMP | WIFI_CAP_HW_CCMP_IV | WIFI_CAP_HW_MGMT);
    TestLeave();
    TestSaeFailures();
    TestPskPmf(AP_PSK_PMF);
    TestPskPmf(AP_PSK256);
    TestHostile();
    u8 k[32], o[64];
    RngFill(NULL, k, 32);
    k[0] &= 0x7F;
    QueryPerformanceCounter(&t0);
    for (int i = 0; i < 20; ++i) WifiP256_Mul(k, kGen, o);
    QueryPerformanceCounter(&t1);
    printf("En este PC, una multiplicacion: %.2f ms\n", (t1.QuadPart - t0.QuadPart) * 50.0 / hz.QuadPart);
    printf("test_wifi_sae: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
