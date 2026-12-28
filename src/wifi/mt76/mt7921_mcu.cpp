// SPDX-License-Identifier: BSD-3-Clause-Clear
/* Copyright (C) 2020-2023 MediaTek Inc.
 *
 * Author: Lorenzo Bianconi <lorenzo@kernel.org>
 */
/* Modificado para AnyLink 360: ver mt7921.h. Sale de mt7921/mcu.c,
 * mt76_connac_mcu.c, mt76_connac_mcu.h y mt792x_core.c.
 */

#include "mt7921.h"

#include "../wifi_crypto.h"
#include <stdio.h>

enum {
	MCU_CMD_TARGET_ADDRESS_LEN_REQ = 0x01,
	MCU_CMD_FW_START_REQ = 0x02,
	MCU_CMD_PATCH_START_REQ = 0x05,
	MCU_CMD_PATCH_FINISH_REQ = 0x07,
	MCU_CMD_PATCH_SEM_CONTROL = 0x10,
	MCU_CMD_FW_SCATTER = 0xee,

	MCU_EXT_EFUSE_BUFFER_MODE = 0x21,
	MCU_EXT_PROTECT_CTRL = 0x3e,
	MCU_EXT_MAC_INIT_CTRL = 0x46,
	MCU_EXT_SET_RX_PATH = 0x4e,

	MCU_UNI_DEV_INFO_UPDATE = 0x01,
	MCU_UNI_BSS_INFO_UPDATE = 0x02,
	MCU_UNI_STA_REC_UPDATE = 0x03,
	MCU_UNI_ROC = 0x27,

	MCU_CE_START_HW_SCAN = 0x03,
	MCU_CE_SET_RX_FILTER = 0x0a,
	MCU_CE_SET_CHAN_DOMAIN = 0x0f,
	MCU_CE_SET_BSS_ABORT = 0x17,
	MCU_CE_CANCEL_HW_SCAN = 0x1b,
	MCU_CE_SET_EDCA_PARMS = 0x1d,
	MCU_CE_SET_RATE_TX_POWER = 0x5d,
	MCU_CE_GET_NIC_CAPAB = 0x8a,
	MCU_CE_REG_READ = 0xc0,
	MCU_CE_FWLOG_2_HOST = 0xc5,
	MCU_CE_CHIP_CONFIG = 0xca
};

enum {
	MCU_EVENT_LP_INFO = 0x07,
	MCU_EVENT_SCAN_DONE = 0x0d,
	MCU_EVENT_TX_DONE = 0x0f,
	MCU_EVENT_BSS_BEACON_LOSS = 0x13,
	MCU_EVENT_SCHED_SCAN_DONE = 0x23,
	MCU_EVENT_DBG_MSG = 0x27,
	MCU_EVENT_RSSI_NOTIFY = 0x96,
	MCU_EVENT_COREDUMP = 0xf0,
	MCU_UNI_EVENT_ROC = 0x27,
	MCU_EXT_EVENT_RATE_REPORT = 0x87
};

enum {
	PATCH_IS_DL = 1,
	PATCH_NOT_DL_SEM_SUCCESS = 2,
	PATCH_REL_SEM_SUCCESS = 3
};

static const u32 MT_RXD_SIZE = 36;		/* mt76_connac2_mcu_rxd */
static const u32 MT_MCU_TIMEOUT = 3000;
static const u32 FW_CHUNK = 4096;
static const u32 MT_CONN_ON_MISC = 0x7c0600f0;
static const u32 MT_TOP_MISC2_FW_N9_RDY = 3;
static const u32 MT_PSE_BASE = 0x820c8000;
static const u32 MCU_PATCH_ADDRESS = 0x200000;

static const u32 CONNECTION_INFRA_STA = MT_BIT(0) | MT_BIT(16);
static const u32 CONNECTION_INFRA_AP = MT_BIT(1) | MT_BIT(16);

/* --- Orden en construccion: dev->cmd, siempre en little-endian ------------- */

static void cmd_begin(mt7921_dev* dev) { dev->cmd_len = 0; }

/* n bytes a cero; NULL no ocurre con los tamanos de este archivo */
static u8* cmd_zero(mt7921_dev* dev, u32 n)
{
	u8* p = dev->cmd + dev->cmd_len;

	if (dev->cmd_len + n > sizeof(dev->cmd))
		return dev->cmd;	/* imposible: las longitudes son constantes */
	memset(p, 0, n);
	dev->cmd_len += n;
	return p;
}

static u8* cmd_tlv(mt7921_dev* dev, u16 tag, u32 len)
{
	u8* p = cmd_zero(dev, len);

	WbPutLe16(p, tag);
	WbPutLe16(p + 2, len);
	return p;
}

static void le16_add(u8* p, u32 v) { WbPutLe16(p, WbLe16(p) + v); }

static int cmd_send(mt7921_dev* dev, u32 cmd, bool wait)
{
	return mt7921_mcu_send(dev, cmd, dev->cmd, dev->cmd_len, wait);
}

/* --- Envio y respuesta ---------------------------------------------------- */

static bool is_uni_event(u32 cmd)
{
	return cmd == MT_MCU_UNI(MCU_UNI_DEV_INFO_UPDATE) || cmd == MT_MCU_UNI(MCU_UNI_BSS_INFO_UPDATE) ||
	       cmd == MT_MCU_UNI(MCU_UNI_STA_REC_UPDATE);
}

