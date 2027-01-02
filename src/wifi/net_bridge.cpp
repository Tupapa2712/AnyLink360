// SPDX-License-Identifier: GPL-3.0-or-later
#include <xtl.h>
#include <ppcintrinsics.h>
#include "net_bridge.h"
#include "net_bridge_core.h"
#include "../anylink_time.h"
#include "../clock_sync.h"
#include "../logger.h"
#include "../nic_arbiter.h"

typedef struct _XBOX_KRNL_VERSION_NET {
    WORD Major, Minor, Build, Qfe;
} XBOX_KRNL_VERSION_NET;

extern "C" {
    extern XBOX_KRNL_VERSION_NET* XboxKrnlVersion;
    PVOID   __stdcall ExAllocatePool(ULONG bytes);
    BYTE    __stdcall KfAcquireSpinLock(ULONG* lock);
    VOID    __stdcall KfReleaseSpinLock(ULONG* lock, BYTE level);
    BYTE    __stdcall KeRaiseIrqlToDpcLevel(VOID);
    VOID    __stdcall KfLowerIrql(BYTE level);
    VOID    __stdcall KeInitializeDpc(PVOID dpc, PVOID routine, PVOID context);
    BOOLEAN __stdcall KeInsertQueueDpc(PVOID dpc, PVOID a, PVOID b);
    VOID    __stdcall KeInitializeEvent(PVOID event, ULONG type, BOOLEAN state);
    LONG    __stdcall KeSetEvent(PVOID event, LONG increment, BOOLEAN wait);
    LONG    __stdcall KeWaitForSingleObject(PVOID object, ULONG reason, ULONG mode, BOOLEAN alertable, LONGLONG* timeout);
    LONG    __stdcall KeDelayExecutionThread(ULONG mode, BOOLEAN alertable, LONGLONG* interval);
    BOOLEAN __stdcall MmIsAddressValid(PVOID address);
}

