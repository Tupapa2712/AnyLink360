// SPDX-License-Identifier: BSD-3-Clause-Clear
/*
 * Copyright (C) 2016 Felix Fietkau <nbd@nbd.name>
 * Copyright (C) 2018 Lorenzo Bianconi <lorenzo.bianconi83@gmail.com>
 */
/* Modificado para AnyLink 360: ver mt76x2.h. Sale de mt76x2/usb_init.c,
 * mt76x2/usb_mcu.c, mt76x2/usb_mac.c, mt76x2/init.c, mt76x2/mcu.c, mt76x02_mcu.c,
 * mt76x02_usb_mcu.c y mt76x02_usb_core.c.
 */

#include "mt76x2.h"

#include <stdio.h>

static const u32 MT_USB_U3DMA_CFG = 0x9018 | MT_VEND_TYPE_CFG;
static const u32 MT_USB_BULK_EN = MT_BIT(22) | MT_BIT(23);
static const u32 MT_WPDMA_GLO_CFG = 0x0208;
static const u32 MT_WPDMA_BUSY = MT_BIT(1) | MT_BIT(3);
static const u32 MT_WLAN_FUN_CTRL = 0x0080;
static const u32 MT_MCU_CLOCK_CTL = 0x0708;
static const u32 MT_MCU_COM_REG0 = 0x0730;
static const u32 MT_MCU_SEMAPHORE_03 = 0x07bc;
static const u32 MT_FCE_PSE_CTRL = 0x0800;
static const u32 MT_MAC_CSR0 = 0x1000;
static const u32 MT_MAC_SYS_CTRL = 0x1004;
static const u32 MT_XIFS_TIME_CFG = 0x1100;
static const u32 MT_MAC_STATUS = 0x1200;
static const u32 MT_TXOP_CTRL_CFG = 0x1340;
static const u32 MT_TX_RTS_CFG = 0x1344;
static const u32 MT_RX_FILTR_CFG = 0x1400;
static const u32 MT_TXOP_HLDR_ET = 0x1608;
static const u32 MT_BBP_CORE_4 = 0x2010;
static const u32 MT_BBP_IBI_12 = 0x2130;

static const u32 MT_PATCH_HEADER = 30, MT_FW_HEADER = 32;
static const u32 MT_PATCH_CHUNK = 2048 - 8;
static const u32 MT_FW_CHUNK = 4096;		/* el original, 14584: aqui el buffer es menor */

/* --- Registros ------------------------------------------------------------- */

static u8 write_req(u32 addr) { return (addr & MT_VEND_TYPE_CFG) != 0 ? MT_VEND_WRITE_CFG : MT_VEND_MULTI_WRITE; }

u32 mt76x2_rr(mt76x2_dev* dev, u32 addr)
{
	const u8 req = (addr & MT_VEND_TYPE_EEPROM) != 0 ? MT_VEND_READ_EEPROM
		     : (addr & MT_VEND_TYPE_CFG) != 0 ? MT_VEND_READ_CFG : MT_VEND_MULTI_READ;

	return mt76u_read(&dev->bus, req, MT_USB_TYPE_VENDOR, addr & ~(MT_VEND_TYPE_EEPROM | MT_VEND_TYPE_CFG));
}

void mt76x2_wr(mt76x2_dev* dev, u32 addr, u32 val)
{
	mt76u_write(&dev->bus, write_req(addr), MT_USB_TYPE_VENDOR, addr & ~MT_VEND_TYPE_CFG, val);
}

void mt76x2_rmw(mt76x2_dev* dev, u32 addr, u32 mask, u32 val)
{
	const u32 old = mt76x2_rr(dev, addr);

	if (!mt76_dead(&dev->bus))
		mt76x2_wr(dev, addr, (old & ~mask) | val);
}

void mt76x2_field(mt76x2_dev* dev, u32 addr, u32 mask, u32 val) { mt76x2_rmw(dev, addr, mask, MT_PREP(mask, val)); }
void mt76x2_set(mt76x2_dev* dev, u32 addr, u32 bits) { mt76x2_rmw(dev, addr, 0, bits); }
void mt76x2_clear(mt76x2_dev* dev, u32 addr, u32 bits) { mt76x2_rmw(dev, addr, bits, 0); }

void mt76x2_wr_copy(mt76x2_dev* dev, u32 addr, const u8* data, u32 len)
{
	u8 b[32];

	for (u32 i = 0; i < len; i += sizeof(b)) {
		const u32 n = len - i < sizeof(b) ? len - i : sizeof(b);
		memcpy(b, data + i, n);
		if (!mt76u_vendor_request(&dev->bus, MT_VEND_MULTI_WRITE, MT_USB_TYPE_VENDOR, 0,
					  static_cast<u16>(addr + i), b, static_cast<u16>(n)))
			break;
	}
	memset(b, 0, sizeof(b));	/* puede haber llevado una clave */
}

