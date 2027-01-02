// SPDX-License-Identifier: GPL-3.0-or-later
#include "rtw_wifi.h"
#include "rtw_reg.h"
#include "rtw_tables.h"
#include "../wifi_device_db.h"

#include <stdio.h>
#include <string.h>

// Sus cabeceras no se pueden incluir juntas.
extern const struct rtw_chip_info rtw8812a_hw_spec, rtw8821a_hw_spec, rtw8821c_hw_spec, rtw8822b_hw_spec,
    rtw8822c_hw_spec;

static const u32 kFlushMs = 20u;

static const RtwChipFiles kFiles[] = {
    { RTW_CHIP_TYPE_8821C, "RTL8821CU/8811CU", "rtw8821c_fw.bin", "rtw8821c_tables.bin" },
    { RTW_CHIP_TYPE_8822B, "RTL8822BU/8812BU", "rtw8822b_fw.bin", "rtw8822b_tables.bin" },
    { RTW_CHIP_TYPE_8822C, "RTL8822CU",        "rtw8822c_fw.bin", "rtw8822c_tables.bin" },
    { RTW_CHIP_TYPE_8812A, "RTL8812AU",        "rtw8812a_fw.bin", "rtw8812a_tables.bin" },
    { RTW_CHIP_TYPE_8821A, "RTL8821AU/8811AU", "rtw8821a_fw.bin", "rtw8821a_tables.bin" }
};

const RtwChipFiles* RtwWifi_FilesForChip(u8 chip) {
    for (u32 i = 0u; i < sizeof(kFiles) / sizeof(kFiles[0]); ++i) if (kFiles[i].chip == chip) return &kFiles[i];
    return NULL;
}

const RtwChipFiles* RtwWifi_FilesForChipId(u8 id) {
    switch (id) {
        case 0x04: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8812A);
        case 0x05: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8821A);
        case 0x09: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8821C);
        case 0x0A: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8822B);
        case 0x13: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8822C);
        default:   return NULL;
    }
}

const RtwChipFiles* RtwWifi_FilesFor(u16 vid, u16 pid, bool* ambiguous) {
    const WifiDevice* d = Wifi_FindDevice(vid, pid);
    if (ambiguous) *ambiguous = d && d->altChip != WIFI_CHIP_NONE;
    if (!d || d->ifClass != 0xFFu || d->drivers[0] != WIFI_DRV_RTW88) return NULL;
    switch (d->chip) {
        case WIFI_CHIP_RTL8821C: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8821C);
        case WIFI_CHIP_RTL8822B: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8822B);
        case WIFI_CHIP_RTL8822C: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8822C);
        case WIFI_CHIP_RTL8812A: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8812A);
        case WIFI_CHIP_RTL8821A: return RtwWifi_FilesForChip(RTW_CHIP_TYPE_8821A);
        default:                 return NULL;
    }
}

static const rtw_chip_info* ChipInfo(u8 chip) {
    switch (chip) {
        case RTW_CHIP_TYPE_8821C: return &rtw8821c_hw_spec;
        case RTW_CHIP_TYPE_8822B: return &rtw8822b_hw_spec;
        case RTW_CHIP_TYPE_8822C: return &rtw8822c_hw_spec;
        case RTW_CHIP_TYPE_8812A: return &rtw8812a_hw_spec;
        default:                  return &rtw8821a_hw_spec;
    }
}

static RtwWifi* Self(void* p) { return static_cast<RtwWifi*>(p); }

static void Log(RtwWifi* w, bool error, const char* line) { w->io.log(w->io.user, error, line); }

// --- Transporte ----------------------------------------------------------------

static bool IoControl(void* p, bool in, u16 addr, u8* buf, u16 len) {
    return Self(p)->io.control(Self(p)->io.user, in, addr, buf, len);
}
static bool IoBulkOut(void* p, u8 ep, const u8* desc, u32 descLen, const u8* data, u32 len, u32 pad) {
    RtwWifi* w = Self(p);
    return w->io.bulkOut(w->io.user, ep, desc, descLen, data, len, pad, w->sendingData);
}
static void IoPump(void* p) { Self(p)->io.peekRx(Self(p)->io.user); }
static bool IoGone(void* p) { return Self(p)->io.gone(Self(p)->io.user); }
static const rtw_usb_io kIo = { IoControl, IoBulkOut, IoPump, IoGone };

// --- Cola de envio de datos ------------------------------------------------------

static void PumpTx(RtwWifi* w) {
    while (w->txCount != 0) {
        const RtwTxFrame& f = w->tx[w->txHead];
        w->sendingData = true;
        const bool ok = rtw_sta_tx(&w->dev, f.data, f.len, f.flags);
        w->sendingData = false;
        if (!ok) return;            // sin hueco o sin permiso: en la vuelta siguiente
        ++w->stats.txFrames;
        w->txHead = (w->txHead + 1) % RTW_TX_QUEUE;
        --w->txCount;
    }
}

