// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: ver rtw_sta.h. */

#include "rtw_sta.h"
#include "rtw_coex.h"
#include "rtw_efuse.h"
#include "rtw_fw.h"
#include "rtw_mac.h"
#include "rtw_reg.h"
#include "rtw_rx.h"
#include "rtw_sec.h"
#include "rtw_tx.h"
#include "rtw_usb.h"

#define FC_TYPE_MASK	0x0c
#define FC_TYPE_MGMT	0x00
#define FC_TYPE_DATA	0x08
#define FC_NO_DATA	0x40	/* con FC_TYPE_DATA: Null y QoS Null */

static const struct rtw_vif_port rtw_vif_port_0 = {
	/* mac_addr */ { 0x0610, 0 },
	/* bssid */ { 0x0618, 0 },
	/* net_type */ { 0x0100, 0x30000 },
	/* aid */ { 0x06a8, 0x7ff },
	/* bcn_ctrl */ { 0x0550, 0xff },
};

/* Contencion por defecto de 802.11 para una estacion; solo se usa la cola BE
 * para datos, asi que no hace falta leer la del punto de acceso.
 */
static void rtw_sta_conf_tx(struct rtw_dev *rtwdev)
{
	static const struct {
		u32 reg;
		u8 aifsn, ecw_min, ecw_max;
		u16 txop;
	} ac[] = {
		{ REG_EDCA_VO_PARAM, 2, 2, 3, 47 },
		{ REG_EDCA_VI_PARAM, 2, 3, 4, 94 },
		{ REG_EDCA_BE_PARAM, 3, 4, 10, 0 },
		{ REG_EDCA_BK_PARAM, 7, 4, 10, 0 },
	};
	u8 sifs = rtwdev->hal.current_band_type == RTW_BAND_5G ? 16 : 10;
	u32 i;

	for (i = 0; i < ARRAY_SIZE(ac); i++)
		rtw_write32(rtwdev, ac[i].reg,
			    u32_encode_bits(ac[i].txop, BIT_MASK_TXOP_LMT) |
			    u32_encode_bits(ac[i].ecw_max, BIT_MASK_CWMAX) |
			    u32_encode_bits(ac[i].ecw_min, BIT_MASK_CWMIN) |
			    u32_encode_bits(ac[i].aifsn * 9 + sifs, BIT_MASK_AIFS));
}

static void rtw_sta_filter(struct rtw_dev *rtwdev, bool all_bss)
{
	if (all_bss)
		rtwdev->hal.rcr &= ~(BIT_CBSSID_BCN | BIT_CBSSID_DATA);
	else
		rtwdev->hal.rcr |= BIT_CBSSID_BCN;
	rtw_write32(rtwdev, REG_RCR, rtwdev->hal.rcr);
}

void rtw_sta_open(struct rtw_dev *rtwdev, const u8 *mac)
{
	struct rtw_vif *rtwvif = &rtwdev->vif.rtwvif;

	memset(&rtwdev->vif, 0, sizeof(rtwdev->vif));
	ether_addr_copy(rtwdev->vif.addr, mac);
	ether_addr_copy(rtwvif->mac_addr, mac);
	rtwvif->conf = &rtw_vif_port_0;
	rtwvif->net_type = RTW_NET_NO_LINK;
	rtwvif->bcn_ctrl = BIT_EN_BCN_FUNCTION;
	rtw_vif_port_config(rtwdev, rtwvif, PORT_SET_MAC_ADDR | PORT_SET_NET_TYPE |
					    PORT_SET_BCN_CTRL);
	rtw_sta_filter(rtwdev, false);
	rtw_sta_conf_tx(rtwdev);
}

void rtw_sta_scan(struct rtw_dev *rtwdev, bool on)
{
	if (on == test_bit(RTW_FLAG_SCANNING, rtwdev->flags))
		return;
	if (on) {
		rtw_sta_filter(rtwdev, true);
		rtw_core_scan_start(rtwdev);
	} else {
		rtw_core_scan_complete(rtwdev);
		rtw_sta_filter(rtwdev, false);
	}
}

void rtw_sta_set_channel(struct rtw_dev *rtwdev, u8 center, u8 primary, u8 bw)
{
	u8 band = rtwdev->hal.current_band_type;

	rtw_set_channel(rtwdev, center, primary, bw);
	if (band != rtwdev->hal.current_band_type)
		rtw_sta_conf_tx(rtwdev);
}

