// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_p256.h"

#include <string.h>

#include "../ampjack/core/sha256.h"
#include "../ampjack/micro-ecc/uECC.h"
#include "../ampjack/micro-ecc/uECC_vli.h"

#if !defined(_XBOX)
u32 g_wifiP256Mults = 0u;
#endif

void Wifi_HmacSha256(const u8* key, u32 keyLen, const WifiPart* parts, u32 count, u8 out[32]) {
    hmac_sha256 h;
    hmac_sha256_init(&h, key, keyLen);
    for (u32 i = 0u; i < count; ++i) {
        if (parts[i].len != 0u) hmac_sha256_update(&h, parts[i].data, parts[i].len);
    }
    hmac_sha256_final(&h, out);
    Wifi_SecureZero(&h, sizeof(h));
}

void Wifi_PrfSha256(const u8* key, u32 keyLen, const char* label, const u8* data, u32 dataLen,
                    u8* out, u32 outLen) {
    u8 counter[2], bits[2], block[32];
    WbPutLe16(bits, outLen * 8u);
    WifiPart parts[4];
    parts[0].data = counter;
    parts[0].len = 2u;
    parts[1].data = reinterpret_cast<const u8*>(label);
    parts[1].len = static_cast<u32>(strlen(label));
    parts[2].data = data;
    parts[2].len = dataLen;
    parts[3].data = bits;
    parts[3].len = 2u;
    u32 pos = 0u;
    for (u32 n = 1u; pos < outLen; ++n) {
        WbPutLe16(counter, n);
        Wifi_HmacSha256(key, keyLen, parts, 4u, block);
        const u32 take = outLen - pos < 32u ? outLen - pos : 32u;
        memcpy(out + pos, block, take);
        pos += take;
    }
    Wifi_SecureZero(block, sizeof(block));
}

namespace {

const wordcount_t N = static_cast<wordcount_t>(32 / uECC_WORD_SIZE);
typedef uECC_word_t Fe[32 / uECC_WORD_SIZE];

inline uECC_Curve Curve() { return uECC_secp256r1(); }

void Load(Fe r, const u8* b) { uECC_vli_bytesToNative(r, b, 32); }
void Store(u8* b, const Fe a) { uECC_vli_nativeToBytes(b, 32, a); }
void Small(Fe r, unsigned v) { uECC_vli_clear(r, N); r[0] = static_cast<uECC_word_t>(v); }

void Add(Fe r, const Fe a, const Fe b) { uECC_vli_modAdd(r, a, b, uECC_curve_p(Curve()), N); }
void Sub(Fe r, const Fe a, const Fe b) { uECC_vli_modSub(r, a, b, uECC_curve_p(Curve()), N); }
void Mul(Fe r, const Fe a, const Fe b) { uECC_vli_modMult_fast(r, a, b, Curve()); }
void Sqr(Fe r, const Fe a) { uECC_vli_modSquare_fast(r, a, Curve()); }

// r = a^e mod p. El exponente siempre es publico (depende solo de p).
void Pow(Fe r, const Fe a, const Fe e) {
    Fe acc, base;
    uECC_vli_set(base, a, N);
    Small(acc, 1u);
    for (int bit = 255; bit >= 0; --bit) {
        Sqr(acc, acc);
        if (uECC_vli_testBit(e, static_cast<bitcount_t>(bit))) Mul(acc, acc, base);
    }
    uECC_vli_set(r, acc, N);
    Wifi_SecureZero(acc, sizeof(acc));
    Wifi_SecureZero(base, sizeof(base));
}

// a^(p-2): da 0 si a es 0.
void Inv(Fe r, const Fe a) {
    Fe e, two;
    Small(two, 2u);
    uECC_vli_sub(e, uECC_curve_p(Curve()), two, N);
    Pow(r, a, e);
}

void ShiftRight(Fe r, int bits) {
    for (int k = 0; k < bits; ++k) {
        uECC_word_t carry = 0;
        for (int i = N - 1; i >= 0; --i) {
            const uECC_word_t next = static_cast<uECC_word_t>(r[i] << (uECC_WORD_SIZE * 8 - 1));
            r[i] = static_cast<uECC_word_t>((r[i] >> 1) | carry);
            carry = next;
        }
    }
}

// r = yes ? a : b, sin saltos.
void Select(Fe r, bool yes, const Fe a, const Fe b) {
    const uECC_word_t mask = static_cast<uECC_word_t>(0 - static_cast<uECC_word_t>(yes ? 1 : 0));
    for (int i = 0; i < N; ++i) r[i] = static_cast<uECC_word_t>((a[i] & mask) | (b[i] & ~mask));
}

// x^3 - 3x + b
void CurveRhs(Fe r, const Fe x) {
    Fe t, three;
    Small(three, 3u);
    Sqr(t, x);
    Sub(t, t, three);
    Mul(t, t, x);
    Add(r, t, uECC_curve_b(Curve()));
}

}  // namespace

