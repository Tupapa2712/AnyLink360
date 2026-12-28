/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * AnyLink 360: limit to how often a failing IN transfer goes straight back to Usbd.
 *
 * The original re-queued it from the completion after any error but a cancel. A device
 * that answers every transfer with an error at once (a stalled endpoint, a hub that lost
 * power) then completes and re-queues without end on Usbd's DPC, and nothing else runs on
 * that processor. After IN_PARK_ERRORS errors in a row the transfer stays out ("parked")
 * and the driver thread puts it back every IN_PARK_RETRY_MS, until one succeeds.
 */
#pragma once

#include "../core/compat.h"

#define IN_PARK_ERRORS 8
#define IN_PARK_RETRY_MS 250

struct in_park {
	volatile u32 errors;  /* in a row; the DPC's */
	volatile int parked;  /* set on the DPC, cleared by the thread before it re-queues */
	u32 since;            /* the thread's: when it first saw it parked, 0 = not yet */
};

/* on the DPC, for each completion that isn't a cancel: may it go straight back? */
static inline bool in_park_requeue(struct in_park *p, long status)
{
	if (status >= 0) {
		p->errors = 0;
		return true;
	}
	if (p->errors < IN_PARK_ERRORS)
		p->errors++;
	return p->errors < IN_PARK_ERRORS;
}

/* on the thread: true once per IN_PARK_RETRY_MS while parked; the caller re-queues it */
static inline bool in_park_due(struct in_park *p, u32 now)
{
	if (!p->parked)
		return false;
	if (!p->since)
		p->since = now | 1;
	if (now - p->since < IN_PARK_RETRY_MS || (s32)(now - p->since) < 0)
		return false;
	p->since = 0;
	p->parked = 0;
	return true;
}
