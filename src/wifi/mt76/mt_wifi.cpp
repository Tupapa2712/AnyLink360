// SPDX-License-Identifier: GPL-3.0-or-later
#include "mt_wifi.h"
#include "../wifi_device_db.h"

#include <stdio.h>
#include <string.h>

static const u32 kFlushMs = 20u;

static const MtChipFiles kFiles[] = {
    { MT_CHIP_MT7921, "MT7921AU",       "WIFI_MT7961_patch_mcu_1_2_hdr.bin", "WIFI_RAM_CODE_MT7961_1.bin" },
    { MT_CHIP_MT76X2, "MT7612U/MT7632U", "mt7662u_rom_patch.bin",             "mt7662u.bin" }
};

const MtChipFiles* MtWifi_FilesFor(u16 vid, u16 pid) {
    const WifiDevice* d = Wifi_FindDevice(vid, pid);
    if (!d || d->ifClass != 0xFFu) return NULL;
    if (d->chip == WIFI_CHIP_MT7921) return &kFiles[0];     // el MT7902 comparte driver, pero no firmware
    return d->chip == WIFI_CHIP_MT76X2 ? &kFiles[1] : NULL;
}

const MtChipFiles* MtWifi_FilesForDriver(u8 driver) {
    return driver == WIFI_DRV_MT7921 ? &kFiles[0] : driver == WIFI_DRV_MT76X2 ? &kFiles[1] : NULL;
}

static MtWifi* Self(void* p) { return static_cast<MtWifi*>(p); }
static bool Is7921(const MtWifi* w) { return w->files->chip == MT_CHIP_MT7921; }
static mt76_bus* Bus(MtWifi* w) { return Is7921(w) ? &w->u.c2.bus : &w->u.x2.bus; }
static bool Dead(const MtWifi* w) { return mt76_dead(Bus(const_cast<MtWifi*>(w))); }
static void Log(MtWifi* w, bool error, const char* line) { w->io.log(w->io.user, error, line); }
static u32 Now(const MtWifi* w) { return w->io.now_ms(w->io.user); }

// El MT7921 elige la velocidad en su firmware y no la cuenta.
u32 MtWifi_RateMbps(const MtWifi* w) {
    static const u8 cck[4] = { 1, 2, 5, 11 };
    static const u8 ofdm[8] = { 6, 9, 12, 18, 24, 36, 48, 54 };
    static const u16 bits20[10] = { 39, 78, 117, 156, 234, 312, 351, 390, 468, 520 };   // un flujo a 20 MHz, en sextos de Mbps
    if (Is7921(w) || w->u.x2.rates.count == 0u) return 0u;
    const u32 v = w->u.x2.rates.val[w->u.x2.rates.cur], phy = v >> 13;
    if (phy == 0u) return cck[v & 3u];
    if (phy == 1u) return ofdm[v & 7u];
    const u32 mcs = phy == 4u ? v & 15u : v & 7u, nss = 1u + (phy == 4u ? (v >> 4) & 3u : (v >> 3) & 1u);
    const u32 bw = (v >> 7) & 3u;
    u32 rate = bits20[mcs < 10u ? mcs : 9u] * nss;
    rate = bw == 2u ? rate * 9u / 2u : bw == 1u ? rate * 27u / 13u : rate;
    if ((v & MT_BIT(9)) != 0u) rate = rate * 10u / 9u;
    return rate / 6u;
}

// --- Cola de envio de datos ------------------------------------------------------

static bool ChipTx(MtWifi* w, const u8* f, u32 len, bool data, u32 flags) {
    const bool encrypt = (flags & WIFI_TX_ENCRYPT) != 0u, low = !data || (flags & WIFI_TX_EAPOL) != 0u;
    return Is7921(w) ? mt7921_tx(&w->u.c2, f, len, data, encrypt, low)
                     : mt76x2_tx(&w->u.x2, f, len, data, encrypt, low, (flags & WIFI_TX_HOST_IV) != 0u);
}

