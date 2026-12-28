// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef _XBOX

#include <xtl.h>
#include <stdio.h>
#include <string.h>

#include "usb_tether.h"
#include "usb_tether_proto.h"
#include "usb_bandwidth_policy.h"
#include "net_bridge.h"
#include "wifi_sys_thread.h"
#include "wifi_thread.h"
#include "wifi_usb_share.h"
#include "../anylink_time.h"
#include "../bt_boot_guard.h"
#include "../health.h"
#include "../logger.h"
#include "../usb_bt_driver.h"
#include "../usb_enet_logic.h"
#include "../xbox_hooks.h"

typedef LONG NTSTATUS;

extern "C" {
    PVOID __stdcall MmAllocatePhysicalMemory(DWORD type, DWORD bytes, DWORD protect);
    VOID  __stdcall MmFreePhysicalMemory(DWORD type, PVOID base);
    VOID  __stdcall KeInitializeEvent(PVOID event, ULONG type, BOOLEAN state);
    LONG  __stdcall KeSetEvent(PVOID event, LONG increment, BOOLEAN wait);
    LONG  __stdcall KeWaitForSingleObject(PVOID object, ULONG reason, ULONG mode, BOOLEAN alertable, LONGLONG* timeout);
}

namespace {

static const u32 kCtrlTimeoutMs = 500u;
static const u32 kCancelGraceMs = 1500u;
static const u32 kAliveMs = 5000u;
static const u32 kRetryMs = 5000u;
static const u32 kStatsMs = 60000u;
static const u32 kTxStuckMs = 5000u;
static const int kMaxRetries = 3;
static const int kMaxErrors = 8;
static const int kRx = 4;
static const int kTx = 8;
static const u32 kDmaBytes = kRx * TETHER_RX_BYTES + kTx * TETHER_TX_BYTES + TETHER_CTL_BYTES;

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
    volatile LONG busy, done, status;
    u8*  buf;
    u32  sinceMs;
};
struct KernelEvent { u32 word[4]; };

typedef NTSTATUS (*FnAddComplete)(void* dev, NTSTATUS status);
typedef NTSTATUS (*FnRemoveComplete)(void* dev);
typedef void     (*FnCancelAsync)(void* trb);
typedef const u8* (*FnGetEndpoint)(void* dev, int index, int type, int dir);

struct State {
    void* volatile device;
    volatile LONG removing, closed, quarantine;
    u16  vid, pid;
    TetherInfo info;
    u32  ep0, in, out;
    volatile LONG errors;       // seguidos; lo mueve el hilo de red y lo lee el de servicio
    int  next, arm, armed;      // anillo de recepcion
    u16  seq;
    u32  rxFrames, txFrames, txLost, bad;
};

State g_s;
Xfer g_rx[kRx];
Xfer g_tx[kTx];
Xfer g_ctl;
__declspec(align(16)) KernelEvent g_ctlEvent;
u8* g_dma = NULL;               // recepcion, envio y control, en una sola reserva
u8* g_ctlBuf = NULL;
TetherLink g_link;              // del hilo de servicio; el de red solo lee ncm y txMax
UsbBwState g_bw;
WifiUsbRxShare g_rxShare;
TetherInfo g_matchInfo;
volatile LONG g_matchKey = 0;   // VID:PID aceptado, sin su AddDevice
HANDLE g_thread = NULL;
volatile LONG g_threadAlive = 0;
volatile LONG g_ready = 0;
volatile LONG g_stop = 0;
volatile LONG g_shutdown = 0;
volatile LONG g_ui = TETHER_UI_NONE;
u32 g_nextStatsMs = 0u;
FnAddComplete    g_pAddComplete = NULL;
FnRemoveComplete g_pRemoveComplete = NULL;
FnCancelAsync    g_pCancelAsync = NULL;
FnGetEndpoint    g_pGetEndpoint = NULL;

