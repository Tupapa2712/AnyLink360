// SPDX-License-Identifier: GPL-3.0-or-later
// Nucleo Wi-Fi (W3). Ver wifi_core.h.
#include "wifi_core.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static const u32 ACTIVE_DWELL_MS   = 45u;
static const u32 PASSIVE_DWELL_MS  = 120u;     // un beacon cada 102,4 ms
static const u32 MGMT_TIMEOUT_MS   = 250u;
static const u8  MGMT_TRIES        = 6u;        // en 2,4 GHz se pierden varias seguidas
static const u32 HANDSHAKE_MS      = 8000u;
static const u8  EAPOL_RESENDS     = 12u;       // por saludo, ademas de las que pide el AP
static const u32 FW_CONNECT_MS     = 10000u;
static const u32 FW_SCAN_MS        = 15000u;
static const u32 LOSS_MIN_MS       = 1500u;
static const u32 LOSS_BEACONS      = 10u;
static const u32 LOSS_PROBE_MS     = 200u;
static const u8  LOSS_PROBES       = 5u;
static const u32 KEEPALIVE_MS      = 30000u;
static const u32 BSS_MAX_AGE_MS    = 30000u;
static const u32 ETHERTYPE_EAPOL   = 0x888Eu;
static const u32 SAE_TIMEOUT_MS    = 1000u;     // el AP tambien calcula
static const u8  SAE_TRIES         = 3u;
static const u8  SAE_MAX_TOKENS    = 3u;
static const u32 SA_QUERY_RETRY_MS = 206u;      // 201 TU
static const u32 SA_QUERY_MAX_MS   = 1024u;     // 1000 TU
static const u32 SA_QUERY_PAUSE_MS = 10000u;
static const u16 STATUS_CHALLENGE  = 15u;
static const u32 BA_GAP_MS         = 50u;       // lo que se espera a una trama perdida
static const u16 STATUS_REFUSED    = 37u;
static const u16 STATUS_BAD_PARAMS = 38u;

static bool Reached(u32 now, u32 when) { return static_cast<int>(now - when) >= 0; }
static bool SoftMac(const WifiCore* c) { return c->drv.info.style == WIFI_HAL_SOFTMAC; }
// Los canales los recorre el firmware.
static bool FwScan(const WifiCore* c) { return !SoftMac(c) || (c->drv.info.caps & WIFI_CAP_HW_SCAN) != 0u; }
static bool HwCrypto(const WifiCore* c) { return (c->drv.info.caps & WIFI_CAP_HW_CCMP) != 0u; }

static void Log(WifiCore* c, const char* fmt, ...) {
    if (!c->host.log) return;
    char line[200];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(line, sizeof(line) - 1u, fmt, ap);
    va_end(ap);
    line[sizeof(line) - 1u] = '\0';
    c->host.log(c->host.ctx, line);
}

const char* WifiCore_StateName(u8 s) {
    static const char* const names[] = {
        "apagado", "sin conexion", "buscando redes", "calculando la clave", "autenticando",
        "asociando", "saludo de claves", "conectado"
    };
    return s < sizeof(names) / sizeof(names[0]) ? names[s] : "?";
}

const char* WifiCore_ReasonName(u8 r) {
    static const char* const names[] = {
        "ninguno", "a peticion", "fallo del driver", "sin respuesta a la autenticacion",
        "autenticacion rechazada", "sin respuesta a la asociacion", "asociacion rechazada",
        "clave incorrecta (probable)", "el saludo WPA2 no termino", "saludo WPA2 no valido",
        "desconectado por el punto de acceso", "se perdio la senal", "WPA3 no termino",
        "el punto de acceso ya no tiene las claves"
    };
    return r < sizeof(names) / sizeof(names[0]) ? names[r] : "?";
}

static void SetState(WifiCore* c, u8 state, u8 reason) {
    c->state = state;
    c->lastReason = reason;
    if (c->host.state) c->host.state(c->host.ctx, state, reason);
}

static u16 NextMgmtSeq(WifiCore* c) {
    c->mgmtSeq = static_cast<u16>((c->mgmtSeq + 1u) & 0x0FFFu);
    return c->mgmtSeq;
}

static bool SendMgmt(WifiCore* c, u32 len) {
    return len != 0u && c->drv.ops->tx_mgmt(c->drv.ctx, c->txBuf, len);
}

// Desautenticacion, disociacion y accion: con PMF y las claves puestas van
// cifradas. Lo hace el chip si sabe; si no, aqui, con el mismo contador que los
// datos.
static bool SendRobust(WifiCore* c, u32 len) {
    if (len == 0u || !c->mfp || !c->ptk.set) return SendMgmt(c, len);
    u8* f = c->txBuf;
    f[1] |= 0x40u;
    if ((c->drv.info.caps & WIFI_CAP_HW_MGMT) != 0u) return SendMgmt(c, len);
    if (len + 16u > sizeof(c->txBuf) || c->txPn >= 0xFFFFFFFFFFFFull) return false;
    memmove(f + WIFI_MGMT_HDR + 8u, f + WIFI_MGMT_HDR, len - WIFI_MGMT_HDR);
    ++c->txPn;
    return Wifi_CcmpEncrypt(&c->ptk.aes, f, WIFI_MGMT_HDR, len - WIFI_MGMT_HDR, c->txPn, 0u) &&
           SendMgmt(c, len + 16u);
}

// Lo guardado se abrio con la clave anterior: su PN taparia los de la nueva.
static void BaDropHeld(WifiCore* c) {
    for (int i = 0; c->drv.rxBa && i < WIFI_BA_SESSIONS; ++i) {
        WifiRxBa* b = &c->drv.rxBa[i];
        for (u32 k = 0u; k < WIFI_BA_WINDOW; ++k) b->slot[k].len = 0u;
        b->held = 0u;
    }
}

static void BaReset(WifiCore* c) {
    BaDropHeld(c);
    for (int i = 0; c->drv.rxBa && i < WIFI_BA_SESSIONS; ++i) c->drv.rxBa[i].on = false;
}

static void ClearKeys(WifiCore* c) {
    BaReset(c);
    WifiSupp_Stop(&c->supp);
    c->drv.ops->clear_keys(c->drv.ctx);
    Wifi_SecureZero(&c->ptk, sizeof(c->ptk));
    Wifi_SecureZero(c->gtk, sizeof(c->gtk));
    Wifi_SecureZero(c->igtk, sizeof(c->igtk));
    WifiSae_Reset(&c->sae);
    Wifi_SecureZero(c->pmkid, sizeof(c->pmkid));
    Wifi_SecureZero(c->saeEarly, sizeof(c->saeEarly));
    c->saeEarlySet = false;
    c->saeTokens = 0u;
    c->mfp = false;
    c->akm = 0u;
    c->mgmtRxPn = 0u;
    c->saActive = c->saDone = false;
    Wifi_SecureZero(c->pmk, sizeof(c->pmk));
    Wifi_SecureZero(&c->pbkdf2, sizeof(c->pbkdf2));
    Wifi_SecureZero(c->pass, sizeof(c->pass));
    c->passLen = 0u;
    c->txPn = 0u;
}

// Suelta el enlace. tellAp: avisar con una desautenticacion (si hay a quien).
static void Leave(WifiCore* c, u8 reason, u16 apReason, bool tellAp) {
    static const u8 none[6] = { 0 };
    const u8 was = c->state;
    if (SoftMac(c)) {
        if (tellAp && was >= WIFI_ST_AUTH) {
            SendRobust(c, Wifi_BuildDeauth(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->bss.bssid,
                                           apReason, NextMgmtSeq(c)));
        }
        if (c->joined) {
            c->drv.ops->set_assoc(c->drv.ctx, NULL);
            c->drv.ops->set_bssid(c->drv.ctx, none);
        }
    } else if (c->joined && tellAp) {
        c->drv.ops->disconnect(c->drv.ctx, apReason);
    }
    c->joined = false;
    ClearKeys(c);
    Log(c, "Enlace cerrado en \"%s\": %s (codigo %u).", WifiCore_StateName(was), WifiCore_ReasonName(reason),
        static_cast<unsigned>(c->lastStatus));
    SetState(c, WIFI_ST_IDLE, reason);
}

bool WifiCore_Init(WifiCore* c, const WifiDriver* drv, const WifiCoreHost* host,
                   const WifiRegDomain* reg, u32 nowMs) {
    memset(c, 0, sizeof(*c));
    if (!WifiHal_Validate(drv) || !host || !host->random || !host->rx_eth || !reg || !reg->entry) return false;
    c->drv = *drv;
    c->host = *host;
    c->reg = *reg;
    c->nowMs = nowMs;
    BaReset(c);
    WifiPmk_Init(&c->pmkCache);
    c->channelCount = WifiReg_ScanList(&c->reg, drv->info.caps, c->channels, WIFI_MAX_CHANNELS);
    Log(c, "Driver %s (%s), pais %s, %d canales.", drv->info.name,
        SoftMac(c) ? "softMAC" : "fullMAC", c->reg.cc, c->channelCount);
    SetState(c, WIFI_ST_IDLE, WIFI_REASON_NONE);
    return true;
}

