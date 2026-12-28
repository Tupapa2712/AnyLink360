// AnyLink 360 Fase E2 - hooks NIC con encadenado/fail-closed.
// Adaptado de CUsbEnet/NetUsb360 Hooks.cpp (proferabg / marcusisdahl, GPL-2.0).
#include "usb_enet/stdafx.h"
#include "usb_enet.h"
#include "usb_enet/UsbEnetChipset.h"
#include "usb_enet_hooks.h"
#include "usb_enet_logic.h"
#include "enet_nic_policy.h"
#include "cloud_exit_policy.h"
#include "anylink_time.h"
#include "../xbox_hooks.h"
#include "../nic_arbiter.h"
#include "../logger.h"

namespace {

static const unsigned int kKernelNicEmac17559 = 0x801864B8u;
static const unsigned int kKernelNicFlags17559 = 0x81A86C2Cu;
static const unsigned int kNicInterfaceUsbEnet = 0x08u;
static const unsigned int kNicLinkActive = 0x00000001u;

struct EnetHookSlot {
    const char* name;
    u32 ordinal;
    void* detour;
    void* stub;
    TrampolineHookRecord record;
    bool active;
};

static volatile LONG g_hooksInstalled = 0;
static volatile LONG g_hooksActive = 0;
static bool g_flagsPatched = false;
static u32  g_originalFlags = 0u;
static volatile LONG g_traceAttachPending = 0;
static volatile LONG g_traceAttachFlags = 0;
static volatile LONG g_traceLinkPending = 0;
static volatile LONG g_traceLinkFlags = 0;
static volatile LONG g_traceLastAttach = -1;
static volatile LONG g_traceLastLink = -1;

// Reenvio a funciones originales (trampolines generados por InstallChainedTrampoline).
typedef VOID (__fastcall *FnNicAttach)(PNIC_ATTACH_INFO, CNicUser**);
typedef VOID (__fastcall *FnNicDetach)(CNicUser*);
typedef VOID (__fastcall *FnNicXmit)(CNicUser*, DWORD, PBYTE, DWORD, PVOID);
typedef VOID (__fastcall *FnNicGetStats)(DWORD, PNIC_STATS);
typedef VOID (__fastcall *FnNicSetUnicast)(DWORD, CEnetAddr*, INT);
typedef NTSTATUS (__fastcall *FnNicMcast)(CNicUser*, CEnetAddr*, INT);
typedef VOID (__fastcall *FnNicFlush)(CNicUser*);
typedef DWORD (__fastcall *FnNicGetLink)(DWORD);
typedef NTSTATUS (__fastcall *FnNicGetOpt)(CNicUser*, DWORD, PBYTE, PDWORD);
typedef NTSTATUS (__fastcall *FnNicSetOpt)(CNicUser*, DWORD, const PBYTE, DWORD);

static EnetHookSlot g_slots[10];

// Stubs ejecutables (.text) de 32 words (128B) con primer opcode unico (anti-ICF).
#define ENET_STUB_TAIL \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); \
    __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);

#define ENET_STUB(name, tag) static __declspec(naked) void name() { __emit(0x60000000u | (tag)); ENET_STUB_TAIL }

ENET_STUB(Stub_Enet0, 0x21)
ENET_STUB(Stub_Enet1, 0x22)
ENET_STUB(Stub_Enet2, 0x23)
ENET_STUB(Stub_Enet3, 0x24)
ENET_STUB(Stub_Enet4, 0x25)
ENET_STUB(Stub_Enet5, 0x26)
ENET_STUB(Stub_Enet6, 0x27)
ENET_STUB(Stub_Enet7, 0x28)
ENET_STUB(Stub_Enet8, 0x29)
ENET_STUB(Stub_Enet9, 0x2A)

static bool IsPlausibleNicUser(CNicUser* User) {
    if (User == NULL || !MmIsAddressValid(User) ||
        !MmIsAddressValid(reinterpret_cast<PBYTE>(User) + sizeof(CNicUser) - 1))
        return false;
    DWORD Filter = User->OriginalAttachInfo.ReceiveFilterMask;
    if (Filter != XNET_STANDARD_RECEIVE_FILTER && Filter != XNET_XBDM_RECEIVE_FILTER)
        Filter = User->AttachInfo.ReceiveFilterMask;
    if (Filter != XNET_STANDARD_RECEIVE_FILTER && Filter != XNET_XBDM_RECEIVE_FILTER)
        return false;
    if (User->AttachInfo.ReceiveCallback == NULL || User->AttachInfo.LinkStateCallback == NULL)
        return false;
    return (MmIsAddressValid(reinterpret_cast<PVOID>(User->AttachInfo.ReceiveCallback)) != FALSE) &&
           (MmIsAddressValid(reinterpret_cast<PVOID>(User->AttachInfo.LinkStateCallback)) != FALSE);
}

static volatile LONG g_hookFault = 0;