/* MT_EAGAIN: la respuesta era de otra orden, hay que seguir esperando. */
static int parse_response(mt7921_dev* dev, u32 cmd)
{
	const u8* p = dev->reply;
	const u32 len = dev->reply_len;

	if (cmd == MT_MCU_CMD(MCU_CMD_PATCH_SEM_CONTROL) || cmd == MT_MCU_CMD(MCU_CMD_PATCH_FINISH_REQ))
		return len < MT_RXD_SIZE - 3 ? MT_EINVAL : p[MT_RXD_SIZE - 4];
	if (len < MT_RXD_SIZE)
		return MT_EINVAL;
	if (is_uni_event(cmd)) {
		if (len < MT_RXD_SIZE + 8)
			return MT_EINVAL;
		if (p[MT_RXD_SIZE] != (cmd & 0xff))
			return MT_EAGAIN;
		return WbLe32(p + MT_RXD_SIZE + 4) != 0 ? MT_EIO : 0;
	}
	return 0;
}

/* Cabecera USB y descriptor de la orden. Devuelve lo que ocupan. */
static u32 fill_message(u8* head, u32 cmd, u8 seq, u32 len)
{
	const bool uni = (cmd & 0x20000ul) != 0;
	const u32 txd_len = uni ? 48 : 64;
	u8* t = head + MT7921_USB_HDR;

	memset(head, 0, MT7921_USB_HDR + 64);
	WbPutLe32(head, txd_len + len);
	WbPutLe32(t, (txd_len + len) | (2ul << 23) | (0x20ul << 25));	/* CMD, MT_TX_MCU_PORT_RX_Q0 */
	WbPutLe32(t + 4, MT_BIT(31) | (1ul << 16));			/* formato largo, HDR_FORMAT_CMD */
	WbPutLe16(t + 32, txd_len + len - 32);
	if (uni) {
		WbPutLe16(t + 34, cmd & 0xff);
		t[37] = 0xa0;		/* MCU_PKT_ID */
		t[39] = seq;
		t[43] = 7;		/* MCU_CMD_UNI_EXT_ACK */
		return MT7921_USB_HDR + txd_len;
	}
	const u8 ext = static_cast<u8>(cmd >> 8);
	WbPutLe16(t + 34, 0x8000 | (0x20 << 10));	/* MCU_PQ_ID */
	t[36] = static_cast<u8>(cmd);
	t[37] = 0xa0;
	if (ext != 0 || (cmd & 0x40000ul) != 0)
		t[38] = (cmd & MT_MCU_QUERY) != 0 ? 0 : 1;	/* MCU_Q_QUERY, MCU_Q_SET */
	else
		t[38] = 3;					/* MCU_Q_NA */
	t[39] = seq;
	t[41] = ext;
	t[43] = ext != 0 ? 1 : 0;
	return MT7921_USB_HDR + txd_len;
}

int mt7921_mcu_send(mt7921_dev* dev, u32 cmd, const u8* data, u32 len, bool wait)
{
	u8 head[MT7921_USB_HDR + 64];

	if (mt76_dead(&dev->bus))
		return MT_EIO;
	do {
		dev->seq = static_cast<u8>((dev->seq + 1) & 0xf);
	} while (dev->seq == 0);
	const u8 seq = dev->seq;
	const u32 head_len = fill_message(head, cmd, seq, len);
	const u32 total = head_len + len;

	dev->replied = false;
	dev->wait_seq = wait ? seq : 0;
	if (!mt76u_bulk_msg(&dev->bus, MT_EP_OUT_INBAND_CMD, head, head_len, data, len,
			    ((total + 3) & ~3ul) + 4 - total)) {
		dev->wait_seq = 0;
		return MT_EIO;
	}
	if (!wait)
		return 0;

	const u32 start = mt76_now(&dev->bus);
	int ret = MT_ETIMEDOUT;
	while (!mt76_dead(&dev->bus)) {
		dev->bus.io.pump_rx(dev->bus.io.user);
		if (dev->replied) {
			ret = parse_response(dev, cmd);
			if (ret != MT_EAGAIN)
				break;
			dev->replied = false;
			ret = MT_ETIMEDOUT;
		}
		if (mt76_now(&dev->bus) - start > MT_MCU_TIMEOUT) {
			mt76_log(&dev->bus, true, "El firmware no responde a la orden %05X.",
				 static_cast<unsigned>(cmd));
			dev->bus.dead = true;
			break;
		}
		mt76_udelay(&dev->bus, 1000);
	}
	dev->wait_seq = 0;
	return ret;
}

static void roc_event(mt7921_dev* dev, const u8* data, u32 len)
{
	const u8* grant = data + MT_RXD_SIZE + 4;

	if (len < MT_RXD_SIZE + 4 + 20 || WbLe16(grant) != 0)	/* UNI_EVENT_ROC_GRANT */
		return;
	if (!dev->roc || grant[5] != dev->roc_token)		/* de una reserva ya soltada */
		return;
	dev->roc_grant = true;
	dev->roc_end = mt76_now(&dev->bus) + WbLe32(grant + 16);
}

/* Un evento del firmware. false: no era una respuesta esperada ni un aviso conocido. */
bool mt7921_mcu_event(mt7921_dev* dev, const u8* data, u32 len)
{
	if (len < MT_RXD_SIZE - 3)
		return false;
	const u8 eid = data[28], seq = data[29], option = data[30], ext_eid = data[32];

	if ((option & 4) != 0) {	/* MCU_UNI_CMD_UNSOLICITED_EVENT */
		if (eid == MCU_UNI_EVENT_ROC)
			roc_event(dev, data, len);
		return true;
	}
	if (eid != 0x6) {
		switch (eid) {
		case MCU_EVENT_SCAN_DONE:
			if (dev->scanning)
				dev->scan_done = true;
			return true;
		case MCU_EVENT_COREDUMP:
			dev->fw_crash = true;
			return true;
		case MCU_EVENT_BSS_BEACON_LOSS:
		case MCU_EVENT_SCHED_SCAN_DONE:
		case MCU_EVENT_RSSI_NOTIFY:
		case MCU_EVENT_TX_DONE:
		case MCU_EVENT_DBG_MSG:
		case MCU_EVENT_LP_INFO:
			return true;
		default:
			break;
		}
		if (ext_eid == MCU_EXT_EVENT_RATE_REPORT || seq == 0)
			return true;
	}
	if (dev->wait_seq == 0 || seq != dev->wait_seq || dev->replied)
		return false;
	dev->reply_len = len < sizeof(dev->reply) ? len : sizeof(dev->reply);
	memcpy(dev->reply, data, dev->reply_len);
	dev->replied = true;
	return true;
}

