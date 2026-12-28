// SPDX-License-Identifier: GPL-3.0-or-later
#include "rtw_compat.h"

void le32p_replace_bits(__le32* p, u32 v, u32 m) {
    *p = cpu_to_le32((le32_to_cpu(*p) & ~m) | u32_encode_bits(v, m));
}

u32 rtw_ffs0(u32 v) {
    u32 n = 0;
    if (!v) return 0;
    while (!(v & 1)) { v >>= 1; ++n; }
    return n;
}

u32 rtw_fls(u32 v) {
    u32 n = 0;
    while (v) { v >>= 1; ++n; }
    return n;
}

u32 rtw_popcount(u32 v) {
    u32 n = 0;
    for (; v; v &= v - 1) ++n;
    return n;
}

u32 find_next_zero_bit(const u32* m, u32 size, u32 from) {
    while (from < size && test_bit(from, m)) ++from;
    return from;
}

bool is_valid_ether_addr(const u8* a) {
    static const u8 zero[ETH_ALEN] = {0};
    return !is_multicast_ether_addr(a) && memcmp(a, zero, ETH_ALEN) != 0;
}