void WifiCore_Shutdown(WifiCore* c) {
    if (c->state == WIFI_ST_OFF) return;
    WifiCore_Disconnect(c, c->nowMs);
    SetState(c, WIFI_ST_OFF, WIFI_REASON_USER);
    if (c->drv.rxBa) Wifi_SecureZero(c->drv.rxBa, WIFI_BA_SESSIONS * sizeof(WifiRxBa));
    Wifi_SecureZero(c, sizeof(*c));
}

// --- Escaneo -----------------------------------------------------------------

static void SendProbes(WifiCore* c, u8 band) {
    SendMgmt(c, Wifi_BuildProbeReq(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, NULL, 0u, band, NextMgmtSeq(c)));
    if (c->scanSsidLen != 0u) {
        SendMgmt(c, Wifi_BuildProbeReq(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->scanSsid,
                                       c->scanSsidLen, band, NextMgmtSeq(c)));
    }
}

static void ScanFinish(WifiCore* c) {
    WifiTable_Expire(&c->table, c->nowMs, BSS_MAX_AGE_MS);
    Log(c, "Busqueda terminada: %d redes.", c->table.count);
    SetState(c, WIFI_ST_IDLE, WIFI_REASON_NONE);
}

static void ScanNext(WifiCore* c) {
    while (++c->scanIndex < c->channelCount) {
        const WifiChanDef& ch = c->channels[c->scanIndex];
        if (!c->drv.ops->set_channel(c->drv.ctx, &ch)) continue;    // canal que el chip no admite
        c->scanProbed = ch.passive == 0u;
        if (c->scanProbed) SendProbes(c, ch.band);
        c->dwellEndMs = c->nowMs + (ch.passive ? PASSIVE_DWELL_MS : ACTIVE_DWELL_MS);
        return;
    }
    ScanFinish(c);
}

WifiResult WifiCore_StartScan(WifiCore* c, const u8* hiddenSsid, u8 hiddenLen, u32 nowMs) {
    if (c->state != WIFI_ST_IDLE) return WIFI_ERR_STATE;
    if (hiddenLen > 32u || (hiddenLen != 0u && !hiddenSsid)) return WIFI_ERR_PARAM;
    c->nowMs = nowMs;
    c->scanSsidLen = hiddenLen;
    if (hiddenLen != 0u) memcpy(c->scanSsid, hiddenSsid, hiddenLen);
    if (FwScan(c)) {
        WifiScanRequest req;
        req.channels = c->channels;
        req.channelCount = c->channelCount;
        req.ssid = hiddenLen != 0u ? c->scanSsid : NULL;
        req.ssidLen = hiddenLen;
        if (!c->drv.ops->scan(c->drv.ctx, &req)) return WIFI_ERR_DRIVER;
        c->deadlineMs = nowMs + FW_SCAN_MS;
        SetState(c, WIFI_ST_SCANNING, WIFI_REASON_NONE);
        return WIFI_OK;
    }
    SetState(c, WIFI_ST_SCANNING, WIFI_REASON_NONE);
    c->scanIndex = -1;
    ScanNext(c);
    return WIFI_OK;
}

// --- Conexion ----------------------------------------------------------------

static bool StartJoin(WifiCore* c);

// A igualdad de nombre: 5 GHz si llega bien (deja libre la banda del Bluetooth).
static int Score(const WifiBss& b) {
    return b.rssi + (b.band == WIFI_BAND_5G && b.rssi >= -70 ? 25 : 0);
}

WifiResult WifiCore_Connect(WifiCore* c, const WifiConnectParams* p, u32 nowMs) {
    if (c->state != WIFI_ST_IDLE) return WIFI_ERR_STATE;
    if (!p || !p->ssid || p->ssidLen == 0u || p->ssidLen > 32u) return WIFI_ERR_PARAM;
    const bool withKey = p->pass != NULL;
    const WifiPassKind kind = withKey ? WifiPmk_Classify(p->pass, p->passLen) : WIFI_PASS_INVALID;
    // SAE admite claves de 1 a 64 bytes cualesquiera. Una PSK en hexadecimal no es
    // una clave de SAE, salvo que se fije WPA3 a mano.
    const bool saeKey = withKey && p->passLen != 0u && p->passLen <= WIFI_SAE_MAX_PASSWORD &&
                        (kind != WIFI_PASS_HEX || p->policy == WIFI_POLICY_WPA3);
    const u32 caps = c->drv.info.caps;
    if (withKey && kind == WIFI_PASS_INVALID &&
        (!saeKey || (caps & WIFI_CAP_MFP) == 0u || p->policy == WIFI_POLICY_WPA2)) return WIFI_ERR_KEY_FORMAT;
    c->nowMs = nowMs;

    const WifiBss* best = NULL;
    WifiChanDef bestChan;
    memset(&bestChan, 0, sizeof(bestChan));
    WifiSecChoice bestSec = { WIFI_SEC_OPEN, 0u, false };
    WifiResult why = WIFI_ERR_NOT_FOUND;
    for (int i = 0; i < c->table.count; ++i) {
        const WifiBss& b = c->table.e[i];
        if (b.ssidLen != p->ssidLen || memcmp(b.ssid, p->ssid, b.ssidLen) != 0) continue;
        if (p->bssid && memcmp(b.bssid, p->bssid, 6u) != 0) continue;
        WifiSecChoice pick;
        Wifi_ChooseSecurity(&b, caps, p->policy, saeKey || !withKey, &pick);
        const WifiSecurity sec = pick.sec;
        WifiChanDef chan;
        if (sec != WIFI_SEC_OPEN && sec != WIFI_SEC_WPA2_PSK && sec != WIFI_SEC_WPA3_SAE) {
            why = WIFI_ERR_SECURITY;
        } else if (sec == WIFI_SEC_OPEN && withKey) {
            why = WIFI_ERR_OPEN_NETWORK;
        } else if (sec != WIFI_SEC_OPEN && !withKey) {
            why = WIFI_ERR_KEY_NEEDED;
        } else if (sec == WIFI_SEC_WPA2_PSK && kind == WIFI_PASS_INVALID) {
            why = WIFI_ERR_KEY_FORMAT;
        } else if (WifiReg_Channel(&c->reg, b.band, b.channel, &chan) && (!best || Score(b) > Score(*best))) {
            best = &b;
            bestChan = chan;
            bestSec = pick;
        }
    }
    if (!best) return why;

    c->bss = *best;
    c->chan = bestChan;
    c->secure = withKey;
    memcpy(c->ssid, p->ssid, p->ssidLen);
    c->ssidLen = p->ssidLen;
    c->lastStatus = 0u;
    c->tries = 0u;
    c->rsneLen = 0u;
    const WifiBandCaps& band = c->drv.info.band[c->bss.band];
    const u8 width = !(band.ht && c->bss.ht && c->bss.wmm) ? 20u
                   : c->bss.widthMhz < band.maxWidthMhz ? c->bss.widthMhz : band.maxWidthMhz;
    WifiReg_ApplyWidth(&c->reg, &c->chan, width);
    Log(c, "Conectando a %02X:%02X:%02X:%02X:%02X:%02X, canal %u (%u MHz), %d dBm, %s%s.",
        c->bss.bssid[0], c->bss.bssid[1], c->bss.bssid[2], c->bss.bssid[3], c->bss.bssid[4], c->bss.bssid[5],
        static_cast<unsigned>(c->chan.primary), static_cast<unsigned>(c->chan.widthMhz),
        static_cast<int>(c->bss.rssi), Wifi_SecurityName(bestSec.sec), bestSec.mfp ? " con PMF" : "");
    c->akm = bestSec.akm;
    c->mfp = bestSec.mfp;

    if (c->secure) {
        c->rsneLen = WifiSupp_BuildRsne(c->rsne, sizeof(c->rsne), c->akm, c->mfp, c->bss.rsn.mfpRequired);
        if (c->akm == WIFI_AKM_SAE) {
            if (!WifiSae_Begin(&c->sae, c->ssid, c->ssidLen, reinterpret_cast<const u8*>(p->pass), p->passLen,
                               c->drv.info.mac, c->bss.bssid, c->host.random, c->host.ctx)) {
                ClearKeys(c);
                return WIFI_ERR_KEY_FORMAT;
            }
            SetState(c, WIFI_ST_KEY, WIFI_REASON_NONE);
            return WIFI_OK;
        }
        if (kind == WIFI_PASS_HEX) {
            WifiPmk_FromHex(p->pass, p->passLen, c->pmk);
        } else if (!WifiPmk_Find(&c->pmkCache, c->ssid, c->ssidLen, p->pass, p->passLen, c->pmk)) {
            memcpy(c->pass, p->pass, p->passLen);
            c->passLen = p->passLen;
            Wifi_Pbkdf2Begin(&c->pbkdf2, reinterpret_cast<const u8*>(p->pass), p->passLen,
                             c->ssid, c->ssidLen, 4096u, WIFI_PMK_LEN);
            SetState(c, WIFI_ST_KEY, WIFI_REASON_NONE);
            return WIFI_OK;
        }
    }
    return StartJoin(c) ? WIFI_OK : WIFI_ERR_DRIVER;
}

static const u8 kOwnRsnxe[3] = { 244u, 1u, 0x20u };     // SAE con hash-to-element

