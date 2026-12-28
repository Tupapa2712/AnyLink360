/* SPDX-License-Identifier: BSD-3-Clause-Clear */
/*
 * Copyright (C) 2016 Felix Fietkau <nbd@nbd.name>
 * Copyright (C) 2018 Lorenzo Bianconi <lorenzo.bianconi83@gmail.com>
 * Copyright (C) 2018 Stanislaw Gruszka <stf_xl@wp.pl>
 */
/* Modificado para AnyLink 360: el camino USB de MT7612U/MT7632U/MT7662U en mt76
 * (mt76x2/ y mt76x02_*, commit ddead0a725de) para una sola interfaz de estacion y
 * sin mac80211. Nada de mt76x0/. La eleccion de velocidad, que en Linux hace
 * mac80211, es propia y sencilla (mt76x2_mac.cpp). Sin agregacion ni DFS maestro.
 */
#pragma once

#include "mt76_io.h"
#include "../wifi_hal.h"

#define MT_VEND_TYPE_EEPROM MT_BIT(31)
#define MT_VEND_TYPE_CFG MT_BIT(30)

enum {
	MT76X2_EEPROM_SIZE = 512,
	MT76X2_WCID_STA = 1,
	MT76X2_WCID_GROUP = 254,	/* MT_VIF_WCID(8) */
	MT76X2_VIF = 8,			/* 8-15: modo estacion */
	MT76X2_TXWI_SIZE = 20,
	MT76X2_TX_HEAD_MAX = 4 + MT76X2_TXWI_SIZE + 30 + 2,
	MT76X2_REV_E3 = 0x22,
	MT76X2_REV_E4 = 0x33,
	MT76X2_MAX_RATES = 16
};

enum mt76x2_cal {
	MCU_CAL_R = 1,
	MCU_CAL_TEMP_SENSOR = 2,
	MCU_CAL_RXDCOC = 3,
	MCU_CAL_RC = 4,
	MCU_CAL_LC = 6,
	MCU_CAL_TX_LOFT = 7,
	MCU_CAL_TXIQ = 8,
	MCU_CAL_TSSI = 9,
	MCU_CAL_TSSI_COMP = 10,
	MCU_CAL_DPD = 11,
	MCU_CAL_RXIQC_FI = 12,
	MCU_CAL_TX_SHAPING = 15
};

struct mt76x2_fw {
	const u8* patch;
	u32 patch_len;
	const u8* ram;
	u32 ram_len;
};

struct mt76x2_rx {
	u8 band, channel;
	s8 rssi;
	bool decrypted;
};

/* s8 cck[4], ofdm[8], ht[16], vht[2] */
struct mt76x2_rate_power { s8 v[30]; };
enum { MT_RP_CCK = 0, MT_RP_OFDM = 4, MT_RP_HT = 12, MT_RP_VHT = 28 };

struct mt76x2_chain_power { s8 tssi_slope, tssi_offset, target_power, delta; };
struct mt76x2_power_info {
	u8 target_power;
	s8 delta_bw40, delta_bw80;
	mt76x2_chain_power chain[2];
};

struct mt76x2_rates {
	u16 val[MT76X2_MAX_RATES];	/* de menor a mayor */
	u8 count, cur;
	u8 frames, good;		/* ventana en curso */
	u8 streak, need;		/* ventanas buenas seguidas, y las que hacen falta */
	bool probing;
};

struct mt76x2_dev {
	mt76_bus bus;
	u32 rev;			/* chip << 16 | revision */
	char fw_ver[32];
	u8 eeprom[MT76X2_EEPROM_SIZE];
	u8 mac[6];
	bool mac_valid;
	bool has_2ghz, has_5ghz, vht;
	bool running;
	u8 seq;
	u32 rxfilter;

	WifiChanDef chan;
	bool chan_set;
	s8 high_gain[2], rssi_offset[2], lna_gain;
	u32 mcu_gain;
	bool init_cal_done, channel_cal_done, tssi_cal_done, tssi_comp_pending, dpd_cal_done, gain_init_done;
	u8 agc_gain_init[2], agc_gain_cur[2], agc_gain_adjust;
	s8 low_gain;

	bool sta, keyed;
	mt76_peer peer;
	int avg_rssi;			/* x16; 0: sin datos */
	mt76x2_rates rates;
	u32 next_cal, next_check, next_status;
	u32 mac_errors;
};