static void PumpTx(MtWifi* w) {
    while (w->txCount != 0) {
        const MtTxFrame& f = w->tx[w->txHead];
        if (!ChipTx(w, f.data, f.len, true, f.flags)) return;   // sin hueco o sin permiso: en la vuelta siguiente
        ++w->stats.txFrames;
        w->txHead = (w->txHead + 1) % MT_TX_QUEUE;
        --w->txCount;
    }
}

// Lo que quede en la cola va con la clave anterior: se le da un plazo corto.
static void FlushTx(MtWifi* w) {
    const u32 t0 = Now(w);
    for (;;) {
        PumpTx(w);
        if (w->txCount == 0 || Dead(w) || Now(w) - t0 >= kFlushMs) break;
        w->io.delay_us(w->io.user, 1000u);
    }
    w->stats.txLate += w->txCount;
    w->txCount = 0;
    if (!Dead(w)) w->io.bulk_idle(w->io.user, kFlushMs);
}

// --- Operaciones de wifi_hal ------------------------------------------------------

// Cambiar de canal o esperar al firmware lleva decenas de ms: sin esto, el
// nucleo los descontaria de sus plazos.
static void SyncClock(MtWifi* w) { w->core.nowMs = Now(w); }

static bool OpSetKey(void* p, const WifiKey* key) {
    MtWifi* w = Self(p);
    if (Dead(w) || key->len != 16u || (key->type == WIFI_KEY_IGTK && !Is7921(w))) return false;
    if (key->type == WIFI_KEY_IGTK) {
        const bool done = mt7921_set_igtk(&w->u.c2, key->key);
        SyncClock(w);
        return done;
    }
    FlushTx(w);
    const bool pair = key->type == WIFI_KEY_PAIRWISE;
    const bool ok = Is7921(w) ? mt7921_set_key(&w->u.c2, pair, key->index, key->key)
                              : mt76x2_set_key(&w->u.x2, pair, key->index, key->key);
    SyncClock(w);
    return ok;
}

// Las claves del chip se borran con la estacion, en OpSetBssid.
static void OpClearKeys(void* p) { Self(p)->txCount = 0; }

static bool OpSetChannel(void* p, const WifiChanDef* c) {
    MtWifi* w = Self(p);
    if (Dead(w)) return false;
    bool ok = true;
    // Al conectar, el canal se pone en OpSetBssid, ya con todo calibrado.
    if (Is7921(w)) w->u.c2.chan = *c;
    else if (w->core.state == WIFI_ST_SCANNING) ok = mt76x2_set_channel(&w->u.x2, c, true);
    else w->u.x2.chan = *c;
    SyncClock(w);
    return ok;
}

static void Leave(MtWifi* w) {
    w->authorized = false;
    if (Is7921(w)) mt7921_leave(&w->u.c2);
    else mt76x2_leave(&w->u.x2);
}

static bool OpSetBssid(void* p, const u8 bssid[6]) {
    static const u8 none[6] = { 0 };
    MtWifi* w = Self(p);
    w->txCount = 0;
    if (Dead(w)) return false;
    Leave(w);
    bool ok = true;
    if (memcmp(bssid, none, 6u) != 0) {
        mt76_peer& peer = Is7921(w) ? w->u.c2.peer : w->u.x2.peer;
        memset(&peer, 0, sizeof(peer));
        memcpy(peer.addr, bssid, 6u);
        if (Is7921(w)) {
            w->u.c2.rssi = w->core.bss.rssi;
            ok = mt7921_join(&w->u.c2);
        } else {
            const WifiChanDef chan = w->u.x2.chan;
            ok = mt76x2_set_channel(&w->u.x2, &chan, false) && mt76x2_join(&w->u.x2);
        }
        if (!ok) Leave(w);
    }
    SyncClock(w);
    return ok && !Dead(w);
}