/* --- Firmware ------------------------------------------------------------- */

static const u32 FW_TRAILER = 36, FW_REGION = 40, PATCH_HDR = 96, PATCH_SEC = 64;
enum { FW_FEATURE_OVERRIDE_ADDR = 0x20, FW_FEATURE_NON_DL = 0x40 };

const char* mt7921_check_firmware(const mt7921_fw* fw, bool* cnm)
{
	const u8* p = fw->patch;
	u32 i, sum = 0;

	*cnm = false;
	if (fw->patch_len < PATCH_HDR)
		return "el parche esta incompleto";
	const u32 sections = WbBe32(p + 44);
	if (sections == 0 || sections > 32 || fw->patch_len < PATCH_HDR + sections * PATCH_SEC)
		return "el parche no es valido";
	for (i = 0; i < sections; i++) {
		const u8* s = p + PATCH_HDR + i * PATCH_SEC;
		const u32 offs = WbBe32(s + 4), len = WbBe32(s + 16);
		if ((WbBe32(s) & 0xffff) != 2 || offs > fw->patch_len || len > fw->patch_len - offs)
			return "el parche no es valido";
	}

	if (fw->ram_len < FW_TRAILER)
		return "el firmware esta incompleto";
	const u8* t = fw->ram + fw->ram_len - FW_TRAILER;
	const u32 regions = t[2];
	if (regions == 0 || regions > (fw->ram_len - FW_TRAILER) / FW_REGION)
		return "el firmware no es valido";
	const u32 avail = fw->ram_len - FW_TRAILER - regions * FW_REGION;
	for (i = 0; i < regions; i++) {
		const u32 len = WbLe32(fw->ram + avail + i * FW_REGION + 20);
		if (len > avail - sum)
			return "el firmware no es valido";
		sum += len;
	}

	/* Etiquetas detras de las regiones: ahi dice si reparte canales. */
	if (avail - sum < 20)
		return NULL;
	const u8* d = fw->ram + sum + 16;
	const u8* end = fw->ram + avail;
	if (WbLe16(d) > static_cast<u32>(end - d - 4))
		return NULL;
	end = d + 4 + WbLe16(d);
	d += 4;
	while (end - d >= 4) {
		const u32 len = WbLe16(d), pad = d[2];
		const u8 tag = d[3];
		d += 4;
		if (len + pad > static_cast<u32>(end - d))
			break;
		if (tag == 4 && len >= 16) {		/* MT792x_FW_TAG_FEATURE */
			*cnm = (d[1] & 0x80) != 0;	/* MT792x_FW_CAP_CNM */
			break;
		}
		d += len + pad;
	}
	return NULL;
}

static int patch_sem(mt7921_dev* dev, bool get)
{
	u8 b[4];

	WbPutLe32(b, get ? 1 : 0);
	return mt7921_mcu_send(dev, MT_MCU_CMD(MCU_CMD_PATCH_SEM_CONTROL), b, 4, true);
}

static int init_download(mt7921_dev* dev, u32 addr, u32 len, u32 mode)
{
	u8 b[12];

	WbPutLe32(b, addr);
	WbPutLe32(b + 4, len);
	WbPutLe32(b + 8, mode);
	return mt7921_mcu_send(dev, addr == MCU_PATCH_ADDRESS || addr == 0x900000
				    ? MT_MCU_CMD(MCU_CMD_PATCH_START_REQ)
				    : MT_MCU_CMD(MCU_CMD_TARGET_ADDRESS_LEN_REQ), b, 12, true);
}

/* FW_SCATTER: sin descriptor, por la cola de datos. */
static int send_firmware(mt7921_dev* dev, const u8* data, u32 len)
{
	while (len != 0) {
		const u32 n = len < FW_CHUNK ? len : FW_CHUNK;
		u8 head[4];

		WbPutLe32(head, n);
		if (!mt76u_bulk_msg(&dev->bus, MT_EP_OUT_AC_BE, head, 4, data, n, ((n + 3) & ~3ul) + 4 - n))
			return MT_EIO;
		data += n;
		len -= n;
	}
	/* La orden siguiente va por otro endpoint y podria adelantarse. */
	if (!dev->bus.io.bulk_idle(dev->bus.io.user, 1000)) {
		dev->bus.dead = true;
		return MT_EIO;
	}
	return 0;
}

static u32 patch_mode(u32 info)
{
	const u32 mode = MT_BIT(31);		/* DL_MODE_NEED_RSP */

	if (info == 0xffffffff)
		return mode;
	switch (info >> 24) {
	case 1:					/* AES */
		return mode | MT_BIT(0) | MT_BIT(3) | ((info & 3) << 1);
	case 2:					/* SCRAMBLE */
		return mode | MT_BIT(0) | MT_BIT(3) | MT_BIT(6);
	default:
		return mode;
	}
}

