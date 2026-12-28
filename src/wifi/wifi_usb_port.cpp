// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _XBOX

#include <xtl.h>
#include <stdio.h>
#include <string.h>

#include "wifi_usb_port.h"
#include "usb_combo_hold.h"
#include "wifi_store.h"
#include "wifi_sys_thread.h"
#include "wifi_thread.h"
#include "mt76/mt_wifi_usb.h"
#include "rtw88/rtw_wifi_usb.h"
#include "../anylink_time.h"
#include "../bt_boot_guard.h"
#include "../firmware_store.h"
#include "../health.h"
#include "../logger.h"
#include "../usb_bt_driver.h"
#include "../xbox_hooks.h"

typedef LONG NTSTATUS;
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

extern "C" {
    PVOID __stdcall MmAllocatePhysicalMemory(DWORD type, DWORD bytes, DWORD protect);
    VOID  __stdcall MmFreePhysicalMemory(DWORD type, PVOID base);
    VOID  __stdcall XeCryptRandom(PVOID out, DWORD bytes);
    VOID  __stdcall KeInitializeEvent(PVOID event, ULONG type, BOOLEAN state);
    LONG  __stdcall KeSetEvent(PVOID event, LONG increment, BOOLEAN wait);
    LONG  __stdcall KeWaitForSingleObject(PVOID object, ULONG reason, ULONG mode, BOOLEAN alertable, LONGLONG* timeout);
}

