// AnyLink 360 Fase E2 - puente de integracion USB Ethernet.
// Motor portado de NetUsb360 (marcusisdahl, GPL-2.0) y CUsbEnet (proferabg,
// GPL-2.0): https://github.com/marcusisdahl/NetUsb360 y
// https://github.com/proferabg/CUsbEnet. Licencia en src/usb_enet/LICENSE_GPL-2.0.txt.
#include "anylink_ipc.h"
#include "anylink_time.h"
#include "usb_enet.h"
#include "usb_enet/stdafx.h"
#include "usb_enet/UsbEnetChipset.h"
#include "usb_enet/EnetInitDiag.h"
#include "usb_enet_hooks.h"
#include "clock_sync.h"
#include "nic_arbiter.h"
#include "usb_enet_logic.h"
#include "dev_restart.h"
#include "usb_bt_driver.h"
#include "bt_boot_guard.h"
#include "usb_cold_owner_policy.h"
#include "voice_sync.h"
#include "health.h"
#include "logger.h"
#include "xbox_hooks.h"
#include "compat.h"
#include "config_store.h"

// Serializador DPC USBD (definido en usb_bt_driver.cpp) para leer descriptores
// HW por EP0 de forma segura en nodos no reclamados sin competir con BT/HID.
bool UsbdDpc_QueueAsync(void* dev, void* trb);
void UsbdDpc_CancelAsync(void* trb);
void UsbdDpc_CloseEndpoint(void* dev, void* trb, bool isDefault);
void UsbdDpc_DrainFromDpc();

// Diagnostico compartido AddDevice/Init Ethernet (declarado en EnetInitDiag.h).
extern "C" {
volatile long g_enetDiagAddStage = 0;
volatile long g_enetDiagAddStatus = 0;
volatile long g_enetDiagAddCompleteReturned = 0;
volatile long g_enetDiagOpenDefaultStatus = 0;
volatile long g_enetDiagOpenInterruptStatus = 0;
volatile long g_enetDiagOpenReceiveStatus = 0;
volatile long g_enetDiagOpenTransmitStatus = 0;
volatile long g_enetDiagInitStep = 0;
volatile long g_enetDiagInitResult = 0;
}

void UsbEnetCompat_UpdateTick();
static void EnetColdTickPassive();