inline u16  Swap16(u16 v) { return static_cast<u16>((v >> 8) | (v << 8)); }
inline LONG Rd(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }
inline bool Leaving() { return Rd(g_s.removing) != 0 || Rd(g_stop) != 0; }
inline bool Quarantined() { return Rd(g_s.quarantine) != 0; }
inline bool Broken() { return Rd(g_s.errors) >= kMaxErrors; }
inline void Ui(TetherUiState s) { InterlockedExchange(&g_ui, s); }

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
    LogError("[TETHER] %s no termina; el movil queda sin usar hasta reiniciar.", what);
}

bool Nap(u32 ms) {
    const u32 t0 = AnyLink_NowMs();
    while (AnyLink_NowMs() - t0 < ms) {
        if (Leaving()) return false;
        Sleep(20);
    }
    return !Leaving();
}
bool IoNap(void*, u32 ms) { return Nap(ms); }

// buf es siempre g_ctlBuf o NULL: ya es memoria que lee el controlador USB.
bool IoControl(void*, u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len) {
    if (Leaving() || Quarantined() || g_s.ep0 == 0u || len > TETHER_CTL_BYTES) return false;
    memset(&g_ctl.ctrl, 0, sizeof(g_ctl.ctrl));
    g_ctl.ctrl.bmRequestType = type;
    g_ctl.ctrl.bRequest = req;
    g_ctl.ctrl.wValue = Swap16(value);
    g_ctl.ctrl.wIndex = Swap16(index);
    g_ctl.ctrl.wLength = Swap16(len);
    g_ctl.trb.buffer = len != 0u ? buf : NULL;
    g_ctl.trb.length = len;
    Arm(&g_ctl, g_s.ep0);
    Queue(&g_ctl);
    if (!WaitControl(kCtrlTimeoutMs)) {
        UsbdDpc_CancelAsync(&g_ctl.trb);
        if (!WaitControl(kCancelGraceMs)) Quarantine("Una peticion de control");
        return false;
    }
    return Rd(g_ctl.status) == 0;
}
const TetherIo g_io = { NULL, IoControl, IoNap };

// --- Fuente de red (hilo del Wi-Fi) ------------------------------------------------

void ArmRx(u32 now) {
    if (Leaving() || Quarantined() || Broken()) return;
    UsbBwLoad load;
    UsbBt_GetBandwidthLoad(&load);
    while (g_s.armed < kRx && WifiUsb_MayArmRx(&g_rxShare, &g_bw, load, now, static_cast<u8>(g_s.armed))) {
        Submit(&g_rx[g_s.arm], g_s.in, TETHER_RX_BYTES);
        g_s.arm = (g_s.arm + 1) % kRx;
        ++g_s.armed;
    }
}

void Deliver(void*, const u8* eth, u32 len) {
    ++g_s.rxFrames;
    NetBridge_Receive(eth, len);
}

void SourceStart(void*, u32 now) {
    g_nextStatsMs = now + kStatsMs;
    NetBridge_SetLink(g_link.up);
}

void SourceTick(void*, u32 now) {
    for (int i = 0; i < kTx; ++i) {
        Xfer& x = g_tx[i];
        if (Rd(x.busy) != 0) {
            if (now - x.sinceMs > kTxStuckMs) InterlockedExchange(&g_s.errors, kMaxErrors);
        } else if (InterlockedExchange(&x.done, 0) != 0 && Rd(x.status) != 0) {
            InterlockedIncrement(&g_s.errors);
        }
    }
    while (g_s.armed != 0 && Rd(g_rx[g_s.next].busy) == 0) {
        Xfer& x = g_rx[g_s.next];
        if (Rd(x.status) == 0) {
            __lwsync();
            const u32 n = WifiUsb_RxBytes(x.ctrl.received, TETHER_RX_BYTES);
            InterlockedExchange(&g_s.errors, 0);
            g_rxShare.debt += n;
            Tether_Unpack(g_s.info.kind, x.buf, n, Deliver, NULL, &g_s.bad);
        } else {
            InterlockedIncrement(&g_s.errors);
        }
        InterlockedExchange(&x.done, 0);
        g_s.next = (g_s.next + 1) % kRx;
        --g_s.armed;
    }
    ArmRx(now);
    NetBridge_SetLink(g_link.up && !Broken() && !Leaving());
    if (static_cast<LONG>(now - g_nextStatsMs) >= 0) {
        g_nextStatsMs = now + kStatsMs;
        LogInfo("[TETHER] vivo: recibidas=%u enviadas=%u perdidas=%u danadas=%u errores=%d.", g_s.rxFrames,
                g_s.txFrames, g_s.txLost, g_s.bad, static_cast<int>(Rd(g_s.errors)));
    }
}

