/* SPDX-License-Identifier: BSD-3-Clause-Clear */
/*
 * Copyright (C) 2016 Felix Fietkau <nbd@nbd.name>
 * Copyright (C) 2018 Lorenzo Bianconi <lorenzo.bianconi83@gmail.com>
 */
/* Modificado para AnyLink 360: acceso a registros y peticiones USB de mt76
 * (mt76.h, usb.c y util.c, commit ddead0a725de), sin el nucleo de Linux. Licencia en
 * third_party/licenses/BSD-3-Clause-Clear-mt76.txt.
 *
 * Los descriptores se escriben byte a byte: la consola es big-endian y asi no
 * hay conversiones que olvidar. Todo corre en un solo hilo cada vez.
 */
#pragma once

#include "../wifi_bytes.h"
#include <string.h>

/* El kit no trae estos nombres; distintos de los de rtw88 para poder convivir. */
#define MT_BIT(n) (1ul << (n))
#define MT_MASK(h, l) ((0xfffffffful >> (31 - (h))) & (0xfffffffful << (l)))
#define MT_LSB(m) ((m) & (~(m) + 1))
#define MT_GET(m, v) (((v) & (m)) / MT_LSB(m))
#define MT_PREP(m, v) ((static_cast<u32>(v) * MT_LSB(m)) & (m))
#define MT_COUNT(a) (sizeof(a) / sizeof((a)[0]))

inline u32 WbLe32(const u8* p) {
	return p[0] | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24);
}
inline void WbPutLe32(u8* p, u32 v) {
	p[0] = static_cast<u8>(v);
	p[1] = static_cast<u8>(v >> 8);
	p[2] = static_cast<u8>(v >> 16);
	p[3] = static_cast<u8>(v >> 24);
}

enum {
	MT_EIO = -5,
	MT_EAGAIN = -11,
	MT_EINVAL = -22,
	MT_ETIMEDOUT = -110
};

enum mt_vendor_req {
	MT_VEND_DEV_MODE = 0x1,
	MT_VEND_WRITE = 0x2,
	MT_VEND_POWER_ON = 0x4,
	MT_VEND_MULTI_WRITE = 0x6,
	MT_VEND_MULTI_READ = 0x7,
	MT_VEND_READ_EEPROM = 0x9,
	MT_VEND_WRITE_FCE = 0x42,
	MT_VEND_WRITE_CFG = 0x46,
	MT_VEND_READ_CFG = 0x47,
	MT_VEND_READ_EXT = 0x63,
	MT_VEND_WRITE_EXT = 0x66
};

enum {
	MT_USB_IN = 0x80,
	MT_USB_TYPE_CLASS = 0x20,
	MT_USB_TYPE_VENDOR = 0x40,
	MT_USB_TYPE_EXT = 0x40 | 0x1f,	/* MT_USB_TYPE_VENDOR del original */
	MT_USB_TYPE_UHW = 0x40 | 0x1e
};

/* Orden de los endpoints de salida en la interfaz. */
enum mt76u_out_ep {
	MT_EP_OUT_INBAND_CMD,
	MT_EP_OUT_AC_BE,
	MT_EP_OUT_AC_BK,
	MT_EP_OUT_AC_VI,
	MT_EP_OUT_AC_VO,
	MT_EP_OUT_HCCA,
	MT_EP_OUT_COUNT
};

/* Lo pone quien aloja el driver (consola o prueba). */
struct mt76_io {
	void* user;
	bool (*control)(void* user, u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len);
	/* head y data seguidos y pad bytes a cero. isData: red, no espera hueco */
	bool (*bulk_out)(void* user, u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad,
			 bool isData);
	bool (*bulk_idle)(void* user, u32 ms);	/* espera a que salga todo lo encolado */
	void (*pump_rx)(void* user);		/* entrega ya lo recibido, aunque sea desde dentro de otra entrega */
	int (*read_cmd)(void* user, u8* buf, u32 max, u32 ms);	/* segundo endpoint de entrada; < 0: nada */
	bool (*gone)(void* user);
	u32 (*now_ms)(void* user);
	void (*delay_us)(void* user, u32 us);
	void (*log)(void* user, bool error, const char* line);
};

/* El punto de acceso, en lo que le importa al chip. */
struct mt76_peer {
	u8 addr[6];
	u16 aid;
	bool qos, ht, vht;
	u16 ht_cap;
	u8 ht_ampdu;
	u8 ht_rx_mask[4];
	u32 vht_cap;
	u16 vht_rx_map, vht_tx_map;
	u16 rates;		/* CCK 1..11 y OFDM 6..54; en 5 GHz, OFDM desde el bit 0 */
	u16 basic_rates;
	u16 beacon_interval;
	u8 dtim_period;
	bool short_slot, short_preamble;
};

struct mt76_bus {
	mt76_io io;
	bool dead;		/* no contesta o se fue: no se insiste */
};

bool mt76_dead(const mt76_bus* bus);
u32 mt76_now(const mt76_bus* bus);
void mt76_msleep(const mt76_bus* bus, u32 ms);
void mt76_udelay(const mt76_bus* bus, u32 us);
void mt76_log(const mt76_bus* bus, bool error, const char* fmt, ...);

/* Con reintentos; agotados, marca el bus como muerto. */
bool mt76u_vendor_request(mt76_bus* bus, u8 req, u8 type, u16 value, u16 index, u8* buf, u16 len);
u32 mt76u_read(mt76_bus* bus, u8 req, u8 type, u32 addr);	/* 0xffffffff si falla */
void mt76u_write(mt76_bus* bus, u8 req, u8 type, u32 addr, u32 val);
/* Ordenes y firmware: espera un hueco hasta un segundo. */
bool mt76u_bulk_msg(mt76_bus* bus, u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad);