namespace {
volatile LONG g_enetBootEnabled = 0;
volatile LONG g_enetConfigured = 0;
volatile LONG g_enetRuntimeActive = 0;
volatile LONG g_enetState = ANYLINK_ENET_DISABLED;
volatile LONG g_enetPending = 0;
volatile LONG g_enetActiveVid = 0;
volatile LONG g_enetActivePid = 0;
volatile LONG g_enetActiveBcd = 0;
volatile LONG g_enetPendingNeedsCfgSwitch = 0;
volatile LONG g_enetPendingNumConfigs = 0;
volatile LONG g_enetActiveNeedsCfgSwitch = 0;
volatile LONG g_enetActiveNumConfigs = 0;
volatile LONG g_enetLastError = 0;
volatile LONG g_enetActiveNode = 0;
const void* g_enetDriverObject = NULL; // publicado con AddReq
const void* g_enetSharedDriverObject = NULL; // driver USBD compartido (solo diagnostico)
char g_enetConflict[32] = "";
char g_enetChipName[32] = "";
volatile LONG g_enetUsbdRegistered = 0;

// Peticiones DPC/USBD -> worker pasivo. En PPC32 un puntero cabe en LONG.
volatile LONG g_enetAddReq = 0;
volatile LONG g_enetRemoveReq = 0;
volatile LONG g_enetWorkerStop = 0;
HANDLE g_enetWorkerThread = NULL;
volatile LONG g_enetEngineInited = 0;
volatile LONG g_enetAdded = 0;
volatile LONG g_enetAttachMs = 0;
volatile LONG g_enetLastStageLogged = -1;
volatile LONG g_enetLastStageLogMs = 0;
volatile LONG g_enetLastLinkLogged = -1;
volatile LONG g_enetNotReadyLogged = 0;
volatile LONG g_enetMatchTracePending = 0;
volatile LONG g_enetMatchTraceVid = 0;
volatile LONG g_enetMatchTracePid = 0;
volatile LONG g_enetMatchRejectPending = 0;
volatile LONG g_enetMatchRejectReason = 0;
volatile LONG g_enetMatchRejectVid = 0;
volatile LONG g_enetMatchRejectPid = 0;
volatile LONG g_enetMatchRejectMask = 0; // evita spam: bit por motivo
// Gating de arranque en frio: todo el trabajo del motor (DriverEntry,
// AddDevice, chipset, control USB) y la activacion de NicInterfaceFlags quedan
// retenidos hasta superar el boot guard + margen, sin tocar el logo de Xbox.
volatile LONG g_enetColdStarted = 0;
volatile LONG g_enetBootWaitLogged = 0;
volatile LONG g_enetColdReleaseLogged = 0;
volatile LONG g_enetColdScanDone = 0;
volatile LONG g_enetAddDuringGuard = 0;
volatile LONG g_enetColdActive = 0;
volatile LONG g_enetColdLastEndMs = 0;
DWORD g_enetGuardReleaseMs = 0;
DWORD g_enetColdEligibleMs = 0;
u32 g_enetColdLateRechecks = 0u;
DWORD g_enetColdNextRecheckMs = 0u;
bool g_enetColdUnrecLogged = false;
volatile LONG g_enetStage0DiagLogged = 0;

// KDPC.TargetNumber=3 selecciona CPU 2 (se codifica como CPU + 1).
static const DWORD kEnetUsbdProcessor = 2;

// Estado persistente de la sonda quirurgica [ENET-COLD]: un unico candidato
// allowlist (hub/puerto) y hasta 3 intentos totales espaciados 2.5 s.
struct EnetColdProbeState {
    bool    haveCandidate;
    bool    hwVerified;
    bool    usedCacheFallback;
    bool    isCompositeParent;
    u32     validChildren;
    void*   hub;
    void*   rootHub;
    void*   node;
    u32     ctrl;
    u32     port;
    u32     path[4];
    int     depth;
    u16     vid;
    u16     pid;
    u16     bcd;
    u32     attempts;
    u32     nextRetryMs;
};
EnetColdProbeState g_enetColdProbe = {0};

void SetState(LONG st) { InterlockedExchange(&g_enetState, st); }

static LONG NodeKey(const void* node) {
    return static_cast<LONG>(reinterpret_cast<size_t>(node));
}

static void* ActiveNode() {
    return reinterpret_cast<void*>(static_cast<size_t>(
        InterlockedCompareExchange(&g_enetActiveNode, 0, 0)));
}

bool PlausibleCode(u32 addr) {
    if (addr < 0x80000000u || addr >= 0xA0000000u) return false;
    if (!IsMemoryAddressValid(reinterpret_cast<void*>(addr))) return false;
    const u32 w = *reinterpret_cast<volatile const u32*>(addr);
    return w != 0u && w != 0xFFFFFFFFu;
}

bool ValidateKernelHelpers() {
    // Auxiliares internos de 17559 que usa el motor CNicBase (mismas direcciones
    // que NetUsb360/CUsbEnet para retail 17559). Se valida que existan y que
    // el slot de MAC del titulo sea accesible antes de tocar nada.
    static const u32 kHelpers[] = {
        0x800D5B00u, // NicBaseInitialize
        0x800D5B60u, // NicBaseShutdown
        0x800D5AD8u, // NicBaseTimerStart
        0x800D1FB8u, // NicBaseAddInternalStats
        0x800D5B98u  // NicBaseIsSubscribedMcastAddr
    };
    for (unsigned i = 0; i < sizeof(kHelpers) / sizeof(kHelpers[0]); ++i) {
        if (!PlausibleCode(kHelpers[i])) return false;
    }
    if (!IsMemoryAddressValid(reinterpret_cast<void*>(0x801864C4u))) return false;
    return true;
}

void SetConflictText(const char* s) {
    _snprintf(g_enetConflict, sizeof(g_enetConflict) - 1u, "%s", s ? s : "");
    g_enetConflict[sizeof(g_enetConflict) - 1u] = '\0';
}

void SetChipText(const char* s) {
    _snprintf(g_enetChipName, sizeof(g_enetChipName) - 1u, "%s", s ? s : "");
    g_enetChipName[sizeof(g_enetChipName) - 1u] = '\0';
}

inline u16 HostReadU16LE(const u8* p) {
    return static_cast<u16>(p[0] | (static_cast<u16>(p[1]) << 8));
}

inline WORD EnetSwapU16(u16 v) {
    return static_cast<WORD>((v >> 8) | (v << 8));
}

// ---------------------------------------------------------------------------
// [ENET-COLD] Sonda pasiva RootHub -> PortNode -> ownership -> HW EP0 desc.
// Sin candidato termina en una pasada y cero resets. Los reintentos solo tocan
// el puerto verificado de la allowlist, sin rescan global.
// ---------------------------------------------------------------------------
typedef const unsigned char* (*EnetColdGetDevDescFn)(void* devNode);
typedef void* (*EnetColdGetRootHubFn)(u32 controllerIndex);
typedef void* (*EnetColdGetPortNodeFn)(void* hubNode, u32 portIndex);
typedef NTSTATUS (*EnetColdOpenDefaultEpFn)(PUSBD_DEVICE_NODE devNode, PVOID* outEp);
typedef NTSTATUS (__fastcall *EnetColdResetFn)(PUSBD_DEVICE_NODE node);
typedef VOID (__fastcall *EnetColdReportConnectFn)(PUSBD_DEVICE_NODE hub, DWORD port);

struct EnetColdUsbdApi {
    bool attempted;
    bool resolved;
    EnetColdGetRootHubFn getRootHub;
    EnetColdGetPortNodeFn getPortNode;
    EnetColdGetDevDescFn  getDesc;
    EnetColdOpenDefaultEpFn openDefaultEp;
    EnetColdResetFn reset;
    EnetColdReportConnectFn reportConnect;
};

static EnetColdUsbdApi g_enetColdUsbd = {0};

static bool ResolveEnetColdUsbd() {
    if (g_enetColdUsbd.resolved) return true;
    if (g_enetColdUsbd.attempted) return false;
    g_enetColdUsbd.attempted = true;
    void* pRoot = ResolveModuleExport("xboxkrnl.exe", 880u);
    void* pPort = ResolveModuleExport("xboxkrnl.exe", 881u);
    void* pDesc = ResolveModuleExport("xboxkrnl.exe", 759u);
    void* pOpenEp = ResolveModuleExport("xboxkrnl.exe", 746u);
    void* pReset = ResolveModuleExport("xboxkrnl.exe", 758u);
    if (!pRoot || !pPort || !pDesc || !pOpenEp || !pReset ||
        !IsMemoryAddressValid(pRoot) || !IsMemoryAddressValid(pPort) ||
        !IsMemoryAddressValid(pDesc) || !IsMemoryAddressValid(pOpenEp) ||
        !IsMemoryAddressValid(pReset)) {
        LogError("[ENET-COLD] Exports USBD no disponibles; sonda omitida (0 resets).");
        return false;
    }
    g_enetColdUsbd.getRootHub = reinterpret_cast<EnetColdGetRootHubFn>(pRoot);
    g_enetColdUsbd.getPortNode = reinterpret_cast<EnetColdGetPortNodeFn>(pPort);
    g_enetColdUsbd.getDesc = reinterpret_cast<EnetColdGetDevDescFn>(pDesc);
    g_enetColdUsbd.openDefaultEp = reinterpret_cast<EnetColdOpenDefaultEpFn>(pOpenEp);
    g_enetColdUsbd.reset = reinterpret_cast<EnetColdResetFn>(pReset);
    // NetUsb360: ReportDeviceConnect(hub, port) devuelve void. Verificar su
    // prologo retail 17559 (X360Remap) y el CPU configurado de USBD.
    const u32 reportAddr = 0x800D7D20u;
    const volatile u32* reportCode = reinterpret_cast<const volatile u32*>(reportAddr);
    if (IsMemoryAddressValid(reinterpret_cast<const void*>(reportAddr)) &&
        IsMemoryAddressValid(reinterpret_cast<const void*>(reportAddr + 12u)) &&
        reportCode[0] == 0x7D8802A6u && reportCode[1] == 0x9181FFF8u &&
        reportCode[2] == 0xFBE1FFF0u && reportCode[3] == 0x9421FFA0u &&
        PlausibleCode(0x800D6184u) &&
        IsMemoryAddressValid(reinterpret_cast<const void*>(0x800D618Cu)) &&
        IsMemoryAddressValid(reinterpret_cast<const void*>(0x801721D3u)) &&
        *reinterpret_cast<volatile const u32*>(0x800D6184u) == 0x3D60801Bu &&
        *reinterpret_cast<volatile const u32*>(0x800D618Cu) == 0x3BCB8048u &&
        *reinterpret_cast<volatile const u8*>(0x801721D3u) == kEnetUsbdProcessor + 1u) {
        g_enetColdUsbd.reportConnect = reinterpret_cast<EnetColdReportConnectFn>(reportAddr);
    }
    g_enetColdUsbd.resolved = true;
    return true;
}

// Valida dinamicamente UsbdInterfaceLevelDriverObject (0x801721EC en retail
// 17559): objeto estatico de USBD que divide dispositivos bDeviceClass==0x00
// en nodos hijos por interfaz. Falla cerrado (NULL) si no pasa la validacion.
static const void* ResolveInterfaceLevelDriverObject() {
    static bool s_checked = false;
    static const void* s_obj = NULL;
    if (s_checked) return s_obj;
    s_checked = true;
    const u32 addr = 0x801721ECu;
    __try {
        if (!IsMemoryAddressValid(reinterpret_cast<const void*>(addr)) ||
            !IsMemoryAddressValid(reinterpret_cast<const void*>(addr + sizeof(USBD_DRIVER_OBJECT) - 1u))) {
            return NULL;
        }
        const USBD_DRIVER_OBJECT* drv = reinterpret_cast<const USBD_DRIVER_OBJECT*>(addr);
        const u32 addFn = reinterpret_cast<u32>(drv->AddDevice);
        const u32 remFn = reinterpret_cast<u32>(drv->RemoveDevice);
        if (addFn >= 0x800D0000u && addFn < 0x80170000u &&
            remFn >= 0x800D0000u && remFn < 0x80170000u &&
            addFn != remFn &&
            PlausibleCode(addFn) && PlausibleCode(remFn)) {
            s_obj = drv;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s_obj = NULL;
    }
    return s_obj;
}

struct EnetNodeOwnership {
    bool  readable;
    bool  parentNull;
    bool  parentIsIfaceDrv;
    u32   validChildren;
    u32   claimedChildren;
    void* drv;
    void* ext;
    u8    loc;
    u8    type;
    u8    parentIdx;
    u8    childIdx;
    u8    sibIdx;
};

// Inspecciona en solo lectura la propiedad de un USBD_DEVICE_NODE y, si su
// DriverObject es UsbdInterfaceLevelDriverObject, recorre sus hijos de interfaz
// en el pool del controlador (deducido universalmente desde hubNode y
// parent->ParentNodeIndex para funcionar en c=0..3 y detras de hubs).
static void EnetColdInspectNodeOwnership(void* hubNode, void* parentNode,
                                         EnetNodeOwnership& out) {
    memset(&out, 0, sizeof(out));
    out.parentIdx = 0xFFu;
    out.childIdx = 0xFFu;
    out.sibIdx = 0xFFu;
    if (!hubNode || !parentNode) return;
    __try {
        if (!IsMemoryAddressValid(parentNode) ||
            !IsMemoryAddressValid(reinterpret_cast<const u8*>(parentNode) + sizeof(USBD_DEVICE_NODE) - 1u)) {
            return;
        }
        const USBD_DEVICE_NODE* dev = static_cast<const USBD_DEVICE_NODE*>(parentNode);
        out.drv = dev->DriverObject;
        out.ext = dev->DeviceExtension;
        out.loc = dev->LocationFlags;
        out.type = dev->TypeEnumerationFlags;
        out.parentIdx = dev->ParentNodeIndex;
        out.childIdx = dev->FirstChildNodeIndex;
        out.sibIdx = dev->NextSiblingNodeIndex;
        out.readable = true;
        out.parentNull = (out.drv == NULL);

        const void* ifaceDrv = ResolveInterfaceLevelDriverObject();
        out.parentIsIfaceDrv = (ifaceDrv != NULL && out.drv == ifaceDrv);
        if (!out.parentIsIfaceDrv) {
            return;
        }
        // Deducir base real del pool USBD del controlador actual:
        // hubNode esta en poolBase + out.parentIdx * sizeof(USBD_DEVICE_NODE).
        if (out.parentIdx >= 64u || out.childIdx == 0xFFu) {
            return;
        }
        const u8* hubBytes = static_cast<const u8*>(hubNode);
        const size_t hubOffset = static_cast<size_t>(out.parentIdx) * sizeof(USBD_DEVICE_NODE);
        if (reinterpret_cast<size_t>(hubBytes) <= hubOffset) return;
        const u8* poolBase = hubBytes - hubOffset;
        const u8* parentBytes = static_cast<const u8*>(parentNode);
        if (parentBytes <= poolBase) return;
        const size_t parentDiff = static_cast<size_t>(parentBytes - poolBase);
        if ((parentDiff % sizeof(USBD_DEVICE_NODE)) != 0u) return;
        const u32 myIdx = static_cast<u32>(parentDiff / sizeof(USBD_DEVICE_NODE));
        if (myIdx == 0u || myIdx >= 64u) return;

        unsigned __int64 visitedMask = 0ULL;
        u8 cIdx = out.childIdx;
        for (int step = 0; step < 16 && cIdx != 0xFFu; ++step) {
            if (cIdx >= 64u) {
                out.validChildren = 0u;
                out.claimedChildren = 1u;
                return;
            }
            const unsigned __int64 bit = (1ULL << cIdx);
            if ((visitedMask & bit) != 0ULL) {
                out.validChildren = 0u;
                out.claimedChildren = 1u;
                return;
            }
            visitedMask |= bit;
            const u8* childAddr = poolBase + static_cast<size_t>(cIdx) * sizeof(USBD_DEVICE_NODE);
            if (!IsMemoryAddressValid(childAddr) ||
                !IsMemoryAddressValid(childAddr + sizeof(USBD_DEVICE_NODE) - 1u)) {
                out.validChildren = 0u;
                out.claimedChildren = 1u;
                return;
            }
            const USBD_DEVICE_NODE* child = reinterpret_cast<const USBD_DEVICE_NODE*>(childAddr);
            if (child->ParentNodeIndex != static_cast<u8>(myIdx)) {
                out.validChildren = 0u;
                out.claimedChildren = 1u;
                return;
            }
            ++out.validChildren;
            if (child->DriverObject != NULL) {
                ++out.claimedChildren;
            }
            cIdx = child->NextSiblingNodeIndex;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out.readable = false;
        out.validChildren = 0u;
        out.claimedChildren = 1u;
    }
}

// Estado aislado para lectura HW EP0 de descriptores en nodos NO reclamados.
// Se ejecuta solo en PASSIVE_LEVEL, serializado via DPC USBD y siempre cierra EP0.
__declspec(align(128)) static USBD_CONTROL_REQUEST g_enetColdCtrlReq;
__declspec(align(128)) static USBD_ASYNC_REQUEST   g_enetColdCloseReq;
__declspec(align(128)) static u8                   g_enetColdDescBuf[256];
static volatile LONG g_enetColdCtrlPending = 0;
static volatile LONG g_enetColdCtrlStatus  = 0;
static volatile LONG g_enetColdCloseDone   = 0;

static VOID __fastcall OnEnetColdCtrlComplete(PVOID /*Request*/, NTSTATUS Status) {
    InterlockedExchange(&g_enetColdCtrlStatus, static_cast<LONG>(Status));
    InterlockedExchange(&g_enetColdCtrlPending, 0);
    UsbdDpc_DrainFromDpc();
}

static VOID __fastcall OnEnetColdCloseComplete(PVOID /*Request*/, NTSTATUS /*Status*/) {
    InterlockedExchange(&g_enetColdCloseDone, 1);
    UsbdDpc_DrainFromDpc();
}

static bool EnetColdControlGetDescriptor(void* devNode, PVOID epHandle, u16 wValue,
                                         u8* buf, u16 len, DWORD timeoutMs) {
    if (!devNode || !epHandle || !buf || len < 8u) return false;
    if (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0) return false;

    memset(&g_enetColdCtrlReq, 0, sizeof(g_enetColdCtrlReq));
    memset(buf, 0, len);
    g_enetColdCtrlReq.Transfer.Request.Context           = epHandle;
    g_enetColdCtrlReq.Transfer.Request.CompletionRoutine = OnEnetColdCtrlComplete;
    g_enetColdCtrlReq.Transfer.Request.EndpointHandle    = epHandle;
    g_enetColdCtrlReq.Transfer.Request.TransferFlags     = 1u; // short packet OK
    g_enetColdCtrlReq.Transfer.Buffer                    = buf;
    g_enetColdCtrlReq.Transfer.BufferLength              = len;
    g_enetColdCtrlReq.Setup.RequestType                  = 0x80u; // Dev->Host | Std | Device
    g_enetColdCtrlReq.Setup.Request                      = 0x06u; // GET_DESCRIPTOR
    g_enetColdCtrlReq.Setup.Value                        = EnetSwapU16(wValue);
    g_enetColdCtrlReq.Setup.Index                        = 0u;
    g_enetColdCtrlReq.Setup.Length                       = EnetSwapU16(len);

    InterlockedExchange(&g_enetColdCtrlStatus, static_cast<LONG>(STATUS_UNSUCCESSFUL));
    InterlockedExchange(&g_enetColdCtrlPending, 1);
    if (!UsbdDpc_QueueAsync(devNode, &g_enetColdCtrlReq)) {
        InterlockedExchange(&g_enetColdCtrlPending, 0);
        return false;
    }

    DWORD elapsed = 0u;
    while (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0 && elapsed < timeoutMs) {
        Sleep(5u);
        elapsed += 5u;
    }
    const bool completed = (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) == 0);
    if (!completed) {
        UsbdDpc_CancelAsync(&g_enetColdCtrlReq.Transfer.Request);
        for (DWORD cw = 0u; cw < 250u && InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0; cw += 5u) {
            Sleep(5u);
        }
        return false;
    }
    return InterlockedCompareExchange(&g_enetColdCtrlStatus, 0, 0) == 0;
}

static bool EnetColdReadHardwareDescriptors(void* devNode, u16& vid, u16& pid,
                                            u16& bcd, u8& cls, u8& sub, u8& proto,
                                            bool& outCfgValid,
                                            NTSTATUS* outOpenSt = NULL,
                                            NTSTATUS* outCtrlSt = NULL) {
    outCfgValid = false;
    if (outOpenSt) *outOpenSt = STATUS_UNSUCCESSFUL;
    if (outCtrlSt) *outCtrlSt = STATUS_UNSUCCESSFUL;
    if (!devNode || !g_enetColdUsbd.openDefaultEp) return false;
    if (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0) return false;

    PVOID epHandle = NULL;
    NTSTATUS st = STATUS_UNSUCCESSFUL;
    __try {
        st = g_enetColdUsbd.openDefaultEp(static_cast<PUSBD_DEVICE_NODE>(devNode), &epHandle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = STATUS_UNSUCCESSFUL;
        epHandle = NULL;
    }
    if (outOpenSt) *outOpenSt = st;
    if (!NT_SUCCESS(st) || epHandle == NULL) return false;

    bool devOk = false;
    u8 numConfigs = 1u;
    const bool gotDev = EnetColdControlGetDescriptor(devNode, epHandle, 0x0100u, g_enetColdDescBuf, 18u, 400u);
    if (outCtrlSt) *outCtrlSt = static_cast<NTSTATUS>(InterlockedCompareExchange(&g_enetColdCtrlStatus, 0, 0));
    if (gotDev && g_enetColdDescBuf[0] >= 18u && g_enetColdDescBuf[1] == 0x01u) {
        vid   = HostReadU16LE(g_enetColdDescBuf + 8);
        pid   = HostReadU16LE(g_enetColdDescBuf + 10);
        bcd   = HostReadU16LE(g_enetColdDescBuf + 12);
        cls   = g_enetColdDescBuf[4];
        sub   = g_enetColdDescBuf[5];
        proto = g_enetColdDescBuf[6];
        numConfigs = g_enetColdDescBuf[17];
        devOk = true;
    }

    if (devOk && UsbEnetLogic_IsColdScanCandidate(true, vid, pid, bcd, cls, sub, proto)) {
        const u8 maxCfg = (numConfigs > 4u) ? 4u : ((numConfigs == 0u) ? 1u : numConfigs);
        for (u8 ci = 0u; ci < maxCfg; ++ci) {
            if (EnetColdControlGetDescriptor(devNode, epHandle, static_cast<u16>(0x0200u | ci),
                                             g_enetColdDescBuf, sizeof(g_enetColdDescBuf), 400u)) {
                if (UsbEnetLogic_ValidateConfigDescriptor(
                        g_enetColdDescBuf, static_cast<uint16_t>(sizeof(g_enetColdDescBuf)))) {
                    outCfgValid = true;
                    break;
                }
            }
        }
    }

    memset(&g_enetColdCloseReq, 0, sizeof(g_enetColdCloseReq));
    g_enetColdCloseReq.Context           = epHandle;
    g_enetColdCloseReq.CompletionRoutine = OnEnetColdCloseComplete;
    g_enetColdCloseReq.EndpointHandle    = epHandle;
    g_enetColdCloseReq.TransferFlags     = 1u;
    InterlockedExchange(&g_enetColdCloseDone, 0);
    UsbdDpc_CloseEndpoint(devNode, &g_enetColdCloseReq, true);
    for (DWORD cw = 0u; cw < 400u && InterlockedCompareExchange(&g_enetColdCloseDone, 0, 0) == 0; cw += 5u) {
        Sleep(5u);
    }
    return devOk;
}

static bool EnetControlSetConfiguration(void* devNode, PVOID epHandle, u8 cfgVal, DWORD timeoutMs) {
    if (!devNode || !epHandle || cfgVal == 0u) return false;
    if (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0) return false;

    memset(&g_enetColdCtrlReq, 0, sizeof(g_enetColdCtrlReq));
    g_enetColdCtrlReq.Transfer.Request.Context           = epHandle;
    g_enetColdCtrlReq.Transfer.Request.CompletionRoutine = OnEnetColdCtrlComplete;
    g_enetColdCtrlReq.Transfer.Request.EndpointHandle    = epHandle;
    g_enetColdCtrlReq.Transfer.Request.TransferFlags     = 1u;
    g_enetColdCtrlReq.Transfer.Buffer                    = NULL;
    g_enetColdCtrlReq.Transfer.BufferLength              = 0u;
    g_enetColdCtrlReq.Setup.RequestType                  = 0x00u; // Host->Dev | Std | Device
    g_enetColdCtrlReq.Setup.Request                      = 0x09u; // SET_CONFIGURATION
    g_enetColdCtrlReq.Setup.Value                        = EnetSwapU16(static_cast<u16>(cfgVal));
    g_enetColdCtrlReq.Setup.Index                        = 0u;
    g_enetColdCtrlReq.Setup.Length                       = 0u;

    InterlockedExchange(&g_enetColdCtrlStatus, static_cast<LONG>(STATUS_UNSUCCESSFUL));
    InterlockedExchange(&g_enetColdCtrlPending, 1);
    if (!UsbdDpc_QueueAsync(devNode, &g_enetColdCtrlReq)) {
        InterlockedExchange(&g_enetColdCtrlPending, 0);
        return false;
    }

    DWORD elapsed = 0u;
    while (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0 && elapsed < timeoutMs) {
        Sleep(5u);
        elapsed += 5u;
    }
    const bool completed = (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) == 0);
    if (!completed) {
        UsbdDpc_CancelAsync(&g_enetColdCtrlReq.Transfer.Request);
        for (DWORD cw = 0u; cw < 250u && InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0; cw += 5u) {
            Sleep(5u);
        }
        return false;
    }
    return InterlockedCompareExchange(&g_enetColdCtrlStatus, 0, 0) == 0;
}

static bool EnetProbeVendorConfig(void* devNode, u8 numConfigs, UsbEnetVendorConfigInfo& out) {
    memset(&out, 0, sizeof(out));
    if (!devNode || !ResolveEnetColdUsbd() || !g_enetColdUsbd.openDefaultEp) return false;
    if (InterlockedCompareExchange(&g_enetColdCtrlPending, 0, 0) != 0) return false;

    PVOID epHandle = NULL;
    NTSTATUS st = STATUS_UNSUCCESSFUL;
    __try {
        st = g_enetColdUsbd.openDefaultEp(static_cast<PUSBD_DEVICE_NODE>(devNode), &epHandle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = STATUS_UNSUCCESSFUL;
        epHandle = NULL;
    }
    if (!NT_SUCCESS(st) || epHandle == NULL) return false;

    bool found = false;
    const u8 maxCfg = (numConfigs > 4u) ? 4u : ((numConfigs < 2u) ? 2u : numConfigs);
    for (u8 ci = 0u; ci < maxCfg; ++ci) {
        if (EnetColdControlGetDescriptor(devNode, epHandle, static_cast<u16>(0x0200u | ci),
                                         g_enetColdDescBuf, sizeof(g_enetColdDescBuf), 400u)) {
            if (UsbEnetLogic_ParseVendorConfig(g_enetColdDescBuf,
                                               static_cast<uint16_t>(sizeof(g_enetColdDescBuf)), &out)) {
                found = true;
                break;
            }
        }
    }

    memset(&g_enetColdCloseReq, 0, sizeof(g_enetColdCloseReq));
    g_enetColdCloseReq.Context           = epHandle;
    g_enetColdCloseReq.CompletionRoutine = OnEnetColdCloseComplete;
    g_enetColdCloseReq.EndpointHandle    = epHandle;
    g_enetColdCloseReq.TransferFlags     = 1u;
    InterlockedExchange(&g_enetColdCloseDone, 0);
    UsbdDpc_CloseEndpoint(devNode, &g_enetColdCloseReq, true);
    for (DWORD cw = 0u; cw < 400u && InterlockedCompareExchange(&g_enetColdCloseDone, 0, 0) == 0; cw += 5u) {
        Sleep(5u);
    }
    return found;
}

static BOOLEAN __cdecl EnetApplySetConfigBeforeInit(PUSBD_DEVICE_NODE DeviceNode, PVOID Context) {
    const u8 cfgVal = static_cast<u8>(reinterpret_cast<size_t>(Context) & 0xFFu);
    if (!DeviceNode || cfgVal == 0u || !ResolveEnetColdUsbd() || !g_enetColdUsbd.openDefaultEp) {
        return FALSE;
    }
    PVOID epHandle = NULL;
    NTSTATUS st = STATUS_UNSUCCESSFUL;
    __try {
        st = g_enetColdUsbd.openDefaultEp(DeviceNode, &epHandle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = STATUS_UNSUCCESSFUL;
        epHandle = NULL;
    }
    if (!NT_SUCCESS(st) || epHandle == NULL) {
        LogError("[ENET] Cambio CDC->Vendor: OpenDefaultEndpoint fallo (0x%08X).", static_cast<unsigned>(st));
        return FALSE;
    }
    const bool ok = EnetControlSetConfiguration(DeviceNode, epHandle, cfgVal, 500u);
    memset(&g_enetColdCloseReq, 0, sizeof(g_enetColdCloseReq));
    g_enetColdCloseReq.Context           = epHandle;
    g_enetColdCloseReq.CompletionRoutine = OnEnetColdCloseComplete;
    g_enetColdCloseReq.EndpointHandle    = epHandle;
    g_enetColdCloseReq.TransferFlags     = 1u;
    InterlockedExchange(&g_enetColdCloseDone, 0);
    UsbdDpc_CloseEndpoint(DeviceNode, &g_enetColdCloseReq, true);
    for (DWORD cw = 0u; cw < 400u && InterlockedCompareExchange(&g_enetColdCloseDone, 0, 0) == 0; cw += 5u) {
        Sleep(5u);
    }
    if (!ok) {
        LogError("[ENET] Cambio CDC->Vendor: SET_CONFIGURATION(%u) fallo (st=0x%08X).",
                 static_cast<unsigned>(cfgVal),
                 static_cast<unsigned>(InterlockedCompareExchange(&g_enetColdCtrlStatus, 0, 0)));
        return FALSE;
    }
    Sleep(30u);
    LogInfo("[ENET] Cambio CDC->Vendor completado: SET_CONFIGURATION(%u) OK.",
            static_cast<unsigned>(cfgVal));
    return TRUE;
}

static void EnetColdLogUnrecognizedTableOnce() {
    if (g_enetColdUnrecLogged) return;
    g_enetColdUnrecLogged = true;
    const volatile USBD_UNRECOGNIZED_PORT_ENTRY* entries =
        reinterpret_cast<const volatile USBD_UNRECOGNIZED_PORT_ENTRY*>(0x801A7FA0u);
    const u32 tableEnd = 0x801A7FA0u +
        sizeof(USBD_UNRECOGNIZED_PORT_ENTRY) * USBD_UNRECOGNIZED_PORT_ENTRY_COUNT - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(0x801A7FA0u)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) {
        return;
    }
    unsigned count = 0u;
    __try {
        for (unsigned i = 0u; i < USBD_UNRECOGNIZED_PORT_ENTRY_COUNT; ++i) {
            void* hub = entries[i].HubDeviceNode;
            const u8 mask = entries[i].PortMask;
            if (hub != NULL && mask != 0u) {
                LogInfo("[ENET-COLD] Tabla UnrecognizedPort[%u]: hub=%p mask=0x%02X.",
                        i, hub, static_cast<unsigned>(mask));
                ++count;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (count == 0u) {
        LogInfo("[ENET-COLD] Tabla UnrecognizedPort (0x801A7FA0): 0 entradas activas.");
    }
}

struct EnetColdScanResult {
    bool candidateFound;
    bool hwVerified;
    bool usedCacheFallback;
    bool isCompositeParent;
    u32  validChildren;
    u32  claimedSkippedCount;
    void* hub;
    void* rootHub;
    void* node;
    u16  vid;
    u16  pid;
    u16  bcd;
    u8   cls;
    u8   sub;
    u8   proto;
    u32  ctrl;
    u32  port;
    u32  path[4];
    int  depth;
};

static bool EnetColdNodeIsListedHub(void* node) {
    if (!node) return false;
    const volatile USBD_UNRECOGNIZED_PORT_ENTRY* entries =
        reinterpret_cast<const volatile USBD_UNRECOGNIZED_PORT_ENTRY*>(0x801A7FA0u);
    const u32 tableEnd = 0x801A7FA0u +
        sizeof(USBD_UNRECOGNIZED_PORT_ENTRY) * USBD_UNRECOGNIZED_PORT_ENTRY_COUNT - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(0x801A7FA0u)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) return false;
    __try {
        for (unsigned i = 0; i < USBD_UNRECOGNIZED_PORT_ENTRY_COUNT; ++i) {
            if (entries[i].HubDeviceNode == node && entries[i].PortMask != 0u) {
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

static bool EnetColdPortIsUnrecognized(void* hubNode, u32 port) {
    if (!hubNode || port >= 8u) return false;
    const volatile USBD_UNRECOGNIZED_PORT_ENTRY* entries =
        reinterpret_cast<const volatile USBD_UNRECOGNIZED_PORT_ENTRY*>(0x801A7FA0u);
    const u32 tableEnd = 0x801A7FA0u +
        sizeof(USBD_UNRECOGNIZED_PORT_ENTRY) * USBD_UNRECOGNIZED_PORT_ENTRY_COUNT - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(0x801A7FA0u)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) return false;
    const uint32_t hubKey = static_cast<uint32_t>(NodeKey(hubNode));
    for (unsigned i = 0; i < USBD_UNRECOGNIZED_PORT_ENTRY_COUNT; ++i) {
        if (UsbEnetColdRetryPolicy::IsPortListed(
                hubKey, port,
                static_cast<uint32_t>(NodeKey(entries[i].HubDeviceNode)),
                entries[i].PortMask)) {
            return true;
        }
    }
    return false;
}

static bool EnetReadColdDescriptor(const unsigned char* dd, u16& vid, u16& pid,
                                   u16& bcd, u8& cls, u8& sub, u8& proto) {
    if (!dd) return false;
    __try {
        if (!IsMemoryAddressValid(dd) || !IsMemoryAddressValid(dd + 17)) return false;
        if (dd[0] < 18u || dd[1] != 1u) return false;
        vid = HostReadU16LE(dd + 8);
        pid = HostReadU16LE(dd + 10);
        bcd = HostReadU16LE(dd + 12);
        cls = dd[4];
        sub = dd[5];
        proto = dd[6];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static bool EnetColdAlreadyClaimed() {
    return ActiveNode() != NULL ||
           InterlockedCompareExchange(&g_enetAddReq, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_enetRemoveReq, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_enetPending, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_enetAdded, 0, 0) != 0;
}

static void EnetColdScanHubPorts(void* hubNode, void* rootHub, int depth, u32 ctrlIdx,
                                 u32 curPath[4], EnetColdScanResult& res) {
    if (!hubNode || !g_enetColdUsbd.getPortNode || !g_enetColdUsbd.getDesc ||
        (res.candidateFound && res.hwVerified)) {
        return;
    }
    for (u32 port = 0u; port < 8u && !(res.candidateFound && res.hwVerified); ++port) {
        if (EnetColdAlreadyClaimed()) return;
        curPath[depth] = port;
        void* node = NULL;
        __try {
            node = g_enetColdUsbd.getPortNode(hubNode, port);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            node = NULL;
        }
        if (!node || !IsMemoryAddressValid(node)) continue;

        // Leer descriptor cacheado para detectar hubs (0x09), diagnostico de solo
        // lectura y fallback estrictamente acotado a puertos en UnrecognizedPort.
        const unsigned char* dd = NULL;
        __try {
            dd = g_enetColdUsbd.getDesc(node);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            dd = NULL;
        }
        u16 cachedVid = 0u, cachedPid = 0u, cachedBcd = 0u;
        u8 cachedCls = 0u, cachedSub = 0u, cachedProto = 0u;
        const bool cachedValid = EnetReadColdDescriptor(
            dd, cachedVid, cachedPid, cachedBcd, cachedCls, cachedSub, cachedProto);

        // Los hubs (0x09 o registrados como HubDeviceNode en UnrecognizedPort)
        // solo se atraviesan en lectura hasta profundidad 3; jamas se resetean.
        if (depth < 3 && ((cachedValid && cachedCls == 0x09u) || EnetColdNodeIsListedHub(node))) {
            EnetColdScanHubPorts(node, rootHub, depth + 1, ctrlIdx, curPath, res);
            continue;
        }

        // Verificar propiedad ANTES de tocar EP0: solo se permite inspeccionar
        // por EP0 un nodo sin driver (DriverObject == NULL) o un padre compuesto
        // de USBD (UsbdInterfaceLevelDriverObject) con >= 1 hijo valido y 0
        // hijos reclamados. Jamas abrir EP0 sobre un driver ajeno.
        EnetNodeOwnership own;
        EnetColdInspectNodeOwnership(hubNode, node, own);
        const bool ownEligible = own.readable &&
            UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(
                true, own.parentNull, own.parentIsIfaceDrv,
                own.validChildren, own.claimedChildren);
        if (!ownEligible) {
            if (cachedValid &&
                UsbEnetLogic_IsColdScanCandidate(true, cachedVid, cachedPid, cachedBcd,
                                                 cachedCls, cachedSub, cachedProto)) {
                ++res.claimedSkippedCount;
                const bool inUnrec = EnetColdPortIsUnrecognized(hubNode, port);
                LogInfo("[ENET-COLD] Nodo omitido (driver ajeno o hijo reclamado, EP0 no tocado): "
                        "c=%u p=%u d=%d nodo=%p cacheVID=%04X:%04X drv=%p ext=%p ourDrv=%p "
                        "ifaceDrv=%d children=%u claimed=%u loc=0x%02X type=0x%02X parent=0x%02X child=0x%02X inUnrec=%d.",
                        static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port), depth,
                        node, static_cast<unsigned>(cachedVid), static_cast<unsigned>(cachedPid),
                        own.drv, own.ext, g_enetSharedDriverObject ? g_enetSharedDriverObject : g_enetDriverObject,
                        own.parentIsIfaceDrv ? 1 : 0,
                        static_cast<unsigned>(own.validChildren),
                        static_cast<unsigned>(own.claimedChildren),
                        static_cast<unsigned>(own.loc), static_cast<unsigned>(own.type),
                        static_cast<unsigned>(own.parentIdx), static_cast<unsigned>(own.childIdx),
                        inUnrec ? 1 : 0);
            }
            continue;
        }

        // Nodo verificado 100% sin reclamar: leer descriptores HW reales por EP0
        // (DEVICE 18B + CONFIG 256B). Si EP0 falla sobre un puerto listado por
        // USBD en UnrecognizedPort (0x801A7FA0), aplicar fallback cache acotado
        // exclusivamente a UsbdReportDeviceConnect (nunca UsbdResetDevice).
        const bool inUnrec = EnetColdPortIsUnrecognized(hubNode, port);
        u16 vid = 0u, pid = 0u, bcd = 0u;
        u8 cls = 0u, sub = 0u, proto = 0u;
        bool cfgValid = false;
        NTSTATUS openSt = STATUS_SUCCESS;
        NTSTATUS ctrlSt = STATUS_SUCCESS;
        const bool hwOk = EnetColdReadHardwareDescriptors(
            node, vid, pid, bcd, cls, sub, proto, cfgValid, &openSt, &ctrlSt);
        if (!hwOk) {
            if (!res.candidateFound &&
                UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
                    true, inUnrec, cachedValid,
                    cachedVid, cachedPid, cachedBcd, cachedCls, cachedSub, cachedProto)) {
                if (EnetColdAlreadyClaimed()) return;
                res.candidateFound = true;
                res.hwVerified = false;
                res.usedCacheFallback = true;
                res.isCompositeParent = own.parentIsIfaceDrv;
                res.validChildren = own.validChildren;
                res.hub = hubNode;
                res.rootHub = rootHub;
                res.node = node;
                res.vid = cachedVid;
                res.pid = cachedPid;
                res.bcd = cachedBcd;
                res.cls = cachedCls;
                res.sub = cachedSub;
                res.proto = cachedProto;
                res.ctrl = ctrlIdx;
                res.port = port;
                res.depth = depth;
                memcpy(res.path, curPath, sizeof(res.path));
                LogInfo("[ENET-COLD] Adaptador Ethernet allowlist detectado en UnrecognizedPort "
                        "(c=%u, p=%u, d=%d, hub=%p, nodo=%p, cacheVID=%04X:%04X bcd=%04X cls=%02X/%02X/%02X "
                        "hwEp0=0 open=0x%08lX ctrl=0x%08lX inUnrec=1); candidato guardado solo para UsbdReportDeviceConnect.",
                        static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port), depth,
                        hubNode, node, static_cast<unsigned>(cachedVid), static_cast<unsigned>(cachedPid),
                        static_cast<unsigned>(cachedBcd), static_cast<unsigned>(cachedCls),
                        static_cast<unsigned>(cachedSub), static_cast<unsigned>(cachedProto),
                        static_cast<unsigned long>(openSt), static_cast<unsigned long>(ctrlSt));
            }
            continue;
        }
        if (cls == 0x09u && depth < 3) {
            EnetColdScanHubPorts(node, rootHub, depth + 1, ctrlIdx, curPath, res);
            continue;
        }
        if (!UsbEnetLogic_IsColdScanCandidate(true, vid, pid, bcd, cls, sub, proto) || !cfgValid) {
            continue;
        }
        if (EnetColdAlreadyClaimed()) return;

        res.candidateFound = true;
        res.hwVerified = true;
        res.usedCacheFallback = false;
        res.isCompositeParent = own.parentIsIfaceDrv;
        res.validChildren = own.validChildren;
        res.hub = hubNode;
        res.rootHub = rootHub;
        res.node = node;
        res.vid = vid;
        res.pid = pid;
        res.bcd = bcd;
        res.cls = cls;
        res.sub = sub;
        res.proto = proto;
        res.ctrl = ctrlIdx;
        res.port = port;
        res.depth = depth;
        memcpy(res.path, curPath, sizeof(res.path));
        LogInfo("[ENET-COLD] Adaptador Ethernet allowlist verificado por HW EP0 "
                "(c=%u, p=%u, d=%d, nodo=%p, VID=%04X:%04X bcd=%04X cls=%02X/%02X/%02X "
                "composite=%d children=%u claimed=0 inUnrec=%d); candidato guardado.",
                static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port),
                depth, node, static_cast<unsigned>(vid), static_cast<unsigned>(pid),
                static_cast<unsigned>(bcd), static_cast<unsigned>(cls),
                static_cast<unsigned>(sub), static_cast<unsigned>(proto),
                own.parentIsIfaceDrv ? 1 : 0, static_cast<unsigned>(own.validChildren),
                inUnrec ? 1 : 0);
        return; // candidato HW EP0 definitivo
    }
}

static EnetColdScanResult EnetColdScanPassiveOnce() {
    EnetColdScanResult res;
    memset(&res, 0, sizeof(res));
    if (EnetColdAlreadyClaimed()) {
        return res; // ya acoplado o Match/Add en camino: no tocar nada
    }
    if (!ResolveEnetColdUsbd()) return res;
    EnetColdLogUnrecognizedTableOnce();

    void* seenRoots[4];
    int seenRootCount = 0;
    for (u32 ctrlIdx = 0u; ctrlIdx < 4u && !(res.candidateFound && res.hwVerified); ++ctrlIdx) {
        void* rootHub = NULL;
        __try {
            rootHub = g_enetColdUsbd.getRootHub(ctrlIdx);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            rootHub = NULL;
        }
        if (!rootHub || !IsMemoryAddressValid(rootHub)) continue;
        bool dupRoot = false;
        for (int r = 0; r < seenRootCount; ++r) {
            if (seenRoots[r] == rootHub) { dupRoot = true; break; }
        }
        if (dupRoot) continue;
        if (seenRootCount < 4) seenRoots[seenRootCount++] = rootHub;
        u32 curPath[4] = {0, 0, 0, 0};
        EnetColdScanHubPorts(rootHub, rootHub, 0, ctrlIdx, curPath, res);
    }
    return res;
}

// ---------------------------------------------------------------------------
// Diagnostico detallado AddDevice/Init Ethernet (InitStage=0 y seguimiento).
// ---------------------------------------------------------------------------
static void LogEnetInitDiag(const char* tag) {
    __try {
        LogInfo("[ENET-DIAG] %s: InitStage=%u DeviceAttached=%ld Flags=0x%08X node=%p "
                "devNode=%p DefaultEp=%p RxEp=%p TxEp=%p PhysMem=%p | diag: addStage=%ld "
                "addCompleteSt=0x%08lX addCompleteReturned=%ld ep0St=0x%08lX openIntr=0x%08lX openRx=0x%08lX "
                "openTx=0x%08lX initStep=%ld initResult=%ld",
                tag ? tag : "?",
                static_cast<unsigned>(g_UsbEnet.InitStage),
                static_cast<long>(g_UsbEnet.DeviceAttached),
                static_cast<unsigned>(g_UsbEnet.Flags),
                ActiveNode(),
                reinterpret_cast<void*>(g_UsbEnet.DeviceNode),
                g_UsbEnet.DefaultEndpoint,
                g_UsbEnet.ReceiveEndpoint,
                g_UsbEnet.TransmitEndpoint,
                g_UsbEnet.PhysicalMemory,
                static_cast<long>(g_enetDiagAddStage),
                static_cast<unsigned long>(g_enetDiagAddStatus),
                static_cast<long>(g_enetDiagAddCompleteReturned),
                static_cast<unsigned long>(g_enetDiagOpenDefaultStatus),
                static_cast<unsigned long>(g_enetDiagOpenInterruptStatus),
                static_cast<unsigned long>(g_enetDiagOpenReceiveStatus),
                static_cast<unsigned long>(g_enetDiagOpenTransmitStatus),
                static_cast<long>(g_enetDiagInitStep),
                static_cast<long>(g_enetDiagInitResult));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[ENET-DIAG] %s: excepcion leyendo diagnostico 0x%08X.",
                 tag ? tag : "?", static_cast<unsigned>(GetExceptionCode()));
    }
}

// Revalidacion pasiva acotada (PASSIVE_LEVEL): verifica topologia, propiedad
// sin reclamar (NULL o UsbdInterfaceLevelDriverObject con 0 hijos reclamados)
// y re-lee los descriptores HW reales por EP0 (DEVICE + CONFIG) antes de subir
// a DISPATCH_LEVEL.
static bool EnetColdRevalidatePassive(void*& outResolved, EnetNodeOwnership& outOwn,
                                      bool& outHwVerified, const char** whyOut) {
    outResolved = NULL;
    outHwVerified = false;
    memset(&outOwn, 0, sizeof(outOwn));
    const char* why = "sin candidato";
    bool ok = false;
    if (whyOut) *whyOut = why;
    if (!g_enetColdProbe.haveCandidate || !g_enetColdUsbd.getRootHub ||
        !g_enetColdUsbd.getPortNode) {
        return false;
    }
    do {
        why = "root cambiado";
        void* rootNow = NULL;
        __try { rootNow = g_enetColdUsbd.getRootHub(g_enetColdProbe.ctrl); }
        __except (EXCEPTION_EXECUTE_HANDLER) { rootNow = NULL; }
        if (rootNow != g_enetColdProbe.rootHub || !IsMemoryAddressValid(rootNow)) break;

        why = "hub cambiado";
        void* hub = rootNow;
        for (int level = 0; level < g_enetColdProbe.depth; ++level) {
            __try { hub = g_enetColdUsbd.getPortNode(hub, g_enetColdProbe.path[level]); }
            __except (EXCEPTION_EXECUTE_HANDLER) { hub = NULL; }
            if (!hub || !IsMemoryAddressValid(hub)) break;
        }
        if (!hub || hub != g_enetColdProbe.hub) break;

        why = "nodo desaparecido";
        void* resolved = NULL;
        __try { resolved = g_enetColdUsbd.getPortNode(hub, g_enetColdProbe.port); }
        __except (EXCEPTION_EXECUTE_HANDLER) { resolved = NULL; }
        if (resolved == NULL || !IsMemoryAddressValid(resolved)) break;

        why = "nodo ya reclamado";
        EnetColdInspectNodeOwnership(hub, resolved, outOwn);
        if (!outOwn.readable ||
            !UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(
                true, outOwn.parentNull, outOwn.parentIsIfaceDrv,
                outOwn.validChildren, outOwn.claimedChildren)) {
            break;
        }

        why = "ep0 hw desc fallo";
        u16 vid = 0u, pid = 0u, bcd = 0u;
        u8 cls = 0u, sub = 0u, proto = 0u;
        bool cfgValid = false;
        if (EnetColdReadHardwareDescriptors(resolved, vid, pid, bcd, cls, sub, proto, cfgValid)) {
            if (!cfgValid || bcd != g_enetColdProbe.bcd) {
                why = "descriptor cambiado";
                break;
            }
            why = "politica allowlist";
            if (!UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
                    static_cast<uint32_t>(reinterpret_cast<size_t>(hub)),
                    g_enetColdProbe.port,
                    static_cast<uint32_t>(reinterpret_cast<size_t>(g_enetColdProbe.hub)),
                    g_enetColdProbe.port,
                    true, vid, pid, bcd, cls, sub, proto,
                    g_enetColdProbe.vid, g_enetColdProbe.pid)) {
                break;
            }
            outResolved = resolved;
            outHwVerified = true;
            g_enetColdProbe.hwVerified = true;
            why = "ok";
            ok = true;
            break;
        }

        // Si EP0 sigue sin responder sobre un candidato en UnrecognizedPort,
        // permitir revalidacion estricta solo mientras siga en UnrecognizedPort
        // y coincida con el cache de la allowlist (solo habilita ReportDeviceConnect).
        if (!g_enetColdProbe.usedCacheFallback) {
            break;
        }
        if (!EnetColdPortIsUnrecognized(hub, g_enetColdProbe.port)) {
            why = "salio de UnrecognizedPort";
            break;
        }
        const unsigned char* dd = NULL;
        __try { dd = g_enetColdUsbd.getDesc ? g_enetColdUsbd.getDesc(resolved) : NULL; }
        __except (EXCEPTION_EXECUTE_HANDLER) { dd = NULL; }
        const bool cachedValid = EnetReadColdDescriptor(dd, vid, pid, bcd, cls, sub, proto);
        if (!UsbEnetColdRetryPolicy::CanUseUnrecognizedCacheFallback(
                true, true, cachedValid, vid, pid, bcd, cls, sub, proto) ||
            !UsbEnetColdRetryPolicy::CanRetryOnResolvedNode(
                static_cast<uint32_t>(reinterpret_cast<size_t>(hub)),
                g_enetColdProbe.port,
                static_cast<uint32_t>(reinterpret_cast<size_t>(g_enetColdProbe.hub)),
                g_enetColdProbe.port,
                true, vid, pid, bcd, cls, sub, proto,
                g_enetColdProbe.vid, g_enetColdProbe.pid)) {
            why = "cache unrec no coincide";
            break;
        }
        outResolved = resolved;
        outHwVerified = false;
        why = "ok-unrec-cache";
        ok = true;
    } while (0);
    if (whyOut) *whyOut = why;
    return ok;
}

// Revalidacion instantanea a DISPATCH_LEVEL (cero I/O EP0): confirma que el
// puntero del puerto no cambio ni fue reclamado entre la lectura EP0 y el reset.
static bool EnetColdRevalidateAtDispatch(void* expectedNode, const char** whyOut) {
    const char* why = "root cambiado";
    bool ok = false;
    do {
        void* rootNow = g_enetColdUsbd.getRootHub(g_enetColdProbe.ctrl);
        if (rootNow != g_enetColdProbe.rootHub || !IsMemoryAddressValid(rootNow)) break;
        why = "hub cambiado";
        void* hub = rootNow;
        for (int level = 0; level < g_enetColdProbe.depth; ++level) {
            hub = g_enetColdUsbd.getPortNode(hub, g_enetColdProbe.path[level]);
            if (!hub || !IsMemoryAddressValid(hub)) break;
        }
        if (!hub || hub != g_enetColdProbe.hub) break;
        why = "nodo cambiado en dpc";
        void* resolved = g_enetColdUsbd.getPortNode(hub, g_enetColdProbe.port);
        if (resolved == NULL || resolved != expectedNode || !IsMemoryAddressValid(resolved)) break;
        why = "reclamado en dpc";
        EnetNodeOwnership ownNow;
        EnetColdInspectNodeOwnership(hub, resolved, ownNow);
        if (!ownNow.readable ||
            !UsbEnetColdRetryPolicy::CanSelectColdNodeWithOwnership(
                true, ownNow.parentNull, ownNow.parentIsIfaceDrv,
                ownNow.validChildren, ownNow.claimedChildren)) {
            break;
        }
        g_enetColdProbe.node = resolved;
        g_enetColdProbe.isCompositeParent = ownNow.parentIsIfaceDrv;
        g_enetColdProbe.validChildren = ownNow.validChildren;
        why = "ok";
        ok = true;
    } while (0);
    if (whyOut) *whyOut = why;
    return ok;
}

static bool EnetColdIsUnrecognizedPort(const volatile USBD_UNRECOGNIZED_PORT_ENTRY* entry) {
    return UsbEnetColdRetryPolicy::IsPortListed(
        static_cast<uint32_t>(NodeKey(g_enetColdProbe.hub)), g_enetColdProbe.port,
        static_cast<uint32_t>(NodeKey(entry->HubDeviceNode)), entry->PortMask);
}

// Consulta de pertenencia para el puerto ya seleccionado por RootHub->PortNode.
// No se inspeccionan descriptores ajenos ni se modifica la tabla de USBD.
static const volatile USBD_UNRECOGNIZED_PORT_ENTRY* EnetColdFindPortEntry() {
    if (!g_enetColdUsbd.reportConnect) return NULL;
    const volatile USBD_UNRECOGNIZED_PORT_ENTRY* entries =
        reinterpret_cast<const volatile USBD_UNRECOGNIZED_PORT_ENTRY*>(0x801A7FA0u);
    const u32 tableEnd = 0x801A7FA0u +
        sizeof(USBD_UNRECOGNIZED_PORT_ENTRY) * USBD_UNRECOGNIZED_PORT_ENTRY_COUNT - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(0x801A7FA0u)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) return NULL;
    for (unsigned i = 0; i < USBD_UNRECOGNIZED_PORT_ENTRY_COUNT; ++i) {
        if (EnetColdIsUnrecognizedPort(&entries[i])) return &entries[i];
    }
    return NULL;
}

// Devuelve true si se inicio una operacion capaz de reenumerar este puerto.
static bool EnetColdSurgicalAttempt() {
    const volatile USBD_UNRECOGNIZED_PORT_ENTRY* entry = EnetColdFindPortEntry();
    bool resetIssued = false;
    bool reportIssued = false;
    bool verified = false;
    const char* revalidateWhy = "no evaluado";
    DWORD error = 0;
    NTSTATUS resetReturn = STATUS_UNSUCCESSFUL;

    void* passiveNode = NULL;
    EnetNodeOwnership passiveOwn;
    memset(&passiveOwn, 0, sizeof(passiveOwn));
    bool passiveHwVerified = false;
    const bool passiveOk = !EnetColdAlreadyClaimed() && UsbEnet_IsReadyForUsb() &&
                           EnetColdRevalidatePassive(passiveNode, passiveOwn, passiveHwVerified, &revalidateWhy);

    if (passiveOk && passiveNode != NULL) {
        // El worker ya esta en el CPU de USBD (CPU 2). Se eleva IRQL solo
        // para confirmar que el nodo no cambio y emitir el reset/reoferta sin
        // intercalarse con su DPC (cero I/O EP0 en DISPATCH_LEVEL).
        const KIRQL irql = KeRaiseIrqlToDpcLevel();
        __try {
            __try {
                if (!EnetColdAlreadyClaimed() && UsbEnet_IsReadyForUsb() &&
                    EnetColdRevalidateAtDispatch(passiveNode, &revalidateWhy)) {
                    const bool inUnrecNow = (entry != NULL && EnetColdIsUnrecognizedPort(entry));
                    const int op = UsbEnetColdRetryPolicy::ChooseColdReenumOp(
                        passiveHwVerified, inUnrecNow, g_enetColdUsbd.reportConnect != NULL);
                    if (op == USB_ENET_COLD_OP_REPORT_CONNECT) {
                        verified = true;
                        reportIssued = true;
                        g_enetColdUsbd.reportConnect(
                            static_cast<PUSBD_DEVICE_NODE>(g_enetColdProbe.hub), g_enetColdProbe.port);
                    } else if (op == USB_ENET_COLD_OP_RESET_DEVICE) {
                        verified = true;
                        resetIssued = true;
                        resetReturn = g_enetColdUsbd.reset(static_cast<PUSBD_DEVICE_NODE>(passiveNode));
                    } else {
                        revalidateWhy = "fail-closed sin HW EP0 ni ReportConnect";
                    }
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                error = GetExceptionCode();
            }
        } __finally {
            KfLowerIrql(irql);
        }
    }
    ++g_enetColdProbe.attempts;
    LogInfo("[ENET-COLD] Intento %u/%u quirurgico (c=%u, p=%u, d=%d, nodo=%p, VID=%04X:%04X, "
            "composite=%d, children=%u): revalidado=%d motivo=%s UsbdReportDeviceConnect=%d (void) "
            "UsbdResetDevice=%d retornoR3=0x%08lX; excepcion=0x%08lX Add/Match=%d.",
            static_cast<unsigned>(g_enetColdProbe.attempts),
            static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS),
            static_cast<unsigned>(g_enetColdProbe.ctrl),
            static_cast<unsigned>(g_enetColdProbe.port),
            g_enetColdProbe.depth,
            g_enetColdProbe.node,
            static_cast<unsigned>(g_enetColdProbe.vid),
            static_cast<unsigned>(g_enetColdProbe.pid),
            g_enetColdProbe.isCompositeParent ? 1 : 0,
            static_cast<unsigned>(g_enetColdProbe.validChildren),
            verified ? 1 : 0, revalidateWhy, reportIssued ? 1 : 0, resetIssued ? 1 : 0,
            static_cast<unsigned long>(resetReturn),
            static_cast<unsigned long>(error),
            EnetColdAlreadyClaimed() ? 1 : 0);
    return resetIssued || reportIssued;
}

// Desactiva el enrutado NIC. Solo el Remove de USBD inicia una retirada normal.
void DegradeUsbEnet(const char* reason) {
    UsbEnetHooks_DeactivateInterface();
    InterlockedExchange(&g_enetAdded, 0);
    InterlockedExchange(&g_enetRuntimeActive, 0);
    SetConflictText(reason ? reason : "degradado");
    SetState(ANYLINK_ENET_HOOK_CONFLICT);
}

static void InstallEnetHooksAfterGuard() {
    char conflict[32] = {0};
    if (UsbEnetHooks_Install(conflict, sizeof(conflict))) return;
    InterlockedExchange(&g_enetRuntimeActive, 0);
    SetConflictText(conflict);
    SetState(strncmp(conflict, "firma:", 6) == 0 ? ANYLINK_ENET_UNSUPPORTED : ANYLINK_ENET_HOOK_CONFLICT);
    LogError("[ENET] No se pudo instalar hook NIC (%s).", conflict[0] ? conflict : "?");
}

static void ProcessEnetAdd(void* node, bool enabled, bool memory) {
    PUSBD_DEVICE_NODE dev = static_cast<PUSBD_DEVICE_NODE>(node);
    NTSTATUS status = STATUS_DEVICE_REMOVED;
    __try {
        if (dev->DriverObject != g_enetDriverObject) {
            LogError("[ENET] AddDevice worker: nodo=%p ya no pertenece al driver USBD.", node);
            return;
        }
        CUsbEnetChipset* chip = NULL;
        USBENET_CUSTOM_ENDPOINTS customEps;
        memset(&customEps, 0, sizeof(customEps));
        const USBENET_CUSTOM_ENDPOINTS* customEpsPtr = NULL;
        if (!memory) {
            status = STATUS_INSUFFICIENT_RESOURCES;     // el nodo se rechaza, sin tocarlo
        } else if (UsbEnetLifecyclePolicy::ShouldPrepareAdd(enabled, UsbEnet_IsRemoving())) {
            const u16 vid = static_cast<u16>(InterlockedCompareExchange(&g_enetActiveVid, 0, 0));
            const u16 pid = static_cast<u16>(InterlockedCompareExchange(&g_enetActivePid, 0, 0));
            const u16 bcd = static_cast<u16>(InterlockedCompareExchange(&g_enetActiveBcd, 0, 0));
            const bool needsCfgSwitch = (InterlockedCompareExchange(&g_enetActiveNeedsCfgSwitch, 0, 0) != 0);
            const u8 numConfigs = static_cast<u8>(InterlockedCompareExchange(&g_enetActiveNumConfigs, 0, 0));
            chip = UsbEnetFindChipset(_byteswap_ushort(vid), _byteswap_ushort(pid), bcd);
            status = (chip != NULL && chip->IsImplemented()) ? STATUS_SUCCESS : STATUS_NOT_SUPPORTED;
            if (NT_SUCCESS(status) && needsCfgSwitch) {
                UsbEnetVendorConfigInfo vcfg;
                if (EnetProbeVendorConfig(dev, numConfigs, vcfg)) {
                    if (vcfg.hasIntEp) {
                        memcpy(&customEps.Interrupt, vcfg.intEpDesc, sizeof(customEps.Interrupt));
                        customEps.HasInterrupt = TRUE;
                    }
                    memcpy(&customEps.Receive, vcfg.rxEpDesc, sizeof(customEps.Receive));
                    memcpy(&customEps.Transmit, vcfg.txEpDesc, sizeof(customEps.Transmit));
                    customEps.BeforeInit = EnetApplySetConfigBeforeInit;
                    customEps.BeforeInitContext = reinterpret_cast<PVOID>(static_cast<size_t>(vcfg.configValue));
                    customEpsPtr = &customEps;
                    LogInfo("[ENET] Adaptador %04X:%04X (bcd=0x%04X) en modo CDC: encontrada configuracion Vendor=%u "
                            "(int=0x%02X rx=0x%02X tx=0x%02X).",
                            static_cast<unsigned>(vid), static_cast<unsigned>(pid), static_cast<unsigned>(bcd),
                            static_cast<unsigned>(vcfg.configValue),
                            static_cast<unsigned>(vcfg.hasIntEp ? vcfg.intEpDesc[2] : 0u),
                            static_cast<unsigned>(vcfg.rxEpDesc[2]),
                            static_cast<unsigned>(vcfg.txEpDesc[2]));
                } else {
                    LogError("[ENET] Adaptador %04X:%04X (bcd=0x%04X) en modo CDC sin configuracion Vendor FF/FF utilizable (numConfigs=%u).",
                             static_cast<unsigned>(vid), static_cast<unsigned>(pid), static_cast<unsigned>(bcd),
                             static_cast<unsigned>(numConfigs));
                    status = STATUS_NOT_SUPPORTED;
                }
            }
            if (NT_SUCCESS(status) && InterlockedCompareExchange(&g_enetEngineInited, 0, 0) == 0) {
                LogInfo("[ENET] Worker: CNicBase::ResolveFunctions + UsbEnetDriverEntry (PASSIVE).");
                __try {
                    CNicBase::ResolveFunctions();
                    UsbEnetDriverEntry();
                    InterlockedExchange(&g_enetEngineInited, 1);
                    LogInfo("[ENET] Worker: UsbEnetDriverEntry OK (PASSIVE).");
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    status = static_cast<NTSTATUS>(GetExceptionCode());
                    LogError("[ENET] Worker: excepcion en DriverEntry (0x%08X).",
                             static_cast<unsigned>(status));
                    DegradeUsbEnet("excepcion DriverEntry");
                }
            }
            if (!UsbEnetLifecyclePolicy::WorkerReadyForUsbdAdd(
                    KeGetCurrentIrql() == PASSIVE_LEVEL,
                    InterlockedCompareExchange(&g_enetEngineInited, 0, 0) != 0,
                    UsbEnet_IsReadyForUsb()) && NT_SUCCESS(status)) {
                status = STATUS_UNSUCCESSFUL;
            }
            SetChipText(chip != NULL ? chip->GetName() : "");
        }
        LogInfo("[ENET] AddDevice worker: nodo=%p chipset=%s (PASSIVE, diferidoAntesDelGuard=%d, cfgSwitch=%d).",
                node, g_enetChipName[0] ? g_enetChipName : "?",
                InterlockedExchange(&g_enetAddDuringGuard, 0) != 0 ? 1 : 0,
                customEpsPtr != NULL ? 1 : 0);
        status = UsbEnetAddDevice(dev, chip, status, &g_enetRemoveReq, customEpsPtr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = static_cast<NTSTATUS>(GetExceptionCode());
        LogError("[ENET] Excepcion durante AddDevice (0x%08X).", static_cast<unsigned>(status));
    }

    InterlockedExchange(&g_enetLastError, status);
    LogEnetInitDiag("AddDevice");
    if (g_UsbEnet.DeviceAttached != 0 && g_UsbEnet.DeviceNode == dev) {
        InterlockedExchange(&g_enetAdded, NT_SUCCESS(status) ? 1 : 0);
        InterlockedExchange(&g_enetAttachMs, static_cast<LONG>(AnyLink_NowMs()));
        InterlockedExchange(&g_enetLastStageLogged, -1);
        InterlockedExchange(&g_enetLastStageLogMs, 0);
        InterlockedExchange(&g_enetLastLinkLogged, -1);
        InterlockedExchange(&g_enetNotReadyLogged, 0);
        InterlockedExchange(&g_enetStage0DiagLogged, 0);
        SetState(ANYLINK_ENET_INITIALIZING);
    }
}

// ---------------------------------------------------------------------------
// Worker pasivo: todo el trabajo pesado del motor (DriverEntry, AddDevice,
// Init/endpoints/memoria/control transfers, RemoveDevice) corre aqui a
// PASSIVE_LEVEL, nunca en el callback AddDevice/RemoveDevice de USBD (DPC).
// ---------------------------------------------------------------------------
static const DWORD kEnetMemoryWaitMs = 12000u;

// Con diag_verbose=1, cada 60 s aunque nada falle: trafico, transferencias en vuelo,
// tramas perdidas y tiempo ocupado del hilo (#59).
struct EnetLoad { DWORD sinceMs, loops, busyMs, worstMs; };

static void LogEnetLoad(EnetLoad& load, DWORD now) {
    static DWORD lastRx = 0u, lastTx = 0u;
    static USBENET_DIAG_COUNTERS last;
    USBENET_DIAG_COUNTERS d;
    UsbEnetGetDiagCounters(&d);
    DWORD rx = 0u;
    for (int i = 0; i < 5; ++i) rx += g_UsbEnet.Stats.ReceiveFrameCount[i];
    const DWORD tx = g_UsbEnet.Stats.TransmitFrameCount;
    LogInfo("[DIAG-RED] %u s: rx=%u tx=%u | entrada en vuelo=%u errores=%u sin entregar=%u | salida errores=%u "
            "sin hueco=%u sin buffer=%u avisos perdidos=%u | reinicios=%u | hilo: %u vueltas, %u ms ocupado, %u ms la peor.",
            static_cast<unsigned>((now - load.sinceMs) / 1000u), static_cast<unsigned>(rx - lastRx),
            static_cast<unsigned>(tx - lastTx), static_cast<unsigned>(d.RxInFlight),
            static_cast<unsigned>(d.RxErrors - last.RxErrors),
            static_cast<unsigned>(d.RxNoDeliveryFrames - last.RxNoDeliveryFrames),
            static_cast<unsigned>(d.TxErrors - last.TxErrors), static_cast<unsigned>(d.TxPacketDrops - last.TxPacketDrops),
            static_cast<unsigned>(d.TxBufferDrops - last.TxBufferDrops),
            static_cast<unsigned>(d.TxCompletionOverflows - last.TxCompletionOverflows),
            static_cast<unsigned>(d.PipeResets - last.PipeResets), static_cast<unsigned>(load.loops),
            static_cast<unsigned>(load.busyMs), static_cast<unsigned>(load.worstMs));
    last = d;
    lastRx = rx;
    lastTx = tx;
    load.sinceMs = now;
    load.loops = load.busyMs = load.worstMs = 0u;
}

static DWORD WINAPI UsbEnetWorkerThreadProc(LPVOID) {
    LogInfo("[ENET] Worker pasivo iniciado en CPU %u (DriverEntry/AddDevice/Remove fuera del DPC USBD).",
            static_cast<unsigned>(GetCurrentProcessorNumber()));
    bool closing = false;
    MemWait memWait = { false, false, 0u };
    DWORD memFirstMs = 0u;
    DWORD lastHookCheck = 0u;
    DWORD lastUserCheck = 0u;
    DWORD lastDiagCheck = 0u;
    DWORD lastStallCheck = 0u;
    UsbEnetTxStall stall = { 0u, 0u, 0u, false };
    USBENET_DIAG_COUNTERS prevDiag;
    memset(&prevDiag, 0, sizeof(prevDiag));
    EnetLoad load = { AnyLink_NowMs(), 0u, 0u, 0u };
    for (;;) {
        const DWORD now = AnyLink_NowMs();
        const bool stop = InterlockedCompareExchange(&g_enetWorkerStop, 0, 0) != 0;
        void* node = ActiveNode();
        void* addNode = reinterpret_cast<void*>(static_cast<size_t>(
            InterlockedCompareExchange(&g_enetAddReq, 0, 0)));
        bool didWork = false;

        if (g_UsbEnet.DeviceAttached == 0) UsbEnetReleaseRetiredBuffer();
        if (node != NULL && addNode == NULL) {
            const bool removed = InterlockedCompareExchange(&g_enetRemoveReq, 0, 0) == NodeKey(node);
            if (!closing && g_UsbEnet.DeviceAttached != 0 && (removed || stop)) {
                closing = true;
                InterlockedExchange(&g_enetAdded, 0);
                UsbEnetHooks_DeactivateInterface();
                LogInfo("[ENET] RemoveDevice worker: cerrando nodo=%p (PASSIVE).", node);
                __try {
                    UsbEnetRemoveDevice(static_cast<PUSBD_DEVICE_NODE>(node));
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    InterlockedExchange(&g_enetLastError, static_cast<LONG>(GetExceptionCode()));
                    LogError("[ENET] Excepcion retirando nodo=%p (0x%08X).", node,
                             static_cast<unsigned>(GetExceptionCode()));
                }
            }
            if (g_UsbEnet.DeviceAttached == 0) {
                UsbEnetReleaseRetiredBuffer();
                InterlockedExchange(&g_enetRemoveReq, 0);
                InterlockedCompareExchange(&g_enetActiveNode, 0, NodeKey(node));
                InterlockedExchange(&g_enetAdded, 0);
                InterlockedExchange(&g_enetLastLinkLogged, -1);
                if (UsbEnet_IsReadyForUsb())
                    SetState(ANYLINK_ENET_WAITING_ADAPTER);
                if (closing) LogInfo("[ENET] RemoveDevice worker: retirada completada.");
                closing = false;
            }
        }
        Health_Beat(HT_ENET, "bucle");
        if (stop) {
            if (addNode != NULL) {
                ProcessEnetAdd(addNode, false, true);
                InterlockedExchange(&g_enetAddReq, 0);
            } else if (ActiveNode() == NULL &&
                       InterlockedCompareExchange(&g_enetPending, 0, 0) == 0) {
                break;
            }
            Sleep(5);
            continue;
        }

        // 1b) Boot guard: ningun trabajo del motor (DriverEntry/AddDevice/
        // chipset/control USB/NicInterfaceFlags) puede ejecutarse durante el
        // logo de Xbox. El Add/Match recibido se conserva pendiente y se
        // procesa al liberar el guard con margen (cold boot) sin romper hotplug.
        {
            const bool guardConfigured = UsbBt_BootGuardConfigured();
            const bool guardReady = guardConfigured && UsbBt_BootGuardReadyForEnet();
            const bool coldBoot = UsbBt_BootGuardColdBoot();
            if (!guardReady) {
                g_enetGuardReleaseMs = 0;
                InterlockedExchange(&g_enetColdReleaseLogged, 0);
                InterlockedExchange(&g_enetColdStarted, 0);
                if (!guardConfigured) {
                    if (InterlockedExchange(&g_enetBootWaitLogged, 1) == 0) {
                        LogInfo("[ENET-BOOT] Worker en espera: boot guard aun sin configurar; "
                                "DriverEntry/AddDevice/chipset/USB/NicInterfaceFlags diferidos.");
                    }
                } else {
                    if (InterlockedExchange(&g_enetBootWaitLogged, 2) != 2) {
                        LogInfo("[ENET-BOOT] Worker retenido por boot guard activo (hack=%s, restan ~%u ms): "
                                "DriverEntry/AddDevice/chipset/USB/NicInterfaceFlags diferidos hasta superar el logo de Xbox.",
                                ANYLINK_HACK_TAG, UsbBt_BootGuardRemainingMs());
                    }
                }
                Sleep(50);
                continue;
            }
            if (g_enetGuardReleaseMs == 0) {
                g_enetGuardReleaseMs = now;
                LogInfo("[ENET-BOOT] Guard de arranque liberado a t=%u ms (coldBoot=%d); aplicando margen de "
                        "%u ms antes de tocar USB/Ethernet.",
                        static_cast<unsigned>(now), coldBoot ? 1 : 0,
                        static_cast<unsigned>(1500u));
            }
            const bool voiceBusy = (AmpJack_IsVoiceHooksBusy() != 0);
            const unsigned int voiceDone = AmpJack_GetVoiceHooksDoneAtMs();
            const bool coldAllowed = UsbEnetLogic_ColdWorkAllowed(
                guardConfigured, guardReady, coldBoot,
                static_cast<uint32_t>(g_enetGuardReleaseMs),
                static_cast<uint32_t>(now), 1500u,
                voiceBusy, voiceDone != 0u,
                static_cast<uint32_t>(voiceDone), 2500u);
            if (!coldAllowed) {
                if (InterlockedExchange(&g_enetColdReleaseLogged, 1) == 0) {
                    LogInfo("[ENET-BOOT] Trabajo USB Ethernet aun diferido: margen de guard o hooks de voz "
                            "(voiceBusy=%d, voiceDone=%u) en curso.",
                            voiceBusy ? 1 : 0, static_cast<unsigned>(voiceDone));
                }
                Sleep(50);
                continue;
            }
            if (InterlockedExchange(&g_enetColdStarted, 1) == 0) {
                const LONG pendingAdd = InterlockedCompareExchange(&g_enetAddReq, 0, 0);
                LogInfo("[ENET-COLD] Margen completado a t=%u ms: iniciando motor USB Ethernet diferido "
                        "(AddDevice pendiente=%d; ningun trabajo durante el logo).",
                         static_cast<unsigned>(now), pendingAdd != 0 ? 1 : 0);
                if (InterlockedCompareExchange(&g_enetRuntimeActive, 0, 0) != 0 &&
                    !UsbEnetHooks_IsInstalled())
                    InstallEnetHooksAfterGuard();
            }
        }

        // cloud_exit_fix_usb_quiet: sin trabajo USB nuevo durante la salida
        // (las retiradas de dispositivo ya se atendieron arriba).
        if (UsbEnetHooks_CloudQuietActive()) {
            Sleep(50);
            continue;
        }

        // El callback y este worker no corren simultaneamente en el CPU USBD.
        if (addNode != NULL) {
            // USBD espera la respuesta: con poca memoria se mira unas pocas veces y se rechaza.
            const bool wanted = UsbEnet_IsReadyForUsb() && !UsbEnet_IsRemoving();
            const bool memory = !wanted ||
                Health_MayOpen("USB Ethernet", LT_MEM_LOW_ENET, memWait, PhysicalBufferSize, true);
            if (!memory && memFirstMs == 0u) memFirstMs = now | 1u;
            if (memory || now - memFirstMs >= kEnetMemoryWaitMs) {
                if (!memory) LogError("[ENET] Adaptador rechazado por falta de memoria; vuelve a enchufarlo para otro intento.");
                ProcessEnetAdd(addNode, UsbEnet_IsReadyForUsb(), memory);
                InterlockedExchange(&g_enetAddReq, 0);
                MemWait_Clear(memWait);
                memFirstMs = 0u;
                didWork = true;
            }
        }
        EnetColdTickPassive();

        UsbEnetHooks_YieldIfAsked();
        if (UsbEnetHooks_ConsumeFault()) {
            DegradeUsbEnet("excepcion en hook NIC");
            UsbEnetHooks_Remove();
        }
        if (UsbEnet_IsReadyForUsb() && now - lastHookCheck >= 500u) {
            lastHookCheck = now;
            char conflict[32] = {0};
            if (!UsbEnetHooks_VerifyAndDegrade(conflict, sizeof(conflict)))
                DegradeUsbEnet(conflict);
        }
        if (now - lastUserCheck >= 2000u) {
            lastUserCheck = now;
            UsbEnetHooks_AttachExistingUsers();
        }

        // 3) Esperar chipset listo y activar hooks + flags NIC solo entonces.
        if (InterlockedCompareExchange(&g_enetAdded, 0, 0) != 0 &&
            g_UsbEnet.DeviceAttached != 0 && g_UsbEnet.DeviceNode == ActiveNode() &&
            InterlockedCompareExchange(&g_enetRuntimeActive, 0, 0) != 0 &&
            InterlockedCompareExchange(&g_enetRemoveReq, 0, 0) == 0) {
            bool ready = false;
            DWORD stage = 0u;
            LONG isReadyRet = 0;
            __try {
                stage = g_UsbEnet.InitStage;
                if (g_UsbEnetChipset != NULL) {
                    isReadyRet = g_UsbEnetChipset->IsReady(&g_UsbEnet) ? 1 : 0;
                    ready = (isReadyRet != 0);
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                LogError("[ENET] Excepcion 0x%08X comprobando chipset; degradando USB Ethernet.",
                         static_cast<unsigned>(GetExceptionCode()));
                DegradeUsbEnet("excepcion chipset");
                ready = false;
            }
            if (static_cast<LONG>(stage) != InterlockedCompareExchange(&g_enetLastStageLogged, 0, 0)) {
                const LONG lastLogMs = InterlockedCompareExchange(&g_enetLastStageLogMs, 0, 0);
                if (lastLogMs == 0 || (now - static_cast<DWORD>(lastLogMs)) >= 100u) {
                    InterlockedExchange(&g_enetLastStageLogged, static_cast<LONG>(stage));
                    InterlockedExchange(&g_enetLastStageLogMs, static_cast<LONG>(now));
                    LogInfo("[ENET] Chipset init: %s InitStage=%u ready=%d.",
                            g_enetChipName[0] ? g_enetChipName : "?",
                            static_cast<unsigned>(stage), ready ? 1 : 0);
                }
            }
            {
                const LONG attachMs = InterlockedCompareExchange(&g_enetAttachMs, 0, 0);
                const uint32_t attachElapsed = (attachMs != 0 &&
                    static_cast<LONG>(now - static_cast<DWORD>(attachMs)) >= 0)
                    ? static_cast<uint32_t>(now - static_cast<DWORD>(attachMs)) : 0u;
                if (UsbEnetLifecyclePolicy::NeedsStage0Diagnostic(
                        static_cast<uint32_t>(stage), attachElapsed) &&
                    InterlockedExchange(&g_enetStage0DiagLogged, 1) == 0) {
                    LogError("[ENET] InitStage=0 sin avanzar tras %u ms (%s); diagnostico detallado:",
                             static_cast<unsigned>(attachElapsed),
                             g_enetChipName[0] ? g_enetChipName : "?");
                    LogEnetInitDiag("InitStage0");
                }
            }
            if (UsbEnetLogic_CanActivateInterface(
                    UsbBt_BootGuardReadyForEnet(),
                    InterlockedCompareExchange(&g_enetAdded, 0, 0) != 0,
                    ready)) {
                if (!UsbEnetHooks_IsInterfaceActive() && !UsbEnetHooks_CloudOfflineActive() &&
                    NicArbiter_MayRun(NIC_OWNER_ENET)) {
                    LogInfo("[ENET] Chipset init completado: %s listo (InitStage=%u).",
                            g_enetChipName[0] ? g_enetChipName : "?",
                            static_cast<unsigned>(stage));
                    if (UsbEnetHooks_ActivateInterface()) {
                        SetState(ANYLINK_ENET_INITIALIZING);
                        UsbEnetHooks_AttachExistingUsers();
                        LogInfo("[ENET] Interfaz USB Ethernet operativa: hooks NIC enrutando y usuarios XNet enganchados.");
                    } else {
                        if (!UsbEnet_IsRemoving())
                            LogError("[ENET] No se pudo activar NicInterfaceFlags; se reintentara.");
                    }
                }
                const DWORD curLink = g_UsbEnet.LinkState;
                const LONG prevLink = InterlockedCompareExchange(&g_enetLastLinkLogged, 0, 0);
                if (static_cast<LONG>(curLink) != prevLink) {
                    InterlockedExchange(&g_enetLastLinkLogged, static_cast<LONG>(curLink));
                    const bool linkUp = (curLink & 0x00000001u) != 0u;
                    const uint32_t mbps = UsbEnetLogic_LinkSpeedMbps(curLink);
                    const bool fullDup = (curLink & 0x00000008u) != 0u;
                    const DWORD rxFrames = g_UsbEnet.Stats.ReceiveFrameCount[0] +
                        g_UsbEnet.Stats.ReceiveFrameCount[1] + g_UsbEnet.Stats.ReceiveFrameCount[2] +
                        g_UsbEnet.Stats.ReceiveFrameCount[3] + g_UsbEnet.Stats.ReceiveFrameCount[4];
                    LogInfo("[ENET] Estado de enlace: 0x%08X -> 0x%08X (up=%d speed=%u Mbps duplex=%s stage=%u rx=%u tx=%u).",
                            static_cast<unsigned>(prevLink == -1 ? 0u : static_cast<DWORD>(prevLink)),
                            static_cast<unsigned>(curLink),
                            linkUp ? 1 : 0,
                            static_cast<unsigned>(mbps),
                            fullDup ? "full" : "half",
                            static_cast<unsigned>(stage),
                            static_cast<unsigned>(rxFrames),
                            static_cast<unsigned>(g_UsbEnet.Stats.TransmitFrameCount));
                    if (linkUp) ClockSync_NotifyLinkUp("usb-enet");
                }
                if (Config_GetDiagVerbose() && now - load.sinceMs >= 60000u) LogEnetLoad(load, now);
                if (now - lastStallCheck >= 500u) {
                    if (now - lastStallCheck > 2000u) stall.waiting = false;    // vuelve de estar ausente
                    lastStallCheck = now;
                    USBENET_DIAG_COUNTERS d;
                    UsbEnetGetDiagCounters(&d);
                    if (stall.Step(now, (curLink & 1u) != 0u && !Config_GetCloudGamingMode(),
                                   d.TxPending, d.TxCompletes, g_UsbEnetChipset && g_UsbEnetChipset->RecoversTransmit())) {
                        const bool asked = UsbBt_DevRestartAsk(1u << DK_ETH);
                        LogError("[ENET] El adaptador no termina ningun envio desde hace rato (%u en vuelo): "
                                 "reinicio %u/%u, pedido=%d.", static_cast<unsigned>(d.TxPending),
                                 static_cast<unsigned>(stall.resets),
                                 static_cast<unsigned>(UsbEnetTxStall::kMaxResets), asked ? 1 : 0);
                        if (!asked) --stall.resets;     // otro reinicio en curso: no gasta intento
                    }
                }
                if (now - lastDiagCheck >= 10000u) {
                    lastDiagCheck = now;
                    USBENET_DIAG_COUNTERS curDiag;
                    UsbEnetGetDiagCounters(&curDiag);
                    if (curDiag.RxErrors != prevDiag.RxErrors ||
                        curDiag.RxOverruns != prevDiag.RxOverruns ||
                        curDiag.RxParserFailures != prevDiag.RxParserFailures ||
                        curDiag.RxInvalidFrames != prevDiag.RxInvalidFrames ||
                        curDiag.RxNoDeliveryFrames != prevDiag.RxNoDeliveryFrames ||
                        curDiag.TxErrors != prevDiag.TxErrors ||
                        curDiag.TxPacketDrops != prevDiag.TxPacketDrops ||
                        curDiag.TxBufferDrops != prevDiag.TxBufferDrops ||
                        curDiag.TxCompletionOverflows != prevDiag.TxCompletionOverflows ||
                        curDiag.PipeResets != prevDiag.PipeResets ||
                        curDiag.RxParked != prevDiag.RxParked ||
                        curDiag.InterruptParked != prevDiag.InterruptParked ||
                        curDiag.DetachTimeouts != prevDiag.DetachTimeouts) {
                        const DWORD rxFrames = g_UsbEnet.Stats.ReceiveFrameCount[0] +
                            g_UsbEnet.Stats.ReceiveFrameCount[1] + g_UsbEnet.Stats.ReceiveFrameCount[2] +
                            g_UsbEnet.Stats.ReceiveFrameCount[3] + g_UsbEnet.Stats.ReceiveFrameCount[4];
                        LogInfo("[ENET-STATS] rxPkt=%u txPkt=%u inFlight=%u | rxErr=%u rxOvr=%u rxParse=%u rxInv=%u rxNoDeliv=%u rxLast=0x%08lX | txErr=%u txPktDrop=%u txBufDrop=%u txCmpOvr=%u txLast=0x%08lX | pipeResets=%u link=0x%08X rxPark=%u intPark=%u txPend=%u detachTo=%u",
                                static_cast<unsigned>(rxFrames),
                                static_cast<unsigned>(g_UsbEnet.Stats.TransmitFrameCount),
                                static_cast<unsigned>(curDiag.RxInFlight),
                                static_cast<unsigned>(curDiag.RxErrors),
                                static_cast<unsigned>(curDiag.RxOverruns),
                                static_cast<unsigned>(curDiag.RxParserFailures),
                                static_cast<unsigned>(curDiag.RxInvalidFrames),
                                static_cast<unsigned>(curDiag.RxNoDeliveryFrames),
                                static_cast<unsigned long>(curDiag.RxLastStatus),
                                static_cast<unsigned>(curDiag.TxErrors),
                                static_cast<unsigned>(curDiag.TxPacketDrops),
                                static_cast<unsigned>(curDiag.TxBufferDrops),
                                static_cast<unsigned>(curDiag.TxCompletionOverflows),
                                static_cast<unsigned long>(curDiag.TxLastStatus),
                                static_cast<unsigned>(curDiag.PipeResets),
                                static_cast<unsigned>(curLink),
                                static_cast<unsigned>(curDiag.RxParked),
                                static_cast<unsigned>(curDiag.InterruptParked),
                                static_cast<unsigned>(curDiag.TxPending),
                                static_cast<unsigned>(curDiag.DetachTimeouts));
                        prevDiag = curDiag;
                    }
                }
            } else if (InterlockedCompareExchange(&g_enetNotReadyLogged, 0, 0) == 0) {
                const LONG attachMs = InterlockedCompareExchange(&g_enetAttachMs, 0, 0);
                if (attachMs != 0 && static_cast<LONG>(now - static_cast<DWORD>(attachMs)) >= 8000) {
                    InterlockedExchange(&g_enetNotReadyLogged, 1);
                    LogInfo("[ENET] Chipset aun inicializando tras 8 s (%s InitStage=%u); se mantiene espera.",
                            g_enetChipName[0] ? g_enetChipName : "?",
                            static_cast<unsigned>(stage));
                }
            }
        }

        const DWORD spent = AnyLink_NowMs() - now;
        ++load.loops;
        load.busyMs += spent;
        if (spent > load.worstMs) load.worstMs = spent;
        Sleep(didWork ? 5u : 20u);
    }
    Health_Stop(HT_ENET);
    LogInfo("[ENET] Worker pasivo detenido.");
    return 0u;
}

static void EnsureWorker() {
    if (g_enetWorkerThread != NULL) return;
    InterlockedExchange(&g_enetWorkerStop, 0);
    DWORD tid = 0u;
    HANDLE h = NULL;
    const LONG st = ExCreateThread(
        &h, 0x10000u, &tid, reinterpret_cast<PVOID>(XapiThreadStartup),
        UsbEnetWorkerThreadProc, NULL, 0x02u);
    if (st < 0 || h == NULL) {
        LogError("[ENET] No se pudo crear worker pasivo (st=0x%08X).", static_cast<unsigned>(st));
        g_enetWorkerThread = NULL;
        return;
    }
    g_enetWorkerThread = h;
    XSetThreadProcessor(g_enetWorkerThread, kEnetUsbdProcessor);
    ResumeThread(g_enetWorkerThread);
}
} // namespace

void UsbEnet_SetConfigured(bool configured) {
    InterlockedExchange(&g_enetConfigured, configured ? 1 : 0);
}

void UsbEnet_Initialize(bool enabled) {
    LogInfo("[ENET] Motor USB Ethernet: NetUsb360 (marcusisdahl) / CUsbEnet (proferabg), GPL-2.0.");
    InterlockedExchange(&g_enetBootEnabled, enabled ? 1 : 0);
    InterlockedExchange(&g_enetConfigured, enabled ? 1 : 0);
    InterlockedExchange(&g_enetRuntimeActive, 0);
    InterlockedExchange(&g_enetPending, 0);
    InterlockedExchange(&g_enetLastError, 0);
    InterlockedExchange(&g_enetUsbdRegistered, 0);
    InterlockedExchange(&g_enetAddReq, 0);
    InterlockedExchange(&g_enetRemoveReq, 0);
    InterlockedExchange(&g_enetAdded, 0);
    InterlockedExchange(&g_enetEngineInited, 0);
    InterlockedExchange(&g_enetMatchTracePending, 0);
    InterlockedExchange(&g_enetMatchRejectPending, 0);
    InterlockedExchange(&g_enetMatchRejectReason, 0);
    InterlockedExchange(&g_enetMatchRejectMask, 0);
    InterlockedExchange(&g_enetColdStarted, 0);
    InterlockedExchange(&g_enetBootWaitLogged, 0);
    InterlockedExchange(&g_enetColdReleaseLogged, 0);
    InterlockedExchange(&g_enetColdScanDone, 0);
    InterlockedExchange(&g_enetAddDuringGuard, 0);
    InterlockedExchange(&g_enetColdActive, 0);
    InterlockedExchange(&g_enetColdLastEndMs, 0);
    InterlockedExchange(&g_enetStage0DiagLogged, 0);
    InterlockedExchange(&g_enetLastLinkLogged, -1);
    memset(&g_enetColdProbe, 0, sizeof(g_enetColdProbe));
    g_enetGuardReleaseMs = 0;
    g_enetColdEligibleMs = 0;
    g_enetColdLateRechecks = 0u;
    g_enetColdNextRecheckMs = 0u;
    g_enetColdUnrecLogged = false;
    InterlockedExchange(&g_enetActiveNode, 0);
    g_enetDriverObject = NULL;
    g_enetWorkerThread = NULL;
    SetConflictText("");
    SetChipText("");

    if (!enabled) {
        SetState(ANYLINK_ENET_DISABLED);
        LogInfo("[ENET] USB Ethernet desactivado (usb_eth_enabled=0); no se parchea nada.");
        return;
    }

    unsigned build = (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion))
                         ? static_cast<unsigned>(XboxKrnlVersion->Build) : 0u;
    if (build != 17559u) {
        SetState(ANYLINK_ENET_UNSUPPORTED);
        SetConflictText("");
        LogInfo("[ENET] Kernel %u != 17559; USB Ethernet no disponible (fail-closed).", build);
        return;
    }

    char conflict[32];
    conflict[0] = '\0';
    if (!ValidateKernelHelpers()) {
        SetState(ANYLINK_ENET_UNSUPPORTED);
        LogError("[ENET] Firmas/auxiliares de kernel 17559 no validos; USB Ethernet omitido.");
        return;
    }
    if (!UsbEnetHooks_ValidateKernelTargets(conflict, sizeof(conflict))) {
        SetConflictText(conflict);
        if (strncmp(conflict, "firma:", 6) == 0) {
            SetState(ANYLINK_ENET_UNSUPPORTED);
            LogError("[ENET] Firma de hook no reconocida (%s); USB Ethernet omitido.", conflict + 6);
        } else {
            SetState(ANYLINK_ENET_HOOK_CONFLICT);
            LogError("[ENET] Conflicto de hook en %s; USB Ethernet desactivado (BT/HID/Audio intactos).",
                     conflict);
        }
        return;
    }
    // No se ejecuta UsbEnetDriverEntry ni se parchean flags aqui: el motor
    // arranca y el adaptador se acopla en el worker pasivo solo cuando USBD
    // notifica AddDevice. Evita el timer DPC de 750 ms antes de tiempo y el
    // worker queda retenido por el boot guard hasta superar el logo de Xbox.
    EnsureWorker();
    if (g_enetWorkerThread == NULL) {
        SetState(ANYLINK_ENET_DISABLED);
        return;
    }
    InterlockedExchange(&g_enetRuntimeActive, 1);
    SetState(ANYLINK_ENET_WAITING_ADAPTER);
    LogInfo("[ENET] USB Ethernet activo (kernel 17559); esperando adaptador allowlist (worker pasivo).");
    LogInfo("[ENET-BOOT] Motor armado en modo pasivo (hack=%s): DriverEntry/AddDevice/chipset/USB/"
            "NicInterfaceFlags retenidos hasta superar el boot guard (20 s / dashboard estable).",
            ANYLINK_HACK_TAG);
}

void UsbEnet_SetSharedDriverObject(const void* driver) {
    g_enetSharedDriverObject = driver;
}

void UsbEnet_NotifyUsbdRegistered() {
    InterlockedExchange(&g_enetUsbdRegistered, 1);
}

// Cierre comun de la sonda [ENET-COLD] (sin rescan global).
static void EnetColdProbeFinish() {
    g_enetColdProbe.haveCandidate = false;
    InterlockedExchange(&g_enetColdActive, 0);
    InterlockedExchange(&g_enetColdScanDone, 1);
}

// Progresion de reintentos quirurgicos acotados sobre el MISMO hub/puerto
// allowlist guardado: maximo 3 intentos totales espaciados 2500 ms.
static void EnetColdProbeContinue(uint32_t nowMs) {
    if (!g_enetColdProbe.haveCandidate) {
        EnetColdProbeFinish();
        return;
    }
    if (EnetColdAlreadyClaimed()) {
        LogInfo("[ENET-COLD] Match/Add/adaptador activo durante la sonda (intentos=%u/%u); "
                "reintentos cancelados.",
                static_cast<unsigned>(g_enetColdProbe.attempts),
                static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS));
        EnetColdProbeFinish();
        return;
    }
    const int action = UsbEnetColdRetryPolicy::NextAction(
        false, g_enetColdProbe.attempts, nowMs, g_enetColdProbe.nextRetryMs);
    if (action == USB_ENET_COLD_RETRY_WAIT) return;
    if (action == USB_ENET_COLD_RETRY_DONE) {
        LogInfo("[ENET-COLD] Sonda quirurgica finalizada: %u/%u intentos agotados sin AddDevice "
                "en el mismo hub/puerto allowlist (c=%u, p=%u); sin rescan global.",
                static_cast<unsigned>(g_enetColdProbe.attempts),
                static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS),
                static_cast<unsigned>(g_enetColdProbe.ctrl),
                static_cast<unsigned>(g_enetColdProbe.port));
        EnetColdProbeFinish();
        return;
    }
    // Turno exclusivo BT <-> ENET; si esta ocupado se reintenta en otro tick
    // sin consumir intento ni tocar USB.
    if (!UsbCold_Acquire(USB_COLD_OWNER_ENET)) return;
    if (EnetColdAlreadyClaimed()) {
        UsbCold_Release(USB_COLD_OWNER_ENET, false);
        LogInfo("[ENET-COLD] Match/Add/adaptador activo al tomar turno; reintentos cancelados.");
        EnetColdProbeFinish();
        return;
    }
    const bool didReset = EnetColdSurgicalAttempt();
    const bool claimed = EnetColdAlreadyClaimed();
    const bool exhausted =
        (g_enetColdProbe.attempts >= USB_ENET_COLD_MAX_ATTEMPTS);
    if (claimed) {
        LogInfo("[ENET-COLD] AddDevice/Match recibido tras intento %u/%u; reintentos cerrados.",
                static_cast<unsigned>(g_enetColdProbe.attempts),
                static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS));
    } else if (exhausted) {
        LogInfo("[ENET-COLD] %u/%u intentos quirurgicos agotados sobre el mismo hub/puerto "
                "allowlist (c=%u, p=%u, VID=%04X:%04X) sin AddDevice; sonda finalizada sin "
                "rescan global.",
                static_cast<unsigned>(g_enetColdProbe.attempts),
                static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS),
                static_cast<unsigned>(g_enetColdProbe.ctrl),
                static_cast<unsigned>(g_enetColdProbe.port),
                static_cast<unsigned>(g_enetColdProbe.vid),
                static_cast<unsigned>(g_enetColdProbe.pid));
    } else {
        g_enetColdProbe.nextRetryMs = UsbEnetColdRetryPolicy::NextRetryAt(nowMs);
    }
    if (didReset) {
        InterlockedExchange(&g_enetColdLastEndMs, static_cast<LONG>(AnyLink_NowMs()));
    }
    UsbCold_Release(USB_COLD_OWNER_ENET, didReset);
    if (claimed || exhausted) {
        EnetColdProbeFinish();
    }
}

