// SPDX-License-Identifier: GPL-3.0-or-later
#include "xinput_virtual.h"
#include "anylink_time.h"
#include "bt_hid.h"
#include "ble_hogp.h"
#include "usb_hid.h"
#include "kbm_map.h"
#include "logger.h"
#include "xbox_hooks.h"
#include "ampjack_bridge.h"
#include "config_store.h"
#include "remap.h"
#include "periph.h"
#include "title_profile.h"
#include "hid_device_class_policy.h"
#include "hid_stability_policy.h"
#include "input_probe_policy.h"

#include <string.h>

#ifdef _XBOX
#include <xtl.h>

#ifndef XINPUT_DEVSUBTYPE_GUITAR
#define XINPUT_DEVSUBTYPE_GUITAR 0x06
#endif

typedef LONG NTSTATUS;
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif
#ifndef STATUS_DEVICE_NOT_CONNECTED
#define STATUS_DEVICE_NOT_CONNECTED ((NTSTATUS)0xC000009DL)
#endif

typedef struct _XBOX_KRNL_VERSION_XV {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION_XV, *PXBOX_KRNL_VERSION_XV;

extern "C" {
    extern PXBOX_KRNL_VERSION_XV XboxKrnlVersion;
    BOOLEAN __stdcall MmIsAddressValid(PVOID VirtualAddress);
}

namespace {

// Valores verificados por HidDriver360: XAM registra el dispositivo virtual
// con estos UID/contexto y el kernel XInputdReadState recibe el contexto.
// Mismos identificadores que hiddriver360: el emulador de Xbox clasica (XeFu)
// reconoce los mandos virtuales con contextos 0x10000005..0x10000008. Con
// 0x10000008..0x1000000B el pad funcionaba en Xbox 360 pero XeFu no lo veia.
static const DWORD kCtxBase     = 0x10000005u;
static const DWORD kVirtualUid  = 0xA7553952u;
static const DWORD kBindAddr17559 = 0x816D9060u;
static const DWORD kBindAddr17489 = 0x817A34B8u;

typedef LONG (*XInputdReadState_t)(DWORD ctx, DWORD* pkt, XINPUT_GAMEPAD* pad, DWORD* unk);
typedef DWORD (*XamInputGetState_t)(DWORD user, DWORD flags, XINPUT_STATE* state);
typedef DWORD (*XamInputSetState_t)(DWORD user, DWORD flags, XINPUT_VIBRATION* vib,
                                    BYTE amp, BYTE freq, BYTE off);
typedef DWORD (*XamInputGetCaps_t)(DWORD user, DWORD flags, XINPUT_CAPABILITIES* caps);
typedef DWORD (*XamInputGetCapsEx_t)(DWORD unk, DWORD user, DWORD flags, void* caps);
typedef int   (*XamUserBindDeviceCallback_t)(DWORD uid, DWORD ctx, BYTE category,
                                             BYTE disconnect, BYTE* outUser);
typedef VOID  (*XamInputSendXenonButtonPress_t)(DWORD dwUserIndex);

// Compatibilidad: builds retail conocidos con ABI USBD/XAM estable.
bool IsSupportedKernelBuild(WORD build) {
    switch (build) {
        case 17559: case 17511: case 17489: case 17349: case 17150: case 16747:
        case 16537: case 16202: case 15574: case 14719: case 14699:
        case 13604: case 13599: case 12611:
            return true;
        default:
            return false;
    }
}

// Igual que XINPUT_CAPABILITIES_EX del kernel (3 DWORD extra).
#pragma pack(push, 4)
struct XInputCapsExK {
    BYTE             Type;
    BYTE             SubType;
    WORD             Flags;
    XINPUT_GAMEPAD   Gamepad;
    XINPUT_VIBRATION Vibration;
    DWORD            unk1;
    DWORD            unk2;
    DWORD            unk3;
};
#pragma pack(pop)

static XInputdReadState_t  g_origRead = NULL;
static XamInputSetState_t  g_origSetState = NULL;
static XamInputGetCaps_t   g_origGetCapsStd = NULL;
static XamInputGetCapsEx_t g_origGetCaps = NULL;
static XamInputGetState_t  g_origGetState = NULL;
static XamInputGetState_t  g_pfnGetState = NULL;
static XamUserBindDeviceCallback_t g_bind = NULL;
static XamInputSendXenonButtonPress_t g_pfnSendXenon = NULL;
static volatile LONG g_suppressGuide = 0;
static volatile LONG g_overlayCapture = 0;
// #35 (diag_verbose=1): llamadas a los hooks existentes, ver input_probe_policy.h.
static volatile LONG g_probeCalls[INPUT_PROBE_COUNTERS];
static InputProbe g_inputProbe;
static volatile LONG g_overlayButtons = 0;
static volatile LONG g_overlayThumbLX = 0;
static volatile LONG g_overlaySeenMs  = 0;

static const int kMaxXvSlots = 4;

struct XvSlot {
    volatile LONG active;
    volatile LONG bound;
    volatile LONG user;
    volatile LONG packet;
    volatile LONG leftMotor;
    volatile LONG rightMotor;
    volatile LONG rumbleDirty;
    volatile LONG guidePending;
    volatile LONG srcType;
    volatile LONG srcSlot;
    volatile LONG devClass;   // HidDevClass: subtipo XInput de este jugador
    DWORD ctx;
    DWORD uid;
    DWORD lastGuideMs;
    DWORD unbindAtMs;
    volatile LONG prevGuide;
    u8    lastPushedUser;
};

static XvSlot g_vslots[kMaxXvSlots];
static volatile LONG g_available = 0;
static CRITICAL_SECTION g_xamBindLock;
static volatile LONG g_xamBindLockState = 0; // 0=uninit, 1=initing, 2=ready

static void EnsureXamBindLock() {
    if (InterlockedCompareExchange(&g_xamBindLockState, 1, 0) == 0) {
        InitializeCriticalSection(&g_xamBindLock);
        InterlockedExchange(&g_xamBindLockState, 2);
    } else {
        while (InterlockedCompareExchange(&g_xamBindLockState, 0, 0) == 1) {
            Sleep(1);
        }
    }
}

// Per-hook lock-free thread reentrancy guard (max 8 concurrent threads per hook).
// Separate tables per hook prevent nested XAM -> kernel calls (e.g. XamInputGetState
// calling XInputdReadState on the same thread) from colliding with each other.
struct ReentGuardTable {
    volatile LONG tids[8];
};

static ReentGuardTable g_reentRead;
static ReentGuardTable g_reentSetState;
static ReentGuardTable g_reentGetCaps;
static ReentGuardTable g_reentGetCapsStd;
static ReentGuardTable g_reentGetState;

static void ResetReentGuard(ReentGuardTable& tbl) {
    for (int i = 0; i < 8; ++i) InterlockedExchange(&tbl.tids[i], 0);
}

static bool EnterGuard(ReentGuardTable& tbl, int& outSlot) {
    outSlot = -1;
    const LONG tid = static_cast<LONG>(GetCurrentThreadId());
    if (tid == 0) return false;
    for (int i = 0; i < 8; ++i) {
        if (InterlockedCompareExchange(&tbl.tids[i], 0, 0) == tid) {
            return false;
        }
    }
    for (int i = 0; i < 8; ++i) {
        if (InterlockedCompareExchange(&tbl.tids[i], tid, 0) == 0) {
            outSlot = i;
            return true;
        }
    }
    return false;
}

static void LeaveGuard(ReentGuardTable& tbl, int slot) {
    if (slot >= 0 && slot < 8) {
        InterlockedExchange(&tbl.tids[slot], 0);
    }
}
// Se activa si el trampolin original lanzo una excepcion (prueba de estabilidad).
static volatile LONG g_hookFault = 0;
static volatile LONG g_enabled = 1;
static volatile LONG g_bindFailLogged = 0;
// 1 = compatibilidad con Stealth Servers (no encadenar hooks ajenos).
static volatile LONG g_safeHooks = 1;
// 1 = instalar XInputdReadState (kernel). 0 = solo ruta XAM.
static volatile LONG g_kernelHooks = 1;
// Aviso unico si la firma del bind cambia en caliente.
static volatile LONG g_bindInvalidLogged = 0;
// 1 = el titulo actual esta en la lista de excepciones: no se sirve el pad
// virtual. Los hooks siguen instalados (dejan pasar el mando nativo).
static volatile LONG g_titleBlocked = 0;
// 1 = titulo actual = emulador Xenon Fusion (juegos Xbox clasica,
// 0xFFFE07D2). Se relaja el hook XAM (no debe pisar el camino de XeFu) y se
// aceptan los contextos virtuales 0x10000005..7 que usa el emulador, igual
// que hiddriver360.
static volatile LONG g_ogTitleMode = 0;
// Diagnostico pasivo: el hook de kernel solo incrementa este contador (sin
// logs ni llamadas al sistema dentro del hook); Xv_Tick imprime el aviso.
static volatile LONG g_ogServedReads = 0;
static volatile LONG g_ogServedLogged = 0;
static volatile LONG g_ogSetStateStored = 0;
static volatile LONG g_ogSetStateLogged = 0;
static volatile LONG g_ogRumblePushLogged = 0;
static volatile LONG g_ogLastLeft = 0;
static volatile LONG g_ogLastRight = 0;

static void InitXvSlots() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        memset(&g_vslots[i], 0, sizeof(g_vslots[i]));
        g_vslots[i].user = -1;
        g_vslots[i].ctx  = kCtxBase + static_cast<DWORD>(i);
        g_vslots[i].uid  = kVirtualUid + static_cast<DWORD>(i);
        g_vslots[i].lastPushedUser = 0xFFu;
    }
}

static int FindSlotByContext(DWORD ctx) {
    if (ctx < kCtxBase || ctx >= kCtxBase + static_cast<DWORD>(kMaxXvSlots)) return -1;
    const int idx = static_cast<int>(ctx - kCtxBase);
    return (InterlockedCompareExchange(&g_vslots[idx].active, 0, 0) != 0) ? idx : -1;
}

