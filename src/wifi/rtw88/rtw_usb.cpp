// SPDX-License-Identifier: BSD-3-Clause
/* Copyright(c) 2018-2019  Realtek Corporation
 */
/* Modificado para AnyLink 360: portado de rtw88 (usb.c, commit f1dd7c3a5b87) a C++03,
 * consola big-endian y un solo hilo, sin mac80211. De la doble licencia del
 * original se usa BSD-3-Clause; ver third_party/licenses/BSD-3-Clause-rtw88.txt.
 */

#include "rtw_usb.h"
#include "rtw_tx.h"
#include "rtw_rx.h"
#include "rtw_fw.h"
#include "rtw_reg.h"
#include "rtw_phy.h"
#include "rtw_mac.h"

bool rtw_io_dead(struct rtw_dev *rtwdev)
{
	return rtwdev->hci.dead || rtwdev->hci.io->gone(rtwdev->hci.io_ctx);
}

void rtw_pump_c2h(struct rtw_dev *rtwdev)
{
	rtwdev->hci.io->pump_c2h(rtwdev->hci.io_ctx);
}

static bool rtw_usb_control(struct rtw_dev *rtwdev, bool in, u32 addr, u8 *buf,
			    u32 len)
{
	struct rtw_hci *hci = &rtwdev->hci;

	if (rtw_io_dead(rtwdev))
		return false;
	if (hci->io->control(hci->io_ctx, in, (u16)addr, buf, (u16)len)) {
		hci->errors = 0;
		return true;
	}
	if (!hci->io->gone(hci->io_ctx)) {
		if (hci->errors < 4)
			rtw_err(rtwdev, "%s registro 0x%x fallido",
				in ? "leer" : "escribir", addr);
		if (++hci->errors >= RTW_USB_MAX_ERRORS) {
			rtw_err(rtwdev, "el adaptador no contesta: se abandona");
			hci->dead = true;
		}
	}
	return false;
}

/* There are three sections:
 * 1. on (0x00~0xFF; 0x1000~0x10FF): this section is always powered on
 * 2. off (< 0xFE00, excluding "on" section): this section could be
 *    powered off
 * 3. local (>= 0xFE00): usb specific registers section
 */
static void rtw_usb_reg_sec(struct rtw_dev *rtwdev, u32 addr, u8 *data)
{
	if (rtwdev->chip->id != RTW_CHIP_TYPE_8822C &&
	    rtwdev->chip->id != RTW_CHIP_TYPE_8822B &&
	    rtwdev->chip->id != RTW_CHIP_TYPE_8821C)
		return;

	if (addr <= 0xff || (addr >= 0x1000 && addr <= 0x10ff))
		rtw_usb_control(rtwdev, false, 0x4e0, data, 1);
}

/* Los registros viajan en little-endian: se arman byte a byte. */
static u32 rtw_usb_read(struct rtw_dev *rtwdev, u32 addr, u32 len)
{
	u8 data[4] = {0};

	/* un fallo se lee como 0, igual que un bufer sin rellenar */
	if (!rtw_usb_control(rtwdev, true, addr, data, len))
		memset(data, 0, sizeof(data));
	rtw_usb_reg_sec(rtwdev, addr, data);

	return data[0] | ((u32)data[1] << 8) | ((u32)data[2] << 16) | ((u32)data[3] << 24);
}

static void rtw_usb_write(struct rtw_dev *rtwdev, u32 addr, u32 val, u32 len)
{
	u8 data[4];

	data[0] = (u8)val;
	data[1] = (u8)(val >> 8);
	data[2] = (u8)(val >> 16);
	data[3] = (u8)(val >> 24);

	rtw_usb_control(rtwdev, false, addr, data, len);
	rtw_usb_reg_sec(rtwdev, addr, data);
}

u8 rtw_read8(struct rtw_dev *rtwdev, u32 addr)
{
	return (u8)rtw_usb_read(rtwdev, addr, 1);
}

u16 rtw_read16(struct rtw_dev *rtwdev, u32 addr)
{
	return (u16)rtw_usb_read(rtwdev, addr, 2);
}

