/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * MSVC Xbox 360 SDK (cl.exe /TP PowerPC) compatibility layer for AmpJack.
 * Auto-included via /FIsrc\ampjack\aj_msvc_compat.h when building AmpJack sources.
 */
#ifndef AJ_MSVC_COMPAT_H
#define AJ_MSVC_COMPAT_H

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <xtl.h>
#include <ppcintrinsics.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Fixed-width integer types for code expecting C99 stdint.h */
typedef signed char        int8_t;
typedef short              int16_t;
typedef int                int32_t;
typedef __int64            int64_t;
typedef unsigned char      uint8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;
typedef unsigned __int64   uint64_t;
typedef unsigned int       uintptr_t;
typedef int                intptr_t;

typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t   s8;
typedef int16_t  s16;
typedef int32_t  s32;
typedef int64_t  s64;

/* micro-ecc configuration for Xenon PowerPC (32-bit VLI, P-256 only, big-endian byte arrays) */
#define uECC_WORD_SIZE 4
#define uECC_PLATFORM 0 /* uECC_arch_other */
#define uECC_SUPPORTS_secp160r1 0
#define uECC_SUPPORTS_secp192r1 0
#define uECC_SUPPORTS_secp224r1 0
#define uECC_SUPPORTS_secp256k1 0
#define uECC_SUPPORTS_secp256r1 1
#define uECC_ENABLE_VLI_API 1 /* src/wifi/wifi_p256.cpp (WPA3) */

/* GCC -> MSVC Xbox 360 attributes & intrinsics */
#define AJ_PP_CAT2(a, b) a##b
#define AJ_PP_CAT(a, b)  AJ_PP_CAT2(a, b)
#define AJ_ALIGN(N)   __declspec(align(N))
#define AJ_NOINLINE   __declspec(noinline)
#define AJ_USED
#define AJ_UNUSED
#define AJ_STATIC_ASSERT(cond, msg) typedef char AJ_PP_CAT(aj_sa_, __COUNTER__)[(cond) ? 1 : -1]
#ifndef _Static_assert
#define _Static_assert(cond, msg) AJ_STATIC_ASSERT((cond), msg)
#endif

#ifndef __builtin_offsetof
#define __builtin_offsetof offsetof
#endif
#ifndef __builtin_bswap16
#define __builtin_bswap16 aj_bswap16
#endif
#ifndef __builtin_bswap32
#define __builtin_bswap32 aj_bswap32
#endif
#ifndef __builtin_clz
#define __builtin_clz aj_clz32
#endif
#ifndef __builtin_ctz
#define __builtin_ctz aj_ctz32
#endif
#ifndef __sync_synchronize
#define __sync_synchronize() __lwsync()
#endif
#ifndef __sync_fetch_and_add
#define __sync_fetch_and_add(p, v) aj_atomic_add((volatile u32*)(p), (u32)(v))
#endif
#ifndef __sync_bool_compare_and_swap
#define __sync_bool_compare_and_swap(p, o, n) aj_cas32((volatile u32*)(p), (u32)(o), (u32)(n))
#endif

#define AJ_BARRIER()  __lwsync()
#define AJ_SYNC()     __sync()
#define AJ_DCBF(p)    __dcbf(0, (void*)(p))
#define AJ_SMT_LOW()  __emit(0x7C210B78)
#define AJ_SMT_MED()  __emit(0x7C421378)

