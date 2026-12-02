#ifndef BT360_HOST_H
#define BT360_HOST_H

#include <xtl.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Initialize BTstack host module structures (call once at PASSIVE_LEVEL before worker loop) */
VOID BtHost_Init(VOID);

/* Periodic PASSIVE_LEVEL tick: manages hot-plug, scan timer, combo trigger, IPC queue & rumble */
VOID BtHost_TickPassive(VOID);

/* Returns TRUE when at least one Bluetooth gamepad is connected (used for A2DP ACL backpressure) */
BOOL BtHost_HasConnectedBtPad(VOID);

#ifdef __cplusplus
}
#endif

#endif /* BT360_HOST_H */
