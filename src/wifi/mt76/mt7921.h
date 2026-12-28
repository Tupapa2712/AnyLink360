/* SPDX-License-Identifier: BSD-3-Clause-Clear */
/* Copyright (C) 2020-2023 MediaTek Inc.
 *
 * Author: Lorenzo Bianconi <lorenzo@kernel.org>
 */
/* Modificado para AnyLink 360: el camino USB de MT7921 en mt76 (mt7921/, mt792x_*
 * y mt76_connac*, commit ddead0a725de) para una sola interfaz de estacion y sin
 * mac80211. El firmware elige las velocidades y hace la busqueda; aqui quedan las
 * ordenes al MCU y los descriptores. Sin HE (802.11ax) ni agregacion.
 */
#pragma once

#include "mt76_io.h"
#include "../wifi_regdom.h"

/* Ordenes: identificador, extendido y variante, como __MCU_CMD_FIELD_*. */
#define MT_MCU_CMD(id) (id)
#define MT_MCU_EXT(ext) (0xedul | ((ext) << 8))
#define MT_MCU_QUERY 0x10000ul
#define MT_MCU_UNI(id) ((id) | 0x20000ul)
#define MT_MCU_CE(id) ((id) | 0x40000ul)

enum {
	MT7921_TXD_SIZE = 64,
	MT7921_USB_HDR = 4,
	MT7921_REPLY_MAX = 1024,
	MT7921_CMD_MAX = 1400,
	MT7921_WCID_STA = 1,	/* el punto de acceso */
	MT7921_WCID_VIF = 19	/* difusion y claves de grupo */
};

struct mt7921_fw {
	const u8* patch;
	u32 patch_len;
	const u8* ram;
	u32 ram_len;
};

struct mt7921_rx {
	u8 band;
	u8 channel;
	s8 rssi;
	bool decrypted;		/* MIC comprobado y quitado; la trama trae cabecera CCMP */
	bool same_mpdu;		/* otra subtrama del A-MSDU anterior */
};

enum mt7921_rx_kind {
	MT7921_RX_NONE,		/* atendido, o para tirar */
	MT7921_RX_FRAME
};

typedef mt76_peer mt7921_peer;

struct mt7921_dev {
	mt76_bus bus;
	const WifiRegDomain* reg;
	u32 chip, rev;
	char fw_ver[32];

	u8 mac[6];
	bool mac_valid;
	bool has_2ghz, has_5ghz, ht, vht;
	u8 nss, max_bw;
	bool tx_ldpc, rx_ldpc, tx_stbc, rx_stbc;
	bool cnm;		/* el firmware reparte canales: hay que pedirselo (ROC) */
	bool running;

	u8 seq;
	u8 wait_seq;		/* 0: no se espera nada */
	bool replied;
	u32 reply_len;
	u8 reply[MT7921_REPLY_MAX];
	u8 cmd[MT7921_CMD_MAX];
	u32 cmd_len;

	WifiChanDef chan;
	mt7921_peer peer;
	bool sta;		/* el firmware conoce al punto de acceso */
	bool assoc;
	u8 keys;		/* bit 0: de pareja; 1: de grupo */
	u8 gtk[16];		/* la IGTK se instala junto a ella */
	u8 gtk_index;
	s8 rssi;
	bool roc, roc_grant;
	u8 roc_token;
	u32 roc_end;
	u8 scan_seq;
	bool scanning, scan_done;

	bool fw_crash;
	u16 last_seq;		/* para reconocer subtramas de un A-MSDU */
	u32 unknown_events;
};

/* Arranque completo. NULL o el motivo; *bad_file si la culpa es de los archivos. */
const char* mt7921_open(mt7921_dev* dev, const mt76_io* io, const mt7921_fw* fw, const WifiRegDomain* reg,
			const u8 fallback_mac[6], bool* bad_file);
void mt7921_close(mt7921_dev* dev);
const char* mt7921_check_firmware(const mt7921_fw* fw, bool* cnm);

void mt7921_tick(mt7921_dev* dev);
bool mt7921_scan(mt7921_dev* dev, const WifiScanRequest* req);
void mt7921_cancel_scan(mt7921_dev* dev);
/* Prepara el enlace con dev->peer.addr en dev->chan. */
bool mt7921_join(mt7921_dev* dev);
bool mt7921_assoc(mt7921_dev* dev);	/* con dev->peer completo */
void mt7921_leave(mt7921_dev* dev);
bool mt7921_set_key(mt7921_dev* dev, bool pairwise, u8 index, const u8* key);
bool mt7921_set_igtk(mt7921_dev* dev, const u8* key);
/* La clave de grupo ya esta puesta, o no hace falta: se suelta la reserva de canal. */
void mt7921_authorized(mt7921_dev* dev);

bool mt7921_tx(mt7921_dev* dev, const u8* frame, u32 len, bool data, bool encrypt, bool low_rate);
/* Descriptor de una trama; para las pruebas tambien. */
void mt7921_write_txwi(const mt7921_dev* dev, u8* txwi, const u8* frame, u32 len, bool data, bool encrypt,
		       bool low_rate);

/* Un paquete recibido. Con MT7921_RX_FRAME, *frame y *frame_len la situan dentro
 * de data. events_only: si es una trama, no la toca.
 */
mt7921_rx_kind mt7921_rx_packet(mt7921_dev* dev, u8* data, u32 len, bool events_only, u8** frame,
				u32* frame_len, mt7921_rx* rx);

/* --- interno: mt7921_mcu.cpp --- */
u32 mt7921_rr(mt7921_dev* dev, u32 addr);
void mt7921_wr(mt7921_dev* dev, u32 addr, u32 val);
void mt7921_rmw(mt7921_dev* dev, u32 addr, u32 mask, u32 val);
bool mt7921_poll(mt7921_dev* dev, u32 addr, u32 mask, u32 val, u32 ms);
int mt7921_mcu_send(mt7921_dev* dev, u32 cmd, const u8* data, u32 len, bool wait);
bool mt7921_mcu_event(mt7921_dev* dev, const u8* data, u32 len);
int mt7921_mcu_load(mt7921_dev* dev, const mt7921_fw* fw);
int mt7921_mcu_capability(mt7921_dev* dev);
int mt7921_mcu_after_fw(mt7921_dev* dev);
int mt7921_mcu_start(mt7921_dev* dev);
int mt7921_mcu_add_interface(mt7921_dev* dev);
int mt7921_mcu_chan_info(mt7921_dev* dev, u32 cmd);
int mt7921_mcu_rx_filter(mt7921_dev* dev, u32 fif, u8 bit_op, u32 bit_map);
int mt7921_mcu_bss(mt7921_dev* dev, bool enable);
int mt7921_mcu_sta(mt7921_dev* dev, bool peer, bool enable, bool assoc);
int mt7921_mcu_key(mt7921_dev* dev, bool pairwise, u8 index, const u8* key, const u8* igtk = 0);
int mt7921_mcu_roc(mt7921_dev* dev, u32 ms);
int mt7921_mcu_roc_abort(mt7921_dev* dev);
int mt7921_mcu_bss_abort(mt7921_dev* dev);
int mt7921_mcu_edca(mt7921_dev* dev);
int mt7921_mcu_hw_scan(mt7921_dev* dev, const WifiScanRequest* req);
int mt7921_mcu_cancel_scan(mt7921_dev* dev);