static __forceinline u32 aj_mftb32(void) { return (u32)__mftb(); }
// Time Base de 64 bits monotono y seguro: los 32 bits bajos de __mftb() son
// fiables; los altos pueden ser inexactos 4 ciclos en cada wrap de 32 bits
// (~85.9 s a 50 MHz). Se extiende en software con CAS de 64 bits (sin locks)
// siguiendo AmpJackTbPolicy::Extend; una muestra obsoleta nunca retrocede ni
// incrementa el contador alto por error.
static volatile unsigned __int64 aj_mftb64State = 0xFFFFFFFFFFFFFFFFULL;
static __forceinline u64 aj_mftb64(void) {
    const u32 lo = static_cast<u32>(__mftb());
    u64 state = aj_mftb64State;
    if (state == 0xFFFFFFFFFFFFFFFFULL) {
        const u64 first = static_cast<u64>(lo);
        const u64 prev = static_cast<u64>(InterlockedCompareExchange64(
            reinterpret_cast<volatile LONG64*>(&aj_mftb64State),
            static_cast<LONG64>(first), static_cast<LONG64>(-1LL)));
        if (prev == 0xFFFFFFFFFFFFFFFFULL) return first;
        state = prev;
    }
    for (;;) {
        const u32 lastLo = static_cast<u32>(state);
        const u32 hi = static_cast<u32>(state >> 32);
        if (lo == lastLo) return state;
        if (lo > lastLo) {
            if ((lo - lastLo) < 0x80000000u) {
                const u64 ns = (static_cast<u64>(hi) << 32) | lo;
                const u64 prev = static_cast<u64>(InterlockedCompareExchange64(
                    reinterpret_cast<volatile LONG64*>(&aj_mftb64State),
                    static_cast<LONG64>(ns), static_cast<LONG64>(state)));
                if (prev == state) return ns;
                state = prev;
                continue;
            }
            return state; // muestra obsoleta de la epoca anterior al wrap
        } else {
            if ((lastLo - lo) > 0x80000000u) {
                const u64 ns = (static_cast<u64>(hi + 1u) << 32) | lo;
                const u64 prev = static_cast<u64>(InterlockedCompareExchange64(
                    reinterpret_cast<volatile LONG64*>(&aj_mftb64State),
                    static_cast<LONG64>(ns), static_cast<LONG64>(state)));
                if (prev == state) return ns;
                state = prev;
                continue;
            }
            return state; // muestra obsoleta de unos ticks atras
        }
    }
}
static __forceinline u16 aj_bswap16(u16 v) { return (u16)_byteswap_ushort(v); }
static __forceinline u32 aj_bswap32(u32 v) { return (u32)_byteswap_ulong(v); }
static __forceinline u32 aj_clz32(u32 v) { return (u32)_CountLeadingZeros((long)v); }
static __forceinline u32 aj_ctz32(u32 v) { return v ? (u32)(31u - _CountLeadingZeros((long)(v & (u32)(-(s32)v)))) : 32u; }
static __forceinline u32 aj_atomic_add(volatile u32* p, u32 v) {
    return (u32)InterlockedExchangeAdd((volatile LONG*)p, (LONG)v);
}
static __forceinline int aj_cas32(volatile u32* p, u32 expected, u32 desired) {
    return InterlockedCompareExchange((volatile LONG*)p, (LONG)desired, (LONG)expected) == (LONG)expected;
}

#ifndef __cplusplus
#ifndef bool
#define bool int
#define true 1
#define false 0
#endif
#endif

#ifndef _WIN64
#ifndef __PPC__
#define __PPC__ 1
#endif
#endif

#ifndef __ORDER_BIG_ENDIAN__
#define __ORDER_BIG_ENDIAN__ 4321
#endif
#ifndef __ORDER_LITTLE_ENDIAN__
#define __ORDER_LITTLE_ENDIAN__ 1234
#endif
#ifndef __BYTE_ORDER__
#define __BYTE_ORDER__ __ORDER_BIG_ENDIAN__
#endif

/* Kernel-pool allocator & formatting helpers implemented in platform_360.c */
void *aj_malloc(size_t size);
void *aj_calloc(size_t n, size_t size);
void  aj_free(void *p);
int   aj_snprintf(char *buf, size_t size, const char *fmt, ...);
void  xa_log(const char *fmt, ...);

#endif /* AJ_MSVC_COMPAT_H */
