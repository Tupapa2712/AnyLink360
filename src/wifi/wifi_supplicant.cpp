// SPDX-License-Identifier: GPL-3.0-or-later
// Suplicante WPA2-PSK y WPA3-SAE (Wi-Fi W3 y W8). Procedencia y alcance en wifi_supplicant.h.
#include "wifi_supplicant.h"
#include "wifi_crypto.h"
#include "wifi_p256.h"

#include <string.h>

// Desplazamientos dentro de la trama EAPOL-Key, desde el byte de version EAPOL.
static const u32 OFF_DESC     = 4u;
static const u32 OFF_INFO     = 5u;
static const u32 OFF_KEYLEN   = 7u;
static const u32 OFF_REPLAY   = 9u;
static const u32 OFF_NONCE    = 17u;
static const u32 OFF_RSC      = 65u;
static const u32 OFF_MIC      = 81u;
static const u32 OFF_DATALEN  = 97u;
static const u32 OFF_DATA     = 99u;

static const u8  EAPOL_TYPE_KEY   = 3u;
static const u8  KEY_DESC_RSN     = 2u;
static const u16 KI_VERSION       = 0x0007u;
static const u16 KI_PAIRWISE      = 0x0008u;
static const u16 KI_INSTALL       = 0x0040u;
static const u16 KI_ACK           = 0x0080u;
static const u16 KI_MIC           = 0x0100u;
static const u16 KI_SECURE        = 0x0200u;
static const u16 KI_ERROR         = 0x0400u;
static const u16 KI_REQUEST       = 0x0800u;
static const u16 KI_ENCRYPTED     = 0x1000u;
static const u16 KI_SMK           = 0x2000u;

// Version de descriptor que corresponde a cada AKM (802.11, tabla 12-10).
static u16 KeyVersion(u8 akm) {
    return static_cast<u16>(akm == WIFI_AKM_SAE ? 0u : akm == WIFI_AKM_PSK_SHA256 ? 3u : 2u);
}

u32 WifiSupp_BuildRsne(u8* out, u32 cap, u8 akm, bool mfp, bool mfpRequired) {
    static const u8 rsne[28] = {
        0x30, 20, 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 4, 1, 0, 0x00, 0x0F, 0xAC, 2, 0, 0,
        0, 0, 0x00, 0x0F, 0xAC, 6
    };
    const u32 len = mfp ? 28u : 22u;
    if (cap < len) return 0u;
    memcpy(out, rsne, len);
    out[1] = static_cast<u8>(len - 2u);
    out[19] = akm;
    if (mfp) out[20] = static_cast<u8>(mfpRequired ? 0xC0u : 0x80u);
    return len;
}

void WifiSupp_DerivePtk(const u8 pmk[32], const u8 aa[6], const u8 spa[6],
                        const u8 anonce[32], const u8 snonce[32], u8 ptk[WIFI_PTK_LEN], u8 akm) {
    u8 data[76];
    const bool aaFirst = memcmp(aa, spa, 6u) < 0;
    memcpy(data, aaFirst ? aa : spa, 6u);
    memcpy(data + 6, aaFirst ? spa : aa, 6u);
    const bool aFirst = memcmp(anonce, snonce, 32u) < 0;
    memcpy(data + 12, aFirst ? anonce : snonce, 32u);
    memcpy(data + 44, aFirst ? snonce : anonce, 32u);
    if (akm == WIFI_AKM_PSK) Wifi_PrfSha1(pmk, 32u, "Pairwise key expansion", data, sizeof(data), ptk, WIFI_PTK_LEN);
    else Wifi_PrfSha256(pmk, 32u, "Pairwise key expansion", data, sizeof(data), ptk, WIFI_PTK_LEN);
}

void WifiSupp_Pmkid(const u8 pmk[32], const u8 aa[6], const u8 spa[6], u8 pmkid[16], u8 akm) {
    u8 data[20], digest[32];
    memcpy(data, "PMK Name", 8u);
    memcpy(data + 8, aa, 6u);
    memcpy(data + 14, spa, 6u);
    if (akm == WIFI_AKM_PSK) {
        Wifi_HmacSha1(pmk, 32u, data, sizeof(data), digest);
    } else {
        const WifiPart part = { data, sizeof(data) };
        Wifi_HmacSha256(pmk, 32u, &part, 1u, digest);
    }
    memcpy(pmkid, digest, 16u);
}

