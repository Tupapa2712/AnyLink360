// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W3: criptografia (src/wifi/wifi_crypto.cpp) contra vectores publicados.
//  - SHA-1: FIPS 180-4 / RFC 3174. HMAC-SHA1: RFC 2202.
//  - PRF: IEEE 802.11 anexo J (PRF), y PBKDF2 con frase: IEEE 802.11 anexo J
//    (PSK). Los dos, copiados de src/crypto/crypto_module_tests.c de hostap.
//  - PBKDF2: RFC 6070. AES: FIPS 197, apendice C. Key wrap: RFC 3394.
//  - CCM: RFC 3610, vector 1. CCMP: ver wifi_vectors.h.
#include "wifi_test_util.h"
#include "wifi_vectors.h"
#include "../../src/wifi/wifi_crypto.h"

static const u8* S(const char* s) { return reinterpret_cast<const u8*>(s); }

static void Sha1Of(const u8* d, u32 n, u32 step, u8 out[20]) {
    WifiSha1 s;
    Wifi_Sha1Init(&s);
    for (u32 i = 0; i < n; i += step) Wifi_Sha1Update(&s, d + i, n - i < step ? n - i : step);
    Wifi_Sha1Final(&s, out);
}

static void TestSha1() {
    u8 out[20];
    Sha1Of(S("abc"), 3, 3, out);
    ck(Same(out, Bytes("a9993e364706816aba3e25717850c26c9cd0d89d")), "SHA-1 abc");
    const char* two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    for (u32 step = 1; step <= 56; step += 11) {
        Sha1Of(S(two), 56, step, out);
        ck(Same(out, Bytes("84983e441c3bd26ebaae4aa1f95129e5e54670f1")), "SHA-1 de dos bloques, a trozos");
    }
    static u8 a[1000000];
    memset(a, 'a', sizeof(a));
    Sha1Of(a, sizeof(a), 999, out);
    ck(Same(out, Bytes("34aa973cd4c4daa4f61eeb2bdbad27316534016f")), "SHA-1 de un millon de a");
}

static void TestHmac() {
    u8 out[20];
    Bytes k("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b");
    Wifi_HmacSha1(k.d, k.n, S("Hi There"), 8, out);
    ck(Same(out, Bytes("b617318655057264e28bc0b6fb378c8ef146be00")), "RFC 2202 caso 1");
    Wifi_HmacSha1(S("Jefe"), 4, S("what do ya want for nothing?"), 28, out);
    ck(Same(out, Bytes("effcdf6ae5eb2fa2d27416d5f184df9c259a7c79")), "RFC 2202 caso 2");
    u8 big[80];
    memset(big, 0xAA, sizeof(big));
    Wifi_HmacSha1(big, 80, S("Test Using Larger Than Block-Size Key - Hash Key First"), 54, out);
    ck(Same(out, Bytes("aa4ae5e15272d00e95705637ce8a3b55ed402112")), "RFC 2202 caso 6");
}

static void TestPrf() {
    u8 out[64];
    Bytes k0("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b");
    Wifi_PrfSha1(k0.d, k0.n, "prefix", S("Hi There"), 8, out, 64);
    ck(Same(out, Bytes("bcd4c650b30b9684951829e0d75f9d54b862175ed9f00606e17d8da35402ffee"
                       "75df78c3d31e0f889f012120c0862beb67753e7439ae242edb8373698356cf5a")), "PRF, anexo J, 1");
    Wifi_PrfSha1(S("Jefe"), 4, "prefix", S("what do ya want for nothing?"), 28, out, 64);
    ck(Same(out, Bytes("51f4de5b33f249adf81aeb713a3c20f4fe631446fabdfa58244759ae58ef9009"
                       "a99abf4eac2ca5fa87e692c440eb40023e7babb206d61de7b92f41529092b8fc")), "PRF, anexo J, 2");
    u8 k2[20], d2[50];
    memset(k2, 0xAA, 20);
    memset(d2, 0xDD, 50);
    Wifi_PrfSha1(k2, 20, "prefix", d2, 50, out, 64);
    ck(Same(out, Bytes("e1ac546ec4cb636f9976487be5c86be17a0252ca5d8d8df12cfb0473525249ce"
                       "9dd8d177ead710bc9b590547239107aef7b4abd43d87f0a68f1cbd9e2b6f7607")), "PRF, anexo J, 3");
}

static bool Pbkdf(const char* p, const char* s, u32 iter, u32 budget, const char* expect) {
    WifiPbkdf2 j;
    Bytes e(expect);
    if (!Wifi_Pbkdf2Begin(&j, S(p), (u32)strlen(p), S(s), (u32)strlen(s), iter, e.n)) return false;
    int steps = 0;
    while (!Wifi_Pbkdf2Step(&j, budget)) if (++steps > 100000) return false;
    WifiPbkdf2 zero;
    memset(&zero, 0, sizeof(zero));
    return Same(j.out, e) && memcmp(&j.keyed, &zero.keyed, sizeof(j.keyed)) == 0 && memcmp(j.u, zero.u, 20) == 0;
}