void rtw_sta_set_bssid(struct rtw_dev *rtwdev, const u8 *bssid)
{
	struct rtw_vif *rtwvif = &rtwdev->vif.rtwvif;
	static const u8 none[ETH_ALEN] = {0};

	ether_addr_copy(rtwvif->bssid, bssid);
	rtw_vif_port_config(rtwdev, rtwvif, PORT_SET_BSSID);
	if (ether_addr_equal(bssid, none))
		return;

	rtw_coex_connect_notify(rtwdev, COEX_ASSOCIATE_START);
	rtw_chip_prepare_tx(rtwdev);
}

/* Tramas que el firmware manda por su cuenta: la coexistencia con Bluetooth avisa
 * al punto de acceso con un Null de que la radio va a estar ocupada. Van en
 * paginas seguidas, cada una con su descriptor; la primera es de relleno.
 */
static bool rtw_sta_download_rsvd_page(struct rtw_dev *rtwdev)
{
	enum { DUMMY, PS_POLL, QOS_NULL, NULL_DATA, PAGES };
	const struct rtw_chip_info *chip = rtwdev->chip;
	struct rtw_vif *rtwvif = &rtwdev->vif.rtwvif;
	const u32 desc_sz = chip->tx_pkt_desc_sz;
	const u32 size = PAGES * chip->page_size - desc_sz;
	u8 dummy = 0;
	u8 *buf;
	int ret, i;

	if (PAGES > rtwdev->fifo.rsvd_drv_pg_num)
		return false;
	buf = (u8 *)rtw_alloc(size);
	if (!buf)
		return false;
	memset(buf, 0, size);

	for (i = PS_POLL; i < PAGES; i++) {
		/* rtw_usb_tx() pone delante el descriptor de la primera pagina */
		u8 *desc = buf + i * chip->page_size - desc_sz;
		u8 *hdr = desc + desc_sz;
		struct rtw_tx_pkt_info pkt_info = {0};

		if (i == PS_POLL) {
			hdr[0] = 0xa4;
			hdr[2] = (u8)rtwvif->aid;
			hdr[3] = (u8)(rtwvif->aid >> 8) | 0xc0;
			pkt_info.tx_pkt_size = 16;
			pkt_info.nav_use_hdr = true;
		} else {
			hdr[0] = i == QOS_NULL ? 0xc8 : 0x48;
			hdr[1] = 0x01;
			ether_addr_copy(hdr + 16, rtwvif->bssid);
			pkt_info.tx_pkt_size = i == QOS_NULL ? 26 : 24;
			pkt_info.dis_qselseq = true;
			pkt_info.en_hwseq = true;
			pkt_info.bt_null = i == QOS_NULL;
			if (i == QOS_NULL)
				hdr[24] = 7;	/* prioridad de voz */
		}
		ether_addr_copy(hdr + 4, rtwvif->bssid);
		ether_addr_copy(hdr + 10, rtwvif->mac_addr);
		pkt_info.qsel = TX_DESC_QSEL_MGMT;
		pkt_info.offset = desc_sz;
		pkt_info.ls = true;
		rtw_tx_pkt_info_update_rate(rtwdev, &pkt_info);
		rtw_tx_fill_tx_desc(rtwdev, &pkt_info, (struct rtw_tx_desc *)desc);
	}

	ret = rtw_fw_write_data_rsvd_page(rtwdev, rtwdev->fifo.rsvd_drv_addr,
					  buf, size);
	rtw_free(buf);
	/* el descriptor de la primera pagina describia el envio entero: se
	 * repite sola para que quede bien
	 */
	if (!ret)
		ret = rtw_fw_write_data_rsvd_page(rtwdev, rtwdev->fifo.rsvd_drv_addr,
						  &dummy, 1);
	if (ret) {
		rtw_err(rtwdev, "no se pudieron cargar las paginas reservadas");
		return false;
	}
	rtw_send_rsvd_page_h2c(rtwdev, PS_POLL, NULL_DATA, QOS_NULL);
	return true;
}

