// SPDX-License-Identifier: BSD-3-Clause-Clear
/*
 * Copyright (C) 2016 Felix Fietkau <nbd@nbd.name>
 * Copyright (C) 2018 Lorenzo Bianconi <lorenzo.bianconi83@gmail.com>
 * Copyright (C) 2018 Stanislaw Gruszka <stf_xl@wp.pl>
 */
/* Modificado para AnyLink 360: ver mt76x2.h. Sale de mt76x02_mac.c, mt76x02_mac.h,
 * mt76x02_util.c, mt76x02_txrx.c, mt76x02_usb_core.c y mt76x2/usb_main.c. La
 * eleccion de velocidad (rate_*) es de AnyLink 360.
 */

#include "mt76x2.h"

static const u32 MT_MAC_SYS_CTRL = 0x1004;
static const u32 MT_CIPHER_AES_CCMP = 4;

/* --- Claves y estaciones ------------------------------------------------------ */

void mt76x2_wcid_setup(mt76x2_dev* dev, u8 idx, u8 vif, const u8* mac)
{
	u8 addr[8];

	mt76x2_wr(dev, 0xa800 + idx * 4ul, ((vif & 7ul) << 4) | ((vif & 8) != 0 ? MT_BIT(11) : 0));
	if (idx >= 128)
		return;
	memset(addr, 0, sizeof(addr));
	if (mac)
		memcpy(addr, mac, 6);
	mt76x2_wr_copy(dev, 0x1800 + idx * 8ul, addr, sizeof(addr));
}

static void wcid_set_drop(mt76x2_dev* dev, u8 idx, bool drop)
{
	const u32 bit = MT_BIT(idx % 32);

	mt76x2_rmw(dev, 0x106c + (idx >> 5) * 4ul, bit, drop ? bit : 0);
}

bool mt76x2_wcid_key(mt76x2_dev* dev, u8 idx, bool pairwise, u8 key_index, const u8* key)
{
	const u32 attr = 0xa800 + idx * 4ul;
	u8 data[32], iv[8];

	memset(data, 0, sizeof(data));
	memset(iv, 0, sizeof(iv));
	if (key)
		memcpy(data, key, 16);
	mt76x2_wr_copy(dev, 0x8000 + idx * 32ul, data, sizeof(data));
	memset(data, 0, sizeof(data));
	mt76x2_field(dev, attr, MT_MASK(3, 1), key ? MT_CIPHER_AES_CCMP : 0);
	if (key) {
		mt76x2_field(dev, attr, MT_BIT(0), pairwise ? 1 : 0);
		iv[3] = static_cast<u8>((key_index << 6) | 0x20);	/* PN a cero: el chip suma antes de usarlo */
	}
	mt76x2_wr_copy(dev, 0xa000 + idx * 8ul, iv, sizeof(iv));
	return !mt76_dead(&dev->bus);
}

void mt76x2_shared_key(mt76x2_dev* dev, u8 vif, u8 key_index, const u8* key)
{
	const u32 bss = vif & 7;
	const u32 mode = ((vif & 8) != 0 ? 0xb3f0 : 0xb000) + ((bss / 2) << 2);
	const u32 shift = 4 * (key_index + 4 * (bss & 1));
	u8 data[32];

	memset(data, 0, sizeof(data));
	if (key)
		memcpy(data, key, 16);
	mt76x2_rmw(dev, mode, 0xful << shift, key ? MT_CIPHER_AES_CCMP << shift : 0);
	mt76x2_wr_copy(dev, ((vif & 8) != 0 ? 0xb400 : 0xac00) + (4 * bss + key_index) * 32, data, sizeof(data));
	memset(data, 0, sizeof(data));
}

void mt76x2_set_bssid(mt76x2_dev* dev, u8 idx, const u8* addr)
{
	const u32 reg = 0x1090 + (idx & 7) * 8ul;

	mt76x2_wr(dev, reg, WbLe32(addr));
	mt76x2_field(dev, reg + 4, 0xffff, WbLe16(addr + 4));
}

