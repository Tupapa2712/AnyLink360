/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: reune lo que rtw88 (mac80211.c, main.c, fw.c, tx.c,
 * rx.c y regd.c, commit f1dd7c3a5b87) hace como estacion, sin mac80211 y con una
 * sola interfaz. De la doble licencia del original se usa BSD-3-Clause; ver
 * third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW_STA_H_
#define __RTW_STA_H_

#include "rtw_main.h"

enum rtw_sta_tx_flags {
	RTW_STA_TX_EAPOL	= BIT(0),	/* velocidad basica */
	RTW_STA_TX_ENCRYPT	= BIT(1),	/* CCMP por hardware; la trama trae su cabecera */
};

/* Todo con el chip en marcha (rtw_core_start) y desde el hilo del Wi-Fi. */
void rtw_sta_open(struct rtw_dev *rtwdev, const u8 *mac);
void rtw_sta_scan(struct rtw_dev *rtwdev, bool on);
void rtw_sta_set_channel(struct rtw_dev *rtwdev, u8 center, u8 primary, u8 bw);
/* antes de autenticarse: el canal ya puesto; bssid a ceros para soltarlo */
void rtw_sta_set_bssid(struct rtw_dev *rtwdev, const u8 *bssid);
/* rtwdev->peer.caps ya relleno */
bool rtw_sta_assoc(struct rtw_dev *rtwdev, u16 aid, u16 beacon_interval,
		   u8 dtim_period);
void rtw_sta_disassoc(struct rtw_dev *rtwdev);
bool rtw_sta_set_key(struct rtw_dev *rtwdev, bool pairwise, u8 keyidx,
		     const u8 *addr, const u8 *key);
void rtw_sta_clear_keys(struct rtw_dev *rtwdev);
/* trama 802.11 sin FCS ni MIC */
bool rtw_sta_tx(struct rtw_dev *rtwdev, const u8 *frame, u32 len, u32 flags);
/* cuentas y senal de una trama recibida; false si hay que tirarla */
bool rtw_sta_rx(struct rtw_dev *rtwdev, struct rtw_rx_pkt_stat *stat,
		const u8 *frame);

/* cuerpos de los elementos HT (26 bytes) y VHT Capabilities (12) */
void rtw_sta_ht_cap(struct rtw_dev *rtwdev, bool band_5g, u8 *cap);
bool rtw_sta_vht_cap(struct rtw_dev *rtwdev, u8 *cap);

void rtw_regd_set_country(struct rtw_dev *rtwdev, const char *cc);

#endif