bool rtw_sta_assoc(struct rtw_dev *rtwdev, u16 aid, u16 beacon_interval,
		   u8 dtim_period)
{
	struct rtw_vif *rtwvif = &rtwdev->vif.rtwvif;
	struct rtw_sta_info *si = &rtwdev->peer.si;

	memset(si, 0, sizeof(*si));
	si->sta = &rtwdev->peer;
	si->mac_id = rtwvif->mac_id;
	si->init_ra_lv = 1;
	ewma_rssi_init(&si->avg_rssi);
	rtw_update_sta_info(rtwdev, si, true);
	rtw_fw_media_status_report(rtwdev, si->mac_id, true);
	rtwdev->sta_cnt = 1;
	rtwdev->beacon_loss = false;

	rtwvif->aid = aid;
	rtwvif->net_type = RTW_NET_MGD_LINKED;
	rtw_coex_connect_notify(rtwdev, COEX_ASSOCIATE_FINISH);
	rtw_sta_download_rsvd_page(rtwdev);	/* sin ellas hay red, pero peor coexistencia */
	rtw_fw_default_port(rtwdev, rtwvif);
	rtw_coex_media_status_notify(rtwdev, COEX_MEDIA_CONNECT);
	rtw_set_ampdu_factor(rtwdev);
	rtwdev->coex.stat.wl_beacon_interval = beacon_interval;
	rtw_set_dtim_period(rtwdev, dtim_period);
	rtw_vif_port_config(rtwdev, rtwvif, PORT_SET_NET_TYPE | PORT_SET_AID);

	return !rtw_io_dead(rtwdev);
}

void rtw_sta_disassoc(struct rtw_dev *rtwdev)
{
	struct rtw_vif *rtwvif = &rtwdev->vif.rtwvif;

	if (!rtwdev->sta_cnt)
		return;
	rtwvif->aid = 0;
	rtwvif->net_type = RTW_NET_NO_LINK;
	rtw_coex_media_status_notify(rtwdev, COEX_MEDIA_DISCONNECT);
	rtw_vif_port_config(rtwdev, rtwvif, PORT_SET_NET_TYPE | PORT_SET_AID);
	rtw_fw_media_status_report(rtwdev, rtwdev->peer.si.mac_id, false);
	rtwdev->sta_cnt = 0;
}

bool rtw_sta_set_key(struct rtw_dev *rtwdev, bool pairwise, u8 keyidx,
		     const u8 *addr, const u8 *key)
{
	struct rtw_sec_desc *sec = &rtwdev->sec;
	u32 cam, i;

	if (pairwise) {
		/* una nueva sustituye a la anterior en su mismo hueco */
		cam = rtw_sec_get_free_cam(sec);
		for (i = 0; i < sec->total_cam_num; i++)
			if (sec->cam_table[i].valid && !sec->cam_table[i].group)
				cam = i;
	} else {
		cam = keyidx & 3;
	}
	if (cam >= sec->total_cam_num)
		return false;
	rtw_sec_write_cam(rtwdev, sec, pairwise ? addr : NULL, key, keyidx,
			  pairwise, RTW_CAM_AES, cam);
	return !rtw_io_dead(rtwdev);
}

void rtw_sta_clear_keys(struct rtw_dev *rtwdev)
{
	struct rtw_sec_desc *sec = &rtwdev->sec;
	u32 i;

	for (i = 0; i < sec->total_cam_num; i++)
		if (sec->cam_table[i].valid)
			rtw_sec_clear_cam(rtwdev, sec, i);
}

/* Conexion y nulls. En 2.4 GHz, a 6 Mb/s (OFDM): a 1 Mb/s se pierden muchas
 * seguidas. Lo que va a todos (la busqueda) sigue a 1 Mb/s.
 */
static void rtw_sta_mgmt_rate(struct rtw_dev *rtwdev, const u8 *frame,
			      struct rtw_tx_pkt_info *pkt_info)
{
	rtw_tx_pkt_info_update_rate(rtwdev, pkt_info);
	if (is_multicast_ether_addr(frame + 4))
		return;
	pkt_info->rate_id = RTW_RATEID_G;
	pkt_info->rate = DESC_RATE6M;
}