bool mt76x2_set_key(mt76x2_dev* dev, bool pairwise, u8 index, const u8* key)
{
	if (index > 3)
		return false;
	if (pairwise) {
		dev->keyed = key != NULL;
		return mt76x2_wcid_key(dev, MT76X2_WCID_STA, true, index, key);
	}
	mt76x2_wcid_key(dev, MT76X2_WCID_GROUP, false, index, key);
	mt76x2_shared_key(dev, MT76X2_VIF, index, key);
	return !mt76_dead(&dev->bus);
}

/* --- Canal y enlace ------------------------------------------------------------ */

bool mt76x2_set_channel(mt76x2_dev* dev, const WifiChanDef* chan, bool scan)
{
	int ret;

	dev->chan = *chan;
	mt76x2_mac_stop(dev);
	ret = mt76x2_phy_set_channel(dev, scan);
	/* mt76x02_mac_cc_reset */
	mt76x2_wr(dev, 0x110c, 0x1f | MT_BIT(6) | (1ul << 8));
	mt76x2_rr(dev, 0x1134);
	mt76x2_rr(dev, 0x1130);
	mt76x2_mac_resume(dev);
	dev->chan_set = !scan && ret == 0;
	dev->next_cal = mt76_now(&dev->bus) + 1000;
	return ret == 0 && !mt76_dead(&dev->bus);
}

bool mt76x2_join(mt76x2_dev* dev)
{
	mt76x2_set_bssid(dev, MT76X2_VIF, dev->peer.addr);
	mt76x2_wcid_setup(dev, MT76X2_WCID_STA, MT76X2_VIF, dev->peer.addr);
	mt76x2_wcid_setup(dev, MT76X2_WCID_GROUP, MT76X2_VIF, NULL);
	wcid_set_drop(dev, MT76X2_WCID_STA, false);
	dev->sta = true;
	dev->keyed = false;
	dev->avg_rssi = 0;
	memset(&dev->rates, 0, sizeof(dev->rates));
	return !mt76_dead(&dev->bus);
}

/* mt76x02_mac_set_tx_protection sin proteccion: lo que anuncia el punto de acceso
 * sobre estaciones antiguas no llega hasta aqui (ver docs/wifi/MT76.md).
 */
static void set_tx_protection(mt76x2_dev* dev)
{
	static const u16 rate[6] = { 0, 0, 0x2004, 0x2084, 0x2004, 0x2084 };
	static const u16 vht[3] = { 0x2004, 0x2084, 0x2104 };
	u32 i;

	for (i = 0; i < 6; i++)
		mt76x2_rmw(dev, 0x1364 + i * 4, i >= 2 ? 0x3ffff : 0x30000, rate[i]);
	for (i = 0; i < 3; i++)
		mt76x2_rmw(dev, 0x13e0 + i * 4, 0x3ffff, vht[i]);
}

/* Como fls() del nucleo */
static u32 bits(u32 v)
{
	u32 n = 0;

	for (; v != 0; v >>= 1)
		n++;
	return n;
}

static void conf_tx(mt76x2_dev* dev, u32 q, u32 cw_min, u32 cw_max, u32 txop, u32 aifs)
{
	const u32 lo = bits(cw_min), hi = bits(cw_max);

	mt76x2_wr(dev, 0x1300 + q * 4, txop | (aifs << 8) | (lo << 12) | (hi << 16));
	mt76x2_rmw(dev, 0x0220 + ((q / 2) << 2), 0xfffful << ((q & 1) * 16), txop << ((q & 1) * 16));
	mt76x2_rmw(dev, 0x0214, 0xful << (q * 4), aifs << (q * 4));
	mt76x2_rmw(dev, 0x0218, 0xful << (q * 4), lo << (q * 4));
	mt76x2_rmw(dev, 0x021c, 0xful << (q * 4), hi << (q * 4));
}

