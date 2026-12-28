// SPDX-License-Identifier: GPL-3.0-or-later
#include <xtl.h>
#include "nic_arbiter.h"
#include "logger.h"

namespace {

enum NicPoint {
    NP_UNICAST = 0, NP_ATTACH, NP_DETACH, NP_XMIT, NP_GROUP,
    NP_FLUSH, NP_LINK, NP_STATS, NP_GETOPT, NP_SETOPT, NP_COUNT
};
static const u32 kOrdinals[NP_COUNT] = { 513u, 514u, 515u, 516u, 517u, 518u, 520u, 521u, 522u, 523u };
static const u32 kStubWords = 32u;

typedef void (*PfnUnicast)(u32 interfaces, u8* mac, int index);
typedef void (*PfnAttach)(u32* request, void** outClient);
typedef void (*PfnClient)(void* client);
typedef void (*PfnXmit)(void* client, u32 queue, u8* frame, u32 len, void* cookie);
typedef LONG (*PfnGroup)(void* client, u8* mac, int add);
typedef u32  (*PfnLink)(u32 interfaces);
typedef void (*PfnStats)(u32 interfaces, void* counters);
typedef LONG (*PfnGetOpt)(void* client, u32 option, u8* value, u32* len);
typedef LONG (*PfnSetOpt)(void* client, u32 option, const u8* value, u32 len);

enum { HOOKS_NONE = 0, HOOKS_BUSY = 1, HOOKS_READY = 2, HOOKS_FAILED = 3 };

NicTurn g_turn = { false, NIC_OWNER_ENET, NIC_OWNER_NONE };
volatile LONG g_usbCableUp = 0;
volatile LONG g_hookState = HOOKS_NONE;
const NicWifiOps* volatile g_wifi = NULL;
TrampolineHookRecord g_record[NP_COUNT];
u32 g_patched[NP_COUNT][4];             // lo que quedo escrito en cada punto
void* volatile g_second[NP_COUNT];      // detour de USB Ethernet, o NULL

// Hueco ejecutable para los diez trampolines (32 palabras cada uno).
#define NIC_NOP4  __emit(0x60000000); __emit(0x60000000); __emit(0x60000000); __emit(0x60000000);
#define NIC_NOP32 NIC_NOP4 NIC_NOP4 NIC_NOP4 NIC_NOP4 NIC_NOP4 NIC_NOP4 NIC_NOP4 NIC_NOP4
__declspec(naked) void TrampolinePool() {
    NIC_NOP32 NIC_NOP32 NIC_NOP32 NIC_NOP32 NIC_NOP32
    NIC_NOP32 NIC_NOP32 NIC_NOP32 NIC_NOP32 NIC_NOP32
}

void* Original(int point) { return g_record[point].execStubAddress; }

// El siguiente tras el Wi-Fi: USB Ethernet si esta apuntado, o el kernel.
void* Following(int point) {
    void* second = g_second[point];
    return second ? second : Original(point);
}

void EnterUnicast(u32 interfaces, u8* mac, int index) {
    reinterpret_cast<PfnUnicast>(Following(NP_UNICAST))(interfaces, mac, index);
    const NicWifiOps* w = g_wifi;
    if (w && mac) w->unicast(mac, index);
}

void EnterAttach(u32* request, void** outClient) {
    const NicWifiOps* w = g_wifi;
    const u32 interfaces = request ? request[0] : 0u;
    if (w) w->attachBegin();
    reinterpret_cast<PfnAttach>(Following(NP_ATTACH))(request, outClient);
    if (w) w->attachEnd(outClient ? *outClient : NULL, interfaces);
}

void EnterDetach(void* client) {
    const NicWifiOps* w = g_wifi;
    if (w) w->detachBegin(client);
    reinterpret_cast<PfnClient>(Following(NP_DETACH))(client);
    if (w) w->detachEnd();
}

void EnterXmit(void* client, u32 queue, u8* frame, u32 len, void* cookie) {
    const NicWifiOps* w = g_wifi;
    if (w && w->xmit(client, frame, len, cookie)) return;
    reinterpret_cast<PfnXmit>(Following(NP_XMIT))(client, queue, frame, len, cookie);
}

LONG EnterGroup(void* client, u8* mac, int add) {
    const LONG status = reinterpret_cast<PfnGroup>(Following(NP_GROUP))(client, mac, add);
    const NicWifiOps* w = g_wifi;
    if (w && mac && status >= 0) w->group(mac, add != 0);
    return status;
}

void EnterFlush(void* client) {
    reinterpret_cast<PfnClient>(Following(NP_FLUSH))(client);
}

u32 EnterLink(u32 interfaces) {
    const NicWifiOps* w = g_wifi;
    u32 bits = 0u;
    if (w && w->link(&interfaces, &bits)) return bits;
    return reinterpret_cast<PfnLink>(Following(NP_LINK))(interfaces);
}

void EnterStats(u32 interfaces, void* counters) {
    reinterpret_cast<PfnStats>(Following(NP_STATS))(interfaces, counters);
    const NicWifiOps* w = g_wifi;
    if (w && counters) w->stats(interfaces, counters);
}

LONG EnterGetOpt(void* client, u32 option, u8* value, u32* len) {
    const NicWifiOps* w = g_wifi;
    LONG status = 0;
    if (w && w->getOpt(client, option, value, len, &status)) return status;
    return reinterpret_cast<PfnGetOpt>(Following(NP_GETOPT))(client, option, value, len);
}

LONG EnterSetOpt(void* client, u32 option, const u8* value, u32 len) {
    return reinterpret_cast<PfnSetOpt>(Following(NP_SETOPT))(client, option, value, len);
}

void* const kEntry[NP_COUNT] = {
    reinterpret_cast<void*>(&EnterUnicast), reinterpret_cast<void*>(&EnterAttach),
    reinterpret_cast<void*>(&EnterDetach),  reinterpret_cast<void*>(&EnterXmit),
    reinterpret_cast<void*>(&EnterGroup),   reinterpret_cast<void*>(&EnterFlush),
    reinterpret_cast<void*>(&EnterLink),    reinterpret_cast<void*>(&EnterStats),
    reinterpret_cast<void*>(&EnterGetOpt),  reinterpret_cast<void*>(&EnterSetOpt)
};

int PointOf(const void* target) {
    if (target) {
        for (int i = 0; i < NP_COUNT; ++i) {
            if (g_record[i].targetAddress == target) return i;
        }
    }
    return -1;
}

bool Intact(int i) {
    const u32* at = g_record[i].targetAddress;
    if (!g_record[i].active || !IsMemoryAddressValid(at) || !IsMemoryAddressValid(at + 3)) return false;
    return memcmp(at, g_patched[i], sizeof(g_patched[i])) == 0;
}

// Deja un punto como estaba, salvo que otro plugin haya escrito encima.
void Restore(int i) {
    if (g_record[i].active && Intact(i)) RestoreChainedTrampoline(g_record[i]);
    g_record[i].active = false;
}

bool InstallAll() {
    u32* const pool = reinterpret_cast<u32*>(reinterpret_cast<void*>(&TrampolinePool));
    for (int i = 0; i < NP_COUNT; ++i) {
        void* target = ResolveModuleExport("xboxkrnl.exe", kOrdinals[i]);
        // EnterX puede ejecutarse en cuanto se escriba el salto: el registro
        // queda completo antes de esa escritura.
        if (!target || !InstallChainedTrampoline(target, kEntry[i], pool + i * kStubWords,
                                                 kStubWords, g_record[i])) {
            LogError("[NET] No se pudo enganchar el punto de red %u del kernel; se deja todo como estaba.",
                     static_cast<unsigned>(kOrdinals[i]));
            while (--i >= 0) Restore(i);
            return false;
        }
        memcpy(g_patched[i], target, sizeof(g_patched[i]));
    }
    LogInfo("[NET] Puntos de red del kernel enganchados una sola vez para Wi-Fi y USB Ethernet.");
    return true;
}

// La piden USB Ethernet y el Wi-Fi, cada uno desde su hilo: instala el primero.
bool EnsureHooks() {
    for (int waits = 0; waits < 300; ++waits) {
        const LONG was = InterlockedCompareExchange(&g_hookState, HOOKS_BUSY, HOOKS_NONE);
        if (was == HOOKS_NONE) {
            const bool ok = InstallAll();
            InterlockedExchange(&g_hookState, ok ? HOOKS_READY : HOOKS_FAILED);
            return ok;
        }
        if (was != HOOKS_BUSY) return was == HOOKS_READY;
        Sleep(10);
    }
    return false;
}

} // namespace