void WifiSupp_Mic(const u8 kck[16], const u8* eapol, u32 len, u8 mic[16], u8 akm) {
    static const u8 zero[16] = { 0 };
    if (akm != WIFI_AKM_PSK) {
        const WifiPart parts[3] = { { eapol, OFF_MIC }, { zero, 16u }, { eapol + OFF_DATALEN, len - OFF_DATALEN } };
        WifiAes aes;
        Wifi_AesSetKey(&aes, kck, 16u);
        Wifi_AesCmac(&aes, parts, 3u, mic);
        Wifi_SecureZero(&aes, sizeof(aes));
        return;
    }
    u8 digest[20];
    WifiHmacSha1 m;
    Wifi_HmacInit(&m, kck, 16u);
    Wifi_HmacUpdate(&m, eapol, OFF_MIC);
    Wifi_HmacUpdate(&m, zero, 16u);
    Wifi_HmacUpdate(&m, eapol + OFF_DATALEN, len - OFF_DATALEN);
    Wifi_HmacFinal(&m, digest);
    memcpy(mic, digest, 16u);
}

bool WifiSupp_ParseKeyData(const u8* d, u32 len, WifiKeyData* out) {
    memset(out, 0, sizeof(*out));
    u32 pos = 0u;
    while (pos < len) {
        // Relleno: 0xDD y ceros hasta el final.
        if (d[pos] == 0xDDu && (pos + 1u == len || d[pos + 1u] == 0u)) {
            for (u32 i = pos + 1u; i < len; ++i) {
                if (d[i] != 0u) return false;
            }
            return true;
        }
        if (len - pos < 2u || len - pos - 2u < d[pos + 1u]) return false;
        const u8 id = d[pos];
        const u32 n = d[pos + 1u];
        const u8* v = d + pos + 2u;
        if (id == 0x30u) {
            // Una segunda RSNE solo la usa el cambio de cifrado de FT: se ignora.
            if (!out->rsne) {
                out->rsne = d + pos;
                out->rsneLen = n + 2u;
            }
        } else if (id == 244u) {
            if (!out->rsnxe) {
                out->rsnxe = d + pos;
                out->rsnxeLen = n + 2u;
            }
        } else if (id == 0xDDu && n >= 4u && v[0] == 0x00u && v[1] == 0x0Fu && v[2] == 0xACu) {
            if (v[3] == 1u) {
                if (n < 6u || out->gtk) return false;
                out->gtkIndex = static_cast<u8>(v[4] & 3u);
                out->gtk = v + 6;
                out->gtkLen = n - 6u;
            } else if (v[3] == 4u) {
                if (n < 20u) return false;
                out->pmkid = v + 4;
            } else if (v[3] == 9u) {
                const u32 index = n >= 6u ? WbLe16(v + 4) : 0u;
                if (n != 28u || out->igtk || (index != 4u && index != 5u)) return false;
                out->igtkIndex = static_cast<u8>(index);
                out->ipn = v + 6;
                out->igtk = v + 12;
            }
        }
        pos += n + 2u;
    }
    return true;
}

