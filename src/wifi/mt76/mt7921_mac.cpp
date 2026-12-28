// SPDX-License-Identifier: BSD-3-Clause-Clear
/* Copyright (C) 2020-2023 MediaTek Inc.
 *
 * Author: Lorenzo Bianconi <lorenzo@kernel.org>
 */
/* Modificado para AnyLink 360: ver mt7921.h. Sale de mt792x_usb.c, mt7921/usb.c,
 * mt7921/init.c, mt7921/main.c, mt7921/mac.c, mt792x_mac.c, mt76_connac_mac.c y
 * mt792x_regs.h. El reinicio es siempre el del subsistema Wi-Fi (WFSYS): el
 * Bluetooth del mismo chip sigue en marcha.
 */

#include "mt7921.h"
#include "../wifi_crypto.h"

/* --- Registros ------------------------------------------------------------ */

static const u32 MT_HW_CHIPID = 0x70010200;
static const u32 MT_HW_REV = 0x70010204;
static const u32 MT_CONN_ON_MISC = 0x7c0600f0;
static const u32 MT_SWDEF_MODE = 0x41f23c;

static const u32 MT_UDMA_TX_QSEL = 0x74000008;
static const u32 MT_UDMA_WLCFG_1 = 0x7400000c;
static const u32 MT_UDMA_WLCFG_0 = 0x74000018;
static const u32 MT_UWFDMA0 = 0x7c024000;
static const u32 MT_UWFDMA0_GLO_CFG = 0x7c024208;
static const u32 MT_WFDMA_HOST_CONFIG = 0x7c027030;
static const u32 MT_DMA_SHDL = 0x7c026000;
static const u32 MT_WFDMA_DUMMY_CR = 0x54000120;

/* espacio UHW, el del propio USB */
static const u32 MT_SSUSB_EPCTL_CSR_EP_RST_OPT = 0x74011890;
static const u32 MT_CBTOP_RGU_WF_SUBSYS_RST = 0x70002600;
static const u32 MT_UDMA_CONN_INFRA_STATUS = 0x74000a20;
static const u32 MT_UDMA_CONN_INFRA_STATUS_SEL = 0x74000a24;

static const u32 MT_MDP_DCR0 = 0x820cd000;
static const u32 MT_MDP_DCR1 = 0x820cd004;
static const u32 MT_WTBL_UPDATE = 0x820d4230;
static const u32 MT_ARB_SCR = 0x820e3080;
static const u32 MT_WF_TMAC = 0x820e4000;
static const u32 MT_WF_RMAC = 0x820e5000;
static const u32 MT_WF_DMA = 0x820e7000;
static const u32 MT_WTBLOFF_TOP = 0x820e9000;
static const u32 MT_AGG_ACR0 = 0x820e2084;
static const u32 MT_WF_MIB = 0x820ed000;
static const u32 MT_BAND1 = 0x10000;		/* de la banda 0 a la 1 */

u32 mt7921_rr(mt7921_dev* dev, u32 addr)
{
	return mt76u_read(&dev->bus, MT_VEND_READ_EXT, MT_USB_TYPE_EXT, addr);
}

void mt7921_wr(mt7921_dev* dev, u32 addr, u32 val)
{
	mt76u_write(&dev->bus, MT_VEND_WRITE_EXT, MT_USB_TYPE_EXT, addr, val);
}

void mt7921_rmw(mt7921_dev* dev, u32 addr, u32 mask, u32 val)
{
	const u32 old = mt7921_rr(dev, addr);

	if (!mt76_dead(&dev->bus))	/* si no se pudo leer, no escribir basura */
		mt7921_wr(dev, addr, (old & ~mask) | val);
}

static void mt7921_set(mt7921_dev* dev, u32 addr, u32 bits) { mt7921_rmw(dev, addr, 0, bits); }
static void mt7921_clear(mt7921_dev* dev, u32 addr, u32 bits) { mt7921_rmw(dev, addr, bits, 0); }

