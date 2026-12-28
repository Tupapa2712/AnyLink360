// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_sae.h"

#include <string.h>

#include "wifi_crypto.h"

namespace {

enum { STEP_P1 = 0, STEP_P2, STEP_PWE, STEP_COMMIT, STEP_SHARED, STEP_KEYS };

const u8 kZero[32] = { 0 };

// HKDF-Expand (RFC 5869) de 48 bytes con la etiqueta de cada mitad del PT.
void ExpandPwd(const u8 seed[32], const char* info, u8 out[48]) {
    u8 t1[32], t2[32];
    const u8 c1 = 1u, c2 = 2u;
    const u32 infoLen = static_cast<u32>(strlen(info));
    WifiPart a[2] = { { reinterpret_cast<const u8*>(info), infoLen }, { &c1, 1u } };
    Wifi_HmacSha256(seed, 32u, a, 2u, t1);
    WifiPart b[3] = { { t1, 32u }, { reinterpret_cast<const u8*>(info), infoLen }, { &c2, 1u } };
    Wifi_HmacSha256(seed, 32u, b, 3u, t2);
    memcpy(out, t1, 32u);
    memcpy(out + 32, t2, 16u);
    Wifi_SecureZero(t1, sizeof(t1));
    Wifi_SecureZero(t2, sizeof(t2));
}

bool HashHalf(const u8 seed[32], const char* info, u8 out[64]) {
    u8 value[48];
    ExpandPwd(seed, info, value);
    const bool ok = WifiP256_HashToPoint(value, out);
    Wifi_SecureZero(value, sizeof(value));
    return ok;
}

bool DerivePwe(WifiSae* s) {
    const bool ownFirst = memcmp(s->own, s->peer, 6u) > 0;
    WifiPart p[2] = { { ownFirst ? s->own : s->peer, 6u }, { ownFirst ? s->peer : s->own, 6u } };
    u8 h[32], val[32];
    Wifi_HmacSha256(kZero, 32u, p, 2u, h);
    WifiP256_ScalarFromHash(h, val);
    return WifiP256_Mul(val, s->pt, s->pwe);
}

bool RandomScalar(WifiSae* s, u8 out[32]) {
    for (int i = 0; i < 16; ++i) {
        if (!s->random || !s->random(s->randomCtx, out, 32u)) return false;
        if (WifiP256_ScalarInRange(out)) return true;
    }
    return false;
}

bool DeriveCommit(WifiSae* s) {
    for (int i = 0; i < 4; ++i) {
        if (!RandomScalar(s, s->rand) || !RandomScalar(s, s->mask)) return false;
        WifiP256_ScalarAdd(s->rand, s->mask, s->ownScalar);
        if (!WifiP256_ScalarInRange(s->ownScalar)) continue;
        if (!WifiP256_Mul(s->mask, s->pwe, s->ownElement)) return false;
        WifiP256_Negate(s->ownElement);
        Wifi_SecureZero(s->mask, sizeof(s->mask));
        return true;
    }
    return false;
}

bool DeriveKeys(WifiSae* s) {
    u8 k[64], keyseed[32], sum[32], keys[64];
    bool ok = WifiP256_Add(s->work, s->peerElement, k) && WifiP256_Mul(s->rand, k, k);
    if (ok) {
        WifiPart p = { k, 32u };
        Wifi_HmacSha256(kZero, 32u, &p, 1u, keyseed);
        WifiP256_ScalarAdd(s->ownScalar, s->peerScalar, sum);
        Wifi_PrfSha256(keyseed, 32u, "SAE KCK and PMK", sum, 32u, keys, 64u);
        memcpy(s->kck, keys, 32u);
        memcpy(s->pmk, keys + 32, 32u);
        memcpy(s->pmkid, sum, 16u);
    }
    Wifi_SecureZero(k, sizeof(k));
    Wifi_SecureZero(keyseed, sizeof(keyseed));
    Wifi_SecureZero(sum, sizeof(sum));
    Wifi_SecureZero(keys, sizeof(keys));
    Wifi_SecureZero(s->rand, sizeof(s->rand));
    Wifi_SecureZero(s->work, sizeof(s->work));
    return ok;
}

void Confirm(const WifiSae* s, u32 counter, bool own, u8 out[32]) {
    u8 sc[2];
    WbPutLe16(sc, counter);
    WifiPart p[5] = {
        { sc, 2u },
        { own ? s->ownScalar : s->peerScalar, 32u }, { own ? s->ownElement : s->peerElement, 64u },
        { own ? s->peerScalar : s->ownScalar, 32u }, { own ? s->peerElement : s->ownElement, 64u }
    };
    Wifi_HmacSha256(s->kck, 32u, p, 5u, out);
}

}  // namespace