static int FindSlotBySource(u8 srcType, u8 srcSlot) {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) == 0) continue;
        if (InterlockedCompareExchange(&g_vslots[i].srcType, 0, 0) == static_cast<LONG>(srcType) &&
            InterlockedCompareExchange(&g_vslots[i].srcSlot, 0, 0) == static_cast<LONG>(srcSlot)) {
            return i;
        }
    }
    return -1;
}

static int FindSlotByUser(DWORD reqUser, int skipSlot = -1) {
    if ((reqUser & 0xFFu) == 0xFFu) {
        int bestSlot = -1;
        LONG bestUser = 99;
        for (int i = 0; i < kMaxXvSlots; ++i) {
            if (i == skipSlot) continue;
            if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) == 0) continue;
            const LONG u = InterlockedCompareExchange(&g_vslots[i].user, 0, 0);
            if (u >= 0 && u < bestUser) {
                bestUser = u;
                bestSlot = i;
            }
        }
        return bestSlot;
    }
    const LONG target = static_cast<LONG>(reqUser & 3u);
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (i == skipSlot) continue;
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0 &&
            InterlockedCompareExchange(&g_vslots[i].user, 0, 0) == target) {
            return i;
        }
    }
    return -1;
}

static bool ReadSourcePad(int v, HidPadState& out) {
    if (v < 0 || v >= kMaxXvSlots) {
        memset(&out, 0, sizeof(out));
        return false;
    }
    const LONG st = InterlockedCompareExchange(&g_vslots[v].srcType, 0, 0);
    const u32  sl = static_cast<u32>(InterlockedCompareExchange(&g_vslots[v].srcSlot, 0, 0));
    if (st == static_cast<LONG>(XV_SRC_USB)) return HidUsb_GetGamepadStateSlot(sl, out);
    if (st == static_cast<LONG>(XV_SRC_BT))  return BtHid_GetSlotGamepadState(sl, out);
    if (st == static_cast<LONG>(XV_SRC_BLE)) return BleHogp_GetPadState(out);
    if (st == static_cast<LONG>(XV_SRC_KBM))     return Kbm_GetPadState(out);
    if (st == static_cast<LONG>(XV_SRC_AMPJACK)) return AmpJack_GetSlotPadState(static_cast<int>(sl), out);
    memset(&out, 0, sizeof(out));
    return false;
}

static bool GetSourcePadState(int v, HidPadState& out) {
    if (!ReadSourcePad(v, out)) return false;
    TitleProfile_Fresh(out);
    return true;
}

static TrampolineHookRecord g_hookRead;
static TrampolineHookRecord g_hookSetState;
static TrampolineHookRecord g_hookGetCaps;
static TrampolineHookRecord g_hookGetCapsStd;
static TrampolineHookRecord g_hookGetState;

