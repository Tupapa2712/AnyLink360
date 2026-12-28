// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (tx.c, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#include "rtw_compat.h"
#include "rtw_main.h"
#include "rtw_tx.h"
#include "rtw_fw.h"

void rtw_tx_fill_tx_desc(struct rtw_dev *rtwdev,
			 struct rtw_tx_pkt_info *pkt_info,
			 struct rtw_tx_desc *tx_desc)
{
	bool more_data = false;

	if (pkt_info->qsel == TX_DESC_QSEL_HIGH)
		more_data = true;

	tx_desc->w0 = le32_encode_bits(pkt_info->tx_pkt_size, RTW_TX_DESC_W0_TXPKTSIZE) |
		      le32_encode_bits(pkt_info->offset, RTW_TX_DESC_W0_OFFSET) |
		      le32_encode_bits(pkt_info->bmc, RTW_TX_DESC_W0_BMC) |
		      le32_encode_bits(pkt_info->ls, RTW_TX_DESC_W0_LS) |
		      le32_encode_bits(pkt_info->dis_qselseq, RTW_TX_DESC_W0_DISQSELSEQ);

	tx_desc->w1 = le32_encode_bits(pkt_info->mac_id, RTW_TX_DESC_W1_MACID) |
		      le32_encode_bits(pkt_info->qsel, RTW_TX_DESC_W1_QSEL) |
		      le32_encode_bits(pkt_info->rate_id, RTW_TX_DESC_W1_RATE_ID) |
		      le32_encode_bits(pkt_info->sec_type, RTW_TX_DESC_W1_SEC_TYPE) |
		      le32_encode_bits(pkt_info->pkt_offset, RTW_TX_DESC_W1_PKT_OFFSET) |
		      le32_encode_bits(more_data, RTW_TX_DESC_W1_MORE_DATA);

	tx_desc->w2 = le32_encode_bits(pkt_info->ampdu_en, RTW_TX_DESC_W2_AGG_EN) |
		      le32_encode_bits(pkt_info->report, RTW_TX_DESC_W2_SPE_RPT) |
		      le32_encode_bits(pkt_info->ampdu_density, RTW_TX_DESC_W2_AMPDU_DEN) |
		      le32_encode_bits(pkt_info->bt_null, RTW_TX_DESC_W2_BT_NULL);

	tx_desc->w3 = le32_encode_bits(pkt_info->hw_ssn_sel, RTW_TX_DESC_W3_HW_SSN_SEL) |
		      le32_encode_bits(pkt_info->use_rate, RTW_TX_DESC_W3_USE_RATE) |
		      le32_encode_bits(pkt_info->dis_rate_fallback, RTW_TX_DESC_W3_DISDATAFB) |
		      le32_encode_bits(pkt_info->rts, RTW_TX_DESC_W3_USE_RTS) |
		      le32_encode_bits(pkt_info->nav_use_hdr, RTW_TX_DESC_W3_NAVUSEHDR) |
		      le32_encode_bits(pkt_info->ampdu_factor, RTW_TX_DESC_W3_MAX_AGG_NUM);

	tx_desc->w4 = le32_encode_bits(pkt_info->rate, RTW_TX_DESC_W4_DATARATE);

	if (rtwdev->chip->old_datarate_fb_limit)
		tx_desc->w4 |= le32_encode_bits(0x1f, RTW_TX_DESC_W4_DATARATE_FB_LIMIT);

	tx_desc->w5 = le32_encode_bits(pkt_info->short_gi, RTW_TX_DESC_W5_DATA_SHORT) |
		      le32_encode_bits(pkt_info->bw, RTW_TX_DESC_W5_DATA_BW) |
		      le32_encode_bits(pkt_info->ldpc, RTW_TX_DESC_W5_DATA_LDPC) |
		      le32_encode_bits(pkt_info->stbc, RTW_TX_DESC_W5_DATA_STBC);

	tx_desc->w6 = le32_encode_bits(pkt_info->sn, RTW_TX_DESC_W6_SW_DEFINE);

	tx_desc->w8 = le32_encode_bits(pkt_info->en_hwseq, RTW_TX_DESC_W8_EN_HWSEQ);