bool mt76x2_poll(mt76x2_dev* dev, u32 addr, u32 mask, u32 val, u32 ms)
{
	const u32 start = mt76_now(&dev->bus);

	for (;;) {
		const u32 cur = mt76x2_rr(dev, addr);
		if (mt76_dead(&dev->bus))
			return false;
		if ((cur & mask) == val)
			return true;
		if (mt76_now(&dev->bus) - start > ms)
			return false;
		mt76_msleep(&dev->bus, 1);
	}
}

static bool wait_for_mac(mt76x2_dev* dev)
{
	const u32 start = mt76_now(&dev->bus);

	while (!mt76_dead(&dev->bus) && mt76_now(&dev->bus) - start < 2500) {
		const u32 v = mt76x2_rr(dev, MT_MAC_CSR0);
		if (v != 0 && v != 0xffffffff)
			return true;
		mt76_msleep(&dev->bus, 5);
	}
	return false;
}

/* --- Ordenes al MCU --------------------------------------------------------- */

static int wait_resp(mt76x2_dev* dev, u8 seq)
{
	u8 b[256];

	for (u32 i = 0; i < 5 && !mt76_dead(&dev->bus); i++) {
		const int len = dev->bus.io.read_cmd(dev->bus.io.user, b, sizeof(b), 300);
		if (len < 4)
			continue;
		const u32 rxfce = WbLe32(b);
		if (((rxfce >> 16) & 0xf) == seq && ((rxfce >> 20) & 0xf) == 0)	/* EVT_CMD_DONE */
			return 0;
	}
	return MT_ETIMEDOUT;
}

int mt76x2_mcu_send(mt76x2_dev* dev, u8 cmd, const u8* data, u32 len, bool wait)
{
	u8 head[4];
	u8 seq = 0;

	if (mt76_dead(&dev->bus))
		return MT_EIO;
	if (wait) {
		dev->seq = static_cast<u8>((dev->seq + 1) & 0xf);
		if (dev->seq == 0)
			dev->seq = 1;
		seq = dev->seq;
	}
	const u32 round = (len + 3) & ~3ul;
	/* CPU_TX_PORT, tipo CMD */
	WbPutLe32(head, round | (static_cast<u32>(seq) << 16) | (static_cast<u32>(cmd) << 20) | (2ul << 27) |
			MT_BIT(30));
	int ret = MT_EIO;
	if (mt76u_bulk_msg(&dev->bus, MT_EP_OUT_INBAND_CMD, head, 4, data, len, round + 4 - len) &&
	    dev->bus.io.bulk_idle(dev->bus.io.user, 500))
		ret = wait ? wait_resp(dev, seq) : 0;
	if (ret != 0 && !mt76_dead(&dev->bus)) {
		mt76_log(&dev->bus, true, "El firmware no responde a la orden %u.", static_cast<unsigned>(cmd));
		dev->bus.dead = true;
	}
	return ret;
}

static int mcu_send2(mt76x2_dev* dev, u8 cmd, u32 a, u32 b, bool wait)
{
	u8 msg[8];

	WbPutLe32(msg, a);
	WbPutLe32(msg + 4, b);
	return mt76x2_mcu_send(dev, cmd, msg, 8, wait);
}

enum { CMD_FUN_SET_OP = 1, CMD_LOAD_CR = 2, CMD_INIT_GAIN_OP = 3, CMD_POWER_SAVING_OP = 20,
       CMD_SWITCH_CHANNEL_OP = 30, CMD_CALIBRATION_OP = 31 };

int mt76x2_mcu_calibrate(mt76x2_dev* dev, u32 id, u32 param)
{
	return mcu_send2(dev, CMD_CALIBRATION_OP, id, param, true);
}

int mt76x2_mcu_load_cr(mt76x2_dev* dev)
{
	/* MT_RF_BBP_CR, temperatura 0, canal 0 */
	return mcu_send2(dev, CMD_LOAD_CR, 2,
			 MT_BIT(31) | (mt76x2_ee(dev, 0x034) >> 8) | ((mt76x2_ee(dev, 0x036) & 0xfful) << 8), true);
}

int mt76x2_mcu_set_channel(mt76x2_dev* dev, u8 channel, u8 bw, u8 bw_index, bool scan)
{
	u8 msg[8];

	memset(msg, 0, sizeof(msg));
	msg[0] = channel;
	msg[1] = scan;
	msg[2] = bw;
	WbPutLe16(msg + 4, 0x202);		/* dos cadenas en los dos sentidos */
	/* primero sin decir cual es el canal secundario */
	mt76x2_mcu_send(dev, CMD_SWITCH_CHANNEL_OP, msg, 8, true);
	mt76_msleep(&dev->bus, 5);
	msg[6] = static_cast<u8>(0xe0 + bw_index);
	return mt76x2_mcu_send(dev, CMD_SWITCH_CHANNEL_OP, msg, 8, true);
}