u32 rtw_read32(struct rtw_dev *rtwdev, u32 addr)
{
	return rtw_usb_read(rtwdev, addr, 4);
}

void rtw_write8(struct rtw_dev *rtwdev, u32 addr, u8 val)
{
	rtw_usb_write(rtwdev, addr, val, 1);
}

void rtw_write16(struct rtw_dev *rtwdev, u32 addr, u16 val)
{
	rtw_usb_write(rtwdev, addr, val, 2);
}

void rtw_write32(struct rtw_dev *rtwdev, u32 addr, u32 val)
{
	rtw_usb_write(rtwdev, addr, val, 4);
}

void rtw_hci_write_firmware_page(struct rtw_dev *rtwdev, u32 page,
				 const u8 *data, u32 size)
{
	u32 addr = FW_START_ADDR_LEGACY;
	u8 buf[196];
	u32 n;

	rtw_write32_mask(rtwdev, REG_MCUFW_CTRL, BIT_ROM_PGE, page);

	while (size > 0) {
		if (size >= sizeof(buf))
			n = sizeof(buf);
		else if (size >= 8)
			n = 8;
		else
			n = 1;

		memcpy(buf, data, n);
		if (!rtw_usb_control(rtwdev, false, addr, buf, n))
			break;

		addr += n;
		data += n;
		size -= n;
	}
}

static u8 dma_mapping_to_ep(u32 dma_mapping)
{
	switch (dma_mapping) {
	case RTW_DMA_MAPPING_HIGH:
		return 0;
	case RTW_DMA_MAPPING_NORMAL:
		return 1;
	case RTW_DMA_MAPPING_LOW:
		return 2;
	case RTW_DMA_MAPPING_EXTRA:
		return 3;
	default:
		return RTW_USB_NO_EP;
	}
}

bool rtw_usb_init(struct rtw_dev *rtwdev, const struct rtw_usb_io *io, void *ctx,
		  u8 bulkout_num)
{
	struct rtw_hci *hci = &rtwdev->hci;
	const struct rtw_rqpn *rqpn;
	u8 *map = hci->qsel_to_ep;

	hci->io = io;
	hci->io_ctx = ctx;
	hci->rpwm_addr = 0xfe58;
	hci->cpwm_addr = 0xfe57;
	hci->bulkout_num = bulkout_num;
	hci->errors = 0;
	hci->dead = false;

	if (bulkout_num < 1 || bulkout_num > RTW_USB_EP_MAX) {
		rtw_err(rtwdev, "numero de salidas bulk no valido: %d", bulkout_num);
		return false;
	}

	rqpn = &rtwdev->chip->rqpn_table[bulkout_num];

	memset(map, RTW_USB_NO_EP, sizeof(hci->qsel_to_ep));
	map[TX_DESC_QSEL_TID0] = dma_mapping_to_ep(rqpn->dma_map_be);
	map[TX_DESC_QSEL_TID1] = dma_mapping_to_ep(rqpn->dma_map_bk);
	map[TX_DESC_QSEL_TID2] = dma_mapping_to_ep(rqpn->dma_map_bk);
	map[TX_DESC_QSEL_TID3] = dma_mapping_to_ep(rqpn->dma_map_be);
	map[TX_DESC_QSEL_TID4] = dma_mapping_to_ep(rqpn->dma_map_vi);
	map[TX_DESC_QSEL_TID5] = dma_mapping_to_ep(rqpn->dma_map_vi);
	map[TX_DESC_QSEL_TID6] = dma_mapping_to_ep(rqpn->dma_map_vo);
	map[TX_DESC_QSEL_TID7] = dma_mapping_to_ep(rqpn->dma_map_vo);
	map[TX_DESC_QSEL_BEACON] = dma_mapping_to_ep(rqpn->dma_map_hi);
	map[TX_DESC_QSEL_HIGH] = dma_mapping_to_ep(rqpn->dma_map_hi);
	map[TX_DESC_QSEL_MGMT] = dma_mapping_to_ep(rqpn->dma_map_mg);
	map[TX_DESC_QSEL_H2C] = dma_mapping_to_ep(rqpn->dma_map_hi);

	return true;
}