void UsbEnet_TickPassive() {
    UsbEnetCompat_UpdateTick();
    if (!InterlockedCompareExchange(&g_enetBootEnabled, 0, 0)) return;

    CUsbEnetServiceDeferredLinkNotifications();
    UsbEnetHooks_DrainTrace();
    {
        UsbEnetTransferTrace::Event e;
        while (UsbEnetPopTransferEvent(&e)) {
            LogInfo("[ENET-DIAG] %s #%u tras enlace: len=%u hechos=%u buf=0x%08X status=0x%08X t=%u",
                    UsbEnetTransferTrace::KindName(e.kind), static_cast<unsigned>(e.seq),
                    static_cast<unsigned>(e.length), static_cast<unsigned>(e.transferred),
                    static_cast<unsigned>(e.buffer), static_cast<unsigned>(e.status),
                    static_cast<unsigned>(e.timeMs));
        }
    }

    if (InterlockedExchange(&g_enetMatchRejectPending, 0) != 0) {
        const LONG why = InterlockedCompareExchange(&g_enetMatchRejectReason, 0, 0);
        const u16 rv = static_cast<u16>(InterlockedCompareExchange(&g_enetMatchRejectVid, 0, 0));
        const u16 rp = static_cast<u16>(InterlockedCompareExchange(&g_enetMatchRejectPid, 0, 0));
        const LONG bit = (why >= 1 && why <= 8) ? (1L << (why - 1)) : 1L;
        LONG mask = InterlockedCompareExchange(&g_enetMatchRejectMask, 0, 0);
        bool logIt = false;
        while ((mask & bit) == 0) {
            const LONG nxt = mask | bit;
            if (InterlockedCompareExchange(&g_enetMatchRejectMask, nxt, mask) == mask) {
                logIt = true;
                break;
            }
            mask = InterlockedCompareExchange(&g_enetMatchRejectMask, 0, 0);
        }
        if (logIt) {
            LogInfo("[ENET] MatchDevice allowlist VID=%04X:%04X descartado (motivo=%ld%s).",
                    static_cast<unsigned>(rv), static_cast<unsigned>(rp), static_cast<long>(why),
                    why == 1 ? " runtime/hooks no listos" :
                    why == 2 ? " adaptador/Add ya activo" :
                    why == 3 ? " politica claim/exclusion" : "");
        }
    }

    if (InterlockedExchange(&g_enetMatchTracePending, 0) != 0) {
        const bool coldPending = (InterlockedCompareExchange(&g_enetColdStarted, 0, 0) == 0);
        if (coldPending) {
            LogInfo("[ENET-COLD] MatchDevice recibido durante boot guard: VID:PID=0x%04X:0x%04X "
                            "(almacenado pendiente; sin motor/USB/chipset).",
                    static_cast<unsigned>(InterlockedCompareExchange(&g_enetMatchTraceVid, 0, 0)),
                    static_cast<unsigned>(InterlockedCompareExchange(&g_enetMatchTracePid, 0, 0)));
        } else {
            LogInfo("[ENET] MatchDevice: VID:PID=0x%04X:0x%04X (reservado para AddDevice).",
                    static_cast<unsigned>(InterlockedCompareExchange(&g_enetMatchTraceVid, 0, 0)),
                    static_cast<unsigned>(InterlockedCompareExchange(&g_enetMatchTracePid, 0, 0)));
        }
    }
}