// Stubs ejecutables (.text) de 32 words (128B) donde InstallChainedTrampoline
// construye el trampolin hacia el codigo original. Primer opcode unico (ICF).
static __declspec(naked) void Stub_XamInputGetState() {
    __emit(0x60000014); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XInputdReadState() {
    __emit(0x60000011); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XamInputSetState() {
    __emit(0x60000012); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XamInputGetCapsEx() {
    __emit(0x60000013); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

static __declspec(naked) void Stub_XamInputGetCaps() {
    __emit(0x60000015); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
}

// Deadzone escalada: al salir del centro se reescala a todo el recorrido.
// Restar el deadzone sin reescalar (version anterior) perdia ~18% del rango y
// hacia que los sticks se sintieran duros/imprecisos.
static short ApplyDeadzone(short v, short dz) {
    if (dz <= 0) return v;
    const int range = 32767 - dz;
    if (range <= 0) return 0;
    if (v > dz) {
        const int r = ((v - dz) * 32767) / range;
        return static_cast<short>(r > 32767 ? 32767 : r);
    }
    if (v < -dz) {
        const int r = ((v + dz) * 32767) / range;
        return static_cast<short>(r < -32768 ? -32768 : r);
    }
    return 0;
}

static const short kStickDeadzone = XV_STICK_DEADZONE;

static void FillGamepadFromPad(XINPUT_GAMEPAD& dst, const HidPadState& st, int slotIdx) {
    // Un volante no lleva la zona muerta de stick: tiene la de su calibracion.
    const bool wheel = InterlockedCompareExchange(&g_vslots[slotIdx].devClass, 0, 0) == HID_CLASS_WHEEL;
    memset(&dst, 0, sizeof(dst));
    // Mantener 0x0400 (Guide) en el estado que ve XAM: permite que el HUD
    // detecte pulsacion prolongada (menu de apagado/reinicio) ademas del
    // XamInputSendXenonButtonPress de flanco. Los juegos lo ignoran.
    dst.wButtons      = static_cast<WORD>(st.buttons & 0xFFFFu);
    dst.bLeftTrigger  = st.leftTrigger;
    dst.bRightTrigger = st.rightTrigger;
    dst.sThumbLX      = ApplyDeadzone(st.leftX, wheel ? 0 : kStickDeadzone);
    dst.sThumbLY      = ApplyDeadzone(st.leftY, kStickDeadzone);
    dst.sThumbRX      = ApplyDeadzone(st.rightX, kStickDeadzone);
    dst.sThumbRY      = ApplyDeadzone(st.rightY, kStickDeadzone);
}

static bool PadHasInput(const HidPadState& st) {
    if ((st.buttons & static_cast<u16>(~HID_PAD_GUIDE_BIT)) != 0u) return true;
    if (st.leftTrigger > 20u || st.rightTrigger > 20u) return true;
    if (ApplyDeadzone(st.leftX, kStickDeadzone) != 0 ||
        ApplyDeadzone(st.leftY, kStickDeadzone) != 0 ||
        ApplyDeadzone(st.rightX, kStickDeadzone) != 0 ||
        ApplyDeadzone(st.rightY, kStickDeadzone) != 0) {
        return true;
    }
    return false;
}

static bool IsAnyUserQuery(DWORD user, DWORD flags) {
    return (((user & 0xFFu) == 0xFFu) || ((flags & 0x40000000u) != 0u));
}

static bool FlagsAllowGamepad(DWORD flags) {
    const DWORD types = flags & 0xFFu;
    return (types == 0u) || ((types & 0x01u) != 0u);
}

// Kernel state reader detour: serves virtual contexts (0x10000005..0x10000008).
// CRITICAL BARRIER: a synthetic context must NEVER reach xboxkrnl!XInputdReadState.
//
// Igual que hiddriver360: este hook debe ser minimo y seguro dentro de XeFu
// (juegos Xbox clasica). NO llamar a LogInfo/fopen, EnterCriticalSection,
// GetCurrentThreadId ni MmIsAddressValid aqui dentro: XeFu puede invocar
// XInputdReadState en un contexto donde esas llamadas cuelgan/bugcheckean la
// consola (anillo rojo). Solo se leen/escriben estructuras del pad y contadores.
static LONG Hook_XInputdReadState(DWORD ctx, DWORD* pkt, XINPUT_GAMEPAD* pad, DWORD* unk) {
    const bool virtualCtx =
        (ctx >= kCtxBase && ctx < kCtxBase + static_cast<DWORD>(kMaxXvSlots));

    if (virtualCtx) {
        InterlockedIncrement(&g_probeCalls[INPUT_PROBE_KERNEL486]);
        if (pad == NULL) return static_cast<LONG>(0xC000000DL);
        if (InterlockedCompareExchange(&g_titleBlocked, 0, 0) != 0) {
            return STATUS_DEVICE_NOT_CONNECTED;
        }
        const int v = FindSlotByContext(ctx);
        if (v < 0) return STATUS_DEVICE_NOT_CONNECTED;
        LONG result = STATUS_DEVICE_NOT_CONNECTED;
        __try {
            HidPadState st;
            if (GetSourcePadState(v, st)) {
                FillGamepadFromPad(*pad, st, v);
                if (pkt) *pkt = static_cast<DWORD>(InterlockedIncrement(&g_vslots[v].packet));
                if (unk) *unk = 0;
                if (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0) {
                    InterlockedIncrement(&g_ogServedReads);
                }
                result = STATUS_SUCCESS;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = STATUS_DEVICE_NOT_CONNECTED;
        }
        return result;
    }

    LONG result = STATUS_DEVICE_NOT_CONNECTED;
    if (g_origRead) {
        __try {
            result = g_origRead(ctx, pkt, pad, unk);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = STATUS_DEVICE_NOT_CONNECTED;
        }
    }
    return result;
}

// Intercepts BEFORE XAM for virtual players so XAM never passes synthetic contexts to kernel.
static DWORD Hook_XamInputSetState(DWORD user, DWORD flags, XINPUT_VIBRATION* vib,
                                   BYTE amp, BYTE freq, BYTE off) {
    if (vib && !MmIsAddressValid(vib)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentSetState, reentSlot);
    const bool anyUser = IsAnyUserQuery(user, flags);
    const bool allowPad = FlagsAllowGamepad(flags);
    const bool ogMode = (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0);

    if (entered && allowPad && !anyUser && InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            DWORD r = ERROR_SUCCESS;
            __try {
                if (vib) {
                    InterlockedExchange(&g_vslots[v].leftMotor, vib->wLeftMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rightMotor, vib->wRightMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rumbleDirty, 1);
                    if (ogMode) {
                        InterlockedExchange(&g_ogLastLeft, vib->wLeftMotorSpeed);
                        InterlockedExchange(&g_ogLastRight, vib->wRightMotorSpeed);
                        InterlockedIncrement(&g_ogSetStateStored);
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                r = ERROR_DEVICE_NOT_CONNECTED;
            }
            LeaveGuard(g_reentSetState, reentSlot);
            return r;
        }
    }

    DWORD result = ERROR_DEVICE_NOT_CONNECTED;
    if (g_origSetState) {
        __try {
            result = g_origSetState(user, flags, vib, amp, freq, off);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = ERROR_DEVICE_NOT_CONNECTED;
        }
    }
    // anyUser: si XAM original no tiene mando nativo, usar el pad virtual.
    // En modo OG (XeFu) ademas se redirige al primer pad virtual activo si
    // XeFu pide la vibracion con otro indice de usuario sin mando nativo.
    if (entered && allowPad && result != ERROR_SUCCESS &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0 &&
        (anyUser || ogMode)) {
        int v = FindSlotByUser(anyUser ? 0xFFu : user);
        if (v < 0 && ogMode) v = FindSlotByUser(0xFFu);
        if (v >= 0) {
            __try {
                if (vib) {
                    InterlockedExchange(&g_vslots[v].leftMotor, vib->wLeftMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rightMotor, vib->wRightMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rumbleDirty, 1);
                    if (ogMode) {
                        InterlockedExchange(&g_ogLastLeft, vib->wLeftMotorSpeed);
                        InterlockedExchange(&g_ogLastRight, vib->wRightMotorSpeed);
                        InterlockedIncrement(&g_ogSetStateStored);
                    }
                }
                result = ERROR_SUCCESS;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                result = ERROR_DEVICE_NOT_CONNECTED;
            }
        }
    }
    LeaveGuard(g_reentSetState, reentSlot);
    return result;
}

// A GIP guitar (Riffmaster / RB4) has its own subtype on its own slot, so a gamepad next to
// it stays a gamepad. Guitar Hero II plays only a subtype-7 guitar as a guitar (on subtype 6
// it keeps its gamepad layout). The global guitar mode still wins (gip_guitar_policy.h).
static BYTE VirtualSubType(int v) {
    if (InterlockedCompareExchange(&g_vslots[v].srcType, 0, 0) == static_cast<LONG>(XV_SRC_AMPJACK)) {
        const u8 guitar = AmpJack_GetSlotGuitarSubtype(
            static_cast<int>(InterlockedCompareExchange(&g_vslots[v].srcSlot, 0, 0)), Remap_GetGuitarMode());
        if (guitar != 0u) return guitar;
    }
    const LONG cls = InterlockedCompareExchange(&g_vslots[v].devClass, 0, 0);
    return HidClass_XinputSubtype(static_cast<u8>(cls), Remap_GetGuitarMode());
}

static void FillVirtualCapsEx(XInputCapsExK* caps, int v) {
    memset(caps, 0, sizeof(*caps));
    caps->Type    = XINPUT_DEVTYPE_GAMEPAD;
    caps->SubType = VirtualSubType(v);
    caps->Flags   = 0x0001u; // XINPUT_CAPS_FFB_SUPPORTED
    caps->Gamepad.wButtons = 0xF3FFu;
    caps->Gamepad.bLeftTrigger = 0xFFu;
    caps->Gamepad.bRightTrigger = 0xFFu;
    caps->Gamepad.sThumbLX = -64;
    caps->Gamepad.sThumbLY = -64;
    caps->Gamepad.sThumbRX = -64;
    caps->Gamepad.sThumbRY = -64;
    caps->Vibration.wLeftMotorSpeed  = 0xFF00u;
    caps->Vibration.wRightMotorSpeed = 0xFF00u;
}

static void FillVirtualCapsStd(XINPUT_CAPABILITIES* caps, int v) {
    memset(caps, 0, sizeof(*caps));
    caps->Type    = XINPUT_DEVTYPE_GAMEPAD;
    caps->SubType = VirtualSubType(v);
    caps->Flags   = XINPUT_CAPS_FFB_SUPPORTED;
    caps->Gamepad.wButtons        = 0xF3FFu;
    caps->Gamepad.bLeftTrigger    = 0xFFu;
    caps->Gamepad.bRightTrigger   = 0xFFu;
    caps->Gamepad.sThumbLX        = -64;
    caps->Gamepad.sThumbLY        = -64;
    caps->Gamepad.sThumbRX        = -64;
    caps->Gamepad.sThumbRY        = -64;
    caps->Vibration.wLeftMotorSpeed  = 0xFF00u;
    caps->Vibration.wRightMotorSpeed = 0xFF00u;
}

// CapabilitiesEx (xam@685): intercepts BEFORE XAM for virtual players.
static DWORD Hook_XamInputGetCapabilitiesEx(DWORD unk, DWORD user, DWORD flags, void* capsPtr) {
    InterlockedIncrement(&g_probeCalls[INPUT_PROBE_CAPS]);
    if (capsPtr && !MmIsAddressValid(capsPtr)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentGetCaps, reentSlot);
    const bool anyUser = IsAnyUserQuery(user, flags);
    const bool allowPad = FlagsAllowGamepad(flags);

    if (entered && allowPad && !anyUser && capsPtr != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            DWORD r = ERROR_SUCCESS;
            __try {
                FillVirtualCapsEx(reinterpret_cast<XInputCapsExK*>(capsPtr), v);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                r = ERROR_DEVICE_NOT_CONNECTED;
            }
            LeaveGuard(g_reentGetCaps, reentSlot);
            return r;
        }
    }

    DWORD result = ERROR_DEVICE_NOT_CONNECTED;
    if (g_origGetCaps) {
        __try {
            result = g_origGetCaps(unk, user, flags, capsPtr);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = ERROR_DEVICE_NOT_CONNECTED;
        }
    }
    if (entered && allowPad && anyUser && result != ERROR_SUCCESS && capsPtr != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int anyV = FindSlotByUser(0xFFu);
        if (anyV >= 0) {
            __try {
                FillVirtualCapsEx(reinterpret_cast<XInputCapsExK*>(capsPtr), anyV);
                result = ERROR_SUCCESS;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                result = ERROR_DEVICE_NOT_CONNECTED;
            }
        }
    }
    LeaveGuard(g_reentGetCaps, reentSlot);
    return result;
}

// Standard XInput capabilities (XamInputGetCapabilities, xam@400).
static DWORD Hook_XamInputGetCapabilities(DWORD user, DWORD flags, XINPUT_CAPABILITIES* caps) {
    InterlockedIncrement(&g_probeCalls[INPUT_PROBE_CAPS]);
    if (caps && !MmIsAddressValid(caps)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentGetCapsStd, reentSlot);
    const bool anyUser = IsAnyUserQuery(user, flags);
    const bool allowPad = FlagsAllowGamepad(flags);

    if (entered && allowPad && !anyUser && caps != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            DWORD r = ERROR_SUCCESS;
            __try {
                FillVirtualCapsStd(caps, v);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                r = ERROR_DEVICE_NOT_CONNECTED;
            }
            LeaveGuard(g_reentGetCapsStd, reentSlot);
            return r;
        }
    }

    DWORD result = ERROR_DEVICE_NOT_CONNECTED;
    if (g_origGetCapsStd) {
        __try {
            result = g_origGetCapsStd(user, flags, caps);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = ERROR_DEVICE_NOT_CONNECTED;
        }
    }
    if (entered && allowPad && anyUser && result != ERROR_SUCCESS && caps != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int anyV = FindSlotByUser(0xFFu);
        if (anyV >= 0) {
            __try {
                FillVirtualCapsStd(caps, anyV);
                result = ERROR_SUCCESS;
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                result = ERROR_DEVICE_NOT_CONNECTED;
            }
        }
    }
    LeaveGuard(g_reentGetCapsStd, reentSlot);
    return result;
}

static bool ValidateBindSignature(DWORD addr) {
    if (addr == 0) return false;
    const u32* p = reinterpret_cast<const u32*>(addr);
    if (!MmIsAddressValid(reinterpret_cast<PVOID>(const_cast<u32*>(p))) ||
        !MmIsAddressValid(reinterpret_cast<PVOID>(const_cast<u32*>(p + 2)))) {
        return false;
    }
    // Firma verificada por BT360/HidDriver360 en 17559 (y 17489 devkit).
    return (p[0] == 0x7C8B2378u && p[1] == 0x7CA42B78u && p[2] == 0x54CA063Fu);
}

// Revalida la firma antes de CADA bind/unbind: si un Stealth Server u otra
// actualizacion parchea XAM despues del arranque, no se llama codigo cambiado.
static bool BindFunctionStillValid() {
    return g_bind != NULL && ValidateBindSignature(reinterpret_cast<DWORD>(g_bind));
}

// Localiza XamUserBindDeviceCallback: primero las direcciones verificadas y,
// si no, un escaneo por firma en el rango de xam.xex (como BT360). Asi un solo
// build cubre 17559, 17489 y otras revisiones sin compilar variantes.
static DWORD FindBindCallback() {
    if (ValidateBindSignature(kBindAddr17559)) return kBindAddr17559;
    if (ValidateBindSignature(kBindAddr17489)) return kBindAddr17489;
    for (DWORD addr = 0x81680000u; addr < 0x817F0000u; addr += 4u) {
        if (!MmIsAddressValid(reinterpret_cast<PVOID>(addr))) continue;
        if (ValidateBindSignature(addr)) {
            LogInfo("[XV] XamUserBindDeviceCallback por firma en 0x%08X.",
                    static_cast<unsigned>(addr));
            return addr;
        }
    }
    return 0u;
}

// XamInputGetState (xam@401): works both alongside kernel bind AND standalone
// (handles XUSER_INDEX_ANY 0xFF and unbound P1 with zero official controllers).

// Un puerto sin mando real puede devolver ERROR_SUCCESS con paquete 0 y todo a
// cero (estado "fantasma"). Un mando fisico, aunque este en reposo, siempre
// incrementa dwPacketNumber. Solo en ese caso se permite que un pad virtual
// ocupe el puerto; la ocupacion real se decide ademas con capacidades.
static bool StateLooksInactive(const XINPUT_STATE& st) {
    if (st.dwPacketNumber != 0u) return false;
    return st.Gamepad.wButtons == 0u &&
           st.Gamepad.bLeftTrigger == 0u &&
           st.Gamepad.bRightTrigger == 0u &&
           st.Gamepad.sThumbLX == 0 &&
           st.Gamepad.sThumbLY == 0 &&
           st.Gamepad.sThumbRX == 0 &&
           st.Gamepad.sThumbRY == 0;
}

static DWORD Hook_XamInputGetState(DWORD user, DWORD flags, XINPUT_STATE* state) {
    InterlockedIncrement(&g_probeCalls[state ? INPUT_PROBE_XAM401 : INPUT_PROBE_XAM401_NULL]);
    // XAM usa state == NULL como consulta de conexion. Si el original no
    // conoce el pad virtual (bind no disponible / bind soltado al cambiar de
    // titulo), sintetizamos ERROR_SUCCESS para que menus como XBGuard y los
    // juegos no crean que no hay mando.
    if (!state) {
        int reentSlot = -1;
        const bool entered = EnterGuard(g_reentGetState, reentSlot);
        DWORD result = ERROR_DEVICE_NOT_CONNECTED;
        __try {
            result = g_origGetState ? g_origGetState(user, flags, state)
                                    : ERROR_DEVICE_NOT_CONNECTED;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = ERROR_DEVICE_NOT_CONNECTED;
        }
        if (entered && result != ERROR_SUCCESS &&
            InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0 &&
            FlagsAllowGamepad(flags)) {
            const int v = FindSlotByUser(IsAnyUserQuery(user, flags) ? 0xFFu : user);
            if (v >= 0) result = ERROR_SUCCESS;
        }
        LeaveGuard(g_reentGetState, reentSlot);
        return result;
    }
    if (!MmIsAddressValid(state)) return ERROR_DEVICE_NOT_CONNECTED;
    // XeFu (juegos Xbox clasica) lee el mando virtual por la ruta original de
    // XAM -> xboxkrnl!XInputdReadState (nuestro hook de kernel), igual que
    // hiddriver360. El hook de XamInputGetState se deja pasar tal cual en OG
    // para no interferir con la entrada de XeFu.
    if (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0) {
        __try {
            return g_origGetState ? g_origGetState(user, flags, state)
                                  : ERROR_DEVICE_NOT_CONNECTED;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return ERROR_DEVICE_NOT_CONNECTED;
        }
    }

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentGetState, reentSlot);
    DWORD result = ERROR_DEVICE_NOT_CONNECTED;
    const bool anyUser = IsAnyUserQuery(user, flags);
    const bool allowPad = FlagsAllowGamepad(flags);

    __try {
        if (g_origGetState) {
            result = g_origGetState(user, flags, state);
        }
        if (entered && allowPad &&
            InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
            if (anyUser) {
                if (result != ERROR_SUCCESS || StateLooksInactive(*state)) {
                    int chosen = -1;
                    HidPadState chosenPad;
                    memset(&chosenPad, 0, sizeof(chosenPad));

                    // Pass 1: prefer any active virtual controller that currently has input.
                    for (int i = 0; i < kMaxXvSlots; ++i) {
                        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) == 0) continue;
                        if (InterlockedCompareExchange(&g_vslots[i].user, 0, 0) < 0) continue;
                        HidPadState tmp;
                        if (GetSourcePadState(i, tmp) && PadHasInput(tmp)) {
                            chosen = i;
                            chosenPad = tmp;
                            break;
                        }
                    }

                    // Pass 2: if no physical controller responded, still report our
                    // lowest-index virtual controller (e.g. P1) as connected.
                    if (chosen < 0) {
                        const int firstV = FindSlotByUser(0xFFu);
                        if (firstV >= 0 && GetSourcePadState(firstV, chosenPad)) {
                            chosen = firstV;
                        }
                    }

                    if (chosen >= 0) {
                        state->dwPacketNumber = static_cast<DWORD>(InterlockedIncrement(&g_vslots[chosen].packet));
                        FillGamepadFromPad(state->Gamepad, chosenPad, chosen);
                        result = ERROR_SUCCESS;
                    }
                }
            } else {
                const int v = FindSlotByUser(user);
                if (v >= 0) {
                    // Un estado fantasma (SUCCESS + paquete 0 + todo a cero) o un
                    // fallo siempre se reemplaza por el pad virtual, aunque el
                    // bind este activo. Asi el mando no "muere" al entrar al juego.
                    if (result != ERROR_SUCCESS || StateLooksInactive(*state)) {
                        HidPadState st;
                        if (GetSourcePadState(v, st)) {
                            state->dwPacketNumber = static_cast<DWORD>(InterlockedIncrement(&g_vslots[v].packet));
                            FillGamepadFromPad(state->Gamepad, st, v);
                            result = ERROR_SUCCESS;
                        }
                    }
                } else if ((user & 3u) == 0u && result != ERROR_SUCCESS) {
                    const int fallbackV = FindSlotByUser(0xFFu);
                    HidPadState st;
                    if (fallbackV >= 0 && GetSourcePadState(fallbackV, st)) {
                        state->dwPacketNumber = static_cast<DWORD>(InterlockedIncrement(&g_vslots[fallbackV].packet));
                        FillGamepadFromPad(state->Gamepad, st, fallbackV);
                        result = ERROR_SUCCESS;
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_hookFault, 1);
        result = ERROR_DEVICE_NOT_CONNECTED;
    }
    if (result == ERROR_SUCCESS &&
        InterlockedCompareExchange(&g_overlayCapture, 0, 0) != 0) {
        __try {
            const WORD btns = state->Gamepad.wButtons;
            const SHORT lx = state->Gamepad.sThumbLX;
            const WORD kOverlayMask =
                XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN |
                XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT |
                XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y |
                XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER;
            const bool hasOverlayInput =
                ((btns & kOverlayMask) != 0u) || (lx < -12000) || (lx > 12000);
            const DWORD nowMs = AnyLink_NowMs();
            const DWORD prevSeen = static_cast<DWORD>(InterlockedCompareExchange(&g_overlaySeenMs, 0, 0));
            if (hasOverlayInput || (nowMs - prevSeen) >= 35u) {
                InterlockedExchange(&g_overlayButtons, static_cast<LONG>(btns));
                InterlockedExchange(&g_overlayThumbLX, static_cast<LONG>(lx));
                InterlockedExchange(&g_overlaySeenMs, static_cast<LONG>(nowMs ? nowMs : 1u));
            }
            state->Gamepad.wButtons = static_cast<WORD>(btns & ~kOverlayMask);
            if (lx < -8000 || lx > 8000) {
                state->Gamepad.sThumbLX = 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    LeaveGuard(g_reentGetState, reentSlot);
    return result;
}

// Ocupacion real de un puerto. Se consulta el estado nativo y se descarta el
// estado "fantasma" (SUCCESS con paquete 0 y todo a cero), que es un puerto sin
// mando. Si no hubiera getstate, se usa XamInputGetCapabilities original.
static bool PortHasNativeController(DWORD user) {
    if (user >= 4u) return false;
    XamInputGetState_t probeFn = g_origGetState ? g_origGetState : g_pfnGetState;
    if (probeFn) {
        __try {
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            if (probeFn(user, 0, &st) == ERROR_SUCCESS && !StateLooksInactive(st)) return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        return false;
    }
    if (g_origGetCapsStd) {
        __try {
            XINPUT_CAPABILITIES caps;
            memset(&caps, 0, sizeof(caps));
            if (g_origGetCapsStd(user, 0, &caps) == ERROR_SUCCESS) return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}

static void FindFreeUser(DWORD& outUser, int skipSlot) {
    outUser = 0xFFFFFFFFu;
    if (!g_origGetState && !g_pfnGetState) return;
    for (DWORD u = 0; u < 4u; ++u) {
        if (FindSlotByUser(u, skipSlot) >= 0) continue;
        if (!PortHasNativeController(u)) {
            outUser = u;
            return;
        }
    }
}

// Foto de puertos ocupados por mandos FISICOS antes de tocar XAM. Se usa para
// no rechazar el puerto que XAM acaba de asignar a nuestro propio pad virtual.
static void ProbeNativeOccupancy(bool occupied[4], int skipSlot) {
    for (int u = 0; u < 4; ++u) occupied[u] = false;
    if (!g_origGetState && !g_pfnGetState) return;
    for (DWORD u = 0; u < 4u; ++u) {
        if (FindSlotByUser(u, skipSlot) >= 0) continue;
        if (PortHasNativeController(u)) occupied[u] = true;
    }
}

static bool BindSlot(int v, u8 srcType, u8 srcSlot) {
    if (!g_pfnGetState || v < 0 || v >= kMaxXvSlots) return false;

    DWORD user = 0xFFFFFFFFu;
    FindFreeUser(user, v);
    if (user >= 4u) {
        if (InterlockedExchange(&g_bindFailLogged, 1) == 0) {
            LogInfo("[XV] No hay jugador libre (0-3) para el mando HID; esperando.");
        }
        return false;
    }

    XvSlot& vs = g_vslots[v];
    vs.uid = kVirtualUid + static_cast<DWORD>(v);
    vs.ctx = kCtxBase + static_cast<DWORD>(v);
    vs.lastPushedUser = 0xFFu;
    InterlockedExchange(&vs.srcType, static_cast<LONG>(srcType));
    InterlockedExchange(&vs.srcSlot, static_cast<LONG>(srcSlot));
    InterlockedExchange(&vs.devClass, Periph_GetClass(srcType, srcSlot));
    InterlockedExchange(&vs.packet, 0);
    InterlockedExchange(&vs.leftMotor, 0);
    InterlockedExchange(&vs.rightMotor, 0);
    InterlockedExchange(&vs.rumbleDirty, 1);
    InterlockedExchange(&vs.guidePending, 0);
    InterlockedExchange(&vs.prevGuide, 0);
    InterlockedExchange(&vs.bound, 0);
    InterlockedExchange(&vs.user, static_cast<LONG>(user));
    InterlockedExchange(&vs.active, 1);

    LONG finalUser = static_cast<LONG>(user);
    bool physOccupied[4];
    ProbeNativeOccupancy(physOccupied, v);

    if (g_bind && !BindFunctionStillValid()) {
        g_bind = NULL;
        if (InterlockedExchange(&g_bindInvalidLogged, 1) == 0) {
            LogError("[XV] Firma de XamUserBindDeviceCallback alterada (Stealth/parche); bind desactivado en caliente.");
        }
    }

    bool bindAccepted = false;
    if (g_bind) {
        BYTE assigned = 0xFF;
        const int st = Xv_CallXamBind(vs.uid, vs.ctx, 0u, 0u, &assigned);
        // Como hiddriver360: si XAM deja un indice de usuario valido en
        // `assigned`, el bind es util aunque el valor de retorno no sea 0
        // (algunas revisiones de XAM devuelven otro valor en exito). Si no
        // escribe ningun indice, queda en 0xFF y se usa la ruta XAM.
        if (assigned < 4u &&
            !physOccupied[assigned] && FindSlotByUser(assigned, v) < 0) {
            if (st != 0) {
                LogInfo("[XV] slot %d bind devolvio 0x%08X pero asigno P%u; se acepta igual.",
                        v, static_cast<unsigned>(st), static_cast<unsigned>(assigned) + 1u);
            }
            finalUser = static_cast<LONG>(assigned);
            InterlockedExchange(&vs.bound, 1);
            bindAccepted = true;
        } else {
            LogInfo("[XV] slot %d bind unusable (st=0x%08X assigned=0x%02X); using XAM hook on P%u.",
                    v, static_cast<unsigned>(st), static_cast<unsigned>(assigned),
                    static_cast<unsigned>(user) + 1u);
            if (assigned < 4u) {
                BYTE dummy = 0xFF;
                Xv_CallXamBind(vs.uid, vs.ctx, 0u, 1u, &dummy);
            }
        }
    }

    if (!bindAccepted) {
        finalUser = static_cast<LONG>(user);
        InterlockedExchange(&vs.bound, 0);
        if (!g_origGetState) {
            InterlockedExchange(&vs.active, 0);
            InterlockedExchange(&vs.user, -1);
            return false;
        }
    }

    InterlockedExchange(&vs.user, finalUser);
    InterlockedExchange(&g_bindFailLogged, 0);
    const char* srcName = (srcType == XV_SRC_BT)      ? "BT"
                        : (srcType == XV_SRC_BLE)     ? "BLE"
                        : (srcType == XV_SRC_KBM)     ? "KBM"
                        : (srcType == XV_SRC_AMPJACK) ? "AJ" : "USB";
    LogInfo("[XV] Slot %d (%s #%u) active as P%d (mode %s ctx=0x%08X uid=0x%08X).",
            v,
            srcName,
            static_cast<unsigned>(srcSlot),
            static_cast<int>(finalUser) + 1,
            (InterlockedCompareExchange(&vs.bound, 0, 0) != 0) ? "bind+kernel" : "hook XamInputGetState",
            static_cast<unsigned>(vs.ctx),
            static_cast<unsigned>(vs.uid));
    return true;
}

// Prueba de estabilidad antes de tocar el kernel: el trampolin universal debe
// responder sin excepcion. Si falla, NO se instala el bind de XInputdReadState.
static bool ValidateUniversalHook() {
    if (!g_pfnGetState || !g_origGetState) return false;
    InterlockedExchange(&g_hookFault, 0);
    XINPUT_STATE probe;
    memset(&probe, 0, sizeof(probe));
    const DWORD r = g_pfnGetState(0, 0, &probe);
    if (InterlockedCompareExchange(&g_hookFault, 0, 0) != 0) return false;
    return (r == ERROR_SUCCESS || r == ERROR_DEVICE_NOT_CONNECTED);
}

static void UnbindSlot(int v) {
    if (v < 0 || v >= kMaxXvSlots) return;
    XvSlot& vs = g_vslots[v];
    if (InterlockedCompareExchange(&vs.active, 0, 0) == 0) return;

    const u8 srcType = static_cast<u8>(InterlockedCompareExchange(&vs.srcType, 0, 0));
    const u32 srcSlot = static_cast<u32>(InterlockedCompareExchange(&vs.srcSlot, 0, 0));
    if (srcType == XV_SRC_USB)     HidUsb_SetSlotRumble(srcSlot, 0u, 0u, 0u);
    else if (srcType == XV_SRC_BT) BtHid_SetSlotRumble(srcSlot, 0u, 0u, 0u);
    else if (srcType == XV_SRC_BLE)     BleHogp_SetRumble(0u, 0u);
    else if (srcType == XV_SRC_AMPJACK) AmpJack_OnPadUnbinding(static_cast<int>(srcSlot));

    InterlockedExchange(&vs.active, 0);
    const LONG u = InterlockedExchange(&vs.user, -1);
    InterlockedExchange(&vs.srcType, XV_SRC_NONE);
    InterlockedExchange(&vs.srcSlot, 0);
    InterlockedExchange(&vs.leftMotor, 0);
    InterlockedExchange(&vs.rightMotor, 0);
    InterlockedExchange(&vs.rumbleDirty, 0);
    InterlockedExchange(&vs.prevGuide, 0);
    const LONG wasBound = InterlockedExchange(&vs.bound, 0);
    if (g_bind && wasBound != 0 && u >= 0 && BindFunctionStillValid()) {
        BYTE dummy = 0xFF; // XAM escribe aqui: NUNCA pasar NULL
        Xv_CallXamBind(vs.uid, vs.ctx, 0u, 1u, &dummy);
    }
    const DWORD nowMs = AnyLink_NowMs();
    vs.unbindAtMs = (nowMs != 0u) ? nowMs : 1u;
    LogInfo("[XV] Slot %d desvinculado (P%d).", v, static_cast<int>(u) + 1);
}

static void UnbindAllVirtualPads() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        UnbindSlot(i);
    }
}

} // namespace

// El puntero al original solo se borra si el gancho se quito: con otro plugin encima, su
// cadena sigue entrando en nuestro detour y tiene que llegar a la funcion del sistema.
static void RemoveInputHooks() {
    if (RestoreChainedTrampoline(g_hookRead)) g_origRead = NULL;
    if (RestoreChainedTrampoline(g_hookSetState)) g_origSetState = NULL;
    if (RestoreChainedTrampoline(g_hookGetCaps)) g_origGetCaps = NULL;
    if (RestoreChainedTrampoline(g_hookGetCapsStd)) g_origGetCapsStd = NULL;
    if (RestoreChainedTrampoline(g_hookGetState)) g_origGetState = NULL;
}

bool Xv_Initialize() {
    // States: 0 = uninit, 1 = initializing, 2 = ready, -1 = failed.
    if (InterlockedCompareExchange(&g_available, 1, 0) != 0) {
        return InterlockedCompareExchange(&g_available, 0, 0) == 2;
    }

    __try {
        // Si la inyeccion esta desactivada, NO se instala ningun hook de entrada.
        // Esto mantiene la consola 100% estable cuando no se usan mandos HID.
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) {
            LogInfo("[XV] Inyeccion desactivada por configuracion; no se instalan hooks de entrada.");
            InterlockedExchange(&g_available, -1);
            return false;
        }

        const WORD build = (IsMemoryAddressValid(XboxKrnlVersion) ? XboxKrnlVersion->Build : 0);
        const bool knownKernel = IsSupportedKernelBuild(build);
        if (!knownKernel) {
            // Fail-closed: no se parchea XAM/kernel en builds no verificados.
            LogError("[XV] Kernel %u no verificado; inyeccion XInput omitida por seguridad.",
                     static_cast<unsigned>(build));
            InterlockedExchange(&g_available, -1);
            return false;
        }

        g_pfnGetState  = reinterpret_cast<XamInputGetState_t>(ResolveModuleExport("xam.xex", 401));
        g_pfnSendXenon = reinterpret_cast<XamInputSendXenonButtonPress_t>(ResolveModuleExport("xam.xex", 1286u));
        void* getStateTarget = reinterpret_cast<void*>(g_pfnGetState);
        void* setTarget  = ResolveModuleExport("xam.xex", 402u);
        void* capsTarget = ResolveModuleExport("xam.xex", 685u);
        void* capsStdTarget = ResolveModuleExport("xam.xex", 400u);

        LogInfo("[XV] Boton Guide (xam@1286): %s.", g_pfnSendXenon ? "OK" : "no disponible");

        if (!g_pfnGetState || !setTarget || !capsTarget) {
            LogInfo("[XV] No se resolvieron los ordinales de entrada; inyeccion deshabilitada.");
            InterlockedExchange(&g_available, -1);
            return false;
        }

        ResetReentGuard(g_reentRead);
        ResetReentGuard(g_reentSetState);
        ResetReentGuard(g_reentGetCaps);
        ResetReentGuard(g_reentGetCapsStd);
        ResetReentGuard(g_reentGetState);
        InitXvSlots();
        memset(&g_hookRead, 0, sizeof(g_hookRead));
        memset(&g_hookSetState, 0, sizeof(g_hookSetState));
        memset(&g_hookGetCaps, 0, sizeof(g_hookGetCaps));
        memset(&g_hookGetCapsStd, 0, sizeof(g_hookGetCapsStd));
        memset(&g_hookGetState, 0, sizeof(g_hookGetState));
        g_origRead = NULL;
        g_origSetState = NULL;
        g_origGetCaps = NULL;
        g_origGetCapsStd = NULL;
        g_origGetState = NULL;
        g_bind = NULL;
        InterlockedExchange(&g_bindInvalidLogged, 0);

        const bool safeHooks = (InterlockedCompareExchange(&g_safeHooks, 0, 0) != 0);
        const bool kernelHooks = (InterlockedCompareExchange(&g_kernelHooks, 0, 0) != 0);
        bool bound = false;

        // Path 1: kernel XInputdReadState@486 + XamUserBindDeviceCallback
        if (!kernelHooks) {
            LogInfo("[XV] Kernel XInputdReadState disabled; using XAM hooks.");
        }
        if (kernelHooks) {
            const DWORD bindAddr = FindBindCallback();
            if (bindAddr != 0u) {
                void* readTarget = ResolveModuleExport("xboxkrnl.exe", 486u);
                if (readTarget && safeHooks && HasForeignHookAt(readTarget)) {
                    LogInfo("[XV] Hook ajeno en XInputdReadState@486; intentando encadenar trampoline seguro.");
                }
                if (readTarget) {
                    // Publish trampoline pointer BEFORE patching target so any concurrent
                    // caller entering Hook_XInputdReadState immediately sees g_origRead != NULL.
                    g_origRead = reinterpret_cast<XInputdReadState_t>(Stub_XInputdReadState);
                    __lwsync();
                    if (InstallChainedTrampoline(readTarget, reinterpret_cast<void*>(Hook_XInputdReadState),
                                                 reinterpret_cast<void*>(Stub_XInputdReadState), 32, g_hookRead)) {
                        g_bind = reinterpret_cast<XamUserBindDeviceCallback_t>(bindAddr);
                        bool kernelOk = false;
                        __try {
                            XINPUT_STATE probe;
                            memset(&probe, 0, sizeof(probe));
                            const DWORD r = g_pfnGetState(0, 0, &probe);
                            kernelOk = (r == ERROR_SUCCESS || r == ERROR_DEVICE_NOT_CONNECTED);
                        } __except (EXCEPTION_EXECUTE_HANDLER) {
                            kernelOk = false;
                        }
                        if (!kernelOk) {
                            LogError("[XV] Post-bind validation failed; restoring kernel hook.");
                            if (g_hookRead.active) RestoreChainedTrampoline(g_hookRead);
                            g_origRead = NULL;
                            g_bind = NULL;
                        } else {
                            bound = true;
                        }
                    } else {
                        g_origRead = NULL;
                        __lwsync();
                    }
                }
            } else {
                LogInfo("[XV] Bind signature unavailable on this kernel; using XAM hooks.");
            }
        }

        // Path 2 (ALWAYS installed alongside Path 1 when safe): XamInputGetState@401.
        // Ensures real P1 works independently even with zero official controllers AND
        // fixes XUSER_INDEX_ANY (0xFF) across Aurora, dashboard, and games.
        bool xamGetStateOk = false;
        if (getStateTarget && safeHooks && HasForeignHookAt(getStateTarget)) {
            LogInfo("[XV] Hook ajeno en XamInputGetState@401; intentando encadenar trampoline seguro.");
        }
        if (getStateTarget) {
            g_origGetState = reinterpret_cast<XamInputGetState_t>(Stub_XamInputGetState);
            __lwsync();
            if (InstallChainedTrampoline(getStateTarget, reinterpret_cast<void*>(Hook_XamInputGetState),
                                         reinterpret_cast<void*>(Stub_XamInputGetState), 32, g_hookGetState)) {
                if (ValidateUniversalHook()) {
                    xamGetStateOk = true;
                } else {
                    LogError("[XV] XamInputGetState@401 hook validation failed; restored.");
                    if (g_hookGetState.active) RestoreChainedTrampoline(g_hookGetState);
                    g_origGetState = NULL;
                }
            } else {
                g_origGetState = NULL;
                __lwsync();
            }
        }

        if (!bound && !xamGetStateOk) {
            LogError("[XV] Neither kernel bind nor XamInputGetState@401 could be installed; disabled.");
            InterlockedExchange(&g_available, -1);
            return false;
        }

        // Rumble & Capabilities hooks (shared by both Path 1 and Path 2).
        if (setTarget && safeHooks && HasForeignHookAt(setTarget)) {
            LogInfo("[XV] Hook ajeno en XamInputSetState@402; intentando encadenar trampoline seguro.");
        }
        if (setTarget) {
            g_origSetState = reinterpret_cast<XamInputSetState_t>(Stub_XamInputSetState);
            __lwsync();
            if (!InstallChainedTrampoline(setTarget, reinterpret_cast<void*>(Hook_XamInputSetState),
                                          reinterpret_cast<void*>(Stub_XamInputSetState), 32, g_hookSetState)) {
                g_origSetState = NULL;
                __lwsync();
            }
        }
        if (capsTarget && safeHooks && HasForeignHookAt(capsTarget)) {
            LogInfo("[XV] Hook ajeno en XamInputGetCapabilitiesEx@685; intentando encadenar trampoline seguro.");
        }
        if (capsTarget) {
            g_origGetCaps = reinterpret_cast<XamInputGetCapsEx_t>(Stub_XamInputGetCapsEx);
            __lwsync();
            if (!InstallChainedTrampoline(capsTarget, reinterpret_cast<void*>(Hook_XamInputGetCapabilitiesEx),
                                          reinterpret_cast<void*>(Stub_XamInputGetCapsEx), 32, g_hookGetCaps)) {
                g_origGetCaps = NULL;
                __lwsync();
            }
        }
        if (capsStdTarget && safeHooks && HasForeignHookAt(capsStdTarget)) {
            LogInfo("[XV] Hook ajeno en XamInputGetCapabilities@400; intentando encadenar trampoline seguro.");
        }
        if (capsStdTarget) {
            g_origGetCapsStd = reinterpret_cast<XamInputGetCaps_t>(Stub_XamInputGetCaps);
            __lwsync();
            if (!InstallChainedTrampoline(capsStdTarget, reinterpret_cast<void*>(Hook_XamInputGetCapabilities),
                                          reinterpret_cast<void*>(Stub_XamInputGetCaps), 32, g_hookGetCapsStd)) {
                g_origGetCapsStd = NULL;
                __lwsync();
            }
        }

        InterlockedExchange(&g_available, 2);
        LogInfo("[XV] Virtual gamepad ready (bind=%d xam401=%d set402=%d caps400=%d caps685=%d). Kernel %u.",
                bound ? 1 : 0, xamGetStateOk ? 1 : 0,
                g_origSetState ? 1 : 0, g_origGetCapsStd ? 1 : 0, g_origGetCaps ? 1 : 0,
                static_cast<unsigned>(build));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogInfo("[XV] Excepcion al inicializar: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        RemoveInputHooks();
        g_bind = NULL;
        InterlockedExchange(&g_available, -1);
        return false;
    }
}

void Xv_Shutdown() {
    __try {
        UnbindAllVirtualPads();
        RemoveInputHooks();
        g_bind = NULL;
        g_pfnSendXenon = NULL;
        InterlockedExchange(&g_available, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void Xv_Tick() {
    if (InterlockedCompareExchange(&g_available, 0, 0) != 2) return;
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) != 0) {
        UnbindAllVirtualPads();
        return;
    }

    // Diagnostico pasivo (fuera de los hooks): si el hook de kernel sirvio el
    // pad virtual en modo Xbox clasico, avisar una vez desde el hilo principal.
    if (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_ogServedReads, 0, 0) > 0 &&
        InterlockedCompareExchange(&g_ogServedLogged, 1, 0) == 0) {
        LogInfo("[XV] OG XInputdReadState virtual OK (lecturas=%ld).",
                InterlockedCompareExchange(&g_ogServedReads, 0, 0));
    }
    if (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_ogSetStateStored, 0, 0) > 0 &&
        InterlockedCompareExchange(&g_ogSetStateLogged, 1, 0) == 0) {
        LogInfo("[XV] OG XamInputSetState capturado (llamadas=%ld, ultimo L=%ld R=%ld).",
                InterlockedCompareExchange(&g_ogSetStateStored, 0, 0),
                InterlockedCompareExchange(&g_ogLastLeft, 0, 0),
                InterlockedCompareExchange(&g_ogLastRight, 0, 0));
    }

    if (Config_GetDiagVerbose()) {
        bool combo = false;
        for (int v = 0; v < kMaxXvSlots; ++v) {
            HidPadState st;
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) != 0 &&
                GetSourcePadState(v, st) && InputProbe_ComboHeld(st.buttons)) {
                combo = true;
            }
        }
        long calls[INPUT_PROBE_COUNTERS];
        for (int i = 0; i < INPUT_PROBE_COUNTERS; ++i) {
            calls[i] = InterlockedCompareExchange(&g_probeCalls[i], 0, 0);
        }
        InputProbeReport rep;
        if (InputProbe_Step(g_inputProbe, AnyLink_NowMs(), combo, calls, rep)) {
            LogInfo("[XV-PROBE] cruceta abajo+R3, llamadas antes/10s despues: xam401=%ld/%ld xam401null=%ld/%ld kernel486=%ld/%ld caps=%ld/%ld.",
                    rep.before[INPUT_PROBE_XAM401], rep.after[INPUT_PROBE_XAM401],
                    rep.before[INPUT_PROBE_XAM401_NULL], rep.after[INPUT_PROBE_XAM401_NULL],
                    rep.before[INPUT_PROBE_KERNEL486], rep.after[INPUT_PROBE_KERNEL486],
                    rep.before[INPUT_PROBE_CAPS], rep.after[INPUT_PROBE_CAPS]);
        }
    }

    // Calcular estado del mapeador teclado/raton en el hilo pasivo.
    Kbm_Tick(16.0f);

    // 1) Desvincular slots virtuales cuyo origen USB o BT se desconecto.
    for (int v = 0; v < kMaxXvSlots; ++v) {
        XvSlot& vs = g_vslots[v];
        if (InterlockedCompareExchange(&vs.active, 0, 0) == 0) continue;
        const LONG st = InterlockedCompareExchange(&vs.srcType, 0, 0);
        const u32  sl = static_cast<u32>(InterlockedCompareExchange(&vs.srcSlot, 0, 0));
        bool alive = false;
        if (st == static_cast<LONG>(XV_SRC_USB))     alive = HidUsb_IsSlotGamepadReady(sl);
        else if (st == static_cast<LONG>(XV_SRC_BT)) alive = BtHid_IsSlotReadyWithData(sl);
        else if (st == static_cast<LONG>(XV_SRC_BLE)) alive = BleHogp_IsPadReady();
        else if (st == static_cast<LONG>(XV_SRC_KBM))     alive = Kbm_IsReady();
        else if (st == static_cast<LONG>(XV_SRC_AMPJACK)) alive = AmpJack_IsSlotReady(static_cast<int>(sl));
        if (!alive) {
            UnbindSlot(v);
        }
    }

    // 2a) Vincular nuevos mandos AmpJack (GIP cable + adaptador MT76) en slots libres.
    // Respetar el enfriamiento tras UnbindSlot para no reutilizar el mismo
    // (uid, ctx) antes de que XAM complete la desconexion del mando saliente.
    const DWORD bindNow = AnyLink_NowMs();
    for (int ai = 0; ai < 4; ++ai) {
        if (!AmpJack_IsSlotReady(ai)) continue;
        if (FindSlotBySource(XV_SRC_AMPJACK, static_cast<u8>(ai)) >= 0) continue;
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0 &&
                XvSlotRebindPolicy::CanReuseSlot(g_vslots[v].unbindAtMs, bindNow)) {
                BindSlot(v, XV_SRC_AMPJACK, static_cast<u8>(ai));
                break;
            }
        }
    }

    // 2) Vincular nuevos mandos USB listos en slots libres.
    for (u32 ui = 0u; ui < static_cast<u32>(HID_USB_SOURCES); ++ui) {
        if (!HidUsb_IsSlotGamepadReady(ui)) continue;
        if (FindSlotBySource(XV_SRC_USB, static_cast<u8>(ui)) >= 0) continue;
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0 &&
                XvSlotRebindPolicy::CanReuseSlot(g_vslots[v].unbindAtMs, bindNow)) {
                BindSlot(v, XV_SRC_USB, static_cast<u8>(ui));
                break;
            }
        }
    }

    // 3) Vincular nuevos mandos BT HID listos con datos reales en slots libres.
    for (u32 bi = 0u; bi < static_cast<u32>(BT_HID_MAX_SLOTS); ++bi) {
        if (!BtHid_IsSlotReadyWithData(bi)) continue;
        if (FindSlotBySource(XV_SRC_BT, static_cast<u8>(bi)) >= 0) continue;
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0 &&
                XvSlotRebindPolicy::CanReuseSlot(g_vslots[v].unbindAtMs, bindNow)) {
                BindSlot(v, XV_SRC_BT, static_cast<u8>(bi));
                break;
            }
        }
    }

    // 3b) Mando BLE HOGP (Xbox Series X|S) con reportes reales.
    if (BleHogp_IsPadReady() && FindSlotBySource(XV_SRC_BLE, 0u) < 0) {
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0 &&
                XvSlotRebindPolicy::CanReuseSlot(g_vslots[v].unbindAtMs, bindNow)) {
                BindSlot(v, XV_SRC_BLE, 0u);
                break;
            }
        }
    }

    // 3c) Teclado/raton mapeados: una sola fuente virtual si esta activa.
    if (Kbm_IsEnabled() && Kbm_IsReady() && FindSlotBySource(XV_SRC_KBM, 0u) < 0) {
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0 &&
                XvSlotRebindPolicy::CanReuseSlot(g_vslots[v].unbindAtMs, bindNow)) {
                BindSlot(v, XV_SRC_KBM, 0u);
                break;
            }
        }
    }

    // 4) Sincronizar vibracion/LEDs y boton Guide por jugador en hilo pasivo.
    const DWORD now = AnyLink_NowMs();
    for (int v = 0; v < kMaxXvSlots; ++v) {
        XvSlot& vs = g_vslots[v];
        if (InterlockedCompareExchange(&vs.active, 0, 0) == 0) continue;
        const LONG u = InterlockedCompareExchange(&vs.user, 0, 0);
        if (u < 0 || u >= 4) continue;
        const u8 playerIdx = static_cast<u8>(u);
        const LONG st = InterlockedCompareExchange(&vs.srcType, 0, 0);
        const u32  sl = static_cast<u32>(InterlockedCompareExchange(&vs.srcSlot, 0, 0));
        // La clase puede cambiar en caliente (perfil del Manager o del juego).
        InterlockedExchange(&vs.devClass, Periph_GetClass(static_cast<u8>(st), sl));

        if (InterlockedExchange(&vs.rumbleDirty, 0) != 0 || vs.lastPushedUser != playerIdx) {
            vs.lastPushedUser = playerIdx;
            u16 left  = static_cast<u16>(InterlockedCompareExchange(&vs.leftMotor, 0, 0) & 0xFFFF);
            u16 right = static_cast<u16>(InterlockedCompareExchange(&vs.rightMotor, 0, 0) & 0xFFFF);
            // XeFu (Xbox clasica) entrega la fuerza de los motores en escala de
            // 8 bits (0..255, p. ej. 54). Los backends (BT/USB/BLE/GIP) esperan
            // el rango XInput de 16 bits (0..65535), asi que 54 >> 8 daba 0 y
            // no vibraba ningun mando. Normalizar solo en modo OG y solo si el
            // valor cabe en 8 bits (si ya viene en 16 bits se deja tal cual).
            const u16 rawLeft  = left;
            const u16 rawRight = right;
            if (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0) {
                if (left  > 0u && left  <= 255u) left  = static_cast<u16>(left  * 257u);
                if (right > 0u && right <= 255u) right = static_cast<u16>(right * 257u);
                // XeFu entrega fuerzas bajas en juegos OG (p. ej. 0x47AD ~ 28%);
                // en DS3/BT se sienten muy debiles. Refuerzo x3 con tope al
                // maximo (~28% -> ~84%, cerca del 80% normal de un mando 360),
                // solo en modo OG para no alterar juegos de Xbox 360.
                if (left  > 0u) left  = (left  > 21845u) ? 65535u : static_cast<u16>(left  * 3u);
                if (right > 0u) right = (right > 21845u) ? 65535u : static_cast<u16>(right * 3u);
            }
            // Escala de vibracion configurable desde el Manager (0..100 %).
            const u16 vibScale = static_cast<u16>(Config_GetVibrationScale());
            const u16 sLeft  = static_cast<u16>((static_cast<u32>(left)  * vibScale) / 100u);
            const u16 sRight = static_cast<u16>((static_cast<u32>(right) * vibScale) / 100u);
            if (st == static_cast<LONG>(XV_SRC_USB))     HidUsb_SetSlotRumble(sl, sLeft, sRight, playerIdx);
            else if (st == static_cast<LONG>(XV_SRC_BT)) BtHid_SetSlotRumble(sl, sLeft, sRight, playerIdx);
            else if (st == static_cast<LONG>(XV_SRC_BLE))     BleHogp_SetRumble(sLeft, sRight);
            else if (st == static_cast<LONG>(XV_SRC_AMPJACK)) AmpJack_SetSlotRumble(static_cast<int>(sl), static_cast<u8>(sLeft >> 8), static_cast<u8>(sRight >> 8));
            if (InterlockedCompareExchange(&g_ogTitleMode, 0, 0) != 0 &&
                (sLeft != 0u || sRight != 0u) &&
                InterlockedCompareExchange(&g_ogRumblePushLogged, 1, 0) == 0) {
                LogInfo("[XV] OG rumble enviado (src=%ld L=%u R=%u raw L=%u R=%u).",
                        static_cast<long>(st), static_cast<unsigned>(sLeft),
                        static_cast<unsigned>(sRight), static_cast<unsigned>(rawLeft),
                        static_cast<unsigned>(rawRight));
            }
        }

        bool srcGuide = false;
        if (st == static_cast<LONG>(XV_SRC_USB))     srcGuide = HidUsb_ConsumeSlotGuidePressed(sl);
        else if (st == static_cast<LONG>(XV_SRC_BT)) srcGuide = BtHid_ConsumeSlotGuidePressed(sl);
        else if (st == static_cast<LONG>(XV_SRC_BLE)) srcGuide = BleHogp_ConsumeGuidePressed();
        else if (st == static_cast<LONG>(XV_SRC_AMPJACK)) srcGuide = AmpJack_ConsumeSlotGuide(static_cast<int>(sl));
        else if (st == static_cast<LONG>(XV_SRC_KBM)) {
            HidPadState kbPad;
            memset(&kbPad, 0, sizeof(kbPad));
            const bool gNow = (GetSourcePadState(v, kbPad) &&
                               (kbPad.buttons & HID_PAD_GUIDE_BIT) != 0u);
            const LONG gPrev = InterlockedExchange(&vs.prevGuide, gNow ? 1 : 0);
            srcGuide = gNow && (gPrev == 0);
        }
        const bool hookGuide = (InterlockedExchange(&vs.guidePending, 0) != 0);
        if ((srcGuide || hookGuide) && g_pfnSendXenon != NULL &&
            InterlockedCompareExchange(&g_suppressGuide, 0, 0) == 0) {
            // 1.5 s: evita "tormentas" de Guia durante el inicio de sesion Live
            // (Stealth Servers y el dashboard tambien reaccionan al boton Guia).
            if (now - vs.lastGuideMs >= 1500u) {
                vs.lastGuideMs = now;
                __try {
                    g_pfnSendXenon(static_cast<DWORD>(playerIdx));
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                }
            }
        }
    }
}

