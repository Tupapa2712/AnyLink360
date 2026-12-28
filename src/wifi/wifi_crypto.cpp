// SPDX-License-Identifier: GPL-3.0-or-later
// Criptografia para WPA2 (Wi-Fi W3). Ver wifi_crypto.h.
#include "wifi_crypto.h"

#include <string.h>

void Wifi_SecureZero(void* p, u32 len) {
    volatile u8* b = static_cast<volatile u8*>(p);
    while (len-- != 0u) *b++ = 0u;
}

bool Wifi_ConstEqual(const u8* a, const u8* b, u32 len) {
    u8 diff = 0u;
    for (u32 i = 0u; i < len; ++i) diff = static_cast<u8>(diff | (a[i] ^ b[i]));
    return diff == 0u;
}

static u32 Rotl(u32 v, int n) { return (v << n) | (v >> (32 - n)); }

// --- SHA-1 -------------------------------------------------------------------

static void Sha1Block(u32 h[5], const u8* p) {
    u32 w[16];
    for (int i = 0; i < 16; ++i) w[i] = WbBe32(p + 4 * i);
    u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int t = 0; t < 80; ++t) {
        if (t >= 16) w[t & 15] = Rotl(w[(t + 13) & 15] ^ w[(t + 8) & 15] ^ w[(t + 2) & 15] ^ w[t & 15], 1);
        u32 f, k;
        if (t < 20)      { f = (b & c) | (~b & d);          k = 0x5A827999u; }
        else if (t < 40) { f = b ^ c ^ d;                   k = 0x6ED9EBA1u; }
        else if (t < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
        else             { f = b ^ c ^ d;                   k = 0xCA62C1D6u; }
        const u32 tmp = Rotl(a, 5) + f + e + k + w[t & 15];
        e = d; d = c; c = Rotl(b, 30); b = a; a = tmp;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void Wifi_Sha1Init(WifiSha1* s) {
    s->h[0] = 0x67452301u; s->h[1] = 0xEFCDAB89u; s->h[2] = 0x98BADCFEu;
    s->h[3] = 0x10325476u; s->h[4] = 0xC3D2E1F0u;
    s->total = 0u;
    s->used = 0u;
}

void Wifi_Sha1Update(WifiSha1* s, const u8* data, u32 len) {
    s->total += len;
    while (len != 0u) {
        u32 n = 64u - s->used;
        if (n > len) n = len;
        memcpy(s->buf + s->used, data, n);
        s->used += n;
        data += n;
        len -= n;
        if (s->used == 64u) {
            Sha1Block(s->h, s->buf);
            s->used = 0u;
        }
    }
}

void Wifi_Sha1Final(WifiSha1* s, u8 out[20]) {
    s->buf[s->used++] = 0x80u;
    if (s->used > 56u) {
        memset(s->buf + s->used, 0, 64u - s->used);
        Sha1Block(s->h, s->buf);
        s->used = 0u;
    }
    memset(s->buf + s->used, 0, 56u - s->used);
    WbPutBe32(s->buf + 56, static_cast<u32>(s->total >> 29));
    WbPutBe32(s->buf + 60, static_cast<u32>(s->total << 3));
    Sha1Block(s->h, s->buf);
    for (int i = 0; i < 5; ++i) WbPutBe32(out + 4 * i, s->h[i]);
    Wifi_SecureZero(s, sizeof(*s));
}

// --- HMAC, PRF y PBKDF2 ------------------------------------------------------

void Wifi_HmacInit(WifiHmacSha1* m, const u8* key, u32 keyLen) {
    u8 k[64];
    memset(k, 0, sizeof(k));
    if (keyLen > 64u) {
        WifiSha1 s;
        Wifi_Sha1Init(&s);
        Wifi_Sha1Update(&s, key, keyLen);
        Wifi_Sha1Final(&s, k);
    } else {
        memcpy(k, key, keyLen);
    }
    int i;
    for (i = 0; i < 64; ++i) k[i] ^= 0x36u;
    Wifi_Sha1Init(&m->inner);
    Wifi_Sha1Update(&m->inner, k, 64u);
    for (i = 0; i < 64; ++i) k[i] ^= 0x36u ^ 0x5Cu;
    Wifi_Sha1Init(&m->outer);
    Wifi_Sha1Update(&m->outer, k, 64u);
    Wifi_SecureZero(k, sizeof(k));
}

void Wifi_HmacUpdate(WifiHmacSha1* m, const u8* data, u32 len) {
    Wifi_Sha1Update(&m->inner, data, len);
}

void Wifi_HmacFinal(WifiHmacSha1* m, u8 out[20]) {
    Wifi_Sha1Final(&m->inner, out);
    Wifi_Sha1Update(&m->outer, out, 20u);
    Wifi_Sha1Final(&m->outer, out);
}

void Wifi_HmacSha1(const u8* key, u32 keyLen, const u8* data, u32 len, u8 out[20]) {
    WifiHmacSha1 m;
    Wifi_HmacInit(&m, key, keyLen);
    Wifi_HmacUpdate(&m, data, len);
    Wifi_HmacFinal(&m, out);
}

void Wifi_PrfSha1(const u8* key, u32 keyLen, const char* label, const u8* data, u32 dataLen,
                  u8* out, u32 outLen) {
    u8 counter = 0u;
    u8 digest[20];
    while (outLen != 0u) {
        WifiHmacSha1 m;
        Wifi_HmacInit(&m, key, keyLen);
        Wifi_HmacUpdate(&m, reinterpret_cast<const u8*>(label), static_cast<u32>(strlen(label)) + 1u);
        Wifi_HmacUpdate(&m, data, dataLen);
        Wifi_HmacUpdate(&m, &counter, 1u);
        Wifi_HmacFinal(&m, digest);
        const u32 n = outLen < 20u ? outLen : 20u;
        memcpy(out, digest, n);
        out += n;
        outLen -= n;
        ++counter;
    }
    Wifi_SecureZero(digest, sizeof(digest));
}

static void Pbkdf2StartBlock(WifiPbkdf2* j) {
    u8 index[4];
    WbPutBe32(index, j->block + 1u);
    WifiHmacSha1 m = j->keyed;
    Wifi_HmacUpdate(&m, j->salt, j->saltLen);
    Wifi_HmacUpdate(&m, index, 4u);
    Wifi_HmacFinal(&m, j->u);
    memcpy(j->t, j->u, 20u);
    j->iter = 1u;
}

bool Wifi_Pbkdf2Begin(WifiPbkdf2* j, const u8* pass, u32 passLen, const u8* salt, u32 saltLen,
                      u32 iterations, u32 outLen) {
    Wifi_SecureZero(j, sizeof(*j));
    if (saltLen > sizeof(j->salt) || iterations == 0u || outLen == 0u || outLen > sizeof(j->out)) return false;
    Wifi_HmacInit(&j->keyed, pass, passLen);
    memcpy(j->salt, salt, saltLen);
    j->saltLen = saltLen;
    j->iterations = iterations;
    j->outLen = outLen;
    j->active = true;
    Pbkdf2StartBlock(j);
    return true;
}

bool Wifi_Pbkdf2Step(WifiPbkdf2* j, u32 budget) {
    if (!j->active) return j->done;
    for (;;) {
        while (j->iter < j->iterations) {
            if (budget == 0u) return false;
            --budget;
            WifiHmacSha1 m = j->keyed;
            Wifi_HmacUpdate(&m, j->u, 20u);
            Wifi_HmacFinal(&m, j->u);
            for (int i = 0; i < 20; ++i) j->t[i] ^= j->u[i];
            ++j->iter;
        }
        const u32 off = j->block * 20u;
        const u32 left = j->outLen - off;
        memcpy(j->out + off, j->t, left < 20u ? left : 20u);
        if (left <= 20u) break;
        ++j->block;
        Pbkdf2StartBlock(j);
    }
    u8 result[sizeof(j->out)];
    memcpy(result, j->out, sizeof(result));
    Wifi_SecureZero(j, sizeof(*j));
    memcpy(j->out, result, sizeof(result));
    Wifi_SecureZero(result, sizeof(result));
    j->done = true;
    return true;
}

// --- AES ---------------------------------------------------------------------

static const u8 kSbox[256] = {
    0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
    0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
    0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
    0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
    0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
    0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
    0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
    0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
    0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
    0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
    0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
    0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
    0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
    0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
    0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
    0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};

static const u8 kInvSbox[256] = {
    0x52, 0x09, 0x6a, 0xd5, 0x30, 0x36, 0xa5, 0x38, 0xbf, 0x40, 0xa3, 0x9e, 0x81, 0xf3, 0xd7, 0xfb,
    0x7c, 0xe3, 0x39, 0x82, 0x9b, 0x2f, 0xff, 0x87, 0x34, 0x8e, 0x43, 0x44, 0xc4, 0xde, 0xe9, 0xcb,
    0x54, 0x7b, 0x94, 0x32, 0xa6, 0xc2, 0x23, 0x3d, 0xee, 0x4c, 0x95, 0x0b, 0x42, 0xfa, 0xc3, 0x4e,
    0x08, 0x2e, 0xa1, 0x66, 0x28, 0xd9, 0x24, 0xb2, 0x76, 0x5b, 0xa2, 0x49, 0x6d, 0x8b, 0xd1, 0x25,
    0x72, 0xf8, 0xf6, 0x64, 0x86, 0x68, 0x98, 0x16, 0xd4, 0xa4, 0x5c, 0xcc, 0x5d, 0x65, 0xb6, 0x92,
    0x6c, 0x70, 0x48, 0x50, 0xfd, 0xed, 0xb9, 0xda, 0x5e, 0x15, 0x46, 0x57, 0xa7, 0x8d, 0x9d, 0x84,
    0x90, 0xd8, 0xab, 0x00, 0x8c, 0xbc, 0xd3, 0x0a, 0xf7, 0xe4, 0x58, 0x05, 0xb8, 0xb3, 0x45, 0x06,
    0xd0, 0x2c, 0x1e, 0x8f, 0xca, 0x3f, 0x0f, 0x02, 0xc1, 0xaf, 0xbd, 0x03, 0x01, 0x13, 0x8a, 0x6b,
    0x3a, 0x91, 0x11, 0x41, 0x4f, 0x67, 0xdc, 0xea, 0x97, 0xf2, 0xcf, 0xce, 0xf0, 0xb4, 0xe6, 0x73,
    0x96, 0xac, 0x74, 0x22, 0xe7, 0xad, 0x35, 0x85, 0xe2, 0xf9, 0x37, 0xe8, 0x1c, 0x75, 0xdf, 0x6e,
    0x47, 0xf1, 0x1a, 0x71, 0x1d, 0x29, 0xc5, 0x89, 0x6f, 0xb7, 0x62, 0x0e, 0xaa, 0x18, 0xbe, 0x1b,
    0xfc, 0x56, 0x3e, 0x4b, 0xc6, 0xd2, 0x79, 0x20, 0x9a, 0xdb, 0xc0, 0xfe, 0x78, 0xcd, 0x5a, 0xf4,
    0x1f, 0xdd, 0xa8, 0x33, 0x88, 0x07, 0xc7, 0x31, 0xb1, 0x12, 0x10, 0x59, 0x27, 0x80, 0xec, 0x5f,
    0x60, 0x51, 0x7f, 0xa9, 0x19, 0xb5, 0x4a, 0x0d, 0x2d, 0xe5, 0x7a, 0x9f, 0x93, 0xc9, 0x9c, 0xef,
    0xa0, 0xe0, 0x3b, 0x4d, 0xae, 0x2a, 0xf5, 0xb0, 0xc8, 0xeb, 0xbb, 0x3c, 0x83, 0x53, 0x99, 0x61,
    0x17, 0x2b, 0x04, 0x7e, 0xba, 0x77, 0xd6, 0x26, 0xe1, 0x69, 0x14, 0x63, 0x55, 0x21, 0x0c, 0x7d,
};

static u32 SubWord(u32 v) {
    return (static_cast<u32>(kSbox[v >> 24]) << 24) | (static_cast<u32>(kSbox[(v >> 16) & 0xFFu]) << 16) |
           (static_cast<u32>(kSbox[(v >> 8) & 0xFFu]) << 8) | kSbox[v & 0xFFu];
}

// Multiplica por 2 en GF(2^8) los cuatro bytes a la vez.
static u32 Xtime(u32 v) {
    return ((v & 0x7F7F7F7Fu) << 1) ^ (((v >> 7) & 0x01010101u) * 0x1Bu);
}

static u32 MixColumn(u32 v) {
    const u32 x = Xtime(v);
    return x ^ Rotl(v ^ x, 8) ^ Rotl(v, 16) ^ Rotl(v, 24);
}

static u32 InvMixColumn(u32 v) {
    return MixColumn(v ^ Xtime(Xtime(v ^ Rotl(v, 16))));
}

bool Wifi_AesSetKey(WifiAes* a, const u8* key, u32 keyLen) {
    if (keyLen != 16u && keyLen != 24u && keyLen != 32u) return false;
    const u32 nk = keyLen / 4u;
    a->rounds = nk + 6u;
    const u32 words = 4u * (a->rounds + 1u);
    u32 rcon = 0x01000000u;
    for (u32 i = 0u; i < words; ++i) {
        if (i < nk) {
            a->rk[i] = WbBe32(key + 4u * i);
            continue;
        }
        u32 t = a->rk[i - 1u];
        if (i % nk == 0u) {
            t = SubWord(Rotl(t, 8)) ^ rcon;
            rcon = Xtime(rcon);
        } else if (nk > 6u && i % nk == 4u) {
            t = SubWord(t);
        }
        a->rk[i] = a->rk[i - nk] ^ t;
    }
    return true;
}

void Wifi_AesEncrypt(const WifiAes* a, const u8 in[16], u8 out[16]) {
    u32 s[4], t[4];
    int c;
    for (c = 0; c < 4; ++c) s[c] = WbBe32(in + 4 * c) ^ a->rk[c];
    for (u32 r = 1u; r <= a->rounds; ++r) {
        for (c = 0; c < 4; ++c) {
            const u32 v = (static_cast<u32>(kSbox[s[c] >> 24]) << 24) |
                          (static_cast<u32>(kSbox[(s[(c + 1) & 3] >> 16) & 0xFFu]) << 16) |
                          (static_cast<u32>(kSbox[(s[(c + 2) & 3] >> 8) & 0xFFu]) << 8) |
                          kSbox[s[(c + 3) & 3] & 0xFFu];
            t[c] = (r == a->rounds ? v : MixColumn(v)) ^ a->rk[4u * r + c];
        }
        memcpy(s, t, sizeof(s));
    }
    for (c = 0; c < 4; ++c) WbPutBe32(out + 4 * c, s[c]);
}

void Wifi_AesDecrypt(const WifiAes* a, const u8 in[16], u8 out[16]) {
    u32 s[4], t[4];
    int c;
    for (c = 0; c < 4; ++c) s[c] = WbBe32(in + 4 * c) ^ a->rk[4u * a->rounds + c];
    for (u32 r = a->rounds; r-- != 0u;) {
        for (c = 0; c < 4; ++c) {
            const u32 v = (static_cast<u32>(kInvSbox[s[c] >> 24]) << 24) |
                          (static_cast<u32>(kInvSbox[(s[(c + 3) & 3] >> 16) & 0xFFu]) << 16) |
                          (static_cast<u32>(kInvSbox[(s[(c + 2) & 3] >> 8) & 0xFFu]) << 8) |
                          kInvSbox[s[(c + 1) & 3] & 0xFFu];
            const u32 k = v ^ a->rk[4u * r + c];
            t[c] = r == 0u ? k : InvMixColumn(k);
        }
        memcpy(s, t, sizeof(s));
    }
    for (c = 0; c < 4; ++c) WbPutBe32(out + 4 * c, s[c]);
}

// --- AES Key Wrap (RFC 3394) -------------------------------------------------

bool Wifi_KeyWrap(const u8* kek, u32 kekLen, const u8* plain, u32 len, u8* out) {
    WifiAes a;
    if (len < 16u || (len & 7u) != 0u || !Wifi_AesSetKey(&a, kek, kekLen)) return false;
    const u32 n = len / 8u;
    u8 b[16];
    memset(b, 0xA6, 8u);
    memmove(out + 8, plain, len);
    u32 t = 0u;
    for (int j = 0; j < 6; ++j) {
        for (u32 i = 1u; i <= n; ++i) {
            memcpy(b + 8, out + 8u * i, 8u);
            Wifi_AesEncrypt(&a, b, b);
            ++t;
            WbPutBe32(b + 4, WbBe32(b + 4) ^ t);
            memcpy(out + 8u * i, b + 8, 8u);
        }
    }
    memcpy(out, b, 8u);
    Wifi_SecureZero(&a, sizeof(a));
    Wifi_SecureZero(b, sizeof(b));
    return true;
}

bool Wifi_KeyUnwrap(const u8* kek, u32 kekLen, const u8* wrapped, u32 len, u8* out) {
    WifiAes a;
    if (len < 24u || (len & 7u) != 0u || !Wifi_AesSetKey(&a, kek, kekLen)) return false;
    const u32 n = len / 8u - 1u;
    u8 b[16];
    memcpy(b, wrapped, 8u);
    memmove(out, wrapped + 8, len - 8u);
    u32 t = 6u * n;
    for (int j = 0; j < 6; ++j) {
        for (u32 i = n; i >= 1u; --i) {
            WbPutBe32(b + 4, WbBe32(b + 4) ^ t);
            --t;
            memcpy(b + 8, out + 8u * (i - 1u), 8u);
            Wifi_AesDecrypt(&a, b, b);
            memcpy(out + 8u * (i - 1u), b + 8, 8u);
        }
    }
    u8 diff = 0u;
    for (int k = 0; k < 8; ++k) diff = static_cast<u8>(diff | (b[k] ^ 0xA6u));
    Wifi_SecureZero(&a, sizeof(a));
    Wifi_SecureZero(b, sizeof(b));
    if (diff != 0u) Wifi_SecureZero(out, len - 8u);
    return diff == 0u;
}

// --- CCM (RFC 3610) con M=8 y L=2 --------------------------------------------

static void CcmXorBlock(const WifiAes* a, u8 x[16], const u8* data, u32 len) {
    for (u32 i = 0u; i < len; ++i) x[i] ^= data[i];
    Wifi_AesEncrypt(a, x, x);
}

static void CcmAuthStart(const WifiAes* a, const u8 nonce[13], const u8* aad, u32 aadLen, u32 len, u8 x[16]) {
    x[0] = static_cast<u8>((aadLen != 0u ? 0x40u : 0u) | (3u << 3) | 1u);
    memcpy(x + 1, nonce, 13u);
    WbPutBe16(x + 14, len);
    Wifi_AesEncrypt(a, x, x);
    if (aadLen == 0u) return;
    u8 b[16];
    memset(b, 0, sizeof(b));
    WbPutBe16(b, aadLen);
    u32 n = aadLen < 14u ? aadLen : 14u;
    memcpy(b + 2, aad, n);
    CcmXorBlock(a, x, b, 16u);
    while (n < aadLen) {
        const u32 part = aadLen - n < 16u ? aadLen - n : 16u;
        CcmXorBlock(a, x, aad + n, part);
        n += part;
    }
}

static void CcmCounter(const WifiAes* a, const u8 nonce[13], u32 index, u8 out[16]) {
    out[0] = 1u;
    memcpy(out + 1, nonce, 13u);
    WbPutBe16(out + 14, index);
    Wifi_AesEncrypt(a, out, out);
}

bool Wifi_CcmEncrypt(const WifiAes* a, const u8 nonce[13], const u8* aad, u32 aadLen,
                     u8* data, u32 len, u8 mic[8]) {
    if (len > 0xFFFFu || aadLen >= 0xFF00u) return false;
    u8 x[16], s[16];
    CcmAuthStart(a, nonce, aad, aadLen, len, x);
    u32 index = 1u;
    for (u32 off = 0u; off < len; off += 16u, ++index) {
        const u32 n = len - off < 16u ? len - off : 16u;
        CcmXorBlock(a, x, data + off, n);
        CcmCounter(a, nonce, index, s);
        for (u32 i = 0u; i < n; ++i) data[off + i] ^= s[i];
    }
    CcmCounter(a, nonce, 0u, s);
    for (int k = 0; k < 8; ++k) mic[k] = static_cast<u8>(x[k] ^ s[k]);
    return true;
}

bool Wifi_CcmDecrypt(const WifiAes* a, const u8 nonce[13], const u8* aad, u32 aadLen,
                     u8* data, u32 len, const u8 mic[8]) {
    if (len > 0xFFFFu || aadLen >= 0xFF00u) return false;
    u8 x[16], s[16];
    CcmAuthStart(a, nonce, aad, aadLen, len, x);
    u32 index = 1u;
    for (u32 off = 0u; off < len; off += 16u, ++index) {
        const u32 n = len - off < 16u ? len - off : 16u;
        CcmCounter(a, nonce, index, s);
        for (u32 i = 0u; i < n; ++i) data[off + i] ^= s[i];
        CcmXorBlock(a, x, data + off, n);
    }
    CcmCounter(a, nonce, 0u, s);
    for (int k = 0; k < 8; ++k) x[k] ^= s[k];
    if (Wifi_ConstEqual(x, mic, 8u)) return true;
    Wifi_SecureZero(data, len);
    return false;
}

// --- AES-CMAC y BIP ----------------------------------------------------------

static void CmacDouble(u8 k[16]) {
    const u8 carry = static_cast<u8>(k[0] >> 7);
    for (int i = 0; i < 15; ++i) k[i] = static_cast<u8>((k[i] << 1) | (k[i + 1] >> 7));
    k[15] = static_cast<u8>((k[15] << 1) ^ (0x87u & static_cast<u8>(0u - carry)));
}

void Wifi_AesCmac(const WifiAes* a, const WifiPart* parts, u32 count, u8 out[16]) {
    u8 x[16], block[16], k[16];
    u32 used = 0u;
    memset(x, 0, sizeof(x));
    memset(block, 0, sizeof(block));
    int i;
    for (u32 p = 0u; p < count; ++p) {
        for (u32 n = 0u; n < parts[p].len; ++n) {
            if (used == 16u) {          // el ultimo bloque se queda pendiente
                for (i = 0; i < 16; ++i) x[i] ^= block[i];
                Wifi_AesEncrypt(a, x, x);
                used = 0u;
            }
            block[used++] = parts[p].data[n];
        }
    }
    memset(k, 0, sizeof(k));
    Wifi_AesEncrypt(a, k, k);
    CmacDouble(k);
    if (used != 16u) {
        block[used] = 0x80u;
        for (u32 n = used + 1u; n < 16u; ++n) block[n] = 0u;
        CmacDouble(k);
    }
    for (i = 0; i < 16; ++i) x[i] ^= static_cast<u8>(block[i] ^ k[i]);
    Wifi_AesEncrypt(a, x, out);
    Wifi_SecureZero(k, sizeof(k));
}

bool Wifi_BipParse(const u8* f, u32 hdrLen, u32 len, u8* keyId, u64* ipn) {
    if (len < hdrLen + WIFI_MME_LEN) return false;
    const u8* m = f + len - WIFI_MME_LEN;
    if (m[0] != 76u || m[1] != 16u) return false;
    const u16 id = WbLe16(m + 2);
    if (id != 4u && id != 5u) return false;
    *keyId = static_cast<u8>(id);
    u64 pn = 0u;
    for (int i = 5; i >= 0; --i) pn = (pn << 8) | m[4 + i];
    *ipn = pn;
    return true;
}

bool Wifi_BipVerify(const WifiAes* igtk, const u8* f, u32 hdrLen, u32 len) {
    static const u8 zero[8] = { 0 };
    if (hdrLen < 24u || len < hdrLen + WIFI_MME_LEN) return false;
    // AAD: Frame Control sin reintento, ahorro ni mas datos, y las tres direcciones.
    const u8 fc[2] = { f[0], static_cast<u8>(f[1] & 0xC7u) };
    WifiPart p[4] = { { fc, 2u }, { f + 4, 18u }, { f + hdrLen, len - hdrLen - 8u }, { zero, 8u } };
    u8 mic[16];
    Wifi_AesCmac(igtk, p, 4u, mic);
    return Wifi_ConstEqual(mic, f + len - 8u, 8u);
}

// --- CCMP (IEEE 802.11, 12.5.3) ----------------------------------------------

void Wifi_CcmpHeader(u8 out[8], u64 pn, u8 keyId) {
    out[0] = static_cast<u8>(pn);
    out[1] = static_cast<u8>(pn >> 8);
    out[2] = 0u;
    out[3] = static_cast<u8>(0x20u | (keyId << 6));
    out[4] = static_cast<u8>(pn >> 16);
    out[5] = static_cast<u8>(pn >> 24);
    out[6] = static_cast<u8>(pn >> 32);
    out[7] = static_cast<u8>(pn >> 40);
}

bool Wifi_CcmpParseHeader(const u8 hdr[8], u64* pn, u8* keyId) {
    if ((hdr[3] & 0x20u) == 0u) return false;       // sin ExtIV: WEP, no CCMP
    *pn = static_cast<u64>(hdr[0]) | (static_cast<u64>(hdr[1]) << 8) | (static_cast<u64>(hdr[4]) << 16) |
          (static_cast<u64>(hdr[5]) << 24) | (static_cast<u64>(hdr[6]) << 32) | (static_cast<u64>(hdr[7]) << 40);
    *keyId = static_cast<u8>(hdr[3] >> 6);
    return true;
}

// Cabeceras de datos de 24, 26, 30 o 32 bytes (con 4 mas si lleva HT Control) y
// de gestion de 24: estas conservan el subtipo en la AAD y marcan el nonce.
static bool CcmpAadNonce(const u8* h, u32 hdrLen, u64 pn, u8 aad[30], u32* aadLen, u8 nonce[13]) {
    const bool mgmt = (h[0] & 0x0Cu) == 0x00u;
    if (!mgmt && (h[0] & 0x0Cu) != 0x08u) return false;
    const bool qos = !mgmt && (h[0] & 0x80u) != 0u;
    const bool a4 = !mgmt && (h[1] & 0x03u) == 0x03u;
    const u32 base = 24u + (a4 ? 6u : 0u);
    if (hdrLen < base + (qos ? 2u : 0u)) return false;
    aad[0] = static_cast<u8>(mgmt ? h[0] : h[0] & 0x8Fu);
    aad[1] = static_cast<u8>((h[1] & (qos ? 0x47u : 0xC7u)) | 0x40u);
    memcpy(aad + 2, h + 4, 18u);
    aad[20] = static_cast<u8>(h[22] & 0x0Fu);
    aad[21] = 0u;
    u32 n = 22u;
    if (a4) {
        memcpy(aad + n, h + 24, 6u);
        n += 6u;
    }
    const u8 tid = qos ? static_cast<u8>(h[base] & 0x0Fu) : 0u;
    if (qos) {
        aad[n] = tid;
        aad[n + 1u] = 0u;
        n += 2u;
    }
    *aadLen = n;
    nonce[0] = static_cast<u8>(mgmt ? 0x10u : tid);
    memcpy(nonce + 1, h + 10, 6u);
    for (int i = 0; i < 6; ++i) nonce[7 + i] = static_cast<u8>(pn >> (40 - 8 * i));
    return true;
}

bool Wifi_CcmpEncrypt(const WifiAes* a, u8* frame, u32 hdrLen, u32 payloadLen, u64 pn, u8 keyId) {
    u8 aad[30], nonce[13];
    u32 aadLen;
    if (!CcmpAadNonce(frame, hdrLen, pn, aad, &aadLen, nonce)) return false;
    Wifi_CcmpHeader(frame + hdrLen, pn, keyId);
    u8* body = frame + hdrLen + 8u;
    return Wifi_CcmEncrypt(a, nonce, aad, aadLen, body, payloadLen, body + payloadLen);
}

bool Wifi_CcmpDecrypt(const WifiAes* a, u8* frame, u32 hdrLen, u32 len, u32* payloadLen) {
    if (len < hdrLen + 16u) return false;
    u64 pn;
    u8 keyId, aad[30], nonce[13];
    u32 aadLen;
    if (!Wifi_CcmpParseHeader(frame + hdrLen, &pn, &keyId)) return false;
    if (!CcmpAadNonce(frame, hdrLen, pn, aad, &aadLen, nonce)) return false;
    const u32 n = len - hdrLen - 16u;
    u8* body = frame + hdrLen + 8u;
    if (!Wifi_CcmDecrypt(a, nonce, aad, aadLen, body, n, body + n)) return false;
    *payloadLen = n;
    return true;
}