bool WifiSupp_Start(WifiSupplicant* s, const WifiSuppOps* ops, const WifiSuppParams* p) {
    WifiSupp_Stop(s);
    if (!ops || !ops->send_eapol || !ops->install_key || !ops->random || !ops->event || !p->pmk ||
        p->ownRsneLen < 2u || p->ownRsneLen > WIFI_MAX_RSNE ||
        p->apRsneLen < 2u || p->apRsneLen > WIFI_MAX_RSNE ||
        (p->akm != WIFI_AKM_PSK && p->akm != WIFI_AKM_PSK_SHA256 && p->akm != WIFI_AKM_SAE) ||
        p->ownRsnxeLen > WIFI_MAX_RSNXE || p->apRsnxeLen > WIFI_MAX_RSNXE) return false;
    s->ops = *ops;
    memcpy(s->aa, p->aa, 6u);
    memcpy(s->spa, p->spa, 6u);
    memcpy(s->pmk, p->pmk, WIFI_PMK_LEN);
    memcpy(s->ownRsne, p->ownRsne, p->ownRsneLen);
    s->ownRsneLen = p->ownRsneLen;
    memcpy(s->apRsne, p->apRsne, p->apRsneLen);
    s->apRsneLen = p->apRsneLen;
    s->akm = p->akm;
    s->mfp = p->mfp;
    if (p->ownRsnxeLen != 0u) memcpy(s->ownRsnxe, p->ownRsnxe, p->ownRsnxeLen);
    s->ownRsnxeLen = p->ownRsnxeLen;
    if (p->apRsnxeLen != 0u) memcpy(s->apRsnxe, p->apRsnxe, p->apRsnxeLen);
    s->apRsnxeLen = p->apRsnxeLen;
    if (p->pmkid) memcpy(s->pmkid, p->pmkid, 16u);
    else WifiSupp_Pmkid(s->pmk, s->aa, s->spa, s->pmkid, s->akm);
    s->renewSnonce = true;
    s->state = WIFI_SUPP_WAIT_M1;
    return true;
}

void WifiSupp_Stop(WifiSupplicant* s) {
    Wifi_SecureZero(s, sizeof(*s));
}

// Contesta con la misma version EAPOL y el contador del mensaje recibido.
static bool SendReply(WifiSupplicant* s, const u8* req, u16 info, const u8* kck, const u8* nonce,
                      const u8* data, u32 dataLen, bool encrypted) {
    u8* t = s->tx;
    const u32 len = OFF_DATA + dataLen;
    memset(t, 0, OFF_DATA);
    t[0] = req[0] == 1u ? 1u : 2u;
    t[1] = EAPOL_TYPE_KEY;
    WbPutBe16(t + 2, len - 4u);
    t[OFF_DESC] = KEY_DESC_RSN;
    WbPutBe16(t + OFF_INFO, info);
    memcpy(t + OFF_REPLAY, req + OFF_REPLAY, 8u);
    if (nonce) memcpy(t + OFF_NONCE, nonce, WIFI_NONCE_LEN);
    WbPutBe16(t + OFF_DATALEN, dataLen);
    if (dataLen != 0u) memcpy(t + OFF_DATA, data, dataLen);
    WifiSupp_Mic(kck, t, len, t + OFF_MIC, s->akm);
    return s->ops.send_eapol(s->ops.ctx, t, len, encrypted);
}

static bool Encrypted(const WifiSupplicant* s, WifiEapolProtection prot) {
    // Si el driver no sabe si llego cifrada, manda si hay claves puestas.
    return prot == WIFI_EAPOL_UNKNOWN ? s->tkInstalled : prot == WIFI_EAPOL_ENCRYPTED;
}

static WifiSuppRx Fail(WifiSupplicant* s, WifiSuppRx why) {
    s->ops.event(s->ops.ctx, WIFI_SUPP_EV_FAILED, static_cast<u8>(why));
    return why;
}