/* --- Velocidad ------------------------------------------------------------------ */

enum { PHY_CCK = 0, PHY_OFDM = 1, PHY_HT = 2, PHY_VHT = 4 };

static void rate_add(mt76x2_rates* r, u32 phy, u32 idx, u32 flags)
{
	if (r->count < MT76X2_MAX_RATES)
		r->val[r->count++] = static_cast<u16>((phy << 13) | idx | flags);
}

/* La lista, de menor a mayor. Las repeticiones a menos velocidad las hace el chip. */
static void rate_init(mt76x2_dev* dev)
{
	mt76x2_rates* r = &dev->rates;
	const mt76_peer& p = dev->peer;
	const u32 width = dev->chan.widthMhz, bw = (width == 80 ? 2ul : width == 40 ? 1ul : 0ul) << 7;
	const u32 LDPC = MT_BIT(6), SGI = MT_BIT(9);
	u32 i;

	memset(r, 0, sizeof(*r));
	r->need = 1;
	if (p.vht && dev->vht && dev->chan.band == WIFI_BAND_5G) {
		const u32 fl = bw | ((p.vht_cap & MT_BIT(4)) != 0 ? LDPC : 0);
		const bool sgi = width == 80 ? (p.vht_cap & MT_BIT(5)) != 0
					     : (p.ht_cap & (width == 40 ? MT_BIT(6) : MT_BIT(5))) != 0;
		const u32 one = p.vht_rx_map & 3, two = (p.vht_rx_map >> 2) & 3;
		/* 0: hasta MCS 7; 1: 8; 2: 9 (que no existe a 20 MHz); 3: sin ese flujo */
		const u32 top = width == 20 && (two != 3 ? two : one) == 2 ? 8 : 7 + (two != 3 ? two : one);
		if (two != 3) {
			for (i = 0; i <= 4; i++)
				rate_add(r, PHY_VHT, i, fl);
			for (i = 3; i <= top; i++)
				rate_add(r, PHY_VHT, 0x10 | i, fl);
		} else {
			for (i = 0; i <= (one == 3 ? 7 : top); i++)
				rate_add(r, PHY_VHT, i, fl);
		}
		if (sgi)
			rate_add(r, 0, r->val[r->count - 1], SGI);
	} else if (p.ht) {
		const u32 fl = bw | ((p.ht_cap & MT_BIT(0)) != 0 ? LDPC : 0);
		const bool two = p.ht_rx_mask[1] == 0xff;
		for (i = 0; i <= (two ? 4u : 7u); i++)
			rate_add(r, PHY_HT, i, fl);
		for (i = 11; two && i <= 15; i++)
			rate_add(r, PHY_HT, i, fl);
		if ((p.ht_cap & (width == 40 ? MT_BIT(6) : MT_BIT(5))) != 0)
			rate_add(r, 0, r->val[r->count - 1], SGI);
	} else {
		const bool two_g = dev->chan.band == WIFI_BAND_2G;
		const u32 ofdm = two_g ? p.rates >> 4 : p.rates;
		/* 6 y 9 Mbps, entre medias de los CCK, solo si no hay CCK */
		for (i = 0; two_g && i < 4; i++)
			if ((p.rates & MT_BIT(i)) != 0)
				rate_add(r, PHY_CCK, i, 0);
		for (i = r->count != 0 ? 2 : 0; i < 8; i++)
			if ((ofdm & MT_BIT(i)) != 0)
				rate_add(r, PHY_OFDM, i, 0);
		if (r->count == 0)
			rate_add(r, two_g ? PHY_CCK : PHY_OFDM, 0, 0);
	}
	r->cur = r->count / 2;
}

/* Un envio terminado, con o sin acuse. Se juzga por ventanas de ocho: si falla la
 * mitad se baja; tras varias buenas se prueba la siguiente, y cada prueba fallida
 * dobla la espera.
 */