bool WifiP256_ValidPoint(const u8 point[64]) {
    uECC_word_t p[2 * (32 / uECC_WORD_SIZE)];
    Load(p, point);
    Load(p + N, point + 32);
    return uECC_valid_point(p, Curve()) != 0;
}

bool WifiP256_HashToPoint(const u8 value[48], u8 out[64]) {
    const uECC_word_t* p = uECC_curve_p(Curve());
    struct {
        uECC_word_t wide[2 * (32 / uECC_WORD_SIZE)];
        Fe u, u2, zu2, m, t, x1a, x1b, x1, x2, gx1, gx2, v, x, y, ny;
    } w;
    Fe z, a, ma, one, e, k;
    u8 pad[64];
    memset(pad, 0, 16);
    memcpy(pad + 16, value, 48);
    uECC_vli_bytesToNative(w.wide, pad, 64);
    uECC_vli_mmod(w.u, w.wide, p, N);
    Wifi_SecureZero(pad, sizeof(pad));

    Small(one, 1u);
    Small(ma, 3u);              // -a
    uECC_vli_sub(a, p, ma, N);
    Small(k, 10u);
    uECC_vli_sub(z, p, k, N);   // z = -10 en el grupo 19

    Sqr(w.u2, w.u);
    Mul(w.zu2, z, w.u2);
    Sqr(w.m, w.zu2);
    Add(w.m, w.m, w.zu2);
    const bool mZero = uECC_vli_isZero(w.m, N) != 0;
    Inv(w.t, w.m);

    Mul(k, z, a);               // x1a = b / (z a)
    Inv(k, k);
    Mul(w.x1a, uECC_curve_b(Curve()), k);
    Inv(k, ma);                 // x1b = (-b / a) (1 + t)
    Mul(k, uECC_curve_b(Curve()), k);
    Add(w.t, w.t, one);
    Mul(w.x1b, k, w.t);
    Select(w.x1, mZero, w.x1a, w.x1b);

    CurveRhs(w.gx1, w.x1);
    Mul(w.x2, w.zu2, w.x1);
    CurveRhs(w.gx2, w.x2);

    uECC_vli_sub(e, p, one, N); // gx1^((p-1)/2) es 0 o 1 si es un cuadrado
    ShiftRight(e, 1);
    Pow(w.t, w.gx1, e);
    const bool square = (uECC_vli_isZero(w.t, N) | uECC_vli_equal(w.t, one, N)) != 0;
    Select(w.v, square, w.gx1, w.gx2);
    Select(w.x, square, w.x1, w.x2);

    uECC_vli_set(e, p, N);      // y = v^((p+1)/4)
    ShiftRight(e, 2);           // (p+1)/4 = floor(p/4) + 1 porque p = 3 mod 4
    e[0] = static_cast<uECC_word_t>(e[0] + 1);
    if (e[0] == 0) uECC_vli_add(e + 1, e + 1, one, static_cast<wordcount_t>(N - 1));
    Pow(w.y, w.v, e);
    uECC_vli_clear(k, N);
    Sub(w.ny, k, w.y);
    Select(w.y, ((w.u[0] ^ w.y[0]) & 1u) == 0u, w.y, w.ny);

    Store(out, w.x);
    Store(out + 32, w.y);
    Wifi_SecureZero(&w, sizeof(w));
    return WifiP256_ValidPoint(out);
}