// Commit o confirm, segun por donde vaya el intercambio.
static void SendSae(WifiCore* c) {
    u8 body[WIFI_SAE_MAX_COMMIT];
    const bool commit = c->sae.state == WIFI_SAE_COMMIT_READY;
    const u32 n = commit ? WifiSae_BuildCommit(&c->sae, body, sizeof(body))
                         : WifiSae_BuildConfirm(&c->sae, body, sizeof(body));
    ++c->tries;
    c->deadlineMs = c->nowMs + SAE_TIMEOUT_MS;
    if (n == 0u) return;
    SendMgmt(c, Wifi_BuildAuth(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->bss.bssid, 3u,
                               static_cast<u16>(commit ? 1u : 2u),
                               static_cast<u16>(commit ? WIFI_SAE_STATUS_H2E : 0u), body, n, NextMgmtSeq(c)));
}

static void SendAuth(WifiCore* c) {
    if (c->akm == WIFI_AKM_SAE) {
        SendSae(c);
        return;
    }
    ++c->tries;
    c->deadlineMs = c->nowMs + MGMT_TIMEOUT_MS;
    SendMgmt(c, Wifi_BuildAuthOpen(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->bss.bssid, NextMgmtSeq(c)));
}

static bool SendAssoc(WifiCore* c) {
    const WifiBandCaps& caps = c->drv.info.band[c->bss.band];
    WifiAssocReqParams p;
    memset(&p, 0, sizeof(p));
    p.own = c->drv.info.mac;
    p.bss = &c->bss;
    p.ssid = c->ssid;
    p.ssidLen = c->ssidLen;
    p.chan = c->chan;
    p.caps = &caps;
    p.ht = caps.ht && c->bss.ht && c->bss.wmm;
    p.vht = p.ht && caps.vht && c->bss.vht && c->bss.band == WIFI_BAND_5G;
    p.rsnIe = c->secure ? c->rsne : NULL;
    p.rsnIeLen = c->rsneLen;
    if (c->akm == WIFI_AKM_SAE) {
        p.rsnxe = kOwnRsnxe;
        p.rsnxeLen = sizeof(kOwnRsnxe);
    }
    p.supported = c->channels;
    p.supportedCount = c->channelCount;
    p.seq = NextMgmtSeq(c);
    ++c->tries;
    c->deadlineMs = c->nowMs + MGMT_TIMEOUT_MS;
    const u32 len = Wifi_BuildAssocReq(c->txBuf, sizeof(c->txBuf), &p);
    if (len == 0u) return false;        // tasas obligatorias que no tenemos
    SendMgmt(c, len);
    return true;
}

static bool StartJoin(WifiCore* c) {
    const WifiHalOps& o = *c->drv.ops;
    c->joined = true;
    c->tries = 0u;
    c->lossProbes = 0u;
    if (SoftMac(c)) {
        if (!o.set_channel(c->drv.ctx, &c->chan) || !o.set_bssid(c->drv.ctx, c->bss.bssid)) {
            Leave(c, WIFI_REASON_DRIVER, 3u, false);
            return false;
        }
        SetState(c, WIFI_ST_AUTH, WIFI_REASON_NONE);
        SendAuth(c);
        return true;
    }
    WifiConnectRequest r;
    memcpy(r.bssid, c->bss.bssid, 6u);
    r.ssid = c->ssid;
    r.ssidLen = c->ssidLen;
    r.chan = c->chan;
    r.rsnIe = c->secure ? c->rsne : NULL;
    r.rsnIeLen = c->rsneLen;
    const bool fw4 = c->secure && (c->drv.info.caps & WIFI_CAP_FW_4WAY) != 0u;
    if ((fw4 && !o.set_pmk(c->drv.ctx, c->pmk)) || !o.connect(c->drv.ctx, &r)) {
        Leave(c, WIFI_REASON_DRIVER, 3u, false);
        return false;
    }
    c->deadlineMs = c->nowMs + FW_CONNECT_MS;
    SetState(c, WIFI_ST_ASSOC, WIFI_REASON_NONE);
    return true;
}

void WifiCore_Disconnect(WifiCore* c, u32 nowMs) {
    c->nowMs = nowMs;
    if (c->state == WIFI_ST_SCANNING) {
        if (FwScan(c)) c->drv.ops->scan_abort(c->drv.ctx);
        SetState(c, WIFI_ST_IDLE, WIFI_REASON_USER);
    } else if (c->state > WIFI_ST_SCANNING) {
        c->lastStatus = 0u;
        Leave(c, WIFI_REASON_USER, 3u, true);
    }
}

static void EnterConnected(WifiCore* c) {
    c->lastRxMs = c->nowMs;
    c->lastTxMs = c->nowMs;
    c->lossProbes = 0u;
    Log(c, "Conectado.");
    SetState(c, WIFI_ST_CONNECTED, WIFI_REASON_NONE);
}

// --- Suplicante --------------------------------------------------------------

static bool SendDataFrame(WifiCore* c, const u8 da[6], const u8 sa[6], const u8* eth, u32 ethLen, bool encrypt, u32 flags);

static bool SuppSend(void* ctx, const u8* eapol, u32 len, bool encrypted) {
    WifiCore* c = static_cast<WifiCore*>(ctx);
    u8 eth[14 + WIFI_MAX_EAPOL_TX];
    if (len > WIFI_MAX_EAPOL_TX) return false;
    memcpy(eth, c->bss.bssid, 6u);
    memcpy(eth + 6, c->drv.info.mac, 6u);
    WbPutBe16(eth + 12, ETHERTYPE_EAPOL);
    memcpy(eth + 14, eapol, len);
    if (!SoftMac(c)) {
        return c->drv.ops->tx_eth(c->drv.ctx, eth, 14u + len, WIFI_TX_EAPOL | (encrypted ? WIFI_TX_ENCRYPT : 0u));
    }
    if (!SendDataFrame(c, eth, eth + 6, eth, 14u + len, encrypted, WIFI_TX_EAPOL)) return false;
    if (c->eapolPending != 0xFFu) ++c->eapolPending;
    return true;
}

static bool SuppInstall(void* ctx, const WifiKey* key) {
    WifiCore* c = static_cast<WifiCore*>(ctx);
    if (key->type == WIFI_KEY_IGTK) {
        // BIP se comprueba siempre aqui; al chip solo le hace falta si no va a
        // dejar pasar esas tramas sin ella.
        WifiSwKey* g = &c->igtk[key->index & 1u];
        if (!Wifi_AesSetKey(&g->aes, key->key, key->len)) return false;
        g->rxPn[0] = key->rxPn;
        g->set = true;
        if ((c->drv.info.caps & WIFI_CAP_HW_MGMT) != 0u && !c->drv.ops->set_key(c->drv.ctx, key)) {
            Log(c, "PMF: el chip no acepto la clave de gestion de grupo.");
        }
        return true;
    }
    if (HwCrypto(c) || !SoftMac(c)) {
        if (!c->drv.ops->set_key(c->drv.ctx, key)) return false;
    }
    WifiSwKey* k = key->type == WIFI_KEY_PAIRWISE ? &c->ptk : &c->gtk[key->index & 3u];
    if ((!HwCrypto(c) || (c->mfp && key->type == WIFI_KEY_PAIRWISE)) &&
        !Wifi_AesSetKey(&k->aes, key->key, key->len)) return false;
    for (int i = 0; i < 16; ++i) k->rxPn[i] = key->rxPn;
    k->set = true;
    if (key->type == WIFI_KEY_PAIRWISE) {
        c->txPn = 0u;
        c->mgmtRxPn = 0u;
        BaDropHeld(c);
    }
    return true;
}

static bool SuppRandom(void* ctx, u8* out, u32 len) {
    WifiCore* c = static_cast<WifiCore*>(ctx);
    return c->host.random(c->host.ctx, out, len);
}

static void SuppEvent(void* ctx, u8 event, u8 cause) {
    WifiCore* c = static_cast<WifiCore*>(ctx);
    if (event == WIFI_SUPP_EV_COMPLETED) {
        if (c->state == WIFI_ST_HANDSHAKE) EnterConnected(c);
    } else if (event == WIFI_SUPP_EV_REKEYED) {
        Log(c, "Claves renovadas.");
    } else {
        // No se puede borrar el suplicante desde dentro: se cierra al volver.
        Log(c, "Saludo de claves no valido (causa %u).", static_cast<unsigned>(cause));
        c->pendingFail = WIFI_REASON_HANDSHAKE_FAILED;
    }
}

static void RxEapol(WifiCore* c, const u8* data, u32 len, WifiEapolProtection prot) {
    if (!c->secure || (c->state != WIFI_ST_HANDSHAKE && c->state != WIFI_ST_CONNECTED)) return;
    c->pendingFail = WIFI_REASON_NONE;
    const bool joining = c->state == WIFI_ST_HANDSHAKE;
    const WifiSuppRx r = WifiSupp_RxEapol(&c->supp, data, len, prot);
    if (joining) {
        if (r == WIFI_SUPP_RX_BAD_MIC) c->eapolBadMic = true;
        Log(c, "Saludo: recibido %04X (%u bytes), resultado %u.",
            len < 7u ? 0u : static_cast<unsigned>(WbBe16(data + 5)), static_cast<unsigned>(len),
            static_cast<unsigned>(r));
    }
    if (r != WIFI_SUPP_RX_OK && r != WIFI_SUPP_RX_RETRANSMISSION) ++c->stats.eapolRejected;
    if (c->pendingFail != WIFI_REASON_NONE) {
        Leave(c, c->pendingFail, static_cast<u16>(r == WIFI_SUPP_RX_RSNE_MISMATCH ? 17u : 1u), true);
    }
}