namespace {

const WifiUsbClient* ClientFor(u8 driver) {
    if (driver == WIFI_DRV_RTW88) return &g_rtwWifiClient;
    return driver == WIFI_DRV_MT76X2 || driver == WIFI_DRV_MT7921 ? &g_mtWifiClient : NULL;
}

// Uno que no esta en la tabla, de Realtek o MediaTek: solo si su interfaz es como
// la de un Wi-Fi suyo. Deja fuera moviles, lectores de tarjetas y sintonizadores
// de esos fabricantes. Despues, el driver confirma el chip antes de escribir nada.
bool LooksLikeWifi(const u8* ifDesc, const WifiUsbEndpoints& eps, u16 vid, u16 pid) {
    WifiMatch m;
    if (Wifi_FindDevice(vid, pid) != NULL || !Wifi_Match(vid, pid, ifDesc[5], &m)) return false;
    if (ClientFor(m.drivers[0]) == NULL || ifDesc[6] != 0xFFu || ifDesc[7] != 0xFFu) return false;
    return m.family == WIFI_FAM_MEDIATEK ? eps.inCount >= 2u && eps.outCount >= 6u : eps.outCount >= 2u;
}

static const u32 ORD_USBD_ADD_DEVICE_COMPLETE     = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER   = 741u;
static const u32 ORD_USBD_GET_ENDPOINT_DESCRIPTOR = 744u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE  = 751u;
static const u8  kEpTypeBulk = 2u;
static const u32 kCtrlTimeoutMs = 500u;
static const u32 kCancelGraceMs = 1500u;
static const u32 kBtSettleMs = 25000u;          // lo que se espera al Bluetooth del mismo adaptador
static const u32 kRetryMs = 10000u;
static const int kMaxRetries = 3;
static const u32 kStatsMs = 60000u;
static const u32 kRateMs = 1000u;
static const int kMaxErrors = 8;
static const u32 kTxStuckMs = 5000u;            // el chip deja de vaciar sus colas

static const int kRx = 4;
static const int kRxMax = 16;
static const int kTx = 8;
static const int kTxReserved = 2;               // para gestion y ordenes al firmware
static const u32 kTxWaitMs = 20u;

#pragma pack(push, 1)
struct UsbTrb {
    u32   endpoint;
    u32   callback;
    u32   savedEndpoint;
    u8    padding[4];
    u8    flags;
    u8    controllerIndex;
    u8    pad2;
    u8    endpointIndex;
    void* buffer;
    u32   length;
};
struct UsbControlTrb {
    UsbTrb trb;
    u32    received;    // +1Ch, lo escribe USBD; trb.length sigue siendo lo pedido
    u8     bmRequestType;
    u8     bRequest;
    u16    wValue;
    u16    wIndex;
    u16    wLength;
};
#pragma pack(pop)
typedef char assert_received[(FIELD_OFFSET(UsbControlTrb, received) == 0x1C) ? 1 : -1];

struct __declspec(align(128)) Xfer {
    union { UsbTrb trb; UsbControlTrb ctrl; };  // lo primero: el callback recibe su direccion
    volatile LONG busy;
    volatile LONG done;
    volatile LONG status;
    u8*  buf;
    u32  sinceMs;
    bool isData;
};

struct KernelEvent { u32 word[4]; };

typedef NTSTATUS (*FnAddComplete)(void* dev, NTSTATUS status);
typedef NTSTATUS (*FnRemoveComplete)(void* dev);
typedef void     (*FnCancelAsync)(void* trb);
typedef const u8* (*FnGetEndpoint)(void* dev, int index, int type, int dir);

struct State {
    void* volatile device;
    const WifiUsbClient* client;    // lo pone el hilo de servicio
    u8    driver;
    volatile LONG  removing;
    volatile LONG  closed;
    volatile LONG  quarantine;
    u16   vid, pid;
    WifiUsbEndpoints eps;
    bool  combo;
    u32   ep0, in, cmdIn;
    int   rxCount;          // transferencias de recepcion y su tamano
    u32   rxBytes;
    u32   out[8];
    int   errors;
    bool  opening;          // open del cliente: PeekRx retira lo que lee
    int   next, arm, armed; // anillo de recepcion
};

State g_s;
Xfer g_rx[kRxMax];
Xfer g_tx[kTx];
Xfer g_ctl;             // control y cierres
Xfer g_cmd;             // segundo endpoint de entrada
u8* g_rxSpare = NULL;   // ocupa el sitio del que esta leyendo el cliente
__declspec(align(128)) u8 g_ctlBuf[256];
__declspec(align(16)) KernelEvent g_ctlEvent;
u8* g_dma = NULL;
UsbBwState g_bw;
WifiUsbRxShare g_rxShare;
WifiUsbMatchState g_match;
WifiUsbEndpoints g_matchEps;
u32 g_matchKey = 0u;
WifiRegDomain g_reg;        // la de la sesion; g_regNext, la que tendra la siguiente
WifiRegDomain g_regNext;
char g_appsDir[260];
HANDLE g_thread = NULL;
volatile LONG g_threadAlive = 0;
volatile LONG g_ready = 0;
volatile LONG g_stop = 0;
volatile LONG g_shutdown = 0;
volatile LONG g_missed = 0;     // volvio antes de terminar de cerrar el anterior
u32 g_nextStatsMs = 0u;
u32 g_nextRateMs = 0u;
FnAddComplete    g_pAddComplete = NULL;
FnRemoveComplete g_pRemoveComplete = NULL;
FnCancelAsync    g_pCancelAsync = NULL;
FnGetEndpoint    g_pGetEndpoint = NULL;

inline u16  Swap16(u16 v) { return static_cast<u16>((v >> 8) | (v << 8)); }
inline LONG Rd(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }
inline bool Leaving() { return Rd(g_s.removing) != 0 || Rd(g_stop) != 0; }
// El Bluetooth del mismo adaptador va a reiniciarlo: soltar todo y esperar.
inline bool Held() {
    return g_s.combo && UsbComboHold_Active(g_usbComboHold, UsbCombo_Key(g_s.vid, g_s.pid), AnyLink_NowMs());
}
inline bool Quarantined() { return Rd(g_s.quarantine) != 0; }

LONG OnComplete(void* trb, LONG status) {
    Xfer* x = static_cast<Xfer*>(trb);
    InterlockedExchange(&x->status, status);
    InterlockedExchange(&x->done, 1);
    __lwsync();             // received y estado, antes de soltarla
    InterlockedExchange(&x->busy, 0);
    UsbdDpc_DrainFromDpc();
    if (x == &g_ctl) KeSetEvent(&g_ctlEvent, 0, FALSE);
    else WifiThread_Wake();
    return 0;
}

void Arm(Xfer* x, u32 endpoint) {
    x->trb.flags = 1;
    x->trb.endpoint = endpoint;
    x->trb.savedEndpoint = endpoint;
    x->trb.callback = reinterpret_cast<u32>(OnComplete);
    InterlockedExchange(&x->status, 0);
    InterlockedExchange(&x->done, 0);
    InterlockedExchange(&x->busy, 1);
    __lwsync();
}

// Encola; si la cola de USBD no lo admite, lo da por terminado con error.
void Queue(Xfer* x) {
    if (UsbdDpc_QueueAsync(g_s.device, &x->trb)) return;
    InterlockedExchange(&x->status, -1);
    InterlockedExchange(&x->done, 1);
    InterlockedExchange(&x->busy, 0);
}

void Submit(Xfer* x, u32 endpoint, u32 len) {
    memset(&x->ctrl, 0, sizeof(x->ctrl));
    x->trb.buffer = x->buf;
    x->trb.length = len;
    x->sinceMs = AnyLink_NowMs();
    Arm(x, endpoint);
    Queue(x);
}

bool WaitXfer(Xfer* x, u32 ms) {
    const u32 t0 = AnyLink_NowMs();
    while (Rd(x->busy) != 0) {
        if (AnyLink_NowMs() - t0 >= ms) return false;
        Sleep(1);
    }
    return true;
}

// Un arranque son miles de registros: esperar aqui con Sleep(1) lo alargaria a
// varios segundos.
bool WaitControl(u32 ms) {
    const u32 t0 = AnyLink_NowMs();
    while (Rd(g_ctl.busy) != 0) {
        if (AnyLink_NowMs() - t0 >= ms) return false;
        LONGLONG t = -100000LL;     // 10 ms
        KeWaitForSingleObject(&g_ctlEvent, 0u, 0u, FALSE, &t);
    }
    return true;
}

void Quarantine(const char* what) {
    InterlockedExchange(&g_s.quarantine, 1);
    LogError("[WIFI-USB] %s no termina; Wi-Fi del adaptador en cuarentena hasta reiniciar.", what);
}

// --- Recepcion ----------------------------------------------------------------

void ArmRx() {
    if (Leaving() || Quarantined() || g_s.errors >= kMaxErrors) return;
    UsbBwLoad load;
    UsbBt_GetBandwidthLoad(&load);
    const u32 now = AnyLink_NowMs();
    while (g_s.armed < g_s.rxCount) {
        // El limite de la politica cuenta transferencias de WIFI_PORT_RX_BYTES.
        const u32 inFlight = static_cast<u32>(g_s.armed) * g_s.rxBytes / WIFI_PORT_RX_BYTES;
        if (!WifiUsb_MayArmRx(&g_rxShare, &g_bw, load, now, static_cast<u8>(inFlight))) {
            if (g_rxShare.debt != 0u) WifiThread_RetrySoon();
            break;
        }
        Submit(&g_rx[g_s.arm], g_s.in, g_s.rxBytes);
        g_s.arm = (g_s.arm + 1) % g_s.rxCount;
        ++g_s.armed;
    }
}

u32 RxLength(Xfer* x) {
    __lwsync();
    return WifiUsb_RxBytes(x->ctrl.received, g_s.rxBytes);
}

// Lo mas antiguo ya recibido; NULL si no hay.
Xfer* RxReady() {
    if (g_s.armed == 0 || Rd(g_rx[g_s.next].busy) != 0) return NULL;
    return &g_rx[g_s.next];
}

void RxRetire(Xfer* x) {
    InterlockedExchange(&x->done, 0);
    g_s.next = (g_s.next + 1) % g_s.rxCount;
    --g_s.armed;
}

void ServiceRx(u32 now) {
    for (Xfer* x = RxReady(); x; x = RxReady()) {
        if (Rd(x->status) == 0) {
            const u32 n = RxLength(x);
            g_s.errors = 0;
            g_rxShare.debt += n;
            if (g_rxSpare) {
                // Si el cliente bombea dentro de rx, el anillo ya ha avanzado.
                u8* held = x->buf;
                x->buf = g_rxSpare;
                RxRetire(x);
                if (n != 0u) g_s.client->rx(held, n, now);
                g_rxSpare = held;
                continue;
            }
            if (n != 0u) g_s.client->rx(x->buf, n, now);
        } else {
            ++g_s.errors;
        }
        RxRetire(x);
    }
    ArmRx();
}

void ServiceTx(u32 now) {
    for (int i = 0; i < kTx; ++i) {
        Xfer& x = g_tx[i];
        if (Rd(x.busy) != 0) {
            if (now - x.sinceMs > kTxStuckMs && g_s.errors < kMaxErrors) {
                LogError("[WIFI-USB] El adaptador no acepta envios desde hace %u s.",
                         static_cast<unsigned>(kTxStuckMs / 1000u));
                g_s.errors = kMaxErrors;
            }
        } else if (InterlockedExchange(&x.done, 0) != 0) {
            if (Rd(x.status) != 0) ++g_s.errors;
        }
    }
}

// --- Fuente de red (hilo del Wi-Fi) -------------------------------------------

bool HostRandom(void*, u8* out, u32 len) {
    XeCryptRandom(out, len);
    return true;
}

void LinkLog(void*, bool error, const char* line) { WifiPort_Log(error, line); }

void SourceStart(void*, u32 now) {
    WifiCoreHost host;
    memset(&host, 0, sizeof(host));
    WifiThread_FillCoreHost(&host);
    host.random = HostRandom;
    WifiLinkHost link;
    WifiStore_FillLinkHost(&link, LinkLog);
    if (!g_s.client->start(&host, &link, now)) LogError("[WIFI-USB] El nucleo Wi-Fi no acepto el driver.");
    g_nextStatsMs = now + kStatsMs;
    g_nextRateMs = now;
}

void SourceTick(void*, u32 now) {
    ServiceTx(now);
    ServiceRx(now);
    if (Leaving() || g_s.errors >= kMaxErrors) return;
    g_s.client->tick(now);
    if (static_cast<LONG>(now - g_nextRateMs) >= 0) {
        g_nextRateMs = now + kRateMs;
        WifiStore_SetRate(g_s.client->rate());
    }
    if (static_cast<LONG>(now - g_nextStatsMs) >= 0) {
        g_nextStatsMs = now + kStatsMs;
        g_s.client->stats();
    }
}

bool SourceSend(void*, const u8* eth, u32 len, u32 now) { return g_s.client->send(eth, len, now); }
void SourceStop(void*) { g_s.client->stop(); }

WifiNetSource g_source = { "", NULL, { 0, 0, 0, 0, 0, 0 }, SourceStart, SourceTick, SourceSend, SourceStop };

// --- Hilo de servicio ---------------------------------------------------------

bool OpenPipe(u8 addr, u32* out) {
    *out = 0u;
    const long st = UsbdDpc_OpenEndpoint(g_s.device, kEpTypeBulk, addr, g_s.eps.maxPkt, 0u, out);
    if (NT_SUCCESS(st) && *out != 0u) return true;
    *out = 0u;
    LogError("[WIFI-USB] No se pudo abrir el endpoint %02X (0x%08X).", static_cast<unsigned>(addr),
             static_cast<unsigned>(st));
    return false;
}

void ClosePipe(u32* endpoint, bool isDefault) {
    if (*endpoint == 0u || Quarantined()) return;
    memset(&g_ctl.ctrl, 0, sizeof(g_ctl.ctrl));
    Arm(&g_ctl, *endpoint);
    UsbdDpc_CloseEndpoint(g_s.device, &g_ctl.trb, isDefault);
    if (!WaitXfer(&g_ctl, 2u * kCancelGraceMs)) { Quarantine("Un cierre USB"); return; }
    *endpoint = 0u;
}

bool OwnRx(const WifiUsbClient* c) { return c->rxCount != 0u && c->rxCount <= kRxMax && c->rxBytes != 0u; }

u32 RxDmaBytes(const WifiUsbClient* c) {
    return OwnRx(c) ? (static_cast<u32>(c->rxCount) + 1u) * c->rxBytes : static_cast<u32>(kRx) * WIFI_PORT_RX_BYTES;
}

u32 DmaBytes(const WifiUsbClient* c) {
    return RxDmaBytes(c) + kTx * WIFI_PORT_TX_BYTES + (c->cmdIn ? WIFI_PORT_CMD_BYTES : 0u);
}

void FillDeviceInfo(WifiUsbDeviceInfo* dev) {
    dev->vid = g_s.vid;
    dev->pid = g_s.pid;
    dev->eps = g_s.eps;
    dev->combo = g_s.combo;
    dev->driver = g_s.driver;
    dev->appsDir = g_appsDir;
    dev->reg = &g_reg;
}

bool OpenAdapter(bool again) {
    if (g_s.eps.maxPkt != 512u) {
        LogError("[WIFI-USB] Adaptador conectado sin USB de alta velocidad; prueba otro puerto o sin hub.");
        return false;
    }
    const WifiUsbClient* c = g_s.client;
    const bool own = OwnRx(c);
    g_s.rxCount = own ? c->rxCount : kRx;
    g_s.rxBytes = own ? c->rxBytes : WIFI_PORT_RX_BYTES;
    const u32 rxAll = RxDmaBytes(c);
    const u32 dmaBytes = DmaBytes(c);
    if (!g_dma) g_dma = static_cast<u8*>(MmAllocatePhysicalMemory(2u, dmaBytes, PAGE_READWRITE));
    if (!g_dma) {
        LogError("[WIFI-USB] Sin memoria para las transferencias (%u bytes).", static_cast<unsigned>(dmaBytes));
        return false;
    }
    int i;
    for (i = 0; i < g_s.rxCount; ++i) g_rx[i].buf = g_dma + i * g_s.rxBytes;
    g_rxSpare = own ? g_dma + g_s.rxCount * g_s.rxBytes : NULL;
    for (i = 0; i < kTx; ++i) g_tx[i].buf = g_dma + rxAll + i * WIFI_PORT_TX_BYTES;
    g_cmd.buf = g_dma + rxAll + kTx * WIFI_PORT_TX_BYTES;
    // En el combo, la configuracion la pone USBD o el Bluetooth: repetirla
    // reiniciaria tambien sus endpoints. Los registros si van por el endpoint 0.
    const long st = UsbdDpc_OpenDefaultEndpoint(g_s.device, &g_s.ep0);
    if (!NT_SUCCESS(st) || g_s.ep0 == 0u) {
        g_s.ep0 = 0u;
        LogError("[WIFI-USB] No se pudo abrir el adaptador (0x%08X).", static_cast<unsigned>(st));
        return false;
    }
    u8 bt[6];
    if (!g_s.combo || !BtDriver_GetLocalBdAddr(bt)) {
        // USBD ya la puso al enumerar: solo si el chip dice que no la tiene, o al reintentar
        // uno que no sabe contestarlo. En el combo, nunca a ciegas.
        u8 cfg = 0u;
        const bool read = WifiPort_Control(0x80u, 0x08u, 0u, 0u, &cfg, 1u);
        if ((read ? cfg == 0u : again && !g_s.combo) && !WifiPort_Control(0x00u, 0x09u, 1u, 0u, NULL, 0u)) {
            LogError("[WIFI-USB] SET_CONFIGURATION fallo.");
            return false;
        }
    }
    if (again) {
        // Tras un fallo, los dos lados deben volver a contar desde DATA0.
        WifiPort_Control(0x02u, 0x01u, 0u, g_s.eps.in[0], NULL, 0u);
        if (c->cmdIn && g_s.eps.inCount > 1u) WifiPort_Control(0x02u, 0x01u, 0u, g_s.eps.in[1], NULL, 0u);
        for (i = 0; i < g_s.eps.outCount; ++i) WifiPort_Control(0x02u, 0x01u, 0u, g_s.eps.out[i], NULL, 0u);
    }
    if (Leaving() || Quarantined() || !OpenPipe(g_s.eps.in[0], &g_s.in)) return false;
    if (c->cmdIn && g_s.eps.inCount > 1u && !OpenPipe(g_s.eps.in[1], &g_s.cmdIn)) return false;
    for (i = 0; i < g_s.eps.outCount; ++i) if (!OpenPipe(g_s.eps.out[i], &g_s.out[i])) return false;
    g_s.next = g_s.arm = g_s.armed = 0;
    g_s.errors = 0;
    g_rxShare.debt = 0u;
    UsbBw_Init(&g_bw, AnyLink_NowMs());
    LogInfo("[WIFI-USB] %04X:%04X interfaz %u abierta: entrada %02X, %u salidas desde %02X, pais %s.",
            static_cast<unsigned>(g_s.vid), static_cast<unsigned>(g_s.pid), static_cast<unsigned>(g_s.eps.ifNum),
            static_cast<unsigned>(g_s.eps.in[0]), static_cast<unsigned>(g_s.eps.outCount),
            static_cast<unsigned>(g_s.eps.out[0]), g_reg.cc);
    return true;
}

// Cancela, espera y cierra; el hilo del Wi-Fi ya no esta.
void CloseAdapter() {
    if (Quarantined()) return;
    int i;
    for (i = 0; i < kRxMax; ++i) if (Rd(g_rx[i].busy) != 0) UsbdDpc_CancelAsync(&g_rx[i].trb);
    if (Rd(g_cmd.busy) != 0) UsbdDpc_CancelAsync(&g_cmd.trb);
    for (i = 0; i < kTx; ++i) if (Rd(g_tx[i].busy) != 0) UsbdDpc_CancelAsync(&g_tx[i].trb);
    const u32 t0 = AnyLink_NowMs();
    for (i = 0; i <= kRxMax + kTx; ++i) {
        Xfer* x = i < kRxMax ? &g_rx[i] : i < kRxMax + kTx ? &g_tx[i - kRxMax] : &g_cmd;
        const u32 spent = AnyLink_NowMs() - t0;
        if (!WaitXfer(x, spent < kCancelGraceMs ? kCancelGraceMs - spent : 1u)) {
            Quarantine("Una transferencia");
            return;
        }
        InterlockedExchange(&x->done, 0);
    }
    ClosePipe(&g_s.in, false);
    ClosePipe(&g_s.cmdIn, false);
    for (i = 0; i < 8; ++i) ClosePipe(&g_s.out[i], false);
    ClosePipe(&g_s.ep0, true);
    if (Quarantined()) return;
    MmFreePhysicalMemory(2u, g_dma);
    g_dma = NULL;
    g_rxSpare = NULL;
}

bool Nap(u32 ms) {
    const u32 t0 = AnyLink_NowMs();
    while (AnyLink_NowMs() - t0 < ms) {
        if (Leaving()) return false;
        Sleep(20);
    }
    return !Leaving();
}

enum SessionEnd {
    END_RETRY = 0,      // el USB o un chip que iba bien: merece otro intento
    END_DRIVER,         // el driver no arranco el chip
    END_FATAL,          // sin arreglo en este arranque
    END_SWITCH,         // hay que probar otro driver
    END_HELD            // el Bluetooth va a reiniciar el adaptador
};

// Una sesion entera: abrir, arrancar el chip, entregar y vigilar. *ui: lo que
// hay que ensenar.
SessionEnd Session(bool retry, u8* ui) {
    const WifiUsbClient* c = g_s.client;
    *ui = WIFI_UI_ADAPTER_ERROR;
    SessionEnd end = END_RETRY;
    WifiUi_Set(WIFI_UI_STARTING);
    if (g_s.combo && !UsbComboHold_WifiMayOpen(g_usbComboHold, UsbCombo_Key(g_s.vid, g_s.pid), AnyLink_NowMs())) {
        return END_HELD;
    }
    if (!OpenAdapter(retry)) {
        if (Held()) end = END_HELD;
        CloseAdapter();
        return end;
    }
    WifiUsbDeviceInfo dev;
    FillDeviceInfo(&dev);
    const u32 t0 = AnyLink_NowMs();
    g_s.opening = true;
    ArmRx();
    const u8 opened = c->open(&dev, g_source.mac);
    g_s.opening = false;
    if (opened != WIFI_UI_NONE) {
        *ui = opened;
        end = g_s.errors >= kMaxErrors ? END_RETRY : END_DRIVER;
    } else if (!Leaving()) {
        LogInfo("[WIFI-USB] Chip en marcha en %u ms.", static_cast<unsigned>(AnyLink_NowMs() - t0));
        g_source.name = c->name;
        WifiStore_DriverStarted();
        const bool attached = WifiThread_Attach(&g_source);
        if (!attached) {
            LogError("[WIFI-USB] El hilo del Wi-Fi no esta disponible: sin red en este arranque.");
            end = END_FATAL;
        }
        while (attached && !Leaving() && !c->failed() && g_s.errors < kMaxErrors &&
               !WifiStore_SwitchPending() && !Held()) {
            Health_StackMark(HS_WIFI_USB);
            Sleep(20);
        }
        WifiThread_Detach(&g_source);
        if (attached && WifiStore_SwitchPending() && !c->failed()) end = END_SWITCH;
        else if (!Leaving() && attached && !Held()) LogError("[WIFI-USB] El adaptador ha dejado de responder.");
    }
    if (Held()) end = END_HELD;
    c->close();
    CloseAdapter();
    return end;
}

// El Bluetooth configura el adaptador y reinicia sus endpoints al arrancar:
// abrir los del Wi-Fi antes los dejaria descolocados.
bool WaitForBluetooth() {
    if (!g_s.combo) return !Leaving();
    const u32 t0 = AnyLink_NowMs();
    u8 addr[6];
    while (!BtDriver_GetLocalBdAddr(addr)) {
        if (Leaving()) return false;
        if (AnyLink_NowMs() - t0 > kBtSettleMs) {
            LogInfo("[WIFI-USB] El Bluetooth del adaptador no esta listo tras %u s; el Wi-Fi sigue sin el.",
                    static_cast<unsigned>(kBtSettleMs / 1000u));
            break;
        }
        Sleep(50);
    }
    return Nap(500u);
}

// false: el adaptador se va. Al volver, el Bluetooth ya esta listo o ha pasado su
// plazo.
bool WaitHeld() {
    LogInfo("[WIFI-USB] El Bluetooth reinicia el adaptador: el Wi-Fi espera.");
    while (Held()) if (!Nap(50u)) return false;
    return WaitForBluetooth();
}

// Con poca memoria espera sin tocar el adaptador. false: se va, o piden otro driver.
bool WaitForMemory() {
    static MemWait s_wait;
    MemWait_Clear(s_wait);
    WifiUsbDeviceInfo dev;
    FillDeviceInfo(&dev);
    const WifiUsbClient* c = g_s.client;
    const u32 need = (g_dma ? 0u : DmaBytes(c)) + (c->memory ? c->memory(&dev) : 0u);
    while (!Health_MayOpen("Wi-Fi", LT_MEM_LOW_WIFI, s_wait, need, true)) {
        WifiUi_Set(WIFI_UI_LOW_MEMORY);
        if (Held()) return true;        // la sesion ya sabe esperar al Bluetooth
        if (WifiStore_SwitchPending() || !Nap(200u)) return false;
    }
    return true;
}

// Un driver hasta que falla, se va el adaptador o hay que probar otro.
void RunDriver(bool* opened, u8* ui) {
    for (int tries = 0; ; ++tries) {
        if (!WaitForMemory()) return;
        const u32 t0 = AnyLink_NowMs();
        const SessionEnd end = Session(*opened, ui);
        *opened = true;
        UsbComboHold_WifiClosed(g_usbComboHold);
        if (Leaving() || Quarantined() || end == END_SWITCH) return;
        if (end == END_HELD) {
            if (!WaitHeld()) return;
            --tries;                    // no ha fallado nada
            continue;
        }
        WifiUi_Set(*ui);
        const bool driver = end == END_DRIVER && WifiStore_DriverFailed();
        if (driver) {
            LogError("[WIFI-USB] El driver %s no arranca este adaptador: no se vuelve a probar hasta reiniciar la "
                     "consola.", WifiIni_DriverName(g_s.driver));
            return;
        }
        if (AnyLink_NowMs() - t0 > 300000u) tries = 0;      // iba bien: cuenta nueva
        if (end == END_FATAL || tries >= kMaxRetries) {
            LogError("[WIFI-USB] Wi-Fi parado. Desenchufa el adaptador y vuelve a enchufarlo.");
            while (!Leaving() && !WifiStore_SwitchPending()) Sleep(50);
            return;
        }
        LogInfo("[WIFI-USB] Otro intento en %u s.", static_cast<unsigned>(kRetryMs / 1000u));
        if (!Nap(kRetryMs)) return;
    }
}

void Serve() {
    while (!UsbBt_BootGuardReadyForEnet()) {
        if (Leaving()) return;
        Sleep(50);
    }
    WifiUi_Set(WIFI_UI_STARTING);
    if (!WaitForBluetooth()) return;
    WifiStore_Attach(g_s.vid, g_s.pid, WIFI_DRV_NONE);
    u8 ui = WIFI_UI_NO_DRIVER;
    bool opened = false;
    while (!Leaving() && !Quarantined()) {
        g_s.driver = WifiStore_NextDriver();
        g_s.client = ClientFor(g_s.driver);
        if (g_s.client != NULL) {
            LogInfo("[WIFI-USB] %04X:%04X%s: empieza el Wi-Fi con el driver %s%s.", static_cast<unsigned>(g_s.vid),
                    static_cast<unsigned>(g_s.pid), Wifi_FindDevice(g_s.vid, g_s.pid) ? "" : " (no esta en la tabla)",
                    WifiIni_DriverName(g_s.driver), g_s.combo ? ", junto al Bluetooth del mismo adaptador" : "");
            RunDriver(&opened, &ui);
            if (Leaving()) return;
            if (Quarantined()) break;
        } else {
            LogError("[WIFI-USB] Wi-Fi parado: ningun driver sirve para este adaptador en este arranque. Reinicia la "
                     "consola para volver a probar, o elige otro driver en el Manager.");
        }
        WifiUi_Set(ui);
        // Parado. Solo lo mueve un cambio de driver en el Manager.
        while (g_s.client == NULL && !WifiStore_SwitchPending()) {
            if (Leaving()) return;
            Sleep(50);
        }
        if (WifiStore_SwitchPending()) WifiStore_TakeSwitch();
    }
    while (!Leaving()) Sleep(50);
}

DWORD WINAPI ServiceProc(LPVOID) {
    Health_StackMark(HS_WIFI_USB);
    __try {
        Serve();
        // Serve deja todo cerrado, salvo en cuarentena.
        if (!Quarantined()) {
            InterlockedExchange(&g_s.closed, 1);
            if (Rd(g_s.removing) != 0) {
                LogInfo("[WIFI-USB] %04X:%04X desconectado.", static_cast<unsigned>(g_s.vid),
                        static_cast<unsigned>(g_s.pid));
                void* dev = g_s.device;
                __lwsync();
                g_s.device = NULL;
                if (dev) UsbdDpc_RemoveComplete(dev);
            }
        }
        WifiStore_Detach();
        WifiUi_Set(WIFI_UI_NONE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_s.quarantine, 1);
        LogError("[WIFI-USB] Excepcion en el hilo del adaptador: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        WifiThread_Detach(&g_source);
        WifiUi_Set(WIFI_UI_ADAPTER_ERROR);
    }
    Health_StackLeave(HS_WIFI_USB);
    InterlockedExchange(&g_threadAlive, 0);
    return 0;
}

} // namespace

// --- Servicios para el cliente ------------------------------------------------

bool WifiPort_Gone() { return Leaving() || Quarantined() || Held(); }

static bool ControlLocked(u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len);

bool WifiPort_Control(u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len) {
    if (!g_s.combo) return ControlLocked(type, req, value, index, buf, len);
    UsbBt_Ep0Lock();
    const bool ok = ControlLocked(type, req, value, index, buf, len);
    UsbBt_Ep0Unlock();
    return ok;
}

static bool ControlLocked(u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len) {
    if (WifiPort_Gone() || g_s.ep0 == 0u || len > sizeof(g_ctlBuf)) return false;
    memset(&g_ctl.ctrl, 0, sizeof(g_ctl.ctrl));
    if (len != 0u && (type & 0x80u) == 0u) memcpy(g_ctlBuf, buf, len);
    g_ctl.ctrl.bmRequestType = type;
    g_ctl.ctrl.bRequest = req;
    g_ctl.ctrl.wValue = Swap16(value);
    g_ctl.ctrl.wIndex = Swap16(index);
    g_ctl.ctrl.wLength = Swap16(len);
    g_ctl.trb.buffer = len != 0u ? g_ctlBuf : NULL;
    g_ctl.trb.length = len;
    Arm(&g_ctl, g_s.ep0);
    Queue(&g_ctl);
    if (!WaitControl(kCtrlTimeoutMs)) {
        UsbdDpc_CancelAsync(&g_ctl.trb);
        if (!WaitControl(kCancelGraceMs)) Quarantine("Una peticion de control");
        return false;
    }
    if (Rd(g_ctl.status) != 0) return false;
    if (len != 0u && (type & 0x80u) != 0u) memcpy(buf, g_ctlBuf, len);
    return true;
}

bool WifiPort_BulkOut(u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad, bool isData) {
    const u32 total = headLen + len + pad;
    if (ep >= g_s.eps.outCount || g_s.out[ep] == 0u || total > WIFI_PORT_TX_BYTES) return false;
    const u32 t0 = AnyLink_NowMs();
    Xfer* x;
    for (;;) {
        if (WifiPort_Gone() || g_s.errors >= kMaxErrors) return false;
        x = NULL;
        u8 inFlight = 0u;
        int idle = 0;
        for (int i = 0; i < kTx; ++i) {
            if (Rd(g_tx[i].busy) == 0) { ++idle; x = &g_tx[i]; }
            else if (g_tx[i].isData) ++inFlight;
        }
        if (isData) {
            if (idle <= kTxReserved) return false;
            UsbBwLoad load;
            UsbBt_GetBandwidthLoad(&load);
            if (UsbBw_Request(&g_bw, load, t0, total, inFlight) < total) { WifiThread_RetrySoon(); return false; }
        }
        if (x) break;
        if (AnyLink_NowMs() - t0 >= kTxWaitMs) return false;
        Sleep(1);
    }
    if (InterlockedExchange(&x->done, 0) != 0 && Rd(x->status) != 0) ++g_s.errors;
    memcpy(x->buf, head, headLen);
    memcpy(x->buf + headLen, data, len);
    memset(x->buf + headLen + len, 0, pad);
    x->isData = isData;
    Submit(x, g_s.out[ep], total);
    return true;
}

void WifiPort_PumpRx(void (*fn)(u8* data, u32 len)) {
    for (Xfer* x = RxReady(); x; x = RxReady()) {
        if (Rd(x->status) == 0) {
            if (!g_s.opening) g_rxShare.debt += RxLength(x);
            fn(x->buf, RxLength(x));
        } else {
            ++g_s.errors;
        }
        RxRetire(x);
    }
    ArmRx();
}

// Queda pedido aunque se agote la espera: la respuesta tardia no se pierde.
int WifiPort_ReadCmd(u8* buf, u32 max, u32 ms) {
    if (g_s.cmdIn == 0u) return -1;
    if (Rd(g_cmd.busy) == 0 && Rd(g_cmd.done) == 0) {
        if (WifiPort_Gone() || g_s.errors >= kMaxErrors) return -1;
        Submit(&g_cmd, g_s.cmdIn, WIFI_PORT_CMD_BYTES);
    }
    const u32 t0 = AnyLink_NowMs();
    while (Rd(g_cmd.busy) != 0) {
        if (AnyLink_NowMs() - t0 >= ms || WifiPort_Gone()) return -1;
        Sleep(1);
    }
    InterlockedExchange(&g_cmd.done, 0);
    if (Rd(g_cmd.status) != 0) {
        ++g_s.errors;
        return -1;
    }
    __lwsync();
    u32 n = WifiUsb_RxBytes(g_cmd.ctrl.received, WIFI_PORT_CMD_BYTES);
    if (n > max) n = max;
    memcpy(buf, g_cmd.buf, n);
    return static_cast<int>(n);
}

bool WifiPort_BulkIdle(u32 ms) {
    const u32 t0 = AnyLink_NowMs();
    for (;;) {
        int i = 0;
        while (i < kTx && Rd(g_tx[i].busy) == 0) ++i;
        if (i == kTx) return true;
        if (WifiPort_Gone() || AnyLink_NowMs() - t0 >= ms) return false;
        Sleep(1);
    }
}

void WifiPort_PeekRx(void (*fn)(u8* data, u32 len)) {
    if (g_s.opening) {
        WifiPort_PumpRx(fn);
        return;
    }
    for (int i = 0; i < g_s.armed; ++i) {
        Xfer* x = &g_rx[(g_s.next + i) % g_s.rxCount];
        if (Rd(x->busy) != 0) break;
        if (Rd(x->status) == 0) fn(x->buf, RxLength(x));
    }
}

void WifiPort_DelayUs(u32 us) {
    if (us >= 1000u) {
        Sleep((us + 999u) / 1000u);
        return;
    }
    LARGE_INTEGER f, t0, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    const LONGLONG ticks = f.QuadPart * us / 1000000;
    do { QueryPerformanceCounter(&t); } while (t.QuadPart - t0.QuadPart < ticks);
}

void WifiPort_Log(bool error, const char* line) {
    if (error) LogError("[WIFI-USB] %s", line);
    else LogInfo("[WIFI-USB] %s", line);
}

void* WifiPort_Alloc(u32 bytes) { return MmAllocatePhysicalMemory(2u, bytes, PAGE_READWRITE); }
void WifiPort_Free(void* p) { if (p) MmFreePhysicalMemory(2u, p); }

static bool FindFile(const char* appsDir, const char* name, char* path, u32 cap) {
    char sub[64], root[32];
    _snprintf(sub, sizeof(sub) - 1u, "wifi\\%s", name);
    sub[sizeof(sub) - 1u] = '\0';
    const char* names[2] = { sub, name };       // el paquete de firmware no admite carpetas
    const char* found = NULL;
    return FwStore_FindAnyFirmware(appsDir, names, 2, &found, path, cap, root, sizeof(root));
}

u32 WifiPort_FileBytes(const char* appsDir, const char* name) {
    char path[320];
    FwFile f;
    if (!FindFile(appsDir, name, path, sizeof(path)) || !FwStore_Open(path, &f)) return 0u;
    const u32 size = f.size;
    FwStore_Close(&f);
    return size;
}

u8* WifiPort_LoadFile(const char* appsDir, const char* name, u32 maxBytes, u32* size, u8* ui) {
    char path[320];
    *ui = WIFI_UI_FW_REPAIR;
    if (!FindFile(appsDir, name, path, sizeof(path))) {
        LogError("[WIFI-USB] Falta %s en firmware\\wifi o en firmware. Actualiza con el Manager o copia la carpeta "
                 "firmware del paquete.", name);
        return NULL;
    }
    FwFile f;
    if (!FwStore_Open(path, &f)) return NULL;
    u8* p = f.size != 0u && f.size <= maxBytes ? static_cast<u8*>(WifiPort_Alloc(f.size)) : NULL;
    const bool ok = p && FwStore_ReadAt(&f, 0u, p, f.size) == f.size;
    *size = f.size;
    FwStore_Close(&f);
    if (ok) return p;
    LogError("[WIFI-USB] No se pudo leer %s (%u bytes).", path, static_cast<unsigned>(*size));
    WifiPort_Free(p);
    return NULL;
}

bool WifiPort_FallbackMac(u8 mac[6]) {
    u8 bt[6];
    if (BtDriver_GetLocalBdAddr(bt)) {
        for (int i = 0; i < 6; ++i) mac[i] = bt[5 - i];
        mac[5] ^= 1u;
    } else {
        XeCryptRandom(mac, 6u);
    }
    mac[0] = static_cast<u8>((mac[0] | 2u) & 0xFEu);
    return true;
}

// --- Para AnyLink --------------------------------------------------------------

bool WifiPort_Initialize() {
    if (Rd(g_ready) != 0) return true;
    memset(&g_s, 0, sizeof(g_s));
    WifiReg_Resolve(&g_regNext, "", 0u);
    KeInitializeEvent(&g_ctlEvent, 1u, FALSE);      // se rearma solo
    g_pAddComplete = reinterpret_cast<FnAddComplete>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_ADD_DEVICE_COMPLETE));
    g_pRemoveComplete = reinterpret_cast<FnRemoveComplete>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REMOVE_DEVICE_COMPLETE));
    g_pCancelAsync = reinterpret_cast<FnCancelAsync>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_CANCEL_ASYNC_TRANSFER));
    g_pGetEndpoint = reinterpret_cast<FnGetEndpoint>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_ENDPOINT_DESCRIPTOR));
    if (!g_pAddComplete || !g_pRemoveComplete || !g_pCancelAsync || !g_pGetEndpoint) return false;
    InterlockedExchange(&g_ready, 1);
    return true;
}