bool mt7921_poll(mt7921_dev* dev, u32 addr, u32 mask, u32 val, u32 ms)
{
	const u32 start = mt76_now(&dev->bus);

	for (;;) {
		const u32 cur = mt7921_rr(dev, addr);
		if (mt76_dead(&dev->bus))
			return false;
		if ((cur & mask) == val)
			return true;
		if (mt76_now(&dev->bus) - start > ms)
			return false;
		mt76_msleep(&dev->bus, 1);
	}
}

static u32 uhw_rr(mt7921_dev* dev, u32 addr)
{
	return mt76u_read(&dev->bus, MT_VEND_DEV_MODE, MT_USB_TYPE_UHW, addr);
}

static void uhw_rmw(mt7921_dev* dev, u32 addr, u32 mask, u32 val)
{
	const u32 old = uhw_rr(dev, addr);

	if (!mt76_dead(&dev->bus))
		mt76u_write(&dev->bus, MT_VEND_WRITE, MT_USB_TYPE_UHW, addr, (old & ~mask) | val);
}

/* --- Arranque ------------------------------------------------------------- */

static void epctl_rst_opt(mt7921_dev* dev)
{
	uhw_rmw(dev, MT_SSUSB_EPCTL_CSR_EP_RST_OPT, MT_MASK(9, 4) | MT_MASK(22, 20), 0);
}

/* Solo la parte Wi-Fi del chip. */
static bool wfsys_reset(mt7921_dev* dev)
{
	mt7921_set(dev, MT_UDMA_WLCFG_0, MT_BIT(19));		/* RX_FLUSH */
	mt7921_poll(dev, MT_UDMA_WLCFG_0, MT_BIT(30) | MT_BIT(31), 0, 1000);
	epctl_rst_opt(dev);

	uhw_rmw(dev, MT_CBTOP_RGU_WF_SUBSYS_RST, 0, MT_BIT(0));
	mt76_udelay(&dev->bus, 20);
	uhw_rmw(dev, MT_CBTOP_RGU_WF_SUBSYS_RST, MT_BIT(0), 0);
	mt76u_write(&dev->bus, MT_VEND_WRITE, MT_USB_TYPE_UHW, MT_UDMA_CONN_INFRA_STATUS_SEL, 0);
	/* el original da 2 vueltas de 100 ms; con mas margen no se pierde nada */
	for (u32 i = 0; i < 5 && !mt76_dead(&dev->bus); i++) {
		if ((uhw_rr(dev, MT_UDMA_CONN_INFRA_STATUS) & MT_BIT(22)) != 0 && !mt76_dead(&dev->bus))
			return true;
		mt76_msleep(&dev->bus, 100);
	}
	return false;
}

static bool mcu_power_on(mt7921_dev* dev)
{
	return mt76u_vendor_request(&dev->bus, MT_VEND_POWER_ON, MT_USB_TYPE_EXT, 0, 1, NULL, 0) &&
	       mt7921_poll(dev, MT_CONN_ON_MISC, MT_BIT(0), MT_BIT(0), 500);
}

