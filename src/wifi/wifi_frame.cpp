// SPDX-License-Identifier: GPL-3.0-or-later
// Tramas 802.11 (Wi-Fi W3). Escrito desde IEEE 802.11-2020, clausulas 9 y 12.
#include "wifi_frame.h"
#include "wifi_regdom.h"

#include <string.h>

static const u32 SUITE_CCMP = 0x000FAC04u;
static const u32 AKM_PSK    = 0x000FAC02u;
static const u32 AKM_PSK256 = 0x000FAC06u;
static const u32 AKM_SAE    = 0x000FAC08u;
static const u32 AKM_SAE_EXT = 0x000FAC18u;
static const u32 SUITE_BIP  = 0x000FAC06u;

void WifiElem_Begin(WifiElemIter* it, const u8* ies, u32 len) {
    memset(it, 0, sizeof(*it));
    it->p = ies;
    it->left = len;
}

bool WifiElem_Next(WifiElemIter* it) {
    if (it->left == 0u) return false;
    if (it->left < 2u || it->left - 2u < it->p[1]) {
        it->truncated = true;
        it->left = 0u;
        return false;
    }
    it->id = it->p[0];
    it->len = it->p[1];
    it->body = it->p + 2;
    it->p += 2u + it->len;
    it->left -= 2u + it->len;
    return true;
}

// Los campos que faltan al final valen lo de la norma: CCMP y 802.1X.
void Wifi_ParseRsn(const u8* b, u32 len, WifiRsnInfo* out) {
    memset(out, 0, sizeof(*out));
    out->present = true;
    out->group = SUITE_CCMP;
    out->groupMgmtOk = true;
    if (len < 2u || WbLe16(b) == 0u) return;
    u32 pos = 2u;
    bool pairwise = false, akm = false;
    if (len - pos >= 4u) {
        out->group = WbBe32(b + pos);
        pos += 4u;
    } else if (len != pos) {
        return;
    }
    for (int list = 0; list < 2 && pos < len; ++list) {
        if (len - pos < 2u) return;
        const u32 count = WbLe16(b + pos);
        pos += 2u;
        if (count > (len - pos) / 4u) return;
        for (u32 i = 0u; i < count; ++i, pos += 4u) {
            const u32 suite = WbBe32(b + pos);
            if (list == 0) {
                pairwise = true;
                if (suite == SUITE_CCMP) out->pairwiseCcmp = true;
            } else {
                akm = true;
                if (suite == AKM_PSK) out->akmPsk = true;
                else if (suite == AKM_PSK256) out->akmPskSha256 = true;
                else if (suite == AKM_SAE) out->akmSae = true;
                else if (suite == AKM_SAE_EXT) out->akmSaeExt = true;
                else out->akmOther = true;
            }
        }
    }
    if (!pairwise) out->pairwiseCcmp = true;
    if (!akm) out->akmOther = true;
    if (pos < len) {
        if (len - pos < 2u) return;
        const u16 caps = WbLe16(b + pos);
        out->mfpRequired = (caps & 0x0040u) != 0u;
        out->mfpCapable = (caps & 0x0080u) != 0u;
        pos += 2u;
    }
    if (pos < len) {
        if (len - pos < 2u) return;
        const u32 count = WbLe16(b + pos);
        pos += 2u;
        if (count > (len - pos) / 16u) return;
        pos += 16u * count;
    }
    if (pos < len) {
        if (len - pos < 4u) return;
        out->groupMgmtOk = WbBe32(b + pos) == SUITE_BIP;
    }
    out->valid = true;
}

static void AddRates(WifiBss* b, const u8* rates, u32 len) {
    for (u32 i = 0u; i < len; ++i) {
        const u8 v = static_cast<u8>(rates[i] & 0x7Fu);
        if (v >= 122u) {            // selectores de pertenencia, no tasas
            if (rates[i] == (0x80u | 123u)) b->saeH2eOnly = true;
            continue;
        }
        if (v != 0u && b->rateCount < sizeof(b->rates)) b->rates[b->rateCount++] = rates[i];
    }
}