bool SourceSend(void*, const u8* eth, u32 len, u32 now) {
    if (Leaving() || Quarantined() || Broken()) return false;
    Xfer* x = NULL;
    u8 inFlight = 0u;
    for (int i = 0; i < kTx; ++i) {
        if (Rd(g_tx[i].busy) == 0) x = &g_tx[i];
        else ++inFlight;
    }
    UsbBwLoad load;
    UsbBt_GetBandwidthLoad(&load);
    const u32 n = x ? Tether_Pack(g_s.info.kind, &g_link.ncm, g_s.seq, eth, len, x->buf, TETHER_TX_BYTES) : 0u;
    if (n == 0u || n > g_link.txMax || UsbBw_Request(&g_bw, load, now, n, inFlight) < n) {
        ++g_s.txLost;
        return false;
    }
    ++g_s.seq;
    ++g_s.txFrames;
    if (InterlockedExchange(&x->done, 0) != 0 && Rd(x->status) != 0) InterlockedIncrement(&g_s.errors);
    Submit(x, g_s.out, n);
    return true;
}

WifiNetSource g_source = { "movil por USB", NULL, { 0, 0, 0, 0, 0, 0 }, SourceStart, SourceTick, SourceSend, NULL, true };

// --- Hilo de servicio ----------------------------------------------------------------