static bool dma_init(mt7921_dev* dev)
{
	static const struct { u8 ring; u16 base; } prefetch[] = {
		{ 0, 0x080 }, { 1, 0x0c0 }, { 2, 0x100 }, { 3, 0x140 }, { 4, 0x180 }, { 16, 0x280 }, { 17, 0x2c0 }
	};
	u32 i;

	for (i = 0; i < MT_COUNT(prefetch); i++)
		mt7921_rmw(dev, MT_UWFDMA0 + 0x600 + prefetch[i].ring * 4, MT_MASK(7, 0) | MT_MASK(31, 16),
			   4 | (static_cast<u32>(prefetch[i].base) << 16));
	mt7921_clear(dev, MT_UWFDMA0_GLO_CFG, MT_BIT(27));
	mt7921_set(dev, MT_UWFDMA0_GLO_CFG, MT_BIT(28) | MT_BIT(21) | MT_BIT(9) | MT_BIT(0) | MT_BIT(2));

	mt7921_rmw(dev, MT_DMA_SHDL + 0x10, MT_MASK(31, 16), 0xffe00000);
	mt7921_clear(dev, MT_DMA_SHDL + 0x0c, MT_BIT(16));
	mt7921_rmw(dev, MT_DMA_SHDL + 0x1c, MT_MASK(11, 0) | MT_MASK(27, 16), 1);
	for (i = 0; i < 16; i++)
		mt7921_wr(dev, MT_DMA_SHDL + 0x20 + i * 4, i < 5 ? 0x0fff0003 : 0);
	mt7921_wr(dev, MT_DMA_SHDL + 0x60, 0x32013201);
	mt7921_wr(dev, MT_DMA_SHDL + 0x64, 0x32013201);
	mt7921_wr(dev, MT_DMA_SHDL + 0x68, 0x55555444);
	mt7921_wr(dev, MT_DMA_SHDL + 0x6c, 0x55555444);
	mt7921_wr(dev, MT_DMA_SHDL + 0x70, 0x76540132);
	mt7921_wr(dev, MT_DMA_SHDL + 0x74, 0xfedcba98);
	mt7921_set(dev, MT_WFDMA_DUMMY_CR, MT_BIT(1));

	mt7921_clear(dev, MT_UDMA_WLCFG_0, MT_BIT(19));
	/* RX_EN, TX_EN, RX_MPSZ_PAD0, TICK_1US_EN */
	mt7921_set(dev, MT_UDMA_WLCFG_0, MT_BIT(22) | MT_BIT(23) | MT_BIT(18) | MT_BIT(20));
	mt7921_rmw(dev, MT_UDMA_WLCFG_1, MT_MASK(27, 8), 50000ul << 8);
	mt7921_set(dev, MT_UDMA_WLCFG_0, MT_BIT(16));
	mt7921_clear(dev, MT_UDMA_WLCFG_0, MT_MASK(15, 0));	/* un paquete por transferencia */
	mt7921_clear(dev, MT_UDMA_WLCFG_1, MT_MASK(7, 0));

	/* eventos por el mismo endpoint que las tramas */
	if (!mt7921_poll(dev, MT_UWFDMA0_GLO_CFG, MT_BIT(3), 0, 10))
		return false;
	mt7921_clear(dev, MT_UWFDMA0_GLO_CFG, MT_BIT(2));
	mt7921_set(dev, MT_WFDMA_HOST_CONFIG, MT_BIT(6));
	mt7921_set(dev, MT_UWFDMA0_GLO_CFG, MT_BIT(2));
	epctl_rst_opt(dev);
	return !mt76_dead(&dev->bus);
}

static bool wtbl_update(mt7921_dev* dev, u32 idx)
{
	mt7921_rmw(dev, MT_WTBL_UPDATE, MT_MASK(9, 0), idx | MT_BIT(12));	/* ADM_COUNT_CLEAR */
	return mt7921_poll(dev, MT_WTBL_UPDATE, MT_BIT(31), 0, 10);
}