static int load_patch(mt7921_dev* dev, const mt7921_fw* fw)
{
	int ret = patch_sem(dev, true);

	if (ret == PATCH_IS_DL)
		return 0;
	if (ret != PATCH_NOT_DL_SEM_SUCCESS)
		return ret < 0 ? ret : MT_EAGAIN;

	const u32 sections = WbBe32(fw->patch + 44);
	ret = 0;
	for (u32 i = 0; i < sections && ret == 0; i++) {
		const u8* s = fw->patch + PATCH_HDR + i * PATCH_SEC;
		const u32 len = WbBe32(s + 16);

		ret = init_download(dev, WbBe32(s + 12), len, patch_mode(WbBe32(s + 20)));
		if (ret == 0)
			ret = send_firmware(dev, fw->patch + WbBe32(s + 4), len);
	}
	if (ret == 0) {
		u8 b[4] = { 0, 0, 0, 0 };	/* sin comprobar el CRC */
		ret = mt7921_mcu_send(dev, MT_MCU_CMD(MCU_CMD_PATCH_FINISH_REQ), b, 4, true);
	}
	/* Siempre: con el semaforo tomado, el Bluetooth no podria cargar su parche. */
	const int sem = patch_sem(dev, false);
	return ret != 0 ? ret : sem == PATCH_REL_SEM_SUCCESS ? 0 : sem < 0 ? sem : MT_EAGAIN;
}

static int load_ram(mt7921_dev* dev, const mt7921_fw* fw)
{
	const u8* t = fw->ram + fw->ram_len - FW_TRAILER;
	const u8* data = fw->ram;
	const u32 regions = t[2];
	u32 over = 0;
	int ret;

	memcpy(dev->fw_ver, t + 17, 15);		/* fecha de compilacion */
	dev->fw_ver[15] = '\0';
	for (u32 i = 0; i < regions; i++) {
		const u8* r = t - (regions - i) * FW_REGION;
		const u32 addr = WbLe32(r + 16), len = WbLe32(r + 20);
		const u8 feature = r[24];

		if ((feature & FW_FEATURE_NON_DL) == 0) {
			/* cifrado, indice de clave, modo; mt76_connac_mcu_gen_dl_mode */
			u32 mode = MT_BIT(31);
			if ((feature & 1) != 0)
				mode |= MT_BIT(0) | MT_BIT(3);
			if ((feature & 0x10) != 0)
				mode |= MT_BIT(6);
			mode |= feature & 6;
			if ((feature & FW_FEATURE_OVERRIDE_ADDR) != 0)
				over = addr;
			ret = init_download(dev, addr, len, mode);
			if (ret == 0)
				ret = send_firmware(dev, data, len);
			if (ret != 0)
				return ret;
		}
		data += len;
	}
	u8 b[8];
	WbPutLe32(b, over != 0 ? 1 : 0);
	WbPutLe32(b + 4, over);
	return mt7921_mcu_send(dev, MT_MCU_CMD(MCU_CMD_FW_START_REQ), b, 8, true);
}

int mt7921_mcu_load(mt7921_dev* dev, const mt7921_fw* fw)
{
	int ret = load_patch(dev, fw);

	if (ret == 0)
		ret = load_ram(dev, fw);
	if (ret == 0 && !mt7921_poll(dev, MT_CONN_ON_MISC, MT_TOP_MISC2_FW_N9_RDY, MT_TOP_MISC2_FW_N9_RDY, 1500))
		ret = MT_ETIMEDOUT;
	return ret;
}

int mt7921_mcu_capability(mt7921_dev* dev)
{
	const int ret = mt7921_mcu_send(dev, MT_MCU_CE(MCU_CE_GET_NIC_CAPAB), NULL, 0, true);

	if (ret != 0)
		return ret;
	const u8* p = dev->reply + MT_RXD_SIZE;
	u32 left = dev->reply_len - MT_RXD_SIZE;
	if (left < 4)
		return MT_EINVAL;
	u32 n = WbLe16(p);
	p += 4;
	left -= 4;
	while (n-- != 0 && left >= 8) {
		const u32 type = WbLe32(p), len = WbLe32(p + 4);
		p += 8;
		left -= 8;
		if (len > left)
			break;
		if (type == 7 && len >= 6) {		/* MT_NIC_CAP_MAC_ADDR */
			memcpy(dev->mac, p, 6);
		} else if (type == 8 && len >= 11) {	/* MT_NIC_CAP_PHY */
			dev->ht = p[0] != 0;
			dev->vht = p[1] != 0;
			dev->max_bw = p[3];
			dev->nss = p[4];
			dev->tx_ldpc = p[6] != 0;
			dev->rx_ldpc = p[7] != 0;
			dev->tx_stbc = p[8] != 0;
			dev->rx_stbc = p[9] != 0;
			dev->has_2ghz = (p[10] & 1) != 0;
			dev->has_5ghz = (p[10] & 2) != 0;
		}
		p += len;
		left -= len;
	}
	return dev->nss == 0 || dev->nss > 4 || (!dev->has_2ghz && !dev->has_5ghz) ? MT_EINVAL : 0;
}

/* Proteccion termica y registros del firmware, como mt7921_run_firmware. */
int mt7921_mcu_after_fw(mt7921_dev* dev)
{
	cmd_begin(dev);
	u8* p = cmd_zero(dev, 328);		/* mt76_connac_config */
	_snprintf(reinterpret_cast<char*>(p + 8), 64, "DowngradeTxStreamTemp %d %d", 105, 115);
	int ret = cmd_send(dev, MT_MCU_CE(MCU_CE_CHIP_CONFIG), false);
	if (ret != 0)
		return ret;
	/* El original los pide (1); aqui nadie los lee y gastarian USB. */
	u8 off[4] = { 0, 0, 0, 0 };
	ret = mt7921_mcu_send(dev, MT_MCU_CE(MCU_CE_FWLOG_2_HOST), off, 4, false);
	if (ret != 0)
		return ret;
	u8 efuse[4] = { 0, 1, 0, 0 };		/* EE_MODE_EFUSE, EE_FORMAT_WHOLE */
	return mt7921_mcu_send(dev, MT_MCU_EXT(MCU_EXT_EFUSE_BUFFER_MODE), efuse, 4, true);
}

