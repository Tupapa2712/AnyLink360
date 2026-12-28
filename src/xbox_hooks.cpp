// SPDX-License-Identifier: GPL-3.0-or-later
#include "xbox_hooks.h"
#include "xbox_hook_policy.h"
#include "usbd_cfglen_policy.h"
#include "config_store.h"
#include "logger.h"
#include "compat.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
typedef LONG NTSTATUS;
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)

// Estructuras XEX2 / LDR oficiales del kernel Xbox 360 (17559)
typedef struct _XEX_IMPORT_DESCRIPTOR {
    DWORD Size;
    DWORD NameTableSize;
    DWORD ModuleCount;
} XEX_IMPORT_DESCRIPTOR, *PXEX_IMPORT_DESCRIPTOR;

typedef struct _XEX_IMPORT_TABLE_ORG {
    DWORD TableSize;
    BYTE  NextImportDigest[20];
    DWORD ModuleNumber;
    DWORD Version[2];
    BYTE  Unused;
    BYTE  ModuleIndex;
    WORD  ImportCount;
    DWORD ImportStubAddr[1];
} XEX_IMPORT_TABLE_ORG, *PXEX_IMPORT_TABLE_ORG;

typedef struct _LDR_DATA_TABLE_ENTRY_MIN {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InClosureOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID NtHeadersBase;
    PVOID ImageBase;
    DWORD SizeOfNtImage;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } FullDllName;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } BaseDllName;
    DWORD Flags;
    DWORD SizeOfFullImage;
    PVOID EntryPoint;
    WORD  LoadCount;
    WORD  ModuleIndex;
    PVOID DllBaseOriginal;
    DWORD CheckSum;
    DWORD ModuleLoadFlags;
    DWORD TimeDateStamp;
    PVOID LoadedImports;
    PVOID XexHeaderBase;
} LDR_DATA_TABLE_ENTRY_MIN, *PLDR_DATA_TABLE_ENTRY_MIN;

typedef struct _XBOX_KRNL_VERSION_HS {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION_HS;

extern "C" {
    NTSTATUS __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    NTSTATUS __stdcall XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID Address);
    PVOID    __stdcall RtlImageXexHeaderField(PVOID XexHeaderBase, DWORD ImageField);
    BOOLEAN  __stdcall MmIsAddressValid(PVOID VirtualAddress);
    extern XBOX_KRNL_VERSION_HS* XboxKrnlVersion;
}

static void WriteJump16(u32* address, u32 destination) {
    if (destination & 0x8000) {
        address[0] = 0x3D600000 + (((destination >> 16) & 0xFFFF) + 1); // lis r11, hi+1
    } else {
        address[0] = 0x3D600000 + ((destination >> 16) & 0xFFFF);       // lis r11, hi
    }
    address[1] = 0x396B0000 + (destination & 0xFFFF);                 // addi r11, r11, lo
    address[2] = 0x7D6903A6;                                          // mtctr r11
    address[3] = 0x4E800420;                                          // bctr
}

// Devuelve lo original solo si lo que hay es nuestro. true: no queda nada nuestro ahi.
static bool RestoreWords(u32* at, const u32* ours, const u32* original, int words) {
    if (!KernelPatchPolicy::SameWords(at, ours, words)) {
        if (KernelPatchPolicy::SameWords(at, original, words)) return true;
        LogInfo("Gancho en 0x%08X: otro plugin escribio encima; se deja como esta.",
                reinterpret_cast<u32>(at));
        return false;
    }
    for (int i = 0; i < words; ++i) at[i] = original[i];
    FlushPowerPCCache(at, static_cast<u32>(words) * 4u);
    return true;
}

static void WriteJump16Linked(u32* address, u32 destination) {
    if (destination & 0x8000) {
        address[0] = 0x3D600000 + (((destination >> 16) & 0xFFFF) + 1); // lis r11, hi+1
    } else {
        address[0] = 0x3D600000 + ((destination >> 16) & 0xFFFF);       // lis r11, hi
    }
    address[1] = 0x396B0000 + (destination & 0xFFFF);                 // addi r11, r11, lo
    address[2] = 0x7D6903A6;                                          // mtctr r11
    address[3] = 0x4E800421;                                          // bctrl
}

// 6 instrucciones (24 bytes): preserva r0 en red zone (-0x118(r1), debajo del
// area de guardado GPR/FPR de __savegprlr) para no pisar r11/r12 ni r26.
static void WriteFarBranchPreserve(u32* out, u32 dest, bool linked, u32 bo, u32 bi) {
    out[0] = 0xF801FEE8u;                                                // std   r0, -0x118(r1)
    out[1] = 0x3C000000u | ((dest >> 16) & 0xFFFFu);                     // lis   r0, hi
    out[2] = 0x60000000u | (dest & 0xFFFFu);                             // ori   r0, r0, lo
    out[3] = 0x7C0903A6u;                                                // mtctr r0
    out[4] = 0xE801FEE8u;                                                // ld    r0, -0x118(r1)
    out[5] = 0x4C000420u | ((bo & 31u) << 21) | ((bi & 31u) << 16) | (linked ? 1u : 0u); // bcctr BO, BI, LK
}

// Obtiene el nombre del módulo importado dentro de NameTable usando impTable->ModuleIndex.
// En XEX2 los nombres están alineados a 4 bytes (null-terminated + padding de ceros).
static const char* GetImportModuleName(const char* stringTable, DWORD nameTableSize, BYTE moduleIndex) {
    if (!stringTable || nameTableSize == 0 || !IsMemoryAddressValid(stringTable)) {
        return NULL;
    }
    DWORD offset = 0;
    for (BYTE idx = 0; idx < moduleIndex; ++idx) {
        while (offset < nameTableSize && stringTable[offset] != '\0') {
            ++offset;
        }
        while (offset < nameTableSize && stringTable[offset] == '\0') {
            ++offset;
        }
        if (offset >= nameTableSize) {
            return NULL;
        }
    }
    if (offset >= nameTableSize || !IsMemoryAddressValid(stringTable + offset)) {
        return NULL;
    }
    return stringTable + offset;
}

static bool DecodePowerPCThunkTarget(const u32* addr, u32& outTarget, u32** outIndirectSlot);