bool rtw_sta_tx(struct rtw_dev *rtwdev, const u8 *frame, u32 len, u32 flags)
{
	struct rtw_traffic_stats *stats = &rtwdev->stats;
	struct rtw_tx_pkt_info pkt_info = {0};
	bool data = (frame[0] & FC_TYPE_MASK) == FC_TYPE_DATA;

	if (len < 24)
		return false;

	pkt_info.mac_id = rtwdev->vif.rtwvif.mac_id;
	if (!data || (frame[0] & FC_NO_DATA)) {
		rtw_sta_mgmt_rate(rtwdev, frame, &pkt_info);
		pkt_info.dis_qselseq = true;
		pkt_info.en_hwseq = true;
	} else {
		pkt_info.seq = (frame[22] | (frame[23] << 8)) >> 4;
		if (flags & RTW_STA_TX_EAPOL) {
			/* a 6 Mb/s (OFDM) en las dos bandas: a 1 Mb/s se pierde mucho.
			 * Sin LDPC, STBC ni ancho de los datos, que no existen a esa
			 * velocidad. El firmware avisa de si llego.
			 */
			rtw_tx_pkt_info_update_rate(rtwdev, &pkt_info);
			pkt_info.rate_id = RTW_RATEID_G;
			pkt_info.rate = DESC_RATE6M;
			pkt_info.sn = (++rtwdev->eapol_tx.sn << 2) & 0xfc;
			pkt_info.report = true;
		} else {
			rtw_tx_pkt_info_update_data(rtwdev, &pkt_info);
		}
	}
	if (flags & RTW_STA_TX_ENCRYPT)
		pkt_info.sec_type = 0x03;	/* AES */
	pkt_info.bmc = is_multicast_ether_addr(frame + 4);
	pkt_info.tx_pkt_size = len;
	pkt_info.offset = rtwdev->chip->tx_pkt_desc_sz;
	if (!data)
		pkt_info.qsel = TX_DESC_QSEL_MGMT;
	else	/* TID0..TID7; las tramas sin QoS, como TID 0 */
		pkt_info.qsel = (frame[0] & 0x80) && len > 24 ? frame[24] & 7 : TX_DESC_QSEL_TID0;
	pkt_info.ls = true;

	if (!rtw_usb_tx(rtwdev, &pkt_info, frame))
		return false;
	if (data && !pkt_info.bmc) {
		stats->tx_unicast += len;
		stats->tx_cnt++;
		rtwdev->vif.rtwvif.stats.tx_unicast += len;
		rtwdev->vif.rtwvif.stats.tx_cnt++;
	}
	return true;
}

bool rtw_sta_rx(struct rtw_dev *rtwdev, struct rtw_rx_pkt_stat *stat,
		const u8 *frame)
{
	struct rtw_vif *rtwvif = &rtwdev->vif.rtwvif;
	bool beacon = (frame[0] & 0xfc) == 0x80;
	bool data = (frame[0] & FC_TYPE_MASK) == FC_TYPE_DATA;

	if (stat->crc_err || stat->icv_err)
		return false;
	/* sin direccion de origen (CTS, ACK) o de control: nada que mirar */
	if (stat->pkt_len < 24 + 4 || (!data && (frame[0] & FC_TYPE_MASK) != FC_TYPE_MGMT))
		return false;

	if (data && !is_multicast_ether_addr(frame + 4)) {
		rtwdev->stats.rx_unicast += stat->pkt_len;
		rtwdev->stats.rx_cnt++;
		rtwvif->stats.rx_unicast += stat->pkt_len;
		rtwvif->stats.rx_cnt++;
	}
	/* del punto de acceso: BSSID en addr2 en datos y en addr3 en gestion */
	if (stat->phy_status &&
	    ether_addr_equal(frame + (data ? 10 : 16), rtwvif->bssid) &&
	    (beacon || ether_addr_equal(frame + 4, rtwvif->mac_addr))) {
		rtw_rx_phy_stat(rtwdev, stat, beacon);
		if (rtwdev->sta_cnt)
			ewma_rssi_add(&rtwdev->peer.si.avg_rssi, stat->rssi);
	}
	return true;
}

static void put_le(u8 *p, u32 v, u32 bytes)
{
	while (bytes--) {
		*p++ = (u8)v;
		v >>= 8;
	}
}

/* rtw88 anuncia A-MSDU de 7935 y MPDU de 11454; aqui 3839 y 3895, que caben con
 * holgura en los bufers de recepcion.
 */