static WifiSuppRx OnMessage1(WifiSupplicant* s, const u8* d, u32 dataLen, WifiEapolProtection prot) {
    static const u8 zero[32] = { 0 };
    if (memcmp(d + OFF_NONCE, zero, 32u) == 0) return WIFI_SUPP_RX_UNEXPECTED;
    WifiKeyData kd;
    if (WifiSupp_ParseKeyData(d + OFF_DATA, dataLen, &kd) && kd.pmkid) {
        s->pmkidMismatch = !Wifi_ConstEqual(s->pmkid, kd.pmkid, 16u);
    }
    // El SNonce se conserva mientras dure el saludo (un M1 repetido no cambia la
    // PTK) y se renueva cuando un M3 valido lo ha gastado.
    if (s->renewSnonce) {
        if (!s->ops.random(s->ops.ctx, s->snonce, WIFI_NONCE_LEN)) return Fail(s, WIFI_SUPP_RX_INTERNAL);
        s->renewSnonce = false;
    }
    memcpy(s->anonce, d + OFF_NONCE, WIFI_NONCE_LEN);
    WifiSupp_DerivePtk(s->pmk, s->aa, s->spa, s->anonce, s->snonce, s->tptk, s->akm);
    s->tptkSet = true;
    u8 ies[WIFI_MAX_RSNE + WIFI_MAX_RSNXE];
    memcpy(ies, s->ownRsne, s->ownRsneLen);
    memcpy(ies + s->ownRsneLen, s->ownRsnxe, s->ownRsnxeLen);
    if (!SendReply(s, d, static_cast<u16>(KeyVersion(s->akm) | KI_PAIRWISE | KI_MIC), s->tptk, s->snonce,
                   ies, s->ownRsneLen + s->ownRsnxeLen, Encrypted(s, prot))) return WIFI_SUPP_RX_INTERNAL;
    s->sentM2 = true;
    if (!s->completed) s->state = WIFI_SUPP_WAIT_M3;
    return WIFI_SUPP_RX_OK;
}

// Descifra los datos de clave en s->keyData y localiza la GTK.
static bool OpenKeyData(WifiSupplicant* s, const u8* d, u32 dataLen, WifiKeyData* kd) {
    if (dataLen < 24u || dataLen > WIFI_MAX_KEY_DATA + 8u) return false;
    if (!Wifi_KeyUnwrap(s->ptk + 16, 16u, d + OFF_DATA, dataLen, s->keyData)) return false;
    return WifiSupp_ParseKeyData(s->keyData, dataLen - 8u, kd) && kd->gtk && kd->gtkLen == 16u;
}

static bool InstallGtk(WifiSupplicant* s, const WifiKeyData& kd, const u8* rsc) {
    // Reinstalar la misma clave pondria a cero su contador de recepcion (KRACK).
    for (int i = 0; i < 4; ++i) {
        if (s->gtkSet[i] && Wifi_ConstEqual(s->gtk[i], kd.gtk, 16u)) {
            ++s->reinstallsRefused;
            return true;
        }
    }
    WifiKey k;
    memset(&k, 0, sizeof(k));
    k.type = WIFI_KEY_GROUP;
    k.index = kd.gtkIndex;
    k.len = 16u;
    memcpy(k.key, kd.gtk, 16u);
    memcpy(k.peer, s->aa, 6u);
    for (int b = 5; b >= 0; --b) k.rxPn = (k.rxPn << 8) | rsc[b];
    const bool ok = s->ops.install_key(s->ops.ctx, &k);
    Wifi_SecureZero(&k, sizeof(k));
    if (!ok) return false;
    memcpy(s->gtk[kd.gtkIndex], kd.gtk, 16u);
    s->gtkSet[kd.gtkIndex] = true;
    return true;
}

// IGTK de PMF. Sin ella, las tramas de gestion de grupo no se pueden comprobar y
// el nucleo las descarta; no es motivo para no conectar.
static bool InstallIgtk(WifiSupplicant* s, const WifiKeyData& kd) {
    if (!s->mfp || !kd.igtk) return true;
    for (int i = 0; i < 2; ++i) {
        if (s->igtkSet[i] && Wifi_ConstEqual(s->igtk[i], kd.igtk, 16u)) {
            ++s->reinstallsRefused;
            return true;
        }
    }
    WifiKey k;
    memset(&k, 0, sizeof(k));
    k.type = WIFI_KEY_IGTK;
    k.index = kd.igtkIndex;
    k.len = 16u;
    memcpy(k.key, kd.igtk, 16u);
    memcpy(k.peer, s->aa, 6u);
    for (int b = 5; b >= 0; --b) k.rxPn = (k.rxPn << 8) | kd.ipn[b];
    const bool ok = s->ops.install_key(s->ops.ctx, &k);
    Wifi_SecureZero(&k, sizeof(k));
    if (!ok) return false;
    memcpy(s->igtk[kd.igtkIndex - 4u], kd.igtk, 16u);
    s->igtkSet[kd.igtkIndex - 4u] = true;
    return true;
}