static void Associated(WifiCore* c) {
    int i;
    for (i = 0; i < 17; ++i) c->rxSeq[i] = 0xFFFFu;
    c->lastRxMs = c->nowMs;
    c->lastTxMs = c->nowMs;
    if (!c->secure || (c->drv.info.caps & WIFI_CAP_FW_4WAY) != 0u) {
        EnterConnected(c);
        return;
    }
    WifiSuppOps ops;
    ops.ctx = c;
    ops.send_eapol = SuppSend;
    ops.install_key = SuppInstall;
    ops.random = SuppRandom;
    ops.event = SuppEvent;
    WifiSuppParams p;
    memcpy(p.aa, c->bss.bssid, 6u);
    memcpy(p.spa, c->drv.info.mac, 6u);
    p.pmk = c->pmk;
    p.ownRsne = c->rsne;
    p.ownRsneLen = c->rsneLen;
    p.apRsne = c->bss.rsnIe;
    p.apRsneLen = c->bss.rsnIeLen;
    p.akm = c->akm;
    p.mfp = c->mfp;
    const bool sae = c->akm == WIFI_AKM_SAE;
    p.pmkid = sae ? c->pmkid : NULL;
    p.ownRsnxe = kOwnRsnxe;
    p.ownRsnxeLen = sae ? sizeof(kOwnRsnxe) : 0u;
    p.apRsnxe = c->bss.rsnxe;
    p.apRsnxeLen = c->bss.rsnxeLen;
    c->eapolAcked = c->eapolLost = c->eapolPending = c->eapolResent = 0u;
    c->eapolBadMic = false;
    c->deadlineMs = c->nowMs + HANDSHAKE_MS;
    SetState(c, WIFI_ST_HANDSHAKE, WIFI_REASON_NONE);
    if (!WifiSupp_Start(&c->supp, &ops, &p)) Leave(c, WIFI_REASON_HANDSHAKE_FAILED, 1u, true);
}

void WifiCore_OnEapolSent(WifiCore* c, bool acked) {
    if (c->state != WIFI_ST_HANDSHAKE) return;
    u8& n = acked ? c->eapolAcked : c->eapolLost;
    if (n != 0xFFu) ++n;
    if (c->eapolPending != 0u) --c->eapolPending;
    // El AP tarda 1 s en repetir el M1 y se rinde a los 4: el M2 perdido se repite ya,
    // si no hay otro de camino. Es el mismo mensaje, con el contador del ultimo M1.
    const WifiSupplicant& s = c->supp;
    const bool again = !acked && c->eapolPending == 0u && s.sentM2 && s.state == WIFI_SUPP_WAIT_M3 &&
                       c->eapolResent < EAPOL_RESENDS && SuppSend(c, s.tx, 4u + WbBe16(s.tx + 2), false);
    if (again) ++c->eapolResent;
    Log(c, "Saludo: respuesta %s por el punto de acceso%s.", acked ? "recibida" : "NO recibida",
        again ? "; se repite" : "");
}

// Si el AP no contesta a nuestro M2, o corta en ese punto, la clave no es buena.
// Salvo que se sepa que el M2 no le llego, o que lo dio por bueno (mando el M3).
static u8 HandshakeReason(const WifiCore* c, u8 other) {
    const WifiSupplicant& s = c->supp;
    if (!s.sentM2 || s.ptkSet) return other;
    if (c->eapolBadMic) return WIFI_REASON_HANDSHAKE_FAILED;
    if (c->eapolLost != 0u && c->eapolAcked == 0u) return WIFI_REASON_HANDSHAKE_TIMEOUT;
    return WIFI_REASON_WRONG_KEY;
}

// --- Reloj -------------------------------------------------------------------

static void SendSaQuery(WifiCore* c, bool response, u16 id) {
    SendRobust(c, Wifi_BuildSaQuery(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->bss.bssid, response, id,
                                    NextMgmtSeq(c)));
}

// Un aviso de desconexion sin proteger no se cree, pero puede ser de un AP que
// se reinicio: se le pregunta y, si no sabe contestar, se corta (802.11, 11.13).
static void StartSaQuery(WifiCore* c) {
    if (c->saActive || (c->saDone && c->nowMs - c->saDoneMs < SA_QUERY_PAUSE_MS)) return;
    c->saActive = true;
    c->saStartMs = c->saLastMs = c->nowMs;
    ++c->saId;
    SendSaQuery(c, false, c->saId);
}

static void BaTick(WifiCore* c);

static void TickConnected(WifiCore* c) {
    if (!SoftMac(c)) return;            // el firmware vigila el enlace
    BaTick(c);
    if (c->state != WIFI_ST_CONNECTED) return;
    if (c->saActive) {
        if (c->nowMs - c->saStartMs >= SA_QUERY_MAX_MS) {
            c->lastStatus = 0u;
            Leave(c, WIFI_REASON_SA_QUERY, 3u, true);
            return;
        }
        if (c->nowMs - c->saLastMs >= SA_QUERY_RETRY_MS) {
            c->saLastMs = c->nowMs;
            SendSaQuery(c, false, c->saId);
        }
    }
    u32 limit = LOSS_BEACONS * c->bss.beaconInterval;
    if (limit < LOSS_MIN_MS) limit = LOSS_MIN_MS;
    if (limit > 10000u) limit = 10000u;
    if (c->nowMs - c->lastRxMs > limit) {
        if (c->lossProbes == 0u || c->nowMs - c->lastProbeMs >= LOSS_PROBE_MS) {
            if (c->lossProbes >= LOSS_PROBES) {
                c->lastStatus = 0u;
                Leave(c, WIFI_REASON_BEACON_LOSS, 4u, true);
                return;
            }
            ++c->lossProbes;
            c->lastProbeMs = c->nowMs;
            const u32 len = Wifi_BuildProbeReq(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->ssid,
                                               c->ssidLen, c->bss.band, NextMgmtSeq(c));
            if (len != 0u) {
                memcpy(c->txBuf + 4, c->bss.bssid, 6u);     // dirigido a nuestro AP
                memcpy(c->txBuf + 16, c->bss.bssid, 6u);
                SendMgmt(c, len);
            }
        }
    }
    if (c->nowMs - c->lastTxMs > KEEPALIVE_MS) {
        c->lastTxMs = c->nowMs;
        memset(c->txBuf, 0, 24u);
        c->txBuf[0] = 0x48u;            // Null: datos sin contenido, no se cifra
        c->txBuf[1] = 0x01u;
        memcpy(c->txBuf + 4, c->bss.bssid, 6u);
        memcpy(c->txBuf + 10, c->drv.info.mac, 6u);
        memcpy(c->txBuf + 16, c->bss.bssid, 6u);
        c->dataSeq = static_cast<u16>((c->dataSeq + 1u) & 0x0FFFu);
        WbPutLe16(c->txBuf + 22, static_cast<u32>(c->dataSeq) << 4);
        c->drv.ops->tx_data(c->drv.ctx, c->txBuf, 24u, 0u);
    }
}

static void RxSaeConfirm(WifiCore* c, const u8* body, u32 len);

static void TickSaeKeys(WifiCore* c) {
    const WifiSaeState st = WifiSae_Step(&c->sae);
    if (st == WIFI_SAE_FAILED) {
        Leave(c, WIFI_REASON_SAE_FAILED, 3u, false);
    } else if (st == WIFI_SAE_CONFIRM_READY) {
        c->tries = 0u;
        SendSae(c);
        if (c->saeEarlySet) {
            c->saeEarlySet = false;
            RxSaeConfirm(c, c->saeEarly, sizeof(c->saeEarly));
        }
    }
}

// Con SAE, un AP que se calla tras nuestro confirm es que no lo pudo comprobar.
static u8 AuthTimeoutReason(const WifiCore* c) {
    return static_cast<u8>(c->akm == WIFI_AKM_SAE && c->sae.state == WIFI_SAE_CONFIRM_READY
                               ? WIFI_REASON_WRONG_KEY : WIFI_REASON_AUTH_TIMEOUT);
}

