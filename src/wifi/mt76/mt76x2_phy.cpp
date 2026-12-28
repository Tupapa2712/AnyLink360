// SPDX-License-Identifier: BSD-3-Clause-Clear
/*
 * Copyright (C) 2016 Felix Fietkau <nbd@nbd.name>
 * Copyright (C) 2018 Lorenzo Bianconi <lorenzo.bianconi83@gmail.com>
 */
/* Modificado para AnyLink 360: ver mt76x2.h. Sale de mt76x2/usb_phy.c,
 * mt76x2/phy.c, mt76x2/eeprom.c, mt76x02_phy.c, mt76x02_eeprom.c y mt76x02_mac.c.
 */

#include "mt76x2.h"

enum {
	MT_EE_NIC_CONF_0 = 0x034,
	MT_EE_NIC_CONF_1 = 0x036,
	MT_EE_LNA_GAIN = 0x044,
	MT_EE_RSSI_OFFSET_2G_0 = 0x046,
	MT_EE_RSSI_OFFSET_2G_1 = 0x048,
	MT_EE_RSSI_OFFSET_5G_0 = 0x04a,
	MT_EE_RSSI_OFFSET_5G_1 = 0x04c,
	MT_EE_TX_POWER_DELTA_BW40 = 0x050,
	MT_EE_TX_POWER_DELTA_BW80 = 0x052,
	MT_EE_TX_POWER_EXT_PA_5G = 0x054,
	MT_EE_TX_POWER_0_START_2G = 0x056,
	MT_EE_TX_POWER_1_START_2G = 0x05c,
	MT_EE_TX_POWER_0_START_5G = 0x062,
	MT_EE_TX_POWER_1_START_5G = 0x080,
	MT_EE_TX_POWER_CCK = 0x0a0,
	MT_EE_TX_POWER_OFDM_2G_6M = 0x0a2,
	MT_EE_TX_POWER_OFDM_5G_6M = 0x0b2,
	MT_EE_TX_POWER_HT_MCS0 = 0x0a6,
	MT_EE_TX_POWER_VHT_MCS8 = 0x0be,
	MT_EE_RF_2G_TSSI_OFF_TXPOWER = 0x0f6,
	MT_EE_RF_2G_RX_HIGH_GAIN = 0x0f8,
	MT_EE_RF_5G_GRP0_1_RX_HIGH_GAIN = 0x0fa,
	MT_EE_BT_RCAL_RESULT = 0x138
};

static const u32 MT_BBP_CORE = 0x2000, MT_BBP_AGC = 0x2300, MT_BBP_TXO = 0x2600, MT_BBP_TXBE = 0x2700,
		 MT_BBP_RXO = 0x2900;
static const u32 MT_TX_ALC_CFG_0 = 0x13b0, MT_TX_ALC_CFG_1 = 0x13b4, MT_TX_ALC_CFG_2 = 0x13a8,
		 MT_TX_ALC_CFG_3 = 0x13ac, MT_TX_ALC_CFG_4 = 0x13c0;
static const u32 MT_BBP_AGC_GAIN = MT_MASK(14, 8);

static u32 bbp(u32 base, u32 n) { return base + n * 4; }

/* --- EEPROM ------------------------------------------------------------------ */

u16 mt76x2_ee(const mt76x2_dev* dev, u32 field) { return WbLe16(dev->eeprom + field); }

static bool field_valid(u8 v) { return v != 0 && v != 0xff; }

/* El bit de signo a uno es positivo, como en el original. */
static int sign_extend(u32 val, u32 size)
{
	const bool sign = (val & MT_BIT(size - 1)) != 0;
	const int v = static_cast<int>(val & (MT_BIT(size - 1) - 1));

	return sign ? v : -v;
}

static int sign_extend_optional(u32 val, u32 size)
{
	return (val & MT_BIT(size)) != 0 ? sign_extend(val, size) : 0;
}

static s8 rate_power_val(u32 v)
{
	const u8 val = static_cast<u8>(v);

	return field_valid(val) ? static_cast<s8>(sign_extend_optional(val, 7)) : static_cast<s8>(0);
}

static bool is_5ghz(const mt76x2_dev* dev) { return dev->chan.band == WIFI_BAND_5G; }

static bool ext_pa_enabled(const mt76x2_dev* dev)
{
	return (mt76x2_ee(dev, MT_EE_NIC_CONF_0) & (is_5ghz(dev) ? MT_BIT(9) : MT_BIT(8))) == 0;
}