// Lo que quede en la cola va con la clave anterior: se le da un plazo corto.
static void FlushTx(RtwWifi* w) {
    const u32 t0 = rtw_now_ms();
    for (;;) {
        PumpTx(w);
        if (w->txCount == 0 || rtw_io_dead(&w->dev) || rtw_now_ms() - t0 >= kFlushMs) break;
        rtw_delay_us(1000u);
    }
    w->stats.txLate += w->txCount;
    w->txCount = 0;
}

// --- Operaciones de wifi_hal ------------------------------------------------------

// Cambiar de canal o calibrar lleva decenas de ms: sin esto, el nucleo los
// descontaria del tiempo de escucha y de los plazos.
static void SyncClock(RtwWifi* w) { w->core.nowMs = rtw_now_ms(); }

static bool OpSetKey(void* p, const WifiKey* key) {
    RtwWifi* w = Self(p);
    if (key->len != 16u || key->type == WIFI_KEY_IGTK) return false;
    FlushTx(w);
    return rtw_sta_set_key(&w->dev, key->type == WIFI_KEY_PAIRWISE, key->index, key->peer, key->key);
}

static void OpClearKeys(void* p) {
    RtwWifi* w = Self(p);
    w->txCount = 0;
    if (!rtw_io_dead(&w->dev)) rtw_sta_clear_keys(&w->dev);
}

static bool OpSetChannel(void* p, const WifiChanDef* c) {
    RtwWifi* w = Self(p);
    if (rtw_io_dead(&w->dev)) return false;
    rtw_sta_set_channel(&w->dev, c->center, c->primary,
                        static_cast<u8>(c->widthMhz == 80u ? RTW_CHANNEL_WIDTH_80 :
                                        c->widthMhz == 40u ? RTW_CHANNEL_WIDTH_40 : RTW_CHANNEL_WIDTH_20));
    SyncClock(w);
    return !rtw_io_dead(&w->dev);
}

static bool OpSetBssid(void* p, const u8 bssid[6]) {
    RtwWifi* w = Self(p);
    if (rtw_io_dead(&w->dev)) return false;
    rtw_sta_set_bssid(&w->dev, bssid);
    SyncClock(w);
    return !rtw_io_dead(&w->dev);
}

static bool OpSetAssoc(void* p, const WifiAssocInfo* a) {
    RtwWifi* w = Self(p);
    if (rtw_io_dead(&w->dev)) return false;
    if (!a) {
        w->txCount = 0;
        rtw_sta_disassoc(&w->dev);
        return true;
    }
    rtw_peer_caps& c = w->dev.peer.caps;
    memset(&c, 0, sizeof(c));
    memcpy(c.addr, a->bssid, 6u);
    c.ht = a->ht;
    c.vht = a->vht;
    c.bw = static_cast<u8>(a->chan.widthMhz == 80u ? RTW_CHANNEL_WIDTH_80 :
                           a->chan.widthMhz == 40u ? RTW_CHANNEL_WIDTH_40 : RTW_CHANNEL_WIDTH_20);
    if (a->bss && a->ht) {
        c.ht_cap = a->bss->htCap;
        c.ht_ampdu_factor = static_cast<u8>(a->bss->htAmpdu & 3u);
        memcpy(c.ht_rx_mask, a->bss->htRxMask, sizeof(c.ht_rx_mask));
    }
    if (a->bss && a->vht) {
        c.vht_cap = a->bss->vhtCap;
        c.vht_rx_map = a->bss->vhtRxMap;
    }
    // CCK 1, 2, 5.5, 11 y OFDM 6..54, en unidades de 500 kbit/s
    static const u8 kRates[12] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 };
    const u32 first = a->chan.band == WIFI_BAND_5G ? 4u : 0u;
    for (u32 r = 0u; r < a->rateCount; ++r)
        for (u32 i = first; i < 12u; ++i)
            if (kRates[i] == (a->rates[r] & 0x7Fu)) c.supp_rates |= 1u << (i - first);
    const bool ok = rtw_sta_assoc(&w->dev, a->aid, a->beaconInterval, a->dtimPeriod);
    SyncClock(w);
    return ok;
}

static bool OpTxMgmt(void* p, const u8* f, u32 len) { return rtw_sta_tx(&Self(p)->dev, f, len, 0u); }