static void rate_report(mt76x2_rates* r, bool good)
{
	r->frames++;
	if (good)
		r->good++;
	if (r->frames < 8)
		return;
	const u32 pct = r->good * 100u / r->frames;
	r->frames = r->good = 0;
	if (pct < 50) {
		if (r->probing && r->need < 32)
			r->need = static_cast<u8>(r->need * 2);
		if (r->cur > 0)
			r->cur--;
		r->streak = 0;
		r->probing = false;
		return;
	}
	if (r->probing) {
		r->probing = false;
		r->need = 1;
	}
	r->streak = pct >= 85 ? static_cast<u8>(r->streak + 1) : static_cast<u8>(0);
	if (r->streak >= r->need && r->cur + 1 < r->count) {
		r->cur++;
		r->streak = 0;
		r->probing = true;
	} else if (r->streak > 64) {
		r->streak = 64;
	}
}

static void poll_status(mt76x2_dev* dev)
{
	mt76x2_rates* r = &dev->rates;

	/* La cola del chip tiene 16; las lecturas cuestan, asi que es una muestra. */
	for (u32 i = 0; i < 8; i++) {
		const u32 ext = mt76x2_rr(dev, 0x1798);
		const u32 st = mt76x2_rr(dev, 0x1718);

		if (mt76_dead(&dev->bus) || (st & MT_BIT(0)) == 0)
			return;
		if (((st >> 8) & 0xff) != MT76X2_WCID_STA || r->count == 0)
			continue;
		const u32 pktid = (ext >> 8) & 0xff;
		if ((pktid & 0x80) == 0 || (pktid & 0x1f) != (r->val[r->cur] & 0x1fu))
			continue;		/* gestion, o de antes del ultimo cambio */
		rate_report(r, (st & MT_BIT(5)) != 0 && (ext & 0xff) <= 1);
	}
}

/* --- Asociacion ------------------------------------------------------------------ */

bool mt76x2_assoc(mt76x2_dev* dev)
{
	const mt76_peer& p = dev->peer;
	const bool five = dev->chan.band == WIFI_BAND_5G;
	const u32 slot = five || p.short_slot ? 9 : 20;

	if (!dev->sta)
		return false;
	set_tx_protection(dev);
	/* mt76x02_set_tx_ackto */
	mt76x2_field(dev, 0x1104, 0xff, slot);
	mt76x2_field(dev, 0x1348, MT_MASK(15, 8), slot + ((mt76x2_rr(dev, 0x1100) >> 8) & 0xff));
	mt76x2_rmw(dev, 0x1404, MT_BIT(4), !five && p.short_preamble ? MT_BIT(4) : 0);
	mt76x2_field(dev, 0x1114, 0xffff, static_cast<u32>(p.beacon_interval) << 4);
	/* Los valores habituales de una red; solo se envia por BE. */
	conf_tx(dev, 0, 15, 1023, 0, 3);
	conf_tx(dev, 1, 15, 1023, 0, 7);
	conf_tx(dev, 2, 7, 15, 94, 2);
	conf_tx(dev, 3, 3, 7, 47, 2);
	rate_init(dev);
	return !mt76_dead(&dev->bus);
}

void mt76x2_leave(mt76x2_dev* dev)
{
	static const u8 none[6] = { 0, 0, 0, 0, 0, 0 };

	dev->sta = false;
	dev->keyed = false;
	dev->rates.count = 0;
	wcid_set_drop(dev, MT76X2_WCID_STA, true);
	mt76x2_wcid_setup(dev, MT76X2_WCID_STA, 0, NULL);
	mt76x2_wcid_key(dev, MT76X2_WCID_STA, true, 0, NULL);
	mt76x2_wcid_key(dev, MT76X2_WCID_GROUP, false, 0, NULL);
	for (u8 i = 0; i < 4; i++)
		mt76x2_shared_key(dev, MT76X2_VIF, i, NULL);
	mt76x2_set_bssid(dev, MT76X2_VIF, none);
}