// Arreglos candidatos de salida de Cloud; todo en 0 = comportamiento normal.
static volatile LONG g_cloudSession = 0;
static volatile LONG g_cloudSyncDetach = 0;
static volatile LONG g_cloudSafe = 1;       // cloud_exit_safe
static volatile LONG g_cloudHoldEndMs = 0;
static volatile LONG g_cloudOfflineEndMs = 0;
static volatile LONG g_cloudQuietEndMs = 0;

static bool CloudWindowActive(volatile LONG* end) {
    return CloudExitFix_WindowActive(
        static_cast<unsigned long>(InterlockedCompareExchange(end, 0, 0)),
        AnyLink_NowMs());
}

static void OpenCloudWindow(volatile LONG* end, unsigned int ms) {
    InterlockedExchange(end, static_cast<LONG>(CloudExitFix_WindowEnd(AnyLink_NowMs(), ms)));
}

static DWORD NicUserFilter(CNicUser* User) {
    const DWORD filter = User->OriginalAttachInfo.ReceiveFilterMask;
    return filter == XNET_STANDARD_RECEIVE_FILTER ? filter : User->AttachInfo.ReceiveFilterMask;
}

static bool CloudHoldsUser(CNicUser* User) {
    return CloudWindowActive(&g_cloudHoldEndMs) &&
           NicUserFilter(User) == XNET_STANDARD_RECEIVE_FILTER;
}

static void MarkHookFault() {
    // Se ejecuta potencialmente en DISPATCH/PASSIVE dentro de un hook NIC:
    // solo un flag atomico; el hilo pasivo degrada USB Ethernet y registra.
    InterlockedExchange(&g_hookFault, 1);
}

static bool UsbEnetInterfaceReady() {
    return g_hooksActive != 0 && g_UsbEnet.DeviceAttached != 0 &&
           g_UsbEnetChipset != NULL && !UsbEnet_IsRemoving();
}

static bool EnsureUsbEnetUser(CNicUser* User, const char* /*source*/,
                              const DWORD* ScanGeneration = NULL) {
    if (!UsbEnetInterfaceReady()) return false;
    if (!IsPlausibleNicUser(User)) return false;
    if (CloudHoldsUser(User)) return false;
    // #59: no adjuntar usuarios XNet antes de que el enlace este activo.
    // El enlace puede subir en un DPC; si el usuario ya esta en m_UserList,
    // NotifyLinkStateChangedToUsers() ejecutaria su callback XNet en IRQL
    // elevado y en XeUnShackle/ABadAvatar eso cuelga la consola. El worker
    // pasivo volvera a intentarlo cuando LinkState tenga NIC_LINK_STATE_ACTIVE.
    if ((UsbEnetNicGetLinkState() & kNicLinkActive) == 0u) return false;
    if (!g_UsbEnet.IsUserAttached(User)) {
        if (KeGetCurrentIrql() != PASSIVE_LEVEL) return false;
        g_UsbEnet.NicAttachUser(User, ScanGeneration);
    }
    return g_UsbEnet.IsUserAttached(User) != FALSE;
}

static void AttachExistingRetailTitleUser() {
    if (!UsbEnetInterfaceReady()) return;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    if (!MmIsAddressValid(reinterpret_cast<PVOID>(kKernelNicEmac17559))) return;
    PLIST_ENTRY Head = reinterpret_cast<PLIST_ENTRY>(kKernelNicEmac17559);
    if (!MmIsAddressValid(reinterpret_cast<PBYTE>(Head) + sizeof(LIST_ENTRY) - 1)) return;
    // Re-escanear desde la cabeza despues de cada attach: adjuntar un usuario
    // dispara NotifyLinkStateChanged() y ese callback de XNet puede crear o
    // retirar CNicUsers. Guardar "Next" durante el callback dejaba un puntero
    // obsoleto en la lista y era un posible UAF/RROD al crear el segundo user
    // (netiso/cloud). Seguimos atendiendo a TODOS los usuarios retail, pero sin
    // conservar enlaces de la lista entre iteraciones.
    for (DWORD Pass = 0; Pass < 16; ++Pass) {
        DWORD Generation = 0;
        if (!g_UsbEnet.BeginUserScan(&Generation)) break; // NicDetach en curso
        PLIST_ENTRY Link = Head->Flink;
        CNicUser* Candidate = NULL;
        for (DWORD Index = 0; Link != Head && Index < 32; ++Index) {
            if (Link == NULL || !MmIsAddressValid(Link) ||
                !MmIsAddressValid(reinterpret_cast<PBYTE>(Link) + sizeof(LIST_ENTRY) - 1))
                return;
            PLIST_ENTRY Next = Link->Flink;
            CNicUser* User = CONTAINING_RECORD(Link, CNicUser, NicBaseListEntry);
            if (IsPlausibleNicUser(User)) {
                DWORD ReceiveFilter = User->OriginalAttachInfo.ReceiveFilterMask;
                if (ReceiveFilter != XNET_STANDARD_RECEIVE_FILTER)
                    ReceiveFilter = User->AttachInfo.ReceiveFilterMask;
                if (EnetNicPolicy::IsStandardRetailUser(
                        g_UsbEnet.IsUserAttached(User) == FALSE,
                        ReceiveFilter == XNET_STANDARD_RECEIVE_FILTER)) {
                    Candidate = User;
                    break;
                }
            }
            Link = Next;
        }
        if (Candidate == NULL) break;
        if (!EnsureUsbEnetUser(Candidate, "retail-existing-title", &Generation)) break;
    }
}