bool Xv_IsActive() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0) return true;
    }
    return false;
}

bool Xv_IsAvailable() {
    return InterlockedCompareExchange(&g_available, 0, 0) == 2;
}

bool Xv_IsEnabled() {
    return InterlockedCompareExchange(&g_enabled, 0, 0) != 0;
}

void Xv_SetGuideSuppress(bool enabled) {
    InterlockedExchange(&g_suppressGuide, enabled ? 1 : 0);
}

void Xv_SetEnabled(bool enabled) {
    InterlockedExchange(&g_enabled, enabled ? 1 : 0);
    if (!enabled) {
        UnbindAllVirtualPads();
        return;
    }
    const LONG st = InterlockedCompareExchange(&g_available, 0, 0);
    if (st == 0 || (st == -1 && InterlockedCompareExchange(&g_available, 0, -1) == -1)) {
        Xv_Initialize();
    }
}

void Xv_SetSafeHooks(bool enabled) {
    InterlockedExchange(&g_safeHooks, enabled ? 1 : 0);
}

void Xv_SetKernelHooks(bool enabled) {
    InterlockedExchange(&g_kernelHooks, enabled ? 1 : 0);
}

void Xv_SetXbox1ModeEnabled(bool enabled) {
    const LONG previous = InterlockedExchange(&g_ogTitleMode, enabled ? 1 : 0);
    if (previous != (enabled ? 1 : 0)) {
        InterlockedExchange(&g_ogServedReads, 0);
        InterlockedExchange(&g_ogServedLogged, 0);
        InterlockedExchange(&g_ogSetStateStored, 0);
        InterlockedExchange(&g_ogSetStateLogged, 0);
        InterlockedExchange(&g_ogRumblePushLogged, 0);
        InterlockedExchange(&g_ogLastLeft, 0);
        InterlockedExchange(&g_ogLastRight, 0);
        LogInfo("[XV] Modo Xbox clasico %s (pads activos=%u).",
                enabled ? "activado" : "desactivado",
                static_cast<unsigned>(Xv_GetActiveCount()));
    }
}

