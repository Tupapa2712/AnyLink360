// SPDX-License-Identifier: GPL-3.0-or-later
// Parches de kernel: con una version o unos bytes que no son los esperados no se escribe.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xbox_hook_policy.h"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("  FALLO %s\n", what); }
}

typedef KernelPatchPolicy K;

static unsigned Rnd() { return (static_cast<unsigned>(rand()) << 17) ^ (static_cast<unsigned>(rand()) << 6) ^ rand(); }

int main() {
    const unsigned li = 0x38600001u, blr = 0x4E800020u;
    // UsbdSecPatch
    ck(K::UsbdSec(17559u, li, blr, false, true) == KPATCH_ALREADY, "ya puesto (XeUnshackle)");
    ck(K::UsbdSec(17559u, li, blr, false, false) == KPATCH_ALREADY, "ya puesto, sin permiso de escribir");
    ck(K::UsbdSec(17559u, 0x7D8802A6u, 0x91810008u, false, true) == KPATCH_WRITE, "RGH: se escribe");
    ck(K::UsbdSec(17559u, 0x7D8802A6u, 0x91810008u, false, false) == KPATCH_NOT_ALLOWED, "XeUnshackle: nunca a ciegas");
    ck(K::UsbdSec(17559u, 0x3D608012u, 0x616B0000u, true, true) == KPATCH_FOREIGN, "salto de otro plugin");
    static const unsigned kOld[] = { 0u, 1888u, 7371u, 9199u, 12611u, 13599u, 13603u };
    for (int i = 0; i < 7; ++i) {
        ck(K::UsbdSec(kOld[i], 0x7D8802A6u, 0x91810008u, false, true) == KPATCH_UNEXPECTED, "kernel antiguo");
        ck(K::UsbdSec(kOld[i], li, blr, false, true) == KPATCH_UNEXPECTED, "kernel antiguo aunque coincidan");
    }
    static const unsigned kEmpty[] = { 0u, 0xFFFFFFFFu };
    for (int i = 0; i < 2; ++i) {
        ck(K::UsbdSec(17559u, kEmpty[i], blr, false, true) == KPATCH_UNEXPECTED, "memoria vacia 0");
        ck(K::UsbdSec(17559u, li, kEmpty[i], false, true) == KPATCH_UNEXPECTED, "memoria vacia 1");
    }
    // XInputCapsPatch: solo un opcode exacto en un kernel exacto.
    srand(7);
    int writes = 0;
    for (int i = 0; i < 200000; ++i) {
        const unsigned original = Rnd(), patched = original ^ (1u << (i % 32));
        const unsigned build = (i % 3) ? 17559u : (Rnd() % 20000u);
        const unsigned now = (i % 5 == 0) ? original : (i % 5 == 1) ? patched : Rnd();
        const KernelPatchDecision d = K::Word(build, 17559u, now, original, patched);
        const bool may = build == 17559u && now == original;
        if (d == KPATCH_WRITE) ++writes;
        if ((d == KPATCH_WRITE) != may || (d == KPATCH_ALREADY) != (build == 17559u && now == patched)) {
            ck(false, "Word escribe donde no debe");
            break;
        }
    }
    ck(writes > 1000, "Word: caso valido recorrido");
    // Informes de mas de 20 bytes (#38): las diez palabras exactas o no se escribe.
    {
        const unsigned good[10] = { 0x817F0024u, 0x83BF001Cu, 0x2B0B0014u, 0x995F0098u, 0x409A0128u,
                                    0x897D0000u, 0x280B0000u, 0x40820118u, 0x897D0001u, 0x2B0B0014u };
        unsigned w[10];
        memcpy(w, good, sizeof(w));
        ck(K::WgcLength(17559u, w) == KPATCH_WRITE, "WGC original");
        ck(K::WgcPatched(w[4]) == 0x41980128u, "bne cr6 -> blt cr6, mismo destino");
        w[4] = K::WgcPatched(w[4]);
        ck(K::WgcLength(17559u, w) == KPATCH_ALREADY, "WGC ya puesto");
        ck(K::WgcLength(17489u, good) == KPATCH_UNEXPECTED && K::WgcLength(0u, good) == KPATCH_UNEXPECTED, "WGC otro kernel");
        for (int i = 0; i < 10; ++i) {
            for (int b = 0; b < 32; ++b) {
                memcpy(w, good, sizeof(w));
                w[i] ^= 1u << b;
                const bool free = (i == 4 && b >= 2 && b < 15) || (i == 7 && b < 16);  // desplazamientos
                ck((K::WgcLength(17559u, w) == KPATCH_WRITE) == free, "WGC con un bit cambiado");
            }
        }
        memset(w, 0, sizeof(w));
        ck(K::WgcLength(17559u, w) == KPATCH_UNEXPECTED, "WGC memoria a cero");
    }
    // Restaurar: solo si sigue siendo lo nuestro, palabra a palabra.
    unsigned a[4] = { 1u, 2u, 3u, 4u };
    for (int i = 0; i < 4; ++i) {
        unsigned b[4];
        memcpy(b, a, sizeof(b));
        ck(K::SameWords(a, b, 4), "iguales");
        b[i] ^= 0x100u;
        ck(!K::SameWords(a, b, 4), "otro plugin escribio encima");
    }
    printf("test_kernel_patch: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