void WifiPort_SetAppsDir(const char* dir) {
    _snprintf(g_appsDir, sizeof(g_appsDir) - 1u, "%s", dir ? dir : "");
    g_appsDir[sizeof(g_appsDir) - 1u] = '\0';
}

void WifiPort_SetCountry(const char* configured, u32 consoleCountry) {
    WifiReg_Resolve(&g_regNext, configured, consoleCountry);
}

bool WifiPort_Handles(u16 vid, u16 pid) {
    return g_rtwWifiClient.match(vid, pid) || g_mtWifiClient.match(vid, pid);
}

bool WifiPort_MatchInterface(const u8* ifDesc, u16 vid, u16 pid) {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0 || !WifiThread_WantsDriver() || !UsbdDpc_IsSerialized()) return false;
    const bool known = WifiPort_Handles(vid, pid);
    if (!known && !Wifi_Match(vid, pid, 0xFFu, NULL)) return false;     // ni de sus fabricantes
    const u32 key = (static_cast<u32>(vid) << 16) | pid;
    if (key != g_matchKey || ifDesc[2] == 0u) memset(&g_match, 0, sizeof(g_match));     // enumeracion nueva
    g_matchKey = key;
    // Los endpoints van detras de la interfaz, en la misma configuracion.
    u32 len = 0u;
    while (len < 128u && IsMemoryAddressValid(ifDesc + len) && IsMemoryAddressValid(ifDesc + len + 8u)) {
        const u8 n = ifDesc[len];
        if (n < 2u || n > 64u || (len != 0u && ifDesc[len + 1u] != 0x05u && ifDesc[len + 1u] < 0x21u)) break;
        len += n;
    }
    WifiUsbEndpoints eps;
    if (g_s.device != NULL || !WifiUsb_ParseInterface(ifDesc, len, &eps) ||
        (!known && !LooksLikeWifi(ifDesc, eps, vid, pid))) {
        g_match.lastWasOurs = false;
        if (ifDesc[5] == 0xE0u) g_match.otherMatch = true;
        else if (known && ifDesc[5] == 0xFFu && g_s.device != NULL) InterlockedExchange(&g_missed, 1);
        return false;
    }
    g_matchEps = eps;
    g_match.pending = true;
    g_match.lastWasOurs = true;
    return true;
}

