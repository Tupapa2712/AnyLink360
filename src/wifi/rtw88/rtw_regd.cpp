// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (regd.c, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#include "rtw_compat.h"
#include "rtw_main.h"

#include "rtw_phy.h"

u8 rtw_regd_get(struct rtw_dev *rtwdev)
{
	struct rtw_hal *hal = &rtwdev->hal;
	u8 band = hal->current_band_type;

	return band == RTW_BAND_2G ?
	       rtwdev->regd.txpwr_regd_2g :
	       rtwdev->regd.txpwr_regd_5g;
}

bool rtw_regd_srrc(struct rtw_dev *rtwdev)
{
	return rtwdev->regd.txpwr_regd_5g == RTW_REGD_CN;
}

bool rtw_regd_has_alt(u8 regd, u8 *regd_alt)
{
	switch (regd) {
	case RTW_REGD_IC:
	case RTW_REGD_CHILE:
	case RTW_REGD_MEXICO:
		*regd_alt = RTW_REGD_FCC;
		return true;
	case RTW_REGD_KCC:
	case RTW_REGD_ACMA:
	case RTW_REGD_UKRAINE:
	case RTW_REGD_CN:
	case RTW_REGD_QATAR:
	case RTW_REGD_UK:
		*regd_alt = RTW_REGD_ETSI;
		return true;
	default:
		return false;
	}
}