bool Wifi_ParseBssIes(const u8* ies, u32 len, u8 band, u8 rxChannel, WifiBss* out) {
    WifiElemIter it;
    WifiElem_Begin(&it, ies, len);
    bool haveSsid = false;
    u8 dsChannel = 0u, htPrimary = 0u, vhtWidth = 0u;
    bool ht40 = false;
    out->band = band;
    while (WifiElem_Next(&it)) {
        const u8* b = it.body;
        switch (it.id) {
            case 0:
                if (haveSsid) break;
                if (it.len > 32u) return false;
                haveSsid = true;
                memcpy(out->ssid, b, it.len);
                out->ssidLen = it.len;
                // Oculta: longitud cero o todo ceros.
                {
                    u8 any = 0u;
                    for (u32 i = 0u; i < it.len; ++i) any = static_cast<u8>(any | b[i]);
                    if (any == 0u) out->ssidLen = 0u;
                }
                break;
            case 1:
            case 50:
                AddRates(out, b, it.len);
                break;
            case 3:
                if (it.len >= 1u) dsChannel = b[0];
                break;
            case 5:
                if (it.len >= 4u) out->dtimPeriod = b[1];
                break;
            case 7:
                if (it.len >= 3u && b[0] >= 'A' && b[0] <= 'Z' && b[1] >= 'A' && b[1] <= 'Z') {
                    out->country[0] = static_cast<char>(b[0]);
                    out->country[1] = static_cast<char>(b[1]);
                }
                break;
            case 45:
                if (it.len >= 26u) {
                    out->ht = true;
                    out->htCap = WbLe16(b);
                    out->htAmpdu = b[2];
                    memcpy(out->htRxMask, b + 3, sizeof(out->htRxMask));
                }
                break;
            case 48:
                if (out->rsn.present) break;
                Wifi_ParseRsn(b, it.len, &out->rsn);
                if (it.len + 2u <= sizeof(out->rsnIe)) {
                    memcpy(out->rsnIe, b - 2, it.len + 2u);
                    out->rsnIeLen = static_cast<u8>(it.len + 2u);
                }
                break;
            case 61:
                if (it.len >= 22u) {
                    htPrimary = b[0];
                    ht40 = (b[1] & 0x04u) != 0u && (b[1] & 0x03u) != 0u && (b[1] & 0x03u) != 2u;
                }
                break;
            case 191:
                if (it.len >= 12u && band == WIFI_BAND_5G) {
                    out->vht = true;
                    out->vhtCap = WbLe16(b) | (static_cast<u32>(WbLe16(b + 2)) << 16);
                    out->vhtRxMap = WbLe16(b + 4);
                }
                break;
            case 192:
                if (it.len >= 5u) vhtWidth = b[0];
                break;
            case 221:
                if (it.len >= 4u && b[0] == 0x00u && b[1] == 0x50u && b[2] == 0xF2u) {
                    if (b[3] == 1u) out->wpa1 = true;
                    if (b[3] == 2u && it.len >= 7u && (b[4] == 0u || b[4] == 1u)) out->wmm = true;
                }
                break;
            case 244:
                if (out->rsnxeLen != 0u || it.len == 0u) break;
                if (it.len + 2u <= sizeof(out->rsnxe)) {
                    memcpy(out->rsnxe, b - 2, it.len + 2u);
                    out->rsnxeLen = static_cast<u8>(it.len + 2u);
                    out->h2e = (b[0] & 0x20u) != 0u;
                }
                break;
            case 255:
                if (it.len >= 1u && b[0] == 35u) out->he = true;
                break;
            default:
                break;
        }
    }
    out->truncated = it.truncated;
    // En 2.4 GHz un canal se oye desde los vecinos: manda lo que dice la red.
    u8 ch = rxChannel;
    if (band == WIFI_BAND_2G && dsChannel != 0u) ch = dsChannel;
    else if (htPrimary != 0u) ch = htPrimary;
    if (!WifiReg_IsValidChannel(band, ch)) return false;
    out->channel = ch;
    if (!out->ht) out->vht = false;
    out->widthMhz = static_cast<u8>(!(out->ht && ht40) ? 20u : (out->vht && vhtWidth >= 1u && vhtWidth <= 3u) ? 80u : 40u);
    return haveSsid;
}