int mt76x2_mcu_init_gain(mt76x2_dev* dev, u8 channel)
{
	return mcu_send2(dev, CMD_INIT_GAIN_OP, channel | MT_BIT(31), dev->mcu_gain, true);
}

int mt76x2_mcu_tssi_comp(mt76x2_dev* dev, u8 pa_mode, u8 cal_mode, const mt76x2_power_info* txp)
{
	u8 msg[12];

	memset(msg, 0, sizeof(msg));
	WbPutLe32(msg, MCU_CAL_TSSI_COMP);
	msg[4] = pa_mode;
	msg[5] = cal_mode;
	if (txp) {
		msg[8] = static_cast<u8>(txp->chain[0].tssi_slope);
		msg[9] = static_cast<u8>(txp->chain[1].tssi_slope);
		msg[10] = static_cast<u8>(txp->chain[0].tssi_offset);
		msg[11] = static_cast<u8>(txp->chain[1].tssi_offset);
	}
	return mt76x2_mcu_send(dev, CMD_CALIBRATION_OP, msg, 12, true);
}

/* --- Firmware ---------------------------------------------------------------- */

const char* mt76x2_check_firmware(const mt76x2_fw* fw)
{
	if (fw->patch_len <= MT_PATCH_HEADER)
		return "el parche esta incompleto";
	if (fw->ram_len < MT_FW_HEADER)
		return "el firmware esta incompleto";
	const u32 ilm = WbLe32(fw->ram), dlm = WbLe32(fw->ram + 4);
	if (ilm == 0 || ilm > fw->ram_len || dlm > fw->ram_len || MT_FW_HEADER + ilm + dlm != fw->ram_len)
		return "el firmware no es valido";
	return NULL;
}

static bool single_wr(mt76x2_dev* dev, u16 offset, u32 val)
{
	return mt76u_vendor_request(&dev->bus, MT_VEND_WRITE_FCE, MT_USB_TYPE_VENDOR, static_cast<u16>(val), offset,
				    NULL, 0) &&
	       mt76u_vendor_request(&dev->bus, MT_VEND_WRITE_FCE, MT_USB_TYPE_VENDOR, static_cast<u16>(val >> 16),
				    static_cast<u16>(offset + 2), NULL, 0);
}

static bool fw_send_data(mt76x2_dev* dev, const u8* data, u32 len, u32 chunk, u32 dst)
{
	while (len != 0) {
		const u32 n = len < chunk ? len : chunk;
		const u32 round = (n + 3) & ~3ul;
		u8 head[4];

		WbPutLe32(head, n | (2ul << 27) | MT_BIT(30));
		if (!single_wr(dev, 0x0230, dst) || !single_wr(dev, 0x0234, round << 16) ||
		    !mt76u_bulk_msg(&dev->bus, MT_EP_OUT_INBAND_CMD, head, 4, data, n, round + 4 - n) ||
		    !dev->bus.io.bulk_idle(dev->bus.io.user, 1000))
			return false;
		mt76x2_wr(dev, 0x09a8, mt76x2_rr(dev, 0x09a8) + 1);	/* FCE_CPU_DESC_IDX */
		mt76_msleep(&dev->bus, 5);
		data += n;
		dst += n;
		len -= n;
	}
	return !mt76_dead(&dev->bus);
}

static bool dev_mode(mt76x2_dev* dev, u16 value)
{
	return mt76u_vendor_request(&dev->bus, MT_VEND_DEV_MODE, MT_USB_TYPE_VENDOR, value, 0, NULL, 0);
}

static void fw_prepare(mt76x2_dev* dev)
{
	mt76x2_wr(dev, MT_USB_U3DMA_CFG, MT_USB_BULK_EN | 0x20);
	mt76x2_wr(dev, MT_FCE_PSE_CTRL, 1);
	mt76x2_wr(dev, 0x09a0, 0x400230);	/* TX_CPU_FROM_FCE_BASE_PTR */
	mt76x2_wr(dev, 0x09a4, 1);		/* TX_CPU_FROM_FCE_MAX_COUNT */
	mt76x2_wr(dev, 0x09c4, 0x44);		/* FCE_PDMA_GLOBAL_CONF */
	mt76x2_wr(dev, 0x0a6c, 3);		/* FCE_SKIP_FS */
}

