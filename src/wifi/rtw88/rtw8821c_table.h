/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rtw8821c_table.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef __RTW8821C_TABLE_H__
#define __RTW8821C_TABLE_H__

extern struct rtw_table rtw8821c_mac_tbl;
extern struct rtw_table rtw8821c_agc_tbl;
extern struct rtw_table rtw8821c_agc_btg_type2_tbl;
extern struct rtw_table rtw8821c_bb_tbl;
extern struct rtw_table rtw8821c_bb_pg_type0_tbl;
extern struct rtw_table rtw8821c_rf_a_tbl;
extern struct rtw_table rtw8821c_txpwr_lmt_type0_tbl;

#endif