static bool OpTxData(void* p, const u8* f, u32 len, u32 flags) {
    RtwWifi* w = Self(p);
    if (rtw_io_dead(&w->dev) || len > WIFI_MAX_MPDU) return false;
    if (w->txCount == RTW_TX_QUEUE) {
        ++w->stats.txFull;
        return false;
    }
    // Todo por la cola: una trama que se adelantara gastaria su PN antes que las
    // que ya esperan, y el punto de acceso las tiraria por repetidas.
    RtwTxFrame& q = w->tx[(w->txHead + w->txCount) % RTW_TX_QUEUE];
    q.len = static_cast<u16>(len);
    q.flags = static_cast<u8>(((flags & WIFI_TX_EAPOL) ? RTW_STA_TX_EAPOL : 0u) |
                              ((flags & WIFI_TX_ENCRYPT) ? RTW_STA_TX_ENCRYPT : 0u));
    memcpy(q.data, f, len);
    ++w->txCount;
    PumpTx(w);
    return true;
}

static const WifiHalOps kOps = {
    OpSetKey, OpClearKeys, OpSetChannel, OpSetBssid, OpSetAssoc, OpTxMgmt, OpTxData,
    NULL, NULL, NULL, NULL, NULL, NULL
};

// --- Anfitrion de wifi_core --------------------------------------------------------

static bool HostRandom(void* p, u8* out, u32 len) { return Self(p)->netRandom(Self(p)->netCtx, out, len); }

static void HostRx(void* p, const u8* eth, u32 len) {
    RtwWifi* w = Self(p);
    WifiLink_NoteFrame(&w->link, false, eth, len);
    w->netRx(w->netCtx, eth, len);
}

static void HostState(void* p, u8 state, u8 reason) {
    RtwWifi* w = Self(p);
    if (!rtw_io_dead(&w->dev)) rtw_sta_scan(&w->dev, state == WIFI_ST_SCANNING);
    if (w->netState) w->netState(w->netCtx, state, reason);
}

static void HostLog(void* p, const char* line) { Log(Self(p), false, line); }

// --- Vida del driver -----------------------------------------------------------------

const char* RtwWifi_Open(RtwWifi* w, const RtwWifiIo* io, const RtwChipFiles* files, const u8* fw, u32 fwSize,
                         u8* tables, u32 tablesSize, const WifiRegDomain* reg, u8 bulkOuts) {
    memset(w, 0, sizeof(*w));
    w->io = *io;
    w->files = files;
    rtw_dev* d = &w->dev;
    d->chip = ChipInfo(files->chip);
    d->fw.data = fw;
    d->fw.size = fwSize;
    const char* bad = rtw_tables_load(files->chip, tables, tablesSize);
    if (bad) return bad;
    if (fwSize < 64u) return "firmware demasiado corto";
    rtw_core_init(d);
    if (!rtw_usb_init(d, &kIo, w, bulkOuts)) return "salidas USB no validas";
    rtw_regd_set_country(d, reg->cc);
    if (rtw_chip_info_setup(d) != 0) return "no se pudo leer el chip";
    memcpy(w->mac, d->efuse.addr, 6u);
    if (!is_valid_ether_addr(w->mac)) {
        Log(w, false, "El adaptador no trae MAC propia: se usa una local.");
        w->io.fallbackMac(w->io.user, w->mac);
    }
    rtw_usb_phy_cfg(d);
    if (rtw_core_start(d) != 0) return "el chip no arranco";
    w->started = true;
    rtw_sta_open(d, w->mac);
    d->fw.data = NULL;              // ya esta en el chip; quien lo leyo puede soltarlo
    if (rtw_io_dead(d)) return "el adaptador dejo de contestar";
    char line[160];
    _snprintf(line, sizeof(line) - 1u, "%s corte %c, %u flujo(s)%s, firmware %u.%u.%u, RFE %u%s.", files->name,
              'A' + d->hal.cut_version, static_cast<unsigned>(d->efuse.hw_cap.nss),
              (d->efuse.hw_cap.bw & BIT(RTW_CHANNEL_WIDTH_80)) ? ", 80 MHz" : "",
              static_cast<unsigned>(d->fw.version), static_cast<unsigned>(d->fw.sub_version),
              static_cast<unsigned>(d->fw.sub_index), static_cast<unsigned>(d->efuse.rfe_option),
              d->efuse.btcoex ? ", comparte radio con Bluetooth" : "");
    line[sizeof(line) - 1u] = '\0';
    Log(w, false, line);
    return NULL;
}

void RtwWifi_Close(RtwWifi* w) {
    if (w->running) RtwWifi_StopNet(w);
    if (w->started && !rtw_io_dead(&w->dev)) rtw_core_stop(&w->dev);
    w->started = false;
    if (w->files) rtw_tables_unload(w->files->chip);
    w->files = NULL;
}

bool RtwWifi_Failed(const RtwWifi* w) { return w->dev.hci.dead; }