static bool has_ext_lna(const mt76x2_dev* dev)
{
	return (mt76x2_ee(dev, MT_EE_NIC_CONF_1) & (is_5ghz(dev) ? MT_BIT(3) : MT_BIT(2))) != 0;
}

static bool tssi_enabled(const mt76x2_dev* dev)
{
	const u16 conf1 = mt76x2_ee(dev, MT_EE_NIC_CONF_1);
	const bool temp_alc = (mt76x2_ee(dev, MT_EE_TX_POWER_EXT_PA_5G) & MT_BIT(15)) != 0 && (conf1 & MT_BIT(1)) != 0;

	return !temp_alc && (conf1 & MT_BIT(13)) != 0;
}

/* Grupo de calibracion: 0 Japon, 1 UNII-1, 2 UNII-2, 3 y 4 UNII-2e, 5 UNII-3 */
static u32 channel_group(u32 ch)
{
	if (ch >= 184 && ch <= 196)
		return 0;
	return ch <= 48 ? 1 : ch <= 64 ? 2 : ch <= 114 ? 3 : ch <= 144 ? 4 : 5;
}

static void read_rx_gain(mt76x2_dev* dev)
{
	const u32 ch = dev->chan.primary;
	u32 val;
	u8 lna = 0, lna_5g[3];

	if (!is_5ghz(dev)) {
		val = mt76x2_ee(dev, MT_EE_RF_2G_RX_HIGH_GAIN) >> 8;
	} else {
		const u32 g = channel_group(ch);
		val = mt76x2_ee(dev, MT_EE_RF_5G_GRP0_1_RX_HIGH_GAIN + (g / 2) * 2) >> ((g & 1) * 8);
	}
	val &= 0xff;
	dev->high_gain[0] = dev->high_gain[1] = 0;
	if (field_valid(static_cast<u8>(val))) {
		dev->high_gain[0] = static_cast<s8>(sign_extend(val, 4));
		dev->high_gain[1] = static_cast<s8>(sign_extend(val >> 4, 4));
	}

	const u8 lna_2g = static_cast<u8>(mt76x2_ee(dev, MT_EE_LNA_GAIN));
	lna_5g[0] = static_cast<u8>(mt76x2_ee(dev, MT_EE_LNA_GAIN) >> 8);
	lna_5g[1] = static_cast<u8>(mt76x2_ee(dev, MT_EE_RSSI_OFFSET_2G_1) >> 8);
	lna_5g[2] = static_cast<u8>(mt76x2_ee(dev, MT_EE_RSSI_OFFSET_5G_1) >> 8);
	if (!field_valid(lna_5g[1]))
		lna_5g[1] = lna_5g[0];
	if (!field_valid(lna_5g[2]))
		lna_5g[2] = lna_5g[0];
	val = mt76x2_ee(dev, is_5ghz(dev) ? MT_EE_RSSI_OFFSET_5G_0 : MT_EE_RSSI_OFFSET_2G_0);
	for (u32 i = 0; i < 2; i++) {
		const u8 v = static_cast<u8>(val >> (i * 8));
		dev->rssi_offset[i] = field_valid(v) ? static_cast<s8>(sign_extend_optional(v, 7)) : static_cast<s8>(0);
	}
	dev->mcu_gain = lna_2g | (static_cast<u32>(lna_5g[0]) << 8) | (static_cast<u32>(lna_5g[1]) << 16) |
			(static_cast<u32>(lna_5g[2]) << 24);
	if (!has_ext_lna(dev)) {
		lna = !is_5ghz(dev) ? lna_2g : ch <= 64 ? lna_5g[0] : ch <= 128 ? lna_5g[1] : lna_5g[2];
		if (lna == 0xff)
			lna = 0;
	}
	dev->lna_gain = static_cast<s8>(sign_extend(lna, 8));
}

/* Pares de tasas: cada byte de la EEPROM vale para dos */
static void rate_pairs(const mt76x2_dev* dev, s8* out, u32 field, u32 bytes)
{
	for (u32 i = 0; i < bytes; i++)
		out[i * 2] = out[i * 2 + 1] = rate_power_val(dev->eeprom[field + i]);
}