static void TestPbkdf2() {
    ck(Pbkdf("password", "salt", 1, 1, "0c60c80f961f0e71f3a9b524af6012062fe037a6"), "RFC 6070, 1 iteracion");
    ck(Pbkdf("password", "salt", 2, 1, "ea6c014dc72d6f8ccd1ed92ace1d41f0d8de8957"), "RFC 6070, 2 iteraciones");
    ck(Pbkdf("password", "salt", 4096, 256, "4b007901b765489abead49d926f721d065a429c1"), "RFC 6070, 4096");
    ck(Pbkdf("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 1000,
             "3d2eec4fe41c849b80c8d83662c0e44a8b291a964cf2f07038"), "RFC 6070, salida de 25 bytes");
    const char* v1 = "f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e";
    ck(Pbkdf("password", "IEEE", 4096, 256, v1), "PSK, anexo J: password / IEEE");
    ck(Pbkdf("password", "IEEE", 4096, 1, v1) && Pbkdf("password", "IEEE", 4096, 1000000, v1), "igual a trozos o de una vez");
    ck(Pbkdf("ThisIsAPassword", "ThisIsASSID", 4096, 77,
             "0dc0d6eb90555ed6419756b9a15ec3e3209b63df707dd508d14581f8982721af"), "PSK, anexo J: ThisIsAPassword");
    ck(Pbkdf("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ", 4096, 256,
             "becb93866bb8c3832cb777c2f559807c8c59afcb6eae734885001300a981cc62"), "PSK, anexo J: 32 a / 32 Z");
}