namespace {

// --- Datos del kernel 17559 -------------------------------------------------
static const u32 kNicState = 0x801864B8u;           // puerto Ethernet interno
static const u32 kWantedInterfaces = 0x81A86C2Cu;   // interfaces que pide la pila
static const u32 kOffTitleMac = 0x0Cu;
static const u32 kOffGroups = 0x18u;
static const int kKernelGroups = 12;
static const u32 kOurInterface = 0x08u;
static const u32 kRetailFilter = 0x1Au;
static const u32 kLinkBits = 0x0001000Bu;           // activo, 100 Mbps, duplex completo, negociado
static const u32 kOptNodeId = 0x2F00u;
static const LONG kStatusTooSmall = static_cast<LONG>(0xC0000023u);
static const u8  kDispatch = 2u;

struct NicRequest {
    u32   interfaces;
    u32   filter;
    void* context;
    void (*onFrame)(void* context, void* eth, u32 len, u32 interfaceId, u32 cls);
    void (*onDone)(void* context, void* cookie);
    void (*onLink)(void* context);
    u32   unknown;
};
struct NicClient {
    LIST_ENTRY node;
    u32        wireless[6];
    NicRequest live;
    NicRequest asked;
};
typedef char assert_nic_client[(sizeof(NicClient) == 0x58u && FIELD_OFFSET(NicClient, live) == 0x20 &&
                                FIELD_OFFSET(NicClient, asked) == 0x3C) ? 1 : -1];

struct KernelEvent { u32 word[4]; };                // 16 bytes, mas que el KEVENT del SDK
struct KernelDpc {
    u16 type;
    u8  queuedOn;
    u8  target;                                     // CPU + 1; 0: la que encola
    u32 rest[6];
};
typedef char assert_kernel_dpc[(sizeof(KernelDpc) == 28u) ? 1 : -1];

// --- Estado -------------------------------------------------------------------
static const u32 kLinkDelayMs = 300u;       // enlace caido que ve la consola al entrar el Wi-Fi
static const u32 kScanMs = 250u;
static const u32 kCheckMs = 500u;
static const u32 kStatsMs = 30000u;
static const u32 kGoneWaitMs = 2000u;
static const u32 kDpcCpu = 2u;              // donde la consola ya hace el trabajo USB
static const u32 kDeliverBudget = 64u;

__declspec(align(16)) KernelEvent g_event;
__declspec(align(16)) KernelDpc g_dpc;
ULONG g_lock = 0;
NetBridgeCore* g_core = NULL;               // memoria del pool; no se libera
volatile LONG g_open = 0;
volatile LONG g_fault = 0;                  // excepcion llamando a un cliente
volatile LONG g_linkThread = 0;
volatile LONG g_calls[8];                   // llamadas a clientes en curso, por CPU

// Solo del hilo del Wi-Fi.
NetPreference g_prefer = NET_PREFER_ENET;
NetPreferState g_choice;
bool g_haveAdapter = false;
bool g_adapterLink = false;
u8   g_mac[6];
bool g_running = false;                     // tenemos el turno y la interfaz activa
bool g_broken = false;                      // apagado hasta reiniciar
bool g_shownLink = false;
bool g_consoleCable = false;
u32  g_startMs, g_scanMs, g_checkMs, g_statsMs, g_askedMs;
bool g_waitLogged = false;

u8 CurrentIrql() {
    u8 level;
    __asm { lbz level, 0x18(r13) }
    return level;
}

void SleepMs(u32 ms) {
    LONGLONG t = -static_cast<LONGLONG>(ms) * 10000LL;
    KeDelayExecutionThread(0u, FALSE, &t);
}

// Llamada a un cliente en DISPATCH_LEVEL, anotando en que CPU ocurre: si desde
// ahi llama a NicDetach, no hay que esperarse a si mismo.
struct CallScope {
    u8 level;
    u32 cpu;
};
void CallEnter(CallScope* s) {
    s->level = KeRaiseIrqlToDpcLevel();
    s->cpu = GetCurrentProcessorNumber() & 7u;
    InterlockedIncrement(&g_calls[s->cpu]);
}
void CallLeave(const CallScope* s) {
    InterlockedDecrement(&g_calls[s->cpu]);
    KfLowerIrql(s->level);
}

// --- Lo que necesita el nucleo --------------------------------------------------
u32 HostLock(void*) { return KfAcquireSpinLock(&g_lock); }
void HostUnlock(void*, u32 level) { KfReleaseSpinLock(&g_lock, static_cast<BYTE>(level)); }
void HostKick(void*) { KeInsertQueueDpc(&g_dpc, NULL, NULL); }
void HostWake(void*) { KeSetEvent(&g_event, 0, FALSE); }

void HostMark(void*, void* client, bool attached) {
    __try {
        NicClient* n = static_cast<NicClient*>(client);
        if (attached) {
            n->live.interfaces |= kOurInterface;
            n->asked.interfaces |= kOurInterface;
        } else {
            n->live.interfaces &= ~kOurInterface;
            n->asked.interfaces &= ~kOurInterface;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_fault, 1);
    }
}

bool HostJoined(void*, const u8* group) {
    const u8* at = reinterpret_cast<const u8*>(kNicState + kOffGroups);
    for (int i = 0; i < kKernelGroups; ++i, at += 8) {
        if (WbBe16(at) != 0u && memcmp(at + 2, group, 6) == 0) return true;
    }
    return false;
}

void HostFrame(void*, void* client, u8* eth, u32 len, u8 cls) {
    CallScope s;
    CallEnter(&s);
    __try {
        const NicRequest& r = static_cast<NicClient*>(client)->live;
        r.onFrame(r.context, eth, len, kOurInterface, cls);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_fault, 1);
    }
    CallLeave(&s);
}

void HostDone(void*, void* client, void* cookie) {
    CallScope s;
    CallEnter(&s);
    __try {
        const NicRequest& r = static_cast<NicClient*>(client)->live;
        if (r.onDone) r.onDone(r.context, cookie);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_fault, 1);
    }
    CallLeave(&s);
}