static inline u32 mt76x2_chip(const mt76x2_dev* dev) { return dev->rev >> 16; }
static inline u32 mt76x2_rev(const mt76x2_dev* dev) { return dev->rev & 0xffff; }

const char* mt76x2_check_firmware(const mt76x2_fw* fw);
const char* mt76x2_open(mt76x2_dev* dev, const mt76_io* io, const mt76x2_fw* fw, const u8 fallback_mac[6],
			bool* bad_file);
void mt76x2_close(mt76x2_dev* dev);
void mt76x2_tick(mt76x2_dev* dev);

/* scan: sin calibrar, para escuchar un momento */
bool mt76x2_set_channel(mt76x2_dev* dev, const WifiChanDef* chan, bool scan);
bool mt76x2_join(mt76x2_dev* dev);		/* con dev->peer.addr */
bool mt76x2_assoc(mt76x2_dev* dev);		/* con dev->peer completo */
void mt76x2_leave(mt76x2_dev* dev);
bool mt76x2_set_key(mt76x2_dev* dev, bool pairwise, u8 index, const u8* key);

/* host_iv: la trama trae la cabecera CCMP y el chip solo cifra (PMF) */
bool mt76x2_tx(mt76x2_dev* dev, const u8* frame, u32 len, bool data, bool encrypt, bool low_rate,
	       bool host_iv = false);
/* Cabecera USB, TXWI y cabecera 802.11 con su relleno. Devuelve lo que ocupa;
 * *hdr, lo consumido de la trama y *pad, los ceros del final.
 */
u32 mt76x2_write_tx_head(const mt76x2_dev* dev, u8* head, const u8* frame, u32 len, bool data, bool encrypt,
			 bool low_rate, u32* hdr, u32* pad,
			 const u8* host_iv = 0);
/* Una transferencia: una trama. false: no hay nada que entregar. */
bool mt76x2_rx_packet(mt76x2_dev* dev, u8* data, u32 len, u8** frame, u32* frame_len, mt76x2_rx* rx);

/* --- interno --- */
u32 mt76x2_rr(mt76x2_dev* dev, u32 addr);
void mt76x2_wr(mt76x2_dev* dev, u32 addr, u32 val);
void mt76x2_rmw(mt76x2_dev* dev, u32 addr, u32 mask, u32 val);
void mt76x2_field(mt76x2_dev* dev, u32 addr, u32 mask, u32 val);
void mt76x2_set(mt76x2_dev* dev, u32 addr, u32 bits);
void mt76x2_clear(mt76x2_dev* dev, u32 addr, u32 bits);
void mt76x2_wr_copy(mt76x2_dev* dev, u32 addr, const u8* data, u32 len);
bool mt76x2_poll(mt76x2_dev* dev, u32 addr, u32 mask, u32 val, u32 ms);
int mt76x2_mcu_send(mt76x2_dev* dev, u8 cmd, const u8* data, u32 len, bool wait);
int mt76x2_mcu_calibrate(mt76x2_dev* dev, u32 id, u32 param);
int mt76x2_mcu_load_cr(mt76x2_dev* dev);
int mt76x2_mcu_set_channel(mt76x2_dev* dev, u8 channel, u8 bw, u8 bw_index, bool scan);
int mt76x2_mcu_init_gain(mt76x2_dev* dev, u8 channel);
int mt76x2_mcu_tssi_comp(mt76x2_dev* dev, u8 pa_mode, u8 cal_mode, const mt76x2_power_info* txp);
u16 mt76x2_ee(const mt76x2_dev* dev, u32 field);
void mt76x2_mac_stop(mt76x2_dev* dev);
void mt76x2_mac_resume(mt76x2_dev* dev);
int mt76x2_phy_set_channel(mt76x2_dev* dev, bool scan);
void mt76x2_phy_work(mt76x2_dev* dev);
void mt76x2_wcid_setup(mt76x2_dev* dev, u8 idx, u8 vif, const u8* mac);
bool mt76x2_wcid_key(mt76x2_dev* dev, u8 idx, bool pairwise, u8 key_index, const u8* key);
void mt76x2_shared_key(mt76x2_dev* dev, u8 vif, u8 key_index, const u8* key);
void mt76x2_set_bssid(mt76x2_dev* dev, u8 idx, const u8* addr);