void WifiCore_Tick(WifiCore* c, u32 nowMs) {
    c->nowMs = nowMs;
    switch (c->state) {
        case WIFI_ST_SCANNING:
            if (!FwScan(c)) {
                if (Reached(nowMs, c->dwellEndMs)) ScanNext(c);
            } else if (Reached(nowMs, c->deadlineMs)) {
                Log(c, "El firmware no termino la busqueda.");
                c->drv.ops->scan_abort(c->drv.ctx);
                ScanFinish(c);
            }
            break;
        case WIFI_ST_KEY:
            if (c->akm == WIFI_AKM_SAE) {
                const WifiSaeState st = WifiSae_Step(&c->sae);
                if (st == WIFI_SAE_COMMIT_READY) StartJoin(c);
                else if (st == WIFI_SAE_FAILED) Leave(c, WIFI_REASON_SAE_FAILED, 3u, false);
                break;
            }
            if (Wifi_Pbkdf2Step(&c->pbkdf2, WIFI_PBKDF2_PER_TICK)) {
                memcpy(c->pmk, c->pbkdf2.out, WIFI_PMK_LEN);
                WifiPmk_Store(&c->pmkCache, c->ssid, c->ssidLen, c->pass, c->passLen, c->pmk);
                Wifi_SecureZero(&c->pbkdf2, sizeof(c->pbkdf2));
                Wifi_SecureZero(c->pass, sizeof(c->pass));
                c->passLen = 0u;
                StartJoin(c);
            }
            break;
        case WIFI_ST_AUTH:
            if (c->akm == WIFI_AKM_SAE && c->sae.state == WIFI_SAE_DERIVING) {
                TickSaeKeys(c);
                break;
            }
            if (!Reached(nowMs, c->deadlineMs)) break;
            if (c->tries >= (c->akm == WIFI_AKM_SAE ? SAE_TRIES : MGMT_TRIES)) {
                Leave(c, AuthTimeoutReason(c), 3u, false);
            } else {
                SendAuth(c);
            }
            break;
        case WIFI_ST_ASSOC:
            if (!Reached(nowMs, c->deadlineMs)) break;
            if (!SoftMac(c) || c->tries >= MGMT_TRIES) Leave(c, WIFI_REASON_ASSOC_TIMEOUT, 3u, true);
            else SendAssoc(c);
            break;
        case WIFI_ST_HANDSHAKE:
            if (Reached(nowMs, c->deadlineMs)) {
                Leave(c, HandshakeReason(c, WIFI_REASON_HANDSHAKE_TIMEOUT), 15u, true);
            }
            break;
        case WIFI_ST_CONNECTED:
            TickConnected(c);
            break;
        default:
            break;
    }
}

// --- Envio -------------------------------------------------------------------

static bool SendDataFrame(WifiCore* c, const u8 da[6], const u8 sa[6], const u8* eth, u32 ethLen, bool encrypt, u32 flags) {
    u8* f = c->txBuf;
    const u32 hdr = c->qos ? 26u : 24u;
    const bool hw = HwCrypto(c);
    const bool hwIv = hw && (c->drv.info.caps & WIFI_CAP_HW_CCMP_IV) != 0u;
    const bool hostIv = hwIv && c->mfp && (c->drv.info.caps & WIFI_CAP_MFP_HOST_IV) != 0u;
    const u32 iv = encrypt && (!hwIv || hostIv) ? 8u : 0u;
    if (encrypt && !c->ptk.set) return false;
    // Deja sitio para el MIC detras.
    const u32 n = Wifi_EthernetToMsdu(eth, ethLen, f + hdr + iv, sizeof(c->txBuf) - hdr - iv - 8u);
    if (n == 0u) return false;
    f[0] = static_cast<u8>(c->qos ? 0x88u : 0x08u);
    f[1] = static_cast<u8>(0x01u | (encrypt ? 0x40u : 0u));
    f[2] = f[3] = 0u;
    memcpy(f + 4, c->bss.bssid, 6u);
    memcpy(f + 10, sa, 6u);
    memcpy(f + 16, da, 6u);
    c->dataSeq = static_cast<u16>((c->dataSeq + 1u) & 0x0FFFu);
    WbPutLe16(f + 22, static_cast<u32>(c->dataSeq) << 4);
    if (c->qos) {
        // El saludo, con la prioridad mas alta, como hace Linux; lo demas, todo igual.
        f[24] = static_cast<u8>((flags & WIFI_TX_EAPOL) != 0u ? 7u : 0u);
        f[25] = 0u;
    }
    u32 len = hdr + iv + n;
    if (encrypt && iv != 0u) {
        // El PN no se repite nunca con la misma clave; agotado, no se envia mas.
        if (c->txPn >= 0xFFFFFFFFFFFFull) return false;
        ++c->txPn;
        if (hw) {
            Wifi_CcmpHeader(f + hdr, c->txPn, 0u);
        } else {
            if (!Wifi_CcmpEncrypt(&c->ptk.aes, f, hdr, n, c->txPn, 0u)) return false;
            len += 8u;
        }
    }
    if ((da[0] & 1u) != 0u) flags |= WIFI_TX_GROUP;
    if (encrypt && hw) flags |= WIFI_TX_ENCRYPT;
    if (encrypt && hostIv) flags |= WIFI_TX_HOST_IV;
    if (!c->drv.ops->tx_data(c->drv.ctx, f, len, flags)) return false;
    c->lastTxMs = c->nowMs;
    return true;
}

bool WifiCore_SendEthernet(WifiCore* c, const u8* eth, u32 len, u32 nowMs) {
    c->nowMs = nowMs;
    bool ok = false;
    // Solo con nuestra MAC de origen; EAPOL es cosa del suplicante.
    if (c->state == WIFI_ST_CONNECTED && len >= 14u && len <= 1514u &&
        memcmp(eth + 6, c->drv.info.mac, 6u) == 0 && WbBe16(eth + 12) != ETHERTYPE_EAPOL) {
        if (SoftMac(c)) {
            ok = SendDataFrame(c, eth, eth + 6, eth, len, c->secure, 0u);
        } else {
            ok = c->drv.ops->tx_eth(c->drv.ctx, eth, len, (c->secure ? WIFI_TX_ENCRYPT : 0u) |
                                                          ((eth[0] & 1u) != 0u ? WIFI_TX_GROUP : 0u));
        }
    }
    if (ok) ++c->stats.txData; else ++c->stats.txDropped;
    return ok;
}

// --- Recepcion de datos ------------------------------------------------------

static void DeliverMsdu(WifiCore* c, const u8* da, const u8* sa, const u8* msdu, u32 len,
                        WifiEapolProtection prot, bool amsdu) {
    const u32 n = Wifi_MsduToEthernet(da, sa, msdu, len, c->ethBuf, sizeof(c->ethBuf));
    const bool own = memcmp(da, c->drv.info.mac, 6u) == 0;
    if (n == 0u || (!own && (da[0] & 1u) == 0u)) {
        ++c->stats.rxDropped;
        return;
    }
    if (WbBe16(c->ethBuf + 12) == ETHERTYPE_EAPOL) {
        // Solo dirigido a nosotros, del AP y en una trama entera.
        if (own && !amsdu && memcmp(sa, c->bss.bssid, 6u) == 0) RxEapol(c, c->ethBuf + 14, n - 14u, prot);
        else ++c->stats.eapolRejected;
        return;
    }
    if (c->state != WIFI_ST_CONNECTED || (c->secure && prot != WIFI_EAPOL_ENCRYPTED)) {
        ++c->stats.rxDropped;
        return;
    }
    ++c->stats.rxData;
    c->host.rx_eth(c->host.ctx, c->ethBuf, n);
}

static bool IsPlainEapol(const u8* body, u32 len) {
    static const u8 llc[8] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00, 0x88, 0x8E };
    return len >= 8u && memcmp(body, llc, 8u) == 0;
}

// Descifra (o comprueba lo que hizo el hardware) y controla la repeticion.
static bool OpenProtected(WifiCore* c, u8* f, u32 hdr, u32* len, const WifiRxInfo* rx, u8 tid, bool group) {
    const bool done = (rx->flags & WIFI_RX_DECRYPTED) != 0u;
    const bool stripped = done && (rx->flags & WIFI_RX_IV_STRIPPED) != 0u;
    u64 pn = rx->pn;
    u8 keyId = 0u;
    if (!stripped) {
        if (*len < hdr + 8u || !Wifi_CcmpParseHeader(f + hdr, &pn, &keyId)) return false;
    } else if ((rx->flags & WIFI_RX_PN_VALID) == 0u) {
        ++c->stats.rxReplays;       // sin PN no se puede descartar una repeticion
        return false;
    }
    WifiSwKey* k = &c->ptk;
    if (group) {
        if (stripped) {
            // Sin el identificador no se sabe cual: vale la que acepte ese PN.
            k = NULL;
            for (int i = 0; i < 4; ++i) if (c->gtk[i].set && pn > c->gtk[i].rxPn[tid]) k = &c->gtk[i];
            if (!k) { ++c->stats.rxReplays; return false; }
        } else {
            k = &c->gtk[keyId];
        }
    } else if (keyId != 0u) {
        return false;
    }
    if (!k->set) return false;
    const bool again = (rx->flags & WIFI_RX_SAME_MPDU) != 0u && pn == k->rxPn[tid];
    if (pn <= k->rxPn[tid] && !again) {
        ++c->stats.rxReplays;
        return false;
    }
    u32 n;
    if (done) {
        n = stripped ? *len - hdr : *len - hdr - 8u;
    } else if (HwCrypto(c) || !Wifi_CcmpDecrypt(&k->aes, f, hdr, *len, &n)) {
        ++c->stats.rxDecryptErrors;
        return false;
    }
    k->rxPn[tid] = pn;              // solo despues de comprobar el MIC
    *len = n;
    return true;
}