static void EnetColdTickPassive() {
    if (!UsbEnet_IsReadyForUsb()) return;
    const DWORD nowCold = AnyLink_NowMs();
    const bool guardConfigured = UsbBt_BootGuardConfigured();
    const bool guardReady = guardConfigured && UsbBt_BootGuardReadyForEnet();
    if (!guardReady) return;

    // Sonda [ENET-COLD] en curso: avanzar reintentos espaciados 2.5 s sobre el
    // mismo hub/puerto allowlist (sin rescan global).
    if (InterlockedCompareExchange(&g_enetColdActive, 0, 0) != 0) {
        EnetColdProbeContinue(static_cast<uint32_t>(nowCold));
        return;
    }

    const bool coldBoot = UsbBt_BootGuardColdBoot();
    const bool usbdReg = (InterlockedCompareExchange(&g_enetUsbdRegistered, 0, 0) != 0);
    const bool haveActive = (ActiveNode() != NULL);
    const bool addPend = (InterlockedCompareExchange(&g_enetAddReq, 0, 0) != 0);
    const bool matchOrAddDelivered = haveActive || addPend ||
        (InterlockedCompareExchange(&g_enetPending, 0, 0) != 0);
    const bool voiceBusy = (AmpJack_IsVoiceHooksBusy() != 0);
    const unsigned int voiceDone = AmpJack_GetVoiceHooksDoneAtMs();
    const bool voiceDoneKnown = (voiceDone != 0u && !voiceBusy);
    const bool voiceFallback = !voiceDoneKnown && UsbEnetLogic_VoiceDeferredFallbackReady(
        voiceBusy, voiceDoneKnown, g_enetGuardReleaseMs != 0,
        static_cast<uint32_t>(g_enetGuardReleaseMs), static_cast<uint32_t>(nowCold), 6000u);
    const bool effectiveVoiceReady = voiceDoneKnown || voiceFallback;
    const uint32_t effectiveVoiceMs = voiceDoneKnown
        ? static_cast<uint32_t>(voiceDone)
        : static_cast<uint32_t>(g_enetGuardReleaseMs);
    const bool coldScanDone = (InterlockedCompareExchange(&g_enetColdScanDone, 0, 0) != 0);

    // [ENET-COLD]: una unica pasada pasiva tras boot guard + margen 1500 ms +
    // hooks de voz cerrados + 2.5 s (o fallback 6 s si un dash custom difiere voz),
    // y solo si USBD no entrego ya el adaptador.
    // La exclusion con BT usa el unico propietario atomico NONE/BT/ENET
    // (UsbColdOwnerPolicy); una operacion de reenumeracion activa la pausa de 1.5 s.
    if (!UsbEnetLogic_ColdProbeAllowed(
            guardConfigured, guardReady, coldBoot,
            g_enetGuardReleaseMs != 0,
            static_cast<uint32_t>(g_enetGuardReleaseMs),
            static_cast<uint32_t>(nowCold),
            1500u,
            effectiveVoiceReady,
            effectiveVoiceMs,
            2500u,
            matchOrAddDelivered)) {
        return;
    }
    if (!UsbEnetLogic_ShouldColdScanOnce(guardConfigured, guardReady, usbdReg,
                                        haveActive, addPend, coldScanDone)) {
        return;
    }
    if (!UsbEnetColdRetryPolicy::LateHubRecheckReady(
            g_enetColdNextRecheckMs != 0u,
            static_cast<uint32_t>(nowCold),
            static_cast<uint32_t>(g_enetColdNextRecheckMs))) {
        return;
    }
    if (g_enetColdEligibleMs == 0u) {
        g_enetColdEligibleMs = nowCold;
    }
    // Esperar solo mientras BT-COLD ejecuta su sonda/reenumeracion USB activa
    // (sin bloquear durante los 10+ s de carga de firmware/HCI) con tope 4 s.
    if (UsbEnetColdRetryPolicy::ShouldDeferForBt(
            UsbBt_IsColdUsbReenumBusy(),
            static_cast<uint32_t>(g_enetColdEligibleMs),
            static_cast<uint32_t>(nowCold),
            USB_ENET_COLD_BT_DEFER_MAX_MS)) {
        return;
    }
    if (!UsbCold_Acquire(USB_COLD_OWNER_ENET)) {
        // Turno ocupado por BT-COLD/BT-RECOVER o por su pausa real de 1.5 s:
        // se reintenta en otro tick sin tocar USB y sin bucle de resets.
        return;
    }

    g_enetColdNextRecheckMs = 0u;
    InterlockedExchange(&g_enetColdActive, 1);
    LogInfo("[ENET-COLD] Sonda pasiva unica RootHub->PortNode tras boot guard+margen+ "
            "hooks de voz (voiceDone=%u, propietario=ENET, exclusiones 045E/08/09/E0; "
            "solo Ethernet allowlist verificado por HW EP0 via MatchDevice).",
            static_cast<unsigned>(voiceDone));
    EnetColdScanResult scan = EnetColdScanPassiveOnce();
    bool didReset = false;
    if (scan.candidateFound) {
        g_enetColdProbe.haveCandidate = true;
        g_enetColdProbe.hwVerified = scan.hwVerified;
        g_enetColdProbe.usedCacheFallback = scan.usedCacheFallback;
        g_enetColdProbe.isCompositeParent = scan.isCompositeParent;
        g_enetColdProbe.validChildren = scan.validChildren;
        g_enetColdProbe.hub = scan.hub;
        g_enetColdProbe.rootHub = scan.rootHub;
        g_enetColdProbe.node = scan.node;
        g_enetColdProbe.ctrl = scan.ctrl;
        g_enetColdProbe.port = scan.port;
        g_enetColdProbe.depth = scan.depth;
        g_enetColdProbe.vid = scan.vid;
        g_enetColdProbe.pid = scan.pid;
        g_enetColdProbe.bcd = scan.bcd;
        memcpy(g_enetColdProbe.path, scan.path, sizeof(scan.path));
        g_enetColdProbe.attempts = 0u;
        g_enetColdProbe.nextRetryMs = 0u;
        LogInfo("[ENET-COLD] Candidato allowlist aislado (c=%u, p=%u, d=%d, VID=%04X:%04X); "
                "iniciando intento quirurgico 1/%u (reoferta de puerto o UsbdResetDevice).",
                static_cast<unsigned>(scan.ctrl), static_cast<unsigned>(scan.port),
                scan.depth, static_cast<unsigned>(scan.vid), static_cast<unsigned>(scan.pid),
                static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS));
        didReset = EnetColdSurgicalAttempt();
        const bool claimed = EnetColdAlreadyClaimed();
        if (claimed) {
            LogInfo("[ENET-COLD] AddDevice/Match recibido tras intento 1/%u; reintentos cancelados.",
                    static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS));
            EnetColdProbeFinish();
        } else if (g_enetColdProbe.attempts >= USB_ENET_COLD_MAX_ATTEMPTS) {
            LogInfo("[ENET-COLD] %u/%u intentos agotados sin AddDevice; sonda finalizada.",
                    static_cast<unsigned>(g_enetColdProbe.attempts),
                    static_cast<unsigned>(USB_ENET_COLD_MAX_ATTEMPTS));
            EnetColdProbeFinish();
        } else {
            g_enetColdProbe.nextRetryMs =
                UsbEnetColdRetryPolicy::NextRetryAt(static_cast<uint32_t>(nowCold));
            LogInfo("[ENET-COLD] Sin AddDevice aun; hasta 2 reintentos quirurgicos mas "
                    "espaciados %u ms solo sobre c=%u p=%u allowlist (sin rescan global).",
                    static_cast<unsigned>(USB_ENET_COLD_RETRY_MS),
                    static_cast<unsigned>(scan.ctrl), static_cast<unsigned>(scan.port));
        }
    } else {
        if (UsbEnetColdRetryPolicy::ShouldScheduleLateHubRecheck(
                false, scan.claimedSkippedCount, g_enetColdLateRechecks)) {
            ++g_enetColdLateRechecks;
            g_enetColdNextRecheckMs = nowCold + USB_ENET_COLD_LATE_RECHECK_MS;
            LogInfo("[ENET-COLD] Sin adaptador Ethernet allowlist en pasada %u; "
                    "re-comprobacion pasiva en %u ms (0 resets).",
                    static_cast<unsigned>(g_enetColdLateRechecks),
                    static_cast<unsigned>(USB_ENET_COLD_LATE_RECHECK_MS));
            InterlockedExchange(&g_enetColdActive, 0);
        } else {
            if (scan.claimedSkippedCount > 0u) {
                LogInfo("[ENET-COLD] Solo se hallaron %u nodo(s) Ethernet allowlist ya reclamados; "
                        "0 resets por seguridad (sin reoferta sobre nodos reclamados).",
                        static_cast<unsigned>(scan.claimedSkippedCount));
            } else {
                LogInfo("[ENET-COLD] Sin adaptador Ethernet allowlist verificado en RootHub->PortNode; "
                        "escaneo pasivo completado con 0 resets y sin tocar USB.");
            }
            g_enetColdNextRecheckMs = 0u;
            InterlockedExchange(&g_enetColdScanDone, 1);
            InterlockedExchange(&g_enetColdActive, 0);
        }
    }
    if (didReset) {
        InterlockedExchange(&g_enetColdLastEndMs, static_cast<LONG>(AnyLink_NowMs()));
    }
    UsbCold_Release(USB_COLD_OWNER_ENET, didReset);
}

