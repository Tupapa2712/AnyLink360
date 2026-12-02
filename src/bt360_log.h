#ifndef BT360_LOG_H
#define BT360_LOG_H

#include <xtl.h>

/*
 * Lock-free / spinlock-protected ring logger safe at DISPATCH_LEVEL (CPU 2 USB
 * callbacks) and flushed strictly at PASSIVE_LEVEL by the worker thread to
 * \Device\Harddisk0\Partition1\bt360.log (/Hdd1/bt360.log).
 */
VOID BtLog_Init(VOID);
VOID BtLog_Printf(const char* fmt, ...);
VOID BtLog_FlushToDisk(VOID);

#endif /* BT360_LOG_H */