void rtw_sta_ht_cap(struct rtw_dev *rtwdev, bool band_5g, u8 *cap)
{
	const struct rtw_chip_info *chip = rtwdev->chip;
	struct rtw_efuse *efuse = &rtwdev->efuse;
	u32 info = RTW_HT_CAP_SGI_20 | (1 << 8);	/* STBC de un flujo al recibir */
	u32 i;

	memset(cap, 0, 26);
	info |= 0x000c;		/* sin ahorro SMPS */
	if (rtw_chip_has_rx_ldpc(rtwdev))
		info |= RTW_HT_CAP_LDPC;
	if (rtw_chip_has_tx_stbc(rtwdev))
		info |= 0x0080;
	if (band_5g && (efuse->hw_cap.bw & BIT(RTW_CHANNEL_WIDTH_40)))
		info |= 0x0002 | RTW_HT_CAP_SGI_40;
	put_le(cap, info, 2);
	cap[2] = 3 | (chip->ampdu_density << 2);	/* 64 KB */
	for (i = 0; i < efuse->hw_cap.nss && i < 4; i++)
		cap[3 + i] = 0xff;
	put_le(cap + 13, 150 * efuse->hw_cap.nss, 2);
	cap[15] = 0x01;		/* mismos MCS al enviar */
}

bool rtw_sta_vht_cap(struct rtw_dev *rtwdev, u8 *cap)
{
	struct rtw_efuse *efuse = &rtwdev->efuse;
	u32 info = RTW_VHT_CAP_SGI_80 | (1 << 8) | (1 << 22) | RTW_VHT_CAP_AMPDU_EXP;
	u32 mcs = 0, i;

	memset(cap, 0, 12);
	if (!rtwdev->chip->vht_supported ||
	    (efuse->hw_cap.ptcl != EFUSE_HW_CAP_IGNORE &&
	     efuse->hw_cap.ptcl != EFUSE_HW_CAP_PTCL_VHT))
		return false;
	if (rtwdev->hal.rf_path_num > 1)
		info |= 1 << 7;
	if (rtw_chip_has_rx_ldpc(rtwdev))
		info |= RTW_VHT_CAP_RXLDPC;
	for (i = 0; i < 8; i++)
		mcs |= (i < efuse->hw_cap.nss ? 2 : 3) << (i * 2);
	put_le(cap, info, 4);
	put_le(cap + 4, mcs, 2);
	put_le(cap + 6, 390 * efuse->hw_cap.nss, 2);
	put_le(cap + 8, mcs, 2);
	put_le(cap + 10, 390 * efuse->hw_cap.nss, 2);
	return true;
}

/* Que limite de potencia toca en cada pais (tabla de regd.c). Los que no estan en
 * ninguna lista llevan ETSI; un codigo que no es de pais, el mundial.
 */
void rtw_regd_set_country(struct rtw_dev *rtwdev, const char *cc)
{
	static const struct {
		u8 regd;
		const char *list;
	} map[] = {
		{ RTW_REGD_FCC, "AG AN AS AW BB BM BO BR BS BZ CO CR DM DO EC FJ FM GD GT GU GY HN "
				"HT JM KN KY LC MF MH MP NI PA PE PR PW PY SC SR SV SX TT TW US UY "
				"VC VE VG VI WS" },
		{ RTW_REGD_ACMA, "AU CC CX HM NF NU NZ TK" },
		{ RTW_REGD_MEXICO, "AR MX" },
		{ RTW_REGD_IC, "CA" }, { RTW_REGD_CHILE, "CL" }, { RTW_REGD_CN, "CN" },
		{ RTW_REGD_MKK, "JP" }, { RTW_REGD_KCC, "KR" }, { RTW_REGD_QATAR, "QA" },
		{ RTW_REGD_UK, "GB" }, { RTW_REGD_UKRAINE, "UA" },
	};
	u8 regd = RTW_REGD_WW;
	u32 i;

	if (cc && cc[0] >= 'A' && cc[0] <= 'Z' && cc[1] >= 'A' && cc[1] <= 'Z') {
		regd = RTW_REGD_ETSI;
		for (i = 0; i < ARRAY_SIZE(map); i++) {
			const char *p;

			for (p = map[i].list; *p; p += p[2] ? 3 : 2)
				if (p[0] == cc[0] && p[1] == cc[1])
					regd = map[i].regd;
		}
	}
	rtwdev->regd.txpwr_regd_2g = regd;
	rtwdev->regd.txpwr_regd_5g = regd;
	/* TV: el original deja 5 GHz en el dominio mundial */
	if (regd == RTW_REGD_ETSI && cc[0] == 'T' && cc[1] == 'V')
		rtwdev->regd.txpwr_regd_5g = RTW_REGD_WW;
	rtwdev->regd.etsi = regd == RTW_REGD_ETSI || regd == RTW_REGD_UK;
	rtwdev->regd.mkk = regd == RTW_REGD_MKK;
}