void UsbEnet_Shutdown() {
    InterlockedExchange(&g_enetRuntimeActive, 0);
    InterlockedExchange(&g_enetWorkerStop, 1);
    if (g_enetWorkerThread) {
        if (WaitForSingleObject(g_enetWorkerThread, 3000u) != WAIT_OBJECT_0) {
            LogError("[ENET] Shutdown: cierre USBD pendiente; se conserva el nodo hasta su completado.");
            UsbEnetHooks_DeactivateInterface();
            return;
        }
        CloseHandle(g_enetWorkerThread);
        g_enetWorkerThread = NULL;
    }
    InterlockedExchange(&g_enetAddReq, 0);
    InterlockedExchange(&g_enetRemoveReq, 0);

    UsbEnetHooks_DeactivateInterface();
    InterlockedExchange(&g_enetColdActive, 0);
    InterlockedExchange(&g_enetColdScanDone, 1);
    g_enetColdNextRecheckMs = 0u;
    g_enetColdProbe.haveCandidate = false;
    UsbEnetHooks_Remove();
    InterlockedExchange(&g_enetActiveNode, 0);
    InterlockedExchange(&g_enetAdded, 0);
    InterlockedExchange(&g_enetEngineInited, 0);
    InterlockedExchange(&g_enetPending, 0);
    if (InterlockedCompareExchange(&g_enetBootEnabled, 0, 0))
        SetState(ANYLINK_ENET_WAITING_ADAPTER); // se reinicia en el proximo arranque
}