static bool InstallPtk(WifiSupplicant* s) {
    if (s->tkInstalled) {
        ++s->reinstallsRefused;
        return true;
    }
    WifiKey k;
    memset(&k, 0, sizeof(k));
    k.type = WIFI_KEY_PAIRWISE;
    k.len = 16u;
    memcpy(k.key, s->ptk + 32, 16u);
    memcpy(k.peer, s->aa, 6u);
    const bool ok = s->ops.install_key(s->ops.ctx, &k);
    Wifi_SecureZero(&k, sizeof(k));
    if (!ok) return false;
    s->tkInstalled = true;
    // El suplicante ya no la necesita: asi tampoco se puede reinstalar.
    Wifi_SecureZero(s->ptk + 32, 16u);
    return true;
}

static WifiSuppRx OnMessage3(WifiSupplicant* s, const u8* d, u32 dataLen, u16 info,
                             bool repeated, WifiEapolProtection prot) {
    if (memcmp(d + OFF_NONCE, s->ptkAnonce, WIFI_NONCE_LEN) != 0) return WIFI_SUPP_RX_UNEXPECTED;
    if ((info & (KI_INSTALL | KI_SECURE | KI_ENCRYPTED)) != (KI_INSTALL | KI_SECURE | KI_ENCRYPTED) ||
        WbBe16(d + OFF_KEYLEN) != 16u) return Fail(s, WIFI_SUPP_RX_UNSUPPORTED);
    WifiKeyData kd;
    if (!OpenKeyData(s, d, dataLen, &kd)) return Fail(s, WIFI_SUPP_RX_BAD_KEY_DATA);
    if (!kd.rsne || kd.rsneLen != s->apRsneLen || memcmp(kd.rsne, s->apRsne, kd.rsneLen) != 0) {
        return Fail(s, WIFI_SUPP_RX_RSNE_MISMATCH);
    }
    // Con SAE la RSNXE tambien va protegida: es donde se anuncia H2E.
    if (s->akm == WIFI_AKM_SAE &&
        (kd.rsnxeLen != s->apRsnxeLen || memcmp(kd.rsnxe ? kd.rsnxe : s->apRsnxe, s->apRsnxe, s->apRsnxeLen) != 0)) {
        return Fail(s, WIFI_SUPP_RX_RSNE_MISMATCH);
    }
    // M4 sale antes de poner la clave nueva, protegido igual que llego el M3:
    // si el punto de acceso lo repite sin cifrar es que aun no tiene la suya.
    if (!SendReply(s, d, static_cast<u16>(KeyVersion(s->akm) | KI_PAIRWISE | KI_MIC | KI_SECURE), s->ptk, NULL,
                   NULL, 0u, Encrypted(s, prot))) return WIFI_SUPP_RX_INTERNAL;
    s->renewSnonce = true;
    if (!InstallPtk(s) || !InstallGtk(s, kd, d + OFF_RSC) || !InstallIgtk(s, kd)) return Fail(s, WIFI_SUPP_RX_INTERNAL);
    s->state = WIFI_SUPP_DONE;
    if (repeated) return WIFI_SUPP_RX_RETRANSMISSION;
    const bool first = !s->completed;
    s->completed = true;
    s->ops.event(s->ops.ctx, static_cast<u8>(first ? WIFI_SUPP_EV_COMPLETED : WIFI_SUPP_EV_REKEYED), 0u);
    return WIFI_SUPP_RX_OK;
}

