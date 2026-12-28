/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2024  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rtw8821a_table.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW8821A_TABLE_H__
#define __RTW8821A_TABLE_H__

extern struct rtw_table rtw8821a_mac_tbl;
extern struct rtw_table rtw8821a_agc_tbl;
extern struct rtw_table rtw8821a_bb_tbl;
extern struct rtw_table rtw8821a_bb_pg_tbl;
extern struct rtw_table rtw8821a_rf_a_tbl;
extern struct rtw_table rtw8821a_txpwr_lmt_tbl;

extern const struct rtw_pwr_seq_cmd * const card_enable_flow_8821a[];
extern const struct rtw_pwr_seq_cmd * const enter_lps_flow_8821a[];
extern const struct rtw_pwr_seq_cmd * const card_disable_flow_8821a[];

extern const struct rtw_pwr_track_tbl rtw8821a_rtw_pwr_track_tbl;

#endif
