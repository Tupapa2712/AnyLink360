// SPDX-License-Identifier: GPL-3.0-or-later
// Procedencia: codigo propio sobre los hechos de aic8800_fdrv
// (https://github.com/radxa-pkg/aic8800, AICSemi / Radxa); licencia sin
// aclarar, ver docs/LICENCIAS_v6.md. Ver aic_wifi.h.
#if ANYLINK_WIFI_AIC

#include "aic_wifi.h"
#include "aic_usb_boot.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Mensaje = tarea << 10 | numero.
#define AICW_ID(task, n) static_cast<u16>(((task) << 10) | (n))
enum { TASK_MM = 0, TASK_SCANU = 4, TASK_ME = 5, TASK_SM = 6 };
static const u16 MM_RESET        = AICW_ID(TASK_MM, 0);
static const u16 MM_START        = AICW_ID(TASK_MM, 2);
static const u16 MM_VERSION      = AICW_ID(TASK_MM, 4);
static const u16 MM_ADD_IF       = AICW_ID(TASK_MM, 6);
static const u16 MM_KEY_ADD      = AICW_ID(TASK_MM, 36);
static const u16 MM_KEY_DEL      = AICW_ID(TASK_MM, 38);
static const u16 MM_CONN_LOSS    = AICW_ID(TASK_MM, 67);
static const u16 MM_SET_COEX     = AICW_ID(TASK_MM, 101);
static const u16 MM_RF_CALIB     = AICW_ID(TASK_MM, 105);
static const u16 MM_GET_MAC      = AICW_ID(TASK_MM, 115);
static const u16 MM_TXPWR_LVL    = AICW_ID(TASK_MM, 119);
static const u16 MM_STACK_START  = AICW_ID(TASK_MM, 123);
static const u16 MM_FW_VERSION   = AICW_ID(TASK_MM, 128);
static const u16 MM_FW_PANIC     = AICW_ID(TASK_MM, 149);
static const u16 MM_FW_ASSERT    = AICW_ID(TASK_MM, 150);
static const u16 SCANU_START     = AICW_ID(TASK_SCANU, 0);
static const u16 SCANU_DONE      = AICW_ID(TASK_SCANU, 1);
static const u16 SCANU_RESULT    = AICW_ID(TASK_SCANU, 4);
static const u16 SCANU_ACCEPTED  = AICW_ID(TASK_SCANU, 9);
static const u16 SCANU_CANCEL    = AICW_ID(TASK_SCANU, 10);
static const u16 ME_CONFIG       = AICW_ID(TASK_ME, 0);
static const u16 ME_CHAN_CONFIG  = AICW_ID(TASK_ME, 2);
static const u16 ME_CONTROL_PORT = AICW_ID(TASK_ME, 4);
static const u16 SM_CONNECT      = AICW_ID(TASK_SM, 0);
static const u16 SM_CONNECT_CFM  = AICW_ID(TASK_SM, 1);
static const u16 SM_CONNECT_IND  = AICW_ID(TASK_SM, 2);
static const u16 SM_DISCONNECT   = AICW_ID(TASK_SM, 3);
static const u16 SM_DISC_IND     = AICW_ID(TASK_SM, 5);

static const u32 CHIP_REG = 0x40500000u;
static const u8  NO_STA = 0xFFu;
static const u32 CMD_TIMEOUT_MS = 6000u;
static const u32 CALIB_TIMEOUT_MS = 12000u;     // la calibracion de radio es lo mas lento
static const u32 REORDER_MS = 50u;
static const u32 EAPOL_CFM_MS = 100u;
static const u32 LEAVE_MS = 1500u;
static const u32 RX_HDR = 60u;                  // cabecera de una trama recibida
static const u32 TX_HDR = 4u + 28u;             // cabecera USB + descriptor
static const u8  OLD_LIMIT = 16u;

enum {
    ST_CHIP = 0, ST_STACK, ST_FWVER, ST_POWER, ST_CALIB, ST_MAC, ST_RESET, ST_VERSION,
    ST_CONFIG, ST_CHANNELS, ST_START, ST_COEX, ST_ADD_IF, ST_DONE
};

const char* AicWifi_StepName(u8 step) {
    static const char* const kNames[] = {
        "identificar el chip", "arrancar la pila Wi-Fi", "version del firmware", "tabla de potencia",
        "calibrar la radio", "leer la MAC", "reiniciar la MAC", "version de la MAC", "capacidades",
        "canales", "encender la radio", "convivencia con el Bluetooth", "crear la interfaz", "listo"
    };
    return step < sizeof(kNames) / sizeof(kNames[0]) ? kNames[step] : "?";
}

static u32 Le32(const u8* p) { return WbLe16(p) | (static_cast<u32>(WbLe16(p + 2)) << 16); }
static void PutLe32(u8* p, u32 v) { WbPutLe16(p, v); WbPutLe16(p + 2, v >> 16); }
static bool Due(u32 now, u32 when) { return static_cast<int>(now - when) >= 0; }

static void Log(AicWifi* w, bool error, const char* fmt, ...) {
    char line[240];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(line, sizeof(line) - 1u, fmt, ap);
    va_end(ap);
    line[sizeof(line) - 1u] = '\0';
    w->io.log(w->io.user, error, line);
}

static void Fail(AicWifi* w, const char* fmt, ...) {
    if (w->phase == AICW_FAILED) return;
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(w->error, sizeof(w->error) - 1u, fmt, ap);
    va_end(ap);
    w->error[sizeof(w->error) - 1u] = '\0';
    w->phase = AICW_FAILED;
    Log(w, true, "Error: %s.", w->error);
}

// --- Mensajes ----------------------------------------------------------------

static AicWifiMsg* QueueMsg(AicWifi* w, u16 id, u16 cfm, u32 len) {
    if (w->phase == AICW_FAILED || w->gone) return NULL;
    if (w->msgCount >= AICW_MSG_QUEUE || len > sizeof(w->msg[0].params)) {
        Log(w, true, "Cola de mensajes llena (0x%04X).", static_cast<unsigned>(id));
        return NULL;
    }
    AicWifiMsg* m = &w->msg[(w->msgHead + w->msgCount++) % AICW_MSG_QUEUE];
    memset(m, 0, sizeof(*m));
    m->id = id;
    m->cfm = cfm;
    m->len = static_cast<u16>(len);
    return m;
}

