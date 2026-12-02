#ifndef BT360_DETOUR_H
#define BT360_DETOUR_H

#include <xtl.h>
#include <stdint.h>

typedef struct _BT_DETOUR {
    void*    hookSource;
    void*    hookTarget;
    void*    trampoline;
    uint32_t origInsns[4];
    BOOL     installed;
} BT_DETOUR;

/*
 * Safe PowerPC 4-instruction detour with branch relocation (B/BL/BC),
 * hypervisor-trusted .text trampoline buffer, and full D-cache / I-cache flush.
 */
BOOL BtDetour_Install(BT_DETOUR* d, void* source, void* target);
VOID BtDetour_Remove(BT_DETOUR* d);
VOID BtDetour_FlushRange(void* start, uint32_t wordCount);

#endif /* BT360_DETOUR_H */