bool Wifi_ParseBeacon(const u8* f, u32 len, const WifiRxInfo* rx, WifiBss* out) {
    memset(out, 0, sizeof(*out));
    if (len < WIFI_MGMT_HDR + 12u || (f[0] != WIFI_FC_BEACON && f[0] != WIFI_FC_PROBE_RESP)) return false;
    if ((f[1] & 0x43u) != 0u) return false;                 // DS o cifrada: no es un beacon
    const u32 hdr = WIFI_MGMT_HDR + ((f[1] & 0x80u) != 0u ? 4u : 0u);
    if (len < hdr + 12u) return false;
    if ((f[16] & 1u) != 0u || memcmp(f + 10, f + 16, 6u) != 0) return false;
    memcpy(out->bssid, f + 16, 6u);
    out->beaconInterval = WbLe16(f + hdr + 8);
    out->capability = WbLe16(f + hdr + 10);
    if ((out->capability & 0x0003u) != 0x0001u) return false;   // solo infraestructura
    out->rssi = rx->rssi;
    return Wifi_ParseBssIes(f + hdr + 12, len - hdr - 12u, rx->band, rx->channel, out);
}

static WifiSecurity Choose(const WifiBss* b, u32 caps, u8 policy, bool saeKey, u8* akm, bool* mfp) {
    if (!b->rsn.present) {
        if (b->wpa1) return WIFI_SEC_UNSUP_WPA1;
        if ((b->capability & 0x0010u) != 0u) return WIFI_SEC_UNSUP_WEP;
        return policy == WIFI_POLICY_AUTO ? WIFI_SEC_OPEN : WIFI_SEC_UNSUP_POLICY;
    }
    if (!b->rsn.valid || b->rsnIeLen == 0u) return WIFI_SEC_UNSUP_INVALID;
    const bool pmf = (caps & WIFI_CAP_MFP) != 0u && b->rsn.groupMgmtOk;
    const bool cipher = b->rsn.pairwiseCcmp && b->rsn.group == SUITE_CCMP;
    const bool psk = b->rsn.akmPsk || (b->rsn.akmPskSha256 && pmf);
    const bool sae = b->rsn.akmSae && (b->rsn.mfpCapable || b->rsn.mfpRequired);
    if (policy != WIFI_POLICY_WPA2 && sae && pmf && b->h2e && saeKey) {
        if (!cipher) return WIFI_SEC_UNSUP_CIPHER;
        *akm = WIFI_AKM_SAE;
        *mfp = true;
        return WIFI_SEC_WPA3_SAE;
    }
    if (policy == WIFI_POLICY_WPA3 || !psk || b->saeH2eOnly) {
        if (b->rsn.akmSae || b->rsn.akmSaeExt) {
            if (policy == WIFI_POLICY_WPA2) return WIFI_SEC_UNSUP_POLICY;
            return !pmf || !b->rsn.akmSae ? WIFI_SEC_UNSUP_WPA3_ONLY : WIFI_SEC_UNSUP_WPA3_NO_H2E;
        }
        return psk ? WIFI_SEC_UNSUP_POLICY : WIFI_SEC_UNSUP_AKM;
    }
    if (b->rsn.mfpRequired && !pmf) return WIFI_SEC_UNSUP_PMF_REQUIRED;
    if (!cipher) return WIFI_SEC_UNSUP_CIPHER;
    // PMF solo si la red lo exige: en las demas no cambia nada de lo de antes.
    *mfp = b->rsn.mfpRequired;
    *akm = static_cast<u8>(b->rsn.akmPsk ? WIFI_AKM_PSK : WIFI_AKM_PSK_SHA256);
    return WIFI_SEC_WPA2_PSK;
}