void NicArbiter_Configure(bool shared) { NicTurn_Init(&g_turn, shared); }
bool NicArbiter_IsShared() { return g_turn.shared; }
bool NicArbiter_MayRun(NicOwner who) { return NicTurn_MayRun(&g_turn, who); }
bool NicArbiter_Acquire(NicOwner who) { return NicTurn_Acquire(&g_turn, who); }
void NicArbiter_Release(NicOwner who) { NicTurn_Release(&g_turn, who); }
void NicArbiter_SetWanted(NicOwner who) { NicTurn_SetWanted(&g_turn, who); }
NicOwner NicArbiter_Holder() { return NicTurn_Holder(&g_turn); }
void NicArbiter_ReportUsbCable(bool up) { InterlockedExchange(&g_usbCableUp, up ? 1 : 0); }
bool NicArbiter_UsbCableUp() { return InterlockedCompareExchange(&g_usbCableUp, 0, 0) != 0; }

bool NicArbiter_HookPoint(void* target, void* detour, void* stub, u32 stubWords,
                          TrampolineHookRecord& record) {
    if (!g_turn.shared) return InstallChainedTrampoline(target, detour, stub, stubWords, record);
    memset(&record, 0, sizeof(record));
    if (!detour || !EnsureHooks()) return false;
    const int i = PointOf(target);
    if (i < 0) return false;
    record = g_record[i];
    __lwsync();
    g_second[i] = detour;
    return true;
}