/* mt76x02_check_mac_err */
static void check_mac_err(mt76x2_dev* dev)
{
	const u32 v = mt76x2_rr(dev, 0x10f4);

	if (mt76_dead(&dev->bus) || (v & MT_BIT(29)) == 0 || (v & (MT_BIT(7) | MT_BIT(5))) == 0)
		return;
	if (dev->mac_errors++ == 0)
		mt76_log(&dev->bus, true, "La radio se atasco; se reinicia.");
	mt76x2_wr(dev, MT_MAC_SYS_CTRL, 0);
	if (mt76x2_poll(dev, 0x1200, 3, 0, 100)) {
		mt76x2_set(dev, MT_MAC_SYS_CTRL, MT_BIT(0));
		mt76_udelay(&dev->bus, 10);
	}
	mt76x2_mac_resume(dev);
}

static bool due(u32 now, u32* next, u32 every)
{
	if (static_cast<int>(now - *next) < 0)
		return false;
	*next = now + every;
	return true;
}

void mt76x2_tick(mt76x2_dev* dev)
{
	const u32 now = mt76_now(&dev->bus);

	if (!dev->running || !dev->chan_set || mt76_dead(&dev->bus))
		return;
	if (dev->rates.count != 0 && due(now, &dev->next_status, 100))
		poll_status(dev);
	if (due(now, &dev->next_check, 500))
		check_mac_err(dev);
	if (due(now, &dev->next_cal, 1000))
		mt76x2_phy_work(dev);
}

/* --- Envio ------------------------------------------------------------------------ */

static u32 header_len(const u8* f)
{
	if ((f[0] & 0x0c) != 0x08)
		return 24;
	return ((f[1] & 3) == 3 ? 30 : 24) + ((f[0] & 0x80) != 0 ? 2 : 0);
}

/* mt76x02u_tx_prepare_skb, mt76x02_mac_write_txwi y mt76x02u_skb_dma_info */
u32 mt76x2_write_tx_head(const mt76x2_dev* dev, u8* head, const u8* frame, u32 len, bool data, bool encrypt,
			 bool low_rate, u32* hdr, u32* pad, const u8* host_iv)
{
	const bool mcast = (frame[4] & 1) != 0;
	const bool sta = dev->sta && !mcast;
	const u32 rev = mt76x2_rev(dev);
	const u32 xfer = MT76X2_TXWI_SIZE + len + (header_len(frame) & 2);
	const u32 full = (xfer + 3) & ~3ul;
	u8* txwi = head + 4;
	u32 rate;

	*hdr = header_len(frame);
	*pad = full - xfer + 4;
	if (data && !mcast && !low_rate && dev->rates.count != 0)
		rate = dev->rates.val[dev->rates.cur];
	else
		rate = dev->chan.band == WIFI_BAND_2G ? 0 : PHY_OFDM << 13;

	/* 802.11; cola EDCA o de gestion; WIV: el chip no pone la cabecera CCMP */
	const bool foreign = dev->keyed && !encrypt && (frame[1] & 0x40) != 0;	/* ya cifrada */

	WbPutLe32(head, full | MT_BIT(19) | (data ? 2ul << 25 : 0) |
		  (sta && dev->keyed && !foreign && !host_iv ? 0 : MT_BIT(24)));
	memset(txwi, 0, MT76X2_TXWI_SIZE);
	WbPutLe16(txwi + 2, static_cast<u16>(rate));
	txwi[4] = mcast ? 0 : 1;			/* pide acuse */
	/* Protegida sin clave en el chip: fuera de la tabla, para que no la cifre otra vez. */
	txwi[5] = static_cast<u8>(!sta ? static_cast<u32>(MT76X2_WCID_GROUP)
				  : foreign ? 0xff : static_cast<u32>(MT76X2_WCID_STA));
	WbPutLe16(txwi + 6, static_cast<u16>(len));
	if (host_iv)
		memcpy(txwi + 8, host_iv, 8);		/* iv y eiv */
	if (rev >= MT76X2_REV_E4)
		txwi[17] = 0x13;
	else if (rev >= MT76X2_REV_E3 && (rate & 0xc000) == 0)
		txwi[17] = 0x93;
	txwi[19] = static_cast<u8>(0x80 | (rate & 0x1f));
	memcpy(txwi + MT76X2_TXWI_SIZE, frame, *hdr);
	memset(txwi + MT76X2_TXWI_SIZE + *hdr, 0, 2);
	return 4 + MT76X2_TXWI_SIZE + *hdr + (*hdr & 2);
}