void Wifi_ChooseSecurity(const WifiBss* b, u32 caps, u8 policy, bool saeKey, WifiSecChoice* out) {
    out->akm = 0u;
    out->mfp = false;
    out->sec = Choose(b, caps, policy, saeKey, &out->akm, &out->mfp);
}

WifiSecurity Wifi_Security(const WifiBss* b) {
    WifiSecChoice c;
    Wifi_ChooseSecurity(b, 0u, WIFI_POLICY_AUTO, true, &c);
    return c.sec;
}

u8 Wifi_NetSecurity(const WifiBss* b) {
    if (!b->rsn.present) {
        if (b->wpa1) return WIFI_NET_WPA1;
        return (b->capability & 0x0010u) != 0u ? WIFI_NET_WEP : WIFI_NET_OPEN;
    }
    if (!b->rsn.valid) return WIFI_NET_OTHER;
    const bool psk = b->rsn.akmPsk || b->rsn.akmPskSha256;
    const bool sae = b->rsn.akmSae || b->rsn.akmSaeExt;
    if (psk) return sae ? WIFI_NET_WPA2_WPA3 : WIFI_NET_WPA2;
    return sae ? WIFI_NET_WPA3 : WIFI_NET_ENTERPRISE;
}

const char* Wifi_SecurityName(WifiSecurity s) {
    switch (s) {
        case WIFI_SEC_OPEN:               return "abierta";
        case WIFI_SEC_WPA2_PSK:           return "WPA2-PSK";
        case WIFI_SEC_UNSUP_WEP:          return "WEP (no admitido)";
        case WIFI_SEC_UNSUP_WPA1:         return "WPA1 (no admitido)";
        case WIFI_SEC_WPA3_SAE:           return "WPA3-SAE";
        case WIFI_SEC_UNSUP_WPA3_ONLY:    return "WPA3 (este adaptador no puede)";
        case WIFI_SEC_UNSUP_PMF_REQUIRED: return "PMF obligatorio (este adaptador no puede)";
        case WIFI_SEC_UNSUP_WPA3_NO_H2E:  return "WPA3 sin H2E (no admitido)";
        case WIFI_SEC_UNSUP_POLICY:       return "sin la seguridad fijada para esta red";
        case WIFI_SEC_UNSUP_AKM:          return "autenticacion no admitida";
        case WIFI_SEC_UNSUP_CIPHER:       return "cifrado TKIP (no admitido)";
        default:                          return "RSN no valida";
    }
}

// --- Tabla -------------------------------------------------------------------

const WifiBss* WifiTable_Find(const WifiBssTable* t, const u8 bssid[6]) {
    for (int i = 0; i < t->count; ++i) {
        if (memcmp(t->e[i].bssid, bssid, 6u) == 0) return &t->e[i];
    }
    return NULL;
}

void WifiTable_Update(WifiBssTable* t, const WifiBss* b, const u8* keep, u32 nowMs) {
    WifiBss* slot = const_cast<WifiBss*>(WifiTable_Find(t, b->bssid));
    u8 ssid[32], ssidLen = 0u, dtim = 0u;
    if (slot) {
        // El beacon de una red oculta no borra el nombre que dio su probe response.
        if (b->ssidLen == 0u) {
            ssidLen = slot->ssidLen;
            memcpy(ssid, slot->ssid, sizeof(ssid));
        }
        dtim = slot->dtimPeriod;
    } else if (t->count < WIFI_MAX_BSS) {
        slot = &t->e[t->count++];
    } else {
        // Llena: primero salen las de busquedas anteriores; si todas son de ahora, la mas
        // debil. Por antiguedad se perdia la red de casa: los canales DFS se miran al final.
        for (int i = 0; i < t->count; ++i) {
            WifiBss* c = &t->e[i];
            if (keep && memcmp(c->bssid, keep, 6u) == 0) continue;
            const bool old = nowMs - c->lastSeenMs > WIFI_BSS_FRESH_MS;
            const bool bestOld = slot && nowMs - slot->lastSeenMs > WIFI_BSS_FRESH_MS;
            if (!slot || (old != bestOld ? old : c->rssi < slot->rssi)) slot = c;
        }
        if (!slot || (nowMs - slot->lastSeenMs <= WIFI_BSS_FRESH_MS && b->rssi <= slot->rssi)) return;
    }
    *slot = *b;
    if (ssidLen != 0u) {
        memcpy(slot->ssid, ssid, sizeof(ssid));
        slot->ssidLen = ssidLen;
    }
    if (slot->dtimPeriod == 0u) slot->dtimPeriod = dtim;
    slot->lastSeenMs = nowMs;
}