static void mac_init(mt7921_dev* dev)
{
	mt7921_rmw(dev, MT_MDP_DCR1, MT_MASK(15, 3), 1536 << 3);
	mt7921_set(dev, MT_MDP_DCR0, MT_BIT(15));		/* DAMSDU_EN */
	for (u32 i = 0; i <= MT7921_WCID_VIF; i++)
		wtbl_update(dev, i);
	for (u32 band = 0; band < 2; band++) {
		const u32 o = band * MT_BAND1;

		mt7921_rmw(dev, MT_WF_TMAC + o + 0xf4, MT_MASK(5, 0), 0x3f);
		mt7921_set(dev, MT_WF_TMAC + o + 0xf4, MT_BIT(18) | MT_BIT(17));
		mt7921_set(dev, MT_WF_RMAC + o + 0x3c4, MT_BIT(30));
		mt7921_set(dev, MT_WF_RMAC + o + 0x380, MT_BIT(30));
		mt7921_set(dev, MT_WF_MIB + o + 4, MT_BIT(8) | MT_BIT(9));
		mt7921_rmw(dev, MT_WF_DMA + o, MT_MASK(15, 3), 1536 << 3);
		mt7921_clear(dev, MT_WF_DMA + o, MT_BIT(23));
		/* RCPI del preambulo, no de la trama entera */
		mt7921_rmw(dev, MT_WTBLOFF_TOP + o + 8, MT_MASK(31, 30), 0);
		mt7921_rmw(dev, MT_WTBLOFF_TOP + o + 8, MT_MASK(25, 24), 3ul << 24);
	}
}

static void set_timing(mt7921_dev* dev)
{
	const bool is_2ghz = dev->chan.band == WIFI_BAND_2G;

	mt7921_set(dev, MT_ARB_SCR, MT_BIT(8) | MT_BIT(9));
	mt76_udelay(&dev->bus, 1);
	mt7921_wr(dev, MT_WF_TMAC + 0x90, 231 | (48ul << 16));
	mt7921_wr(dev, MT_WF_TMAC + 0x94, 60 | (28ul << 16));
	mt7921_wr(dev, MT_WF_TMAC + 0xa4, 360 | (2ul << 10) | ((is_2ghz ? 10ul : 16ul) << 16) | (9ul << 24));
	mt7921_rmw(dev, MT_AGG_ACR0, MT_MASK(13, 0), 0x49);
	mt7921_clear(dev, MT_ARB_SCR, MT_BIT(8) | MT_BIT(9));
}

static const char* bring_up(mt7921_dev* dev, const mt7921_fw* fw, const u8 fallback_mac[6])
{
	int ret;

	dev->chip = mt7921_rr(dev, MT_HW_CHIPID) & 0xffff;
	dev->rev = mt7921_rr(dev, MT_HW_REV) & 0xff;
	if (mt76_dead(&dev->bus))
		return "el adaptador no contesta";
	if (dev->chip != 0x7961)
		return "el chip no es un MT7921";

	/* Un arranque anterior dejo el firmware a medias. */
	if ((mt7921_rr(dev, MT_CONN_ON_MISC) & 3) != 0 && !wfsys_reset(dev))
		return "la parte Wi-Fi no se reinicia";
	if (!mcu_power_on(dev))
		return "el chip no enciende";
	if (!dma_init(dev))
		return "el USB del chip no queda listo";

	mt7921_wr(dev, MT_SWDEF_MODE, 0);
	mt7921_set(dev, MT_UDMA_TX_QSEL, MT_BIT(3));		/* FW_DL_EN */
	ret = mt7921_mcu_load(dev, fw);
	if (ret != 0) {
		mt76_log(&dev->bus, true, "Carga del firmware: error %d.", ret);
		return "el firmware no arranca";
	}
	mt7921_clear(dev, MT_UDMA_TX_QSEL, MT_BIT(3));

	ret = mt7921_mcu_capability(dev);
	if (ret != 0)
		return "el firmware no dice que admite el chip";
	const u8* m = dev->mac;
	dev->mac_valid = (m[0] & 1) == 0 && (m[0] | m[1] | m[2] | m[3] | m[4] | m[5]) != 0;
	if (!dev->mac_valid)
		memcpy(dev->mac, fallback_mac, 6);
	if (mt7921_mcu_after_fw(dev) != 0)
		return "el firmware no acepta la calibracion";
	mac_init(dev);
	if (mt76_dead(&dev->bus))
		return "el adaptador no contesta";

	/* Canal provisional: el que haya de los permitidos. */
	const u8 band = dev->has_2ghz ? WIFI_BAND_2G : WIFI_BAND_5G;
	if (!WifiReg_Channel(dev->reg, band, band == WIFI_BAND_2G ? 1 : 36, &dev->chan))
		return "sin canales para este pais";
	if (mt7921_mcu_start(dev) != 0)
		return "el firmware no acepta la configuracion";
	dev->running = true;
	set_timing(dev);
	if (mt7921_mcu_add_interface(dev) != 0 || !wtbl_update(dev, MT7921_WCID_VIF) ||
	    mt7921_mcu_rx_filter(dev, MT_BIT(31), 0, 0) != 0)
		return "el firmware no acepta la interfaz";
	return mt76_dead(&dev->bus) ? "el adaptador no contesta" : NULL;
}