static bool OpSetAssoc(void* p, const WifiAssocInfo* a) {
    MtWifi* w = Self(p);
    if (Dead(w)) return false;
    if (!a) {
        w->txCount = 0;
        w->io.bulk_idle(w->io.user, kFlushMs);      // que salga la despedida
        return true;
    }
    mt76_peer& c = Is7921(w) ? w->u.c2.peer : w->u.x2.peer;
    memset(&c, 0, sizeof(c));
    memcpy(c.addr, a->bssid, 6u);
    c.aid = a->aid;
    c.qos = a->qos;
    c.ht = a->ht;
    c.vht = a->vht;
    c.beacon_interval = a->beaconInterval;
    c.dtim_period = a->dtimPeriod;
    if (a->bss) {
        c.short_preamble = (a->bss->capability & 0x0020u) != 0u;
        c.short_slot = (a->bss->capability & 0x0400u) != 0u;
    }
    if (a->bss && a->ht) {
        c.ht_cap = a->bss->htCap;
        c.ht_ampdu = a->bss->htAmpdu;
        memcpy(c.ht_rx_mask, a->bss->htRxMask, sizeof(c.ht_rx_mask));
    }
    if (a->bss && a->vht) {
        c.vht_cap = a->bss->vhtCap;
        c.vht_rx_map = c.vht_tx_map = a->bss->vhtRxMap;
    }
    // CCK 1, 2, 5.5, 11 y OFDM 6..54, en unidades de 500 kbit/s
    static const u8 kRates[12] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 };
    const u32 first = a->chan.band == WIFI_BAND_5G ? 4u : 0u;
    for (u32 r = 0u; r < a->rateCount; ++r) {
        for (u32 i = first; i < 12u; ++i) {
            if (kRates[i] != (a->rates[r] & 0x7Fu)) continue;
            c.rates |= static_cast<u16>(1u << (i - first));
            if ((a->rates[r] & 0x80u) != 0u) c.basic_rates |= static_cast<u16>(1u << (i - first));
        }
    }
    const bool ok = Is7921(w) ? mt7921_assoc(&w->u.c2) : mt76x2_assoc(&w->u.x2);
    SyncClock(w);
    return ok;
}

static bool OpTxMgmt(void* p, const u8* f, u32 len) {
    MtWifi* w = Self(p);
    // Con PMF, el MT7921 cifra la gestion; al MT76x2 le llega ya cifrada.
    const u32 flags = Is7921(w) && (f[1] & 0x40u) != 0u ? static_cast<u32>(WIFI_TX_ENCRYPT) : 0u;
    const bool ok = !Dead(w) && ChipTx(w, f, len, false, flags);
    SyncClock(w);
    return ok;
}

static bool OpTxData(void* p, const u8* f, u32 len, u32 flags) {
    MtWifi* w = Self(p);
    if (Dead(w) || len > WIFI_MAX_MPDU) return false;
    if (w->txCount == MT_TX_QUEUE) {
        ++w->stats.txFull;
        return false;
    }
    // Todo por la cola, para que las tramas salgan en el orden de su secuencia.
    MtTxFrame& q = w->tx[(w->txHead + w->txCount) % MT_TX_QUEUE];
    q.len = static_cast<u16>(len);
    q.flags = static_cast<u8>(flags);
    memcpy(q.data, f, len);
    ++w->txCount;
    PumpTx(w);
    return true;
}

static bool OpScan(void* p, const WifiScanRequest* req) {
    MtWifi* w = Self(p);
    return !Dead(w) && mt7921_scan(&w->u.c2, req);
}
static void OpScanAbort(void* p) {
    MtWifi* w = Self(p);
    if (!Dead(w)) mt7921_cancel_scan(&w->u.c2);
}

static const WifiHalOps kOps = {
    OpSetKey, OpClearKeys, OpSetChannel, OpSetBssid, OpSetAssoc, OpTxMgmt, OpTxData,
    OpScan, OpScanAbort, NULL, NULL, NULL, NULL
};

// --- Lo que admite el chip ----------------------------------------------------------

struct Radio { bool ht, vht, ldpc, txStbc, rxStbc; u8 nss, width5; };