static void RxMpdu(WifiCore* c, u8* f, u32 len, const WifiRxInfo* rx) {
    // Las partes de un A-MSDU siguen la suerte de la primera.
    const bool again = (rx->flags & WIFI_RX_SAME_MPDU) != 0u;
    if (again && !c->rxMpduOk) { ++c->stats.rxDropped; return; }
    c->rxMpduOk = false;
    if (c->state != WIFI_ST_HANDSHAKE && c->state != WIFI_ST_CONNECTED) return;
    if ((f[1] & 0x03u) != 0x02u) return;                            // solo del AP a nosotros
    const u32 hdr = Wifi_DataHeaderLen(f, len);
    if (hdr == 0u) { ++c->stats.rxDropped; return; }
    const bool group = (f[4] & 1u) != 0u;
    if (memcmp(f + 10, c->bss.bssid, 6u) != 0) return;
    if (!group && memcmp(f + 4, c->drv.info.mac, 6u) != 0) return;
    if (memcmp(f + 16, c->drv.info.mac, 6u) == 0) return;           // eco de lo que enviamos
    if (!group) { c->lastRxMs = c->nowMs; c->lossProbes = 0u; }
    if ((f[0] & 0x40u) != 0u) return;                               // Null: sin datos
    const bool qos = (f[0] & 0x80u) != 0u;
    const u8 tid = qos ? static_cast<u8>(f[24] & 0x0Fu) : 0u;
    const u16 seq = WbLe16(f + 22);
    if ((f[1] & 0x04u) != 0u || (seq & 0x0Fu) != 0u) {              // fragmentos: no se admiten
        ++c->stats.rxFragments;
        return;
    }
    if (!group) {
        const int slot = qos ? tid : 16;
        if (!again && (f[1] & 0x08u) != 0u && c->rxSeq[slot] == seq) { ++c->stats.rxDuplicates; return; }
        c->rxSeq[slot] = seq;
    }
    const bool amsdu = qos && (f[24] & 0x80u) != 0u;
    const bool isProtected = (f[1] & 0x40u) != 0u;
    u32 bodyLen = len - hdr;
    u8* body = f + hdr;
    if (isProtected) {
        u32 n = len;
        if (!c->secure || !OpenProtected(c, f, hdr, &n, rx, tid, group)) { ++c->stats.rxDropped; return; }
        if ((rx->flags & WIFI_RX_IV_STRIPPED) == 0u || (rx->flags & WIFI_RX_DECRYPTED) == 0u) body += 8;
        bodyLen = n;
    } else if (c->secure && (group || amsdu || !IsPlainEapol(body, bodyLen))) {
        ++c->stats.rxDropped;                                       // en claro, solo el saludo
        return;
    }
    c->rxMpduOk = true;
    const WifiEapolProtection prot = isProtected ? WIFI_EAPOL_ENCRYPTED : WIFI_EAPOL_PLAIN;
    if (!amsdu) {
        DeliverMsdu(c, f + 4, f + 16, body, bodyLen, prot, false);
        return;
    }
    // Un MSDU normal al que se le activa el bit de A-MSDU empieza por LLC/SNAP
    // donde iria la direccion de destino (CVE-2020-24588).
    static const u8 llc[6] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00 };
    if (bodyLen >= 6u && memcmp(body, llc, 6u) == 0) { ++c->stats.rxDropped; return; }
    u32 pos = 0u, msduLen;
    const u8 *da, *sa, *msdu;
    while (Wifi_NextAmsdu(body, bodyLen, &pos, &da, &sa, &msdu, &msduLen)) {
        DeliverMsdu(c, da, sa, msdu, msduLen, prot, true);
    }
}

// --- Block Ack: varias tramas en un solo envio del AP ------------------------
//
// El chip confirma cada una por su cuenta; aqui se acepta la peticion del AP y se
// ponen en orden, porque las que fallan llegan despues. Entregar una trama puede
// cerrar el enlace, y con el las sesiones: tras cada entrega se mira b->on.

static u32 SeqAhead(u32 seq, u32 from) { return (seq - from) & 0x0FFFu; }

static void BaRelease(WifiCore* c, WifiRxBa* b) {
    WifiRxHeld* h = &b->slot[b->head % WIFI_BA_WINDOW];
    b->head = static_cast<u16>((b->head + 1u) & 0x0FFFu);
    if (h->len == 0u) return;
    const u32 len = h->len;
    h->len = 0u;
    --b->held;
    RxMpdu(c, h->data, len, &h->rx);
}

static void BaDrain(WifiCore* c, WifiRxBa* b) {
    while (b->on && b->slot[b->head % WIFI_BA_WINDOW].len != 0u) BaRelease(c, b);
}

// Entrega lo anterior a seq, este o no, y lo que siga sin huecos.
static void BaAdvance(WifiCore* c, WifiRxBa* b, u32 seq) {
    while (b->on && b->held != 0u && b->head != seq) BaRelease(c, b);
    if (!b->on) return;
    b->head = static_cast<u16>(seq);
    BaDrain(c, b);
}

// La primera guardada; solo con held != 0.
static u32 BaFirst(const WifiRxBa* b) {
    u32 seq = b->head;
    while (b->slot[seq % WIFI_BA_WINDOW].len == 0u) seq = (seq + 1u) & 0x0FFFu;
    return seq;
}

static void BaStop(WifiCore* c, WifiRxBa* b) {
    while (b->on && b->held != 0u) BaAdvance(c, b, BaFirst(b));
    b->on = false;
}

static WifiRxBa* BaFind(WifiCore* c, u32 tid) {
    for (int i = 0; c->drv.rxBa && i < WIFI_BA_SESSIONS; ++i) {
        if (c->drv.rxBa[i].on && c->drv.rxBa[i].tid == tid) return &c->drv.rxBa[i];
    }
    return NULL;
}

// NULL: no va numerada con la sesion, o se va a tirar y no debe moverla.
static WifiRxBa* BaForFrame(WifiCore* c, const u8* f, u32 len, const WifiRxInfo* rx) {
    if (!c->drv.rxBa || c->state != WIFI_ST_CONNECTED || len < 26u || (f[0] & 0xFCu) != 0x88u ||
        (f[1] & 0x03u) != 0x02u || (rx->flags & WIFI_RX_SAME_MPDU) != 0u) return NULL;
    if (memcmp(f + 4, c->drv.info.mac, 6u) != 0 || memcmp(f + 10, c->bss.bssid, 6u) != 0) return NULL;
    const u8 ack = static_cast<u8>(f[24] & 0x60u);
    if ((f[1] & 0x04u) != 0u || (f[22] & 0x0Fu) != 0u || (ack != 0u && ack != 0x60u)) return NULL;
    if (c->secure && ((f[1] & 0x40u) == 0u || (HwCrypto(c) && (rx->flags & WIFI_RX_DECRYPTED) == 0u))) return NULL;
    return BaFind(c, f[24] & 0x0Fu);
}

static void RxData(WifiCore* c, u8* f, u32 len, const WifiRxInfo* rx) {
    WifiRxBa* b = BaForFrame(c, f, len, rx);
    if (!b) { RxMpdu(c, f, len, rx); return; }
    const u32 seq = static_cast<u32>(WbLe16(f + 22)) >> 4;
    u32 ahead = SeqAhead(seq, b->head);
    if (ahead >= 0x800u) {
        // Enviada antes de empezar la sesion, o repetida.
        if (!b->started) RxMpdu(c, f, len, rx);
        else ++c->stats.rxDuplicates;
        return;
    }
    b->started = true;
    if (ahead >= WIFI_BA_WINDOW) {
        ++c->stats.rxGaps;
        BaAdvance(c, b, (seq - (WIFI_BA_WINDOW - 1u)) & 0x0FFFu);
        if (!b->on) return;
        ahead = SeqAhead(seq, b->head);
    }
    if (ahead == 0u) {
        b->head = static_cast<u16>((b->head + 1u) & 0x0FFFu);
        RxMpdu(c, f, len, rx);
        BaDrain(c, b);
        return;
    }
    WifiRxHeld* h = &b->slot[seq % WIFI_BA_WINDOW];
    if (h->len != 0u) { ++c->stats.rxDuplicates; return; }
    if (len > sizeof(h->data)) { ++c->stats.rxDropped; return; }    // sin A-MSDU no pasa
    memcpy(h->data, f, len);
    h->rx = *rx;
    h->sinceMs = c->nowMs;
    h->len = static_cast<u16>(len);
    ++b->held;
    ++c->stats.rxHeld;
}

static void BaTick(WifiCore* c) {
    for (int i = 0; c->drv.rxBa && i < WIFI_BA_SESSIONS; ++i) {
        WifiRxBa* b = &c->drv.rxBa[i];
        while (b->on && b->held != 0u) {
            const u32 seq = BaFirst(b);
            if (c->nowMs - b->slot[seq % WIFI_BA_WINDOW].sinceMs < BA_GAP_MS) break;
            ++c->stats.rxGaps;
            BaAdvance(c, b, seq);
        }
    }
}