const char* mt7921_open(mt7921_dev* dev, const mt76_io* io, const mt7921_fw* fw, const WifiRegDomain* reg,
			const u8 fallback_mac[6], bool* bad_file)
{
	bool cnm;
	const char* why = mt7921_check_firmware(fw, &cnm);

	memset(dev, 0, sizeof(*dev));
	dev->bus.io = *io;
	dev->reg = reg;
	dev->cnm = cnm;
	*bad_file = why != NULL;
	if (why)
		return why;
	for (u32 i = 0; i < 3; i++) {
		if (i != 0) {
			if (io->gone(io->user))
				break;
			mt76_log(&dev->bus, true, "Arranque del MT7921: %s; se reintenta.", why);
			dev->bus.dead = false;
			dev->fw_crash = false;
			dev->running = false;
			wfsys_reset(dev);
		}
		why = bring_up(dev, fw, fallback_mac);
		if (!why)
			return NULL;
	}
	mt7921_close(dev);
	return why;
}

void mt7921_close(mt7921_dev* dev)
{
	if (dev->bus.io.gone && !dev->bus.io.gone(dev->bus.io.user)) {
		dev->bus.dead = false;		/* un intento de dejarlo parado */
		wfsys_reset(dev);
	}
	dev->running = false;
	dev->bus.dead = true;
}

/* --- Canal, red y claves --------------------------------------------------- */

static void roc_release(mt7921_dev* dev)
{
	if (!dev->roc)
		return;
	dev->roc = false;
	dev->roc_grant = false;
	mt7921_mcu_roc_abort(dev);
}

static bool roc_acquire(mt7921_dev* dev)
{
	roc_release(dev);
	dev->roc_grant = false;
	dev->roc = true;
	const int ret = mt7921_mcu_roc(dev, 1000);
	const u32 start = mt76_now(&dev->bus);
	while (ret == 0 && !mt76_dead(&dev->bus) && mt76_now(&dev->bus) - start <= 1000) {
		dev->bus.io.pump_rx(dev->bus.io.user);
		if (dev->roc_grant)
			return true;
		mt76_udelay(&dev->bus, 1000);
	}
	roc_release(dev);
	return false;
}

static bool roc_active(const mt7921_dev* dev)
{
	return dev->roc && dev->roc_grant && static_cast<int>(dev->roc_end - mt76_now(&dev->bus)) > 0;
}

static bool go_to_channel(mt7921_dev* dev)
{
	if (dev->cnm)
		return roc_acquire(dev);
	return mt7921_mcu_chan_info(dev, MT_MCU_EXT(0x08)) == 0;	/* CHANNEL_SWITCH */
}

bool mt7921_join(mt7921_dev* dev)
{
	set_timing(dev);
	if (!wtbl_update(dev, MT7921_WCID_STA) || mt7921_mcu_sta(dev, true, true, false) != 0)
		return false;
	dev->sta = true;
	return go_to_channel(dev);
}