static void TestAes() {
    WifiAes a;
    u8 out[16];
    const Bytes key("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    const Bytes pt("00112233445566778899aabbccddeeff");
    const char* ct[3] = { "69c4e0d86a7b0430d8cdb78070b4c55a", "dda97ca4864cdfe06eaf70a0ec0d7191",
                          "8ea2b7ca516745bfeafc49904b496089" };
    for (u32 i = 0; i < 3; ++i) {
        ck(Wifi_AesSetKey(&a, key.d, 16 + 8 * i), "clave AES");
        Wifi_AesEncrypt(&a, pt.d, out);
        ck(Same(out, Bytes(ct[i])), "FIPS 197, cifrar");
        Wifi_AesDecrypt(&a, out, out);
        ck(Same(out, pt), "FIPS 197, descifrar");
    }
    ck(!Wifi_AesSetKey(&a, key.d, 15), "longitud de clave no valida");
}

static void TestKeyWrap() {
    const Bytes kek("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f");
    const Bytes data("00112233445566778899aabbccddeeff000102030405060708090a0b0c0d0e0f");
    static const struct { u32 kek, len; const char* out; } v[6] = {
        { 16, 16, "1fa68b0a8112b447aef34bd8fb5a7b829d3e862371d2cfe5" },
        { 24, 16, "96778b25ae6ca435f92b5b97c050aed2468ab8a17ad84e5d" },
        { 32, 16, "64e8c3f9ce0f5ba263e9777905818a2a93c8191e7d6e8ae7" },
        { 24, 24, "031d33264e15d33268f24ec260743edce1c6c7ddee725a936ba814915c6762d2" },
        { 32, 24, "a8f9bc1612c68b3ff6e6f4fbe30e71e4769c8b80a32cb8958cd5d17d6b254da1" },
        { 32, 32, "28c9f404c4b810f4cbccb35cfb87f8263f5786e2d80ed326cbc7f0e71a99f43bfb988b9b7a02dd21" },
    };
    u8 out[64];
    for (int i = 0; i < 6; ++i) {
        const Bytes e(v[i].out);
        ck(Wifi_KeyWrap(kek.d, v[i].kek, data.d, v[i].len, out) && Same(out, e), "RFC 3394, envolver");
        ck(Wifi_KeyUnwrap(kek.d, v[i].kek, e.d, e.n, out) && memcmp(out, data.d, v[i].len) == 0, "RFC 3394, desenvolver");
        Bytes bad = e;
        bad.d[e.n - 1] ^= 1;
        u8 any = 0;
        ck(!Wifi_KeyUnwrap(kek.d, v[i].kek, bad.d, bad.n, out), "alterado: se rechaza");
        for (u32 k = 0; k < v[i].len; ++k) any |= out[k];
        ck(any == 0, "alterado: no deja datos");
    }
    ck(!Wifi_KeyUnwrap(kek.d, 16, data.d, 16, out) && !Wifi_KeyUnwrap(kek.d, 16, data.d, 25, out), "longitudes no validas");
}

static void TestCcm() {
    // RFC 3610, vector 1: 8 bytes de cabecera en claro, 23 de datos, M=8.
    const Bytes key("c0c1c2c3c4c5c6c7c8c9cacbcccdcecf"), nonce("00000003020100a0a1a2a3a4a5");
    Bytes p("000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e");
    const Bytes plain = p;
    WifiAes a;
    Wifi_AesSetKey(&a, key.d, 16);
    ck(Wifi_CcmEncrypt(&a, nonce.d, p.d, 8, p.d + 8, 23, p.d + 31), "CCM");
    ck(Same(p.d, Bytes("0001020304050607588c979a61c663d2f066d0c2c0f989806d5f6b61dac38417e8d12cfdf926e0")),
       "RFC 3610, vector 1");
    ck(Wifi_CcmDecrypt(&a, nonce.d, p.d, 8, p.d + 8, 23, p.d + 31) && Same(p.d, plain), "RFC 3610, descifrar");
}

static void Ccmp(const char* key, const char* plain, const char* enc, u32 hdr, u64 pn, u8 keyId, const char* what) {
    const Bytes k(key), p(plain), e(enc);
    WifiAes a;
    Wifi_AesSetKey(&a, k.d, 16);
    Bytes f;
    const u32 body = p.n - hdr;
    memcpy(f.d, p.d, hdr);
    memcpy(f.d + hdr + 8, p.d + hdr, body);
    ck(Wifi_CcmpEncrypt(&a, f.d, hdr, body, pn, keyId) && Same(f.d, e) && e.n == p.n + 16, what);
    u64 gotPn = 0;
    u8 gotKey = 9;
    ck(Wifi_CcmpParseHeader(e.d + hdr, &gotPn, &gotKey) && gotPn == pn && gotKey == keyId, "cabecera CCMP");
    u32 n = 0;
    Bytes d = e;
    ck(Wifi_CcmpDecrypt(&a, d.d, hdr, e.n, &n) && n == body && memcmp(d.d + hdr + 8, p.d + hdr, n) == 0, "CCMP, descifrar");
    // Cualquier byte protegido alterado se rechaza (duracion y numero de secuencia no lo estan).
    int accepted = 0;
    for (u32 i = 0; i < e.n; ++i) {
        if (i == 2 || i == 3 || i == 23 || i == hdr + 2) continue;
        d = e;
        d.d[i] ^= (i == 1) ? 0x04 : (i == 22 ? 0x01 : (i == hdr + 3 ? 0x20 : 0x01));
        if (i == 0) d.d[0] = static_cast<u8>(e.d[0] ^ 0x80);
        if (hdr == 26 && i == 25) continue;
        if (Wifi_CcmpDecrypt(&a, d.d, hdr, e.n, &n)) { ++accepted; printf("  byte %u aceptado\n", i); }
    }
    ck(accepted == 0, "CCMP, alterado: se rechaza");
    int shorter = 0;
    Guarded g;
    for (u32 len = hdr; len < e.n; ++len) if (Wifi_CcmpDecrypt(&a, g.Put(e.d, len), hdr, len, &n)) ++shorter;
    ck(shorter == 0, "CCMP, truncado: se rechaza");
}

static void TestCcmp() {
    Ccmp(kCcmp1Key, kCcmp1Plaintext, kCcmp1Encrypted, 24, 199027030681356ull, 0, "CCMP, vector 1 (anexo J)");
    Ccmp(kCcmp2Key, kCcmp2Plaintext, kCcmp2Encrypted, 24, 54923164817386ull, 2, "CCMP, vector 2 (D7.0)");
    Ccmp(kCcmp6Key, kCcmp6Plaintext, kCcmp6Encrypted, 26, 118205765159305ull, 1, "CCMP, vector 6 (D7.0, QoS)");
    Ccmp(kCcmp7Key, kCcmp7Plaintext, kCcmp7Encrypted, 24, 104368786630435ull, 3, "CCMP, vector 7 (D7.0)");
}

static void TestBytes() {
    // Los campos se leen igual en cualquier alineacion.
    u8 b[16];
    int bad = 0;
    for (u32 off = 0; off < 8; ++off) {
        memset(b, 0, sizeof(b));
        b[off] = 0x12; b[off + 1] = 0x34; b[off + 2] = 0x56; b[off + 3] = 0x78;
        if (WbLe16(b + off) != 0x3412 || WbBe16(b + off) != 0x1234 || WbBe32(b + off) != 0x12345678u) ++bad;
        u8 w[4];
        WbPutBe32(w, 0x12345678u);
        if (memcmp(w, b + off, 4) != 0) ++bad;
        WbPutLe16(w, 0x3412u);
        WbPutBe16(w + 2, 0x5678u);
        if (memcmp(w, b + off, 4) != 0) ++bad;
    }
    ck(bad == 0, "campos en cualquier alineacion");
}

int main() {
    TestBytes();
    TestSha1();
    TestHmac();
    TestPrf();
    TestPbkdf2();
    TestAes();
    TestKeyWrap();
    TestCcm();
    TestCcmp();
    printf("test_wifi_crypto: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