static void get_rate_power(const mt76x2_dev* dev, mt76x2_rate_power* t)
{
	memset(t, 0, sizeof(*t));
	rate_pairs(dev, t->v + MT_RP_CCK, MT_EE_TX_POWER_CCK, 2);
	rate_pairs(dev, t->v + MT_RP_OFDM, is_5ghz(dev) ? MT_EE_TX_POWER_OFDM_5G_6M : MT_EE_TX_POWER_OFDM_2G_6M, 4);
	rate_pairs(dev, t->v + MT_RP_HT, MT_EE_TX_POWER_HT_MCS0, 8);
	/* En 2,4 GHz el original desplaza dos veces y queda 0. */
	t->v[MT_RP_VHT] = t->v[MT_RP_VHT + 1] =
		is_5ghz(dev) ? rate_power_val(mt76x2_ee(dev, MT_EE_TX_POWER_VHT_MCS8) >> 8) : static_cast<s8>(0);
}

static void get_power_info(const mt76x2_dev* dev, mt76x2_power_info* t)
{
	const u32 ch = dev->chan.primary;
	u32 offset[2], delta_idx, bw40 = mt76x2_ee(dev, MT_EE_TX_POWER_DELTA_BW40);

	memset(t, 0, sizeof(*t));
	if (is_5ghz(dev)) {
		const u32 g = channel_group(ch) * 5;
		bw40 >>= 8;
		offset[0] = MT_EE_TX_POWER_0_START_5G + g;
		offset[1] = MT_EE_TX_POWER_1_START_5G + g;
		delta_idx = ch >= 192 ? 4 : ch >= 184 ? 3 : ch < 44 ? 3 : ch < 52 ? 4 : ch < 58 ? 3 : ch < 98 ? 4
			  : ch < 106 ? 3 : ch < 116 ? 4 : ch < 130 ? 3 : ch < 149 ? 4 : ch < 157 ? 3 : 4;
		t->target_power = static_cast<u8>(mt76x2_ee(dev, MT_EE_RF_2G_RX_HIGH_GAIN));
	} else {
		offset[0] = MT_EE_TX_POWER_0_START_2G;
		offset[1] = MT_EE_TX_POWER_1_START_2G;
		delta_idx = ch < 6 ? 3 : ch < 11 ? 4 : 5;
		t->target_power = static_cast<u8>(mt76x2_ee(dev, MT_EE_RF_2G_TSSI_OFF_TXPOWER) >> 8);
	}
	for (u32 i = 0; i < 2; i++) {
		const u8* d = dev->eeprom + offset[i];
		t->chain[i].tssi_slope = static_cast<s8>(d[0]);
		t->chain[i].tssi_offset = static_cast<s8>(d[1]);
		t->chain[i].target_power = static_cast<s8>(d[2]);
		t->chain[i].delta = static_cast<s8>(sign_extend_optional(d[delta_idx], 7));
	}
	if (tssi_enabled(dev) || !field_valid(t->target_power))
		t->target_power = static_cast<u8>(t->chain[0].target_power);
	t->delta_bw40 = rate_power_val(bw40);
	t->delta_bw80 = rate_power_val(mt76x2_ee(dev, MT_EE_TX_POWER_DELTA_BW80));
}

/* --- Potencia ------------------------------------------------------------------ */

static u32 power_mask(s8 a, s8 b, s8 c, s8 d)
{
	return (a & 0x3ful) | ((b & 0x3ful) << 8) | ((c & 0x3ful) << 16) | ((d & 0x3ful) << 24);
}