static AicWifiMsg* Ask(AicWifi* w, u16 id, u32 len) {
    return QueueMsg(w, id, static_cast<u16>(id + 1u), len);
}

static void PopMsg(AicWifi* w) {
    Wifi_SecureZero(&w->msg[w->msgHead], sizeof(AicWifiMsg));   // puede llevar una clave
    w->msgHead = (w->msgHead + 1) % AICW_MSG_QUEUE;
    --w->msgCount;
    w->msgSent = false;
}

// Mensajes que tienen que esperar a otra cosa.
static bool Held(AicWifi* w, const AicWifiMsg& m) {
    if (m.id == MM_KEY_ADD && w->eapolWait) {
        // El ultimo EAPOL debe salir antes de que cambien las claves.
        if (w->nowMs - w->eapolMs < EAPOL_CFM_MS) return true;
        w->eapolWait = false;
    }
    if (m.id == SM_CONNECT && w->leaving) {
        if (w->nowMs - w->leavingMs < LEAVE_MS) return true;
        w->leaving = false;
    }
    return false;
}

static void PumpMsg(AicWifi* w) {
    if (w->msgCount == 0 || w->phase == AICW_FAILED || w->gone) return;
    AicWifiMsg& m = w->msg[w->msgHead];
    if (w->msgSent) {
        const u32 limit = m.id == MM_RF_CALIB ? CALIB_TIMEOUT_MS : CMD_TIMEOUT_MS;
        if (w->nowMs - w->msgSentMs < limit) return;
        if (w->phase == AICW_BRINGUP) Fail(w, "sin respuesta al paso \"%s\"", AicWifi_StepName(w->step));
        else Fail(w, "el firmware no contesta al mensaje 0x%04X", static_cast<unsigned>(m.id));
        return;
    }
    if (Held(w, m)) return;
    const u32 n = Aic_BuildTaskMessage(w->out, sizeof(w->out), static_cast<u8>(m.id >> 10), m.id, m.params, m.len);
    if (n != 0u && w->io.sendMsg(w->io.user, w->out, n)) {
        w->msgSent = true;
        w->msgSentMs = w->nowMs;
    }
    Wifi_SecureZero(w->out, sizeof(w->out));
}

// --- Puesta en marcha --------------------------------------------------------

static u16 ChanFreq(u8 band, u8 ch) {
    return static_cast<u16>(band == WIFI_BAND_5G ? 5000u + 5u * ch : 2407u + 5u * ch);
}

static u8 FreqChan(u8 band, u32 freq) {
    if (band == WIFI_BAND_5G) return freq > 5000u && freq < 6000u ? static_cast<u8>((freq - 5000u) / 5u) : 0u;
    if (freq == 2484u) return 14u;
    return freq > 2407u && freq < 2484u ? static_cast<u8>((freq - 2407u) / 5u) : 0u;
}

static void PutChan(u8* p, const WifiChanDef& c) {
    WbPutLe16(p, ChanFreq(c.band, c.primary));
    p[2] = c.band;
    p[3] = c.passive != 0u ? 1u : 0u;       // no transmitir sin haber oido a nadie
    p[4] = c.maxDbm;
    p[5] = 0u;
}

// Potencia por tasa, en dBm: la que trae de serie el paquete de Radxa. Orden:
// 2.4 GHz antiguas (12), HT/VHT (10), HE (12) y lo mismo en 5 GHz.
static const u8 kTxPower[68] = {
    18, 18, 18, 18, 18, 18, 18, 18, 16, 16, 15, 15,
    18, 18, 18, 18, 16, 16, 15, 15, 14, 14,
    18, 18, 18, 18, 16, 16, 15, 15, 14, 14, 13, 13,
    0x80, 0x80, 0x80, 0x80, 18, 18, 18, 18, 16, 16, 15, 15,     // en 5 GHz no hay 11b
    18, 18, 18, 18, 16, 16, 15, 15, 14, 14,
    18, 18, 18, 18, 16, 16, 14, 14, 13, 13, 12, 12
};

// Un flujo, 20/40 MHz, LDPC, SGI, STBC de recepcion. Sin A-MSDU grandes.
static const u16 kHtCap = 0x0001u | 0x0002u | 0x000Cu | 0x0020u | 0x0040u | 0x0100u | 0x1000u;
static const u8  kAmpduParam = static_cast<u8>(3u | (7u << 2));     // 64 KB, 16 us
static const u32 kVhtCap = 0x00000010u | 0x00000020u | 0x00000100u;
static const u16 kVhtMcs = 0xFFFEu;                                  // MCS 0 a 9
static const u16 kVhtRate = 433u;

static void FillConfig(u8* p) {
    WbPutLe16(p, kHtCap);
    p[2] = kAmpduParam;
    p[3] = 0xFFu;               // MCS 0 a 7
    p[3 + 4] = 0x01u;           // MCS 32
    WbPutLe16(p + 3 + 10, 135u);
    PutLe32(p + 32, kVhtCap);
    WbPutLe16(p + 36, kVhtMcs);
    WbPutLe16(p + 38, kVhtRate);
    WbPutLe16(p + 40, kVhtMcs);
    WbPutLe16(p + 42, kVhtRate);
    // 44 a 99: HE. No se anuncia: un punto de acceso 802.11ax funciona como ac.
    WbPutLe16(p + 100, 1000u);  // vida de una trama en cola, ms
    p[102] = 2u;                // hasta 80 MHz
    p[103] = 1u;                // HT
    p[104] = 1u;                // VHT
    p[107] = 0u;                // sin ahorro de energia: anade retardo al juego
    p[108] = 1u;                // diversidad de antena
}

