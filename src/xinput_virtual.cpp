#include "xinput_virtual.h"
#include "bt_hid.h"
#include "ble_hogp.h"
#include "usb_hid.h"
#include "kbm_map.h"
#include "logger.h"
#include "xbox_hooks.h"

#include <string.h>

#ifdef _XBOX
#include <xtl.h>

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
// Valores verificados por BT360: contexto virtual fuera del rango real y UID
// propio. Con 0x10000008 el kernel/XAM tratan el pad como un dispositivo mas.
static const DWORD kCtxBase     = 0x10000008u;
static const DWORD kVirtualUid  = 0xB7360100u;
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
        case 17559: case 17489: case 17349: case 17150: case 16747:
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
    DWORD ctx;
    DWORD uid;
    DWORD lastGuideMs;
    u8    lastPushedUser;
};

static XvSlot g_vslots[kMaxXvSlots];
static volatile LONG g_available = 0;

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
    return true;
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

static bool GetSourcePadState(int v, HidPadState& out) {
    if (v < 0 || v >= kMaxXvSlots) {
        memset(&out, 0, sizeof(out));
        return false;
    }
    const LONG st = InterlockedCompareExchange(&g_vslots[v].srcType, 0, 0);
    const u32  sl = static_cast<u32>(InterlockedCompareExchange(&g_vslots[v].srcSlot, 0, 0));
    if (st == static_cast<LONG>(XV_SRC_USB)) return HidUsb_GetGamepadStateSlot(sl, out);
    if (st == static_cast<LONG>(XV_SRC_BT))  return BtHid_GetSlotGamepadState(sl, out);
    if (st == static_cast<LONG>(XV_SRC_BLE)) return BleHogp_GetPadState(out);
    if (st == static_cast<LONG>(XV_SRC_KBM)) return Kbm_GetPadState(out);
    memset(&out, 0, sizeof(out));
    return false;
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

static const short kStickDeadzone = 3000;

static void FillGamepadFromPad(XINPUT_GAMEPAD& dst, const HidPadState& st, int slotIdx) {
    if ((st.buttons & HID_PAD_GUIDE_BIT) != 0u && slotIdx >= 0 && slotIdx < kMaxXvSlots) {
        InterlockedExchange(&g_vslots[slotIdx].guidePending, 1);
    }
    memset(&dst, 0, sizeof(dst));
    dst.wButtons      = static_cast<WORD>(st.buttons & static_cast<u16>(~HID_PAD_GUIDE_BIT));
    dst.bLeftTrigger  = st.leftTrigger;
    dst.bRightTrigger = st.rightTrigger;
    dst.sThumbLX      = ApplyDeadzone(st.leftX, kStickDeadzone);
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

// Kernel state reader detour: serves virtual contexts (0x10000008..0x1000000B).
// CRITICAL BARRIER: a synthetic context must NEVER reach xboxkrnl!XInputdReadState.
static LONG Hook_XInputdReadState(DWORD ctx, DWORD* pkt, XINPUT_GAMEPAD* pad, DWORD* unk) {
    if (pad && !MmIsAddressValid(pad)) return static_cast<LONG>(0xC000000DL);
    if (pkt && !MmIsAddressValid(pkt)) return static_cast<LONG>(0xC000000DL);
    if (unk && !MmIsAddressValid(unk)) return static_cast<LONG>(0xC000000DL);

    const bool virtualCtx =
        (ctx >= kCtxBase && ctx < kCtxBase + static_cast<DWORD>(kMaxXvSlots));

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentRead, reentSlot);

    if (virtualCtx) {
        if (!entered || InterlockedCompareExchange(&g_titleBlocked, 0, 0) != 0) {
            LeaveGuard(g_reentRead, reentSlot);
            return STATUS_DEVICE_NOT_CONNECTED;
        }
        if (pad == NULL) {
            LeaveGuard(g_reentRead, reentSlot);
            return static_cast<LONG>(0xC000000DL);
        }
        const int v = FindSlotByContext(ctx);
        if (v < 0) {
            LeaveGuard(g_reentRead, reentSlot);
            return STATUS_DEVICE_NOT_CONNECTED;
        }
        LONG result = STATUS_DEVICE_NOT_CONNECTED;
        __try {
            HidPadState st;
            if (GetSourcePadState(v, st)) {
                FillGamepadFromPad(*pad, st, v);
                if (pkt) *pkt = static_cast<DWORD>(InterlockedIncrement(&g_vslots[v].packet));
                if (unk) *unk = 0;
                result = STATUS_SUCCESS;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            result = STATUS_DEVICE_NOT_CONNECTED;
        }
        LeaveGuard(g_reentRead, reentSlot);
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
    LeaveGuard(g_reentRead, reentSlot);
    return result;
}

// Intercepts BEFORE XAM for virtual players so XAM never passes synthetic contexts to kernel.
static DWORD Hook_XamInputSetState(DWORD user, DWORD flags, XINPUT_VIBRATION* vib,
                                   BYTE amp, BYTE freq, BYTE off) {
    if (vib && !MmIsAddressValid(vib)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentSetState, reentSlot);
    const bool anyUser = ((user & 0xFFu) == 0xFFu);

    if (entered && !anyUser && InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            DWORD r = ERROR_SUCCESS;
            __try {
                if (vib) {
                    InterlockedExchange(&g_vslots[v].leftMotor, vib->wLeftMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rightMotor, vib->wRightMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rumbleDirty, 1);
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
    if (entered && anyUser && result != ERROR_SUCCESS &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            __try {
                if (vib) {
                    InterlockedExchange(&g_vslots[v].leftMotor, vib->wLeftMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rightMotor, vib->wRightMotorSpeed);
                    InterlockedExchange(&g_vslots[v].rumbleDirty, 1);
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

static void FillVirtualCapsEx(XInputCapsExK* caps) {
    memset(caps, 0, sizeof(*caps));
    caps->Type    = XINPUT_DEVTYPE_GAMEPAD;
    caps->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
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

static void FillVirtualCapsStd(XINPUT_CAPABILITIES* caps) {
    memset(caps, 0, sizeof(*caps));
    caps->Type    = XINPUT_DEVTYPE_GAMEPAD;
    caps->SubType = XINPUT_DEVSUBTYPE_GAMEPAD;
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
    if (capsPtr && !MmIsAddressValid(capsPtr)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentGetCaps, reentSlot);
    const bool anyUser = ((user & 0xFFu) == 0xFFu);

    if (entered && !anyUser && capsPtr != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            DWORD r = ERROR_SUCCESS;
            __try {
                FillVirtualCapsEx(reinterpret_cast<XInputCapsExK*>(capsPtr));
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
    if (entered && anyUser && result != ERROR_SUCCESS && capsPtr != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        if (FindSlotByUser(user) >= 0) {
            __try {
                FillVirtualCapsEx(reinterpret_cast<XInputCapsExK*>(capsPtr));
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
    if (caps && !MmIsAddressValid(caps)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentGetCapsStd, reentSlot);
    const bool anyUser = ((user & 0xFFu) == 0xFFu);

    if (entered && !anyUser && caps != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        const int v = FindSlotByUser(user);
        if (v >= 0) {
            DWORD r = ERROR_SUCCESS;
            __try {
                FillVirtualCapsStd(caps);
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
    if (entered && anyUser && result != ERROR_SUCCESS && caps != NULL &&
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0) {
        if (FindSlotByUser(user) >= 0) {
            __try {
                FillVirtualCapsStd(caps);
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
    if (addr == 0 || !MmIsAddressValid(reinterpret_cast<PVOID>(addr))) return false;
    const u32* p = reinterpret_cast<const u32*>(addr);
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
static bool StateLooksInactive(const XINPUT_STATE& st);

static DWORD Hook_XamInputGetState(DWORD user, DWORD flags, XINPUT_STATE* state) {
    if (!state || !MmIsAddressValid(state)) return ERROR_DEVICE_NOT_CONNECTED;

    int reentSlot = -1;
    const bool entered = EnterGuard(g_reentGetState, reentSlot);
    DWORD result = ERROR_DEVICE_NOT_CONNECTED;
    const bool anyUser = ((user & 0xFFu) == 0xFFu);

    __try {
        if (g_origGetState) {
            result = g_origGetState(user, flags, state);
        }
        if (entered && InterlockedCompareExchange(&g_titleBlocked, 0, 0) == 0 && state != NULL) {
            if (anyUser) {
                // Never overwrite active input from a native/physical controller.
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
                    if (chosen < 0 && result != ERROR_SUCCESS) {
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
                    const bool isBound = (InterlockedCompareExchange(&g_vslots[v].bound, 0, 0) != 0);
                    if (result != ERROR_SUCCESS || (!isBound && StateLooksInactive(*state))) {
                        HidPadState st;
                        if (GetSourcePadState(v, st)) {
                            state->dwPacketNumber = static_cast<DWORD>(InterlockedIncrement(&g_vslots[v].packet));
                            FillGamepadFromPad(state->Gamepad, st, v);
                            result = ERROR_SUCCESS;
                        }
                    }
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_hookFault, 1);
        result = ERROR_DEVICE_NOT_CONNECTED;
    }
    LeaveGuard(g_reentGetState, reentSlot);
    return result;
}

static bool StateLooksInactive(const XINPUT_STATE& st) {
    // Un mando fisico real envia paquetes (dwPacketNumber != 0) aunque este en
    // reposo. Solo un "fantasma" (sin mando) devuelve dwPacketNumber == 0. Sin
    // esta comprobacion, un mando nativo en reposo se consideraba "puerto libre"
    // y un HID ajeno le robaba el slot (issues #1/#5).
    if (st.dwPacketNumber != 0u) return false;
    return st.Gamepad.wButtons == 0u &&
           st.Gamepad.bLeftTrigger == 0u &&
           st.Gamepad.bRightTrigger == 0u &&
           st.Gamepad.sThumbLX == 0 &&
           st.Gamepad.sThumbLY == 0 &&
           st.Gamepad.sThumbRX == 0 &&
           st.Gamepad.sThumbRY == 0;
}

static void FindFreeUser(DWORD& outUser, int skipSlot) {
    outUser = 0xFFFFFFFFu;
    XamInputGetState_t probeFn = g_origGetState ? g_origGetState : g_pfnGetState;
    if (!probeFn) return;
    for (DWORD u = 0; u < 4u; ++u) {
        if (FindSlotByUser(u, skipSlot) >= 0) continue;
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (probeFn(u, 0, &st) != ERROR_SUCCESS || StateLooksInactive(st)) {
            outUser = u;
            return;
        }
    }
}

// Foto de puertos ocupados por mandos FISICOS antes de tocar XAM. Se usa para
// no rechazar el puerto que XAM acaba de asignar a nuestro propio pad virtual.
// Un estado todo a cero con packet=0 se considera "fantasma"/inactivo, no un
// mando fisico real: asi P1 no queda reservado sin que haya mando conectado.
static void ProbeNativeOccupancy(bool occupied[4], int skipSlot) {
    for (int u = 0; u < 4; ++u) occupied[u] = false;
    XamInputGetState_t probeFn = g_origGetState ? g_origGetState : g_pfnGetState;
    if (!probeFn) return;
    for (DWORD u = 0; u < 4u; ++u) {
        if (FindSlotByUser(u, skipSlot) >= 0) continue;
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (probeFn(u, 0, &st) == ERROR_SUCCESS && !StateLooksInactive(st)) {
            occupied[u] = true;
        }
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
    InterlockedExchange(&vs.packet, 0);
    InterlockedExchange(&vs.leftMotor, 0);
    InterlockedExchange(&vs.rightMotor, 0);
    InterlockedExchange(&vs.rumbleDirty, 1);
    InterlockedExchange(&vs.guidePending, 0);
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
        const DWORD st = g_bind(vs.uid, vs.ctx, 0, FALSE, &assigned);
        if (st == 0 && assigned < 4u &&
            !physOccupied[assigned] && FindSlotByUser(assigned, v) < 0) {
            if (user == 0u && assigned != 0u && g_origGetState != NULL) {
                // XAM shifted the device to P2+ even though P1 is free; unbind
                // safely with a valid output pointer and serve P1 via XAM hook.
                BYTE dummy = 0xFF;
                g_bind(vs.uid, vs.ctx, 0, TRUE, &dummy);
                LogInfo("[XV] Slot %d: XAM assigned P%u while P1 free; serving P1 via XAM hook.",
                        v, static_cast<unsigned>(assigned) + 1u);
            } else {
                finalUser = static_cast<LONG>(assigned);
                InterlockedExchange(&vs.bound, 1);
                bindAccepted = true;
            }
        } else {
            LogInfo("[XV] slot %d bind unusable (st=0x%08X assigned=0x%02X); using XAM hook on P%u.",
                    v, static_cast<unsigned>(st), static_cast<unsigned>(assigned),
                    static_cast<unsigned>(user) + 1u);
            if (assigned < 4u) {
                BYTE dummy = 0xFF;
                g_bind(vs.uid, vs.ctx, 0, TRUE, &dummy);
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
    const char* srcName = (srcType == XV_SRC_BT) ? "BT"
                        : (srcType == XV_SRC_BLE) ? "BLE"
                        : (srcType == XV_SRC_KBM) ? "KBM" : "USB";
    LogInfo("[XV] Slot %d (%s #%u) active as P%d (mode %s).",
            v,
            srcName,
            static_cast<unsigned>(srcSlot),
            static_cast<int>(finalUser) + 1,
            (InterlockedCompareExchange(&vs.bound, 0, 0) != 0) ? "bind+kernel" : "hook XamInputGetState");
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
    else if (srcType == XV_SRC_BLE) BleHogp_SetRumble(0u, 0u);

    InterlockedExchange(&vs.active, 0);
    const LONG u = InterlockedExchange(&vs.user, -1);
    InterlockedExchange(&vs.srcType, XV_SRC_NONE);
    InterlockedExchange(&vs.srcSlot, 0);
    InterlockedExchange(&vs.leftMotor, 0);
    InterlockedExchange(&vs.rightMotor, 0);
    InterlockedExchange(&vs.rumbleDirty, 0);
    const LONG wasBound = InterlockedExchange(&vs.bound, 0);
    if (g_bind && wasBound != 0 && u >= 0 && BindFunctionStillValid()) {
        BYTE dummy = 0xFF; // XAM escribe aqui: NUNCA pasar NULL
        g_bind(vs.uid, vs.ctx, 0, TRUE, &dummy);
    }
    LogInfo("[XV] Slot %d desvinculado (P%d).", v, static_cast<int>(u) + 1);
}

static void UnbindAllVirtualPads() {
    for (int i = 0; i < kMaxXvSlots; ++i) {
        UnbindSlot(i);
    }
}

} // namespace

bool Xv_Initialize() {
    if (InterlockedCompareExchange(&g_available, -1, 0) != 0) {
        return InterlockedCompareExchange(&g_available, 0, 0) > 0;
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
                    LogError("[XV] Foreign hook on XInputdReadState@486; skipped (Stealth-safe).");
                } else if (readTarget &&
                    InstallChainedTrampoline(readTarget, reinterpret_cast<void*>(Hook_XInputdReadState),
                                             reinterpret_cast<void*>(Stub_XInputdReadState), 32, g_hookRead)) {
                    g_origRead = reinterpret_cast<XInputdReadState_t>(Stub_XInputdReadState);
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
                }
            } else {
                LogInfo("[XV] Bind signature unavailable on this kernel; using XAM hooks.");
            }
        }

        // Path 2 (ALWAYS installed alongside Path 1 when safe): XamInputGetState@401.
        // Ensures real P1 works independently even with zero official controllers AND
        // fixes XUSER_INDEX_ANY (0xFF) across Aurora, dashboard, and games.
        bool xamGetStateOk = false;
        if (getStateTarget && !(safeHooks && HasForeignHookAt(getStateTarget))) {
            if (InstallChainedTrampoline(getStateTarget, reinterpret_cast<void*>(Hook_XamInputGetState),
                                         reinterpret_cast<void*>(Stub_XamInputGetState), 32, g_hookGetState)) {
                g_origGetState = reinterpret_cast<XamInputGetState_t>(Stub_XamInputGetState);
                if (ValidateUniversalHook()) {
                    xamGetStateOk = true;
                } else {
                    LogError("[XV] XamInputGetState@401 hook validation failed; restored.");
                    if (g_hookGetState.active) RestoreChainedTrampoline(g_hookGetState);
                    g_origGetState = NULL;
                }
            }
        } else if (getStateTarget) {
            LogInfo("[XV] Foreign hook on XamInputGetState@401; skipped (Stealth-safe).");
        }

        if (!bound && !xamGetStateOk) {
            LogError("[XV] Neither kernel bind nor XamInputGetState@401 could be installed; disabled.");
            InterlockedExchange(&g_available, -1);
            return false;
        }

        // Rumble & Capabilities hooks (shared by both Path 1 and Path 2).
        if (setTarget && !(safeHooks && HasForeignHookAt(setTarget)) &&
            InstallChainedTrampoline(setTarget, reinterpret_cast<void*>(Hook_XamInputSetState),
                                     reinterpret_cast<void*>(Stub_XamInputSetState), 32, g_hookSetState)) {
            g_origSetState = reinterpret_cast<XamInputSetState_t>(Stub_XamInputSetState);
        }
        if (capsTarget && !(safeHooks && HasForeignHookAt(capsTarget)) &&
            InstallChainedTrampoline(capsTarget, reinterpret_cast<void*>(Hook_XamInputGetCapabilitiesEx),
                                     reinterpret_cast<void*>(Stub_XamInputGetCapsEx), 32, g_hookGetCaps)) {
            g_origGetCaps = reinterpret_cast<XamInputGetCapsEx_t>(Stub_XamInputGetCapsEx);
        }
        if (capsStdTarget && !(safeHooks && HasForeignHookAt(capsStdTarget)) &&
            InstallChainedTrampoline(capsStdTarget, reinterpret_cast<void*>(Hook_XamInputGetCapabilities),
                                     reinterpret_cast<void*>(Stub_XamInputGetCaps), 32, g_hookGetCapsStd)) {
            g_origGetCapsStd = reinterpret_cast<XamInputGetCaps_t>(Stub_XamInputGetCaps);
        }

        InterlockedExchange(&g_available, 1);
        LogInfo("[XV] Virtual gamepad ready (bind=%d xam401=%d set402=%d caps400=%d caps685=%d). Kernel %u.",
                bound ? 1 : 0, xamGetStateOk ? 1 : 0,
                g_origSetState ? 1 : 0, g_origGetCapsStd ? 1 : 0, g_origGetCaps ? 1 : 0,
                static_cast<unsigned>(build));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogInfo("[XV] Excepcion al inicializar: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        InterlockedExchange(&g_available, -1);
        return false;
    }
}

void Xv_Shutdown() {
    __try {
        UnbindAllVirtualPads();
        if (g_hookRead.active) RestoreChainedTrampoline(g_hookRead);
        if (g_hookSetState.active) RestoreChainedTrampoline(g_hookSetState);
        if (g_hookGetCaps.active) RestoreChainedTrampoline(g_hookGetCaps);
        if (g_hookGetCapsStd.active) RestoreChainedTrampoline(g_hookGetCapsStd);
        if (g_hookGetState.active) RestoreChainedTrampoline(g_hookGetState);
        g_origRead = NULL;
        g_origSetState = NULL;
        g_origGetCaps = NULL;
        g_origGetCapsStd = NULL;
        g_origGetState = NULL;
        g_bind = NULL;
        g_pfnSendXenon = NULL;
        InterlockedExchange(&g_available, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void Xv_Tick() {
    if (InterlockedCompareExchange(&g_available, 0, 0) <= 0) return;
    if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_titleBlocked, 0, 0) != 0) {
        UnbindAllVirtualPads();
        return;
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
        else if (st == static_cast<LONG>(XV_SRC_KBM)) alive = Kbm_IsReady();
        if (!alive) {
            UnbindSlot(v);
        }
    }

    // 2) Vincular nuevos mandos USB listos en slots libres.
    for (u32 ui = 0u; ui < static_cast<u32>(HID_USB_MAX_SLOTS); ++ui) {
        if (!HidUsb_IsSlotGamepadReady(ui)) continue;
        if (FindSlotBySource(XV_SRC_USB, static_cast<u8>(ui)) >= 0) continue;
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0) {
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
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0) {
                BindSlot(v, XV_SRC_BT, static_cast<u8>(bi));
                break;
            }
        }
    }

    // 3b) Mando BLE HOGP (Xbox Series X|S) con reportes reales.
    if (BleHogp_IsPadReady() && FindSlotBySource(XV_SRC_BLE, 0u) < 0) {
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0) {
                BindSlot(v, XV_SRC_BLE, 0u);
                break;
            }
        }
    }

    // 3c) Teclado/raton mapeados: una sola fuente virtual si esta activa.
    if (Kbm_IsEnabled() && Kbm_IsReady() && FindSlotBySource(XV_SRC_KBM, 0u) < 0) {
        for (int v = 0; v < kMaxXvSlots; ++v) {
            if (InterlockedCompareExchange(&g_vslots[v].active, 0, 0) == 0) {
                BindSlot(v, XV_SRC_KBM, 0u);
                break;
            }
        }
    }

    // 4) Sincronizar vibracion/LEDs y boton Guide por jugador en hilo pasivo.
    const DWORD now = GetTickCount();
    for (int v = 0; v < kMaxXvSlots; ++v) {
        XvSlot& vs = g_vslots[v];
        if (InterlockedCompareExchange(&vs.active, 0, 0) == 0) continue;
        const LONG u = InterlockedCompareExchange(&vs.user, 0, 0);
        if (u < 0 || u >= 4) continue;
        const u8 playerIdx = static_cast<u8>(u);
        const LONG st = InterlockedCompareExchange(&vs.srcType, 0, 0);
        const u32  sl = static_cast<u32>(InterlockedCompareExchange(&vs.srcSlot, 0, 0));

        if (InterlockedExchange(&vs.rumbleDirty, 0) != 0 || vs.lastPushedUser != playerIdx) {
            vs.lastPushedUser = playerIdx;
            const u16 left  = static_cast<u16>(InterlockedCompareExchange(&vs.leftMotor, 0, 0) & 0xFFFF);
            const u16 right = static_cast<u16>(InterlockedCompareExchange(&vs.rightMotor, 0, 0) & 0xFFFF);
            if (st == static_cast<LONG>(XV_SRC_USB))     HidUsb_SetSlotRumble(sl, left, right, playerIdx);
            else if (st == static_cast<LONG>(XV_SRC_BT)) BtHid_SetSlotRumble(sl, left, right, playerIdx);
            else if (st == static_cast<LONG>(XV_SRC_BLE)) BleHogp_SetRumble(left, right);
        }

        bool srcGuide = false;
        if (st == static_cast<LONG>(XV_SRC_USB))     srcGuide = HidUsb_ConsumeSlotGuidePressed(sl);
        else if (st == static_cast<LONG>(XV_SRC_BT)) srcGuide = BtHid_ConsumeSlotGuidePressed(sl);
        else if (st == static_cast<LONG>(XV_SRC_BLE)) srcGuide = BleHogp_ConsumeGuidePressed();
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
    return InterlockedCompareExchange(&g_available, 0, 0) > 0;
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
    if (InterlockedCompareExchange(&g_available, 0, 0) <= 0) {
        InterlockedExchange(&g_available, 0);
        Xv_Initialize();
    }
}

void Xv_SetSafeHooks(bool enabled) {
    InterlockedExchange(&g_safeHooks, enabled ? 1 : 0);
}

void Xv_SetKernelHooks(bool enabled) {
    InterlockedExchange(&g_kernelHooks, enabled ? 1 : 0);
}

void Xv_SetTitleEmulationAllowed(bool allowed) {
    const LONG wasBlocked = InterlockedExchange(&g_titleBlocked, allowed ? 0 : 1);
    if (!allowed && wasBlocked == 0) {
        // Titulo en la lista de excepciones: soltar ya los pads virtuales.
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

#else // !_XBOX

bool Xv_Initialize() { return false; }
void Xv_Shutdown() {}
void Xv_Tick() {}
bool Xv_IsActive() { return false; }
bool Xv_IsAvailable() { return false; }
bool Xv_IsEnabled() { return false; }
void Xv_SetEnabled(bool) {}
u8 Xv_GetUserIndex() { return 0xFF; }
u8 Xv_GetPlayerForSource(u8, u8) { return 0xFF; }
u8 Xv_GetActiveMask() { return 0; }
u32 Xv_GetActiveCount() { return 0; }
u16 Xv_GetLeftMotor() { return 0; }
u16 Xv_GetRightMotor() { return 0; }
void Xv_TestVibration(u16, u16, u32) {}

#endif