void WifiTable_Expire(WifiBssTable* t, u32 nowMs, u32 maxAgeMs) {
    int n = 0;
    for (int i = 0; i < t->count; ++i) {
        if (nowMs - t->e[i].lastSeenMs > maxAgeMs) continue;
        if (n != i) t->e[n] = t->e[i];
        ++n;
    }
    t->count = n;
}

// --- Datos -------------------------------------------------------------------

u32 Wifi_DataHeaderLen(const u8* f, u32 len) {
    if (len < 24u) return 0u;
    u32 n = 24u;
    if ((f[1] & 0x03u) == 0x03u) n += 6u;
    if ((f[0] & 0x80u) != 0u) {
        n += 2u;
        if ((f[1] & 0x80u) != 0u) n += 4u;      // HT Control
    }
    return len >= n ? n : 0u;
}

static bool BridgeTunnelType(u32 type) { return type == 0x80F3u || type == 0x8137u; }   // AARP, IPX

u32 Wifi_MsduToEthernet(const u8 da[6], const u8 sa[6], const u8* m, u32 len, u8* out, u32 cap) {
    static const u8 snap[5] = { 0xAA, 0xAA, 0x03, 0x00, 0x00 };
    bool strip = false;
    if (len >= 8u && memcmp(m, snap, 5u) == 0) {
        const u32 type = WbBe16(m + 6);
        strip = type >= 0x0600u && ((m[5] == 0x00u && !BridgeTunnelType(type)) || m[5] == 0xF8u);
    }
    if (strip) {
        if (len - 6u + 12u > cap) return 0u;
        memcpy(out, da, 6u);
        memcpy(out + 6, sa, 6u);
        memcpy(out + 12, m + 6, len - 6u);      // tipo y datos
        return len + 6u;
    }
    if (len < 3u || len > 1500u || len + 14u > cap) return 0u;  // 802.3: longitud y LLC
    memcpy(out, da, 6u);
    memcpy(out + 6, sa, 6u);
    WbPutBe16(out + 12, len);
    memcpy(out + 14, m, len);
    return len + 14u;
}

u32 Wifi_EthernetToMsdu(const u8* e, u32 len, u8* out, u32 cap) {
    if (len < 14u) return 0u;
    const u32 type = WbBe16(e + 12);
    if (type >= 0x0600u) {
        const u32 n = len - 12u;                // tipo y datos
        if (n + 6u > cap || n + 6u > WIFI_MAX_MSDU) return 0u;
        out[0] = 0xAA; out[1] = 0xAA; out[2] = 0x03; out[3] = 0x00; out[4] = 0x00;
        out[5] = static_cast<u8>(BridgeTunnelType(type) ? 0xF8u : 0x00u);
        memcpy(out + 6, e + 12, n);
        return n + 6u;
    }
    if (type < 3u || type > 1500u || type > len - 14u || type > cap) return 0u;
    memcpy(out, e + 14, type);
    return type;
}

bool Wifi_NextAmsdu(const u8* body, u32 len, u32* pos, const u8** da, const u8** sa,
                    const u8** msdu, u32* msduLen) {
    const u32 p = *pos;
    if (p >= len || len - p < 14u) return false;
    const u32 n = WbBe16(body + p + 12);
    if (n == 0u || n > len - p - 14u) return false;
    *da = body + p;
    *sa = body + p + 6;
    *msdu = body + p + 14;
    *msduLen = n;
    const u32 next = p + 14u + n;
    *pos = (next + 3u) & ~3u;
    return true;
}