static void set_txpower(mt76x2_dev* dev)
{
	/* limite del pais, por cadena (dos: -3 dB), en pasos de 0,5 dB */
	const int limit = dev->chan.maxDbm * 2 - 6;
	mt76x2_power_info txp;
	mt76x2_rate_power t;
	int delta = 0, base = 0, txp_0, txp_1;
	u32 i;

	get_power_info(dev, &txp);
	if (dev->chan.widthMhz == 40)
		delta = txp.delta_bw40;
	else if (dev->chan.widthMhz == 80)
		delta = txp.delta_bw80;
	get_rate_power(dev, &t);
	for (i = 0; i < sizeof(t.v); i++) {
		int v = static_cast<s8>(t.v[i] + txp.target_power + delta);
		if (v > limit)
			v = limit;
		t.v[i] = static_cast<s8>(v);
		if (v != 0 && (base == 0 || v < base))
			base = v;
	}
	delta = base - txp.target_power;
	txp_0 = txp.chain[0].target_power + txp.chain[0].delta + delta;
	txp_1 = txp.chain[1].target_power + txp.chain[1].delta + delta;
	const int gain = txp_0 < txp_1 ? txp_0 : txp_1;
	if (gain < 0) {
		base -= gain;
		txp_0 -= gain;
		txp_1 -= gain;
	} else if (gain > 0x2f) {
		base -= gain - 0x2f;
		txp_0 = 0x2f;
		txp_1 = 0x2f;
	}
	for (i = 0; i < sizeof(t.v); i++)
		t.v[i] = static_cast<s8>(t.v[i] - base);

	const s8* cck = t.v + MT_RP_CCK;
	const s8* ofdm = t.v + MT_RP_OFDM;
	const s8* ht = t.v + MT_RP_HT;
	const s8* vht = t.v + MT_RP_VHT;
	mt76x2_field(dev, MT_TX_ALC_CFG_0, MT_MASK(5, 0), static_cast<u32>(txp_0));
	mt76x2_field(dev, MT_TX_ALC_CFG_0, MT_MASK(13, 8), static_cast<u32>(txp_1));
	mt76x2_wr(dev, 0x1314, power_mask(cck[0], cck[2], ofdm[0], ofdm[2]));
	mt76x2_wr(dev, 0x1318, power_mask(ofdm[4], ofdm[6], ht[0], ht[2]));
	mt76x2_wr(dev, 0x131c, power_mask(ht[4], ht[6], ht[8], ht[10]));
	mt76x2_wr(dev, 0x1320, power_mask(ht[12], ht[14], ht[0], ht[2]));
	mt76x2_wr(dev, 0x1324, power_mask(ht[4], ht[6], 0, 0));
	mt76x2_wr(dev, 0x13d4, power_mask(ofdm[7], vht[0], ht[7], vht[1]));
	mt76x2_wr(dev, 0x13d8, power_mask(ht[14], 0, vht[0], vht[1]));
	mt76x2_wr(dev, 0x13dc, power_mask(ht[7], 0, vht[0], vht[1]));
}

static void set_txpower_regs(mt76x2_dev* dev)
{
	const bool ext_pa = ext_pa_enabled(dev);
	u32 pa0, pa1, corr0, corr1, alc4;

	if (!is_5ghz(dev)) {
		pa0 = 0x010055ff;
		pa1 = 0x00550055;
		mt76x2_wr(dev, MT_TX_ALC_CFG_2, 0x35160a00);
		mt76x2_wr(dev, MT_TX_ALC_CFG_3, 0x35160a06);
		mt76x2_wr(dev, 0x1228, ext_pa ? 0x0000ec00 : 0xf4000200);
		mt76x2_wr(dev, 0x122c, ext_pa ? 0x0000ec00 : 0xfa000200);
		corr0 = corr1 = ext_pa ? 0x3c3c023c : 0x0f3c3c3c;
		alc4 = ext_pa ? 0x00001818 : 0x00000606;
	} else {
		pa0 = 0x0000ffff;
		pa1 = 0x00ff00ff;
		mt76x2_wr(dev, MT_TX_ALC_CFG_2, ext_pa ? 0x2f0f0400 : 0x1b0f0400);
		mt76x2_wr(dev, MT_TX_ALC_CFG_3, ext_pa ? 0x2f0f0476 : 0x1b0f0476);
		mt76x2_wr(dev, 0x1228, ext_pa ? 0x04000000 : 0);
		mt76x2_wr(dev, 0x122c, ext_pa ? 0x04000000 : 0);
		corr0 = ext_pa ? 0x363c023c : 0x383c023c;
		corr1 = ext_pa ? 0x363c023c : 0x24282e28;
		alc4 = ext_pa ? 0x00001818 : 0;
	}
	mt76x2_wr(dev, 0x1214, pa0);
	mt76x2_wr(dev, 0x1218, pa1);
	mt76x2_wr(dev, 0x121c, pa0);
	mt76x2_wr(dev, 0x1220, pa1);
	mt76x2_wr(dev, 0x13a0, corr0);
	mt76x2_wr(dev, 0x13a4, corr1);
	mt76x2_wr(dev, MT_TX_ALC_CFG_4, alc4);
}

/* --- Ganancia de recepcion ------------------------------------------------------ */

