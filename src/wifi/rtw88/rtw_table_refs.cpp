// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (rtw88*_table.c, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#include "rtw_main.h"

#include "rtw_phy.h"
#include "rtw_tables.h"
#include "rtw8821c_table.h"
#include "rtw8822b_table.h"
#include "rtw8822c_table.h"
#include "rtw8812a_table.h"
#include "rtw8821a_table.h"
#include "rtw8822c.h"

RTW_DECL_TABLE_PHY_COND(rtw8821c_mac, rtw_phy_cfg_mac);
RTW_DECL_TABLE_PHY_COND(rtw8821c_agc, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8821c_agc_btg_type2, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8821c_bb, rtw_phy_cfg_bb);
RTW_DECL_TABLE_BB_PG(rtw8821c_bb_pg_type0);
RTW_DECL_TABLE_RF_RADIO(rtw8821c_rf_a, A);
RTW_DECL_TABLE_TXPWR_LMT(rtw8821c_txpwr_lmt_type0);

static const struct rtw_table_ref refs_8821c[] = {
	{ "mac", RTW_TBL_U32, &rtw8821c_mac_tbl },
	{ "agc", RTW_TBL_U32, &rtw8821c_agc_tbl },
	{ "agc_btg_type2", RTW_TBL_U32, &rtw8821c_agc_btg_type2_tbl },
	{ "bb", RTW_TBL_U32, &rtw8821c_bb_tbl },
	{ "bb_pg_type0", RTW_TBL_PG, &rtw8821c_bb_pg_type0_tbl },
	{ "rf_a", RTW_TBL_U32, &rtw8821c_rf_a_tbl },
	{ "txpwr_lmt_type0", RTW_TBL_LMT, &rtw8821c_txpwr_lmt_type0_tbl },
};

RTW_DECL_TABLE_PHY_COND(rtw8822b_mac, rtw_phy_cfg_mac);
RTW_DECL_TABLE_PHY_COND(rtw8822b_agc, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8822b_bb, rtw_phy_cfg_bb);
RTW_DECL_TABLE_BB_PG(rtw8822b_bb_pg_type2);
RTW_DECL_TABLE_BB_PG(rtw8822b_bb_pg_type3);
RTW_DECL_TABLE_BB_PG(rtw8822b_bb_pg_type5);
RTW_DECL_TABLE_RF_RADIO(rtw8822b_rf_a, A);
RTW_DECL_TABLE_RF_RADIO(rtw8822b_rf_b, B);
RTW_DECL_TABLE_TXPWR_LMT(rtw8822b_txpwr_lmt_type0);
RTW_DECL_TABLE_TXPWR_LMT(rtw8822b_txpwr_lmt_type2);
RTW_DECL_TABLE_TXPWR_LMT(rtw8822b_txpwr_lmt_type5);

static const struct rtw_table_ref refs_8822b[] = {
	{ "mac", RTW_TBL_U32, &rtw8822b_mac_tbl },
	{ "agc", RTW_TBL_U32, &rtw8822b_agc_tbl },
	{ "bb", RTW_TBL_U32, &rtw8822b_bb_tbl },
	{ "bb_pg_type2", RTW_TBL_PG, &rtw8822b_bb_pg_type2_tbl },
	{ "bb_pg_type3", RTW_TBL_PG, &rtw8822b_bb_pg_type3_tbl },
	{ "bb_pg_type5", RTW_TBL_PG, &rtw8822b_bb_pg_type5_tbl },
	{ "rf_a", RTW_TBL_U32, &rtw8822b_rf_a_tbl },
	{ "rf_b", RTW_TBL_U32, &rtw8822b_rf_b_tbl },
	{ "txpwr_lmt_type0", RTW_TBL_LMT, &rtw8822b_txpwr_lmt_type0_tbl },
	{ "txpwr_lmt_type2", RTW_TBL_LMT, &rtw8822b_txpwr_lmt_type2_tbl },
	{ "txpwr_lmt_type5", RTW_TBL_LMT, &rtw8822b_txpwr_lmt_type5_tbl },
};

RTW_DECL_TABLE_PHY_COND(rtw8822c_mac, rtw_phy_cfg_mac);
RTW_DECL_TABLE_PHY_COND(rtw8822c_agc, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8822c_bb, rtw_phy_cfg_bb);
RTW_DECL_TABLE_BB_PG(rtw8822c_bb_pg_type0);
RTW_DECL_TABLE_RF_RADIO(rtw8822c_rf_a, A);
RTW_DECL_TABLE_RF_RADIO(rtw8822c_rf_b, B);
RTW_DECL_TABLE_TXPWR_LMT(rtw8822c_txpwr_lmt_type0);
RTW_DECL_TABLE_TXPWR_LMT(rtw8822c_txpwr_lmt_type5);
RTW_DECL_TABLE_DPK(rtw8822c_dpk_afe_no_dpk);
RTW_DECL_TABLE_DPK(rtw8822c_dpk_afe_is_dpk);
RTW_DECL_TABLE_DPK(rtw8822c_dpk_mac_bb);
RTW_DECL_TABLE_PHY_COND(rtw8822c_array_mp_cal_init, rtw_phy_cfg_bb);