static Radio Caps(const MtWifi* w) {
    Radio r;
    if (Is7921(w)) {
        const mt7921_dev& d = w->u.c2;
        r.ht = d.ht;
        r.vht = d.vht;
        r.ldpc = d.rx_ldpc;
        r.txStbc = d.tx_stbc;
        r.rxStbc = d.rx_stbc;
        r.nss = d.nss;
        r.width5 = static_cast<u8>(d.max_bw >= 2u && d.vht ? 80u : d.max_bw != 0u ? 40u : 20u);
    } else {
        r.ht = r.ldpc = r.txStbc = r.rxStbc = true;
        r.vht = w->u.x2.vht;
        r.nss = 2u;
        r.width5 = static_cast<u8>(r.vht ? 80u : 40u);
    }
    return r;
}

static void HtCap(const Radio& r, bool five, u8 cap[26]) {
    u32 info = 0x000Cu | 0x0020u;                       // sin ahorro SMPS, intervalo corto a 20 MHz
    if (r.ldpc) info |= 0x0001u;
    if (five && r.width5 >= 40u) info |= 0x0002u | 0x0040u;
    if (r.txStbc && r.nss > 1u) info |= 0x0080u;
    if (r.rxStbc) info |= 0x0100u;
    memset(cap, 0, 26u);
    WbPutLe16(cap, info);
    cap[2] = 3u | (5u << 2);                            // 64 KB, 4 us
    for (u32 i = 0u; i < r.nss && i < 4u; ++i) cap[3u + i] = 0xFFu;
    WbPutLe16(cap + 13, 150u * r.nss);
    cap[15] = 1u;                                       // los mismos MCS al enviar
}

static void VhtCap(const Radio& r, u8 cap[12]) {
    u32 info = 7u << 23, mcs = 0u;                      // MPDU de 3895
    if (r.ldpc) info |= 1u << 4;
    if (r.width5 >= 80u) info |= 1u << 5;               // intervalo corto a 80 MHz
    if (r.txStbc && r.nss > 1u) info |= 1u << 7;
    if (r.rxStbc) info |= 1u << 8;
    for (u32 i = 0u; i < 8u; ++i) mcs |= (i < r.nss ? 2u : 3u) << (i * 2u);
    WbPutLe32(cap, info);
    WbPutLe16(cap + 4, mcs);
    WbPutLe16(cap + 6, 390u * r.nss);
    WbPutLe16(cap + 8, mcs);
    WbPutLe16(cap + 10, 390u * r.nss);
}

// --- Anfitrion de wifi_core --------------------------------------------------------

static bool HostRandom(void* p, u8* out, u32 len) { return Self(p)->netRandom(Self(p)->netCtx, out, len); }

static void HostRx(void* p, const u8* eth, u32 len) {
    MtWifi* w = Self(p);
    WifiLink_NoteFrame(&w->link, false, eth, len);
    w->netRx(w->netCtx, eth, len);
}

static void HostState(void* p, u8 state, u8 reason) {
    MtWifi* w = Self(p);
    if (w->netState) w->netState(w->netCtx, state, reason);
}

static void HostLog(void* p, const char* line) { Log(Self(p), false, line); }

// --- Vida del driver -----------------------------------------------------------------