// --- Tramas que se envian ----------------------------------------------------

struct Out {
    u8* p;
    u32 n;
    u32 cap;
    bool ok;
};

static void Put(Out* o, const u8* d, u32 n) {
    if (!o->ok || o->cap - o->n < n) { o->ok = false; return; }
    memcpy(o->p + o->n, d, n);
    o->n += n;
}
static void Put8(Out* o, u32 v) { const u8 b = static_cast<u8>(v); Put(o, &b, 1u); }
static void Put16(Out* o, u32 v) { u8 b[2]; WbPutLe16(b, v); Put(o, b, 2u); }

static void MgmtHeader(Out* o, u8* out, u32 cap, u8 fc, const u8* a1, const u8* a2, const u8* a3, u16 seq) {
    o->p = out; o->n = 0u; o->cap = cap; o->ok = true;
    Put8(o, fc);
    Put8(o, 0u);
    Put16(o, 0u);
    Put(o, a1, 6u);
    Put(o, a2, 6u);
    Put(o, a3, 6u);
    Put16(o, static_cast<u32>(seq & 0x0FFFu) << 4);
}
static u32 Finish(const Out* o) { return o->ok ? o->n : 0u; }

static const u8 kRates2g[12] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 };
static const u8 kRates5g[8]  = { 12, 18, 24, 36, 48, 72, 96, 108 };

static void PutRates(Out* o, const u8* rates, u32 count) {
    const u32 first = count < 8u ? count : 8u;
    Put8(o, 1u);
    Put8(o, first);
    Put(o, rates, first);
    if (count > first) {
        Put8(o, 50u);
        Put8(o, count - first);
        Put(o, rates + first, count - first);
    }
}

u32 Wifi_BuildProbeReq(u8* out, u32 cap, const u8 own[6], const u8* ssid, u8 ssidLen, u8 band, u16 seq) {
    static const u8 bcast[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    if (ssidLen > 32u) return 0u;
    Out o;
    MgmtHeader(&o, out, cap, WIFI_FC_PROBE_REQ, bcast, own, bcast, seq);
    Put8(&o, 0u);
    Put8(&o, ssidLen);
    Put(&o, ssid, ssidLen);
    if (band == WIFI_BAND_2G) PutRates(&o, kRates2g, sizeof(kRates2g));
    else PutRates(&o, kRates5g, sizeof(kRates5g));
    return Finish(&o);
}

u32 Wifi_BuildAuth(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u16 alg, u16 step, u16 status,
                   const u8* body, u32 bodyLen, u16 seq) {
    Out o;
    MgmtHeader(&o, out, cap, WIFI_FC_AUTH, bssid, own, bssid, seq);
    Put16(&o, alg);
    Put16(&o, step);
    Put16(&o, status);
    if (bodyLen != 0u) Put(&o, body, bodyLen);
    return Finish(&o);
}

u32 Wifi_BuildAuthOpen(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u16 seq) {
    return Wifi_BuildAuth(out, cap, own, bssid, 0u, 1u, 0u, NULL, 0u, seq);
}

u32 Wifi_BuildSaQuery(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], bool response, u16 id, u16 seq) {
    Out o;
    MgmtHeader(&o, out, cap, WIFI_FC_ACTION, bssid, own, bssid, seq);
    Put8(&o, 8u);
    Put8(&o, response ? 1u : 0u);
    Put16(&o, id);
    return Finish(&o);
}

u32 Wifi_BuildAddbaResp(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u8 token, u16 status, u16 params,
                        u16 timeout, u16 seq) {
    Out o;
    MgmtHeader(&o, out, cap, WIFI_FC_ACTION, bssid, own, bssid, seq);
    Put8(&o, 3u);
    Put8(&o, 1u);
    Put8(&o, token);
    Put16(&o, status);
    Put16(&o, params);
    Put16(&o, timeout);
    return Finish(&o);
}