void HostLink(void*, void* client) {
    InterlockedExchange(&g_linkThread, static_cast<LONG>(GetCurrentThreadId()));
    __try {
        const NicRequest& r = static_cast<NicClient*>(client)->live;
        r.onLink(r.context);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_fault, 1);
    }
    InterlockedExchange(&g_linkThread, 0);
}

void DeliverDpc(void* dpc, void*, void*, void*) {
    if (NbCore_Deliver(g_core, kDeliverBudget)) KeInsertQueueDpc(dpc, NULL, NULL);
}

// --- Clientes ---------------------------------------------------------------
bool CodeAt(const void* fn) { return fn && MmIsAddressValid(const_cast<void*>(fn)); }

// Cliente retail completo, y el filtro con el que recibe.
bool ReadClient(void* client, u32* filter) {
    u8* raw = static_cast<u8*>(client);
    if (!raw || !MmIsAddressValid(raw) || !MmIsAddressValid(raw + sizeof(NicClient) - 1u)) return false;
    const NicClient* n = static_cast<const NicClient*>(client);
    if (n->live.filter != kRetailFilter && n->asked.filter != kRetailFilter) return false;
    if (!CodeAt(reinterpret_cast<const void*>(n->live.onFrame)) ||
        !CodeAt(reinterpret_cast<const void*>(n->live.onLink))) return false;
    *filter = n->live.filter;
    return true;
}

// Espera a que nadie use a un cliente que se va. En IRQL elevado no se puede
// dormir: gira 20 ms como mucho.
void WaitGone(void* client) {
    const u8 irql = CurrentIrql();
    const u32 began = AnyLink_NowMs();
    for (;;) {
        const u8 level = KeRaiseIrqlToDpcLevel();
        NbCore_DrainLeaving(g_core, client);
        const bool ownCall = irql >= kDispatch && g_calls[GetCurrentProcessorNumber() & 7u] != 0;
        KfLowerIrql(level);
        const bool ownLink = irql < kDispatch &&
            g_linkThread == static_cast<LONG>(GetCurrentThreadId());
        if (NbCore_Gone(g_core, client, ownLink, ownCall)) return;
        if (AnyLink_NowMs() - began >= (irql < kDispatch ? kGoneWaitMs : 20u)) break;
        if (irql < kDispatch) SleepMs(1u);
    }
    NbCore_Abandon(g_core, client);
}

void ScanClients() {
    if (!NbCore_ScanBegin(g_core)) return;
    __try {
        LIST_ENTRY* const head = reinterpret_cast<LIST_ENTRY*>(kNicState);
        LIST_ENTRY* at = head->Flink;
        for (int i = 0; i < 32 && at != head; ++i) {
            if (!at || !MmIsAddressValid(at) || !MmIsAddressValid(&at->Blink)) break;
            void* client = CONTAINING_RECORD(at, NicClient, node);
            u32 filter = 0u;
            if (ReadClient(client, &filter)) NbCore_ScanAdd(g_core, client, filter);
            at = at->Flink;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_fault, 1);
    }
    NbCore_ScanEnd(g_core);
}

// --- Lo que atiende el arbitro ---------------------------------------------------
void OpAttachBegin() { NbCore_ArriveBegin(g_core); }

void OpAttachEnd(void* client, u32) {
    u32 filter = 0u;
    bool good = false;
    __try {
        good = ReadClient(client, &filter);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        good = false;
    }
    NbCore_ArriveEnd(g_core, good ? client : NULL, filter);
    HostWake(NULL);
}

void OpDetachBegin(void* client) {
    NbCore_LeaveBegin(g_core, client);
    WaitGone(client);
}
void OpDetachEnd() { NbCore_LeaveEnd(g_core); }

bool OpXmit(void* client, const u8* frame, u32 len, void* cookie) {
    return NbCore_Xmit(g_core, client, frame, len, cookie);
}