bool HasForeignHookAt(const void* targetAddress) {
    if (!targetAddress) {
        return true;
    }
    const u32* p = reinterpret_cast<const u32*>(targetAddress);
    if (!IsMemoryAddressValid(p) || !IsMemoryAddressValid(p + 3)) {
        return true;
    }
    __try {
        // Thunk absoluto de 16 bytes (lis/ori|addi|lwz/mtctr/bctr).
        u32 prevDest = 0;
        u32* indirectSlot = NULL;
        if (DecodePowerPCThunkTarget(p, prevDest, &indirectSlot) && prevDest != 0) {
            return true;
        }
        // Rama b/bl de 4 bytes (hook clasico de plugins/Stealth Servers).
        const u32 w0 = p[0];
        if ((w0 & 0xFC000000u) == 0x48000000u) {
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
    return false;
}

// Decodifica las 3 variantes de thunk PowerPC de 16 bytes usadas por XEX2:
//   lis r11, hi  +  (ori / addi / lwz) r11, ...  +  mtctr r11  +  bctr
static bool DecodePowerPCThunkTarget(const u32* addr, u32& outTarget, u32** outIndirectSlot) {
    outTarget = 0;
    if (outIndirectSlot) {
        *outIndirectSlot = NULL;
    }
    if (!IsMemoryAddressValid(addr) || !IsMemoryAddressValid(addr + 3)) {
        return false;
    }

    u32 w0 = addr[0];
    u32 w1 = addr[1];
    u32 w2 = addr[2];
    u32 w3 = addr[3];

    // lis rN, hi (0x3C000000 | (N<<21)) ... mtctr rN ... bctr (0x4E800420)
    // Detecta r11, r12, r0 o cualquier registro scratch usado por plugins/stealth.
    if ((w0 & 0xFC1F0000u) != 0x3C000000u || w3 != 0x4E800420u) {
        return false;
    }
    const u32 reg = (w0 >> 21) & 31u;
    if (w2 != (0x7C0903A6u | (reg << 21))) {
        return false;
    }

    u32 hi = (w0 & 0xFFFFu) << 16;
    u32 op1 = (w1 & 0xFFFF0000u);
    const u32 regPair = (reg << 21) | (reg << 16);

    if (op1 == (0x60000000u | regPair)) {
        // ori rN, rN, lo
        outTarget = hi | (w1 & 0xFFFFu);
        return true;
    }
    if (op1 == (0x38000000u | regPair)) {
        // addi rN, rN, lo (con signo)
        outTarget = hi + static_cast<int>(static_cast<short>(w1 & 0xFFFFu));
        return true;
    }
    if (op1 == (0x80000000u | regPair)) {
        // lwz rN, lo(rN) -> indirección a puntero en memoria de datos
        u32 slotAddr = hi + static_cast<int>(static_cast<short>(w1 & 0xFFFFu));
        u32* slot = reinterpret_cast<u32*>(slotAddr);
        if (IsMemoryAddressValid(slot)) {
            outTarget = *slot;
            if (outIndirectSlot) {
                *outIndirectSlot = slot;
            }
            return true;
        }
    }
    return false;
}
#endif

bool IsMemoryAddressValid(const void* address) {
#ifdef _XBOX
    if (!address) {
        return false;
    }
    return MmIsAddressValid(const_cast<void*>(address)) != 0;
#else
    return address != NULL;
#endif
}

bool GetModuleImageRange(const char* moduleName, u32* outBase, u32* outSize) {
    if (outBase) *outBase = 0u;
    if (outSize) *outSize = 0u;
#ifdef _XBOX
    if (!moduleName || !outBase || !outSize) return false;
    HANDLE hModule = NULL;
    if (XexGetModuleHandle(moduleName, &hModule) != STATUS_SUCCESS || hModule == NULL ||
        !IsMemoryAddressValid(hModule)) {
        return false;
    }
    // En Xbox 360 el HANDLE de modulo apunta a su LDR_DATA_TABLE_ENTRY.
    const LDR_DATA_TABLE_ENTRY_MIN* e = reinterpret_cast<const LDR_DATA_TABLE_ENTRY_MIN*>(hModule);
    const u32 base = reinterpret_cast<u32>(e->ImageBase);
    const u32 size = static_cast<u32>(e->SizeOfFullImage);
    if (base == 0u || size == 0u || size > 0x04000000u || !IsMemoryAddressValid(e->ImageBase)) {
        return false;
    }
    *outBase = base;
    *outSize = size;
    return true;
#else
    (void)moduleName;
    return false;
#endif
}

void* ResolveModuleExport(const char* moduleName, u32 ordinal) {
#ifdef _XBOX
    if (!moduleName) {
        return NULL;
    }
    HANDLE hModule = NULL;
    if (XexGetModuleHandle(moduleName, &hModule) != STATUS_SUCCESS || hModule == NULL) {
        return NULL;
    }
    void* procAddr = NULL;
    if (XexGetProcedureAddress(hModule, ordinal, &procAddr) != STATUS_SUCCESS) {
        return NULL;
    }
    if (!IsMemoryAddressValid(procAddr)) {
        return NULL;
    }
    return procAddr;
#else
    (void)moduleName;
    (void)ordinal;
    return NULL;
#endif
}

#ifdef _XBOX
extern "C" __declspec(naked) void AnyLink_PowerPC_Icbi(void* /*addr*/) {
    __emit(0x7C001FAC); // icbi 0, r3
    __emit(0x4E800020); // blr
}
#endif

void FlushPowerPCCache(void* address, u32 size) {
#ifdef _XBOX
    if (!address || size == 0) {
        return;
    }
    const u32 start = reinterpret_cast<u32>(address) & ~127u;
    const u32 end   = reinterpret_cast<u32>(address) + size;
    for (u32 addr = start; addr < end; addr += 128u) {
        __dcbst(0, reinterpret_cast<void*>(addr));
    }
    __sync();
    typedef void (*IcbiFn)(void*);
    IcbiFn volatile pIcbi = AnyLink_PowerPC_Icbi;
    for (u32 addr = start; addr < end; addr += 128u) {
        pIcbi(reinterpret_cast<void*>(addr));
    }
    __sync();
    __emit(0x4C00012C); // isync
#else
    (void)address;
    (void)size;
#endif
}

// 1 = variante RGH/JTAG: aplica UsbdSecPatch si el kernel no lo trae.
// 0 = variante ABadAvatar/XeUnshackle: NO toca nada; usa el del sistema.
#ifndef ANYLINK_INCLUDE_USBDSEC
#define ANYLINK_INCLUDE_USBDSEC 1
#endif

#ifdef _XBOX
static u32* g_usbdAuthAddr = NULL;
static u32  g_usbdAuthOrig[2] = { 0u, 0u };
static bool g_usbdAuthPatchedByUs = false;

// XInputCapsPatch (dispew): dos ediciones en RAM del relleno de capabilities
// de clase 2 (build 17559), con verificacion de opcode original.
static u32* g_xicapsBailAddr = NULL;
static u32  g_xicapsBailOrig = 0u;
static bool g_xicapsBailPatchedByUs = false;
static u32* g_xicapsFlagsAddr = NULL;
static u32  g_xicapsFlagsOrig = 0u;
static bool g_xicapsFlagsPatchedByUs = false;
static u32  g_wgcLenOrig = 0u;            // 0: no lo hemos escrito
static volatile LONG g_wgcLenActive = 0;
#endif

bool UsbdSec_EnsurePatch() {
#ifdef _XBOX
    __try {
        bool authActive = false;

        void* auth = ResolveModuleExport("xboxkrnl.exe", 745u); // UsbdIsDeviceAuthenticated
        if (auth && IsMemoryAddressValid(auth)) {
            u32* p = reinterpret_cast<u32*>(auth);
            if (IsMemoryAddressValid(p) && IsMemoryAddressValid(p + 1)) {
                const WORD build = (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion))
                    ? XboxKrnlVersion->Build : 0u;
                const KernelPatchDecision what = KernelPatchPolicy::UsbdSec(
                    build, p[0], p[1], HasForeignHookAt(auth), ANYLINK_INCLUDE_USBDSEC != 0);
                if (what == KPATCH_ALREADY) {
                    authActive = true;
                    LogInfo("[USBD] UsbdIsDeviceAuthenticated ya parcheado (canonico); se usa tal cual.");
                } else if (what == KPATCH_FOREIGN) {
                    authActive = true;
                    LogInfo("[USBD] UsbdIsDeviceAuthenticated con hook ajeno (no canonico); no se toca (fail-closed).");
                } else if (what == KPATCH_UNEXPECTED) {
                    LogError("[USBD] Kernel %u o bytes no esperados en 0x%08X (%08X %08X); UsbdSecPatch no se escribe.",
                             static_cast<unsigned>(build), reinterpret_cast<unsigned>(p), p[0], p[1]);
                } else {
#if ANYLINK_INCLUDE_USBDSEC
                    if (!g_usbdAuthPatchedByUs) {
                        g_usbdAuthAddr = p;
                        g_usbdAuthOrig[0] = p[0];
                        g_usbdAuthOrig[1] = p[1];
                        g_usbdAuthPatchedByUs = true;
                    }
                    // No hay volcado del que citar los bytes originales de cada kernel: se anotan.
                    LogInfo("[USBD] UsbdIsDeviceAuthenticated en 0x%08X (kernel %u): %08X %08X.%s",
                            reinterpret_cast<unsigned>(p), static_cast<unsigned>(build), p[0], p[1],
                            (build == 17559u && p != reinterpret_cast<u32*>(0x800D8748u))
                                ? " Direccion distinta de la de 17559 retail." : "");
                    p[0] = 0x38600001u; // li r3, 1
                    p[1] = 0x4E800020u; // blr
                    FlushPowerPCCache(p, 8u);
                    authActive = true;
                    LogInfo("[USBD] UsbdSecPatch applied by AnyLink (RGH/JTAG, reversible).");
#else
                    LogError("[USBD] XeUnshackle no dejo activo su UsbdSecPatch y AnyLink no lo escribe: "
                             "un mando XInput sin licencia puede no responder.");
#endif
                }
            }
        } else {
            LogInfo("[USBD] UsbdIsDeviceAuthenticated not resolved; skipping UsbdSecPatch.");
        }

        // NOTA: se elimino el parche de WgcAddDevice en direccion fija 0x800F98E0.
        // Esa escritura a direccion hardcodeada causaba E71/corrupcion en kernels
        // parcheados (J-Runner/XeUnshackle) y en builds distintas de la esperada.
        // Las capabilities de mandos XInput de clase 2 se corrigen aparte con
        // XInputCaps_EnsurePatch() (verificando el opcode original).
        return authActive;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[USBD] Exception applying UsbdSecPatch: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
#else
    return false;
#endif
}

void UsbdSec_RestorePatch() {
#ifdef _XBOX
    __try {
        static const u32 kOurs[2] = { 0x38600001u, 0x4E800020u };
        if (g_usbdAuthPatchedByUs && g_usbdAuthAddr &&
            IsMemoryAddressValid(g_usbdAuthAddr) && IsMemoryAddressValid(g_usbdAuthAddr + 1) &&
            RestoreWords(g_usbdAuthAddr, kOurs, g_usbdAuthOrig, 2)) {
            g_usbdAuthPatchedByUs = false;
            LogInfo("[USBD] UsbdSecPatch restored on shutdown.");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
#endif
}

bool XInputCaps_EnsurePatch() {
#ifdef _XBOX
    __try {
        const WORD build = (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion))
            ? XboxKrnlVersion->Build : 0u;
        if (build != 17559u) {
            LogInfo("[XICAPS] Build %u != 17559; XInputCapsPatch omitido (solo 17559).",
                    static_cast<unsigned>(build));
            return false;
        }

        // Sitios del "class-2 capabilities filler" (0x800F9F68) en kernel 17559.
        // Se verifica SIEMPRE el opcode original antes de escribir (fail-closed).
        const u32 kBailAddr  = 0x800F9F98u;  // beq 0x800FA074 -> nop
        const u32 kFlagsAddr = 0x800F9FC8u;  // lbz r11,0xA2(r10) -> li r11,0x0E

        u32* pBail = reinterpret_cast<u32*>(kBailAddr);
        if (IsMemoryAddressValid(pBail)) {
            const u32 op = *pBail;
            const KernelPatchDecision what =
                KernelPatchPolicy::Word(build, 17559u, op, 0x418200DCu, 0x60000000u);
            if (what == KPATCH_WRITE) {
                if (!g_xicapsBailPatchedByUs) {
                    g_xicapsBailAddr = pBail;
                    g_xicapsBailOrig = op;
                    g_xicapsBailPatchedByUs = true;
                }
                *pBail = 0x60000000u; // nop
                FlushPowerPCCache(pBail, 4u);
                LogInfo("[XICAPS] Caps filler: beq -> nop (clase 2 reportara GAMEPAD).");
            } else if (what == KPATCH_ALREADY) {
                LogInfo("[XICAPS] Caps filler ya en nop; sin cambios.");
            } else {
                LogInfo("[XICAPS] Opcode inesperado en 0x800F9F98 (0x%08X); omitido (fail-closed).",
                        static_cast<unsigned>(op));
            }
        }

        u32* pFlags = reinterpret_cast<u32*>(kFlagsAddr);
        if (IsMemoryAddressValid(pFlags)) {
            const u32 op = *pFlags;
            const KernelPatchDecision what =
                KernelPatchPolicy::Word(build, 17559u, op, 0x896A00A2u, 0x3960000Eu);
            if (what == KPATCH_WRITE) {
                if (!g_xicapsFlagsPatchedByUs) {
                    g_xicapsFlagsAddr = pFlags;
                    g_xicapsFlagsOrig = op;
                    g_xicapsFlagsPatchedByUs = true;
                }
                *pFlags = 0x3960000Eu; // li r11, 0x0E (Flags WIRELESS|VOICE|PMD)
                FlushPowerPCCache(pFlags, 4u);
                LogInfo("[XICAPS] Caps Flags -> 0x000E aplicado.");
            } else if (what == KPATCH_ALREADY) {
                LogInfo("[XICAPS] Caps Flags ya en 0x000E; sin cambios.");
            } else {
                LogInfo("[XICAPS] Opcode inesperado en 0x800F9FC8 (0x%08X); omitido (fail-closed).",
                        static_cast<unsigned>(op));
            }
        }
        return g_xicapsBailPatchedByUs || g_xicapsFlagsPatchedByUs;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[XICAPS] Exception: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
#else
    return false;
#endif
}

void XInputCaps_RestorePatch() {
#ifdef _XBOX
    __try {
        if (g_xicapsBailPatchedByUs && g_xicapsBailAddr && IsMemoryAddressValid(g_xicapsBailAddr) &&
            *g_xicapsBailAddr == 0x60000000u) {
            *g_xicapsBailAddr = g_xicapsBailOrig;
            FlushPowerPCCache(g_xicapsBailAddr, 4u);
            g_xicapsBailPatchedByUs = false;
            LogInfo("[XICAPS] Caps filler restaurado.");
        }
        if (g_xicapsFlagsPatchedByUs && g_xicapsFlagsAddr && IsMemoryAddressValid(g_xicapsFlagsAddr) &&
            *g_xicapsFlagsAddr == 0x3960000Eu) {
            *g_xicapsFlagsAddr = g_xicapsFlagsOrig;
            FlushPowerPCCache(g_xicapsFlagsAddr, 4u);
            g_xicapsFlagsPatchedByUs = false;
            LogInfo("[XICAPS] Caps Flags restaurado.");
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
#endif
}

bool XInputWgcLen_EnsurePatch() {
#ifdef _XBOX
    __try {
        const WORD build = (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion))
            ? XboxKrnlVersion->Build : 0u;
        u32* w = reinterpret_cast<u32*>(KernelPatchPolicy::kWgcLenSite);
        if (build != 17559u || !IsMemoryAddressValid(w) || !IsMemoryAddressValid(w + 9)) return false;
        const KernelPatchDecision what = KernelPatchPolicy::WgcLength(build, w);
        if (what == KPATCH_WRITE) {
            g_wgcLenOrig = w[4];
            w[4] = KernelPatchPolicy::WgcPatched(w[4]);
            FlushPowerPCCache(&w[4], 4u);
            LogInfo("[XINPUT] Mandos por cable con informes de mas de 20 bytes: aceptados (%08X -> %08X).",
                    g_wgcLenOrig, w[4]);
        } else if (what != KPATCH_ALREADY) {
            LogInfo("[XINPUT] Codigo inesperado en 0x%08X; no se toca.", KernelPatchPolicy::kWgcLenSite);
            return false;
        }
        InterlockedExchange(&g_wgcLenActive, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    return false;
#endif
}

void XInputWgcLen_RestorePatch() {
#ifdef _XBOX
    __try {
        InterlockedExchange(&g_wgcLenActive, 0);
        u32* at = reinterpret_cast<u32*>(KernelPatchPolicy::kWgcLenSite) + 4;
        const u32 ours = KernelPatchPolicy::WgcPatched(g_wgcLenOrig);
        if (g_wgcLenOrig != 0u && IsMemoryAddressValid(at) && RestoreWords(at, &ours, &g_wgcLenOrig, 1)) {
            g_wgcLenOrig = 0u;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
#endif
}

bool XInputWgcLen_IsActive() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_wgcLenActive, 0, 0) != 0;
#else
    return false;
#endif
}

static bool g_cfgLenOurs = false;

bool UsbdCfgLen_EnsurePatch() {
#ifdef _XBOX
    typedef UsbdCfgLenPolicy P;
    __try {
        u32* site = reinterpret_cast<u32*>(P::kSetupLenAddress);
        const u32* len = reinterpret_cast<const u32*>(P::kTransferLenAddress);
        u32* cave = reinterpret_cast<u32*>(P::kCaveAddress);
        const u32 build = (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion)) ? XboxKrnlVersion->Build : 0u;
        if (g_cfgLenOurs) return true;
        if (build != P::kKernelVersion || !IsMemoryAddressValid(site) || !IsMemoryAddressValid(len) ||
            !IsMemoryAddressValid(cave) || !IsMemoryAddressValid(cave + P::kCaveWords - 1) ||
            !P::CanInstall(build, *site, *len, reinterpret_cast<const uint32_t*>(cave))) {
            LogInfo("[USBD] usbd_cfglen_patch: kernel o bytes no esperados; no se toca nada.");
            return false;
        }
        for (int i = 0; i < P::kCaveWords; ++i) cave[i] = P::Cave()[i];
        FlushPowerPCCache(cave, P::kCaveWords * 4u);
        g_cfgLenOurs = true;
        *site = P::Branch(P::kSetupLenAddress, P::kCaveAddress);
        FlushPowerPCCache(site, 4u);
        LogInfo("[USBD] usbd_cfglen_patch: los reintentos piden descriptores mas cortos.");
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    return false;
#endif
}

void UsbdCfgLen_RestorePatch() {
#ifdef _XBOX
    typedef UsbdCfgLenPolicy P;
    __try {
        // El hueco no se borra: otro nucleo podria estar dentro. Sin el salto nadie llega a el.
        const u32 ours = P::Branch(P::kSetupLenAddress, P::kCaveAddress), original = P::kSetupLenOpcode;
        if (g_cfgLenOurs && RestoreWords(reinterpret_cast<u32*>(P::kSetupLenAddress), &ours, &original, 1)) {
            g_cfgLenOurs = false;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
#endif
}

bool VerifyOpcodeSignature(const u32* address, u32 expectedOpcode, u32 opcodeMask) {
    if (!IsMemoryAddressValid(address)) {
        return false;
    }
    u32 word = *address;
    if (word == 0 || word == 0xFFFFFFFF) {
        return false;
    }
    if (opcodeMask != 0 && ((word & opcodeMask) != (expectedOpcode & opcodeMask))) {
        return false;
    }
    return true;
}

void LogXex2ModuleImports(
    const char* targetModuleName,
    const char* importedModuleName,
    const u32* probeOrdinals,
    u32 probeCount
) {
#ifdef _XBOX
    if (!targetModuleName || !importedModuleName) {
        return;
    }

    __try {
        HANDLE hTarget = NULL;
        if (XexGetModuleHandle(targetModuleName, &hTarget) != STATUS_SUCCESS || !IsMemoryAddressValid(hTarget)) {
            LogError("XEX2 Diag: módulo '%s' no está mapeado.", targetModuleName);
            return;
        }

        PLDR_DATA_TABLE_ENTRY_MIN ldr = reinterpret_cast<PLDR_DATA_TABLE_ENTRY_MIN>(hTarget);
        if (!IsMemoryAddressValid(ldr->XexHeaderBase)) {
            LogError("XEX2 Diag: XexHeaderBase inválido para '%s'.", targetModuleName);
            return;
        }

        PXEX_IMPORT_DESCRIPTOR importDesc = reinterpret_cast<PXEX_IMPORT_DESCRIPTOR>(
            RtlImageXexHeaderField(ldr->XexHeaderBase, 0x000103FF)
        );
        if (!IsMemoryAddressValid(importDesc)) {
            LogError("XEX2 Diag: no se encontró XEX_HEADER_IMPORT_LIBRARIES en '%s'.", targetModuleName);
            return;
        }

        LogInfo("XEX2 Diag: Tabla de importaciones encontrada en '%s' (ModuleCount=%u, NameTableSize=%u).",
                targetModuleName,
                static_cast<unsigned>(importDesc->ModuleCount),
                static_cast<unsigned>(importDesc->NameTableSize));

        const char* stringTable = reinterpret_cast<const char*>(importDesc + 1);
        const u8* tableCursor = reinterpret_cast<const u8*>(stringTable) + importDesc->NameTableSize;

        for (DWORD modIdx = 0; modIdx < importDesc->ModuleCount; ++modIdx) {
            const XEX_IMPORT_TABLE_ORG* impTable = reinterpret_cast<const XEX_IMPORT_TABLE_ORG*>(tableCursor);
            if (!IsMemoryAddressValid(impTable) || impTable->TableSize < sizeof(XEX_IMPORT_TABLE_ORG)) {
                break;
            }

            const char* modName = GetImportModuleName(stringTable, importDesc->NameTableSize, impTable->ModuleIndex);
            if (modName) {
                LogInfo("XEX2 Diag:   Import[%u] idx=%u módulo='%s' (ImportCount=%u)",
                        static_cast<unsigned>(modIdx),
                        static_cast<unsigned>(impTable->ModuleIndex),
                        modName,
                        static_cast<unsigned>(impTable->ImportCount));

                if (_stricmp(modName, importedModuleName) == 0 && probeOrdinals && probeCount > 0) {
                    for (u32 p = 0; p < probeCount; ++p) {
                        void* targetFn = ResolveModuleExport(importedModuleName, probeOrdinals[p]);
                        u32 targetAddr = reinterpret_cast<u32>(targetFn);
                        int matchedRecords = 0;
                        if (targetAddr != 0) {
                            for (WORD r = 0; r < impTable->ImportCount; ++r) {
                                u32* recAddr = reinterpret_cast<u32*>(impTable->ImportStubAddr[r]);
                                if (!IsMemoryAddressValid(recAddr)) {
                                    continue;
                                }
                                u32 decoded = 0;
                                u32* indSlot = NULL;
                                if (*recAddr == targetAddr ||
                                    (DecodePowerPCThunkTarget(recAddr, decoded, &indSlot) && decoded == targetAddr)) {
                                    ++matchedRecords;
                                }
                            }
                        }
                        LogInfo("XEX2 Diag:   Sonda %s@%u (0x%08X) -> %d coincidencia(s) en '%s'.",
                                importedModuleName,
                                static_cast<unsigned>(probeOrdinals[p]),
                                static_cast<unsigned>(targetAddr),
                                matchedRecords,
                                targetModuleName);
                    }
                }
            }

            tableCursor += impTable->TableSize;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepción controlada en LogXex2ModuleImports: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
#else
    (void)targetModuleName;
    (void)importedModuleName;
    (void)probeOrdinals;
    (void)probeCount;
#endif
}

bool InstallChainedIatHook(
    const char* targetModuleName,
    const char* importedModuleName,
    u32 importOrdinal,
    void* detourFunction,
    IatHookRecord& outRecord
) {
    memset(&outRecord, 0, sizeof(outRecord));
#ifdef _XBOX
    if (!targetModuleName || !importedModuleName || !detourFunction) {
        return false;
    }

    __try {
        HANDLE hTarget = NULL;
        if (XexGetModuleHandle(targetModuleName, &hTarget) != STATUS_SUCCESS || !IsMemoryAddressValid(hTarget)) {
            LogInfo("XEX2 Hook: módulo destino '%s' aún no está mapeado.", targetModuleName);
            return false;
        }

        PLDR_DATA_TABLE_ENTRY_MIN ldr = reinterpret_cast<PLDR_DATA_TABLE_ENTRY_MIN>(hTarget);
        if (!IsMemoryAddressValid(ldr->XexHeaderBase)) {
            return false;
        }

        // XEX_HEADER_IMPORT_LIBRARIES = 0x000103FF
        PXEX_IMPORT_DESCRIPTOR importDesc = reinterpret_cast<PXEX_IMPORT_DESCRIPTOR>(
            RtlImageXexHeaderField(ldr->XexHeaderBase, 0x000103FF)
        );
        if (!IsMemoryAddressValid(importDesc)) {
            return false;
        }

        void* resolvedTarget = ResolveModuleExport(importedModuleName, importOrdinal);
        if (!resolvedTarget) {
            LogInfo("XEX2 Hook: no se pudo resolver %s@%u.", importedModuleName, static_cast<unsigned>(importOrdinal));
            return false;
        }

        u32 targetAddr = reinterpret_cast<u32>(resolvedTarget);
        u32 detourAddr = reinterpret_cast<u32>(detourFunction);

        const char* stringTable = reinterpret_cast<const char*>(importDesc + 1);
        const u8* tableCursor = reinterpret_cast<const u8*>(stringTable) + importDesc->NameTableSize;

        for (DWORD modIdx = 0; modIdx < importDesc->ModuleCount; ++modIdx) {
            const XEX_IMPORT_TABLE_ORG* impTable = reinterpret_cast<const XEX_IMPORT_TABLE_ORG*>(tableCursor);
            if (!IsMemoryAddressValid(impTable) || impTable->TableSize < sizeof(XEX_IMPORT_TABLE_ORG)) {
                break;
            }

            const char* modName = GetImportModuleName(stringTable, importDesc->NameTableSize, impTable->ModuleIndex);
            if (modName && _stricmp(modName, importedModuleName) == 0) {
                for (WORD r = 0; r < impTable->ImportCount; ++r) {
                    u32* recAddr = reinterpret_cast<u32*>(impTable->ImportStubAddr[r]);
                    if (!IsMemoryAddressValid(recAddr)) {
                        continue;
                    }

                    // Caso 1: Entrada IAT directa en memoria de datos
                    if (*recAddr == targetAddr && !outRecord.hasIatSlot) {
                        outRecord.iatSlot = recAddr;
                        outRecord.originalIatValue = *recAddr;
                        outRecord.hasIatSlot = true;

                        *recAddr = detourAddr;
                        FlushPowerPCCache(recAddr, sizeof(u32));
                        continue;
                    }

                    // Caso 2: Thunk PowerPC de 16 bytes en .text (lis + ori/addi/lwz + mtctr + bctr)
                    u32 decoded = 0;
                    u32* indirectSlot = NULL;
                    if (DecodePowerPCThunkTarget(recAddr, decoded, &indirectSlot) && decoded == targetAddr) {
                        if (XboxIatHookPolicy::IsIndirectThunk(indirectSlot)) {
                            // Thunk indirecto lwz: el slot es la unica fuente de
                            // verdad. Nunca reescribir las instrucciones del
                            // thunk con WriteJump16; si el slot ya se parcheo,
                            // no hay nada mas que hacer con esta entrada.
                            if (XboxIatHookPolicy::ShouldPatchIndirectSlot(true, outRecord.hasIatSlot)) {
                                outRecord.iatSlot = indirectSlot;
                                outRecord.originalIatValue = *indirectSlot;
                                outRecord.hasIatSlot = true;

                                *indirectSlot = detourAddr;
                                FlushPowerPCCache(indirectSlot, sizeof(u32));
                            }
                            continue;
                        }
                        if (XboxIatHookPolicy::ShouldPatchThunk(false, outRecord.hasThunkPatch)) {
                            outRecord.thunkAddress = recAddr;
                            for (int i = 0; i < 4; ++i) {
                                outRecord.originalThunkBytes[i] = recAddr[i];
                            }
                            outRecord.hasThunkPatch = true;

                            WriteJump16(recAddr, detourAddr);
                            FlushPowerPCCache(recAddr, 16);
                        }
                    }
                }
            }

            tableCursor += impTable->TableSize;
        }

        if (outRecord.hasIatSlot || outRecord.hasThunkPatch) {
            outRecord.originalTarget = targetAddr;
            outRecord.detourTarget = detourAddr;
            outRecord.ordinal = importOrdinal;
            outRecord.active = true;
            LogInfo("XEX2 Hook instalado: %s -> %s@%u (iat=%d, thunk=%d, orig=0x%08X).",
                    targetModuleName,
                    importedModuleName,
                    static_cast<unsigned>(importOrdinal),
                    outRecord.hasIatSlot ? 1 : 0,
                    outRecord.hasThunkPatch ? 1 : 0,
                    static_cast<unsigned>(outRecord.originalTarget));
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepción controlada en InstallChainedIatHook (%s -> %s@%u): 0x%08X",
                 targetModuleName, importedModuleName, static_cast<unsigned>(importOrdinal),
                 static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
#else
    (void)targetModuleName;
    (void)importedModuleName;
    (void)importOrdinal;
    (void)detourFunction;
#endif
    return false;
}

bool RestoreChainedIatHook(IatHookRecord& record) {
    bool clean = true;
#ifdef _XBOX
    if (!record.active) {
        return true;
    }
    __try {
        if (record.hasIatSlot && IsMemoryAddressValid(record.iatSlot)) {
            clean = RestoreWords(record.iatSlot, &record.detourTarget, &record.originalIatValue, 1);
        }
        if (record.hasThunkPatch && IsMemoryAddressValid(record.thunkAddress) &&
            IsMemoryAddressValid(record.thunkAddress + 3)) {
            u32 ours[4];
            WriteJump16(ours, record.detourTarget);
            if (!RestoreWords(record.thunkAddress, ours, record.originalThunkBytes, 4)) clean = false;
        }
        record.active = false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        record.active = false;
    }
#else
    record.active = false;
#endif
    return clean;
}

bool InstallChainedTrampoline(
    void* targetAddress,
    void* detourFunction,
    void* execStubBuffer,
    u32 execStubWordCapacity,
    TrampolineHookRecord& outRecord
) {
    memset(&outRecord, 0, sizeof(outRecord));
#ifdef _XBOX
    if (!targetAddress || !detourFunction || !execStubBuffer || execStubWordCapacity < 24) {
        return false;
    }

    u32* target = reinterpret_cast<u32*>(targetAddress);
    u32* stub   = reinterpret_cast<u32*>(execStubBuffer);

    if (!IsMemoryAddressValid(target) || !IsMemoryAddressValid(target + 3) ||
        !IsMemoryAddressValid(stub)   || !IsMemoryAddressValid(stub + execStubWordCapacity - 1)) {
        LogError("Trampoline abortado: dirección target=0x%08X o stub=0x%08X inválida.",
                 reinterpret_cast<u32>(target), reinterpret_cast<u32>(stub));
        return false;
    }

    __try {
        if (Config_GetDiagVerbose()) {
            LogInfo("Trampoline 0x%08X prólogo original: %08X %08X %08X %08X",
                    reinterpret_cast<u32>(target),
                    static_cast<unsigned>(target[0]),
                    static_cast<unsigned>(target[1]),
                    static_cast<unsigned>(target[2]),
                    static_cast<unsigned>(target[3]));
        }

        // Si algún Stealth Server u otro plugin ya colocó un salto de 16 bytes, encadenar limpiamente
        u32 prevDest = 0;
        u32* indSlot = NULL;
        if (DecodePowerPCThunkTarget(target, prevDest, &indSlot) && prevDest != 0) {
            WriteJump16(stub, prevDest);
            FlushPowerPCCache(stub, 16);

            outRecord.targetAddress = target;
            outRecord.execStubAddress = stub;
            for (int i = 0; i < 4; ++i) {
                outRecord.originalBytes[i] = target[i];
            }

            WriteJump16(outRecord.patchedBytes, reinterpret_cast<u32>(detourFunction));
            WriteJump16(target, reinterpret_cast<u32>(detourFunction));
            FlushPowerPCCache(target, 16);

            outRecord.active = true;
            LogInfo("Trampoline encadenado instalado sobre detour previo en 0x%08X -> prev=0x%08X.",
                    reinterpret_cast<u32>(target), static_cast<unsigned>(prevDest));
            return true;
        }

        // Si hay una rama b/bl de 4 bytes de otro plugin, NO se encadena: su
        // trampolin regresa a target+4, que quedaria dentro de nuestro salto de
        // 16 bytes (basura) -> cuelgue/crash. Fail-closed: no se instala.
        if ((target[0] & 0xFC000000u) == 0x48000000u) {
            LogError("Trampoline abortado en 0x%08X: hook ajeno de 4 bytes; no se encadena (fail-closed).",
                     reinterpret_cast<u32>(target));
            return false;
        }

        // Inspeccionar los 4 opcodes originales antes de modificar target (con relocalizacion b/bl/bc)
        u32 outIdx = 0;
        for (int i = 0; i < 4; ++i) {
            u32 insn = target[i];
            if (insn == 0 || insn == 0xFFFFFFFFu) {
                LogError("Trampoline abortado en 0x%08X: opcode inválido (%08X).",
                         reinterpret_cast<u32>(target), static_cast<unsigned>(insn));
                return false;
            }
            // Abortar si hay bctr/blr en las primeras 4 instrucciones
            if (insn == 0x4E800420u || insn == 0x4E800020u) {
                LogError("Trampoline abortado en 0x%08X: retorno/bctr en prólogo (%08X).",
                         reinterpret_cast<u32>(target), static_cast<unsigned>(insn));
                return false;
            }

            if ((insn & 0xFC000000u) == 0x40000000u) {
                // bc condicional (14-bit)
                if (insn & 2u) {
                    if (outIdx + 1u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    stub[outIdx++] = insn;
                } else {
                    if (outIdx + 6u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    const int rel = (static_cast<int>((insn & 0xFFFCu) << 16)) >> 16;
                    const u32 absDest = reinterpret_cast<u32>(&target[i]) + rel;
                    const u32 bo = (insn >> 21) & 31u;
                    const u32 bi = (insn >> 16) & 31u;
                    const bool lk = (insn & 1u) != 0;
                    const u32 targetBase = reinterpret_cast<u32>(target);
                    if ((bo & 4u) == 0u || (absDest >= targetBase && absDest < targetBase + 16u)) {
                        LogError("Trampoline abortado en 0x%08X: bc incompatible en prologo (%08X -> 0x%08X).",
                                 targetBase, static_cast<unsigned>(insn), absDest);
                        return false;
                    }
                    WriteFarBranchPreserve(&stub[outIdx], absDest, lk, bo, bi);
                    outIdx += 6u;
                }
            } else if ((insn & 0xFC000000u) == 0x48000000u) {
                // b / bl (24-bit)
                if (insn & 2u) {
                    if (outIdx + 1u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    stub[outIdx++] = insn;
                } else {
                    if (outIdx + 6u > execStubWordCapacity - 6u) {
                        return false;
                    }
                    const int rel = (static_cast<int>((insn & 0x03FFFFFCu) << 6)) >> 6;
                    const u32 absDest = reinterpret_cast<u32>(&target[i]) + rel;
                    const u32 targetBase = reinterpret_cast<u32>(target);
                    if (absDest >= targetBase && absDest < targetBase + 16u) {
                        LogError("Trampoline abortado en 0x%08X: rama interna en prologo (%08X -> 0x%08X).",
                                 targetBase, static_cast<unsigned>(insn), absDest);
                        return false;
                    }
                    const bool lk = (insn & 1u) != 0;
                    WriteFarBranchPreserve(&stub[outIdx], absDest, lk, 20u, 0u);
                    outIdx += 6u;
                }
            } else {
                if (outIdx + 1u > execStubWordCapacity - 6u) {
                    return false;
                }
                stub[outIdx++] = insn;
            }
        }

        if (outIdx + 6u > execStubWordCapacity) {
            return false;
        }

        WriteFarBranchPreserve(&stub[outIdx], reinterpret_cast<u32>(target) + 16u, false, 20u, 0u);
        outIdx += 6u;
        FlushPowerPCCache(stub, outIdx * sizeof(u32));

        outRecord.targetAddress = target;
        outRecord.execStubAddress = stub;
        for (int i = 0; i < 4; ++i) {
            outRecord.originalBytes[i] = target[i];
        }

        WriteJump16(outRecord.patchedBytes, reinterpret_cast<u32>(detourFunction));
        WriteJump16(target, reinterpret_cast<u32>(detourFunction));
        FlushPowerPCCache(target, 16);

        outRecord.active = true;
        if (Config_GetDiagVerbose()) {
            LogInfo("Trampoline PowerPC instalado en 0x%08X (stub .text=0x%08X, %u words).",
                    reinterpret_cast<u32>(target),
                    reinterpret_cast<u32>(stub),
                    static_cast<unsigned>(outIdx));
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepción controlada al instalar trampoline en 0x%08X: 0x%08X",
                 reinterpret_cast<u32>(target), static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
#else
    (void)targetAddress;
    (void)detourFunction;
    (void)execStubBuffer;
    (void)execStubWordCapacity;
    return false;
#endif
}

bool RestoreChainedTrampoline(TrampolineHookRecord& record) {
#ifdef _XBOX
    if (!record.active || !IsMemoryAddressValid(record.targetAddress) ||
        !IsMemoryAddressValid(record.targetAddress + 3)) {
        record.active = false;
        return true;
    }
    __try {
        record.active = false;
        return RestoreWords(record.targetAddress, record.patchedBytes, record.originalBytes, 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        record.active = false;
    }
#else
    record.active = false;
#endif
    return true;
}

HookShare HookUse_Describe(const HookUse& use) {
    HookShare s = { HOOK_FREE, 0u };
#ifdef _XBOX
    __try {
        const u32* const p = reinterpret_cast<const u32*>(use.target);
        if (!p || !use.record || !IsMemoryAddressValid(p) || !IsMemoryAddressValid(p + 3)) return s;
        u32 now[4];
        for (int i = 0; i < 4; ++i) now[i] = p[i];
        bool indirect = false;
        s = HookShare_Of(use.record->active, now, use.record->originalBytes, use.record->patchedBytes,
                         reinterpret_cast<u32>(p), indirect);
        u32 base = 0u, size = 0u;
        GetModuleImageRange(use.module, &base, &size);
        // Un gancho de 4 bytes suele ir a un hueco del propio modulo y de ahi al plugin.
        for (int hop = 0; s.jump != 0u && hop < 3; ++hop) {
            const u32* const at = reinterpret_cast<const u32*>(s.jump);
            if (indirect) {
                if (!IsMemoryAddressValid(at)) break;
                s.jump = *at;
                indirect = false;
                continue;
            }
            if (s.jump - base >= size) break;
            if (!IsMemoryAddressValid(at) || !IsMemoryAddressValid(at + 3)) break;
            const u32 next = HookJump_Target(at, s.jump, indirect);
            if (next == 0u) return HookShare_System(s);
            s.jump = next;
        }
        if (s.jump - base < size) return HookShare_System(s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s.state = HOOK_FREE;
        s.jump = 0u;
    }
#else
    (void)use;
#endif
    return s;
}

bool ForEachLoadedModule(void* self, void (*fn)(const char* file, const char* internalName, u32 base, u32 size)) {
#ifdef _XBOX
    // La lista del cargador no se puede bloquear desde aqui: cada paso se valida y hay tope.
    __try {
        const LIST_ENTRY* const start = reinterpret_cast<const LIST_ENTRY*>(self);
        if (!start || !IsMemoryAddressValid(start)) return false;
        const LIST_ENTRY* at = start->Flink;
        for (int i = 0; i < 128 && at != start; ++i, at = at->Flink) {
            if (!IsMemoryAddressValid(at)) return false;
            // La cabeza de la lista no es un modulo: sus campos no pasan estas comprobaciones.
            const LDR_DATA_TABLE_ENTRY_MIN* e = reinterpret_cast<const LDR_DATA_TABLE_ENTRY_MIN*>(at);
            if (!IsMemoryAddressValid(&e->XexHeaderBase)) continue;
            const u32 chars = e->BaseDllName.Length / 2u;
            const WCHAR* wide = e->BaseDllName.Buffer;
            if (chars == 0u || chars >= 64u || e->BaseDllName.Length > e->BaseDllName.MaximumLength ||
                !IsMemoryAddressValid(e->ImageBase) || !IsMemoryAddressValid(wide) ||
                !IsMemoryAddressValid(wide + chars - 1u)) continue;
            char file[64];
            for (u32 c = 0; c < chars; ++c) file[c] = (wide[c] < 0x80) ? static_cast<char>(wide[c]) : '?';
            file[chars] = '\0';
            char inner[64];
            inner[0] = '\0';
            // XEX_HEADER_PE_MODULE_NAME: tamano y nombre original, aunque renombren el archivo.
            if (IsMemoryAddressValid(e->XexHeaderBase)) {
                const DWORD* name = reinterpret_cast<const DWORD*>(
                    RtlImageXexHeaderField(e->XexHeaderBase, 0x000183FFu));
                if (IsMemoryAddressValid(name) && IsMemoryAddressValid(name + 17)) {
                    memcpy(inner, name + 1, sizeof(inner) - 1u);
                    inner[sizeof(inner) - 1u] = '\0';
                }
            }
            fn(file, inner, reinterpret_cast<u32>(e->ImageBase), static_cast<u32>(e->SizeOfFullImage));
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    (void)self; (void)fn;
    return false;
#endif
}