bool mt7921_assoc(mt7921_dev* dev)
{
	if (!dev->sta)
		return false;
	if (mt7921_mcu_bss(dev, true) != 0)
		return false;
	dev->assoc = true;
	if (!wtbl_update(dev, MT7921_WCID_STA) || mt7921_mcu_sta(dev, true, true, true) != 0 ||
	    mt7921_mcu_sta(dev, false, true, true) != 0 ||
	    /* las balizas de otras redes no llegan por USB; las de la propia si */
	    mt7921_mcu_rx_filter(dev, 0, 1, MT_BIT(11)) != 0 || mt7921_mcu_edca(dev) != 0)
		return false;
	set_timing(dev);
	return !mt76_dead(&dev->bus);
}

void mt7921_authorized(mt7921_dev* dev) { roc_release(dev); }

void mt7921_leave(mt7921_dev* dev)
{
	if ((dev->keys & 1) != 0)
		mt7921_set_key(dev, true, 0, NULL);
	if ((dev->keys & 2) != 0)
		mt7921_set_key(dev, false, 0, NULL);
	roc_release(dev);
	if (dev->sta) {
		dev->sta = false;
		mt7921_mcu_sta(dev, true, false, false);
		wtbl_update(dev, MT7921_WCID_STA);
	}
	if (dev->assoc) {
		dev->assoc = false;
		mt7921_mcu_bss(dev, false);
		mt7921_mcu_sta(dev, false, false, false);
		mt7921_mcu_bss_abort(dev);
		mt7921_mcu_rx_filter(dev, 0, 2, MT_BIT(11));
	}
}

bool mt7921_set_key(mt7921_dev* dev, bool pairwise, u8 index, const u8* key)
{
	const u8 bit = pairwise ? 1 : 2;

	if (key)
		dev->keys |= bit;
	else
		dev->keys &= ~bit;
	if (!pairwise) {
		if (key)
			memcpy(dev->gtk, key, 16);
		else
			Wifi_SecureZero(dev->gtk, 16);
		dev->gtk_index = index;
	}
	return mt7921_mcu_key(dev, pairwise, index, key) == 0;
}

/* mt76_connac_mcu_sta_key_tlv: la de gestion va en la misma orden que la de grupo */
bool mt7921_set_igtk(mt7921_dev* dev, const u8* key)
{
	return (dev->keys & 2) != 0 && mt7921_mcu_key(dev, false, dev->gtk_index, dev->gtk, key) == 0;
}

bool mt7921_scan(mt7921_dev* dev, const WifiScanRequest* req)
{
	roc_release(dev);
	dev->scan_done = false;
	dev->scanning = mt7921_mcu_hw_scan(dev, req) == 0;
	return dev->scanning;
}

void mt7921_cancel_scan(mt7921_dev* dev)
{
	if (!dev->scanning)
		return;
	dev->scanning = false;
	dev->scan_done = false;
	mt7921_mcu_cancel_scan(dev);
}

void mt7921_tick(mt7921_dev* dev)
{
	if (dev->roc && dev->roc_grant && !roc_active(dev))
		roc_release(dev);
}

/* --- Envio ---------------------------------------------------------------- */

static u32 header_len(const u8* f)
{
	const u32 fc = f[0];

	if ((fc & 0x0c) != 0x08)
		return 24;
	return ((f[1] & 3) == 3 ? 30 : 24) + ((fc & 0x80) != 0 ? 2 : 0);
}