bool WifiP256_Add(const u8 a[64], const u8 b[64], u8 out[64]) {
    struct { Fe ax, ay, bx, by, num, den, s, x, y; } w;
    Load(w.ax, a);
    Load(w.ay, a + 32);
    Load(w.bx, b);
    Load(w.by, b + 32);
    bool ok = true;
    if (uECC_vli_equal(w.ax, w.bx, N)) {
        Add(w.den, w.ay, w.by);
        if (uECC_vli_isZero(w.den, N)) {
            ok = false;                             // P + (-P)
        } else {
            Fe one;
            Small(one, 1u);
            Sqr(w.num, w.ax);                       // 3 (x^2 - 1)
            Sub(w.num, w.num, one);
            Add(w.s, w.num, w.num);
            Add(w.num, w.s, w.num);
        }
    } else {
        Sub(w.num, w.by, w.ay);
        Sub(w.den, w.bx, w.ax);
    }
    if (ok) {
        Inv(w.den, w.den);
        Mul(w.s, w.num, w.den);
        Sqr(w.x, w.s);
        Sub(w.x, w.x, w.ax);
        Sub(w.x, w.x, w.bx);
        Sub(w.y, w.ax, w.x);
        Mul(w.y, w.s, w.y);
        Sub(w.y, w.y, w.ay);
        Store(out, w.x);
        Store(out + 32, w.y);
    }
    Wifi_SecureZero(&w, sizeof(w));
    return ok && WifiP256_ValidPoint(out);
}

bool WifiP256_Mul(const u8 scalar[32], const u8 point[64], u8 out[64]) {
    struct { Fe k; uECC_word_t p[2 * (32 / uECC_WORD_SIZE)]; uECC_word_t r[2 * (32 / uECC_WORD_SIZE)]; } w;
#if !defined(_XBOX)
    ++g_wifiP256Mults;
#endif
    Load(w.k, scalar);
    Load(w.p, point);
    Load(w.p + N, point + 32);
    uECC_point_mult(w.r, w.p, w.k, Curve());
    Store(out, w.r);
    Store(out + 32, w.r + N);
    Wifi_SecureZero(&w, sizeof(w));
    return WifiP256_ValidPoint(out);
}

void WifiP256_Negate(u8 point[64]) {
    Fe y, zero;
    Load(y, point + 32);
    uECC_vli_clear(zero, N);
    Sub(y, zero, y);
    Store(point + 32, y);
    Wifi_SecureZero(y, sizeof(y));
}

bool WifiP256_ScalarInRange(const u8 s[32]) {
    Fe v, one;
    Load(v, s);
    Small(one, 1u);
    const bool ok = uECC_vli_cmp(v, one, N) > 0 && uECC_vli_cmp(v, uECC_curve_n(Curve()), N) < 0;
    Wifi_SecureZero(v, sizeof(v));
    return ok;
}

void WifiP256_ScalarAdd(const u8 a[32], const u8 b[32], u8 out[32]) {
    Fe x, y;
    Load(x, a);
    Load(y, b);
    uECC_vli_modAdd(x, x, y, uECC_curve_n(Curve()), N);
    Store(out, x);
    Wifi_SecureZero(x, sizeof(x));
    Wifi_SecureZero(y, sizeof(y));
}

void WifiP256_ScalarFromHash(const u8 h[32], u8 out[32]) {
    uECC_word_t wide[2 * (32 / uECC_WORD_SIZE)];
    Fe one, n1, r;
    Small(one, 1u);
    uECC_vli_sub(n1, uECC_curve_n(Curve()), one, N);
    uECC_vli_clear(wide, static_cast<wordcount_t>(2 * N));
    Load(wide, h);
    uECC_vli_mmod(r, wide, n1, N);
    uECC_vli_add(r, r, one, N);
    Store(out, r);
    Wifi_SecureZero(wide, sizeof(wide));
    Wifi_SecureZero(r, sizeof(r));
}
