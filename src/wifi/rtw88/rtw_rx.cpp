// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rx.c, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#include "rtw_compat.h"
#include "rtw_main.h"
#include "rtw_mac.h"
#include "rtw_rx.h"

#include "rtw_fw.h"

void rtw_rx_phy_stat(struct rtw_dev *rtwdev,
			    struct rtw_rx_pkt_stat *pkt_stat,
		     bool beacon)
{
	struct rtw_dm_info *dm_info = &rtwdev->dm_info;
	struct rtw_pkt_count *cur_pkt_cnt = &dm_info->cur_pkt_count;
	u8 rate_ss, rate_ss_evm, evm_id;
	u8 i, idx;

	dm_info->curr_rx_rate = pkt_stat->rate;

	if (beacon)
		cur_pkt_cnt->num_bcn_pkt++;

	switch (pkt_stat->rate) {
	case DESC_RATE1M: case DESC_RATE2M: case DESC_RATE5_5M: case DESC_RATE11M:
		goto pkt_num;
	case DESC_RATE6M: case DESC_RATE9M: case DESC_RATE12M: case DESC_RATE18M: case DESC_RATE24M: case DESC_RATE36M:
	case DESC_RATE48M: case DESC_RATE54M:
		rate_ss = 0;
		rate_ss_evm = 1;
		evm_id = RTW_EVM_OFDM;
		break;
	case DESC_RATEMCS0: case DESC_RATEMCS1: case DESC_RATEMCS2: case DESC_RATEMCS3: case DESC_RATEMCS4: case DESC_RATEMCS5:
	case DESC_RATEMCS6: case DESC_RATEMCS7:
	case DESC_RATEVHT1SS_MCS0: case DESC_RATEVHT1SS_MCS1: case DESC_RATEVHT1SS_MCS2: case DESC_RATEVHT1SS_MCS3: case DESC_RATEVHT1SS_MCS4: case DESC_RATEVHT1SS_MCS5:
	case DESC_RATEVHT1SS_MCS6: case DESC_RATEVHT1SS_MCS7: case DESC_RATEVHT1SS_MCS8: case DESC_RATEVHT1SS_MCS9:
		rate_ss = 1;
		rate_ss_evm = 1;
		evm_id = RTW_EVM_1SS;
		break;
	case DESC_RATEMCS8: case DESC_RATEMCS9: case DESC_RATEMCS10: case DESC_RATEMCS11: case DESC_RATEMCS12: case DESC_RATEMCS13:
	case DESC_RATEMCS14: case DESC_RATEMCS15:
	case DESC_RATEVHT2SS_MCS0: case DESC_RATEVHT2SS_MCS1: case DESC_RATEVHT2SS_MCS2: case DESC_RATEVHT2SS_MCS3: case DESC_RATEVHT2SS_MCS4: case DESC_RATEVHT2SS_MCS5:
	case DESC_RATEVHT2SS_MCS6: case DESC_RATEVHT2SS_MCS7: case DESC_RATEVHT2SS_MCS8: case DESC_RATEVHT2SS_MCS9:
		rate_ss = 2;
		rate_ss_evm = 2;
		evm_id = RTW_EVM_2SS_A;
		break;
	case DESC_RATEMCS16: case DESC_RATEMCS17: case DESC_RATEMCS18: case DESC_RATEMCS19: case DESC_RATEMCS20: case DESC_RATEMCS21:
	case DESC_RATEMCS22: case DESC_RATEMCS23:
	case DESC_RATEVHT3SS_MCS0: case DESC_RATEVHT3SS_MCS1: case DESC_RATEVHT3SS_MCS2: case DESC_RATEVHT3SS_MCS3: case DESC_RATEVHT3SS_MCS4: case DESC_RATEVHT3SS_MCS5:
	case DESC_RATEVHT3SS_MCS6: case DESC_RATEVHT3SS_MCS7: case DESC_RATEVHT3SS_MCS8: case DESC_RATEVHT3SS_MCS9:
		rate_ss = 3;
		rate_ss_evm = 3;
		evm_id = RTW_EVM_3SS_A;
		break;
	default:
		rtw_warn(rtwdev, "unknown pkt rate = %d\n", pkt_stat->rate);
		return;
	}

	for (i = 0; i < rate_ss_evm; i++) {
		idx = evm_id + i;
		ewma_evm_add(&dm_info->ewma_evm[idx],
			     dm_info->rx_evm_dbm[i]);
	}

	for (i = 0; i < rtwdev->hal.rf_path_num; i++) {
		idx = RTW_SNR_OFDM_A + 4 * rate_ss + i;
		ewma_snr_add(&dm_info->ewma_snr[idx],
			     dm_info->rx_snr[i]);
	}
pkt_num:
	cur_pkt_cnt->num_qry_pkt[pkt_stat->rate]++;
}

int rtw_rx_query_rx_desc(struct rtw_dev *rtwdev, void *rx_desc8,
			 void *rx_buf, struct rtw_rx_pkt_stat *pkt_stat)
{
	struct rtw_rx_desc *rx_desc = (struct rtw_rx_desc *)rx_desc8;
	u32 enc_type, swdec;
	u8 *phy_status;

	memset(pkt_stat, 0, sizeof(*pkt_stat));

	pkt_stat->pkt_len = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_PKT_LEN);
	pkt_stat->crc_err = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_CRC32);
	pkt_stat->icv_err = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_ICV_ERR);
	pkt_stat->drv_info_sz = le32_get_bits(rx_desc->w0,
					      RTW_RX_DESC_W0_DRV_INFO_SIZE);
	enc_type = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_ENC_TYPE);
	pkt_stat->shift = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_SHIFT);
	pkt_stat->phy_status = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_PHYST);
	swdec = le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_SWDEC);
	pkt_stat->decrypted = !swdec && enc_type != RX_DESC_ENC_NONE;

	pkt_stat->cam_id = le32_get_bits(rx_desc->w1, RTW_RX_DESC_W1_MACID);

	pkt_stat->is_c2h = le32_get_bits(rx_desc->w2, RTW_RX_DESC_W2_C2H);
	pkt_stat->ppdu_cnt = le32_get_bits(rx_desc->w2, RTW_RX_DESC_W2_PPDU_CNT);

	pkt_stat->rate = le32_get_bits(rx_desc->w3, RTW_RX_DESC_W3_RX_RATE);

	pkt_stat->bw = le32_get_bits(rx_desc->w4, RTW_RX_DESC_W4_BW);

	pkt_stat->tsf_low = le32_get_bits(rx_desc->w5, RTW_RX_DESC_W5_TSFL);

	if (unlikely(pkt_stat->rate >= DESC_RATE_MAX))
		return -EINVAL;

	if (unlikely(pkt_stat->drv_info_sz &&
		     pkt_stat->drv_info_sz != PHY_STATUS_SIZE))
		return -EINVAL;

	if (unlikely(pkt_stat->phy_status && !pkt_stat->drv_info_sz))
		return -EINVAL;

	if (unlikely(pkt_stat->pkt_len > RTW_RX_MAX_MPDU))
		return -EINVAL;

	/* drv_info_sz is in unit of 8-bytes */
	pkt_stat->drv_info_sz *= 8;

	/* c2h cmd pkt's rx/phy status is not interested */
	if (pkt_stat->is_c2h)
		return 0;

	if (unlikely(pkt_stat->pkt_len <= 4))
		return -EINVAL;

	phy_status = (u8 *)rx_buf + pkt_stat->shift;

	if (pkt_stat->phy_status)
		rtwdev->chip->ops->query_phy_status(rtwdev, phy_status, pkt_stat);

	return 0;
}