bool UsbEnet_IsReadyForUsb() {
    return InterlockedCompareExchange(&g_enetRuntimeActive, 0, 0) != 0 &&
           UsbEnetHooks_IsInstalled();
}

bool UsbEnet_IsColdProbeActive() {
    return InterlockedCompareExchange(&g_enetColdActive, 0, 0) != 0;
}

unsigned int UsbEnet_GetLastColdProbeEndMs() {
    return static_cast<unsigned int>(InterlockedCompareExchange(&g_enetColdLastEndMs, 0, 0));
}

// Para AmpJack xw: no re-ofrecer puertos USBD mientras ENET-COLD este activo,
// el boot guard retenga el motor, o exista un adaptador Ethernet gestionado o
// en transicion. Si ENET esta deshabilitado, no bloquea nada.
bool UsbEnet_BlocksUsbdRescan() {
    if (!InterlockedCompareExchange(&g_enetBootEnabled, 0, 0)) return false;
    if (!InterlockedCompareExchange(&g_enetRuntimeActive, 0, 0)) return false;
    if (InterlockedCompareExchange(&g_enetColdActive, 0, 0) != 0) return true;
    if (UsbCold_IsBlocked(USB_COLD_OWNER_ENET)) return true;
    if (InterlockedCompareExchange(&g_enetColdStarted, 0, 0) == 0) return true;
    if (!UsbBt_BootGuardConfigured() || !UsbBt_BootGuardReadyForEnet()) return true;
    if (ActiveNode() != NULL) return true;
    if (InterlockedCompareExchange(&g_enetPending, 0, 0) != 0) return true;
    if (InterlockedCompareExchange(&g_enetAddReq, 0, 0) != 0) return true;
    if (InterlockedCompareExchange(&g_enetRemoveReq, 0, 0) != 0) return true;
    return false;
}