bool WifiPort_TryAddDevice(void* device, u16 vid, u16 pid) {
    const u32 key = (static_cast<u32>(vid) << 16) | pid;
    if (!device || Rd(g_ready) == 0 || !g_match.pending || g_matchKey != key) {
        if (g_matchKey == key) g_match.otherAdd = true;
        return false;
    }
    const u8* ep = NULL;
    __try {
        ep = g_pGetEndpoint(device, 0, kEpTypeBulk, 1);
        if (ep && !IsMemoryAddressValid(ep)) ep = NULL;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ep = NULL;
    }
    if (!WifiUsb_IsOurNode(&g_match, ep ? ep[2] : static_cast<u8>(0), g_matchEps.in[0])) {
        g_match.otherAdd = true;
        return false;
    }
    g_match.pending = false;
    if (g_s.device != NULL || Rd(g_stop) != 0 || Quarantined()) {
        g_pAddComplete(device, static_cast<NTSTATUS>(0xC0000001L));
        return true;
    }
    InterlockedExchange(&g_s.removing, 0);
    InterlockedExchange(&g_s.closed, 0);
    g_s.client = NULL;
    g_s.driver = WIFI_DRV_NONE;
    g_s.vid = vid;
    g_s.pid = pid;
    g_s.eps = g_matchEps;
    g_s.combo = g_matchEps.ifNum != 0u;
    g_s.ep0 = g_s.in = g_s.cmdIn = 0u;
    memset(g_s.out, 0, sizeof(g_s.out));
    __lwsync();
    g_s.device = device;
    g_pAddComplete(device, 0);
    return true;
}