static void apply_gain_adj(mt76x2_dev* dev)
{
	for (u32 i = 0; i < 2; i++) {
		const s8 adj = dev->high_gain[i];
		const u32 lna = bbp(MT_BBP_AGC, 4 + i), agc = bbp(MT_BBP_AGC, 8 + i);

		mt76x2_field(dev, lna, MT_MASK(21, 16),
			     static_cast<u32>(static_cast<int>(MT_GET(MT_MASK(21, 16), mt76x2_rr(dev, lna))) - adj / 2));
		mt76x2_field(dev, agc, MT_BBP_AGC_GAIN,
			     static_cast<u32>(static_cast<int>(MT_GET(MT_BBP_AGC_GAIN, mt76x2_rr(dev, agc))) + adj));
	}
}

static void set_gain_val(mt76x2_dev* dev)
{
	u32 val = 0x1836ul << 16;

	if (!has_ext_lna(dev) && dev->chan.widthMhz >= 40)
		val = 0x1e42ul << 16;
	if (has_ext_lna(dev) && !is_5ghz(dev) && dev->chan.widthMhz < 40)
		val = 0x0f36ul << 16;
	val |= 0xf8;
	for (u32 i = 0; i < 2; i++)
		mt76x2_wr(dev, bbp(MT_BBP_AGC, 8 + i),
			  val | MT_PREP(MT_BBP_AGC_GAIN, static_cast<u8>(dev->agc_gain_cur[i] - dev->agc_gain_adjust)));
}

static bool adjust_vga_gain(mt76x2_dev* dev)
{
	const u8 limit = dev->low_gain > 0 ? 16 : 4;
	const u32 false_cca = mt76x2_rr(dev, 0x1704) & 0xffff;	/* RX_STAT_1 */

	if (false_cca > 800 && dev->agc_gain_adjust < limit) {
		dev->agc_gain_adjust += 2;
		return true;
	}
	if ((false_cca < 10 && dev->agc_gain_adjust > 0) || (dev->agc_gain_adjust >= limit && false_cca < 500)) {
		dev->agc_gain_adjust -= 2;
		return true;
	}
	return false;
}

static void update_channel_gain(mt76x2_dev* dev)
{
	const bool bw80 = dev->chan.widthMhz == 80;
	const int thresh = bw80 ? -62 : dev->chan.widthMhz == 40 ? -65 : -68;
	const int rssi = dev->avg_rssi != 0 ? dev->avg_rssi / 16 : -75;
	const s8 low_gain = static_cast<s8>((rssi > thresh) + (rssi > thresh - 14));
	const bool change = dev->low_gain < 0 || ((dev->low_gain & 2) ^ (low_gain & 2)) != 0;
	u32 agc_35, agc_37 = 0x2121262c;
	u8 gain_delta;

	if (!dev->gain_init_done)
		return;
	dev->low_gain = low_gain;
	if (!change) {
		if (adjust_vga_gain(dev))
			set_gain_val(dev);
		return;
	}
	if (bw80) {
		mt76x2_wr(dev, bbp(MT_BBP_RXO, 14), 0x00560211);
		mt76x2_rmw(dev, bbp(MT_BBP_AGC, 26), 0xf, low_gain == 2 ? 3 : 5);
	} else {
		mt76x2_wr(dev, bbp(MT_BBP_RXO, 14), 0x00560423);
	}
	if (!is_5ghz(dev))
		agc_35 = 0x11111516;
	else if (low_gain == 2)
		agc_35 = agc_37 = 0x08080808;
	else
		agc_35 = bw80 ? 0x10101014 : 0x11111116;

	const u8 low_gain_delta = has_ext_lna(dev) ? 10 : 14;
	if (low_gain == 2) {
		mt76x2_wr(dev, bbp(MT_BBP_RXO, 18), 0xf000a990);
		mt76x2_wr(dev, bbp(MT_BBP_AGC, 35), 0x08080808);
		mt76x2_wr(dev, bbp(MT_BBP_AGC, 37), 0x08080808);
		gain_delta = low_gain_delta;
		dev->agc_gain_adjust = 0;
	} else {
		mt76x2_wr(dev, bbp(MT_BBP_RXO, 18), 0xf000a991);
		gain_delta = 0;
		dev->agc_gain_adjust = low_gain_delta;
	}
	mt76x2_wr(dev, bbp(MT_BBP_AGC, 35), agc_35);
	mt76x2_wr(dev, bbp(MT_BBP_AGC, 37), agc_37);
	dev->agc_gain_cur[0] = static_cast<u8>(dev->agc_gain_init[0] - gain_delta);
	dev->agc_gain_cur[1] = static_cast<u8>(dev->agc_gain_init[1] - gain_delta);
	set_gain_val(dev);
	mt76x2_rr(dev, 0x1704);			/* borra la cuenta */
}

