// SPDX-License-Identifier: GPL-3.0-or-later
// #53: el codigo del hueco se ejecuta en un interprete minimo de PowerPC con cada contador.
#include "src/usbd_cfglen_policy.h"
#include <stdio.h>
#include <string.h>

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

typedef UsbdCfgLenPolicy P;

// Devuelve la direccion de salida, o 0 si sale de lo conocido.
static uint32_t Run(uint8_t counter, uint32_t& r6) {
    uint32_t pc = P::kCaveAddress, r0 = 0xDEADBEEFu;
    bool eq = false;
    for (int steps = 0; steps < 40; ++steps) {
        if (pc < P::kCaveAddress || pc >= P::kCaveAddress + P::kCaveWords * 4u) return pc;
        const uint32_t op = P::Cave()[(pc - P::kCaveAddress) / 4u];
        if (op == 0x881F027Bu) r0 = counter;                                        // lbz r0,0x27B(r31)
        else if ((op & 0xFFFF0000u) == 0x28000000u) eq = r0 == (op & 0xFFFFu);      // cmplwi r0
        else if ((op & 0xFFFF0000u) == 0x38C00000u) r6 = (uint32_t)(int32_t)(int16_t)(op & 0xFFFFu);
        else if ((op & 0xFFFF0003u) == 0x41820000u) { if (eq) { pc += op & 0xFFFCu; continue; } }
        else if ((op & 0xFC000003u) == 0x48000000u) {
            pc += (uint32_t)(((int32_t)(op << 6)) >> 6) & ~3u;
            continue;
        } else if (op != 0x60000000u) return 0u;
        pc += 4u;
    }
    return 0u;
}

int main() {
    static const uint16_t kLen[256] = { 0x22, 0x22, 0x40, 0xFF, 0x150 };
    for (int c = 0; c < 256; ++c) {
        uint32_t r6 = 0u;
        CHECK(Run((uint8_t)c, r6) == P::kSetupLenAddress + 4u);
        const uint16_t le = (uint16_t)(((r6 & 0xFFu) << 8) | ((r6 >> 8) & 0xFFu));
        CHECK(le == (c < 5 ? kLen[c] : 0x22));
    }
    // El salto de ida cae en el hueco.
    const uint32_t b = P::Branch(P::kSetupLenAddress, P::kCaveAddress);
    CHECK((b >> 26) == 18u && (b & 3u) == 0u);
    CHECK(P::kSetupLenAddress + (uint32_t)(((int32_t)(b << 6)) >> 6) == P::kCaveAddress);

    uint32_t cave[P::kCaveWords];
    memset(cave, 0, sizeof(cave));
    CHECK(P::CanInstall(17559u, 0x38C05001u, 0x39200150u, cave));
    CHECK(!P::CanInstall(17489u, 0x38C05001u, 0x39200150u, cave));
    CHECK(!P::CanInstall(17559u, 0x38C05001u, 0x39200151u, cave));
    CHECK(!P::CanInstall(17559u, b, 0x39200150u, cave));
    for (int i = 0; i < P::kCaveWords; ++i) {
        cave[i] = 1u;
        CHECK(!P::CanInstall(17559u, 0x38C05001u, 0x39200150u, cave));
        cave[i] = 0u;
    }
    printf("test_usbd_cfglen: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