static const char* load_rom_patch(mt76x2_dev* dev, const mt76x2_fw* fw)
{
	static const u8 enable[11] = { 0x6f, 0xfc, 0x08, 0x01, 0x20, 0x04, 0x00, 0x00, 0x00, 0x09, 0x00 };
	static const u8 reset_wmt[8] = { 0x6f, 0xfc, 0x05, 0x01, 0x07, 0x01, 0x00, 0x04 };
	const bool e3 = mt76x2_rev(dev) >= MT76X2_REV_E3;
	const u32 reg = e3 ? MT_MCU_CLOCK_CTL : MT_MCU_COM_REG0;
	const u32 mask = e3 ? MT_BIT(0) : MT_BIT(1);
	/* los que traen Bluetooth comparten el parche con el */
	const bool rom_protect = mt76x2_chip(dev) != 0x7612;
	const char* why = NULL;
	u8 b[11];

	if (rom_protect && !mt76x2_poll(dev, MT_MCU_SEMAPHORE_03, 1, 1, 600))
		return "el semaforo del parche no queda libre";
	if (rom_protect && (mt76x2_rr(dev, reg) & mask) != 0 && !mt76_dead(&dev->bus)) {
		mt76x2_wr(dev, MT_MCU_SEMAPHORE_03, 1);	/* el original no lo suelta aqui */
		return NULL;
	}
	mt76x2_wr(dev, MT_USB_U3DMA_CFG, MT_USB_BULK_EN | 0x20);
	dev_mode(dev, 1);
	mt76_msleep(&dev->bus, 5);
	fw_prepare(dev);
	if (!fw_send_data(dev, fw->patch + MT_PATCH_HEADER, fw->patch_len - MT_PATCH_HEADER, MT_PATCH_CHUNK, 0x90000)) {
		why = "el parche no se pudo enviar";
	} else {
		memcpy(b, enable, sizeof(enable));
		mt76u_vendor_request(&dev->bus, MT_VEND_DEV_MODE, MT_USB_TYPE_CLASS, 0x12, 0, b, sizeof(enable));
		memcpy(b, reset_wmt, sizeof(reset_wmt));
		mt76u_vendor_request(&dev->bus, MT_VEND_DEV_MODE, MT_USB_TYPE_CLASS, 0x12, 0, b, sizeof(reset_wmt));
		mt76_msleep(&dev->bus, 20);
		if (!mt76x2_poll(dev, reg, mask, mask, 100))
			why = "el parche no arranca";
	}
	if (rom_protect)
		mt76x2_wr(dev, MT_MCU_SEMAPHORE_03, 1);
	return why;
}

static const char* load_firmware(mt76x2_dev* dev, const mt76x2_fw* fw)
{
	const u32 ilm = WbLe32(fw->ram), dlm = WbLe32(fw->ram + 4);
	const u32 ver = WbLe16(fw->ram + 10);

	_snprintf(dev->fw_ver, sizeof(dev->fw_ver) - 1, "%u.%u.%02u", static_cast<unsigned>(ver >> 12),
		  static_cast<unsigned>((ver >> 8) & 0xf), static_cast<unsigned>(ver & 0xf));
	dev_mode(dev, 1);
	mt76_msleep(&dev->bus, 5);
	fw_prepare(dev);
	if (!fw_send_data(dev, fw->ram + MT_FW_HEADER, ilm, MT_FW_CHUNK, 0x80000) ||
	    !fw_send_data(dev, fw->ram + MT_FW_HEADER + ilm, dlm, MT_FW_CHUNK,
			  0x110000 + (mt76x2_rev(dev) >= MT76X2_REV_E3 ? 0x800 : 0)))
		return "el firmware no se pudo enviar";
	dev_mode(dev, 0x12);			/* load_ivb */
	if (!mt76x2_poll(dev, MT_MCU_COM_REG0, 1, 1, 100))
		return "el firmware no arranca";
	mt76x2_set(dev, MT_MCU_COM_REG0, MT_BIT(1));
	mt76x2_wr(dev, MT_FCE_PSE_CTRL, 1);
	return NULL;
}

/* --- Encendido ---------------------------------------------------------------- */

static u32 cfg(u32 addr) { return addr | MT_VEND_TYPE_CFG; }

static void reset_wlan(mt76x2_dev* dev)
{
	u32 val = mt76x2_rr(dev, MT_WLAN_FUN_CTRL) & ~MT_BIT(5);

	if (mt76_dead(&dev->bus))
		return;
	if ((val & MT_BIT(0)) != 0) {
		mt76x2_wr(dev, MT_WLAN_FUN_CTRL, val | MT_BIT(2));
		mt76_udelay(&dev->bus, 20);
		val &= ~MT_BIT(2);
	}
	mt76x2_wr(dev, MT_WLAN_FUN_CTRL, val);
	mt76_udelay(&dev->bus, 20);
	mt76x2_set(dev, MT_WLAN_FUN_CTRL, MT_BIT(0) | MT_BIT(1));
	mt76_udelay(&dev->bus, 20);
}