/* --- Canal ------------------------------------------------------------------------ */

/* mt76x02_edcca_init sin vigilancia de energia */
static void edcca_init(mt76x2_dev* dev)
{
	mt76x2_set(dev, 0x1350, MT_BIT(12));		/* TX_LINK_CFG: CFACK */
	mt76x2_clear(dev, 0x1340, MT_BIT(20));
	mt76x2_wr(dev, bbp(MT_BBP_AGC, 2), 0x00007070);
	mt76x2_set(dev, 0x1608, MT_BIT(1));
	mt76x2_set(dev, 0x1004, MT_BIT(2));
	mt76x2_set(dev, 0x1404, MT_BIT(0));
	mt76x2_set(dev, 0x1328, 0x50f0f);	/* TXANT, RXANT, RFTR, TRSW */
	mt76x2_rr(dev, 0x1140);				/* ED_CCA_TIMER */
}

static void channel_calibrate(mt76x2_dev* dev)
{
	const u32 a = is_5ghz(dev) ? 1 : 0;

	if (dev->channel_cal_done)
		return;
	if (a != 0)
		mt76x2_mcu_calibrate(dev, MCU_CAL_LC, 0);
	mt76x2_mcu_calibrate(dev, MCU_CAL_TX_LOFT, a);
	mt76x2_mcu_calibrate(dev, MCU_CAL_TXIQ, a);
	mt76x2_mcu_calibrate(dev, MCU_CAL_RXIQC_FI, a);
	mt76x2_mcu_calibrate(dev, MCU_CAL_TEMP_SENSOR, 0);
	mt76x2_mcu_calibrate(dev, MCU_CAL_TX_SHAPING, 0);
	apply_gain_adj(dev);
	edcca_init(dev);
	dev->channel_cal_done = true;
}

