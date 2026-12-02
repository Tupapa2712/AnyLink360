#include "bt360_detour.h"
#include <ppcintrinsics.h>
#include <string.h>

#define PPC_OP_MASK   0xFC000000u
#define PPC_OP_BC     (16u << 26)
#define PPC_OP_B      (18u << 26)

#define PPC_LIS(rD, imm16)   (0x3C000000u | ((uint32_t)(rD) << 21) | ((uint32_t)(imm16) & 0xFFFFu))
#define PPC_ORI(rS, rA, u16) (0x60000000u | ((uint32_t)(rS) << 21) | ((uint32_t)(rA) << 16) | ((uint32_t)(u16) & 0xFFFFu))
#define PPC_MTCTR(rS)        (0x7C0903A6u | ((uint32_t)(rS) << 21))
#define PPC_BCCTR(bo, bi, lk)(0x4C000420u | (((uint32_t)(bo) & 31u) << 21) | (((uint32_t)(bi) & 31u) << 16) | ((uint32_t)(lk) & 1u))
#define PPC_STD(rS, ds, rA)  (0xF8000000u | ((uint32_t)(rS) << 21) | ((uint32_t)(rA) << 16) | ((uint32_t)(ds) & 0xFFFCu))
#define PPC_LD(rD, ds, rA)   (0xE8000000u | ((uint32_t)(rD) << 21) | ((uint32_t)(rA) << 16) | ((uint32_t)(ds) & 0xFFFCu))

#define BT_NOP4()  __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000)
#define BT_NOP16() BT_NOP4(); BT_NOP4(); BT_NOP4(); BT_NOP4()
#define BT_NOP64() BT_NOP16(); BT_NOP16(); BT_NOP16(); BT_NOP16()

#define BT_TRAMPOLINE_WORDS  256u

/* Genuine executable .text code pool for detour trampolines (zero section-attribute warnings) */
__declspec(noinline) static void bt_trampoline_pool(void) {
    BT_NOP64();
    BT_NOP64();
    BT_NOP64();
    BT_NOP64();
}

static uint32_t g_trampolineUsed = 0;

__declspec(noinline) static void ppc_flush_insn(void* addr) {
    __dcbst(0, addr);
    __sync();
    __emit(0x7C001FAC); /* icbi r0, r3 */
    __sync();
    __emit(0x4C00012C); /* isync */
}

VOID BtDetour_FlushRange(void* start, uint32_t wordCount) {
    uint32_t i;
    uint32_t* p = (uint32_t*)start;
    for (i = 0; i < wordCount; i++) {
        ppc_flush_insn(&p[i]);
    }
}

static void ppc_flush_range(void* start, uint32_t wordCount) {
    BtDetour_FlushRange(start, wordCount);
}

static uint32_t emit_far_branch(uint32_t* dst, uint32_t target, BOOL linked, BOOL preserveR11, uint32_t bo, uint32_t bi) {
    uint32_t n = 0;
    if (preserveR11) {
        dst[n++] = PPC_STD(11, -8, 1); /* std r11, -8(r1) */
    }
    dst[n++] = PPC_LIS(11, (target >> 16) & 0xFFFFu);
    dst[n++] = PPC_ORI(11, 11, target & 0xFFFFu);
    dst[n++] = PPC_MTCTR(11);
    if (preserveR11) {
        dst[n++] = PPC_LD(11, -8, 1);  /* ld r11, -8(r1) */
    }
    dst[n++] = PPC_BCCTR(bo, bi, linked ? 1u : 0u);
    return n;
}

static uint32_t copy_and_relocate_insn(uint32_t* dst, const uint32_t* src) {
    uint32_t insn = *src;
    uint32_t op   = insn & PPC_OP_MASK;
    uint32_t pc   = (uint32_t)(uintptr_t)src;

    if (op == PPC_OP_B) {
        int32_t disp = (int32_t)(insn & 0x03FFFFFCu);
        if (disp & 0x02000000) {
            disp |= (int32_t)0xFC000000u;
        }
        {
            uint32_t target = (insn & 2u) ? (uint32_t)disp : (uint32_t)((int32_t)pc + disp);
            return emit_far_branch(dst, target, (insn & 1u) != 0, TRUE, 20u, 0u);
        }
    } else if (op == PPC_OP_BC) {
        uint32_t bo = (insn >> 21) & 31u;
        uint32_t bi = (insn >> 16) & 31u;
        int32_t  disp = (int32_t)(insn & 0x0000FFFCu);
        if (disp & 0x00008000) {
            disp |= (int32_t)0xFFFF0000u;
        }
        {
            uint32_t target = (insn & 2u) ? (uint32_t)disp : (uint32_t)((int32_t)pc + disp);
            return emit_far_branch(dst, target, (insn & 1u) != 0, TRUE, bo, bi);
        }
    }

    dst[0] = insn;
    return 1u;
}

BOOL BtDetour_Install(BT_DETOUR* d, void* source, void* target) {
    uint32_t* src;
    uint32_t* tramp;
    uint32_t  trampWords = 0;
    uint32_t  i;
    uint32_t  patch[4];

    if (d == NULL || source == NULL || target == NULL || d->installed) {
        return FALSE;
    }
    if (g_trampolineUsed + 40u > BT_TRAMPOLINE_WORDS) {
        return FALSE;
    }

    src   = (uint32_t*)source;
    tramp = &((uint32_t*)(uintptr_t)&bt_trampoline_pool)[g_trampolineUsed];

    for (i = 0; i < 4u; i++) {
        d->origInsns[i] = src[i];
        trampWords += copy_and_relocate_insn(&tramp[trampWords], &src[i]);
    }
    /* Jump back from trampoline to source + 16 */
    trampWords += emit_far_branch(&tramp[trampWords], (uint32_t)(uintptr_t)source + 16u, FALSE, TRUE, 20u, 0u);

    ppc_flush_range(tramp, trampWords);
    g_trampolineUsed += trampWords;

    d->hookSource = source;
    d->hookTarget = target;
    d->trampoline = tramp;

    /* Emit 4-word jump at function entry */
    emit_far_branch(patch, (uint32_t)(uintptr_t)target, FALSE, FALSE, 20u, 0u);
    for (i = 0; i < 4u; i++) {
        src[i] = patch[i];
    }
    ppc_flush_range(src, 4u);

    d->installed = TRUE;
    return TRUE;
}

VOID BtDetour_Remove(BT_DETOUR* d) {
    uint32_t* src;
    uint32_t  i;
    if (d == NULL || !d->installed || d->hookSource == NULL) {
        return;
    }
    src = (uint32_t*)d->hookSource;
    for (i = 0; i < 4u; i++) {
        src[i] = d->origInsns[i];
    }
    ppc_flush_range(src, 4u);
    d->installed = FALSE;
}