/* --- Puesta en marcha ----------------------------------------------------- */

static int set_channel_domain(mt7921_dev* dev)
{
	u32 count[2] = { 0, 0 };

	cmd_begin(dev);
	u8* hdr = cmd_zero(dev, 12);
	hdr[0] = static_cast<u8>(dev->reg->cc[0]);
	hdr[1] = static_cast<u8>(dev->reg->cc[1]);
	hdr[5] = 3;		/* BW_20_40_80_160M */
	hdr[6] = 3;
	for (u8 band = 0; band < WIFI_BAND_COUNT; band++) {
		for (u32 ch = 1; ch <= 177; ch++) {
			WifiChanDef def;
			if (!WifiReg_Channel(dev->reg, band, static_cast<u8>(ch), &def))
				continue;
			u8* p = cmd_zero(dev, 8);
			WbPutLe16(p, ch);
			WbPutLe32(p + 4, def.passive ? MT_BIT(1) : 0);	/* IEEE80211_CHAN_NO_IR */
			count[band]++;
		}
	}
	hdr[8] = static_cast<u8>(count[0]);
	hdr[9] = static_cast<u8>(count[1]);
	return cmd_send(dev, MT_MCU_CE(MCU_CE_SET_CHAN_DOMAIN), false);
}

/* Limite en pasos de 0,5 dB. Los numeros intermedios (38, 42...) son centros de
 * canales anchos: vale el de cualquiera de sus canales de 20 MHz.
 */
static u8 channel_power(const mt7921_dev* dev, u8 band, u8 ch)
{
	static const s8 near_by[] = { 0, -2, 2, -6, 6 };
	WifiChanDef def;

	for (u32 i = 0; i < MT_COUNT(near_by); i++) {
		if (band == WIFI_BAND_2G && i != 0)
			break;
		if (WifiReg_Channel(dev->reg, band, static_cast<u8>(ch + near_by[i]), &def))
			return static_cast<u8>(def.maxDbm > 63 ? 127 : def.maxDbm * 2);
	}
	return 28;		/* no se usa: prudente */
}

static int set_rate_txpower(mt7921_dev* dev, u8 band)
{
	static const u8 list_2g[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 };
	static const u8 list_5g[] = {
		36, 38, 40, 42, 44, 46, 48, 50, 52, 54, 56, 58, 60, 62, 64, 100, 102, 104, 106, 108, 110,
		112, 114, 116, 118, 120, 122, 124, 126, 128, 132, 134, 136, 138, 140, 142, 144, 149, 151,
		153, 155, 157, 159, 161, 165, 169, 173, 177
	};
	const u8* list = band == WIFI_BAND_5G ? list_5g : list_2g;
	const u32 n = band == WIFI_BAND_5G ? MT_COUNT(list_5g) : MT_COUNT(list_2g);

	for (u32 i = 0; i < n; i += 8) {
		const u32 num = n - i < 8 ? n - i : 8;

		cmd_begin(dev);
		u8* h = cmd_zero(dev, 44);	/* mt76_connac_tx_power_limit_tlv */
		h[4] = static_cast<u8>(num);
		h[5] = static_cast<u8>(band + 1);
		h[6] = i + num == n && (band == WIFI_BAND_5G || !dev->has_5ghz);
		h[8] = static_cast<u8>(dev->reg->cc[0]);
		h[9] = static_cast<u8>(dev->reg->cc[1]);
		for (u32 j = 0; j < num; j++) {
			u8* s = cmd_zero(dev, 162);
			s[0] = list[i + j];
			memset(s + 1, channel_power(dev, band, list[i + j]), 161);
			if (band == WIFI_BAND_5G)
				memset(s + 1, 127, 4);	/* CCK: no hay */
		}
		int ret = cmd_send(dev, MT_MCU_CE(MCU_CE_SET_RATE_TX_POWER), false);
		if (ret != 0)
			return ret;
		/* leer un registro evita vaciar los bufferes del PSE */
		u8 b[8];
		memset(b, 0, sizeof(b));
		WbPutLe32(b, MT_PSE_BASE);
		ret = mt7921_mcu_send(dev, MT_MCU_CE(MCU_CE_REG_READ) | MT_MCU_QUERY, b, 8, true);
		if (ret != 0)
			return ret;
	}
	return 0;
}

int mt7921_mcu_chan_info(mt7921_dev* dev, u32 cmd)
{
	const WifiChanDef& c = dev->chan;
	const u8 mask = static_cast<u8>((1u << dev->nss) - 1);

	cmd_begin(dev);
	u8* p = cmd_zero(dev, 80);
	p[0] = c.primary;
	p[1] = c.center;
	p[2] = static_cast<u8>(c.widthMhz == 80 ? 2 : c.widthMhz == 40 ? 1 : 0);
	p[3] = dev->nss;
	p[4] = cmd == MT_MCU_EXT(MCU_EXT_SET_RX_PATH) ? mask : dev->nss;
	p[5] = cmd != MT_MCU_EXT(MCU_EXT_SET_RX_PATH) && c.passive ? 5 : 0;	/* CH_SWITCH_DFS, NORMAL */
	p[10] = c.band;
	return cmd_send(dev, cmd, true);
}

int mt7921_mcu_rx_filter(mt7921_dev* dev, u32 fif, u8 bit_op, u32 bit_map)
{
	cmd_begin(dev);
	u8* p = cmd_zero(dev, 68);
	p[4] = fif != 0 ? 1 : 2;
	WbPutLe32(p + 8, fif);
	WbPutLe32(p + 12, bit_map);
	p[16] = bit_op;
	return cmd_send(dev, MT_MCU_CE(MCU_CE_SET_RX_FILTER), false);
}

