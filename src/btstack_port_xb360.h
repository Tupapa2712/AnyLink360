#ifndef BT360_BTSTACK_PORT_H
#define BT360_BTSTACK_PORT_H

#include <xtl.h>
#include "btstack_run_loop.h"
#include "btstack_tlv.h"
#include "hci_dump.h"

#ifdef __cplusplus
extern "C" {
#endif

/* BTstack run loop for Xbox 360 PASSIVE_LEVEL worker thread */
const btstack_run_loop_t* BtPort_GetRunLoop(VOID);
VOID                      BtPort_RunLoopTick(VOID);

/* Static TLV storage backed by /Hdd1/bt360_keys.bin (FILE_WRITE_THROUGH) */
const btstack_tlv_t*      BtTlv_InitAndLoad(PVOID* OutContext);
BOOL                      BtTlv_IsEmpty(VOID);
ULONG                     BtTlv_GetEntryCount(VOID);
VOID                      BtTlv_DeleteAll(VOID);

/* BTstack log router -> kernel-safe BtLog_Printf (ZERO libcmt printf!) */
const hci_dump_t*         BtDump_GetImpl(VOID);

#ifdef __cplusplus
}
#endif

#endif /* BT360_BTSTACK_PORT_H */