void OpUnicast(const u8* mac, int index) {
    if (index == 0) return;
    u8 station[6];
    memcpy(station, g_core->stationMac, 6);
    NbCore_SetMacs(g_core, station, mac);
}

void OpGroup(const u8* mac, bool add) { NbCore_Group(g_core, mac, add); }

bool OpLink(u32* interfaces, u32* bits) {
    if (!g_core->active || (*interfaces & kOurInterface) == 0u) return false;
    if (g_core->linkUp) {
        *bits = kLinkBits;
        return true;
    }
    *interfaces &= ~kOurInterface;
    *bits = 0u;
    return *interfaces == 0u;               // si pregunta por mas, contesta el original
}

// Contador de 64 bits que solo garantiza alineacion a 4.
void Add64(u32* at, u64 value) {
    const u64 sum = ((static_cast<u64>(at[0]) << 32) | at[1]) + value;
    at[0] = static_cast<u32>(sum >> 32);
    at[1] = static_cast<u32>(sum);
}

void OpStats(u32 interfaces, void* counters) {
    if (!g_core->active || (interfaces & kOurInterface) == 0u) return;
    NbStats s;
    NbCore_GetStats(g_core, &s);
    u32* w = static_cast<u32*>(counters);
    Add64(w, s.txBytes);
    w[12] += s.txFrames;
    for (int i = 0; i < NB_CLASSES; ++i) {
        Add64(w + 2 + 2 * i, s.rxBytes[i]);
        w[13 + i] += s.rxFrames[i];
    }
}

bool OpGetOpt(void* client, u32 option, u8* value, u32* len, LONG* status) {
    if (option != kOptNodeId || !value || !len || !g_core->active || !NbCore_HasClient(g_core, client)) return false;
    if (*len < 6u) {
        *status = kStatusTooSmall;
    } else {
        memcpy(value, g_core->stationMac, 6);
        *status = 0;
    }
    *len = 6u;
    return true;
}

const NicWifiOps kOps = {
    OpAttachBegin, OpAttachEnd, OpDetachBegin, OpDetachEnd, OpXmit,
    OpUnicast, OpGroup, OpLink, OpStats, OpGetOpt
};

// --- Entrar y salir -----------------------------------------------------------
void TellLink(u32 budgetMs) {
    const u32 began = AnyLink_NowMs();
    for (;;) {
        const NbNotify r = NbCore_NotifyNext(g_core);
        if (r == NB_NOTIFY_NONE) return;
        if (AnyLink_NowMs() - began >= budgetMs) return;    // queda para la vuelta siguiente
        if (r == NB_NOTIFY_LATER) SleepMs(1u);
    }
}

void Break(const char* why) {
    if (g_broken) return;
    g_broken = true;
    LogError("[NET] Puente Wi-Fi apagado hasta reiniciar: %s. La consola sigue con su propia red.", why);
}

bool Start(u32 nowMs) {
    volatile u32* const wanted = reinterpret_cast<volatile u32*>(kWantedInterfaces);
    if (!MmIsAddressValid(const_cast<u32*>(wanted)) || !MmIsAddressValid(reinterpret_cast<void*>(kNicState))) {
        Break("datos del kernel no accesibles");
        return false;
    }
    if (!NicArbiter_StartWifi(&kOps)) {
        Break("no se pudieron poner los ganchos");
        return false;
    }
    if (!NicArbiter_Acquire(NIC_OWNER_WIFI)) {
        // USB Ethernet lo suelta desde su hilo en unos milisegundos.
        if (!g_waitLogged && nowMs - g_askedMs >= 10000u) {
            g_waitLogged = true;
            LogError("[NET] USB Ethernet no suelta la red tras 10 s; el Wi-Fi sigue esperando.");
        }
        return false;
    }
    if ((*wanted & kOurInterface) != 0u) {
        NicArbiter_Release(NIC_OWNER_WIFI);
        Break("otro programa ya usa la interfaz 0x08");
        return false;
    }
    u8 title[6];
    memcpy(title, reinterpret_cast<const void*>(kNicState + kOffTitleMac), 6);
    const bool known = (title[0] & 1u) == 0u && (title[0] | title[1] | title[2] | title[3] | title[4] | title[5]) != 0u;
    NbCore_SetMacs(g_core, g_mac, known ? title : NULL);
    NbCore_Activate(g_core);
    __lwsync();
    *wanted |= kOurInterface;
    __lwsync();
    g_running = true;
    g_shownLink = false;
    g_startMs = nowMs;
    g_scanMs = nowMs;
    g_statsMs = nowMs;
    ScanClients();
    LogInfo("[NET] Wi-Fi activo como red de la consola (adaptador %02X:%02X:%02X:%02X:%02X:%02X, %d clientes).",
            g_mac[0], g_mac[1], g_mac[2], g_mac[3], g_mac[4], g_mac[5], NbCore_ClientCount(g_core));
    return true;
}