void Xv_SetTitleEmulationAllowed(bool allowed) {
    const LONG wasBlocked = InterlockedExchange(&g_titleBlocked, allowed ? 0 : 1);
    if (!allowed && wasBlocked == 0) {
        // Titulo en la lista de excepciones: soltar ya los pads virtuales.
        UnbindAllVirtualPads();
    }
}

void Xv_OnTitleChanged() {
    if (InterlockedCompareExchange(&g_available, 0, 0) == 2) {
        // XAM puede soltar los binds de dispositivo al cambiar de titulo:
        // soltamos los slots virtuales para que Xv_Tick los re-registre.
        UnbindAllVirtualPads();
    }
}

u8 Xv_GetUserIndex() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0) {
            const LONG u = InterlockedCompareExchange(&g_vslots[i].user, 0, 0);
            if (u >= 0 && u < 4) return static_cast<u8>(u);
        }
    }
    return 0xFF;
}

u8 Xv_GetPlayerForSource(u8 sourceType, u8 sourceSlot) {
    const int v = FindSlotBySource(sourceType, sourceSlot);
    if (v < 0) return 0xFF;
    const LONG u = InterlockedCompareExchange(&g_vslots[v].user, 0, 0);
    return (u >= 0 && u < 4) ? static_cast<u8>(u) : 0xFF;
}