static const struct rtw_table_ref refs_8822c[] = {
	{ "mac", RTW_TBL_U32, &rtw8822c_mac_tbl },
	{ "agc", RTW_TBL_U32, &rtw8822c_agc_tbl },
	{ "bb", RTW_TBL_U32, &rtw8822c_bb_tbl },
	{ "bb_pg_type0", RTW_TBL_PG, &rtw8822c_bb_pg_type0_tbl },
	{ "rf_a", RTW_TBL_U32, &rtw8822c_rf_a_tbl },
	{ "rf_b", RTW_TBL_U32, &rtw8822c_rf_b_tbl },
	{ "txpwr_lmt_type0", RTW_TBL_LMT, &rtw8822c_txpwr_lmt_type0_tbl },
	{ "txpwr_lmt_type5", RTW_TBL_LMT, &rtw8822c_txpwr_lmt_type5_tbl },
	{ "dpk_afe_no_dpk", RTW_TBL_U32, &rtw8822c_dpk_afe_no_dpk_tbl },
	{ "dpk_afe_is_dpk", RTW_TBL_U32, &rtw8822c_dpk_afe_is_dpk_tbl },
	{ "dpk_mac_bb", RTW_TBL_U32, &rtw8822c_dpk_mac_bb_tbl },
	{ "array_mp_cal_init", RTW_TBL_U32, &rtw8822c_array_mp_cal_init_tbl },
};

RTW_DECL_TABLE_PHY_COND(rtw8812a_mac, rtw_phy_cfg_mac);
RTW_DECL_TABLE_PHY_COND(rtw8812a_agc, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8812a_agc_diff_lb, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8812a_agc_diff_hb, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8812a_bb, rtw_phy_cfg_bb);
RTW_DECL_TABLE_BB_PG(rtw8812a_bb_pg);
RTW_DECL_TABLE_BB_PG(rtw8812a_bb_pg_rfe3);
RTW_DECL_TABLE_RF_RADIO(rtw8812a_rf_a, A);
RTW_DECL_TABLE_RF_RADIO(rtw8812a_rf_b, B);
RTW_DECL_TABLE_TXPWR_LMT(rtw8812a_txpwr_lmt);

static const struct rtw_table_ref refs_8812a[] = {
	{ "mac", RTW_TBL_U32, &rtw8812a_mac_tbl },
	{ "agc", RTW_TBL_U32, &rtw8812a_agc_tbl },
	{ "agc_diff_lb", RTW_TBL_U32, &rtw8812a_agc_diff_lb_tbl },
	{ "agc_diff_hb", RTW_TBL_U32, &rtw8812a_agc_diff_hb_tbl },
	{ "bb", RTW_TBL_U32, &rtw8812a_bb_tbl },
	{ "bb_pg", RTW_TBL_PG, &rtw8812a_bb_pg_tbl },
	{ "bb_pg_rfe3", RTW_TBL_PG, &rtw8812a_bb_pg_rfe3_tbl },
	{ "rf_a", RTW_TBL_U32, &rtw8812a_rf_a_tbl },
	{ "rf_b", RTW_TBL_U32, &rtw8812a_rf_b_tbl },
	{ "txpwr_lmt", RTW_TBL_LMT, &rtw8812a_txpwr_lmt_tbl },
};

RTW_DECL_TABLE_PHY_COND(rtw8821a_mac, rtw_phy_cfg_mac);
RTW_DECL_TABLE_PHY_COND(rtw8821a_agc, rtw_phy_cfg_agc);
RTW_DECL_TABLE_PHY_COND(rtw8821a_bb, rtw_phy_cfg_bb);
RTW_DECL_TABLE_BB_PG(rtw8821a_bb_pg);
RTW_DECL_TABLE_RF_RADIO(rtw8821a_rf_a, A);
RTW_DECL_TABLE_TXPWR_LMT(rtw8821a_txpwr_lmt);

static const struct rtw_table_ref refs_8821a[] = {
	{ "mac", RTW_TBL_U32, &rtw8821a_mac_tbl },
	{ "agc", RTW_TBL_U32, &rtw8821a_agc_tbl },
	{ "bb", RTW_TBL_U32, &rtw8821a_bb_tbl },
	{ "bb_pg", RTW_TBL_PG, &rtw8821a_bb_pg_tbl },
	{ "rf_a", RTW_TBL_U32, &rtw8821a_rf_a_tbl },
	{ "txpwr_lmt", RTW_TBL_LMT, &rtw8821a_txpwr_lmt_tbl },
};

const struct rtw_table_ref *rtw_table_refs(u8 chip_id, u32 *count)
{
	switch (chip_id) {
#define RTW_REFS(id, list) \
	case id: *count = ARRAY_SIZE(list); return list
	RTW_REFS(RTW_CHIP_TYPE_8821C, refs_8821c);
	RTW_REFS(RTW_CHIP_TYPE_8822B, refs_8822b);
	RTW_REFS(RTW_CHIP_TYPE_8822C, refs_8822c);
	RTW_REFS(RTW_CHIP_TYPE_8812A, refs_8812a);
	RTW_REFS(RTW_CHIP_TYPE_8821A, refs_8821a);
	default:
		*count = 0;
		return NULL;
	}
}