int mt76x2_phy_set_channel(mt76x2_dev* dev, bool scan)
{
	const WifiChanDef& c = dev->chan;
	const bool ext_pa = ext_pa_enabled(dev);
	const u8 channel = c.widthMhz > 20 ? c.center : c.primary;
	u8 bw = 0, bw_index = 0;
	u32 group = 0;

	dev->channel_cal_done = false;
	dev->gain_init_done = false;
	if (c.widthMhz == 40) {
		bw = 1;
		group = c.center > c.primary ? 0 : 1;
		bw_index = group == 0 ? 1 : 3;
	} else if (c.widthMhz == 80) {
		bw = 2;
		group = static_cast<u32>((c.primary - c.center) * 5 + 30) / 20;
		if (group > 3)
			group = 0;
		bw_index = static_cast<u8>(group);
	}

	read_rx_gain(dev);
	set_txpower_regs(dev);
	/* mt76x2_configure_tx_delay */
	mt76x2_wr(dev, 0x1330, ext_pa ? (bw ? 0x000b0c01 : 0x00101101) : (bw ? 0x000b0b01 : 0x00101001));
	mt76x2_wr(dev, 0x1334, ext_pa ? 0x00011414 : 0x00021414);
	mt76x2_field(dev, 0x1100, MT_MASK(15, 8), 15);
	set_txpower(dev);

	/* mt76x02_phy_set_band y _set_bw */
	mt76x2_rmw(dev, 0x132c, 7, (is_5ghz(dev) ? MT_BIT(1) : MT_BIT(2)) | (group & 1));
	mt76x2_field(dev, bbp(MT_BBP_CORE, 1), MT_MASK(4, 3), bw == 2 ? 3 : bw == 1 ? 2 : 0);
	mt76x2_field(dev, bbp(MT_BBP_AGC, 0), MT_MASK(14, 12), bw == 2 ? 7 : bw == 1 ? 3 : 1);
	mt76x2_field(dev, bbp(MT_BBP_AGC, 0), MT_MASK(9, 8), group);
	mt76x2_field(dev, bbp(MT_BBP_TXBE, 0), MT_MASK(1, 0), group);

	/* EXT_CCA_CFG: CCA0..CCA3 y su mascara, segun el canal primario */
	static const u16 ext_cca[4] = { 0x1e4, 0x2e1, 0x41e, 0x81b };
	mt76x2_rmw(dev, 0x141c, 0xfff, ext_cca[group]);

	int ret = mt76x2_mcu_set_channel(dev, channel, bw, bw_index, scan);
	if (ret != 0)
		return ret;
	mt76x2_mcu_init_gain(dev, channel);
	if (mt76x2_rev(dev) >= MT76X2_REV_E3)
		mt76x2_set(dev, bbp(MT_BBP_RXO, 13), MT_BIT(10));	/* LDPC */
	if (!dev->init_cal_done && static_cast<u8>(mt76x2_ee(dev, MT_EE_BT_RCAL_RESULT)) != 0xff)
		mt76x2_mcu_calibrate(dev, MCU_CAL_R, 0);
	mt76x2_mcu_calibrate(dev, MCU_CAL_RXDCOC, channel);
	if (!dev->init_cal_done)
		mt76x2_mcu_calibrate(dev, MCU_CAL_RC, 0);
	dev->init_cal_done = true;

	mt76x2_wr(dev, bbp(MT_BBP_AGC, 61), 0xff64a4e2);
	mt76x2_wr(dev, bbp(MT_BBP_AGC, 7), 0x08081010);
	mt76x2_wr(dev, bbp(MT_BBP_AGC, 11), 0x00000404);
	mt76x2_wr(dev, bbp(MT_BBP_AGC, 2), 0x00007070);
	mt76x2_wr(dev, 0x1340, 0x04101b3f);
	mt76x2_set(dev, bbp(MT_BBP_TXO, 4), MT_BIT(25));
	mt76x2_set(dev, bbp(MT_BBP_RXO, 13), MT_BIT(8));
	if (scan)
		return mt76_dead(&dev->bus) ? MT_EIO : 0;

	channel_calibrate(dev);
	/* mt76x02_init_agc_gain */
	for (u32 i = 0; i < 2; i++)
		dev->agc_gain_cur[i] = dev->agc_gain_init[i] =
			static_cast<u8>(MT_GET(MT_BBP_AGC_GAIN, mt76x2_rr(dev, bbp(MT_BBP_AGC, 8 + i))));
	dev->low_gain = -1;
	dev->gain_init_done = true;
	dev->tssi_cal_done = false;
	dev->tssi_comp_pending = false;
	dev->dpd_cal_done = false;
	if (tssi_enabled(dev)) {
		mt76x2_field(dev, MT_TX_ALC_CFG_1, MT_MASK(5, 0), 0x38);
		mt76x2_field(dev, MT_TX_ALC_CFG_2, MT_MASK(5, 0), 0x38);
		mt76x2_mcu_calibrate(dev, MCU_CAL_TSSI, (is_5ghz(dev) ? 1ul : 0ul) | (ext_pa ? MT_BIT(8) : 0));
		dev->tssi_cal_done = true;
	}
	return mt76_dead(&dev->bus) ? MT_EIO : 0;
}

static void tssi_compensate(mt76x2_dev* dev)
{
	mt76x2_power_info txp;

	if (!dev->tssi_cal_done)
		return;
	if (!dev->tssi_comp_pending) {
		mt76x2_mcu_tssi_comp(dev, 0, 1, NULL);		/* medir */
		dev->tssi_comp_pending = true;
		return;
	}
	if ((mt76x2_rr(dev, bbp(MT_BBP_CORE, 34)) & MT_BIT(4)) != 0)
		return;
	dev->tssi_comp_pending = false;
	get_power_info(dev, &txp);
	const u8 pa_mode = ext_pa_enabled(dev) ? 1 : 0;
	mt76x2_mcu_tssi_comp(dev, pa_mode, 2, &txp);
	if (pa_mode != 0 || dev->dpd_cal_done)
		return;
	mt76_msleep(&dev->bus, 10);
	mt76x2_mcu_calibrate(dev, MCU_CAL_DPD, dev->chan.primary);
	dev->dpd_cal_done = true;
}

/* mt76x2u_phy_calibrate: una vez por segundo, en el canal de la red */
void mt76x2_phy_work(mt76x2_dev* dev)
{
	if (!dev->gain_init_done)
		return;
	tssi_compensate(dev);
	update_channel_gain(dev);
}