bool Xv_GetSlotUidAndCtx(u8 sourceType, u8 sourceSlot, u32* outUid, u32* outCtx) {
    const int v = FindSlotBySource(sourceType, sourceSlot);
    if (v < 0) return false;
    if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0) return false;
    if (InterlockedCompareExchange(&g_vslots[v].bound, 0, 0) == 0) return false;
    if (outUid) *outUid = static_cast<u32>(g_vslots[v].uid);
    if (outCtx) *outCtx = static_cast<u32>(g_vslots[v].ctx);
    return true;
}

int Xv_CallXamBind(u32 uid, u32 ctx, u8 category, u8 disconnect, u8* outUser) {
    if (outUser) *outUser = 0xFFu;
    EnsureXamBindLock();
    int st = -1;
    EnterCriticalSection(&g_xamBindLock);
    __try {
        XamUserBindDeviceCallback_t fn = g_bind;
        if (!fn) {
            const DWORD addr = FindBindCallback();
            if (addr != 0u) fn = reinterpret_cast<XamUserBindDeviceCallback_t>(addr);
        }
        if (fn && ValidateBindSignature(reinterpret_cast<DWORD>(fn))) {
            BYTE dummy = 0xFFu;
            BYTE* userPtr = outUser ? reinterpret_cast<BYTE*>(outUser) : &dummy;
            st = fn(static_cast<DWORD>(uid), static_cast<DWORD>(ctx),
                    static_cast<BYTE>(category), disconnect ? TRUE : FALSE, userPtr);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = static_cast<int>(GetExceptionCode());
        if (outUser) *outUser = 0xFFu;
    }
    LeaveCriticalSection(&g_xamBindLock);
    return st;
}

u8 Xv_GetActiveMask() {
    u8 mask = 0u;
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0) {
            const LONG u = InterlockedCompareExchange(&g_vslots[i].user, 0, 0);
            if (u >= 0 && u < 4) mask |= static_cast<u8>(1u << u);
        }
    }
    return mask;
}