void WifiSae_Clear(WifiSae* s) { Wifi_SecureZero(s, sizeof(*s)); }

void WifiSae_Reset(WifiSae* s) {
    u8 seed[32], pt[64];
    const bool have = s->havePt;
    memcpy(seed, s->seed, sizeof(seed));
    memcpy(pt, s->pt, sizeof(pt));
    WifiSae_Clear(s);
    if (have) {
        s->havePt = true;
        memcpy(s->seed, seed, sizeof(seed));
        memcpy(s->pt, pt, sizeof(pt));
    }
    Wifi_SecureZero(seed, sizeof(seed));
    Wifi_SecureZero(pt, sizeof(pt));
}

bool WifiSae_Begin(WifiSae* s, const u8* ssid, u32 ssidLen, const u8* password, u32 passwordLen,
                   const u8 own[6], const u8 peer[6], WifiSaeRandom random, void* randomCtx) {
    WifiSae_Reset(s);
    if (ssidLen == 0u || ssidLen > 32u || passwordLen == 0u || passwordLen > WIFI_SAE_MAX_PASSWORD ||
        memcmp(own, peer, 6u) == 0) {
        s->state = WIFI_SAE_FAILED;
        return false;
    }
    memcpy(s->own, own, 6u);
    memcpy(s->peer, peer, 6u);
    s->random = random;
    s->randomCtx = randomCtx;
    u8 seed[32];
    WifiPart p = { password, passwordLen };
    Wifi_HmacSha256(ssid, ssidLen, &p, 1u, seed);
    if (!s->havePt || !Wifi_ConstEqual(seed, s->seed, 32u)) {
        s->havePt = false;
        memcpy(s->seed, seed, sizeof(seed));
    }
    Wifi_SecureZero(seed, sizeof(seed));
    s->step = static_cast<u8>(s->havePt ? STEP_PWE : STEP_P1);
    s->state = WIFI_SAE_PREPARING;
    return true;
}

WifiSaeState WifiSae_Step(WifiSae* s) {
    if (s->state != WIFI_SAE_PREPARING && s->state != WIFI_SAE_DERIVING) return s->state;
    bool ok = false;
    switch (s->step) {
        case STEP_P1:
            ok = HashHalf(s->seed, "SAE Hash to Element u1 P1", s->work);
            s->step = STEP_P2;
            break;
        case STEP_P2:
            ok = HashHalf(s->seed, "SAE Hash to Element u2 P2", s->pwe) &&
                 WifiP256_Add(s->work, s->pwe, s->pt);
            s->havePt = ok;
            s->step = STEP_PWE;
            break;
        case STEP_PWE:
            ok = DerivePwe(s);
            s->step = STEP_COMMIT;
            break;
        case STEP_COMMIT:
            ok = DeriveCommit(s);
            if (ok) s->state = WIFI_SAE_COMMIT_READY;
            break;
        case STEP_SHARED:
            ok = WifiP256_Mul(s->peerScalar, s->pwe, s->work);
            s->step = STEP_KEYS;
            break;
        case STEP_KEYS:
            ok = DeriveKeys(s);
            if (ok) s->state = WIFI_SAE_CONFIRM_READY;
            break;
        default:
            break;
    }
    if (!ok) {
        WifiSae_Reset(s);
        s->state = WIFI_SAE_FAILED;
    }
    return s->state;
}