bool NicArbiter_UnhookPoint(void* target) {
    if (!g_turn.shared) return false;
    const int i = PointOf(target);
    if (i >= 0) g_second[i] = NULL;
    return true;
}

void* NicArbiter_EntryDetour(void* target, void* detour) {
    if (!g_turn.shared) return detour;
    const int i = PointOf(target);
    return i >= 0 ? kEntry[i] : detour;
}

bool NicArbiter_StartWifi(const NicWifiOps* ops) {
    if (!g_turn.shared || !ops || !EnsureHooks()) return false;
    __lwsync();
    g_wifi = ops;
    return true;
}

bool NicArbiter_HooksIntact() {
    if (InterlockedCompareExchange(&g_hookState, 0, 0) != HOOKS_READY) return false;
    for (int i = 0; i < NP_COUNT; ++i) {
        if (!Intact(i)) return false;
    }
    return true;
}

u32 NicArbiter_ConsoleLink(u32 interfaces) {
    void* fn = InterlockedCompareExchange(&g_hookState, 0, 0) == HOOKS_READY
        ? Original(NP_LINK) : ResolveModuleExport("xboxkrnl.exe", kOrdinals[NP_LINK]);
    return fn ? reinterpret_cast<PfnLink>(fn)(interfaces) : 0u;
}

void NicArbiter_Shutdown() {
    if (InterlockedCompareExchange(&g_hookState, 0, 0) != HOOKS_READY) return;
    // Si uno de los dos no pudo cerrar, sigue necesitando los ganchos.
    if (NicTurn_Holder(&g_turn) != NIC_OWNER_NONE) return;
    for (int i = 0; i < NP_COUNT; ++i) {
        if (g_second[i]) return;
    }
    for (int i = NP_COUNT - 1; i >= 0; --i) Restore(i);
    InterlockedExchange(&g_hookState, HOOKS_FAILED);
}