bool UsbEnet_IsSupported(const unsigned char* ifDesc, const unsigned char* devDesc) {
    if (!ifDesc || !devDesc) return false;
    bool needsCfgSwitch = false;
    return UsbEnetLogic_ShouldClaimEx(HostReadU16LE(devDesc + 8), HostReadU16LE(devDesc + 10),
                                      HostReadU16LE(devDesc + 12), devDesc[4], devDesc[17], ifDesc[2], ifDesc[5],
                                      ifDesc[6], &needsCfgSwitch);
}

bool UsbEnet_MatchDevice(const unsigned char* ifDesc, const unsigned char* devDesc) {
    if (!ifDesc || !devDesc) return false;
    // Diagnostico DPC-safe (solo atomos): anota por que se descarta un
    // adaptador allowlist para registrarlo luego en TickPassive (nunca log en DPC).
    const u16 vid = HostReadU16LE(devDesc + 8);
    const u16 pid = HostReadU16LE(devDesc + 10);
    const u16 bcd = HostReadU16LE(devDesc + 12);
    const u8 devClass = devDesc[4];
    const u8 numConfigs = devDesc[17];
    const u8 ifNum = ifDesc[2];
    const u8 ifClass = ifDesc[5];
    const u8 ifSub = ifDesc[6];
    bool needsCfgSwitch = false;
    const bool claimCandidate = UsbEnetLogic_ShouldClaimEx(
        vid, pid, bcd, devClass, numConfigs, ifNum, ifClass, ifSub, &needsCfgSwitch);
    if (!claimCandidate) return false;
    if (InterlockedCompareExchange(&g_enetRuntimeActive, 0, 0) == 0) {
        InterlockedExchange(&g_enetMatchRejectVid, static_cast<LONG>(vid));
        InterlockedExchange(&g_enetMatchRejectPid, static_cast<LONG>(pid));
        InterlockedExchange(&g_enetMatchRejectReason, 1);
        InterlockedExchange(&g_enetMatchRejectPending, 1);
        return false;
    }

    // UsbColdOwner controla solo los resets, nunca el Match que estos inducen.
    // Una sola reserva atomica, sin consultar ni inicializar el chipset.
    const LONG sig = static_cast<LONG>(UsbEnetLifecyclePolicy::MatchKey(vid, pid));
    if (ActiveNode() != NULL || InterlockedCompareExchange(&g_enetPending, sig, 0) != 0) {
        InterlockedExchange(&g_enetMatchRejectVid, static_cast<LONG>(vid));
        InterlockedExchange(&g_enetMatchRejectPid, static_cast<LONG>(pid));
        InterlockedExchange(&g_enetMatchRejectReason, 2);
        InterlockedExchange(&g_enetMatchRejectPending, 1);
        return false;
    }
    InterlockedExchange(&g_enetPendingNeedsCfgSwitch, needsCfgSwitch ? 1 : 0);
    InterlockedExchange(&g_enetPendingNumConfigs, static_cast<LONG>(numConfigs));
    InterlockedExchange(&g_enetMatchTraceVid, static_cast<LONG>(vid));
    InterlockedExchange(&g_enetMatchTracePid, static_cast<LONG>(pid));
    InterlockedExchange(&g_enetMatchTracePending, 1);
    return true;
}

