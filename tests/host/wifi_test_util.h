// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Utilidades de las pruebas del Wi-Fi.

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../../src/wifi/wifi_bytes.h"

static int g_checks = 0;
static int g_fails = 0;

static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_fails;
        printf("FALLO: %s\n", what);
    }
}

static int HexVal(char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; }

struct Bytes {
    u8 d[4096];
    u32 n;
    Bytes() : n(0) { memset(d, 0, sizeof(d)); }
    explicit Bytes(const char* hex) : n(0) {
        memset(d, 0, sizeof(d));
        int hi = -1;
        for (; *hex; ++hex) {
            if (*hex == ' ') continue;
            if (hi < 0) hi = HexVal(*hex);
            else { d[n++] = static_cast<u8>((hi << 4) | HexVal(*hex)); hi = -1; }
        }
    }
};

static bool Same(const u8* a, const Bytes& b) { return memcmp(a, b.d, b.n) == 0; }

// Memoria que termina justo en una pagina prohibida: leer un byte de mas aborta
// la prueba.
class Guarded {
public:
    Guarded() {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        page_ = si.dwPageSize;
        base_ = static_cast<u8*>(VirtualAlloc(NULL, page_ * 3, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        DWORD old;
        VirtualProtect(base_ + 2 * page_, page_, PAGE_NOACCESS, &old);
    }
    u8* Put(const u8* d, u32 n) {
        u8* p = base_ + 2 * page_ - n;
        if (n) memcpy(p, d, n);
        return p;
    }
private:
    u8* base_;
    u32 page_;
};

// Generador fijo (xorshift32): los fallos se repiten siempre igual.
struct Rng {
    u32 s;
    explicit Rng(u32 seed) : s(seed) {}
    u32 Next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
};