bool rtw_usb_tx(struct rtw_dev *rtwdev, struct rtw_tx_pkt_info *pkt_info,
		const u8 *data)
{
	struct rtw_hci *hci = &rtwdev->hci;
	const u32 desc_sz = rtwdev->chip->tx_pkt_desc_sz;
	u32 len = pkt_info->tx_pkt_size;
	__le32 desc[16];
	struct rtw_tx_desc *tx_desc = (struct rtw_tx_desc *)desc;
	u8 ep;

	if (rtw_io_dead(rtwdev) || pkt_info->qsel >= sizeof(hci->qsel_to_ep))
		return false;
	ep = hci->qsel_to_ep[pkt_info->qsel];
	if (ep >= hci->bulkout_num)
		return false;

	/* Linux cierra con un paquete vacio las transferencias multiplo de 512.
	 * Aqui se manda un byte mas, como ya hace rtw88 con el firmware: en datos
	 * queda detras del paquete IP y lo cubre el MIC.
	 */
	if ((desc_sz + len) % RTW_USB_BULK_SZ == 0)
		pkt_info->tx_pkt_size++;

	memset(desc, 0, sizeof(desc));
	rtw_tx_fill_tx_desc(rtwdev, pkt_info, tx_desc);
	rtw_tx_fill_txdesc_checksum(rtwdev, pkt_info, tx_desc);

	return hci->io->bulk_out(hci->io_ctx, ep, (const u8 *)desc, desc_sz,
				 data, len, pkt_info->tx_pkt_size - len);
}

int rtw_hci_write_data_rsvd_page(struct rtw_dev *rtwdev, u8 *buf, u32 size)
{
	struct rtw_tx_pkt_info pkt_info = {0};

	pkt_info.tx_pkt_size = size;
	pkt_info.qsel = TX_DESC_QSEL_BEACON;
	pkt_info.offset = rtwdev->chip->tx_pkt_desc_sz;
	pkt_info.ls = true;

	return rtw_usb_tx(rtwdev, &pkt_info, buf) ? 0 : -EIO;
}

int rtw_hci_write_data_h2c(struct rtw_dev *rtwdev, u8 *buf, u32 size)
{
	struct rtw_tx_pkt_info pkt_info = {0};

	pkt_info.tx_pkt_size = size;
	pkt_info.qsel = TX_DESC_QSEL_H2C;

	return rtw_usb_tx(rtwdev, &pkt_info, buf) ? 0 : -EIO;
}

/* La consola solo tiene USB 2.0 de alta velocidad. */
void rtw_hci_interface_cfg(struct rtw_dev *rtwdev)
{
	u8 rxdma = BIT_DMA_BURST_CNT | BIT_DMA_MODE;

	u8p_replace_bits(&rxdma, BIT_DMA_BURST_SIZE_512, BIT_DMA_BURST_SIZE);

	rtw_write8(rtwdev, REG_RXDMA_MODE, rxdma);
	rtw_write16_set(rtwdev, REG_TXDMA_OFFSET_CHK, BIT_DROP_DATA_EN);
}

void rtw_hci_dynamic_rx_agg(struct rtw_dev *rtwdev, bool enable)
{
	bool v1 = rtwdev->chip->id != RTW_CHIP_TYPE_8821A &&
		  rtwdev->chip->id != RTW_CHIP_TYPE_8812A;
	u8 size = enable ? RTW_USB_RX_AGG_PAGES : 0x0;
	u8 timeout = enable ? 0x20 : 0x1;
	u16 val16;

	if (v1) {
		rtw_write8_set(rtwdev, REG_TXDMA_PQ_MAP, BIT_RXDMA_AGG_EN);
		rtw_write8_clr(rtwdev, REG_RXDMA_AGG_PG_TH + 3, BIT(7));
	}

	val16 = u32_encode_bits(size, BIT_RXDMA_AGG_PG_TH) |
		u32_encode_bits(timeout, BIT_DMA_AGG_TO_V1);

	rtw_write16(rtwdev, REG_RXDMA_AGG_PG_TH, val16);
	if (!v1)
		rtw_write8_set(rtwdev, REG_TXDMA_PQ_MAP, BIT_RXDMA_AGG_EN);
}


