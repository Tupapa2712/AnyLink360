// SPDX-License-Identifier: GPL-3.0-or-later
#include <xtl.h>
#include "wifi_thread.h"
#include "wifi_sys_thread.h"
#include "net_bridge.h"
#include "net_loopback.h"
#include "../anylink_time.h"
#include "../bt_boot_guard.h"
#include "../health.h"
#include "../logger.h"
#include "../nic_arbiter.h"

extern "C" LONG __stdcall KeSetBasePriorityThread(PVOID thread, LONG increment);

namespace {

static const u32 kTickMs = 10u;
static const u32 kRetryMs = 2u;             // el USB lo tenia el Bluetooth o un mando
static const u32 kSendPerLoop = 32u;

WifiThreadConfig g_cfg = { false, false, false, false, NET_PREFER_ENET };
HANDLE g_thread = NULL;
volatile LONG g_stop = 0;
volatile LONG g_unavailable = 0;            // el puente no puede abrirse en este arranque
volatile LONG g_source = 0;                 // const WifiNetSource*: la pedida
volatile LONG g_running = 0;                // la que esta usando el hilo
volatile LONG g_retry = 0;

const WifiNetSource* AsSource(LONG v) {
    return reinterpret_cast<const WifiNetSource*>(static_cast<size_t>(static_cast<u32>(v)));
}
LONG AsLong(const WifiNetSource* s) {
    return static_cast<LONG>(reinterpret_cast<size_t>(s));
}
LONG Read(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }

// --- Red simulada (diag_net_loopback) ------------------------------------------
NetLoopback g_loop;

void LoopStart(void*, u32) {
    NetLoopback_Init(&g_loop);
    NetBridge_SetLink(true);
}

bool LoopSend(void*, const u8* eth, u32 len, u32) {
    static u8 reply[1514];
    const NetLoopback before = g_loop;
    const u32 n = NetLoopback_Handle(&g_loop, eth, len, reply, sizeof(reply));
    if (g_loop.discovers + g_loop.requests + g_loop.informs != before.discovers + before.requests + before.informs) {
        LogInfo("[NET-LOOP] DHCP de la consola: tipo %u; ofertas=%u confirmadas=%u rechazadas=%u (IP 10.77.0.100).",
                static_cast<unsigned>(g_loop.lastDhcp), g_loop.offers, g_loop.acks, g_loop.naks);
    }
    if (g_loop.arps == 1u && before.arps == 0u) LogInfo("[NET-LOOP] La consola busca la puerta de enlace por ARP: contestado.");
    if (g_loop.pings == 1u && before.pings == 0u) LogInfo("[NET-LOOP] Ping a la puerta de enlace: contestado.");
    return n == 0u || NetBridge_Receive(reply, n);
}

void LoopTick(void*, u32) {}

WifiNetSource g_loopSource = { "red simulada", NULL, { 0, 0, 0, 0, 0, 0 }, LoopStart, LoopTick, LoopSend, NULL, false };

// --- Union con WifiCore -----------------------------------------------------
void CoreState(void*, u8 state, u8 reason) {
    LogInfo("[WIFI] %s (%s).", WifiCore_StateName(state), WifiCore_ReasonName(reason));
    NetBridge_SetLink(state == WIFI_ST_CONNECTED);
}

void CoreRx(void*, const u8* eth, u32 len) { NetBridge_Receive(eth, len); }

// --- Hilo -------------------------------------------------------------------
void Switch(const WifiNetSource* to, u32 nowMs) {
    const WifiNetSource* from = AsSource(Read(g_running));
    if (from == to) return;
    if (from) {
        NetBridge_SetAdapter(NULL);
        if (from->stop) from->stop(from->ctx);
        LogInfo("[WIFI] Fuente de red retirada: %s.", from->name);
    }
    // Detach quita g_source y espera a que g_running cambie: publicar aqui antes
    // de usar la fuente y volver a mirar cierra el hueco entre los dos.
    InterlockedExchange(&g_running, AsLong(to));
    if (!to) return;
    if (Read(g_source) != AsLong(to)) {
        InterlockedExchange(&g_running, 0);
        return;
    }
    NetBridge_SetAdapter(to->mac);
    LogInfo("[WIFI] Fuente de red: %s.", to->name);
    if (to->start) to->start(to->ctx, nowMs);
}

// Que prioridades corren en las CPU 2-5 (kernel 17559, xw_plugin.c "the system window"):
// 1 ms tras cada refresco de pantalla, las de la primera mascara; el resto del fotograma,
// las de la segunda. La 18 solo esta en la primera: el hilo paraba 15,6 ms por fotograma y
// la red no pasaba de 8 Mbit/s. La 20 esta en las dos.
static const u32 kRunInWindow = 0xEDB403FFu;
static const u32 kRunOutside = 0xF6DBFC03u;
static const u32 kUrgent = 20u;
typedef char assert_urgent_always_runs[((kRunInWindow & kRunOutside) >> kUrgent) & 1u ? 1 : -1];

// La consola recorta la prioridad de un hilo de sistema a 9 (base 5) y los del juego
// van de 13 a 17: SetThreadPriority no basta. KTHREAD del kernel 17559, el unico en
// el que se abre el puente: +C9h base, +CAh tope. Desde 18 no decae.
void SetUrgent(bool on) {
    static u8 s_ceiling = 0u;
    u8* kt;
    __asm { lwz kt, 0x100(r13) }
    if (on) {
        s_ceiling = kt[0xCA];
        kt[0xCA] = static_cast<u8>(kUrgent);
        KeSetBasePriorityThread(kt, static_cast<LONG>(kUrgent) - static_cast<LONG>(kt[0xC9]));
    } else {
        KeSetBasePriorityThread(kt, 0);
        kt[0xCA] = s_ceiling;
    }
}

DWORD WINAPI ThreadProc(LPVOID) {
    static u8 frame[1514];
    if (!NetBridge_Open(g_cfg.prefer)) {
        InterlockedExchange(&g_unavailable, 1);
        return 0u;
    }
    bool urgent = false;
    while (Read(g_stop) == 0) {
        Health_Beat(HT_WIFI, "bucle");
        // Con prioridad normal, un juego que ocupa la CPU 3 solo la suelta una vez
        // por fotograma: 16,7 ms de retardo y unos 3 Mbit/s. Solo con enlace: al
        // conectar se calcula la clave, y eso si puede esperar.
        if (urgent != NetBridge_AdapterLink()) {
            urgent = !urgent;
            SetUrgent(urgent);
        }
        NetBridge_Wait(InterlockedExchange(&g_retry, 0) != 0 ? kRetryMs : kTickMs);
        const u32 now = AnyLink_NowMs();
        Switch(AsSource(Read(g_source)), now);
        const WifiNetSource* s = AsSource(Read(g_running));
        if (s) {
            s->tick(s->ctx, now);
            u32 sent = 0u;
            for (; sent < kSendPerLoop; ++sent) {
                const u32 len = NetBridge_PopTx(frame, sizeof(frame));
                if (len == 0u) break;
                s->send(s->ctx, frame, len, now);
            }
            if (sent == kSendPerLoop) NetBridge_Wake();     // puede quedar mas
        }
        NetBridge_Service(now);
    }
    Switch(NULL, AnyLink_NowMs());
    NetBridge_Close();
    Health_Stop(HT_WIFI);
    return 0u;
}

} // namespace