const char* MtWifi_Open(MtWifi* w, const mt76_io* io, const MtChipFiles* files, const u8* patch, u32 patchLen,
                        const u8* ram, u32 ramLen, const WifiRegDomain* reg, const u8 fallbackMac[6],
                        bool* badFile) {
    memset(w, 0, sizeof(*w));
    w->io = *io;
    w->files = files;
    const char* bad;
    bool ownMac;
    if (Is7921(w)) {
        mt7921_fw fw = { patch, patchLen, ram, ramLen };
        bad = mt7921_open(&w->u.c2, io, &fw, reg, fallbackMac, badFile);
        memcpy(w->mac, w->u.c2.mac, 6u);
        ownMac = w->u.c2.mac_valid;
    } else {
        mt76x2_fw fw = { patch, patchLen, ram, ramLen };
        bad = mt76x2_open(&w->u.x2, io, &fw, fallbackMac, badFile);
        memcpy(w->mac, w->u.x2.mac, 6u);
        ownMac = w->u.x2.mac_valid;
    }
    if (bad) return bad;
    w->started = true;
    if (!ownMac) Log(w, false, "El adaptador no trae MAC propia: se usa una local.");
    const Radio r = Caps(w);
    const u32 rev = Is7921(w) ? w->u.c2.rev : mt76x2_rev(&w->u.x2);
    const u32 chip = Is7921(w) ? w->u.c2.chip : mt76x2_chip(&w->u.x2);
    char line[160];
    _snprintf(line, sizeof(line) - 1u, "%s (chip %04X, revision %02X), %u flujo(s), %u MHz, firmware %s.",
              files->name, static_cast<unsigned>(chip), static_cast<unsigned>(rev), static_cast<unsigned>(r.nss),
              static_cast<unsigned>(r.width5), Is7921(w) ? w->u.c2.fw_ver : w->u.x2.fw_ver);
    line[sizeof(line) - 1u] = '\0';
    Log(w, false, line);
    return NULL;
}

void MtWifi_Close(MtWifi* w) {
    if (w->running) MtWifi_StopNet(w);
    if (w->started) {
        if (Is7921(w)) mt7921_close(&w->u.c2);
        else mt76x2_close(&w->u.x2);
    }
    w->started = false;
}

bool MtWifi_Failed(const MtWifi* w) { return w->started && (Dead(w) || (Is7921(w) && w->u.c2.fw_crash)); }

bool MtWifi_StartNet(MtWifi* w, const WifiCoreHost* host, const WifiLinkHost* link, const WifiRegDomain* reg,
                     u32 nowMs) {
    if (!w->started || w->running) return false;
    const bool two = Is7921(w) ? w->u.c2.has_2ghz : w->u.x2.has_2ghz;
    const bool five = Is7921(w) ? w->u.c2.has_5ghz : w->u.x2.has_5ghz;
    const Radio r = Caps(w);
    WifiDriver v;
    memset(&v, 0, sizeof(v));
    v.ops = &kOps;
    v.ctx = w;
    v.info.name = w->files->name;
    v.info.style = WIFI_HAL_SOFTMAC;
    v.info.caps = WIFI_CAP_HW_CCMP | WIFI_CAP_HW_CCMP_IV | (two ? WIFI_CAP_2G : 0) | (five ? WIFI_CAP_5G : 0) |
                  WIFI_CAP_MFP | (Is7921(w) ? WIFI_CAP_HW_SCAN | WIFI_CAP_HW_MGMT : WIFI_CAP_MFP_HOST_IV);
    memcpy(v.info.mac, w->mac, 6u);
    for (int b = 0; b < WIFI_BAND_COUNT; ++b) {
        WifiBandCaps& c = v.info.band[b];
        const bool is5 = b == WIFI_BAND_5G;
        c.ht = r.ht;
        HtCap(r, is5, c.htCap);
        c.vht = is5 && r.vht;
        if (c.vht) VhtCap(r, c.vhtCap);
        c.maxWidthMhz = is5 && r.ht ? r.width5 : static_cast<u8>(20);
    }
    w->netRx = host->rx_eth;
    w->netState = host->state;
    w->netRandom = host->random;
    w->netCtx = host->ctx;
    WifiCoreHost h;
    h.ctx = w;
    h.random = HostRandom;
    h.state = HostState;
    h.rx_eth = HostRx;
    h.log = HostLog;
    w->drv = v;
    if (!WifiCore_Init(&w->core, &w->drv, &h, reg, nowMs)) return false;
    WifiLink_Init(&w->link, &w->core, link, nowMs);
    w->running = true;
    return true;
}