static void FillChannels(AicWifi* w, u8* p) {
    WifiChanDef ch[WIFI_MAX_CHANNELS];
    const int n = WifiReg_ScanList(&w->reg, WIFI_CAP_2G | (w->has5g ? WIFI_CAP_5G : 0u), ch, WIFI_MAX_CHANNELS);
    u8 c2 = 0u, c5 = 0u;
    for (int i = 0; i < n; ++i) {
        if (ch[i].band == WIFI_BAND_5G) { if (c5 < 28u) PutChan(p + 84 + 6 * c5++, ch[i]); }
        else if (c2 < 14u) PutChan(p + 6 * c2++, ch[i]);
    }
    p[252] = c2;
    p[253] = c5;
}

static void StartStep(AicWifi* w, u8 step) {
    AicWifiMsg* m = NULL;
    w->step = step;
    switch (step) {
        case ST_CHIP:
            m = QueueMsg(w, AIC_MSG_MEM_READ, AIC_MSG_MEM_READ_CFM, 4u);
            if (m) PutLe32(m->params, CHIP_REG);
            break;
        case ST_STACK:
            m = Ask(w, MM_STACK_START, 4u);
            if (m) { m->params[0] = 1u; m->params[2] = 0x20u; }
            break;
        case ST_FWVER: Ask(w, MM_FW_VERSION, 1u); break;
        case ST_POWER:
            m = Ask(w, MM_TXPWR_LVL, 95u);
            if (m) { m->params[0] = 1u; memcpy(m->params + 1, kTxPower, sizeof(kTxPower)); }
            break;
        case ST_CALIB:
            m = Ask(w, MM_RF_CALIB, 24u);
            if (m) {
                PutLe32(m->params, 0x0F8Fu);
                PutLe32(m->params + 4, 0x0F0Fu);
                PutLe32(m->params + 8, 0x0C34C008u);
                PutLe32(m->params + 16, 0x00264203u);
            }
            break;
        case ST_MAC:
            m = Ask(w, MM_GET_MAC, 4u);
            if (m) PutLe32(m->params, 1u);
            break;
        case ST_RESET:   Ask(w, MM_RESET, 0u); break;
        case ST_VERSION: Ask(w, MM_VERSION, 0u); break;
        case ST_CONFIG:
            m = Ask(w, ME_CONFIG, 110u);
            if (m) FillConfig(m->params);
            break;
        case ST_CHANNELS:
            m = Ask(w, ME_CHAN_CONFIG, 254u);
            if (m) FillChannels(w, m->params);
            break;
        case ST_START:
            m = Ask(w, MM_START, 72u);
            if (m) { PutLe32(m->params + 64, 300u); WbPutLe16(m->params + 68, 20u); }
            break;
        case ST_COEX:
            m = Ask(w, MM_SET_COEX, 16u);
            if (m) { m->params[0] = w->hasBt ? 1u : 0u; m->params[2] = 1u; }
            break;
        case ST_ADD_IF:
            m = Ask(w, MM_ADD_IF, 10u);
            if (m) memcpy(m->params + 2, w->mac, 6u);       // tipo 0: estacion
            break;
        default:
            w->phase = AICW_READY;
            break;
    }
}