void WifiThread_Configure(const WifiThreadConfig* cfg) {
    g_cfg = *cfg;
    NicArbiter_Configure(g_cfg.enabled);
    if (!g_cfg.enabled) return;
    if (g_cfg.loopback) {
        memcpy(g_loopSource.mac, kLoopStationMac, 6);
        InterlockedExchange(&g_source, AsLong(&g_loopSource));
        LogInfo("[NET-LOOP] diag_net_loopback=1: el Wi-Fi es una red SIMULADA sin Internet. "
                "Para volver a la red real, pon diag_net_loopback=0 y reinicia.");
    }
}

void WifiThread_TickPassive() {
    if (!g_cfg.enabled || g_thread != NULL || Read(g_stop) != 0 || Read(g_unavailable) != 0) return;
    if (Read(g_source) == 0 || !UsbBt_BootGuardReadyForEnet()) return;
    DWORD status = 0u;
    HANDLE worker = WifiSys_StartThread(ThreadProc, 64u * 1024u, &status);
    if (worker) {
        g_thread = worker;
        return;
    }
    InterlockedExchange(&g_unavailable, 1);
    LogError("[WIFI] No se pudo crear el hilo del Wi-Fi (0x%08X).", static_cast<unsigned>(status));
}

void WifiThread_Shutdown() {
    if (!g_cfg.enabled) return;
    InterlockedExchange(&g_stop, 1);
    if (g_thread == NULL) return;
    NetBridge_Wake();
    if (WaitForSingleObject(g_thread, 8000u) != WAIT_OBJECT_0) {
        LogError("[WIFI] El hilo del Wi-Fi no termino a tiempo.");
        return;
    }
    CloseHandle(g_thread);
    g_thread = NULL;
}

bool WifiThread_WantsDriver() { return g_cfg.enabled && g_cfg.wifi && !g_cfg.loopback; }
bool WifiThread_WantsTether() { return g_cfg.enabled && g_cfg.tether && !g_cfg.loopback; }
bool WifiThread_Unavailable() { return Read(g_unavailable) != 0; }
bool WifiThread_IsAttached(const WifiNetSource* source) { return Read(g_source) == AsLong(source); }

bool WifiThread_Attach(const WifiNetSource* source) {
    if (!g_cfg.enabled || !source || !source->tick || !source->send || Read(g_unavailable) != 0) return false;
    for (;;) {
        const LONG now = Read(g_source);
        if (now == AsLong(source)) return true;
        // Las fuentes son estaticas: se puede leer la actual aunque se este yendo.
        if (!WifiSource_MayReplace(now != 0, now != 0 && AsSource(now)->yields, source->yields)) return false;
        if (InterlockedCompareExchange(&g_source, AsLong(source), now) == now) return true;
    }
}

void WifiThread_Detach(const WifiNetSource* source) {
    // Si otra la aparto ya no es la pedida, pero el hilo puede estar usandola todavia.
    InterlockedCompareExchange(&g_source, 0, AsLong(source));
    if (g_thread == NULL) return;
    NetBridge_Wake();
    while (Read(g_running) == AsLong(source) && WaitForSingleObject(g_thread, 0u) != WAIT_OBJECT_0) Sleep(5);
}

void WifiThread_Wake() { NetBridge_Wake(); }
void WifiThread_RetrySoon() { InterlockedExchange(&g_retry, 1); }

void WifiThread_FillCoreHost(WifiCoreHost* host) {
    host->state = CoreState;
    host->rx_eth = CoreRx;
}