void MtWifi_StopNet(MtWifi* w) {
    if (!w->running) return;
    WifiLink_Stop(&w->link);
    WifiCore_Shutdown(&w->core);
    w->running = false;
    w->txCount = 0;
    w->heldCount = 0;
}

// --- Recepcion ---------------------------------------------------------------------

static void RxOne(MtWifi* w, u8* data, u32 len) {
    u8* f;
    u32 n;
    WifiRxInfo rx;
    memset(&rx, 0, sizeof(rx));
    if (Is7921(w)) {
        mt7921_rx r;
        if (mt7921_rx_packet(&w->u.c2, data, len, false, &f, &n, &r) != MT7921_RX_FRAME) return;
        if (r.rssi > -127) w->rssi = r.rssi;
        rx.band = r.band;
        rx.channel = r.channel;
        rx.flags = (r.decrypted ? WIFI_RX_DECRYPTED : 0u) | (r.same_mpdu ? WIFI_RX_SAME_MPDU : 0u);
    } else {
        mt76x2_rx r;
        if (!mt76x2_rx_packet(&w->u.x2, data, len, &f, &n, &r)) return;
        if (r.rssi > -127) w->rssi = r.rssi;
        rx.band = r.band;
        rx.channel = r.channel;
        rx.flags = r.decrypted ? WIFI_RX_DECRYPTED : 0u;
    }
    rx.rssi = w->rssi;
    ++w->stats.rxFrames;
    WifiCore_OnRxFrame(&w->core, f, n, &rx, Now(w));
}

// Procesar una puede guardar otras: la primera no se suelta hasta acabar con ella.
static void DrainHeld(MtWifi* w) {
    if (w->draining) return;
    w->draining = true;
    while (w->heldCount != 0) {
        MtRxHeld& h = w->held[w->heldHead];
        if (w->running) RxOne(w, h.data, h.len);
        if (w->heldCount == 0) break;
        w->heldHead = (w->heldHead + 1) % MT_RX_HELD;
        --w->heldCount;
    }
    w->draining = false;
}

void MtWifi_OnRx(MtWifi* w, u8* data, u32 len) {
    if (!w->running || Dead(w)) return;
    DrainHeld(w);
    RxOne(w, data, len);
}

void MtWifi_PumpedRx(MtWifi* w, u8* data, u32 len) {
    if (Is7921(w)) {
        u8* f;
        u32 n;
        mt7921_rx r;
        if (mt7921_rx_packet(&w->u.c2, data, len, true, &f, &n, &r) != MT7921_RX_FRAME) return;
    }
    if (!w->running || len > MT_RX_BYTES) return;
    if (w->heldCount == MT_RX_HELD) {
        ++w->stats.rxLost;
        return;
    }
    MtRxHeld& h = w->held[(w->heldHead + w->heldCount) % MT_RX_HELD];
    h.len = len;
    memcpy(h.data, data, len);
    ++w->heldCount;
}

void MtWifi_Tick(MtWifi* w, u32) {
    if (!w->running || MtWifi_Failed(w)) return;
    DrainHeld(w);
    if (Is7921(w)) {
        mt7921_dev& d = w->u.c2;
        mt7921_tick(&d);
        if (d.scan_done) {
            d.scan_done = d.scanning = false;
            WifiCore_OnFwScanDone(&w->core, Now(w));
        }
        if (!w->authorized && w->core.state == WIFI_ST_CONNECTED) {
            w->authorized = true;
            mt7921_authorized(&d);
        }
    } else {
        mt76x2_tick(&w->u.x2);
    }
    // El chip puede haber tardado: con la hora de antes, los plazos nacerian vencidos.
    WifiCore_Tick(&w->core, Now(w));
    WifiLink_Tick(&w->link, Now(w));
    PumpTx(w);
}

bool MtWifi_SendEthernet(MtWifi* w, const u8* eth, u32 len, u32 nowMs) {
    if (!w->running) return false;
    WifiLink_NoteFrame(&w->link, true, eth, len);
    return WifiCore_SendEthernet(&w->core, eth, len, nowMs);
}
