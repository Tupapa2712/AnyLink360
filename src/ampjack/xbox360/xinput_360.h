/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Adapter header bridging AmpJack pad/headset/rumble/notify calls into AnyLink 360 */
#ifndef AJ_XINPUT_360_H
#define AJ_XINPUT_360_H

#include "../core/compat.h"
#include "../core/gip.h"

#define XA_XINPUT_HEADSET      1
#define XA_XINPUT_CONTEXT_BASE 0x10000005u

enum {
    XA_NOTIFY_STARTING = 0,
    XA_NOTIFY_READY,
    XA_NOTIFY_NO_FIRMWARE,
    XA_NOTIFY_NO_FIRMWARE_02FE,
    XA_NOTIFY_NO_FIRMWARE_02E6,
    XA_NOTIFY_PAD_ON,
    XA_NOTIFY_PAD_FULL,
    XA_NOTIFY_MIC_MUTED,
    XA_NOTIFY_MIC_ON,
    XA_NOTIFY_COUNT
};

extern volatile u32 xa_xinput_mute;

int  xa_xinput_init(void);
void xa_xinput_shutdown(void);
void xa_xinput_release(void);
bool xa_xinput_drain(unsigned int ms);
bool xa_xinput_quiesce(void);

int  xa_xinput_bind(int slot);
/* the pad in this slot is a guitar: report XInput subtype Guitar for it (set before bind) */
void xa_xinput_set_guitar(int slot, bool guitar);
void xa_xinput_unbind(int slot);
int  xa_xinput_bind_headset(int slot, bool connect);
bool xa_xinput_active(int slot);
int  xa_xinput_user(int slot);

void xa_xinput_update(int slot, const struct gip_gamepad_state *s);
void xa_xinput_poll(int slot);
bool xa_xinput_take_rumble(int slot, u8 *left, u8 *right);
int  xa_xinput_vibration(int slot);
u32  xa_xinput_vibration_table(void);
/* 1 = gatillos de impulso habilitados (ajuste del Manager); 0 = apagados. */
int  xa_xinput_impulse_enabled(void);
void xa_xinput_notify(int msg);
void xa_xinput_debug_log(void);

#endif /* AJ_XINPUT_360_H */
