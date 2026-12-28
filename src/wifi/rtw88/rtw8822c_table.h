/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rtw8822c_table.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW8822C_TABLE_H__
#define __RTW8822C_TABLE_H__

extern struct rtw_table rtw8822c_mac_tbl;
extern struct rtw_table rtw8822c_agc_tbl;
extern struct rtw_table rtw8822c_bb_tbl;
extern struct rtw_table rtw8822c_bb_pg_type0_tbl;
extern struct rtw_table rtw8822c_rf_a_tbl;
extern struct rtw_table rtw8822c_rf_b_tbl;
extern struct rtw_table rtw8822c_txpwr_lmt_type0_tbl;
extern struct rtw_table rtw8822c_txpwr_lmt_type5_tbl;
extern struct rtw_table rtw8822c_dpk_afe_no_dpk_tbl;
extern struct rtw_table rtw8822c_dpk_afe_is_dpk_tbl;
extern struct rtw_table rtw8822c_dpk_mac_bb_tbl;
extern struct rtw_table rtw8822c_array_mp_cal_init_tbl;

#endif