int mt7921_mcu_start(mt7921_dev* dev)
{
	u8 rts[12], on[4] = { 1, 0, 0, 0 };

	memset(rts, 0, sizeof(rts));
	rts[0] = 1;
	WbPutLe32(rts + 4, 0x92b);
	WbPutLe32(rts + 8, 2);
	int ret = mt7921_mcu_send(dev, MT_MCU_EXT(MCU_EXT_PROTECT_CTRL), rts, 12, true);
	if (ret == 0)
		ret = mt7921_mcu_send(dev, MT_MCU_EXT(MCU_EXT_MAC_INIT_CTRL), on, 4, true);
	if (ret == 0)
		ret = set_channel_domain(dev);
	if (ret == 0)
		ret = mt7921_mcu_chan_info(dev, MT_MCU_EXT(MCU_EXT_SET_RX_PATH));
	if (ret == 0 && dev->has_2ghz)
		ret = set_rate_txpower(dev, WIFI_BAND_2G);
	if (ret == 0 && dev->has_5ghz)
		ret = set_rate_txpower(dev, WIFI_BAND_5G);
	return ret;
}

/* --- Interfaz, red y punto de acceso --------------------------------------- */

static u8* bss_begin(mt7921_dev* dev)
{
	cmd_begin(dev);
	cmd_zero(dev, 4);			/* bss_idx 0 */
	return cmd_tlv(dev, 0, 32);		/* UNI_BSS_INFO_BASIC */
}

int mt7921_mcu_add_interface(mt7921_dev* dev)
{
	cmd_begin(dev);
	cmd_zero(dev, 4);
	u8* p = cmd_tlv(dev, 0, 12);		/* DEV_INFO_ACTIVE */
	p[4] = 1;
	memcpy(p + 6, dev->mac, 6);
	int ret = cmd_send(dev, MT_MCU_UNI(MCU_UNI_DEV_INFO_UPDATE), true);
	if (ret != 0)
		return ret;

	/* El original manda aqui el indice de estacion aun sin asignar: 0. */
	p = bss_begin(dev);
	p[4] = 1;
	WbPutLe32(p + 8, CONNECTION_INFRA_STA);
	p[12] = 1;
	return cmd_send(dev, MT_MCU_UNI(MCU_UNI_BSS_INFO_UPDATE), true);
}

static u8 phy_mode(const mt7921_dev* dev)
{
	if (dev->chan.band == WIFI_BAND_2G)
		return static_cast<u8>(0x06 | (dev->ht ? 0x08 : 0));		/* B, G, GN */
	return static_cast<u8>(0x01 | (dev->ht ? 0x10 : 0) | (dev->vht ? 0x20 : 0));	/* A, AN, AC */
}

/* mt76_connac_get_phy_mode_v2 */
static u8 phy_type(const mt7921_dev* dev, bool ht, bool vht)
{
	if (dev->chan.band == WIFI_BAND_2G)
		return static_cast<u8>(0x03 | (ht ? 0x10 : 0));
	return static_cast<u8>(0x08 | (ht ? 0x10 : 0) | (vht ? 0x20 : 0));
}

int mt7921_mcu_bss(mt7921_dev* dev, bool enable)
{
	const mt7921_peer& ap = dev->peer;
	u8* p = bss_begin(dev);

	p[4] = 1;
	WbPutLe32(p + 8, CONNECTION_INFRA_STA);
	p[12] = enable ? 0 : 1;
	if (enable)
		memcpy(p + 14, ap.addr, 6);
	WbPutLe16(p + 20, MT7921_WCID_VIF);
	WbPutLe16(p + 22, enable ? ap.beacon_interval : 0);
	p[24] = enable ? ap.dtim_period : 0;
	p[25] = phy_mode(dev);
	WbPutLe16(p + 26, MT7921_WCID_VIF);
	WbPutLe16(p + 28, phy_type(dev, dev->ht, dev->vht));
	p = cmd_tlv(dev, 15, 8);		/* UNI_BSS_INFO_QBSS */
	p[4] = enable && ap.qos;
	int ret = cmd_send(dev, MT_MCU_UNI(MCU_UNI_BSS_INFO_UPDATE), true);
	if (ret != 0)
		return ret;

	const WifiChanDef& c = dev->chan;
	cmd_begin(dev);
	cmd_zero(dev, 4);
	p = cmd_tlv(dev, 2, 16);		/* UNI_BSS_INFO_RLM */
	p[4] = c.primary;
	p[5] = c.center;
	p[7] = static_cast<u8>(c.widthMhz == 80 ? 2 : c.widthMhz == 40 ? 1 : 0);
	p[8] = dev->nss;
	p[9] = static_cast<u8>((1u << dev->nss) - 1);
	p[10] = 1;
	p[11] = c.widthMhz > 20 ? 4 : 0;
	p[12] = static_cast<u8>(c.primary < c.center ? 1 : c.primary > c.center ? 3 : 0);
	p[13] = c.band;
	return cmd_send(dev, MT_MCU_UNI(MCU_UNI_BSS_INFO_UPDATE), true);
}

static u8* sta_begin(mt7921_dev* dev, bool peer)
{
	cmd_begin(dev);
	u8* h = cmd_zero(dev, 8);		/* sta_req_hdr */
	h[1] = peer ? MT7921_WCID_STA : MT7921_WCID_VIF;
	h[4] = 1;
	h[5] = peer ? 0 : 0xe;
	return h;
}

static u8* sta_tlv(mt7921_dev* dev, u8* hdr, u16 tag, u32 len)
{
	le16_add(hdr + 2, 1);
	return cmd_tlv(dev, tag, len);
}