u32 Xv_GetActiveCount() {
    u32 n = 0u;
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0) ++n;
    }
    return n;
}

u16 Xv_GetLeftMotor() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0) {
            return static_cast<u16>(InterlockedCompareExchange(&g_vslots[i].leftMotor, 0, 0) & 0xFFFF);
        }
    }
    return 0u;
}

u16 Xv_GetRightMotor() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) != 0) {
            return static_cast<u16>(InterlockedCompareExchange(&g_vslots[i].rightMotor, 0, 0) & 0xFFFF);
        }
    }
    return 0u;
}

void Xv_TestVibration(u16 left, u16 right, u32 /*ms*/) {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) == 0) continue;
        InterlockedExchange(&g_vslots[i].leftMotor, static_cast<LONG>(left));
        InterlockedExchange(&g_vslots[i].rightMotor, static_cast<LONG>(right));
        InterlockedExchange(&g_vslots[i].rumbleDirty, 1);
    }
}

void Xv_SetOverlayInputCapture(bool active) {
    InterlockedExchange(&g_overlayCapture, active ? 1 : 0);
    if (!active) {
        InterlockedExchange(&g_overlayButtons, 0);
        InterlockedExchange(&g_overlayThumbLX, 0);
        InterlockedExchange(&g_overlaySeenMs, 0);
    }
}