bool WifiPort_IsDevice(void* device) { return device != NULL && device == g_s.device; }

void WifiPort_RemoveDevice(void* device) {
    if (!device || device != g_s.device) return;
    if (InterlockedExchange(&g_s.removing, 1) != 0) return;
    if (Rd(g_shutdown) != 0) {
        // Ya no hay hilo que cierre nada: completar solo si quedo todo cerrado.
        if (Rd(g_s.closed) != 0) {
            g_s.device = NULL;
            g_pRemoveComplete(device);
        }
        return;
    }
    int i;
    for (i = 0; i < kRxMax; ++i) if (Rd(g_rx[i].busy) != 0) g_pCancelAsync(&g_rx[i].trb);
    if (Rd(g_cmd.busy) != 0) g_pCancelAsync(&g_cmd.trb);
    for (i = 0; i < kTx; ++i) if (Rd(g_tx[i].busy) != 0) g_pCancelAsync(&g_tx[i].trb);
    WifiThread_Wake();
}

void WifiPort_TickPassive() {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0) return;
    if (InterlockedExchange(&g_missed, 0) != 0) {
        LogError("[WIFI-USB] El adaptador ha vuelto antes de soltar la conexion anterior (o hay otro igual): su "
                 "Wi-Fi queda sin usar. Desenchufalo, espera dos segundos y vuelve a enchufarlo.");
    }
    if (g_s.device == NULL || Quarantined() || Rd(g_threadAlive) != 0) return;
    if (g_thread != NULL) {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    g_reg = g_regNext;
    InterlockedExchange(&g_threadAlive, 1);
    DWORD status = 0u;
    g_thread = WifiSys_StartThread(ServiceProc, 64u * 1024u, &status);
    if (g_thread != NULL) return;
    InterlockedExchange(&g_threadAlive, 0);
    static bool told = false;
    if (!told) LogError("[WIFI-USB] No se pudo crear el hilo del adaptador (0x%08X).", static_cast<unsigned>(status));
    told = true;
}

void WifiPort_Shutdown() {
    if (Rd(g_ready) == 0 || InterlockedExchange(&g_stop, 1) != 0) return;
    for (int i = 0; i < 1200 && Rd(g_threadAlive) != 0; ++i) Sleep(10);
    const bool exited = Rd(g_threadAlive) == 0;
    if (g_thread != NULL) {
        if (exited) WaitForSingleObject(g_thread, 1000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    // Reclamado, pero sin haber llegado a abrir nada.
    if (exited && g_s.device != NULL && !Quarantined()) InterlockedExchange(&g_s.closed, 1);
    InterlockedExchange(&g_shutdown, 1);
    if (exited && g_s.device != NULL && Rd(g_s.closed) != 0 && Rd(g_s.removing) != 0) {
        void* dev = g_s.device;
        g_s.device = NULL;
        UsbdDpc_RemoveComplete(dev);
    }
}

#endif // _XBOX