/* mt76_connac2_mac_write_txwi y _80211 */
void mt7921_write_txwi(const mt7921_dev* dev, u8* txwi, const u8* frame, u32 len, bool data, bool encrypt,
		       bool low_rate)
{
	const u32 type = (frame[0] >> 2) & 3, stype = frame[0] >> 4;
	const u32 hdr = header_len(frame);
	const bool mcast = (frame[4] & 1) != 0;
	const u32 wcid = dev->sta && !mcast ? MT7921_WCID_STA : MT7921_WCID_VIF;
	const u32 tid = type != 2 ? 7 : (stype & 8) != 0 ? frame[24] & 7 : 0;
	u32 txd2 = (type << 4) | stype | (mcast ? MT_BIT(10) : 0);
	u32 txd3 = (15ul << 11) | (encrypt ? MT_BIT(1) : 0);

	memset(txwi, 0, MT7921_TXD_SIZE);
	/* SF; cola BE del LMAC, o ALTX0 para la gestion */
	WbPutLe32(txwi, (len + MT7921_TXD_SIZE) | (1ul << 23) | ((data ? 1ul : 0x10ul) << 25));
	WbPutLe32(txwi + 4, MT_BIT(31) | wcid | (2ul << 16) | ((hdr / 2) << 11) | (tid << 20));
	if (type != 2 || mcast || low_rate) {
		/* 1 Mbps CCK en 2,4 GHz; 6 Mbps OFDM en 5 GHz */
		const u32 rate = dev->chan.band == WIFI_BAND_2G ? 0 : (1ul << 6) | 11;

		txd2 |= MT_BIT(31) | MT_BIT(13);
		txd3 |= MT_BIT(28);
		WbPutLe32(txwi + 24, MT_BIT(2) | (rate << 16));
		WbPutLe32(txwi + 28, (dev->nss > 1 ? 24ul : 0ul) << 11);
	}
	WbPutLe32(txwi + 8, txd2);
	WbPutLe32(txwi + 12, txd3);
	WbPutLe32(txwi + 20, 1);			/* MT_PACKET_ID_NO_SKB */
	WbPutLe32(txwi + 32, (type << 4) | stype);
}

bool mt7921_tx(mt7921_dev* dev, const u8* frame, u32 len, bool data, bool encrypt, bool low_rate)
{
	u8 head[MT7921_USB_HDR + MT7921_TXD_SIZE];
	const u32 total = sizeof(head) + len;

	if (len < 24 || len + MT7921_TXD_SIZE > 0xffff || mt76_dead(&dev->bus))
		return false;
	/* Sin asociar, el firmware solo esta en el canal mientras dura la reserva. */
	if (!data && dev->sta && !dev->assoc && dev->cnm && !roc_active(dev) && !roc_acquire(dev))
		return false;
	WbPutLe32(head, MT7921_TXD_SIZE + len);
	mt7921_write_txwi(dev, head + MT7921_USB_HDR, frame, len, data, encrypt, low_rate);
	return dev->bus.io.bulk_out(dev->bus.io.user, data ? MT_EP_OUT_AC_BE : MT_EP_OUT_HCCA, head, sizeof(head),
				    frame, len, ((total + 3) & ~3ul) + 4 - total, data);
}

/* --- Recepcion ------------------------------------------------------------ */