bool Xv_PollOverlayInput(u16& outButtons, short& outThumbLX) {
    outButtons = 0u;
    outThumbLX = 0;
    bool gotAny = false;

    const DWORD nowMs = AnyLink_NowMs();
    const DWORD seenMs = static_cast<DWORD>(InterlockedCompareExchange(&g_overlaySeenMs, 0, 0));
    if (seenMs != 0u && (nowMs - seenMs) <= 80u) {
        outButtons = static_cast<u16>(InterlockedCompareExchange(&g_overlayButtons, 0, 0) & 0xFFFF);
        outThumbLX = static_cast<short>(InterlockedCompareExchange(&g_overlayThumbLX, 0, 0));
        gotAny = true;
    }

    // Sondeo directo de mandos fisicos originales (0..3) si el titulo/dash no
    // llamo a XamInputGetState recientemente (o para sumar ambos origenes).
    XamInputGetState_t probeFn = g_origGetState ? g_origGetState : g_pfnGetState;
    if (probeFn) {
        for (DWORD u = 0u; u < 4u; ++u) {
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            DWORD rc = ERROR_DEVICE_NOT_CONNECTED;
            __try {
                rc = probeFn(u, 0u, &st);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                rc = ERROR_DEVICE_NOT_CONNECTED;
            }
            if (rc == ERROR_SUCCESS && !StateLooksInactive(st)) {
                outButtons |= static_cast<u16>(st.Gamepad.wButtons);
                if (st.Gamepad.sThumbLX < -12000 || st.Gamepad.sThumbLX > 12000) {
                    outThumbLX = static_cast<short>(st.Gamepad.sThumbLX);
                }
                gotAny = true;
            }
        }
    }

    // Sumar todos los mandos virtuales activos (USB/BT/BLE/AmpJack) directamente.
    for (int i = 0; i < kMaxXvSlots; ++i) {
        if (InterlockedCompareExchange(&g_vslots[i].active, 0, 0) == 0) continue;
        HidPadState pad;
        if (GetSourcePadState(i, pad)) {
            outButtons |= static_cast<u16>(pad.buttons & 0xFFFFu);
            const short lx = ApplyDeadzone(pad.leftX, kStickDeadzone);
            if (lx < -12000 || lx > 12000) {
                outThumbLX = lx;
            }
            gotAny = true;
        }
    }
    return gotAny;
}

int Xv_HookUses(HookUse* out, int cap) {
    if (cap < 5 || !Xv_IsEnabled() || InterlockedCompareExchange(&g_available, 0, 0) == 0) return 0;
    static const u32 kOrdinals[5] = { 486u, 401u, 402u, 685u, 400u };
    const TrampolineHookRecord* const records[5] = { &g_hookRead, &g_hookGetState, &g_hookSetState, &g_hookGetCaps,
                                                     &g_hookGetCapsStd };
    for (int i = 0; i < 5; ++i) {
        out[i].module = i == 0 ? "xboxkrnl.exe" : "xam.xex";
        out[i].target = ResolveModuleExport(out[i].module, kOrdinals[i]);
        out[i].record = records[i];
    }
    return 5;
}

#else // !_XBOX

int Xv_HookUses(HookUse*, int) { return 0; }
bool Xv_Initialize() { return false; }
void Xv_Shutdown() {}
void Xv_Tick() {}
bool Xv_IsActive() { return false; }
bool Xv_IsAvailable() { return false; }
bool Xv_IsEnabled() { return false; }
void Xv_SetEnabled(bool) {}
void Xv_SetXbox1ModeEnabled(bool) {}
void Xv_OnTitleChanged() {}
u8 Xv_GetUserIndex() { return 0xFF; }
u8 Xv_GetPlayerForSource(u8, u8) { return 0xFF; }
bool Xv_GetSlotUidAndCtx(u8, u8, u32*, u32*) { return false; }
int Xv_CallXamBind(u32, u32, u8, u8, u8* outUser) { if (outUser) *outUser = 0xFFu; return -1; }
u8 Xv_GetActiveMask() { return 0; }
u32 Xv_GetActiveCount() { return 0; }
u16 Xv_GetLeftMotor() { return 0; }
u16 Xv_GetRightMotor() { return 0; }
void Xv_TestVibration(u16, u16, u32) {}
void Xv_SetOverlayInputCapture(bool) {}
bool Xv_PollOverlayInput(u16& outButtons, short& outThumbLX) { outButtons = 0u; outThumbLX = 0; return false; }

#endif