u32 WifiSae_BuildCommit(const WifiSae* s, u8* out, u32 cap) {
    const u32 len = 98u + (s->tokenLen != 0u ? 3u + s->tokenLen : 0u);
    if (s->state != WIFI_SAE_COMMIT_READY || len > cap) return 0u;
    WbPutLe16(out, WIFI_SAE_GROUP);
    memcpy(out + 2, s->ownScalar, 32u);
    memcpy(out + 34, s->ownElement, 64u);
    if (s->tokenLen != 0u) {                    // Anti-Clogging Token Container
        out[98] = 255u;
        out[99] = static_cast<u8>(1u + s->tokenLen);
        out[100] = 93u;
        memcpy(out + 101, s->token, s->tokenLen);
    }
    return len;
}

WifiSaeRx WifiSae_RxToken(WifiSae* s, const u8* b, u32 len) {
    if (s->state != WIFI_SAE_COMMIT_READY) return WIFI_SAE_RX_IGNORE;
    // Un segundo rechazo con otro token es normal si el AP cambia de clave; quien
    // llama limita los intentos.
    if (len < 6u || WbLe16(b) != WIFI_SAE_GROUP || b[2] != 255u || b[4] != 93u || b[3] < 2u ||
        b[3] + 4u > len) {
        return WIFI_SAE_RX_REJECT;
    }
    s->tokenLen = b[3] - 1u;
    memcpy(s->token, b + 5, s->tokenLen);
    return WIFI_SAE_RX_OK;
}

WifiSaeRx WifiSae_RxCommit(WifiSae* s, const u8* b, u32 len) {
    if (s->state != WIFI_SAE_COMMIT_READY) return WIFI_SAE_RX_IGNORE;
    if (len < 98u || WbLe16(b) != WIFI_SAE_GROUP) return WIFI_SAE_RX_REJECT;
    // Reflejo de lo propio: se descarta sin respuesta (12.4.8.6.4).
    if (memcmp(b + 2, s->ownScalar, 32u) == 0 || memcmp(b + 34, s->ownElement, 64u) == 0) {
        return WIFI_SAE_RX_IGNORE;
    }
    if (!WifiP256_ScalarInRange(b + 2) || !WifiP256_ValidPoint(b + 34)) return WIFI_SAE_RX_REJECT;
    memcpy(s->peerScalar, b + 2, 32u);
    memcpy(s->peerElement, b + 34, 64u);
    s->state = WIFI_SAE_DERIVING;
    s->step = STEP_SHARED;
    return WIFI_SAE_RX_OK;
}

u32 WifiSae_BuildConfirm(WifiSae* s, u8* out, u32 cap) {
    if ((s->state != WIFI_SAE_CONFIRM_READY && s->state != WIFI_SAE_ACCEPTED) ||
        cap < WIFI_SAE_CONFIRM_LEN || s->sendConfirm == 0xFFFFu) return 0u;
    ++s->sendConfirm;
    WbPutLe16(out, s->sendConfirm);
    Confirm(s, s->sendConfirm, true, out + 2);
    return WIFI_SAE_CONFIRM_LEN;
}

WifiSaeRx WifiSae_RxConfirm(WifiSae* s, const u8* b, u32 len) {
    if (s->state != WIFI_SAE_CONFIRM_READY) return WIFI_SAE_RX_IGNORE;
    if (len < WIFI_SAE_CONFIRM_LEN) return WIFI_SAE_RX_REJECT;
    u8 want[32];
    Confirm(s, WbLe16(b), false, want);
    const bool ok = Wifi_ConstEqual(want, b + 2, 32u);
    Wifi_SecureZero(want, sizeof(want));
    if (!ok) return WIFI_SAE_RX_REJECT;
    s->state = WIFI_SAE_ACCEPTED;
    return WIFI_SAE_RX_OK;
}
