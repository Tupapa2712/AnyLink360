// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura del encadenado de IAT/thunks PowerPC. Un thunk indirecto
// (lwz desde un slot) solo puede parchearse en su slot; reescribir sus
// instrucciones con WriteJump16 rompe el thunk y el plugin que lo encadena.
struct XboxIatHookPolicy {
    static bool IsIndirectThunk(const void* indirectSlot) {
        return indirectSlot != 0;
    }
    static bool ShouldPatchIndirectSlot(bool isIndirect, bool alreadyPatched) {
        return isIndirect && !alreadyPatched;
    }
    static bool ShouldPatchThunk(bool isIndirect, bool alreadyPatched) {
        return !isIndirect && !alreadyPatched;
    }
};

// Que hacer con un parche de kernel. Pura: la prueba test_kernel_patch la recorre con
// bytes y versiones inesperados.
enum KernelPatchDecision {
    KPATCH_ALREADY = 0,   // ya esta puesto: se aprovecha
    KPATCH_WRITE,         // todo coincide: se puede escribir
    KPATCH_FOREIGN,       // salto de otro plugin: no se toca
    KPATCH_UNEXPECTED,    // kernel o bytes que no son los esperados: no se toca
    KPATCH_NOT_ALLOWED    // falta, pero esta variante no lo escribe
};

struct KernelPatchPolicy {
    // xboxkrnl@745 solo es UsbdIsDeviceAuthenticated desde el kernel 13604 (UsbdSecPatch).
    static const unsigned int kUsbdSecMinBuild = 13604u;

    static KernelPatchDecision UsbdSec(unsigned int build, unsigned int w0, unsigned int w1,
                                       bool foreignHook, bool mayWrite) {
        if (build < kUsbdSecMinBuild) return KPATCH_UNEXPECTED;
        if (w0 == 0x38600001u && w1 == 0x4E800020u) return KPATCH_ALREADY;
        if (foreignHook) return KPATCH_FOREIGN;
        if (w0 == 0u || w1 == 0u || w0 == 0xFFFFFFFFu || w1 == 0xFFFFFFFFu) return KPATCH_UNEXPECTED;
        return mayWrite ? KPATCH_WRITE : KPATCH_NOT_ALLOWED;
    }
    // Un solo opcode en una direccion fija de un kernel concreto.
    static KernelPatchDecision Word(unsigned int build, unsigned int wantBuild, unsigned int now,
                                    unsigned int original, unsigned int patched) {
        if (build != wantBuild) return KPATCH_UNEXPECTED;
        if (now == patched) return KPATCH_ALREADY;
        return now == original ? KPATCH_WRITE : KPATCH_UNEXPECTED;
    }
    // Driver de mandos por cable de la consola (17559): solo acepta informes de 20 bytes justos y
    // tira los de mandos que mandan mas, como el Vader 4 Pro (32; #38). w son las diez palabras
    // desde kWgcLenSite. Hallado y probado en consola en EinTim23/hiddriver360, PR 123 (GPL-3.0).
    static const unsigned int kWgcLenSite = 0x800F9480u;
    static KernelPatchDecision WgcLength(unsigned int build, const unsigned int* w) {
        static const unsigned int kSig[10] = { 0x817F0024u, 0x83BF001Cu, 0x2B0B0014u, 0x995F0098u, 0u,
                                               0x897D0000u, 0x280B0000u, 0x40820000u, 0x897D0001u, 0x2B0B0014u };
        if (build != 17559u) return KPATCH_UNEXPECTED;
        for (int i = 0; i < 10; ++i) {
            if (i != 4 && (i == 7 ? (w[i] & 0xFFFF0000u) : w[i]) != kSig[i]) return KPATCH_UNEXPECTED;
        }
        const unsigned int op = w[4] & 0xFFFF0003u;     // bne cr6 hacia delante, sin enlace
        if ((w[4] & 0x8000u) != 0u) return KPATCH_UNEXPECTED;
        return op == 0x409A0000u ? KPATCH_WRITE : op == 0x41980000u ? KPATCH_ALREADY : KPATCH_UNEXPECTED;
    }
    static unsigned int WgcPatched(unsigned int op) { return 0x41980000u | (op & 0xFFFFu); }   // blt cr6

    // Para restaurar solo lo que sigue siendo nuestro: si otro plugin escribio encima,
    // devolver los bytes originales le romperia la cadena.
    static bool SameWords(const unsigned int* a, const unsigned int* b, int words) {
        for (int i = 0; i < words; ++i) {
            if (a[i] != b[i]) return false;
        }
        return true;
    }
};