static WifiSuppRx OnGroupMessage1(WifiSupplicant* s, const u8* d, u32 dataLen, u16 info, WifiEapolProtection prot) {
    if ((info & (KI_SECURE | KI_ENCRYPTED)) != (KI_SECURE | KI_ENCRYPTED)) return WIFI_SUPP_RX_UNSUPPORTED;
    WifiKeyData kd;
    if (!OpenKeyData(s, d, dataLen, &kd)) return Fail(s, WIFI_SUPP_RX_BAD_KEY_DATA);
    bool isNew = true;
    for (int i = 0; i < 4; ++i) isNew = isNew && !(s->gtkSet[i] && Wifi_ConstEqual(s->gtk[i], kd.gtk, 16u));
    if (!InstallGtk(s, kd, d + OFF_RSC) || !InstallIgtk(s, kd)) return Fail(s, WIFI_SUPP_RX_INTERNAL);
    if (!SendReply(s, d, static_cast<u16>(KeyVersion(s->akm) | KI_MIC | KI_SECURE), s->ptk, NULL,
                   NULL, 0u, Encrypted(s, prot))) return WIFI_SUPP_RX_INTERNAL;
    if (!isNew) return WIFI_SUPP_RX_RETRANSMISSION;
    s->ops.event(s->ops.ctx, WIFI_SUPP_EV_REKEYED, 0u);
    return WIFI_SUPP_RX_OK;
}

WifiSuppRx WifiSupp_RxEapol(WifiSupplicant* s, const u8* data, u32 len, WifiEapolProtection prot) {
    if (s->state == WIFI_SUPP_IDLE) return WIFI_SUPP_RX_UNEXPECTED;
    if (len < 4u) return WIFI_SUPP_RX_BAD_LENGTH;
    if (data[1] != EAPOL_TYPE_KEY) return WIFI_SUPP_RX_NOT_KEY;
    const u32 total = 4u + WbBe16(data + 2);
    if (total > len || total < WIFI_EAPOL_KEY_MIN) return WIFI_SUPP_RX_BAD_LENGTH;
    const u32 dataLen = WbBe16(data + OFF_DATALEN);
    if (dataLen > total - WIFI_EAPOL_KEY_MIN) return WIFI_SUPP_RX_BAD_LENGTH;
    const u16 info = WbBe16(data + OFF_INFO);
    if (data[OFF_DESC] != KEY_DESC_RSN || (info & KI_VERSION) != KeyVersion(s->akm)) return WIFI_SUPP_RX_UNSUPPORTED;
    if ((info & KI_ACK) == 0u || (info & (KI_ERROR | KI_REQUEST | KI_SMK)) != 0u) return WIFI_SUPP_RX_UNEXPECTED;

    const bool pairwise = (info & KI_PAIRWISE) != 0u;
    const bool withMic = (info & KI_MIC) != 0u;
    if (s->replaySet && memcmp(data + OFF_REPLAY, s->replay, 8u) <= 0) return WIFI_SUPP_RX_REPLAY;

    if (!withMic) {
        if (!pairwise) return WIFI_SUPP_RX_UNEXPECTED;
        // Con las claves puestas, un M1 sin cifrar solo puede venir de un tercero
        // o de un punto de acceso que ya nos ha olvidado.
        if (s->tkInstalled && prot == WIFI_EAPOL_PLAIN) return WIFI_SUPP_RX_PLAINTEXT;
        return OnMessage1(s, data, dataLen, prot);
    }

    // El MIC decide a que saludo pertenece: al que esta en curso o al ya hecho.
    u8 mic[16];
    bool repeated = false;
    bool valid = false;
    if (pairwise && s->tptkSet) {
        WifiSupp_Mic(s->tptk, data, total, mic, s->akm);
        valid = Wifi_ConstEqual(mic, data + OFF_MIC, 16u);
        if (valid) {
            memcpy(s->ptk, s->tptk, WIFI_PTK_LEN);
            memcpy(s->ptkAnonce, s->anonce, WIFI_NONCE_LEN);
            Wifi_SecureZero(s->tptk, sizeof(s->tptk));
            s->tptkSet = false;
            s->ptkSet = true;
            s->tkInstalled = false;
        }
    }
    if (!valid && s->ptkSet) {
        WifiSupp_Mic(s->ptk, data, total, mic, s->akm);
        valid = Wifi_ConstEqual(mic, data + OFF_MIC, 16u);
        // Mismo saludo: una clave ya instalada no se vuelve a instalar.
        repeated = valid && s->tkInstalled;
    }
    if (!valid) return WIFI_SUPP_RX_BAD_MIC;
    memcpy(s->replay, data + OFF_REPLAY, 8u);
    s->replaySet = true;

    WifiSuppRx r;
    if (pairwise) {
        r = OnMessage3(s, data, dataLen, info, repeated, prot);
    } else if (!s->tkInstalled) {
        r = WIFI_SUPP_RX_UNEXPECTED;
    } else if (prot == WIFI_EAPOL_PLAIN) {
        r = WIFI_SUPP_RX_PLAINTEXT;
    } else {
        r = OnGroupMessage1(s, data, dataLen, info, prot);
    }
    Wifi_SecureZero(s->keyData, sizeof(s->keyData));
    return r;
}