static void power_on_rf(mt76x2_dev* dev, u32 unit)
{
	const u32 shift = unit ? 8 : 0;

	mt76x2_set(dev, cfg(0x130), MT_BIT(0) << shift);
	mt76_udelay(&dev->bus, 20);
	mt76x2_set(dev, cfg(0x130), (MT_BIT(1) | MT_BIT(3) | MT_BIT(4) | MT_BIT(5)) << shift);
	mt76_udelay(&dev->bus, 20);
	mt76x2_clear(dev, cfg(0x130), MT_BIT(2) << shift);
	mt76_udelay(&dev->bus, 20);

	mt76x2_set(dev, cfg(0x130), MT_BIT(0) | MT_BIT(16));
	mt76_udelay(&dev->bus, 1);
	mt76x2_clear(dev, cfg(0x1c), 0xff);
	mt76x2_set(dev, cfg(0x1c), 0x30);
	mt76x2_wr(dev, cfg(0x14), 0x484f);
	mt76_udelay(&dev->bus, 1);
	mt76x2_set(dev, cfg(0x130), MT_BIT(17));
	mt76_udelay(&dev->bus, 200);
	mt76x2_clear(dev, cfg(0x130), MT_BIT(16));
	mt76_udelay(&dev->bus, 100);
	mt76x2_set(dev, cfg(0x14c), MT_BIT(19) | MT_BIT(20));

	mt76x2_set(dev, 0x530, 0xf);
}

static void power_on(mt76x2_dev* dev)
{
	const u32 up = MT_BIT(28) | MT_BIT(12) | MT_BIT(13);

	mt76x2_set(dev, cfg(0x148), MT_BIT(0));
	mt76x2_poll(dev, cfg(0x148), up, up, 10);
	mt76x2_clear(dev, cfg(0x148), 0x7ful << 16);
	mt76_udelay(&dev->bus, 20);
	mt76x2_clear(dev, cfg(0x148), 0xful << 24);
	mt76_udelay(&dev->bus, 20);
	mt76x2_set(dev, cfg(0x148), 0xful << 24);
	mt76x2_clear(dev, cfg(0x148), 0xfff);
	mt76x2_clear(dev, cfg(0x1204), MT_BIT(3));
	mt76x2_set(dev, cfg(0x80), MT_BIT(0));
	mt76x2_clear(dev, cfg(0x64), MT_BIT(18));
	power_on_rf(dev, 0);
	power_on_rf(dev, 1);
}

static void write_initvals(mt76x2_dev* dev)
{
	static const struct { u16 reg; u32 val; } vals[] = {
		{ 0x0400, 0x00080c00 }, { 0x0404, 0x1efebcff }, { 0x0800, 0x00000001 }, { 0x1004, 0x00000000 },
		{ 0x1018, 0x003e3f00 }, { 0x1030, 0xaaa99887 }, { 0x1034, 0x000000aa }, { 0x1100, 0x33a40d0a },
		{ 0x1104, 0x00000209 }, { 0x1118, 0x00422010 }, { 0x1204, 0x00000000 }, { 0x1238, 0x001700c8 },
		{ 0x1330, 0x00101001 }, { 0x1334, 0x00010000 }, { 0x1338, 0x00000000 }, { 0x1340, 0x0400583f },
		{ 0x1344, 0x00ffff20 }, { 0x1348, 0x000a2290 }, { 0x134c, 0x47f01f0f }, { 0x1380, 0x002c00dc },
		{ 0x13e0, 0xe3f42004 }, { 0x13e4, 0xe3f42084 }, { 0x13e8, 0xe3f42104 }, { 0x13ec, 0x00060fff },
		{ 0x1400, 0x00015f97 }, { 0x1408, 0x0000017f }, { 0x140c, 0x00004003 }, { 0x150c, 0x00000003 },
		{ 0x1608, 0x00000002 }, { 0x0a44, 0x00000000 }, { 0x0260, 0x00000000 }, { 0x0250, 0x00000000 },
		{ 0x120c, 0x00000000 }, { 0x1264, 0x00000000 }, { 0x13c0, 0x00000000 }, { 0x13c8, 0x00000000 },
		{ 0x1314, 0x3a3a3a3a }, { 0x1318, 0x3a3a3a3a }, { 0x131c, 0x3a3a3a3a }, { 0x1320, 0x3a3a3a3a },
		{ 0x1324, 0x3a3a3a3a }, { 0x13d4, 0x3a3a3a3a }, { 0x13d8, 0x0000003a }, { 0x13dc, 0x0000003a },
		{ 0x0024, 0x0000d000 }, { 0x0a38, 0x0000000a }, { 0x0824, 0x60401c18 }, { 0x0210, 0x94ff0000 },
		{ 0x1478, 0x00000004 }, { 0x1384, 0x00001818 }, { 0x1358, 0xedcba980 }, { 0x1648, 0x00830083 },
		{ 0x1410, 0x000001ff }, { 0x1350, 0x00001020 },
		/* MT_*_PROT_CFG: CCK, OFDM, MM20, MM40, GF20, GF40 */
		{ 0x1364, 0x07f40003 }, { 0x1368, 0x07f42004 }, { 0x136c, 0x01752004 }, { 0x1370, 0x03f52084 },
		{ 0x1374, 0x01752004 }, { 0x1378, 0x03f52084 }
	};

	for (u32 i = 0; i < MT_COUNT(vals); i++)
		mt76x2_wr(dev, vals[i].reg, vals[i].val);
}