bool RtwWifi_StartNet(RtwWifi* w, const WifiCoreHost* host, const WifiLinkHost* link, const WifiRegDomain* reg,
                      u32 nowMs) {
    if (!w->started || w->running) return false;
    rtw_dev* d = &w->dev;
    WifiDriver v;
    memset(&v, 0, sizeof(v));
    v.ops = &kOps;
    v.ctx = w;
    v.rxBa = w->rxBa;
    v.info.name = w->files->name;
    v.info.style = WIFI_HAL_SOFTMAC;
    v.info.caps = WIFI_CAP_2G | WIFI_CAP_5G | WIFI_CAP_HW_CCMP | WIFI_CAP_MFP;
    memcpy(v.info.mac, w->mac, 6u);
    for (int b = 0; b < WIFI_BAND_COUNT; ++b) {
        WifiBandCaps& c = v.info.band[b];
        const bool five = b == WIFI_BAND_5G;
        c.ht = d->chip->ht_supported;
        rtw_sta_ht_cap(d, five, c.htCap);
        c.vht = five && rtw_sta_vht_cap(d, c.vhtCap);
        c.maxWidthMhz = static_cast<u8>(!five || !(d->efuse.hw_cap.bw & BIT(RTW_CHANNEL_WIDTH_40)) ? 20u :
                                        c.vht && (d->efuse.hw_cap.bw & BIT(RTW_CHANNEL_WIDTH_80)) ? 80u : 40u);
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

void RtwWifi_StopNet(RtwWifi* w) {
    if (!w->running) return;
    WifiLink_Stop(&w->link);
    WifiCore_Shutdown(&w->core);
    w->running = false;
    w->txCount = 0;
}

void RtwWifi_Tick(RtwWifi* w, u32 nowMs) {
    if (!w->running || rtw_io_dead(&w->dev)) return;
    rtw_run_works(&w->dev);
    for (; w->dev.eapol_tx.acked != 0u; --w->dev.eapol_tx.acked) WifiCore_OnEapolSent(&w->core, true);
    for (; w->dev.eapol_tx.lost != 0u; --w->dev.eapol_tx.lost) WifiCore_OnEapolSent(&w->core, false);
    WifiCore_Tick(&w->core, nowMs);
    WifiLink_Tick(&w->link, nowMs);
    PumpTx(w);
}

static void OnFrame(void* p, struct rtw_rx_pkt_stat* st, u8* frame) {
    RtwWifi* w = Self(p);
    if (!rtw_sta_rx(&w->dev, st, frame)) {
        ++w->stats.rxBad;
        // Peticion de Block Ack (BAR): mueve la ventana de recepcion.
        if (frame[0] == 0x84u && !st->crc_err && !st->icv_err && st->pkt_len >= 20u + 4u) {
            WifiRxInfo bar;
            memset(&bar, 0, sizeof(bar));
            WifiCore_OnRxFrame(&w->core, frame, st->pkt_len - 4u, &bar, rtw_now_ms());
        }
        return;
    }
    ++w->stats.rxFrames;
    u32 len = st->pkt_len - 4u;             // FCS
    WifiRxInfo rx;
    memset(&rx, 0, sizeof(rx));
    if ((frame[1] & 0x40u) != 0u && st->decrypted) {
        if (len < 24u + 8u + 8u) return;
        len -= 8u;                          // el chip comprueba el MIC, pero lo entrega
        rx.flags = WIFI_RX_DECRYPTED;
    }
    if (st->phy_status) w->rssi = static_cast<s8>(st->signal_power < -127 ? -127 : st->signal_power > 0 ? 0 :
                                                  st->signal_power);
    rx.band = static_cast<u8>(w->dev.hal.current_band_type == RTW_BAND_5G ? WIFI_BAND_5G : WIFI_BAND_2G);
    rx.channel = w->dev.hal.primary_channel;
    rx.rssi = w->rssi;
    WifiCore_OnRxFrame(&w->core, frame, len, &rx, rtw_now_ms());
}

void RtwWifi_OnRx(RtwWifi* w, u8* data, u32 len) {
    if (w->running && !rtw_io_dead(&w->dev)) rtw_usb_rx_buffer(&w->dev, data, len, false, OnFrame, w);
}

void RtwWifi_PeekRx(RtwWifi* w, u8* data, u32 len) { rtw_usb_rx_buffer(&w->dev, data, len, true, NULL, NULL); }

bool RtwWifi_SendEthernet(RtwWifi* w, const u8* eth, u32 len, u32 nowMs) {
    if (!w->running) return false;
    WifiLink_NoteFrame(&w->link, true, eth, len);
    return WifiCore_SendEthernet(&w->core, eth, len, nowMs);
}
