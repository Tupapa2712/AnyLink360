// SPDX-License-Identifier: BSD-3-Clause-Clear
/*
 * Copyright (C) 2016 Felix Fietkau <nbd@nbd.name>
 * Copyright (C) 2018 Lorenzo Bianconi <lorenzo.bianconi83@gmail.com>
 */
/* Modificado para AnyLink 360: ver mt76_io.h. */

#include "mt76_io.h"

#include <stdarg.h>
#include <stdio.h>

static const u32 MT_VEND_REQ_MAX_RETRY = 10;
static const u32 MT_VEND_REQ_LIMIT_MS = 2000;	/* el original puede esperar 3 s */
static const u32 MT_BULK_LIMIT_MS = 1000;

bool mt76_dead(const mt76_bus* bus) { return bus->dead || bus->io.gone(bus->io.user); }
u32 mt76_now(const mt76_bus* bus) { return bus->io.now_ms(bus->io.user); }
void mt76_udelay(const mt76_bus* bus, u32 us) { bus->io.delay_us(bus->io.user, us); }

void mt76_msleep(const mt76_bus* bus, u32 ms)
{
	if (!mt76_dead(bus))
		bus->io.delay_us(bus->io.user, ms * 1000);
}

void mt76_log(const mt76_bus* bus, bool error, const char* fmt, ...)
{
	char line[200];
	va_list ap;

	va_start(ap, fmt);
	_vsnprintf(line, sizeof(line) - 1, fmt, ap);
	va_end(ap);
	line[sizeof(line) - 1] = '\0';
	bus->io.log(bus->io.user, error, line);
}

bool mt76u_vendor_request(mt76_bus* bus, u8 req, u8 type, u16 value, u16 index, u8* buf, u16 len)
{
	const u32 start = mt76_now(bus);

	for (u32 i = 0; i < MT_VEND_REQ_MAX_RETRY; i++) {
		if (mt76_dead(bus))
			return false;
		if (bus->io.control(bus->io.user, type, req, value, index, buf, len))
			return true;
		if (mt76_now(bus) - start > MT_VEND_REQ_LIMIT_MS)
			break;
		mt76_msleep(bus, 5);
	}
	if (!mt76_dead(bus))
		mt76_log(bus, true, "El adaptador no contesta (peticion %02X, %04X:%04X).",
			 static_cast<unsigned>(req), static_cast<unsigned>(value), static_cast<unsigned>(index));
	bus->dead = true;
	return false;
}

u32 mt76u_read(mt76_bus* bus, u8 req, u8 type, u32 addr)
{
	u8 b[4];

	if (!mt76u_vendor_request(bus, req, static_cast<u8>(type | MT_USB_IN), static_cast<u16>(addr >> 16),
				  static_cast<u16>(addr), b, 4))
		return 0xffffffff;
	return WbLe32(b);
}

void mt76u_write(mt76_bus* bus, u8 req, u8 type, u32 addr, u32 val)
{
	u8 b[4];

	WbPutLe32(b, val);
	mt76u_vendor_request(bus, req, type, static_cast<u16>(addr >> 16), static_cast<u16>(addr), b, 4);
}

bool mt76u_bulk_msg(mt76_bus* bus, u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad)
{
	const u32 start = mt76_now(bus);

	while (!mt76_dead(bus)) {
		if (bus->io.bulk_out(bus->io.user, ep, head, headLen, data, len, pad, false))
			return true;
		if (mt76_now(bus) - start > MT_BULK_LIMIT_MS) {
			mt76_log(bus, true, "El adaptador no acepta ordenes por USB.");
			bus->dead = true;
			break;
		}
		mt76_udelay(bus, 1000);
	}
	return false;
}