static void fixup_xtal(mt76x2_dev* dev)
{
	u32 trim = mt76x2_ee(dev, 0x09e);		/* MT_EE_XTAL_TRIM_2 */
	int offset = static_cast<int>(trim & 0x7f);

	if ((trim & 0xff) == 0xff)
		offset = 0;
	else if ((trim & 0x80) != 0)
		offset = -offset;
	trim >>= 8;
	if (trim == 0 || trim == 0xff) {
		trim = mt76x2_ee(dev, 0x03a) & 0xff;	/* MT_EE_XTAL_TRIM_1 */
		if (trim == 0 || trim == 0xff)
			trim = 0x14;
	}
	mt76x2_field(dev, cfg(0x0114), MT_MASK(14, 8), static_cast<u32>(static_cast<int>(trim & 0x7f) + offset));
	mt76x2_set(dev, cfg(0x0118), MT_MASK(14, 8));

	mt76x2_wr(dev, 0x504, 0x06000000);
	mt76x2_wr(dev, 0x50c, 0x08800000);
	mt76_msleep(&dev->bus, 5);
	mt76x2_wr(dev, 0x504, 0);

	mt76x2_field(dev, MT_XIFS_TIME_CFG, MT_MASK(15, 8), 0xd);
	mt76x2_field(dev, 0x1104, MT_MASK(11, 8), 1);
	mt76x2_clear(dev, 0x080c, MT_BIT(4));		/* FCE_L2_STUFF_WR_MPDU_LEN_EN */

	switch ((mt76x2_ee(dev, 0x042) >> 9) & 3) {	/* XTAL_OPTION */
	case 0:
		mt76x2_wr(dev, 0x011c, 0x5c1fee80);
		break;
	case 1:
		mt76x2_wr(dev, 0x011c, 0x5c1feed0);
		break;
	default:
		break;
	}
}

static void mac_reset(mt76x2_dev* dev)
{
	mt76x2_wr(dev, MT_WPDMA_GLO_CFG, MT_BIT(4) | MT_BIT(5));
	mt76x2_wr(dev, 0x0408, 0xefef3f1f);		/* PBF_TX_MAX_PCNT */
	mt76x2_wr(dev, 0x040c, 0xfebf);			/* PBF_RX_MAX_PCNT */
	write_initvals(dev);
	mt76x2_wr(dev, 0x1350, 0x1020);			/* TX_LINK_CFG */
	mt76x2_wr(dev, 0x1404, 0x13);			/* AUTO_RSP_CFG */
	mt76x2_wr(dev, 0x1018, 0x2f00);			/* MAX_LEN_CFG */
	mt76x2_wr(dev, 0x0214, 0x2273);			/* WMM_AIFSN */
	mt76x2_wr(dev, 0x0218, 0x2344);			/* WMM_CWMIN */
	mt76x2_wr(dev, 0x021c, 0x34aa);			/* WMM_CWMAX */
	mt76x2_clear(dev, MT_MAC_SYS_CTRL, MT_BIT(0) | MT_BIT(1));
	if (mt76x2_chip(dev) == 0x7612)
		mt76x2_clear(dev, 0x0040, MT_BIT(0));	/* COEX_EN */
	mt76x2_set(dev, 0x141c, 0xf000);		/* EXT_CCA_CFG */
	mt76x2_clear(dev, 0x13c0, MT_BIT(31));		/* TX_ALC_CFG_4 */
	fixup_xtal(dev);
}

static void set_mac_address(mt76x2_dev* dev)
{
	static const u8 none[6] = { 0, 0, 0, 0, 0, 0 };
	const u32 lo = WbLe32(dev->mac), hi = WbLe16(dev->mac + 4);

	mt76x2_wr(dev, 0x1008, lo);
	mt76x2_wr(dev, 0x100c, hi | (0xfful << 16));
	mt76x2_wr(dev, 0x1010, lo);
	mt76x2_wr(dev, 0x1014, hi | (3ul << 16) | MT_BIT(21));
	mt76x2_field(dev, 0x1014, MT_MASK(20, 18), 7);
	for (u8 i = 0; i < 8; i++)
		mt76x2_set_bssid(dev, i, none);
}