bool UsbEnet_TryQueueAddDevice(void* deviceNode, const void* driver, u16 vid, u16 pid, u16 bcd) {
    if (!deviceNode || !UsbEnetLifecyclePolicy::AddCallbackQueued(
            static_cast<u32>(InterlockedCompareExchange(&g_enetPending, 0, 0)), vid, pid))
        return false;
    const LONG key = NodeKey(deviceNode);
    // Productor unico (callbacks USBD): Match solo reserva con el slot libre.
    // Mantener la reserva hasta que el nodo y los metadatos esten publicados.
    InterlockedExchange(&g_enetActiveNode, key);
    g_enetDriverObject = driver;
    InterlockedExchange(&g_enetActiveVid, vid);
    InterlockedExchange(&g_enetActivePid, pid);
    InterlockedExchange(&g_enetActiveBcd, bcd);
    InterlockedExchange(&g_enetActiveNeedsCfgSwitch,
                        InterlockedExchange(&g_enetPendingNeedsCfgSwitch, 0));
    InterlockedExchange(&g_enetActiveNumConfigs,
                        InterlockedExchange(&g_enetPendingNumConfigs, 0));
    if (InterlockedCompareExchange(&g_enetColdStarted, 0, 0) == 0) {
        InterlockedExchange(&g_enetAddDuringGuard, 1);
    }
    InterlockedExchange(&g_enetAddReq, key);
    InterlockedExchange(&g_enetPending, 0);
    return true;
}

void UsbEnet_RemoveDevice(void* deviceNode) {
    // Contexto USBD/DPC: solo encolar retirada al worker pasivo.
    if (!deviceNode) return;
    if (ActiveNode() != deviceNode) return;
    InterlockedExchange(&g_enetRemoveReq, NodeKey(deviceNode));
}

bool UsbEnet_IsDevice(void* deviceNode) {
    return deviceNode != NULL && ActiveNode() == deviceNode &&
        (g_UsbEnet.DeviceNode == deviceNode ||
         InterlockedCompareExchange(&g_enetAddReq, 0, 0) == NodeKey(deviceNode));
}

bool UsbEnet_IsRemoving() {
    return InterlockedCompareExchange(&g_enetRemoveReq, 0, 0) != 0;
}

bool UsbEnet_GetRuntimeStatus(UsbEnetRuntimeStatus& out) {
    memset(&out, 0, sizeof(out));
    const LONG bootEnabled = InterlockedCompareExchange(&g_enetBootEnabled, 0, 0);
    const LONG configured = InterlockedCompareExchange(&g_enetConfigured, 0, 0);
    out.enabled = bootEnabled ? 1u : 0u;
    out.configured = configured ? 1u : 0u;
    out.restartRequired = (out.enabled != out.configured) ? 1u : 0u;
    out.state = static_cast<unsigned int>(InterlockedCompareExchange(&g_enetState, 0, 0));
    out.lastError = static_cast<int>(InterlockedCompareExchange(&g_enetLastError, 0, 0));
    _snprintf(out.chipset, sizeof(out.chipset) - 1u, "%s", g_enetChipName);
    out.chipset[sizeof(out.chipset) - 1u] = '\0';
    if (out.state == ANYLINK_ENET_HOOK_CONFLICT) {
        _snprintf(out.conflictFunction, sizeof(out.conflictFunction) - 1u, "%s", g_enetConflict);
        out.conflictFunction[sizeof(out.conflictFunction) - 1u] = '\0';
    }

    const bool activeAttached = (g_UsbEnet.DeviceAttached != 0) && (ActiveNode() != NULL) &&
        !UsbEnet_IsRemoving();
    out.attached = activeAttached ? 1u : 0u;
    if (activeAttached) {
        out.vendorId = static_cast<unsigned short>(InterlockedCompareExchange(&g_enetActiveVid, 0, 0));
        out.productId = static_cast<unsigned short>(InterlockedCompareExchange(&g_enetActivePid, 0, 0));
        out.linkState = g_UsbEnet.LinkState;
        out.linkUp = (g_UsbEnet.LinkState & 0x00000001u) ? 1u : 0u;
        out.fullDuplex = (g_UsbEnet.LinkState & 0x00000008u) ? 1u : 0u;
        const uint32_t mbps = UsbEnetLogic_LinkSpeedMbps(g_UsbEnet.LinkState);
        out.speedMbps = (mbps >= 1000u) ? 255u : static_cast<unsigned char>(mbps);
        memcpy(out.mac, g_UsbEnet.NodeId._ab, 6);
        out.rxBytes = static_cast<unsigned int>(
            g_UsbEnet.Stats.ReceiveBytes[0] + g_UsbEnet.Stats.ReceiveBytes[1] +
            g_UsbEnet.Stats.ReceiveBytes[2] + g_UsbEnet.Stats.ReceiveBytes[3] +
            g_UsbEnet.Stats.ReceiveBytes[4]);
        out.txBytes = static_cast<unsigned int>(g_UsbEnet.Stats.TransmitBytes);
        out.rxPackets = g_UsbEnet.Stats.ReceiveFrameCount[0] + g_UsbEnet.Stats.ReceiveFrameCount[1] +
                        g_UsbEnet.Stats.ReceiveFrameCount[2] + g_UsbEnet.Stats.ReceiveFrameCount[3] +
                        g_UsbEnet.Stats.ReceiveFrameCount[4];
        out.txPackets = g_UsbEnet.Stats.TransmitFrameCount;
        out.errors = g_UsbEnet.Stats.TransmitUnderrunErrorCount +
                     g_UsbEnet.Stats.TransmitOtherErrorCount +
                     g_UsbEnet.Stats.ReceiveOverrunErrorCount +
                     g_UsbEnet.Stats.ReceiveShortOrCollisionCount +
                     g_UsbEnet.Stats.ReceiveOtherErrorCount;

        bool ready = false;
        __try {
            ready = (g_UsbEnetChipset != NULL) && g_UsbEnetChipset->IsReady(&g_UsbEnet);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ready = false;
        }
        if (ready && out.linkUp) out.state = ANYLINK_ENET_CONNECTED;
        else if (ready) out.state = ANYLINK_ENET_LINK_DOWN;
        else out.state = ANYLINK_ENET_INITIALIZING;
    } else if (out.state == ANYLINK_ENET_CONNECTED || out.state == ANYLINK_ENET_LINK_DOWN ||
               out.state == ANYLINK_ENET_INITIALIZING) {
        out.state = ANYLINK_ENET_WAITING_ADAPTER;
    }

    const char* text = "Desactivado";
    switch (out.state) {
        case ANYLINK_ENET_UNSUPPORTED: text = "No disponible (kernel != 17559)"; break;
        case ANYLINK_ENET_HOOK_CONFLICT: text = "Conflicto de hook"; break;
        case ANYLINK_ENET_WAITING_ADAPTER: text = "Esperando adaptador"; break;
        case ANYLINK_ENET_INITIALIZING: text = "Inicializando"; break;
        case ANYLINK_ENET_LINK_DOWN: text = "Enlace caido (sin cable)"; break;
        case ANYLINK_ENET_CONNECTED: text = "Conectado"; break;
        default: text = "Desactivado"; break;
    }
    _snprintf(out.stateText, sizeof(out.stateText) - 1u, "%s", text);
    out.stateText[sizeof(out.stateText) - 1u] = '\0';
    return true;
}