void Stop(const char* why) {
    if (!g_running) return;
    NbCore_SetLink(g_core, false);
    if (!g_fault) TellLink(1000u);
    volatile u32* const wanted = reinterpret_cast<volatile u32*>(kWantedInterfaces);
    *wanted &= ~kOurInterface;
    __lwsync();
    NbCore_Deactivate(g_core);
    void* going[NB_CLIENTS];
    const int count = NbCore_LeavingList(g_core, going, NB_CLIENTS);
    for (int i = 0; i < count; ++i) WaitGone(going[i]);
    g_running = false;
    NicArbiter_Release(NIC_OWNER_WIFI);
    LogInfo("[NET] El Wi-Fi deja la red de la consola (%s; %d clientes).", why, count);
}

void LogStats() {
    NbStats s;
    NbCore_GetStats(g_core, &s);
    LogInfo("[NET] clientes=%d tx=%u (%u KB, %u descartadas, %u largas) rx: %u uni, %u multi, %u difusion (%u sin sitio, %u ajenas) avisos_directos=%u",
            NbCore_ClientCount(g_core), s.txFrames, static_cast<u32>(s.txBytes >> 10), s.txDropped, s.txOversize,
            s.rxFrames[NB_UNICAST], s.rxFrames[NB_MULTICAST], s.rxFrames[NB_BROADCAST],
            s.rxDropped, s.rxIgnored, s.doneInline);
}

} // namespace

bool NetBridge_Open(NetPreference prefer) {
    if (g_open != 0) return true;
    if (!NicArbiter_IsShared() || !XboxKrnlVersion || XboxKrnlVersion->Build != 17559) {
        LogInfo("[NET] Puente Wi-Fi no disponible en este kernel.");
        return false;
    }
    if (!g_core) {
        g_core = static_cast<NetBridgeCore*>(ExAllocatePool(sizeof(NetBridgeCore)));
        if (!g_core) {
            LogError("[NET] Sin memoria para el puente Wi-Fi (%u bytes).", static_cast<unsigned>(sizeof(NetBridgeCore)));
            return false;
        }
        const NetBridgeHost host = { NULL, HostLock, HostUnlock, HostKick, HostWake, HostMark,
                                     HostJoined, HostFrame, HostDone, HostLink };
        NbCore_Init(g_core, &host);
        KeInitializeEvent(&g_event, 1u, FALSE);     // se rearma solo
        KeInitializeDpc(&g_dpc, reinterpret_cast<PVOID>(&DeliverDpc), NULL);
        g_dpc.target = static_cast<u8>(kDpcCpu + 1u);
    }
    g_prefer = prefer;
    NetPrefer_Init(&g_choice);
    __lwsync();
    InterlockedExchange(&g_open, 1);
    LogInfo("[NET] Puente Wi-Fi listo (net_prefer=%s, %u KB).", prefer == NET_PREFER_WIFI ? "wifi" : "enet",
            static_cast<unsigned>(sizeof(NetBridgeCore) / 1024u));
    return true;
}