	tx_desc->w9 = le32_encode_bits(pkt_info->seq, RTW_TX_DESC_W9_SW_SEQ);

	if (pkt_info->rts) {
		tx_desc->w4 |= le32_encode_bits(DESC_RATE24M, RTW_TX_DESC_W4_RTSRATE);
		tx_desc->w5 |= le32_encode_bits(1, RTW_TX_DESC_W5_DATA_RTS_SHORT);
	}

	if (pkt_info->tim_offset)
		tx_desc->w9 |= le32_encode_bits(1, RTW_TX_DESC_W9_TIM_EN) |
			       le32_encode_bits(pkt_info->tim_offset, RTW_TX_DESC_W9_TIM_OFFSET);
}

static u8 get_highest_ht_tx_rate(struct rtw_dev *rtwdev,
				 struct rtw_peer *sta)
{
	u8 rate;

	if (rtwdev->hal.rf_type == RF_2T2R && sta->caps.ht_rx_mask[1] != 0)
		rate = DESC_RATEMCS15;
	else
		rate = DESC_RATEMCS7;

	return rate;
}

static u8 get_highest_vht_tx_rate(struct rtw_dev *rtwdev,
				  struct rtw_peer *sta)
{
	struct rtw_efuse *efuse = &rtwdev->efuse;
	u8 rate;
	u16 tx_mcs_map;

	tx_mcs_map = sta->caps.vht_rx_map;
	if (efuse->hw_cap.nss == 1) {
		switch (tx_mcs_map & 0x3) {
		case 0:
			rate = DESC_RATEVHT1SS_MCS7;
			break;
		case 1:
			rate = DESC_RATEVHT1SS_MCS8;
			break;
		default:
		case 2:
			rate = DESC_RATEVHT1SS_MCS9;
			break;
		}
	} else if (efuse->hw_cap.nss >= 2) {
		switch ((tx_mcs_map & 0xc) >> 2) {
		case 0:
			rate = DESC_RATEVHT2SS_MCS7;
			break;
		case 1:
			rate = DESC_RATEVHT2SS_MCS8;
			break;
		default:
		case 2:
			rate = DESC_RATEVHT2SS_MCS9;
			break;
		}
	} else {
		rate = DESC_RATEVHT1SS_MCS9;
	}

	return rate;
}

/* gestion, EAPOL y nulls: la velocidad mas baja de la banda, sin fallback */
void rtw_tx_pkt_info_update_rate(struct rtw_dev *rtwdev,
				 struct rtw_tx_pkt_info *pkt_info)
{
	if (rtwdev->hal.current_band_type == RTW_BAND_2G) {
		pkt_info->rate_id = RTW_RATEID_B_20M;
		pkt_info->rate = DESC_RATE1M;
	} else {
		pkt_info->rate_id = RTW_RATEID_G;
		pkt_info->rate = DESC_RATE6M;
	}

	pkt_info->use_rate = true;
	pkt_info->dis_rate_fallback = true;
}

/* datos a la estacion: la velocidad la decide el firmware con rate_id y la
 * mascara de rtw_update_sta_info(); esta es solo la de partida
 */
void rtw_tx_pkt_info_update_data(struct rtw_dev *rtwdev,
				 struct rtw_tx_pkt_info *pkt_info)
{
	struct rtw_peer *sta = &rtwdev->peer;
	struct rtw_sta_info *si = &sta->si;

	if (sta->caps.vht)
		pkt_info->rate = get_highest_vht_tx_rate(rtwdev, sta);
	else if (sta->caps.ht)
		pkt_info->rate = get_highest_ht_tx_rate(rtwdev, sta);
	else if (sta->caps.supp_rates <= 0xf &&
		 rtwdev->hal.current_band_type == RTW_BAND_2G)
		pkt_info->rate = DESC_RATE11M;
	else
		pkt_info->rate = DESC_RATE54M;

	pkt_info->rate_id = si->rate_id;
	pkt_info->bw = si->bw_mode;
	pkt_info->stbc = rtwdev->hal.txrx_1ss ? false : si->stbc_en;
	pkt_info->ldpc = si->ldpc_en;
}