u32 Wifi_BuildDeauth(u8* out, u32 cap, const u8 own[6], const u8 bssid[6], u16 reason, u16 seq) {
    Out o;
    MgmtHeader(&o, out, cap, WIFI_FC_DEAUTH, bssid, own, bssid, seq);
    Put16(&o, reason);
    return Finish(&o);
}

u8 Wifi_CommonRates(const WifiBss* b, u8 out[16], bool* basicOk) {
    const u8* ours = b->band == WIFI_BAND_2G ? kRates2g : kRates5g;
    const u32 n = b->band == WIFI_BAND_2G ? sizeof(kRates2g) : sizeof(kRates5g);
    u8 count = 0u;
    *basicOk = true;
    for (u32 i = 0u; i < b->rateCount; ++i) {
        const u8 r = static_cast<u8>(b->rates[i] & 0x7Fu);
        bool known = false, repeated = false;
        u32 k;
        for (k = 0u; k < n; ++k) known = known || ours[k] == r;
        for (k = 0u; k < count; ++k) repeated = repeated || (out[k] & 0x7Fu) == r;
        if (!known) {
            if ((b->rates[i] & 0x80u) != 0u) *basicOk = false;
        } else if (!repeated && count < 16u) {
            out[count++] = b->rates[i];
        }
    }
    return count;
}

u32 Wifi_BuildAssocReq(u8* out, u32 cap, const WifiAssocReqParams* p) {
    const WifiBss& b = *p->bss;
    u8 rates[16];
    bool basicOk;
    const u8 count = Wifi_CommonRates(&b, rates, &basicOk);
    if (count == 0u || !basicOk || p->ssidLen > 32u) return 0u;
    for (u8 i = 0u; i < count; ++i) rates[i] &= 0x7Fu;
    const bool spectrum = (b.capability & 0x0100u) != 0u && b.band == WIFI_BAND_5G;
    u32 capab = 0x0001u | (b.capability & 0x0010u);             // ESS y privacidad
    if (b.band == WIFI_BAND_2G) capab |= b.capability & 0x0420u; // preambulo y ranura cortos
    if (spectrum) capab |= 0x0100u;
    Out o;
    MgmtHeader(&o, out, cap, WIFI_FC_ASSOC_REQ, b.bssid, p->own, b.bssid, p->seq);
    Put16(&o, capab);
    Put16(&o, 10u);     // intervalo de escucha, en beacons
    Put8(&o, 0u);
    Put8(&o, p->ssidLen);
    Put(&o, p->ssid, p->ssidLen);
    PutRates(&o, rates, count);
    if (spectrum) {
        Put8(&o, 33u);
        Put8(&o, 2u);
        Put8(&o, 0u);
        Put8(&o, p->chan.maxDbm);
        int n = 0, i;
        for (i = 0; i < p->supportedCount; ++i) if (p->supported[i].band == WIFI_BAND_5G) ++n;
        Put8(&o, 36u);
        Put8(&o, static_cast<u32>(2 * n));
        for (i = 0; i < p->supportedCount; ++i) {
            if (p->supported[i].band != WIFI_BAND_5G) continue;
            Put8(&o, p->supported[i].primary);
            Put8(&o, 1u);
        }
    }
    if (p->rsnIe) Put(&o, p->rsnIe, p->rsnIeLen);
    if (p->ht) {
        Put8(&o, 45u);
        Put8(&o, sizeof(p->caps->htCap));
        Put(&o, p->caps->htCap, sizeof(p->caps->htCap));
    }
    if (p->vht) {
        Put8(&o, 191u);
        Put8(&o, sizeof(p->caps->vhtCap));
        Put(&o, p->caps->vhtCap, sizeof(p->caps->vhtCap));
    }
    if (p->rsnxe) Put(&o, p->rsnxe, p->rsnxeLen);
    if (b.wmm) {
        static const u8 wmm[9] = { 221, 7, 0x00, 0x50, 0xF2, 0x02, 0x00, 0x01, 0x00 };
        Put(&o, wmm, sizeof(wmm));
    }
    return Finish(&o);
}