void NetBridge_Close() {
    if (g_open == 0) return;
    Stop("cierre");
    NicArbiter_SetWanted(NIC_OWNER_ENET);
    g_haveAdapter = false;
    g_adapterLink = false;
    InterlockedExchange(&g_open, 0);
}

void NetBridge_SetAdapter(const u8* mac) {
    if (g_open == 0) return;
    if (g_running && (!mac || memcmp(mac, g_mac, 6) != 0)) Stop("adaptador desconectado");
    g_haveAdapter = mac != NULL;
    g_adapterLink = false;
    if (mac) memcpy(g_mac, mac, 6);
}

bool NetBridge_AdapterLink() { return g_adapterLink; }

void NetBridge_SetLink(bool up) {
    if (g_open == 0) return;
    g_adapterLink = up && g_haveAdapter;
    // Que no quede trafico de la red anterior: el aviso a la consola sale en Service.
    if (!g_adapterLink && g_running) NbCore_SetLink(g_core, false);
}

void NetBridge_Service(u32 nowMs) {
    if (g_open == 0) return;
    if (InterlockedCompareExchange(&g_fault, 0, 0) != 0) Break("excepcion llamando a la pila de red");
    if (nowMs - g_checkMs >= kCheckMs) {
        g_checkMs = nowMs;
        if (g_running && !NicArbiter_HooksIntact()) Break("otro plugin cambio los ganchos de red");
        if (g_haveAdapter && !g_broken) {
            const u32 native = *reinterpret_cast<volatile u32*>(kWantedInterfaces) & ~kOurInterface;
            g_consoleCable = (NicArbiter_ConsoleLink(native) & 1u) != 0u;
        }
    }
    const bool was = g_choice.wifi;
    const bool cable = g_consoleCable || NicArbiter_UsbCableUp();
    bool mine = NetPrefer_Step(&g_choice, g_prefer, cable, g_adapterLink, nowMs);
    if (mine && !was) {
        g_askedMs = nowMs;
        g_waitLogged = false;
        LogInfo("[NET] La red pasa al Wi-Fi (cable=%d, net_prefer=%s).", cable ? 1 : 0,
                g_prefer == NET_PREFER_WIFI ? "wifi" : "enet");
    }
    if (g_broken || !g_haveAdapter) mine = false;
    if (!mine) {
        Stop(g_broken ? "fallo" : g_haveAdapter ? "vuelve el cable" : "sin adaptador");
        NicArbiter_SetWanted(NIC_OWNER_ENET);
        return;
    }
    NicArbiter_SetWanted(NIC_OWNER_WIFI);
    if (!g_running && !Start(nowMs)) return;

    if (nowMs - g_scanMs >= kScanMs) {
        g_scanMs = nowMs;
        ScanClients();
    }
    const bool up = g_adapterLink && nowMs - g_startMs >= kLinkDelayMs;
    NbCore_SetLink(g_core, up);
    if (up != g_shownLink) {
        g_shownLink = up;
        LogInfo("[NET] Enlace Wi-Fi %s para la consola.", up ? "arriba" : "abajo");
        if (up) ClockSync_NotifyLinkUp("wifi/movil-usb");    // Wi-Fi USB y movil por USB pasan por aqui
    }
    TellLink(200u);
    if (nowMs - g_statsMs >= kStatsMs) {
        g_statsMs = nowMs;
        LogStats();
    }
}

bool NetBridge_Receive(const u8* eth, u32 len) {
    return g_open != 0 && g_running && NbCore_Receive(g_core, eth, len);
}

u32 NetBridge_PopTx(u8* out, u32 cap) {
    return g_open != 0 ? NbCore_PopTx(g_core, out, cap) : 0u;
}

void NetBridge_Wait(u32 ms) {
    if (g_open == 0) {
        SleepMs(ms);
        return;
    }
    LONGLONG t = -static_cast<LONGLONG>(ms) * 10000LL;
    KeWaitForSingleObject(&g_event, 0u, 0u, FALSE, &t);
}

void NetBridge_Wake() {
    if (g_open != 0) KeSetEvent(&g_event, 0, FALSE);
}