/* mt76x2u_mac_stop: a fondo, con el USB vacio. El original puede tardar 10 s. */
static void mac_stop_full(mt76x2_dev* dev)
{
	const u32 rts = mt76x2_rr(dev, MT_TX_RTS_CFG);
	const u32 start = mt76_now(&dev->bus);
	u32 i, count = 0;
	bool stopped = false;

	if (mt76_dead(&dev->bus))
		return;
	mt76x2_wr(dev, MT_TX_RTS_CFG, rts & ~0xfful);
	mt76x2_clear(dev, MT_TXOP_CTRL_CFG, MT_BIT(20));
	mt76x2_clear(dev, MT_TXOP_HLDR_ET, MT_BIT(1));
	mt76x2_poll(dev, MT_USB_U3DMA_CFG, MT_BIT(31), 0, 200);
	for (i = 0; i < 200 && !mt76_dead(&dev->bus) && mt76_now(&dev->bus) - start < 400; i++)
		if (mt76x2_rr(dev, 0x0438) == 0 && (mt76x2_rr(dev, 0x0a30) & 0xff) == 0 &&
		    (mt76x2_rr(dev, 0x0a34) & 0xff00ff00) == 0)
			break;
	mt76x2_clear(dev, MT_MAC_SYS_CTRL, MT_BIT(2) | MT_BIT(3));
	for (i = 0; i < 1000 && !mt76_dead(&dev->bus) && mt76_now(&dev->bus) - start < 600; i++)
		if ((mt76x2_rr(dev, MT_MAC_STATUS) & MT_BIT(0)) == 0 && mt76x2_rr(dev, MT_BBP_IBI_12) == 0) {
			stopped = true;
			break;
		}
	if (!stopped) {
		mt76x2_set(dev, MT_BBP_CORE_4, MT_BIT(1));
		mt76x2_clear(dev, MT_BBP_CORE_4, MT_BIT(1));
		mt76x2_set(dev, MT_BBP_CORE_4, MT_BIT(0));
		mt76x2_clear(dev, MT_BBP_CORE_4, MT_BIT(0));
	}
	for (i = 0; i < 200 && !mt76_dead(&dev->bus) && mt76_now(&dev->bus) - start < 1200; i++) {
		if ((mt76x2_rr(dev, 0x0430) & 0x00ff0000) == 0 && mt76x2_rr(dev, 0x0a30) == 0 &&
		    mt76x2_rr(dev, 0x0a34) == 0 && ++count > 10)
			break;
		dev->bus.io.pump_rx(dev->bus.io.user);	/* si no, nadie vacia la cola */
		mt76_msleep(&dev->bus, 5);
	}
	mt76x2_poll(dev, MT_MAC_STATUS, MT_BIT(1), 0, 20);
	mt76x2_poll(dev, MT_USB_U3DMA_CFG, MT_BIT(30), 0, 200);
	mt76x2_wr(dev, MT_TX_RTS_CFG, rts);
}

/* mt76x2_mac_stop sin forzar: para cambiar de canal */
void mt76x2_mac_stop(mt76x2_dev* dev)
{
	mt76x2_clear(dev, MT_TXOP_CTRL_CFG, MT_BIT(20));
	mt76x2_clear(dev, MT_TXOP_HLDR_ET, MT_BIT(1));
	mt76x2_wr(dev, MT_MAC_SYS_CTRL, 0);
	const u32 rts = mt76x2_rr(dev, MT_TX_RTS_CFG);
	if (mt76_dead(&dev->bus))
		return;
	mt76x2_wr(dev, MT_TX_RTS_CFG, rts & ~0xfful);
	const u32 start = mt76_now(&dev->bus);
	while (!mt76_dead(&dev->bus) && mt76_now(&dev->bus) - start < 30)
		if ((mt76x2_rr(dev, MT_MAC_STATUS) & 3) == 0 && mt76x2_rr(dev, MT_BBP_IBI_12) == 0)
			break;
	mt76x2_wr(dev, MT_TX_RTS_CFG, rts);
}

void mt76x2_mac_resume(mt76x2_dev* dev) { mt76x2_wr(dev, MT_MAC_SYS_CTRL, MT_BIT(2) | MT_BIT(3)); }

static bool mac_start(mt76x2_dev* dev)
{
	u32 i;

	for (i = 0; i < 6; i++)
		mt76x2_rr(dev, 0x1700 + i * 4);		/* contadores: se borran al leer */
	for (i = 0; i < 16; i++)
		mt76x2_rr(dev, 0x1718);			/* TX_STAT_FIFO */
	mt76x2_wr(dev, MT_MAC_SYS_CTRL, MT_BIT(2));
	if (!mt76x2_poll(dev, MT_WPDMA_GLO_CFG, MT_WPDMA_BUSY, 0, 200))
		return false;
	mt76x2_wr(dev, MT_RX_FILTR_CFG, dev->rxfilter);
	mt76x2_mac_resume(dev);
	return mt76x2_poll(dev, MT_WPDMA_GLO_CFG, MT_WPDMA_BUSY, 0, 50);
}