/* anidado en STA_REC_WTBL: cuenta en su cabecera y alarga el TLV exterior */
static u8* wtbl_tlv(mt7921_dev* dev, u8* outer, u16 tag, u32 len)
{
	le16_add(outer + 2, len);
	le16_add(outer + 4 + 2, 1);
	return cmd_tlv(dev, tag, len);
}

/* mt76_connac_mcu_sta_cmd. peer: el punto de acceso; si no, la propia interfaz. */
int mt7921_mcu_sta(mt7921_dev* dev, bool peer, bool enable, bool assoc)
{
	const mt7921_peer& ap = dev->peer;
	const bool ht = assoc && ap.ht, vht = assoc && ap.vht;
	u8* h = sta_begin(dev, peer);
	u8* p;

	if (peer) {
		p = sta_tlv(dev, h, 0, 20);		/* STA_REC_BASIC */
		WbPutLe32(p + 4, CONNECTION_INFRA_AP);
		p[8] = enable ? 2 : 0;			/* CONN_STATE_PORT_SECURE, DISCONNECT */
		p[9] = assoc && ap.qos;
		WbPutLe16(p + 10, assoc ? ap.aid : 0);
		memcpy(p + 12, ap.addr, 6);
		WbPutLe16(p + 18, enable && !assoc ? 3 : 1);	/* EXTRA_INFO_VER, NEW */
	}
	if (peer && enable) {
		if (ht) {
			p = sta_tlv(dev, h, 9, 8);	/* STA_REC_HT */
			WbPutLe16(p + 4, ap.ht_cap);
		}
		if (vht) {
			p = sta_tlv(dev, h, 10, 16);	/* STA_REC_VHT */
			WbPutLe32(p + 4, ap.vht_cap);
			WbPutLe16(p + 8, ap.vht_rx_map);
			WbPutLe16(p + 10, ap.vht_tx_map);
		}
		p = sta_tlv(dev, h, 0x15, 12);		/* STA_REC_PHY */
		WbPutLe16(p + 4, ap.basic_rates);
		p[6] = phy_type(dev, ht, vht);
		p[7] = ht ? static_cast<u8>(ap.ht_ampdu & 0x1f) : 0;
		p[9] = static_cast<u8>(2 * dev->rssi + 220);
		p = sta_tlv(dev, h, 1, 16);		/* STA_REC_RA */
		WbPutLe16(p + 4, dev->chan.band == WIFI_BAND_2G
				 ? static_cast<u32>(((ap.rates >> 4) << 6) | (ap.rates & 0xf))
				 : static_cast<u32>(ap.rates << 6));
		if (ht)
			memcpy(p + 6, ap.ht_rx_mask, 4);
		p = sta_tlv(dev, h, 7, 12);		/* STA_REC_STATE */
		p[8] = assoc ? 2 : 0;
		if (vht)
			p[9] = static_cast<u8>((dev->chan.widthMhz == 80 ? 2 : dev->chan.widthMhz == 40 ? 1 : 0) |
					       ((ap.ht_rx_mask[1] != 0 ? 1 : 0) << 4));
	}

	u8* outer = sta_tlv(dev, h, 13, 4);		/* STA_REC_WTBL */
	u8* w = cmd_zero(dev, 8);			/* wtbl_req_hdr */
	w[0] = peer ? MT7921_WCID_STA : MT7921_WCID_VIF;
	w[1] = 1;					/* WTBL_RESET_AND_SET */
	le16_add(outer + 2, 8);
	if (enable) {
		p = wtbl_tlv(dev, outer, 0, 20);	/* WTBL_GENERIC */
		memcpy(p + 4, ap.addr, 6);
		p[10] = peer ? 0 : 0xe;
		if (peer) {
			p[13] = assoc && ap.qos;
			WbPutLe16(p + 16, assoc ? ap.aid : 0);
		}
		p = wtbl_tlv(dev, outer, 1, 12);	/* WTBL_RX */
		p[5] = 1;
		p[6] = 1;
		p[7] = 1;
		p = wtbl_tlv(dev, outer, 6, 8);		/* WTBL_HDR_TRANS */
		p[4] = 1;				/* to_ds */
		p[6] = 1;				/* sin traducir al recibir */
		if (peer) {
			if (ht) {
				u8 af = static_cast<u8>(ap.ht_ampdu & 3);
				p = wtbl_tlv(dev, outer, 2, 12);	/* WTBL_HT */
				p[4] = 1;
				p[5] = static_cast<u8>(ap.ht_cap & 1);
				p[7] = static_cast<u8>((ap.ht_ampdu >> 2) & 7);
				if (vht) {
					const u8 vaf = static_cast<u8>((ap.vht_cap >> 23) & 7);
					if (vaf > af)
						af = vaf;
				}
				p[6] = af;
			}
			if (vht) {
				p = wtbl_tlv(dev, outer, 3, 12);	/* WTBL_VHT */
				p[4] = static_cast<u8>((ap.vht_cap >> 4) & 1);
				p[6] = 1;
			}
			p = wtbl_tlv(dev, outer, 13, 8);		/* WTBL_SMPS */
			p[4] = ht && ((ap.ht_cap >> 2) & 3) == 1;	/* dinamico */
		}
	}
	return cmd_send(dev, MT_MCU_UNI(MCU_UNI_STA_REC_UPDATE), true);
}

