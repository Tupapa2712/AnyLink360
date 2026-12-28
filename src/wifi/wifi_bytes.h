// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lectura y escritura de campos byte a byte. La consola es big-endian y no todo
// acceso desalineado es valido (memoria no cacheable), asi que en src/wifi no se
// convierten punteros de trama a u16*, u32* ni a estructuras.

#include "../bt_chipset_db.h"

typedef unsigned long long u64;
typedef signed char s8;

inline u16 WbLe16(const u8* p) { return static_cast<u16>(p[0] | (static_cast<u32>(p[1]) << 8)); }
inline u16 WbBe16(const u8* p) { return static_cast<u16>((static_cast<u32>(p[0]) << 8) | p[1]); }
inline u32 WbBe32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) |
           (static_cast<u32>(p[2]) << 8) | p[3];
}
inline void WbPutLe16(u8* p, u32 v) { p[0] = static_cast<u8>(v); p[1] = static_cast<u8>(v >> 8); }
inline void WbPutBe16(u8* p, u32 v) { p[0] = static_cast<u8>(v >> 8); p[1] = static_cast<u8>(v); }
inline void WbPutBe32(u8* p, u32 v) {
    p[0] = static_cast<u8>(v >> 24); p[1] = static_cast<u8>(v >> 16);
    p[2] = static_cast<u8>(v >> 8);  p[3] = static_cast<u8>(v);
}