static bool fill_rx(mt7921_dev* dev, u8* data, u32 len, u8** frame, u32* frame_len, mt7921_rx* rx)
{
	if (len < 24)
		return false;
	const u32 rxd1 = WbLe32(data + 4), rxd2 = WbLe32(data + 8), rxd3 = WbLe32(data + 12),
		  rxd4 = WbLe32(data + 16);
	const u32 sec_mode = (rxd1 >> 16) & 0x1f;
	const u32 ch = (rxd3 >> 8) & 0xff;
	const u32 amsdu = rxd4 & 3;
	const u8* pn = NULL;
	u32 pos = 24;

	/* otra banda, ICV, FCS; A-MSDU roto, demasiado larga, cabecera traducida */
	if ((rxd1 & (MT_BIT(28) | MT_BIT(25) | MT_BIT(27))) != 0 ||
	    (rxd2 & (MT_BIT(23) | MT_BIT(24) | MT_BIT(13))) != 0)
		return false;
	if (ch == 0 || ch > 180)			/* 6 GHz */
		return false;
	memset(rx, 0, sizeof(*rx));
	rx->band = ch > 14 ? WIFI_BAND_5G : WIFI_BAND_2G;
	rx->channel = static_cast<u8>(ch);
	rx->rssi = -128;
	rx->decrypted = sec_mode != 0 && sec_mode != 6 && (rxd1 & (MT_BIT(24) | MT_BIT(23))) == 0;

	if ((rxd1 & MT_BIT(14)) != 0)			/* grupo 4 */
		pos += 16;
	if ((rxd1 & MT_BIT(11)) != 0) {			/* grupo 1: PN */
		pn = data + pos;
		pos += 16;
	}
	if ((rxd1 & MT_BIT(12)) != 0)			/* grupo 2: hora */
		pos += 8;
	if ((rxd1 & MT_BIT(13)) != 0) {			/* grupo 3: P-RXV */
		u32 rcpi = pos + 4;
		pos += 8;
		if ((rxd1 & MT_BIT(15)) != 0) {		/* grupo 5: C-RXV */
			rcpi = pos + 24;
			pos += 24 + 48;
		}
		if (pos >= len)
			return false;
		for (u32 i = 0; i < dev->nss; i++) {
			const int v = (static_cast<int>(data[rcpi + i]) - 220) / 2;
			if (v < 0 && v > rx->rssi)
				rx->rssi = static_cast<s8>(v);
		}
	}
	pos += 2 * ((rxd2 >> 14) & 3);
	if (pos + 24 + 2 > len)
		return false;

	u8* f = data + pos;
	const u32 hdr = header_len(f);
	if (pos + hdr + 2 > len)
		return false;
	if (amsdu != 0) {				/* relleno tras la cabecera */
		memmove(f + 2, f, hdr);
		f += 2;
		pos += 2;
	}
	const u16 seq = WbLe16(f + 22);
	rx->same_mpdu = amsdu != 0 && amsdu != 3 && seq == dev->last_seq;
	dev->last_seq = amsdu != 0 ? seq : 0xffff;
	if (rx->decrypted && (f[1] & 0x40) != 0) {
		u8 ccmp[8];

		/* El chip quita la cabecera CCMP y deja el PN aparte: se repone, asi el
		 * nucleo comprueba repeticiones igual que con cualquier otro chip.
		 * Delante siempre hay al menos 24 bytes de descriptor.
		 */
		if (!pn)
			return false;
		ccmp[0] = pn[0];
		ccmp[1] = pn[1];
		ccmp[2] = 0;
		ccmp[3] = static_cast<u8>(0x20 | (((rxd1 >> 21) & 3) << 6));
		memcpy(ccmp + 4, pn + 2, 4);
		memmove(f - 8, f, hdr);
		f -= 8;
		pos -= 8;
		memcpy(f + hdr, ccmp, 8);
	}
	*frame = f;
	*frame_len = len - pos;
	return true;
}

mt7921_rx_kind mt7921_rx_packet(mt7921_dev* dev, u8* data, u32 len, bool events_only, u8** frame,
				u32* frame_len, mt7921_rx* rx)
{
	if (len < 24)
		return MT7921_RX_NONE;
	const u32 rxd0 = WbLe32(data);
	const u32 dma_len = rxd0 & 0xffff, flag = (rxd0 >> 16) & 0xf;
	u32 type = rxd0 >> 27;

	if (dma_len < 24 || dma_len > len)
		return MT7921_RX_NONE;
	if (type == 7 && flag == 1)			/* PKT_TYPE_NORMAL_MCU */
		type = 2;
	if (type == 7) {
		if (!mt7921_mcu_event(dev, data, dma_len))
			dev->unknown_events++;
		return MT7921_RX_NONE;
	}
	if (type != 2)					/* estado de envios y similares */
		return MT7921_RX_NONE;
	if (events_only)
		return MT7921_RX_FRAME;
	if (!dev->running || !fill_rx(dev, data, dma_len, frame, frame_len, rx))
		return MT7921_RX_NONE;
	return MT7921_RX_FRAME;
}