bool OpenPipe(u8 addr, u32* out) {
    *out = 0u;
    const long st = UsbdDpc_OpenEndpoint(g_s.device, 2u, addr, g_s.info.maxPkt, 0u, out);
    if (st >= 0 && *out != 0u) return true;
    *out = 0u;
    LogError("[TETHER] No se pudo abrir el endpoint %02X (0x%08X).", static_cast<unsigned>(addr), static_cast<unsigned>(st));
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

bool Open(bool again) {
    if (g_s.info.maxPkt != TETHER_BULK_PKT) {
        LogError("[TETHER] El movil no esta en USB de alta velocidad; prueba otro cable u otro puerto.");
        return false;
    }
    if (!g_dma) g_dma = static_cast<u8*>(MmAllocatePhysicalMemory(2u, kDmaBytes, PAGE_READWRITE));
    if (!g_dma) {
        LogError("[TETHER] Sin memoria para las transferencias (%u bytes).", static_cast<unsigned>(kDmaBytes));
        return false;
    }
    int i;
    for (i = 0; i < kRx; ++i) g_rx[i].buf = g_dma + i * TETHER_RX_BYTES;
    for (i = 0; i < kTx; ++i) g_tx[i].buf = g_dma + kRx * TETHER_RX_BYTES + i * TETHER_TX_BYTES;
    g_ctlBuf = g_dma + kDmaBytes - TETHER_CTL_BYTES;
    const long st = UsbdDpc_OpenDefaultEndpoint(g_s.device, &g_s.ep0);
    if (st < 0 || g_s.ep0 == 0u) {
        g_s.ep0 = 0u;
        LogError("[TETHER] No se pudo abrir el movil (0x%08X).", static_cast<unsigned>(st));
        return false;
    }
    // El movil trae otras funciones: solo se elige configuracion si aun no tiene ninguna.
    g_ctlBuf[0] = 1u;
    if (IoControl(NULL, 0x80u, 0x08u, 0u, 0u, g_ctlBuf, 1u) && g_ctlBuf[0] == 0u &&
        !IoControl(NULL, 0x00u, 0x09u, 1u, 0u, NULL, 0u)) {
        LogError("[TETHER] El movil no acepta su configuracion USB.");
        return false;
    }
    const char* why = Tether_Start(&g_link, &g_s.info, &g_io, g_ctlBuf);
    if (why) {
        if (!Leaving()) LogError("[TETHER] %s: %s.", Tether_KindName(g_s.info.kind), why);
        return false;
    }
    if (again) {    // los dos lados vuelven a contar desde DATA0
        IoControl(NULL, 0x02u, 0x01u, 0u, g_s.info.bulkIn, NULL, 0u);
        IoControl(NULL, 0x02u, 0x01u, 0u, g_s.info.bulkOut, NULL, 0u);
    }
    if (Leaving() || !OpenPipe(g_s.info.bulkIn, &g_s.in) || !OpenPipe(g_s.info.bulkOut, &g_s.out)) return false;
    g_s.next = g_s.arm = g_s.armed = 0;
    InterlockedExchange(&g_s.errors, 0);
    g_rxShare.debt = 0u;
    UsbBw_Init(&g_bw, AnyLink_NowMs());
    memcpy(g_source.mac, g_link.mac, 6);
    return true;
}

// El hilo de red ya no usa la fuente.
void Close() {
    if (Quarantined()) return;
    if (g_s.ep0 != 0u && !Leaving() && g_link.info.kind != TETHER_NONE) Tether_Stop(&g_link, &g_io, g_ctlBuf);
    int i;
    for (i = 0; i < kRx + kTx; ++i) {
        Xfer* x = i < kRx ? &g_rx[i] : &g_tx[i - kRx];
        if (Rd(x->busy) != 0) UsbdDpc_CancelAsync(&x->trb);
    }
    const u32 t0 = AnyLink_NowMs();
    for (i = 0; i < kRx + kTx; ++i) {
        Xfer* x = i < kRx ? &g_rx[i] : &g_tx[i - kRx];
        const u32 spent = AnyLink_NowMs() - t0;
        if (!WaitXfer(x, spent < kCancelGraceMs ? kCancelGraceMs - spent : 1u)) { Quarantine("Una transferencia"); return; }
        InterlockedExchange(&x->done, 0);
    }
    ClosePipe(&g_s.in, false);
    ClosePipe(&g_s.out, false);
    ClosePipe(&g_s.ep0, true);
    if (Quarantined()) return;
    if (g_dma) MmFreePhysicalMemory(2u, g_dma);
    g_dma = NULL;
    g_ctlBuf = NULL;
}

// Hasta que se va, falla o hay que cerrar. true: llego a dar red.
bool Run() {
    LogInfo("[TETHER] %04X:%04X listo por %s.", static_cast<unsigned>(g_s.vid), static_cast<unsigned>(g_s.pid),
            Tether_KindName(g_s.info.kind));
    bool attached = false, worked = false;
    u32 nextAlive = AnyLink_NowMs() + kAliveMs;
    while (!Leaving() && !Quarantined() && !Broken()) {
        Health_StackMark(HS_TETHER);
        if (WifiThread_Unavailable()) {
            LogError("[TETHER] El puente de red no se puede abrir en esta consola: sin red por el movil.");
            Ui(TETHER_UI_UNAVAILABLE);
            while (Nap(1000u)) {}
            break;
        }
        if (attached && !WifiThread_IsAttached(&g_source)) {
            WifiThread_Detach(&g_source);       // espera a que el hilo la suelte
            attached = false;
            LogInfo("[TETHER] El Wi-Fi ocupa su sitio: el movil espera.");
        }
        if (!attached) {
            attached = WifiThread_Attach(&g_source);
            if (attached) LogInfo("[TETHER] El movil es la fuente de red.");
        }
        worked = worked || attached;
        Ui(!attached ? TETHER_UI_WAIT_WIFI : g_link.up ? TETHER_UI_CONNECTED : TETHER_UI_NO_DATA);
        if (static_cast<LONG>(AnyLink_NowMs() - nextAlive) >= 0) {
            if (!Tether_Alive(&g_link, &g_io, g_ctlBuf)) {
                if (!Leaving()) LogError("[TETHER] El movil ha dejado de contestar.");
                break;
            }
            nextAlive = AnyLink_NowMs() + kAliveMs;
        }
        Nap(100u);
    }
    if (Broken() && !Leaving()) LogError("[TETHER] Demasiados fallos USB seguidos con el movil.");
    WifiThread_Detach(&g_source);
    return worked;
}

void Serve() {
    static MemWait s_wait;
    MemWait_Clear(s_wait);
    while (!UsbBt_BootGuardReadyForEnet()) if (!Nap(50u)) return;
    for (int tries = 0; !Leaving() && !Quarantined(); ++tries) {
        while (!Health_MayOpen("Movil por USB", LT_MEM_LOW_TETHER, s_wait, g_dma ? 0u : kDmaBytes, true)) {
            Ui(TETHER_UI_LOW_MEMORY);
            if (!Nap(200u)) return;
        }
        Ui(TETHER_UI_STARTING);
        const u32 t0 = AnyLink_NowMs();
        const bool worked = Open(tries != 0) && Run();
        Close();
        if (Leaving() || Quarantined()) break;
        Ui(TETHER_UI_ERROR);
        if (worked && AnyLink_NowMs() - t0 > 300000u) tries = 0;
        if (tries >= kMaxRetries) {
            LogError("[TETHER] Sin red por el movil. Apaga y enciende el anclaje USB del movil para volver a probar.");
            while (Nap(1000u)) {}
            return;
        }
        if (!Nap(kRetryMs)) return;
    }
    if (Quarantined()) Ui(TETHER_UI_ERROR);
    while (Quarantined() && !Leaving()) Sleep(50);
}

DWORD WINAPI ServiceProc(LPVOID) {
    Health_StackMark(HS_TETHER);
    __try {
        Serve();
        if (!Quarantined()) {
            InterlockedExchange(&g_s.closed, 1);
            if (Rd(g_s.removing) != 0) {
                LogInfo("[TETHER] Movil desconectado: recibidas=%u enviadas=%u perdidas=%u danadas=%u.", g_s.rxFrames,
                        g_s.txFrames, g_s.txLost, g_s.bad);
                void* dev = g_s.device;
                __lwsync();
                g_s.device = NULL;
                if (dev) UsbdDpc_RemoveComplete(dev);
                Ui(TETHER_UI_NONE);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_s.quarantine, 1);
        LogError("[TETHER] Excepcion en el hilo del movil: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        WifiThread_Detach(&g_source);
        Ui(TETHER_UI_ERROR);
    }
    Health_StackLeave(HS_TETHER);
    InterlockedExchange(&g_threadAlive, 0);
    return 0;
}

} // namespace

u32 UsbTether_UiState() {
    if (!WifiThread_WantsTether()) return TETHER_UI_OFF;
    return static_cast<u32>(Rd(g_ready) == 0 || WifiThread_Unavailable() ? TETHER_UI_UNAVAILABLE : Rd(g_ui));
}

bool UsbTether_Initialize() {
    if (Rd(g_ready) != 0) return true;
    memset(&g_s, 0, sizeof(g_s));
    KeInitializeEvent(&g_ctlEvent, 1u, FALSE);      // se rearma solo
    g_pAddComplete = reinterpret_cast<FnAddComplete>(ResolveModuleExport("xboxkrnl.exe", 740u));
    g_pCancelAsync = reinterpret_cast<FnCancelAsync>(ResolveModuleExport("xboxkrnl.exe", 741u));
    g_pGetEndpoint = reinterpret_cast<FnGetEndpoint>(ResolveModuleExport("xboxkrnl.exe", 744u));
    g_pRemoveComplete = reinterpret_cast<FnRemoveComplete>(ResolveModuleExport("xboxkrnl.exe", 751u));
    if (!g_pAddComplete || !g_pRemoveComplete || !g_pCancelAsync || !g_pGetEndpoint) return false;
    InterlockedExchange(&g_ready, 1);
    return true;
}

bool UsbTether_MatchInterface(const u8* ifDesc, const u8* devDesc) {
    if (!ifDesc || !devDesc || Tether_KindOf(ifDesc[5], ifDesc[6], ifDesc[7]) == TETHER_NONE) return false;
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0 || !WifiThread_WantsTether() || !UsbdDpc_IsSerialized()) return false;
    const u16 vid = WbLe16(devDesc + 8), pid = WbLe16(devDesc + 10);
    // Un adaptador de cable de red es de USB Ethernet, tambien con usb_eth_enabled=0.
    if (vid == 0x045Eu || UsbEnetLogic_IsAllowedId(vid, pid, WbLe16(devDesc + 12))) return false;
    if (devDesc[4] == 0x08u || devDesc[4] == 0x09u || g_s.device != NULL) return false;
    // Lo que sigue a la interfaz, hasta donde haya descriptores con sentido.
    u32 len = 0u;
    while (len < 192u && IsMemoryAddressValid(ifDesc + len) && IsMemoryAddressValid(ifDesc + len + 1u)) {
        const u8 n = ifDesc[len];
        if (n < 2u || n > 64u || !IsMemoryAddressValid(ifDesc + len + n - 1u)) break;
        len += n;
    }
    TetherInfo info;
    if (!Tether_ParseInterface(ifDesc, len, &info)) return false;
    g_matchInfo = info;
    InterlockedExchange(&g_matchKey, static_cast<LONG>((static_cast<u32>(vid) << 16) | pid));
    return true;
}

bool UsbTether_TryAddDevice(void* device, u16 vid, u16 pid) {
    const LONG key = static_cast<LONG>((static_cast<u32>(vid) << 16) | pid);
    if (!device || Rd(g_ready) == 0 || key == 0 || Rd(g_matchKey) != key) return false;
    // El nodo es el de la interfaz de control si su endpoint de avisos es el que se vio.
    const u8* ep = NULL;
    __try {
        ep = g_pGetEndpoint(device, 0, 3, 1);
        if (ep && (!IsMemoryAddressValid(ep) || ep[2] != g_matchInfo.intrIn)) ep = NULL;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ep = NULL;
    }
    if (!ep) return false;
    InterlockedExchange(&g_matchKey, 0);
    if (g_s.device != NULL || Rd(g_stop) != 0 || Quarantined()) {
        g_pAddComplete(device, static_cast<NTSTATUS>(0xC0000001L));
        return true;
    }
    memset(&g_s, 0, sizeof(g_s));
    g_s.vid = vid;
    g_s.pid = pid;
    g_s.info = g_matchInfo;
    __lwsync();
    g_s.device = device;
    g_pAddComplete(device, 0);
    return true;
}

bool UsbTether_IsDevice(void* device) { return device != NULL && device == g_s.device; }

void UsbTether_RemoveDevice(void* device) {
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
    for (int i = 0; i < kRx + kTx; ++i) {
        Xfer* x = i < kRx ? &g_rx[i] : &g_tx[i - kRx];
        if (Rd(x->busy) != 0) g_pCancelAsync(&x->trb);
    }
    WifiThread_Wake();
}

void UsbTether_TickPassive() {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0) return;
    if (g_s.device == NULL || Quarantined() || Rd(g_threadAlive) != 0) return;
    if (g_thread != NULL) {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    InterlockedExchange(&g_threadAlive, 1);
    DWORD status = 0u;
    g_thread = WifiSys_StartThread(ServiceProc, 64u * 1024u, &status);
    if (g_thread != NULL) return;
    InterlockedExchange(&g_threadAlive, 0);
    static bool told = false;
    if (!told) LogError("[TETHER] No se pudo crear el hilo del movil (0x%08X).", static_cast<unsigned>(status));
    told = true;
}

void UsbTether_Shutdown() {
    if (Rd(g_ready) == 0 || InterlockedExchange(&g_stop, 1) != 0) return;
    for (int i = 0; i < 1200 && Rd(g_threadAlive) != 0; ++i) Sleep(10);
    const bool exited = Rd(g_threadAlive) == 0;
    if (g_thread != NULL) {
        if (exited) WaitForSingleObject(g_thread, 1000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    if (exited && g_s.device != NULL && !Quarantined()) InterlockedExchange(&g_s.closed, 1);
    InterlockedExchange(&g_shutdown, 1);
    if (exited && g_s.device != NULL && Rd(g_s.closed) != 0 && Rd(g_s.removing) != 0) {
        void* dev = g_s.device;
        g_s.device = NULL;
        UsbdDpc_RemoveComplete(dev);
    }
}

#endif // _XBOX
