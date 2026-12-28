/* SPDX-License-Identifier: BSD-3-Clause */
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (hci.h, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#ifndef	__RTW_HCI_H__
#define __RTW_HCI_H__

void rtw_write8_set(struct rtw_dev *rtwdev, u32 addr, u8 bit);

void rtw_write16_set(struct rtw_dev *rtwdev, u32 addr, u16 bit);

void rtw_write32_set(struct rtw_dev *rtwdev, u32 addr, u32 bit);

void rtw_write8_clr(struct rtw_dev *rtwdev, u32 addr, u8 bit);

void rtw_write16_clr(struct rtw_dev *rtwdev, u32 addr, u16 bit);

void rtw_write32_clr(struct rtw_dev *rtwdev, u32 addr, u32 bit);

u32
rtw_read_rf(struct rtw_dev *rtwdev, u32 rf_path,
	    u32 addr, u32 mask);

void
rtw_write_rf(struct rtw_dev *rtwdev, u32 rf_path,
	     u32 addr, u32 mask, u32 data);

u32
rtw_read32_mask(struct rtw_dev *rtwdev, u32 addr, u32 mask);

u16
rtw_read16_mask(struct rtw_dev *rtwdev, u32 addr, u32 mask);

u8
rtw_read8_mask(struct rtw_dev *rtwdev, u32 addr, u32 mask);

void
rtw_write32_mask(struct rtw_dev *rtwdev, u32 addr, u32 mask, u32 data);

void
rtw_write8_mask(struct rtw_dev *rtwdev, u32 addr, u32 mask, u8 data);

u8 rtw_read8(struct rtw_dev *rtwdev, u32 addr);
u16 rtw_read16(struct rtw_dev *rtwdev, u32 addr);
u32 rtw_read32(struct rtw_dev *rtwdev, u32 addr);
void rtw_write8(struct rtw_dev *rtwdev, u32 addr, u8 val);
void rtw_write16(struct rtw_dev *rtwdev, u32 addr, u16 val);
void rtw_write32(struct rtw_dev *rtwdev, u32 addr, u32 val);
void rtw_hci_interface_cfg(struct rtw_dev *rtwdev);
void rtw_hci_dynamic_rx_agg(struct rtw_dev *rtwdev, bool enable);
void rtw_hci_write_firmware_page(struct rtw_dev *rtwdev, u32 page,
				 const u8 *data, u32 size);
int rtw_hci_write_data_rsvd_page(struct rtw_dev *rtwdev, u8 *buf, u32 size);
int rtw_hci_write_data_h2c(struct rtw_dev *rtwdev, u8 *buf, u32 size);

#endif