// El AP da por perdidas las anteriores a la que indica.
static void RxBar(WifiCore* c, const u8* f, u32 len) {
    if (f[0] != 0x84u || len < 20u || c->state != WIFI_ST_CONNECTED || memcmp(f + 4, c->drv.info.mac, 6u) != 0 ||
        memcmp(f + 10, c->bss.bssid, 6u) != 0) return;
    const u32 control = WbLe16(f + 16), seq = static_cast<u32>(WbLe16(f + 18)) >> 4;
    if ((control & 0x0002u) != 0u) return;                          // varios TID: no se pacta
    WifiRxBa* b = BaFind(c, control >> 12);
    if (!b || SeqAhead(seq, b->head) >= 0x800u) return;
    b->started = true;
    BaAdvance(c, b, seq);
}

static void RxAddba(WifiCore* c, const u8* p) {
    const u32 params = WbLe16(p + 3), tid = params >> 2 & 0x0Fu;
    WifiRxBa* b = BaFind(c, tid);
    if (b) BaStop(c, b);
    if (c->state != WIFI_ST_CONNECTED) return;
    for (int i = 0; !b && i < WIFI_BA_SESSIONS; ++i) if (!c->drv.rxBa[i].on) b = &c->drv.rxBa[i];
    const u16 status = (params & 0x0002u) == 0u ? STATUS_BAD_PARAMS : !b || tid > 7u ? STATUS_REFUSED : 0u;
    u32 window = params >> 6;
    if (window == 0u || window > WIFI_BA_WINDOW) window = WIFI_BA_WINDOW;
    // Sin A-MSDU dentro: no cabrian en los huecos.
    const u16 answer = static_cast<u16>(0x0002u | tid << 2 | window << 6);
    if (!SendRobust(c, Wifi_BuildAddbaResp(c->txBuf, sizeof(c->txBuf), c->drv.info.mac, c->bss.bssid, p[2], status,
                                           answer, WbLe16(p + 5), NextMgmtSeq(c))) || status != 0u) return;
    b->tid = static_cast<u8>(tid);
    b->head = static_cast<u16>(WbLe16(p + 7) >> 4);
    b->held = 0u;
    b->started = false;
    b->on = true;
    ++c->stats.baStarts;
}

static void RxBlockAck(WifiCore* c, const u8* p, u32 len) {
    if (!c->drv.rxBa || c->state != WIFI_ST_CONNECTED || !c->ht || len < 2u) return;
    if (p[1] == 0u && len >= 9u) {
        RxAddba(c, p);
    } else if (p[1] == 2u && len >= 6u && (p[3] & 0x08u) != 0u) {   // DELBA de quien envia
        WifiRxBa* b = BaFind(c, static_cast<u32>(p[3]) >> 4);
        if (b) BaStop(c, b);
    }
}

// --- Recepcion de gestion ----------------------------------------------------

static void StartAssoc(WifiCore* c) {
    c->tries = 0u;
    SetState(c, WIFI_ST_ASSOC, WIFI_REASON_NONE);
    if (!SendAssoc(c)) Leave(c, WIFI_REASON_ASSOC_REJECTED, 3u, true);
}

static void SaeRejected(WifiCore* c, u8 reason, u16 status) {
    c->lastStatus = status;
    Leave(c, reason, 3u, false);
}

static void RxSaeConfirm(WifiCore* c, const u8* body, u32 len) {
    if (c->sae.state == WIFI_SAE_DERIVING) {        // aun no se puede comprobar
        if (len >= sizeof(c->saeEarly)) {
            memcpy(c->saeEarly, body, sizeof(c->saeEarly));
            c->saeEarlySet = true;
        }
        return;
    }
    const WifiSaeRx r = WifiSae_RxConfirm(&c->sae, body, len);
    if (r == WIFI_SAE_RX_REJECT) {
        SaeRejected(c, WIFI_REASON_WRONG_KEY, STATUS_CHALLENGE);
    } else if (r == WIFI_SAE_RX_OK) {
        memcpy(c->pmk, c->sae.pmk, WIFI_PMK_LEN);
        memcpy(c->pmkid, c->sae.pmkid, sizeof(c->pmkid));
        WifiSae_Reset(&c->sae);
        StartAssoc(c);
    }
}

static void RxSae(WifiCore* c, const u8* b, u32 len) {
    const u16 step = WbLe16(b + 2), status = WbLe16(b + 4);
    const u8* body = b + 6;
    len -= 6u;
    if (step == 1u) {
        if (c->sae.state != WIFI_SAE_COMMIT_READY) return;      // repetido: ya se contesto
        if (status == WIFI_SAE_STATUS_TOKEN) {
            if (c->saeTokens >= SAE_MAX_TOKENS || WifiSae_RxToken(&c->sae, body, len) != WIFI_SAE_RX_OK) {
                SaeRejected(c, WIFI_REASON_SAE_FAILED, status);
                return;
            }
            ++c->saeTokens;
            c->tries = 0u;
            SendSae(c);
            return;
        }
        if (status != WIFI_SAE_STATUS_H2E) {
            // 0: el AP contesta con el metodo antiguo, que no se admite. 77: no
            // quiere el grupo 19, el unico que tenemos (y el obligatorio).
            Log(c, status == 0u ? "WPA3: el punto de acceso no usa hash-to-element."
                                : "WPA3: el punto de acceso rechazo el commit (estado %u).",
                static_cast<unsigned>(status));
            SaeRejected(c, WIFI_REASON_SAE_FAILED, status);
            return;
        }
        const WifiSaeRx r = WifiSae_RxCommit(&c->sae, body, len);
        if (r == WIFI_SAE_RX_REJECT) {
            Log(c, "WPA3: commit no valido del punto de acceso.");
            SaeRejected(c, WIFI_REASON_SAE_FAILED, 1u);
        }
        return;
    }
    if (step != 2u) return;
    if (status != 0u) {
        // Sin proteger: solo cuenta cuando ya se envio nuestro confirm.
        if (c->sae.state == WIFI_SAE_CONFIRM_READY) {
            SaeRejected(c, static_cast<u8>(status == STATUS_CHALLENGE || status == 1u ? WIFI_REASON_WRONG_KEY
                                                                                     : WIFI_REASON_SAE_FAILED), status);
        }
        return;
    }
    RxSaeConfirm(c, body, len);
}

static void RxAuth(WifiCore* c, const u8* b, u32 len) {
    if (c->state != WIFI_ST_AUTH || len < 6u) return;
    if (c->akm == WIFI_AKM_SAE) {
        if (WbLe16(b) == 3u) RxSae(c, b, len);
        return;
    }
    if (WbLe16(b) != 0u || WbLe16(b + 2) != 2u) return;     // sistema abierto, segunda trama
    const u16 status = WbLe16(b + 4);
    if (status != 0u) {
        c->lastStatus = status;
        Leave(c, WIFI_REASON_AUTH_REJECTED, 3u, false);
        return;
    }
    StartAssoc(c);
}

static void RxAssocResp(WifiCore* c, const u8* b, u32 len) {
    if (c->state != WIFI_ST_ASSOC || len < 6u) return;
    const u16 status = WbLe16(b + 2);
    const u16 aid = static_cast<u16>(WbLe16(b + 4) & 0x3FFFu);
    if (status != 0u || aid == 0u || aid > 2007u) {
        c->lastStatus = status;
        Leave(c, WIFI_REASON_ASSOC_REJECTED, 3u, true);
        return;
    }
    WifiAssocInfo info;
    memset(&info, 0, sizeof(info));
    WifiElemIter it;
    WifiElem_Begin(&it, b + 6, len - 6u);
    bool ht = false, vht = false, wmm = false;
    while (WifiElem_Next(&it)) {
        if (it.id == 45u && it.len >= 26u) ht = true;
        if (it.id == 191u && it.len >= 12u) vht = true;
        if (it.id == 221u && it.len >= 7u && WbBe32(it.body) == 0x0050F202u && it.body[4] <= 1u) wmm = true;
    }
    const WifiBandCaps& caps = c->drv.info.band[c->bss.band];
    memcpy(info.bssid, c->bss.bssid, 6u);
    info.aid = aid;
    info.beaconInterval = c->bss.beaconInterval;
    info.dtimPeriod = c->bss.dtimPeriod;
    info.qos = c->bss.wmm && wmm;
    info.ht = ht && info.qos && caps.ht && c->bss.ht;
    info.vht = vht && info.ht && caps.vht && c->bss.vht;
    info.chan = c->chan;
    info.bss = &c->bss;
    bool basicOk;
    info.rateCount = Wifi_CommonRates(&c->bss, info.rates, &basicOk);
    c->qos = info.qos;
    c->ht = info.ht;
    if (!c->drv.ops->set_assoc(c->drv.ctx, &info)) {
        Leave(c, WIFI_REASON_DRIVER, 3u, true);
        return;
    }
    Associated(c);
}

// Trama de gestion cifrada del AP. Deja el cuerpo en claro tras la cabecera.
static bool OpenMgmt(WifiCore* c, u8* f, u32 hdr, u32* len, const WifiRxInfo* rx) {
    const bool done = (rx->flags & WIFI_RX_DECRYPTED) != 0u;
    const bool stripped = done && (rx->flags & WIFI_RX_IV_STRIPPED) != 0u;
    u64 pn = rx->pn;
    u8 keyId = 0u;
    if (!stripped) {
        if (*len < hdr + 8u || !Wifi_CcmpParseHeader(f + hdr, &pn, &keyId)) return false;
    } else if ((rx->flags & WIFI_RX_PN_VALID) == 0u) {
        return false;
    }
    if (keyId != 0u || pn <= c->mgmtRxPn) return false;
    u32 n;
    if (done) n = stripped ? *len - hdr : *len - hdr - 8u;
    else if (!Wifi_CcmpDecrypt(&c->ptk.aes, f, hdr, *len, &n)) return false;
    c->mgmtRxPn = pn;
    if (!stripped) memmove(f + hdr, f + hdr + 8u, n);
    *len = hdr + n;
    return true;
}