bool mt76x2_tx(mt76x2_dev* dev, const u8* frame, u32 len, bool data, bool encrypt, bool low_rate, bool host_iv)
{
	u8 head[MT76X2_TX_HEAD_MAX];
	u32 hdr, pad;

	if (len < 24 || len > 0x3fff || mt76_dead(&dev->bus) || len < header_len(frame))
		return false;
	const u8* iv = 0;
	u32 skip = 0;
	if (host_iv) {
		if (len < header_len(frame) + 8)
			return false;
		iv = frame + header_len(frame);
		skip = 8;
	}
	const u32 n = mt76x2_write_tx_head(dev, head, frame, len - skip, data, encrypt, low_rate, &hdr, &pad, iv);
	return dev->bus.io.bulk_out(dev->bus.io.user, data ? MT_EP_OUT_AC_BE : MT_EP_OUT_HCCA, head, n,
				    frame + hdr + skip, len - hdr - skip, pad, data);
}

/* --- Recepcion --------------------------------------------------------------------- */

/* mt76u_get_rx_entry_len, mt76x02_queue_rx_skb y mt76x02_mac_process_rx */
bool mt76x2_rx_packet(mt76x2_dev* dev, u8* data, u32 len, u8** frame, u32* frame_len, mt76x2_rx* rx)
{
	if (!dev->running || len < 40)
		return false;
	const u32 dma_len = WbLe16(data);
	if (dma_len == 0 || dma_len + 4 > len || (dma_len & 3) != 0 || dma_len < 32 + 24)
		return false;
	const u32 info = WbLe32(data + 4), ctl = WbLe32(data + 8);
	u32 n = (ctl >> 16) & 0x3fff, room = dma_len - 32;
	u8* f = data + 36;

	/* FCS, ICV, MIC */
	if ((info & (MT_BIT(8) | MT_BIT(9) | MT_BIT(10))) != 0)
		return false;
	memset(rx, 0, sizeof(*rx));
	if ((info & MT_BIT(14)) != 0) {			/* relleno tras la cabecera */
		const u32 hdr = header_len(f);
		if (hdr + 2 > room)
			return false;
		memmove(f + 2, f, hdr);
		f += 2;
		room -= 2;
	}
	if (n > room || n < 10)
		return false;
	if ((info & MT_BIT(16)) != 0 && (f[1] & 0x40) != 0) {
		/* Sin el numero de paquete no se puede comprobar que no sea repetida. */
		if (((info >> 19) & 7) == 0)
			return false;
		rx->decrypted = true;
	}
	/* RXWI: rssi[] en +12, tras rxinfo, ctl, tid_sn y rate */
	int best = -127;
	for (u32 i = 0; i < 2; i++) {
		const int v = static_cast<s8>(data[16 + i]) + dev->rssi_offset[i] - dev->lna_gain;
		if (v > best && v < 0)
			best = v;
	}
	rx->rssi = static_cast<s8>(best);
	rx->band = dev->chan.band;
	rx->channel = dev->chan.primary;
	if ((ctl & 0xff) == MT76X2_WCID_STA && dev->sta && best > -127)
		dev->avg_rssi = dev->avg_rssi == 0 ? best * 16 : dev->avg_rssi + (best * 16 - dev->avg_rssi) / 8;
	*frame = f;
	*frame_len = n;
	return true;
}
