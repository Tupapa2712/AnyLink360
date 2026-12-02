#ifndef BT360_COMPAT_INTRIN_H
#define BT360_COMPAT_INTRIN_H
#include <ppcintrinsics.h>

static __inline unsigned char _BitScanReverse(unsigned long* Index, unsigned long Mask) {
    if (Mask == 0) {
        return 0;
    }
    *Index = 31u - (unsigned long)_CountLeadingZeros((long)Mask);
    return 1;
}
#endif
