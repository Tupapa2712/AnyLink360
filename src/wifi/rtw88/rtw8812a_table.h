/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2024  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rtw8812a_table.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW8812A_TABLE_H__
#define __RTW8812A_TABLE_H__

extern struct rtw_table rtw8812a_mac_tbl;
extern struct rtw_table rtw8812a_agc_tbl;
extern struct rtw_table rtw8812a_agc_diff_lb_tbl;
extern struct rtw_table rtw8812a_agc_diff_hb_tbl;
extern struct rtw_table rtw8812a_bb_tbl;
extern struct rtw_table rtw8812a_bb_pg_tbl;
extern struct rtw_table rtw8812a_bb_pg_rfe3_tbl;
extern struct rtw_table rtw8812a_rf_a_tbl;
extern struct rtw_table rtw8812a_rf_b_tbl;
extern struct rtw_table rtw8812a_txpwr_lmt_tbl;

extern const struct rtw_pwr_seq_cmd * const card_enable_flow_8812a[];
extern const struct rtw_pwr_seq_cmd * const enter_lps_flow_8812a[];
extern const struct rtw_pwr_seq_cmd * const card_disable_flow_8812a[];

extern const struct rtw_pwr_track_tbl rtw8812a_rtw_pwr_track_tbl;
extern const struct rtw_pwr_track_tbl rtw8812a_rtw_pwr_track_rfe3_tbl;

#endif