static bool OpenGroupMgmt(WifiCore* c, const u8* f, u32 hdr, u32* len) {
    u8 id;
    u64 ipn;
    if (!Wifi_BipParse(f, hdr, *len, &id, &ipn)) return false;
    WifiSwKey* k = &c->igtk[id - 4u];
    if (!k->set || ipn <= k->rxPn[0] || !Wifi_BipVerify(&k->aes, f, hdr, *len)) return false;
    k->rxPn[0] = ipn;
    *len -= WIFI_MME_LEN;
    return true;
}

static void RxSaQuery(WifiCore* c, const u8* b, u32 len) {
    if (len < 4u || c->state != WIFI_ST_CONNECTED) return;
    if (b[1] == 0u) {
        SendSaQuery(c, true, WbLe16(b + 2));
    } else if (b[1] == 1u && c->saActive && WbLe16(b + 2) == c->saId) {
        c->saActive = false;
        c->saDone = true;
        c->saDoneMs = c->nowMs;
    }
}

static void RxMgmt(WifiCore* c, u8* f, u32 len, const WifiRxInfo* rx) {
    if (len < WIFI_MGMT_HDR) return;
    if (f[0] == WIFI_FC_BEACON || f[0] == WIFI_FC_PROBE_RESP) {
        WifiBss b;
        if (!Wifi_ParseBeacon(f, len, rx, &b)) return;
        const bool joined = c->state >= WIFI_ST_AUTH;
        if (joined && memcmp(b.bssid, c->bss.bssid, 6u) == 0) {
            c->lastRxMs = c->nowMs;
            c->lossProbes = 0u;
            c->bss.rssi = b.rssi;
        }
        WifiTable_Update(&c->table, &b, joined ? c->bss.bssid : NULL, c->nowMs);
        // Canal pasivo donde ya se oye un AP: se puede preguntar por la red oculta.
        if (c->state == WIFI_ST_SCANNING && !FwScan(c) && !c->scanProbed && c->scanSsidLen != 0u && f[0] == WIFI_FC_BEACON &&
            c->channels[c->scanIndex].band == b.band && c->channels[c->scanIndex].primary == b.channel) {
            c->scanProbed = true;
            SendProbes(c, b.band);
            c->dwellEndMs = c->nowMs + ACTIVE_DWELL_MS;
        }
        return;
    }
    // Lo demas, solo de nuestro AP.
    if (c->state < WIFI_ST_AUTH || (f[1] & 0x03u) != 0u || memcmp(f + 10, c->bss.bssid, 6u) != 0 ||
        memcmp(f + 16, c->bss.bssid, 6u) != 0) return;
    const bool own = memcmp(f + 4, c->drv.info.mac, 6u) == 0;
    if (!own && (f[4] & 1u) == 0u) return;
    const u32 hdr = WIFI_MGMT_HDR + ((f[1] & 0x80u) != 0u ? 4u : 0u);
    if (len < hdr) return;
    const bool robust = f[0] == WIFI_FC_DEAUTH || f[0] == WIFI_FC_DISASSOC || f[0] == WIFI_FC_ACTION;
    const bool pmf = c->mfp && c->ptk.set;
    if ((f[1] & 0x40u) != 0u) {
        if (!pmf || !own || !robust || !OpenMgmt(c, f, hdr, &len, rx)) { ++c->stats.mgmtRejected; return; }
    } else if (pmf && robust) {
        if (own) {
            ++c->stats.mgmtRejected;
            // 6 y 7: el AP recibe datos de alguien que para el no esta conectado.
            if (f[0] != WIFI_FC_ACTION && len >= hdr + 2u && c->state == WIFI_ST_CONNECTED) {
                const u16 why = WbLe16(f + hdr);
                if (why == 6u || why == 7u) StartSaQuery(c);
            }
            return;
        }
        if (!OpenGroupMgmt(c, f, hdr, &len)) { ++c->stats.mgmtRejected; return; }
    }
    const u8* b = f + hdr;
    const u32 n = len - hdr;
    switch (f[0]) {
        case WIFI_FC_AUTH:
            if (own) RxAuth(c, b, n);
            break;
        case WIFI_FC_ASSOC_RESP:
            if (own) RxAssocResp(c, b, n);
            break;
        case WIFI_FC_DEAUTH:
        case WIFI_FC_DISASSOC:
            if (n < 2u) break;
            c->lastStatus = WbLe16(b);
            Leave(c, c->state == WIFI_ST_HANDSHAKE ? HandshakeReason(c, WIFI_REASON_DEAUTH)
                                                   : static_cast<u8>(WIFI_REASON_DEAUTH),
                  3u, f[0] == WIFI_FC_DISASSOC);
            break;
        case WIFI_FC_ACTION:
            if (pmf && own && n >= 1u && b[0] == 8u) RxSaQuery(c, b, n);
            else if (own && n >= 1u && b[0] == 3u) RxBlockAck(c, b, n);
            break;
        default:
            break;
    }
}

void WifiCore_OnRxFrame(WifiCore* c, u8* frame, u32 len, const WifiRxInfo* rx, u32 nowMs) {
    c->nowMs = nowMs;
    if (c->state == WIFI_ST_OFF || !SoftMac(c) || len < 10u || len > 0xFFFFu || (frame[0] & 0x03u) != 0u) return;
    if (rx->band >= WIFI_BAND_COUNT) return;
    const u8 type = static_cast<u8>(frame[0] & 0x0Cu);
    if (type == 0x00u) RxMgmt(c, frame, len, rx);
    else if (type == 0x08u) RxData(c, frame, len, rx);
    else if (type == 0x04u) RxBar(c, frame, len);
}

// --- fullMAC -----------------------------------------------------------------

void WifiCore_OnFwScanResult(WifiCore* c, const WifiFwBss* r, u32 nowMs) {
    c->nowMs = nowMs;
    if (c->state == WIFI_ST_OFF || r->band >= WIFI_BAND_COUNT || (r->bssid[0] & 1u) != 0u) return;
    WifiBss b;
    memset(&b, 0, sizeof(b));
    memcpy(b.bssid, r->bssid, 6u);
    b.rssi = r->rssi;
    b.beaconInterval = r->beaconInterval;
    b.capability = r->capability;
    if (!Wifi_ParseBssIes(r->ies, r->iesLen, r->band, r->channel, &b)) return;
    WifiTable_Update(&c->table, &b, c->state >= WIFI_ST_AUTH ? c->bss.bssid : NULL, nowMs);
}

void WifiCore_OnFwScanDone(WifiCore* c, u32 nowMs) {
    c->nowMs = nowMs;
    if (FwScan(c) && c->state == WIFI_ST_SCANNING) ScanFinish(c);
}

void WifiCore_OnFwConnected(WifiCore* c, const u8 bssid[6], u16 status, u32 nowMs) {
    c->nowMs = nowMs;
    if (SoftMac(c) || c->state != WIFI_ST_ASSOC) return;
    c->lastStatus = status;
    if (status != 0u) {
        Leave(c, WIFI_REASON_ASSOC_REJECTED, 3u, false);
    } else if (memcmp(bssid, c->bss.bssid, 6u) != 0) {
        Leave(c, WIFI_REASON_DRIVER, 3u, true);     // el PMK y la RSNE son de otra red
    } else {
        Associated(c);
    }
}

void WifiCore_OnFwDisconnected(WifiCore* c, u16 reason, u32 nowMs) {
    c->nowMs = nowMs;
    if (SoftMac(c) || c->state < WIFI_ST_ASSOC) return;
    c->lastStatus = reason;
    Leave(c, c->state == WIFI_ST_HANDSHAKE ? HandshakeReason(c, WIFI_REASON_DEAUTH)
                                           : static_cast<u8>(WIFI_REASON_DEAUTH), 3u, false);
}

void WifiCore_OnFwRxEthernet(WifiCore* c, const u8* eth, u32 len, WifiEapolProtection prot, u32 nowMs) {
    c->nowMs = nowMs;
    if (SoftMac(c) || len < 14u || len > WIFI_MAX_ETH) return;
    const bool own = memcmp(eth, c->drv.info.mac, 6u) == 0;
    if (WbBe16(eth + 12) == ETHERTYPE_EAPOL) {
        if (own && memcmp(eth + 6, c->bss.bssid, 6u) == 0) RxEapol(c, eth + 14, len - 14u, prot);
        else ++c->stats.eapolRejected;
        return;
    }
    if (c->state != WIFI_ST_CONNECTED || (!own && (eth[0] & 1u) == 0u) ||
        (c->secure && prot == WIFI_EAPOL_PLAIN)) {
        ++c->stats.rxDropped;
        return;
    }
    ++c->stats.rxData;
    c->host.rx_eth(c->host.ctx, eth, len);
}