static bool GoodMac(const u8* m) {
    return (m[0] & 1u) == 0u && (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0u;
}

static void BringUpReply(AicWifi* w, const u8* p, u32 len) {
    switch (w->step) {
        case ST_CHIP:
            if (len < 8u) { Fail(w, "respuesta corta al leer el chip"); return; }
            w->chipWord = Le32(p + 4);
            Log(w, false, "Chip 0x%08X (revision 0x%02X%s).", static_cast<unsigned>(w->chipWord),
                static_cast<unsigned>(Aic_ChipRevision(w->chipWord)), Aic_IsChipH(w->chipWord) ? ", variante H" : "");
            break;
        case ST_STACK:
            w->has5g = len >= 1u && p[0] != 0u;
            Log(w, false, "Pila Wi-Fi arrancada; 5 GHz: %s.", w->has5g ? "si" : "no");
            break;
        case ST_FWVER: {
            u32 n = len != 0u ? p[0] : 0u;
            if (n > len - (len != 0u ? 1u : 0u)) n = len != 0u ? len - 1u : 0u;
            if (n > sizeof(w->fwText) - 1u) n = sizeof(w->fwText) - 1u;
            u32 k = 0u;
            for (u32 i = 0u; i < n && p[1u + i] != 0u; ++i) {
                const u8 c = p[1u + i];
                w->fwText[k++] = (c >= 0x20u && c < 0x7Fu) ? static_cast<char>(c) : '?';
            }
            w->fwText[k] = '\0';
            Log(w, false, "Version del firmware: %s.", k != 0u ? w->fwText : "no la da");
            break;
        }
        case ST_MAC: {
            const bool own = len >= 6u && GoodMac(p);
            if (own) memcpy(w->mac, p, 6u);
            else if (!w->io.fallbackMac(w->io.user, w->mac) || !GoodMac(w->mac)) {
                Fail(w, "el adaptador no tiene direccion MAC");
                return;
            }
            Log(w, false, "MAC %02X:%02X:%02X:%02X:%02X:%02X (%s).", w->mac[0], w->mac[1], w->mac[2], w->mac[3],
                w->mac[4], w->mac[5], own ? "del adaptador" : "generada: el adaptador no trae ninguna");
            break;
        }
        case ST_VERSION:
            if (len >= 24u) {
                Log(w, false, "MAC del firmware 0x%08X, PHY 0x%08X, funciones 0x%08X.",
                    static_cast<unsigned>(Le32(p)), static_cast<unsigned>(Le32(p + 12)),
                    static_cast<unsigned>(Le32(p + 20)));
            }
            break;
        case ST_ADD_IF:
            if (len < 2u || p[0] != 0u) { Fail(w, "el firmware no creo la interfaz (estado %u)", len != 0u ? p[0] : 255u); return; }
            w->vif = p[1];
            break;
        default:
            break;
    }
    StartStep(w, static_cast<u8>(w->step + 1u));
}

// --- Recepcion: orden, repeticiones y entrega --------------------------------

static void DropHeld(AicWifi* w, AicWifiTid* t) {
    for (int i = 0; i < AICW_WINDOW; ++i) {
        if (t->slot[i] != 0u) w->pool[t->slot[i] - 1u].used = false;
    }
    memset(t, 0, sizeof(*t));
}

static void ResetRx(AicWifi* w) {
    for (int i = 0; i < 8; ++i) DropHeld(w, &w->tid[i]);
    w->earlyLen = 0u;
}

// Longitud Ethernet real: al final de la trama puede quedar el MIC o relleno.
static u32 TrimEth(const u8* e, u32 len) {
    const u32 type = WbBe16(e + 12);
    u32 want = len;
    if (type == 0x0800u && len >= 34u) want = 14u + WbBe16(e + 16);
    else if (type == 0x86DDu && len >= 54u) want = 14u + 40u + WbBe16(e + 18);
    else if (type == 0x0806u) want = 14u + 28u;
    else if (type == 0x888Eu && len >= 18u) want = 14u + 4u + WbBe16(e + 16);
    if (want < 14u || want > len) want = len;
    return want;
}

static void DeliverMsdu(AicWifi* w, const u8* da, const u8* sa, const u8* msdu, u32 len, bool ccmp, bool amsdu) {
    if (len > WIFI_MAX_MSDU) len = WIFI_MAX_MSDU;
    u32 n = Wifi_MsduToEthernet(da, sa, msdu, len, w->eth, sizeof(w->eth));
    if (n < 14u) { ++w->stats.rxBad; return; }
    n = TrimEth(w->eth, n);
    if (WbBe16(w->eth + 12) == 0x888Eu) {
        if (amsdu) { ++w->stats.rxBad; return; }
        if (!w->linked) {               // el aviso de asociacion va por otro endpoint
            if (n <= sizeof(w->early)) { memcpy(w->early, w->eth, n); w->earlyLen = n; }
            return;
        }
    }
    if (!w->running || !w->linked) return;
    ++w->stats.rxFrames;
    WifiCore_OnFwRxEthernet(&w->core, w->eth, n, ccmp ? WIFI_EAPOL_ENCRYPTED : WIFI_EAPOL_PLAIN, w->nowMs);
}

// decr: 0 en claro, 3 CCMP-128. La cabecera de seguridad sigue en su sitio.
static void DeliverMpdu(AicWifi* w, const u8* f, u32 len, u8 decr) {
    const u32 hdr = Wifi_DataHeaderLen(f, len);
    if (hdr == 0u || (f[1] & 3u) != 2u) { ++w->stats.rxBad; return; }
    if ((f[0] & 0x40u) != 0u) return;                                   // sin datos
    if (memcmp(f + 10, w->bssid, 6u) != 0 || memcmp(f + 16, w->mac, 6u) == 0) return;
    if ((f[1] & 0x04u) != 0u || (f[22] & 0x0Fu) != 0u) { ++w->stats.rxFragments; return; }
    const bool qos = (f[0] & 0x80u) != 0u;
    const bool amsdu = qos && (f[24] & 0x80u) != 0u;
    const bool prot = (f[1] & 0x40u) != 0u;
    u32 off = hdr;
    if (prot) {
        if (decr != 3u || len < hdr + 8u) { ++w->stats.rxUndecrypted; return; }
        u64 pn;
        u8 keyId;
        if (!Wifi_CcmpParseHeader(f + hdr, &pn, &keyId)) { ++w->stats.rxUndecrypted; return; }
        const bool group = (f[4] & 1u) != 0u;
        const int slot = group ? 1 + (keyId & 3) : 0;
        u64* last = &w->rxPn[slot][qos ? (f[24] & 15u) : 16u];
        if (!w->keySet[slot] || pn <= *last) { ++w->stats.rxReplays; return; }
        *last = pn;
        off += 8u;
    }
    const u8* body = f + off;
    const u32 n = len - off;
    if (!amsdu) {
        DeliverMsdu(w, f + 4, f + 16, body, n, prot, false);
        return;
    }
    // Un MSDU normal con el bit de A-MSDU activado por un tercero (CVE-2020-24588).
    static const u8 llc[6] = { 0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00 };
    if (n >= 6u && memcmp(body, llc, 6u) == 0) { ++w->stats.rxBad; return; }
    u32 pos = 0u, m;
    const u8 *da, *sa, *msdu;
    while (Wifi_NextAmsdu(body, n, &pos, &da, &sa, &msdu, &m)) DeliverMsdu(w, da, sa, msdu, m, prot, true);
}

static void ReleaseSlot(AicWifi* w, AicWifiTid* t) {
    u8& s = t->slot[t->head & (AICW_WINDOW - 1)];
    if (s != 0u) {
        AicWifiHeld& h = w->pool[s - 1u];
        s = 0u;
        --t->held;
        h.used = false;             // nadie mas la toca hasta volver
        DeliverMpdu(w, h.data, h.len, h.decr);
    }
    t->head = static_cast<u16>((t->head + 1u) & 0x0FFFu);
}

static void ReleaseReady(AicWifi* w, AicWifiTid* t) {
    while (t->held != 0u && t->slot[t->head & (AICW_WINDOW - 1)] != 0u) ReleaseSlot(w, t);
    t->sinceMs = w->nowMs;
}

static void SkipGap(AicWifi* w, AicWifiTid* t) {
    while (t->held != 0u && t->slot[t->head & (AICW_WINDOW - 1)] == 0u) ReleaseSlot(w, t);
    ReleaseReady(w, t);
}

static void FlushTid(AicWifi* w, AicWifiTid* t) {
    while (t->held != 0u) SkipGap(w, t);
    t->active = false;
}

static void RxOrdered(AicWifi* w, const u8* f, u32 len, u8 decr) {
    AicWifiTid* t = &w->tid[f[24] & 7u];
    const u16 seq = static_cast<u16>(WbLe16(f + 22) >> 4);
    if (!t->active) {
        t->active = true;
        t->head = seq;
        t->old = 0u;
        t->sinceMs = w->nowMs;
    }
    u32 ahead = (seq - t->head) & 0x0FFFu;
    if (ahead >= 2048u) {
        ++w->stats.rxOld;
        if (++t->old < OLD_LIMIT) return;       // repetida o demasiado tarde
        FlushTid(w, t);                         // el AP ha vuelto a contar
        t->active = true;
        t->head = seq;
        ahead = 0u;
    }
    t->old = 0u;
    if (ahead >= static_cast<u32>(AICW_WINDOW)) {
        const u32 skip = ahead - AICW_WINDOW + 1u;
        if (t->held == 0u) t->head = static_cast<u16>((t->head + skip) & 0x0FFFu);
        else for (u32 i = 0u; i < skip; ++i) ReleaseSlot(w, t);
        ReleaseReady(w, t);
        ahead = (seq - t->head) & 0x0FFFu;
    }
    if (ahead == 0u) {
        DeliverMpdu(w, f, len, decr);
        t->head = static_cast<u16>((t->head + 1u) & 0x0FFFu);
        ReleaseReady(w, t);
        return;
    }
    u8& s = t->slot[seq & (AICW_WINDOW - 1)];
    if (s != 0u) return;                        // repetida
    int free = -1;
    for (int i = 0; i < AICW_REORDER_POOL && free < 0; ++i) if (!w->pool[i].used) free = i;
    if (free < 0 || len > AICW_MPDU_BYTES) {    // sin sitio: mejor un hueco que perderla
        while (t->held != 0u && t->head != seq) ReleaseSlot(w, t);
        t->head = seq;
        DeliverMpdu(w, f, len, decr);
        t->head = static_cast<u16>((seq + 1u) & 0x0FFFu);
        ReleaseReady(w, t);
        return;
    }
    AicWifiHeld& h = w->pool[free];
    h.used = true;
    h.decr = decr;
    h.len = static_cast<u16>(len);
    memcpy(h.data, f, len);
    s = static_cast<u8>(free + 1);
    if (t->held++ == 0u) t->sinceMs = w->nowMs;
}

static void RxData(AicWifi* w, const u8* p, u32 frameLen) {
    const u32 status = Le32(p + 36);
    const u32 flags = Le32(p + 48);
    const u8* f = p + RX_HDR;
    if ((flags & 0x02u) != 0u || (status & 0x100u) != 0u || frameLen < 24u) return; // gestion o FCS malo
    if ((f[0] & 0x0Cu) != 0x08u) return;
    const u32 hdr = Wifi_DataHeaderLen(f, frameLen);
    if (hdr == 0u) { ++w->stats.rxBad; return; }
    if (memcmp(f + 10, w->bssid, 6u) != 0) return;      // resto de otra conexion
    if (p[14] != 0u) w->rssi = static_cast<s8>(p[17]);
    const u8 decr = static_cast<u8>((status >> 2) & 7u);
    const bool qos = (f[0] & 0x80u) != 0u;
    if (qos && (f[4] & 1u) == 0u && (f[0] & 0x40u) == 0u) {
        // El saludo en claro no espera a nadie.
        const bool plain = (f[1] & 0x40u) == 0u;
        if ((flags & 0x20u) != 0u && !plain) { RxOrdered(w, f, frameLen, decr); return; }
        AicWifiTid* t = &w->tid[f[24] & 7u];
        if (t->active && !plain) FlushTid(w, t);
    }
    DeliverMpdu(w, f, frameLen, decr);
}

// --- Avisos del firmware -----------------------------------------------------

static void ScanResult(AicWifi* w, const u8* p, u32 len) {
    if (!w->running || len < 12u + 36u) return;
    u32 n = WbLe16(p);
    if (n > len - 12u) n = len - 12u;
    if (n < 36u) return;
    const u8* f = p + 12;
    WifiFwBss b;
    memcpy(b.bssid, f + 16, 6u);
    b.band = p[6];
    b.channel = FreqChan(p[6], WbLe16(p + 4));
    b.rssi = static_cast<s8>(p[9]);
    b.beaconInterval = WbLe16(f + 32);
    b.capability = WbLe16(f + 34);
    b.ies = f + 36;
    b.iesLen = n - 36u;
    if (b.band < WIFI_BAND_COUNT && b.channel != 0u) WifiCore_OnFwScanResult(&w->core, &b, w->nowMs);
}

static void OpenPort(AicWifi* w) {
    AicWifiMsg* m = Ask(w, ME_CONTROL_PORT, 2u);
    if (!m) return;
    m->params[0] = w->apIdx;
    m->params[1] = 1u;
    m->open = true;
    m->keyGen = w->keyGen;
}

static void Connected(AicWifi* w, const u8* p, u32 len) {
    if (len < 16u) return;
    const u16 status = WbLe16(p);
    if (w->core.state != WIFI_ST_ASSOC) {
        // Se cancelo mientras el firmware terminaba de asociarse.
        if (status == 0u && !w->leaving) {
            AicWifiMsg* m = Ask(w, SM_DISCONNECT, 4u);
            if (m) { WbPutLe16(m->params, 3u); m->params[2] = w->vif; w->leaving = true; w->leavingMs = w->nowMs; }
        }
        return;
    }
    Log(w, status != 0u, status != 0u ? "Asociacion rechazada (estado %u)." : "Asociado (estado %u): empieza %s.",
        static_cast<unsigned>(status), w->core.secure ? "el saludo WPA2" : "el trafico, sin cifrar");
    if (status == 0u) {
        w->linked = true;
        w->apIdx = p[10];
        w->apQos = p[12] != 0u;
        w->portOpen = false;
        if (!w->core.secure) OpenPort(w);
    }
    WifiCore_OnFwConnected(&w->core, p + 2, status, w->nowMs);
    if (w->linked && w->earlyLen != 0u) {
        const u32 n = w->earlyLen;
        w->earlyLen = 0u;
        WifiCore_OnFwRxEthernet(&w->core, w->early, n, WIFI_EAPOL_PLAIN, w->nowMs);
    }
}

static void Unlink(AicWifi* w) {
    w->linked = false;
    w->portOpen = false;
    w->eapolWait = false;
    w->txCount = 0;
    ResetRx(w);
}

static void OnIndication(AicWifi* w, u16 id, const u8* p, u32 len) {
    if (id == MM_FW_PANIC || id == MM_FW_ASSERT) {
        Fail(w, "el firmware del adaptador se ha parado (0x%04X)", static_cast<unsigned>(id));
        return;
    }
    if (!w->running) return;
    if (id == SCANU_RESULT) ScanResult(w, p, len);
    else if (id == SCANU_DONE) WifiCore_OnFwScanDone(&w->core, w->nowMs);
    else if (id == SM_CONNECT_IND) Connected(w, p, len);
    else if (id == SM_DISC_IND) {
        const u16 reason = len >= 2u ? WbLe16(p) : 0u;
        w->leaving = false;
        if (!w->linked && w->core.state != WIFI_ST_ASSOC) return;
        Log(w, true, "El firmware cierra el enlace (motivo %u).", static_cast<unsigned>(reason));
        Unlink(w);
        WifiCore_OnFwDisconnected(&w->core, reason, w->nowMs);
    } else if (id == MM_CONN_LOSS && w->linked) {
        Log(w, false, "Se ha perdido la senal del punto de acceso.");
    }
}

static void DeleteKey(AicWifi* w, u8 hwIdx) {
    AicWifiMsg* m = Ask(w, MM_KEY_DEL, 1u);
    if (m) m->params[0] = hwIdx;
}

static void OnMessage(AicWifi* w, const u8* p, u32 len) {
    if (len < 12u) return;
    const u16 id = WbLe16(p);
    u32 n = WbLe16(p + 6);
    if (n > len - 12u) n = len - 12u;
    const u8* q = p + 12;
    if (w->msgCount != 0 && w->msgSent && w->msg[w->msgHead].cfm == id) {
        const AicWifiMsg& m = w->msg[w->msgHead];
        const u16 req = m.id, gen = m.keyGen;
        const u8 slot = m.keySlot;
        const bool open = m.open;
        PopMsg(w);
        if (w->phase == AICW_BRINGUP) {
            BringUpReply(w, q, n);
        } else if (req == MM_KEY_ADD) {
            if (gen != w->keyGen) {
                if (n >= 2u && q[0] == 0u) DeleteKey(w, q[1]);      // ya no es de esta conexion
            } else if (n < 2u || q[0] != 0u) {
                Fail(w, "el firmware no acepto la clave (estado %u)", n != 0u ? q[0] : 255u);
            } else {
                w->keyIdx[slot] = q[1];
            }
        } else if (open && gen == w->keyGen && w->linked) {
            w->portOpen = true;
            Log(w, false, "Puerto abierto: la consola ya puede enviar.");
        } else if (req == SM_CONNECT && n != 0u && q[0] != 0u) {
            Log(w, true, "El firmware no empezo la conexion (estado %u).", static_cast<unsigned>(q[0]));
            WifiCore_OnFwConnected(&w->core, w->bssid, 1u, w->nowMs);
        }
        return;
    }
    // La busqueda puede terminar antes de que llegue su acuse.
    if (id == SCANU_DONE && w->msgCount != 0 && w->msgSent && w->msg[w->msgHead].id == SCANU_START) PopMsg(w);
    OnIndication(w, id, q, n);
}

void AicWifi_OnRx(AicWifi* w, const u8* data, u32 len, u32 nowMs) {
    w->nowMs = nowMs;
    if (w->gone) return;
    u32 off = 0u;
    while (off + 4u <= len && w->phase != AICW_FAILED) {
        const u8* p = data + off;
        const u32 n = WbLe16(p);
        if (n == 0u) return;
        if ((p[2] & 0x10u) == 0u) {
            if (n + RX_HDR > len - off) { ++w->stats.rxBad; return; }
            if (w->phase == AICW_READY) RxData(w, p, n);
            off += n + RX_HDR;                      // por USB la siguiente va pegada, sin relleno
            continue;
        }
        if (n > len - off - 4u) { ++w->stats.rxBad; return; }
        const u8 type = static_cast<u8>(p[2] & 0x7Fu);
        if (type == 0x11u) {
            OnMessage(w, p + 4, n);
        } else if (type == 0x12u && n >= 8u) {
            ++w->stats.txCfm;
            if (w->eapolWait && (Le32(p + 8) & 0x7FFFFFFFu) == w->eapolSeq) w->eapolWait = false;
        }
        off += 4u + ((n + 3u) & ~3u);
    }
}

// --- Operaciones de wifi_hal -------------------------------------------------

static AicWifi* Self(void* drv) { return static_cast<AicWifi*>(drv); }

static bool OpSetKey(void* drv, const WifiKey* key) {
    AicWifi* w = Self(drv);
    if (!w->linked || key->len != 16u || key->type == WIFI_KEY_IGTK) return false;
    const bool pair = key->type == WIFI_KEY_PAIRWISE;
    const u8 slot = pair ? 0u : static_cast<u8>(1u + (key->index & 3u));
    AicWifiMsg* m = Ask(w, MM_KEY_ADD, 44u);
    if (!m) return false;
    m->keyGen = w->keyGen;
    m->keySlot = slot;
    m->params[0] = pair ? 0u : key->index;
    m->params[1] = pair ? w->apIdx : NO_STA;
    m->params[4] = 16u;
    memcpy(m->params + 8, key->key, 16u);
    m->params[40] = 2u;                     // CCMP
    m->params[41] = w->vif;
    m->params[43] = pair ? 1u : 0u;
    w->keySet[slot] = true;
    for (int i = 0; i < 17; ++i) w->rxPn[slot][i] = key->rxPn;
    // El saludo termina con la de grupo: despues, abrir el puerto una vez.
    if (!pair && !w->portOpen) OpenPort(w);
    return true;
}

static void OpClearKeys(void* drv) {
    AicWifi* w = Self(drv);
    ++w->keyGen;
    // Las que siguen en cola no llegan a salir.
    int keep = 0;
    for (int i = 0; i < w->msgCount; ++i) {
        AicWifiMsg& m = w->msg[(w->msgHead + i) % AICW_MSG_QUEUE];
        const bool sent = i == 0 && w->msgSent;
        if (!sent && (m.id == MM_KEY_ADD || m.id == ME_CONTROL_PORT)) continue;
        AicWifiMsg& to = w->msg[(w->msgHead + keep++) % AICW_MSG_QUEUE];
        if (&to != &m) to = m;
    }
    for (int i = keep; i < w->msgCount; ++i) {
        Wifi_SecureZero(&w->msg[(w->msgHead + i) % AICW_MSG_QUEUE], sizeof(AicWifiMsg));
    }
    w->msgCount = keep;
    for (int s = 0; s < 5; ++s) {
        if (w->keySet[s] && w->keyIdx[s] != NO_STA) DeleteKey(w, w->keyIdx[s]);
        w->keySet[s] = false;
        w->keyIdx[s] = NO_STA;
    }
}

static bool OpScan(void* drv, const WifiScanRequest* r) {
    AicWifi* w = Self(drv);
    AicWifiMsg* m = QueueMsg(w, SCANU_START, SCANU_ACCEPTED, 376u);
    if (!m) return false;
    u8 n = 0u;
    for (int i = 0; i < r->channelCount && n < 42u; ++i) PutChan(m->params + 6 * n++, r->channels[i]);
    u8 names = 1u;                          // la primera, vacia: preguntar por todas
    if (r->ssidLen != 0u) {
        m->params[252 + 33] = r->ssidLen;
        memcpy(m->params + 252 + 34, r->ssid, r->ssidLen);
        names = 2u;
    }
    memset(m->params + 352, 0xFF, 6u);
    m->params[366] = w->vif;
    m->params[367] = n;
    m->params[368] = names;
    return n != 0u;
}

static void OpScanAbort(void* drv) {
    AicWifiMsg* m = Ask(Self(drv), SCANU_CANCEL, 4u);
    if (m) m->params[0] = Self(drv)->vif;
}

static bool OpConnect(void* drv, const WifiConnectRequest* r) {
    AicWifi* w = Self(drv);
    if (r->rsnIeLen > 256u) return false;
    AicWifiMsg* m = Ask(w, SM_CONNECT, 320u);
    if (!m) return false;
    u8* p = m->params;
    p[0] = r->ssidLen;
    memcpy(p + 1, r->ssid, r->ssidLen);
    memcpy(p + 34, r->bssid, 6u);
    WifiChanDef c = r->chan;
    c.passive = 0u;                         // ya se le ha oido
    PutChan(p + 40, c);
    PutLe32(p + 48, r->rsnIe ? 0x09u : 0x08u);  // el puerto lo lleva el host; no es WEP
    WbPutBe16(p + 52, 0x888Eu);
    WbPutLe16(p + 54, r->rsnIeLen);
    p[61] = w->vif;
    if (r->rsnIe) memcpy(p + 64, r->rsnIe, r->rsnIeLen);
    memcpy(w->bssid, r->bssid, 6u);
    Unlink(w);
    Log(w, false, "Autenticacion y asociacion en el canal %u de %s GHz.", static_cast<unsigned>(c.primary),
        c.band == WIFI_BAND_5G ? "5" : "2.4");
    return true;
}

static void OpDisconnect(void* drv, u16 reason) {
    AicWifi* w = Self(drv);
    AicWifiMsg* m = Ask(w, SM_DISCONNECT, 4u);
    if (m) {
        WbPutLe16(m->params, reason);
        m->params[2] = w->vif;
        w->leaving = true;
        w->leavingMs = w->nowMs;
    }
    Unlink(w);
}

static bool OpTxEth(void* drv, const u8* eth, u32 len, u32 flags) {
    AicWifi* w = Self(drv);
    if (!w->linked || len < 14u || TX_HDR + len - 14u + 4u > AICW_TX_BYTES) return false;
    if (w->txCount >= AICW_TX_QUEUE) { ++w->stats.txFull; return false; }
    AicWifiTxFrame& t = w->tx[(w->txHead + w->txCount) % AICW_TX_QUEUE];
    const u32 payload = len - 14u;
    const bool eapol = (flags & WIFI_TX_EAPOL) != 0u;
    u32 total = TX_HDR + payload;
    memset(t.data, 0, TX_HDR);
    u8* d = t.data + 4;
    WbPutLe16(d, payload);
    if (eapol) {
        // Con acuse, para no cambiar las claves antes de que salga.
        w->eapolSeq = static_cast<u16>((w->eapolSeq + 1u) & 0x3Fu);
        PutLe32(d + 4, 0x80000000u | w->eapolSeq);
        w->eapolWait = true;
        w->eapolMs = w->nowMs;
    }
    memcpy(d + 8, eth, 14u);                // destino, origen y tipo, tal cual
    d[22] = 1u;                             // cola de mejor esfuerzo
    d[23] = w->apQos ? 0u : 0xFFu;
    d[24] = w->vif;
    d[25] = w->apIdx;
    memcpy(t.data + TX_HDR, eth + 14, payload);
    if (eapol) while ((total & 3u) != 0u) t.data[total++] = 0u;
    WbPutLe16(t.data, total & 0x0FFFu);
    t.data[2] = 0x01u;
    // Nunca un multiplo exacto de 512: haria falta un paquete vacio detras.
    if ((total & 511u) == 0u) t.data[total++] = 0u;
    t.len = static_cast<u16>(total);
    ++w->txCount;
    return true;
}

static const WifiHalOps kOps = {
    OpSetKey, OpClearKeys, NULL, NULL, NULL, NULL, NULL,
    OpScan, OpScanAbort, OpConnect, OpDisconnect, NULL, OpTxEth
};

static void PumpTx(AicWifi* w) {
    while (w->txCount != 0 && w->linked) {
        AicWifiTxFrame& t = w->tx[w->txHead];
        // Con el puerto cerrado solo pasa el saludo; lo demas espera su turno.
        const bool eapol = t.data[4 + 20] == 0x88u && t.data[4 + 21] == 0x8Eu;
        if (!w->portOpen && !eapol) return;
        if (!w->io.sendData(w->io.user, t.data, t.len)) return;
        ++w->stats.txFrames;
        w->txHead = (w->txHead + 1) % AICW_TX_QUEUE;
        --w->txCount;
    }
}

// --- Superficie --------------------------------------------------------------

void AicWifi_Init(AicWifi* w, const AicWifiIo* io, const WifiRegDomain* reg, bool hasBt, u32 nowMs) {
    memset(w, 0, sizeof(*w));
    w->io = *io;
    w->reg = *reg;
    w->hasBt = hasBt;
    w->nowMs = nowMs;
    memset(w->keyIdx, 0xFF, sizeof(w->keyIdx));
    w->phase = AICW_BRINGUP;
    StartStep(w, ST_CHIP);
}

static bool HostRandom(void* ctx, u8* out, u32 len) {
    AicWifi* w = static_cast<AicWifi*>(ctx);
    return w->io.random(w->io.user, out, len);
}

static void HostRx(void* ctx, const u8* eth, u32 len) {
    AicWifi* w = static_cast<AicWifi*>(ctx);
    WifiLink_NoteFrame(&w->link, false, eth, len);
    w->netRx(w->netCtx, eth, len);
}

static void HostState(void* ctx, u8 state, u8 reason) {
    AicWifi* w = static_cast<AicWifi*>(ctx);
    if (w->netState) w->netState(w->netCtx, state, reason);
}

static void HostLog(void* ctx, const char* line) { Log(static_cast<AicWifi*>(ctx), false, "%s", line); }

bool AicWifi_StartNet(AicWifi* w, const WifiCoreHost* host, const WifiLinkHost* link, u32 nowMs) {
    if (w->phase != AICW_READY || w->running) return false;
    w->nowMs = nowMs;
    WifiDriver d;
    memset(&d, 0, sizeof(d));
    d.ops = &kOps;
    d.ctx = w;
    d.info.name = "aic8800d80";
    d.info.style = WIFI_HAL_FULLMAC;
    d.info.caps = WIFI_CAP_2G | (w->has5g ? WIFI_CAP_5G : 0u) | WIFI_CAP_HW_CCMP;
    memcpy(d.info.mac, w->mac, 6u);
    for (int b = 0; b < WIFI_BAND_COUNT; ++b) {
        d.info.band[b].ht = true;
        d.info.band[b].vht = b == WIFI_BAND_5G;
        d.info.band[b].maxWidthMhz = b == WIFI_BAND_5G ? 80u : 20u;
    }
    w->netRx = host->rx_eth;
    w->netState = host->state;
    w->netCtx = host->ctx;
    WifiCoreHost h;
    h.ctx = w;
    h.random = HostRandom;
    h.state = HostState;
    h.rx_eth = HostRx;
    h.log = HostLog;
    w->drv = d;
    if (!WifiCore_Init(&w->core, &w->drv, &h, &w->reg, nowMs)) return false;
    WifiLink_Init(&w->link, &w->core, link, nowMs);
    w->running = true;
    return true;
}

void AicWifi_StopNet(AicWifi* w) {
    w->gone = true;             // el adaptador puede no estar: nada de mensajes nuevos
    if (w->running) {
        WifiLink_Stop(&w->link);
        WifiCore_Shutdown(&w->core);
        w->running = false;
    }
    Unlink(w);
    Wifi_SecureZero(w->msg, sizeof(w->msg));
    w->msgCount = 0;
    w->msgSent = false;
}

void AicWifi_Tick(AicWifi* w, u32 nowMs) {
    w->nowMs = nowMs;
    if (w->phase == AICW_FAILED || w->phase == AICW_OFF || w->gone) return;
    PumpMsg(w);
    if (!w->running) return;
    for (int i = 0; i < 8; ++i) {
        AicWifiTid* t = &w->tid[i];
        if (t->held != 0u && Due(nowMs, t->sinceMs + REORDER_MS)) {
            ++w->stats.rxTimeouts;
            SkipGap(w, t);
        }
    }
    WifiCore_Tick(&w->core, nowMs);
    WifiLink_Tick(&w->link, nowMs);
    PumpMsg(w);
    PumpTx(w);
}

bool AicWifi_SendEthernet(AicWifi* w, const u8* eth, u32 len, u32 nowMs) {
    if (!w->running || w->phase != AICW_READY || w->gone) return false;
    w->nowMs = nowMs;
    WifiLink_NoteFrame(&w->link, true, eth, len);
    const bool ok = WifiCore_SendEthernet(&w->core, eth, len, nowMs);
    if (ok) PumpTx(w);
    return ok;
}

// --- Interfaz USB ------------------------------------------------------------

bool AicWifi_IsRunningId(u16 vid, u16 pid) {
    return (vid == 0xA69Cu && (pid == 0x8D81u || pid == 0x8D83u)) || (vid == 0x368Bu && pid == 0x8D81u);
}

u8 AicWifi_BootUi(u8 bootState, u32 ageMs) {
    switch (bootState) {
        case AIC_BOOT_LOADING: return WIFI_UI_STARTING;
        case AIC_BOOT_STARTED: return ageMs < 30000u ? WIFI_UI_STARTING : WIFI_UI_NONE;
        case AIC_BOOT_MISSING: return WIFI_UI_FW_MISSING;
        case AIC_BOOT_CORRUPT: return WIFI_UI_FW_CORRUPT;
        case AIC_BOOT_FAILED:  return WIFI_UI_ADAPTER_ERROR;
        default:               return WIFI_UI_NONE;
    }
}

bool AicWifi_ParseInterface(const u8* d, u32 len, AicWifiEndpoints* out) {
    memset(out, 0, sizeof(*out));
    if (len < 9u || d[0] < 9u || d[1] != 4u || d[3] != 0u || d[5] != 0xFFu) return false;
    out->ifNum = d[2];
    u32 off = d[0];
    while (off + 2u <= len) {
        const u8* e = d + off;
        if (e[0] < 2u || off + e[0] > len || e[1] == 0x04u || e[1] == 0x0Bu || e[1] == 0x02u) break;
        if (e[1] == 0x05u && e[0] >= 7u && (e[3] & 3u) == 2u) {
            const u16 mps = static_cast<u16>(WbLe16(e + 4) & 0x07FFu);
            if (out->maxPkt == 0u) out->maxPkt = mps;
            if (mps != out->maxPkt) return false;
            if ((e[2] & 0x80u) != 0u) {
                if (out->dataIn == 0u) out->dataIn = e[2];
                else if (out->msgIn == 0u) out->msgIn = e[2];
            } else if (out->dataOut == 0u) out->dataOut = e[2];
            else if (out->msgOut == 0u) out->msgOut = e[2];
        }
        off += e[0];
    }
    return out->dataIn != 0u && out->dataOut != 0u;
}

#endif // ANYLINK_WIFI_AIC