static const char* bring_up(mt76x2_dev* dev, const mt76x2_fw* fw)
{
	const char* why;
	u32 i, k;

	dev->rev = mt76x2_rr(dev, 0x0000);		/* MT_ASIC_VERSION */
	if (mt76_dead(&dev->bus))
		return "el adaptador no contesta";
	if (mt76x2_chip(dev) != 0x7612 && mt76x2_chip(dev) != 0x7632 && mt76x2_chip(dev) != 0x7662)
		return "el chip no es un MT7612";
	for (i = 0; i < MT76X2_EEPROM_SIZE; i += 4)
		WbPutLe32(dev->eeprom + i, mt76x2_rr(dev, i | MT_VEND_TYPE_EEPROM));
	const u32 board = (mt76x2_ee(dev, 0x034) >> 12) & 3;
	dev->has_2ghz = board != 2;
	dev->has_5ghz = board != 1;
	dev->vht = dev->rev != 0x76320044;

	reset_wlan(dev);
	power_on(dev);
	if (!wait_for_mac(dev))
		return "el chip no enciende";
	why = load_rom_patch(dev, fw);
	if (!why)
		why = load_firmware(dev, fw);
	if (why)
		return why;
	if (!mt76x2_poll(dev, MT_WPDMA_GLO_CFG, MT_WPDMA_BUSY, 0, 100) || !wait_for_mac(dev))
		return "el chip no queda listo tras el firmware";

	/* una trama por transferencia */
	mt76x2_rmw(dev, MT_USB_U3DMA_CFG, MT_BIT(21), MT_BIT(18) | MT_USB_BULK_EN);
	if (mcu_send2(dev, CMD_FUN_SET_OP, 1, 1, false) != 0 ||		/* Q_SELECT */
	    mcu_send2(dev, CMD_POWER_SAVING_OP, 0x31, 0, false) != 0)	/* RADIO_ON */
		return "el firmware no acepta ordenes";
	mac_reset(dev);
	set_mac_address(dev);
	dev->rxfilter = mt76x2_rr(dev, MT_RX_FILTR_CFG);
	if (!mt76x2_poll(dev, MT_MAC_STATUS, 3, 0, 100))
		return "la radio no se detiene";
	for (i = 0; i < 256 && !mt76_dead(&dev->bus); i++)
		mt76x2_wcid_setup(dev, static_cast<u8>(i), 0, NULL);
	for (i = 0; i < 16 && !mt76_dead(&dev->bus); i++)
		for (k = 0; k < 4; k++)
			mt76x2_shared_key(dev, static_cast<u8>(i), static_cast<u8>(k), NULL);
	mt76x2_field(dev, 0x02a4, 0xff, 0x1e);		/* US_CYC_CFG */
	mt76x2_wr(dev, MT_TXOP_CTRL_CFG, 0x583f);
	if (mt76x2_mcu_load_cr(dev) != 0)
		return "el firmware no carga los registros de radio";
	mt76x2_rmw(dev, 0x2300, MT_BIT(4) | MT_BIT(3), MT_BIT(3));	/* dos antenas de entrada */
	mt76x2_set(dev, 0x2714, 3);					/* y dos de salida */
	mac_stop_full(dev);

	/* mt76x02_configure_filter sin nada pedido: fuera errores y tramas de control */
	dev->rxfilter = (dev->rxfilter & ~MT_BIT(3)) | MT_BIT(0) | MT_BIT(1) | MT_BIT(10) | MT_BIT(11) | MT_BIT(9) |
			MT_BIT(8) | MT_BIT(14) | MT_BIT(16) | MT_BIT(13);
	if (!mac_start(dev))
		return "la radio no arranca";
	return mt76_dead(&dev->bus) ? "el adaptador no contesta" : NULL;
}

const char* mt76x2_open(mt76x2_dev* dev, const mt76_io* io, const mt76x2_fw* fw, const u8 fallback_mac[6],
			bool* bad_file)
{
	const char* why = mt76x2_check_firmware(fw);

	memset(dev, 0, sizeof(*dev));
	dev->bus.io = *io;
	*bad_file = why != NULL;
	if (why)
		return why;
	/* La direccion definitiva hace falta antes de encender: se lee aparte. */
	u8 m[8];
	WbPutLe32(m, mt76x2_rr(dev, 4 | MT_VEND_TYPE_EEPROM));
	WbPutLe32(m + 4, mt76x2_rr(dev, 8 | MT_VEND_TYPE_EEPROM));
	dev->mac_valid = (m[0] & 1) == 0 && (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0;
	memcpy(dev->mac, dev->mac_valid ? m : fallback_mac, 6);
	why = bring_up(dev, fw);
	if (why) {
		mt76x2_close(dev);
		return why;
	}
	dev->running = true;
	return NULL;
}

void mt76x2_close(mt76x2_dev* dev)
{
	if (dev->running && !mt76_dead(&dev->bus)) {
		mcu_send2(dev, CMD_POWER_SAVING_OP, 0x30, 0, false);	/* RADIO_OFF */
		mac_stop_full(dev);
	}
	dev->running = false;
	dev->bus.dead = true;
}