// ---- Detours NIC ----------------------------------------------------------
static VOID __fastcall NicAttach_Hook(PNIC_ATTACH_INFO AttachInfo, CNicUser** UserOut) {
    DWORD RequestedFlags = AttachInfo != NULL ? AttachInfo->DeviceFlags : 0u;
    FnNicAttach orig = reinterpret_cast<FnNicAttach>(g_slots[1].record.execStubAddress);
    if (orig) orig(AttachInfo, UserOut);
    if (g_hooksActive == 0) return;
    InterlockedExchange(&g_traceAttachFlags, static_cast<LONG>(RequestedFlags));
    InterlockedExchange(&g_traceAttachPending, 1);
    if (!UsbEnetInterfaceReady()) return;
    CNicUser* User = UserOut != NULL ? *UserOut : NULL;
    if (User == NULL) return;
    if ((RequestedFlags & kNicInterfaceUsbEnet) == 0u) return;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    // #59: si el enlace aun no esta activo, no lo adjuntamos todavia: el
    // attach lo recogera AttachExistingRetailTitleUser() en el tick pasivo.
    if ((UsbEnetNicGetLinkState() & kNicLinkActive) == 0u) return;
    __try {
        if (CloudHoldsUser(User)) return;
        UsbEnetNicAttachUser(User);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
}

static volatile LONG g_detachSinceMs = 0;

static VOID NicDetachInner(CNicUser* User);
static VOID __fastcall NicDetach_Hook(CNicUser* User) {
    InterlockedExchange(&g_detachSinceMs, static_cast<LONG>(AnyLink_NowMs() | 1u));
    NicDetachInner(User);
    InterlockedExchange(&g_detachSinceMs, 0);
}

static VOID NicDetachInner(CNicUser* User) {
    FnNicDetach orig = reinterpret_cast<FnNicDetach>(g_slots[2].record.execStubAddress);
    if (User == NULL) {
        if (orig) orig(User);
        return;
    }
    // #59: desde aqui el escaneo del worker no puede volver a adjuntar a nadie.
    g_UsbEnet.BeginUserDetach();
    const bool Attached = g_UsbEnet.IsUserAttached(User) != FALSE;
    DWORD DeviceFlags = User->AttachInfo.DeviceFlags;
    if (Attached) DeviceFlags |= kNicInterfaceUsbEnet;
    // #59: adaptador quitado o interfaz degradada con el usuario aun en nuestra
    // lista. Sin esto quedaba un puntero a memoria liberada que se usaba al volver
    // el enlace. En sesiones de Cloud, tambien con cloud_exit_safe=1.
    if (CloudExitFix_ForgetOnDetach(Attached, UsbEnetInterfaceReady(), g_cloudSession != 0,
                                    g_cloudSafe != 0) &&
        KeGetCurrentIrql() == PASSIVE_LEVEL) {
        __try {
            UsbEnetFlushXmitCompletions();
            if (g_UsbEnet.ForgetUser(User)) {
                User->AttachInfo.DeviceFlags &= ~kNicInterfaceUsbEnet;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
    }
    // cloud_exit_fix_enet_sync_detach: quitarlo de nuestra lista aunque la
    // interfaz este inactiva/degradada (la ruta normal no lo haria).
    if (g_cloudSyncDetach != 0 && g_cloudSession != 0 && User != NULL &&
        !(g_hooksActive != 0 && UsbEnetInterfaceReady() &&
          (DeviceFlags & kNicInterfaceUsbEnet) != 0u)) {
        __try {
            if (g_UsbEnet.ForgetUser(User)) {
                User->AttachInfo.DeviceFlags &= ~kNicInterfaceUsbEnet;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
    }
    if (g_hooksActive != 0 && UsbEnetInterfaceReady() && User != NULL &&
        (DeviceFlags & kNicInterfaceUsbEnet) != 0u) {
        bool detachDone = true;
        __try {
            detachDone = UsbEnetNicDetachUser(User) != FALSE;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
            detachDone = true;
        }
        // Solo omitir NicDetach original si el desacople USB fue diferido en IRQL elevado.
        if (!detachDone) {
            g_UsbEnet.EndUserDetach();
            return;
        }
    }
    if (orig) orig(User);
    g_UsbEnet.EndUserDetach();
}

static VOID __fastcall NicXmit_Hook(CNicUser* User, DWORD QueueIndex, PBYTE Frame,
                                    DWORD FrameLength, PVOID CompletionCookie) {
    FnNicXmit orig = reinterpret_cast<FnNicXmit>(g_slots[3].record.execStubAddress);
    if (g_hooksActive != 0 && UsbEnetInterfaceReady() && g_UsbEnet.IsUserAttached(User) &&
        (UsbEnetNicGetLinkState() & kNicLinkActive) != 0u) {
        bool done = false;
        __try {
            UsbEnetNicXmit(User, QueueIndex, Frame, FrameLength, CompletionCookie);
            done = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
        if (done) return;
    }
    if (orig) orig(User, QueueIndex, Frame, FrameLength, CompletionCookie);
}

static VOID __fastcall NicSetUnicastAddress_Hook(DWORD DeviceFlags, CEnetAddr* Address, INT AddressIndex) {
    FnNicSetUnicast orig = reinterpret_cast<FnNicSetUnicast>(g_slots[0].record.execStubAddress);
    if (orig) orig(DeviceFlags, Address, AddressIndex);
    if (g_hooksActive == 0 || !UsbEnetInterfaceReady()) return;
    if ((DeviceFlags & kNicInterfaceUsbEnet) == 0u || Address == NULL) return;
    __try {
        UsbEnetNicSetUnicastAddress(Address, static_cast<DWORD>(AddressIndex));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
}

static NTSTATUS __fastcall NicUpdateMcastMembership_Hook(CNicUser* User, CEnetAddr* Address, INT Add) {
    FnNicMcast orig = reinterpret_cast<FnNicMcast>(g_slots[4].record.execStubAddress);
    NTSTATUS Status = orig ? orig(User, Address, Add) : STATUS_SUCCESS;
    if (g_hooksActive == 0 || !NT_SUCCESS(Status)) return Status;
    __try {
        if (EnsureUsbEnetUser(User, "multicast") && Address != NULL) {
            NTSTATUS UsbStatus = UsbEnetNicUpdateMcastMembership(Address, static_cast<DWORD>(Add));
            if (!NT_SUCCESS(UsbStatus)) return UsbStatus;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
    return Status;
}

static VOID __fastcall NicFlushXmitQueue_Hook(CNicUser* User) {
    FnNicFlush orig = reinterpret_cast<FnNicFlush>(g_slots[5].record.execStubAddress);
    bool UsbAttached = false;
    if (g_hooksActive != 0 && UsbEnetInterfaceReady()) {
        __try {
            UsbAttached = g_UsbEnet.IsUserAttached(User) != FALSE;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
            UsbAttached = false;
        }
    }
    if (orig) orig(User);
    if (UsbAttached) {
        __try {
            UsbEnetNicFlushXmitQueue(User);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
    }
}

static DWORD __fastcall NicGetLinkState_Hook(DWORD DeviceFlags) {
    FnNicGetLink orig = reinterpret_cast<FnNicGetLink>(g_slots[6].record.execStubAddress);
    if (g_hooksActive == 0 || !UsbEnetInterfaceReady()) {
        return orig ? orig(DeviceFlags) : 0u;
    }
    const DWORD RemainingFlags = DeviceFlags & ~kNicInterfaceUsbEnet;
    if ((DeviceFlags & kNicInterfaceUsbEnet) != 0u) {
        InterlockedExchange(&g_traceLinkFlags, static_cast<LONG>(DeviceFlags));
        InterlockedExchange(&g_traceLinkPending, 1);
        DWORD UsbLinkState = 0u;
        __try {
            UsbLinkState = UsbEnetNicGetLinkState();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
        if ((UsbLinkState & kNicLinkActive) != 0u) return UsbLinkState;
        if (RemainingFlags == 0u) return UsbLinkState;
    }
    return orig ? orig(RemainingFlags) : 0u;
}

static VOID __fastcall NicGetStats_Hook(DWORD Interface, PNIC_STATS Stats) {
    FnNicGetStats orig = reinterpret_cast<FnNicGetStats>(g_slots[7].record.execStubAddress);
    if (orig) orig(Interface, Stats);
    if (g_hooksActive == 0 || !UsbEnetInterfaceReady()) return;
    if ((Interface & kNicInterfaceUsbEnet) == 0u || Stats == NULL) return;
    __try {
        UsbEnetNicAddInternalStats(Stats);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
}

static NTSTATUS __fastcall NicGetOpt_Hook(CNicUser* User, DWORD Option, PBYTE Value, PDWORD ValueLength) {
    if (g_hooksActive != 0 && UsbEnetInterfaceReady()) {
        __try {
            EnsureUsbEnetUser(User, "get-opt");
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
    }
    FnNicGetOpt orig = reinterpret_cast<FnNicGetOpt>(g_slots[8].record.execStubAddress);
    NTSTATUS Status = orig ? orig(User, Option, Value, ValueLength) : STATUS_SUCCESS;
    if (g_hooksActive == 0 || !UsbEnetInterfaceReady() || !g_UsbEnet.IsUserAttached(User)) return Status;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return Status;
    __try {
        DWORD Result = 1u;
        NTSTATUS UsbStatus = UsbEnetNicDoGetOpt(User, Option, Value, ValueLength, &Result);
        if (!Result) return UsbStatus;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
    return Status;
}

static NTSTATUS __fastcall NicSetOpt_Hook(CNicUser* User, DWORD Option, const PBYTE Value, DWORD ValueLength) {
    if (g_hooksActive != 0 && UsbEnetInterfaceReady()) {
        __try {
            EnsureUsbEnetUser(User, "set-opt");
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
    }
    FnNicSetOpt orig = reinterpret_cast<FnNicSetOpt>(g_slots[9].record.execStubAddress);
    NTSTATUS Status = orig ? orig(User, Option, Value, ValueLength) : STATUS_SUCCESS;
    if (g_hooksActive == 0 || !UsbEnetInterfaceReady() || !g_UsbEnet.IsUserAttached(User)) return Status;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return Status;
    __try {
        DWORD Result = 1u;
        NTSTATUS UsbStatus = UsbEnetNicDoSetOpt(User, Option, Value, ValueLength, &Result);
        if (!Result) return UsbStatus;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
    return Status;
}

static void SetConflict(char* out, size_t cap, const char* text) {
    if (!out || cap == 0u) return;
    _snprintf(out, cap - 1u, "%s", text ? text : "desconocido");
    out[cap - 1u] = '\0';
}

static bool ReadHookWords(u32 targetAddr, u32 out[4]) {
    if (targetAddr < 0x80000000u || targetAddr >= 0xA0000000u) return false;
    const u32* p = reinterpret_cast<const u32*>(targetAddr);
    if (!IsMemoryAddressValid(p) || !IsMemoryAddressValid(p + 3)) return false;
    __try {
        out[0] = p[0]; out[1] = p[1]; out[2] = p[2]; out[3] = p[3];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static bool ValidateTarget(u32 targetAddr, const char* name, char* conflictOut, size_t cap) {
    u32 w[4] = {0, 0, 0, 0};
    if (!ReadHookWords(targetAddr, w)) {
        SetConflict(conflictOut, cap, name);
        return false;
    }
    UsbEnetHookEntryInfo info = UsbEnetLogic_ClassifyHookEntry(w);
    if (info.kind == USBENET_HOOK_PROLOGUE && info.plausiblePrologue) return true;
    if (info.kind == USBENET_HOOK_THUNK16 && info.chainable16) return true;
    if (info.kind == USBENET_HOOK_BRANCH4) {
        SetConflict(conflictOut, cap, name);
    } else {
        char tmp[48];
        _snprintf(tmp, sizeof(tmp) - 1u, "firma:%s", name);
        tmp[sizeof(tmp) - 1u] = '\0';
        SetConflict(conflictOut, cap, tmp);
    }
    return false;
}

static void RestoreSlot(int idx) {
    if (idx < 0 || idx >= 10) return;
    EnetHookSlot& s = g_slots[idx];
    if (!s.active) return;
    if (NicArbiter_UnhookPoint(s.record.targetAddress)) {
        s.active = false;
        return;
    }
    u32 w[4] = {0, 0, 0, 0};
    if (ReadHookWords(reinterpret_cast<u32>(s.record.targetAddress), w) &&
        UsbEnetLogic_IsJump16To(w, reinterpret_cast<u32>(s.detour))) {
        RestoreChainedTrampoline(s.record);
    }
    s.active = false;
}

static void UnpatchFlags() {
    if (!g_flagsPatched) return;
    volatile u32* p = reinterpret_cast<volatile u32*>(kKernelNicFlags17559);
    if (IsMemoryAddressValid(const_cast<u32*>(p))) {
        if (*p == (g_originalFlags | kNicInterfaceUsbEnet)) {
            *p = g_originalFlags;
            __lwsync();
        }
    }
    g_flagsPatched = false;
}

static bool ValidateKernelData(char* conflictOut, size_t cap) {
    if (!IsMemoryAddressValid(reinterpret_cast<void*>(kKernelNicEmac17559))) {
        SetConflict(conflictOut, cap, "g_NicEmac");
        return false;
    }
    PLIST_ENTRY head = reinterpret_cast<PLIST_ENTRY>(kKernelNicEmac17559);
    if (!IsMemoryAddressValid(head) || !IsMemoryAddressValid(reinterpret_cast<PBYTE>(head) + sizeof(LIST_ENTRY) - 1)) {
        SetConflict(conflictOut, cap, "g_NicEmac");
        return false;
    }
    if (!IsMemoryAddressValid(reinterpret_cast<void*>(kKernelNicFlags17559))) {
        SetConflict(conflictOut, cap, "NicInterfaceFlags");
        return false;
    }
    const u32 flags = *reinterpret_cast<volatile const u32*>(kKernelNicFlags17559);
    if (flags == 0xFFFFFFFFu || (flags & kNicInterfaceUsbEnet) != 0u) {
        SetConflict(conflictOut, cap, "NicInterfaceFlags");
        return false;
    }
    return true;
}

} // namespace

bool UsbEnetHooks_ValidateKernelTargets(char* conflictOut, size_t conflictCap) {
    if (!ValidateKernelData(conflictOut, conflictCap)) return false;
    // Ordinales NIC de xboxkrnl (17559): todos deben resolver y tener firma valida.
    static const struct { const char* name; u32 ordinal; } kTargets[10] = {
        { "NicSetUnicastAddress", 513u },
        { "NicAttach", 514u },
        { "NicDetach", 515u },
        { "NicXmit", 516u },
        { "NicUpdateMcastMembership", 517u },
        { "NicFlushXmitQueue", 518u },
        { "NicGetLinkState", 520u },
        { "NicGetStats", 521u },
        { "NicGetOpt", 522u },
        { "NicSetOpt", 523u }
    };
    for (int i = 0; i < 10; ++i) {
        void* addr = ResolveModuleExport("xboxkrnl.exe", kTargets[i].ordinal);
        if (!addr || !ValidateTarget(reinterpret_cast<u32>(addr), kTargets[i].name,
                                     conflictOut, conflictCap))
            return false;
    }
    return true;
}

bool UsbEnetHooks_Install(char* conflictOut, size_t conflictCap) {
    if (g_hooksInstalled) return true;
    SetConflict(conflictOut, conflictCap, "");
    if (!UsbEnetHooks_ValidateKernelTargets(conflictOut, conflictCap)) return false;

    struct Def { const char* name; u32 ordinal; void* detour; void* stub; };
    static const Def kDefs[10] = {
        { "NicSetUnicastAddress", 513u, (void*)&NicSetUnicastAddress_Hook, (void*)&Stub_Enet0 },
        { "NicAttach", 514u, (void*)&NicAttach_Hook, (void*)&Stub_Enet1 },
        { "NicDetach", 515u, (void*)&NicDetach_Hook, (void*)&Stub_Enet2 },
        { "NicXmit", 516u, (void*)&NicXmit_Hook, (void*)&Stub_Enet3 },
        { "NicUpdateMcastMembership", 517u, (void*)&NicUpdateMcastMembership_Hook, (void*)&Stub_Enet4 },
        { "NicFlushXmitQueue", 518u, (void*)&NicFlushXmitQueue_Hook, (void*)&Stub_Enet5 },
        { "NicGetLinkState", 520u, (void*)&NicGetLinkState_Hook, (void*)&Stub_Enet6 },
        { "NicGetStats", 521u, (void*)&NicGetStats_Hook, (void*)&Stub_Enet7 },
        { "NicGetOpt", 522u, (void*)&NicGetOpt_Hook, (void*)&Stub_Enet8 },
        { "NicSetOpt", 523u, (void*)&NicSetOpt_Hook, (void*)&Stub_Enet9 }
    };

    memset(g_slots, 0, sizeof(g_slots));
    for (int i = 0; i < 10; ++i) {
        g_slots[i].name = kDefs[i].name;
        g_slots[i].ordinal = kDefs[i].ordinal;
        g_slots[i].detour = kDefs[i].detour;
        g_slots[i].stub = kDefs[i].stub;
    }

    for (int i = 0; i < 10; ++i) {
        void* target = ResolveModuleExport("xboxkrnl.exe", kDefs[i].ordinal);
        if (!target) {
            SetConflict(conflictOut, conflictCap, kDefs[i].name);
            for (int j = i - 1; j >= 0; --j) RestoreSlot(j);
            return false;
        }
        if (!NicArbiter_HookPoint(target, kDefs[i].detour, kDefs[i].stub, 32u,
                                      g_slots[i].record)) {
            SetConflict(conflictOut, conflictCap, kDefs[i].name);
            for (int j = i - 1; j >= 0; --j) RestoreSlot(j);
            return false;
        }
        g_slots[i].active = true;
    }

    // Los hooks quedan instalados en modo pasivo (reenvio exacto al original).
    // NicInterfaceFlags y la interfaz USB Ethernet NO se activan hasta que el
    // hilo pasivo acople el adaptador y el chipset este listo.
    g_originalFlags = *reinterpret_cast<volatile const u32*>(kKernelNicFlags17559);
    g_flagsPatched = false;
    InterlockedExchange(&g_hookFault, 0);
    InterlockedExchange(&g_traceAttachPending, 0);
    InterlockedExchange(&g_traceLinkPending, 0);
    InterlockedExchange(&g_hooksInstalled, 1);
    InterlockedExchange(&g_hooksActive, 0);
    __lwsync();
    LogInfo("[ENET] Hooks NIC instalados (10) en modo pasivo; NicInterfaceFlags 0x%08X sin parchear hasta adaptador listo.",
            g_originalFlags);
    return true;
}

bool UsbEnetHooks_ActivateInterface() {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return false;
    if (CloudWindowActive(&g_cloudOfflineEndMs)) return false;
    if (!g_hooksInstalled || !UsbEnet_IsReadyForUsb() || UsbEnet_IsRemoving() ||
        g_UsbEnet.DeviceAttached == 0 || g_UsbEnet.DeviceNode == NULL || g_UsbEnetChipset == NULL ||
        !g_UsbEnetChipset->IsReady(&g_UsbEnet)) return false;
    if (g_hooksActive) return true;
    if (!IsMemoryAddressValid(reinterpret_cast<void*>(kKernelNicFlags17559))) return false;

    const u32 cur = *reinterpret_cast<volatile const u32*>(kKernelNicFlags17559);
    if ((cur & kNicInterfaceUsbEnet) != 0u) {
        LogError("[ENET] NicInterfaceFlags ya tenia bit USB Ethernet (0x%08X); no se activa interfaz.", cur);
        return false;
    }
    if (!NicArbiter_Acquire(NIC_OWNER_ENET)) return false;
    g_originalFlags = cur;
    __lwsync();
    InterlockedExchange(&g_hooksActive, 1);
    __lwsync();
    const u32 activeFlags = UsbEnetLifecyclePolicy::ApplyNicInterfaceFlags(g_originalFlags);
    *reinterpret_cast<volatile u32*>(kKernelNicFlags17559) = activeFlags;
    __lwsync();
    g_flagsPatched = true;
    LogInfo("[ENET] Interfaz NIC USB Ethernet activada (NicInterfaceFlags 0x%08X -> 0x%08X).",
            g_originalFlags, activeFlags);
    return true;
}

void UsbEnetHooks_DeactivateInterface() {
    const bool wasActive = g_hooksActive != 0;
    InterlockedExchange(&g_hooksActive, 0);
    __lwsync();
    UnpatchFlags();
    NicArbiter_Release(NIC_OWNER_ENET);
    InterlockedExchange(&g_traceLastAttach, -1);
    InterlockedExchange(&g_traceLastLink, -1);
    if (wasActive && KeGetCurrentIrql() == PASSIVE_LEVEL) {
        LogInfo("[ENET] Interfaz NIC USB Ethernet desactivada (hooks en modo pasivo, flags restauradas).");
    }
}

void UsbEnetHooks_Remove() {
    InterlockedExchange(&g_hooksActive, 0);
    __lwsync();
    UnpatchFlags();
    NicArbiter_Release(NIC_OWNER_ENET);
    for (int i = 9; i >= 0; --i) RestoreSlot(i);
    InterlockedExchange(&g_hooksInstalled, 0);
    InterlockedExchange(&g_hookFault, 0);
    InterlockedExchange(&g_traceAttachPending, 0);
    InterlockedExchange(&g_traceLinkPending, 0);
    InterlockedExchange(&g_traceLastAttach, -1);
    InterlockedExchange(&g_traceLastLink, -1);
}

bool UsbEnetHooks_VerifyAndDegrade(char* conflictOut, size_t conflictCap) {
    if (!g_hooksInstalled) return true;
    for (int i = 0; i < 10; ++i) {
        if (!g_slots[i].active) continue;
        u32 w[4] = {0, 0, 0, 0};
        if (!ReadHookWords(reinterpret_cast<u32>(g_slots[i].record.targetAddress), w) ||
            !UsbEnetLogic_IsJump16To(w, reinterpret_cast<u32>(
                NicArbiter_EntryDetour(g_slots[i].record.targetAddress, g_slots[i].detour)))) {
            SetConflict(conflictOut, conflictCap, g_slots[i].name);
            LogError("[ENET] Verificacion pasiva: hook %s sobrescrito por otro plugin; desactivando interfaz USB Ethernet en modo pasivo seguro.",
                     g_slots[i].name);
            // No desparchear en caliente los trampolines (otro plugin como GodStixTools
            // o NexusLink puede encadenar hacia nosotros): degradar a passthrough seguro.
            UsbEnetHooks_DeactivateInterface();
            return false;
        }
    }
    return true;
}

void UsbEnetHooks_YieldIfAsked() {
    if (NicArbiter_MayRun(NIC_OWNER_ENET) || g_hooksActive == 0) return;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    // Soltar a los usuarios antes de devolver el turno: el Wi-Fi los adopta.
    InterlockedExchange(&g_hooksActive, 0);
    __lwsync();
    CNicUser* users[16];
    const DWORD count = g_UsbEnet.SnapshotUsers(users, ARRAYSIZE(users));
    __try {
        UsbEnetFlushXmitCompletions();
        for (DWORD i = 0; i < count; ++i) {
            if (g_UsbEnet.ForgetUser(users[i]) && IsPlausibleNicUser(users[i])) {
                users[i]->AttachInfo.DeviceFlags &= ~kNicInterfaceUsbEnet;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
    UsbEnetHooks_DeactivateInterface();
    LogInfo("[ENET] USB Ethernet cede la red al Wi-Fi (%u usuario(s) soltado(s)).",
            static_cast<unsigned>(count));
}

bool UsbEnetHooks_IsInstalled() {
    return g_hooksInstalled != 0;
}

bool UsbEnetHooks_IsInterfaceActive() {
    return g_hooksActive != 0;
}

bool UsbEnetHooks_ConsumeFault() {
    return InterlockedExchange(&g_hookFault, 0) != 0;
}

void UsbEnetHooks_AttachExistingUsers() {
    if (g_hooksInstalled == 0 || g_hooksActive == 0) return;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    if (!UsbEnetInterfaceReady()) return;
    __try {
        AttachExistingRetailTitleUser();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        MarkHookFault();
    }
}

void UsbEnetHooks_SetCloudSession(bool active) {
    InterlockedExchange(&g_cloudSession, active ? 1 : 0);
}

void UsbEnetHooks_SetCloudDetach(bool syncDetach, bool safe) {
    InterlockedExchange(&g_cloudSyncDetach, syncDetach ? 1 : 0);
    InterlockedExchange(&g_cloudSafe, safe ? 1 : 0);
}

unsigned int UsbEnetHooks_DetachBusyMs() {
    const LONG since = InterlockedCompareExchange(&g_detachSinceMs, 0, 0);
    return since != 0 ? AnyLink_NowMs() - static_cast<DWORD>(since) + 1u : 0u;
}

unsigned int UsbEnetHooks_UserCount() {
    if (g_hooksInstalled == 0) return 0u;
    CNicUser* users[16];
    return static_cast<unsigned int>(g_UsbEnet.SnapshotUsers(users, ARRAYSIZE(users)));
}

unsigned int UsbEnetHooks_CloudExit(unsigned int holdMs, bool takeOffline) {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL || g_hooksInstalled == 0) return 0u;
    OpenCloudWindow(&g_cloudHoldEndMs, holdMs);
    if (takeOffline) OpenCloudWindow(&g_cloudOfflineEndMs, holdMs);

    CNicUser* users[16];
    const DWORD count = g_UsbEnet.SnapshotUsers(users, ARRAYSIZE(users));
    unsigned int released = 0u;
    for (DWORD i = 0; i < count; ++i) {
        CNicUser* user = users[i];
        __try {
            const bool readable = user != NULL && MmIsAddressValid(user) != FALSE &&
                MmIsAddressValid(reinterpret_cast<PBYTE>(user) + sizeof(CNicUser) - 1) != FALSE;
            if (CloudExitFix_ShouldForgetNicUser(readable, readable ? NicUserFilter(user) : 0u) &&
                g_UsbEnet.ForgetUser(user)) {
                if (readable) user->AttachInfo.DeviceFlags &= ~kNicInterfaceUsbEnet;
                ++released;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            MarkHookFault();
        }
    }
    if (takeOffline) UsbEnetHooks_DeactivateInterface();
    LogInfo("[CLOUD-BC] ENET: %u de %u usuario(s) XNet soltado(s)%s.",
            released, static_cast<unsigned>(count),
            takeOffline ? "; interfaz USB Ethernet fuera de linea temporalmente" : "");
    return released;
}

bool UsbEnetHooks_CloudOfflineActive() {
    return CloudWindowActive(&g_cloudOfflineEndMs);
}

void UsbEnetHooks_SetCloudQuiet(unsigned int ms) {
    OpenCloudWindow(&g_cloudQuietEndMs, ms);
}

bool UsbEnetHooks_CloudQuietActive() {
    return CloudWindowActive(&g_cloudQuietEndMs);
}

void UsbEnetHooks_DrainTrace() {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    if (InterlockedExchange(&g_traceAttachPending, 0) != 0) {
        const LONG flags = InterlockedCompareExchange(&g_traceAttachFlags, 0, 0);
        if (flags != InterlockedCompareExchange(&g_traceLastAttach, 0, 0)) {
            InterlockedExchange(&g_traceLastAttach, flags);
            LogInfo("[ENET] NicAttach observado: DeviceFlags=0x%08X.", static_cast<unsigned>(flags));
        }
    }
    if (InterlockedExchange(&g_traceLinkPending, 0) != 0) {
        const LONG flags = InterlockedCompareExchange(&g_traceLinkFlags, 0, 0);
        if (flags != InterlockedCompareExchange(&g_traceLastLink, 0, 0)) {
            InterlockedExchange(&g_traceLastLink, flags);
            LogInfo("[ENET] NicGetLinkState observado: DeviceFlags=0x%08X.", static_cast<unsigned>(flags));
        }
    }
}