// --- Clave de la red ---------------------------------------------------------

void WifiPmk_Init(WifiPmkCache* c) { Wifi_SecureZero(c, sizeof(*c)); }

static void PassCheck(const u8* ssid, u8 ssidLen, const char* pass, u32 passLen, u8 out[20]) {
    Wifi_HmacSha1(reinterpret_cast<const u8*>(pass), passLen, ssid, ssidLen, out);
}

static WifiPmkEntry* FindSsid(WifiPmkCache* c, const u8* ssid, u8 ssidLen) {
    for (int i = 0; i < WIFI_PMK_CACHE; ++i) {
        WifiPmkEntry& e = c->e[i];
        if (e.used && e.ssidLen == ssidLen && memcmp(e.ssid, ssid, ssidLen) == 0) return &e;
    }
    return NULL;
}

bool WifiPmk_Find(WifiPmkCache* c, const u8* ssid, u8 ssidLen, const char* pass, u32 passLen, u8 pmk[32]) {
    if (ssidLen > 32u) return false;
    WifiPmkEntry* e = FindSsid(c, ssid, ssidLen);
    if (!e) return false;
    u8 check[20];
    PassCheck(ssid, ssidLen, pass, passLen, check);
    if (!Wifi_ConstEqual(check, e->check, sizeof(check))) return false;
    e->age = ++c->clock;
    memcpy(pmk, e->pmk, WIFI_PMK_LEN);
    return true;
}

void WifiPmk_Store(WifiPmkCache* c, const u8* ssid, u8 ssidLen, const char* pass, u32 passLen, const u8 pmk[32]) {
    if (ssidLen > 32u) return;
    WifiPmkEntry* e = FindSsid(c, ssid, ssidLen);
    if (!e) {
        e = &c->e[0];
        for (int i = 0; i < WIFI_PMK_CACHE; ++i) {
            if (!c->e[i].used) { e = &c->e[i]; break; }
            if (c->e[i].age < e->age) e = &c->e[i];
        }
    }
    Wifi_SecureZero(e, sizeof(*e));
    memcpy(e->ssid, ssid, ssidLen);
    e->ssidLen = ssidLen;
    PassCheck(ssid, ssidLen, pass, passLen, e->check);
    memcpy(e->pmk, pmk, WIFI_PMK_LEN);
    e->age = ++c->clock;
    e->used = true;
}

void WifiPmk_Forget(WifiPmkCache* c, const u8* ssid, u8 ssidLen) {
    WifiPmkEntry* e = FindSsid(c, ssid, ssidLen);
    if (e) Wifi_SecureZero(e, sizeof(*e));
}

static int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

WifiPassKind WifiPmk_Classify(const char* pass, u32 len) {
    u32 i;
    if (!pass) return WIFI_PASS_INVALID;
    if (len == 64u) {
        for (i = 0u; i < len; ++i) if (HexDigit(pass[i]) < 0) return WIFI_PASS_INVALID;
        return WIFI_PASS_HEX;
    }
    if (len < 8u || len > 63u) return WIFI_PASS_INVALID;
    for (i = 0u; i < len; ++i) if (pass[i] < 32 || pass[i] > 126) return WIFI_PASS_INVALID;
    return WIFI_PASS_PHRASE;
}

bool WifiPmk_FromHex(const char* pass, u32 len, u8 pmk[32]) {
    if (WifiPmk_Classify(pass, len) != WIFI_PASS_HEX) return false;
    for (int i = 0; i < 32; ++i) {
        pmk[i] = static_cast<u8>((HexDigit(pass[2 * i]) << 4) | HexDigit(pass[2 * i + 1]));
    }
    return true;
}