#define USB_REG_PAGE	0xf4
#define USB_PHY_PAGE0	0x9b
#define USB_PHY_PAGE1	0xbb

static void rtw_usb2_phy_write(struct rtw_dev *rtwdev, u8 addr, u16 data)
{
	rtw_write8(rtwdev, REG_USB2_PHY_DAT, (u8)data);
	rtw_write8(rtwdev, REG_USB2_PHY_ADR, addr);
	rtw_write8(rtwdev, REG_USB2_PHY_CMD, BIT_USB2_PHY_CMD_TRG);
}

static void rtw_usb3_phy_write(struct rtw_dev *rtwdev, u8 addr, u16 data)
{
	rtw_write8(rtwdev, REG_USB3_PHY_DAT_L, data & 0xff);
	rtw_write8(rtwdev, REG_USB3_PHY_DAT_H, data >> 8);
	rtw_write8(rtwdev, REG_USB3_PHY_ADR, addr | BIT_USB3_PHY_ADR_WR);
}

static void rtw_usb_phy_cfg_one(struct rtw_dev *rtwdev,
				const struct rtw_intf_phy_para *para, bool usb3)
{
	u16 offset;

	if (!para)
		return;

	for ( ; para->offset != 0xffff; para++) {
		if (!(para->cut_mask & BIT(rtwdev->hal.cut_version)))
			continue;

		offset = para->offset;

		if (para->ip_sel == RTW_IP_SEL_MAC) {
			rtw_write8(rtwdev, offset, para->value);
		} else if (usb3) {
			rtw_usb3_phy_write(rtwdev, offset & 0xff, para->value);
		} else {
			rtw_usb2_phy_write(rtwdev, USB_REG_PAGE,
					   offset > 0x100 ? USB_PHY_PAGE1 : USB_PHY_PAGE0);
			rtw_usb2_phy_write(rtwdev, offset & 0xff, para->value);
		}
	}
}

void rtw_usb_phy_cfg(struct rtw_dev *rtwdev)
{
	if (!rtwdev->chip->intf_table)
		return;

	rtw_usb_phy_cfg_one(rtwdev, rtwdev->chip->intf_table->usb2_para, false);
	rtw_usb_phy_cfg_one(rtwdev, rtwdev->chip->intf_table->usb3_para, true);
}

void rtw_usb_rx_buffer(struct rtw_dev *rtwdev, u8 *buf, u32 len, bool c2h_only,
		       rtw_usb_rx_fn rx, void *ctx)
{
	const u32 desc_sz = rtwdev->chip->rx_pkt_desc_sz;
	struct rtw_rx_pkt_stat stat;
	u32 pos = 0;

	while (pos + desc_sz < len) {
		u8 *desc = buf + pos;
		struct rtw_rx_desc *rx_desc = (struct rtw_rx_desc *)desc;
		u32 offset, total;

		/* solo se toca el PHY status si la trama cabe entera */
		offset = desc_sz + le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_DRV_INFO_SIZE) * 8 +
			 le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_SHIFT);
		total = offset + le32_get_bits(rx_desc->w0, RTW_RX_DESC_W0_PKT_LEN);
		if (total > len - pos)
			break;

		if (c2h_only) {
			if (le32_get_bits(rx_desc->w2, RTW_RX_DESC_W2_C2H) && offset < total &&
			    desc[offset] == C2H_BT_MP_INFO) {
				rtw_fw_c2h_cmd_handle(rtwdev, desc + offset, total - offset);
				desc[offset] = 0;	/* ya atendido; 0xff es C2H_HALMAC */
			}
		} else {
			if (rtw_rx_query_rx_desc(rtwdev, desc, desc + desc_sz, &stat))
				break;
			if (!stat.is_c2h)
				rx(ctx, &stat, desc + offset);
			else if (desc[offset] != 0)
				rtw_fw_c2h_cmd_handle(rtwdev, desc + offset, total - offset);
		}

		pos += round_up(total, 8);
	}
}