/* key NULL: borrarla. La de grupo cuelga de la propia interfaz. */
int mt7921_mcu_key(mt7921_dev* dev, bool pairwise, u8 index, const u8* key, const u8* igtk)
{
	u8* h = sta_begin(dev, pairwise);
	u8* p = sta_tlv(dev, h, 17, 80);		/* STA_REC_KEY_V2 */

	if (key) {
		WbPutLe16(p + 2, 44);
		p[4] = 0;				/* SET_KEY */
		p[5] = 1;
		p[8] = 5;				/* MCU_CIPHER_AES_CCMP */
		p[9] = 36;
		p[10] = index;
		p[11] = 16;
		memcpy(p + 12, key, 16);
		if (igtk) {
			WbPutLe16(p + 2, 80);
			p[5] = 2;
			p[44] = 10;			/* MCU_CIPHER_BIP_CMAC_128 */
			p[45] = 36;
			p[47] = 16;
			memcpy(p + 48, igtk, 16);
		}
	} else {
		WbPutLe16(p + 2, 8);
		p[4] = 1;				/* DISABLE_KEY */
	}
	const int ret = cmd_send(dev, MT_MCU_UNI(MCU_UNI_STA_REC_UPDATE), true);
	Wifi_SecureZero(dev->cmd, sizeof(dev->cmd));
	return ret;
}

int mt7921_mcu_roc(mt7921_dev* dev, u32 ms)
{
	const WifiChanDef& c = dev->chan;
	const u8 bw = static_cast<u8>(c.widthMhz == 80 ? 2 : c.widthMhz == 40 ? 1 : 0);

	cmd_begin(dev);
	cmd_zero(dev, 4);
	u8* p = cmd_tlv(dev, 0, 24);			/* UNI_ROC_ACQUIRE */
	p[5] = ++dev->roc_token;
	p[6] = c.primary;
	if (c.widthMhz >= 40) {
		/* canal secundario de 40 MHz: por encima (1) o por debajo (3) */
		const u8 low = static_cast<u8>(c.band == WIFI_BAND_5G ? ((c.primary - (c.primary >= 149 ? 149 : 36)) & 4) == 0
								      : c.primary < c.center);
		p[7] = low ? 1 : 3;
	}
	p[8] = static_cast<u8>(c.band + 1);
	p[9] = bw;
	p[10] = c.center;
	p[12] = bw;
	p[13] = c.center;
	p[15] = 0;					/* MT7921_ROC_REQ_JOIN */
	WbPutLe32(p + 16, ms);
	p[20] = 0xff;
	return cmd_send(dev, MT_MCU_UNI(MCU_UNI_ROC), false);
}

int mt7921_mcu_roc_abort(mt7921_dev* dev)
{
	cmd_begin(dev);
	cmd_zero(dev, 4);
	u8* p = cmd_tlv(dev, 1, 12);			/* UNI_ROC_ABORT */
	p[5] = dev->roc_token;
	p[6] = 0xff;
	return cmd_send(dev, MT_MCU_UNI(MCU_UNI_ROC), false);
}

int mt7921_mcu_bss_abort(mt7921_dev* dev)
{
	u8 b[4] = { 0, 0, 0, 0 };

	return mt7921_mcu_send(dev, MT_MCU_CE(MCU_CE_SET_BSS_ABORT), b, 4, false);
}

/* Contencion por defecto de 802.11e; solo se usa la cola BE. */
int mt7921_mcu_edca(mt7921_dev* dev)
{
	static const u16 ac[4][4] = {	/* cw_min, cw_max, txop, aifs; BE, BK, VI, VO */
		{ 15, 1023, 0, 3 }, { 15, 1023, 0, 7 }, { 7, 15, 94, 2 }, { 3, 7, 47, 2 }
	};

	cmd_begin(dev);
	u8* p = cmd_zero(dev, 44);
	for (u32 i = 0; i < 4; i++)
		for (u32 j = 0; j < 4; j++)
			WbPutLe16(p + i * 10 + j * 2, ac[i][j]);
	p[41] = dev->peer.qos;
	return cmd_send(dev, MT_MCU_CE(MCU_CE_SET_EDCA_PARMS), false);
}

/* --- Busqueda ------------------------------------------------------------- */

int mt7921_mcu_hw_scan(mt7921_dev* dev, const WifiScanRequest* req)
{
	const u32 n = req->channelCount > 64 ? 64 : static_cast<u32>(req->channelCount);

	dev->scan_seq = static_cast<u8>((dev->scan_seq + 1) & 0x7f);
	cmd_begin(dev);
	u8* p = cmd_zero(dev, 1186);			/* mt76_connac_hw_scan_req */
	p[0] = dev->scan_seq;
	p[2] = 1;					/* activa donde el pais lo permite */
	p[5] = 2;
	p[6] = 0x20;					/* SCAN_FUNC_SPLIT_SCAN */
	p[7] = 1;
	p[3] = 1;					/* sin nombre: todas */
	if (req->ssid && req->ssidLen != 0) {
		/* La oculta y ademas las demas: BIT(2) solo, sin ssid_type_ext. */
		p[3] = 4;
		p[4] = 1;
		WbPutLe32(p + 8, req->ssidLen);
		memcpy(p + 12, req->ssid, req->ssidLen);
	}
	p[158] = 4;					/* canales indicados */
	p[159] = static_cast<u8>(n < 32 ? n : 32);
	p[826] = static_cast<u8>(n > 32 ? n - 32 : 0);
	for (u32 i = 0; i < n; i++) {
		u8* ch = i < 32 ? p + 160 + i * 2 : p + 830 + (i - 32) * 2;
		ch[0] = static_cast<u8>(req->channels[i].band + 1);
		ch[1] = req->channels[i].primary;
	}
	memset(p + 1110, 0xff, 6);
	return cmd_send(dev, MT_MCU_CE(MCU_CE_START_HW_SCAN), false);
}

int mt7921_mcu_cancel_scan(mt7921_dev* dev)
{
	u8 b[4] = { 0, 0, 0, 0 };

	b[0] = dev->scan_seq;
	return mt7921_mcu_send(dev, MT_MCU_CE(MCU_CE_CANCEL_HW_SCAN), b, 4, false);
}
