/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rx.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW_RX_H_
#define __RTW_RX_H_

enum rtw_rx_desc_enc {
	RX_DESC_ENC_NONE	= 0,
	RX_DESC_ENC_WEP40	= 1,
	RX_DESC_ENC_TKIP_WO_MIC	= 2,
	RX_DESC_ENC_TKIP_MIC	= 3,
	RX_DESC_ENC_AES		= 4,
	RX_DESC_ENC_WEP104	= 5,
};

#pragma pack(push, 1)
struct rtw_rx_desc {
	__le32 w0;
	__le32 w1;
	__le32 w2;
	__le32 w3;
	__le32 w4;
	__le32 w5;
};
#pragma pack(pop)

#define RTW_RX_DESC_W0_PKT_LEN		GENMASK(13, 0)
#define RTW_RX_DESC_W0_CRC32		BIT(14)
#define RTW_RX_DESC_W0_ICV_ERR		BIT(15)
#define RTW_RX_DESC_W0_DRV_INFO_SIZE	GENMASK(19, 16)
#define RTW_RX_DESC_W0_ENC_TYPE		GENMASK(22, 20)
#define RTW_RX_DESC_W0_SHIFT		GENMASK(25, 24)
#define RTW_RX_DESC_W0_PHYST		BIT(26)
#define RTW_RX_DESC_W0_SWDEC		BIT(27)
#define RTW_RX_DESC_W0_EOR		BIT(30)
#define RTW_RX_DESC_W0_OWN		BIT(31)

#define RTW_RX_DESC_W1_MACID		GENMASK(6, 0)

#define RTW_RX_DESC_W2_C2H		BIT(28)
#define RTW_RX_DESC_W2_PPDU_CNT		GENMASK(30, 29)

#define RTW_RX_DESC_W3_RX_RATE		GENMASK(6, 0)

#define RTW_RX_DESC_W4_BW		GENMASK(5, 4)

#define RTW_RX_DESC_W5_TSFL		GENMASK(31, 0)

#define RTW_RX_DESC_W6_BUF_ADDR		GENMASK(31, 0)

#define RTW_RX_MAX_MPDU			11454

int rtw_rx_query_rx_desc(struct rtw_dev *rtwdev, void *rx_desc8,
			 void *rx_buf, struct rtw_rx_pkt_stat *pkt_stat);
void rtw_rx_phy_stat(struct rtw_dev *rtwdev, struct rtw_rx_pkt_stat *pkt_stat,
		     bool beacon);

#endif
