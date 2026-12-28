// SPDX-License-Identifier: GPL-3.0-or-later
// Procedencia: codigo propio; identidades y uso de endpoints, hechos de
// aic8800_fdrv (https://github.com/radxa-pkg/aic8800, AICSemi / Radxa);
// licencia sin aclarar, ver docs/LICENCIAS_v6.md. Ver aic_wifi_usb.h.
//
// Hilos. El hilo propio ("servicio") abre el adaptador y habla con el firmware
// hasta tener la MAC; entonces lo entrega a wifi_thread y solo vigila. Desde la
// entrega hasta WifiThread_Detach, g_w y las transferencias son del hilo del
// Wi-Fi. Los callbacks USB solo marcan y despiertan.
#if ANYLINK_WIFI_AIC && defined(_XBOX)

#include <xtl.h>
#include <stdio.h>
#include <string.h>

#include "aic_wifi_usb.h"
#include "aic_usb_boot.h"
#include "../../anylink_time.h"
#include "../../bt_boot_guard.h"
#include "../../health.h"
#include "../../logger.h"
#include "../../sys_mem.h"
#include "../../usb_bt_driver.h"
#include "../../xbox_hooks.h"
#include "../usb_combo_hold.h"
#include "../wifi_store.h"
#include "../wifi_sys_thread.h"
#include "../wifi_thread.h"

typedef LONG NTSTATUS;
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

extern "C" {
    PVOID __stdcall MmAllocatePhysicalMemory(DWORD type, DWORD bytes, DWORD protect);
    VOID  __stdcall XeCryptRandom(PVOID out, DWORD bytes);
}

namespace {

static const u32 ORD_USBD_ADD_DEVICE_COMPLETE     = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER   = 741u;
static const u32 ORD_USBD_GET_ENDPOINT_DESCRIPTOR = 744u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE  = 751u;
static const u8  kEpTypeBulk = 2u;
static const u32 kCtrlTimeoutMs = 800u;
static const u32 kCancelGraceMs = 1500u;
static const u32 kBtSettleMs = 25000u;          // lo que se espera al Bluetooth del mismo adaptador
static const u32 kRetryMs = 10000u;
static const int kMaxRetries = 3;
static const u32 kStatsMs = 60000u;
static const int kMaxErrors = 8;

static const int kRxData = 4;
static const int kRxMsg = 2;
static const int kTxData = 4;
static const u32 kTxDataBytes = 2048u;
static const u32 kTxMsgBytes = 1024u;
static const u32 kDmaBytes = kRxData * AICW_RX_BYTES + kRxMsg * AICW_MSG_RX_BYTES + kTxData * kTxDataBytes +
                             kTxMsgBytes;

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
};

// Transferencias de un endpoint de entrada, siempre en el mismo orden.
struct RxRing {
    Xfer* x;
    int   count;
    int   next;         // la que toca leer
    int   arm;          // la que toca pedir
    int   armed;
    u32   bytes;
    u32   endpoint;
};

typedef NTSTATUS (*FnAddComplete)(void* dev, NTSTATUS status);
typedef NTSTATUS (*FnRemoveComplete)(void* dev);
typedef void     (*FnCancelAsync)(void* trb);
typedef const u8* (*FnGetEndpoint)(void* dev, int index, int type, int dir);

struct State {
    void* volatile device;
    volatile LONG  removing;
    volatile LONG  closed;
    volatile LONG  quarantine;
    u16   vid, pid;
    AicWifiEndpoints eps;
    u32   ep0;
    u32   inData, inMsg, outData, outMsg;
    int   errors;
    bool  combo;
};

State g_s;
Xfer g_rxData[kRxData];
Xfer g_rxMsg[kRxMsg];
Xfer g_txData[kTxData];
Xfer g_txMsg;
Xfer g_ctl;             // control y cierres
__declspec(align(128)) u8 g_ctlBuf[128];
RxRing g_dataRing;
RxRing g_msgRing;
u8* g_dma = NULL;
AicWifi* g_w = NULL;
UsbBwState g_bw;
AicWifiRxShare g_rxShare;
AicWifiMatchState g_match;
AicWifiEndpoints g_matchEps;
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

LONG OnComplete(void* trb, LONG status) {
    Xfer* x = static_cast<Xfer*>(trb);
    InterlockedExchange(&x->status, status);
    InterlockedExchange(&x->done, 1);
    __lwsync();             // received y estado, antes de soltarla
    InterlockedExchange(&x->busy, 0);
    UsbdDpc_DrainFromDpc();
    WifiThread_Wake();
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

// --- Operaciones del driver ---------------------------------------------------

void DrvLog(void*, bool error, const char* line) {
    if (error) LogError("[WIFI-AIC] %s", line);
    else LogInfo("[WIFI-AIC] %s", line);
}

bool DrvSendMsg(void*, const u8* data, u32 len) {
    if (Leaving() || Rd(g_txMsg.busy) != 0 || len > kTxMsgBytes) return false;
    memcpy(g_txMsg.buf, data, len);
    Submit(&g_txMsg, g_s.outMsg != 0u ? g_s.outMsg : g_s.outData, len);
    return true;
}

bool DrvSendData(void*, const u8* data, u32 len) {
    if (Leaving() || len > kTxDataBytes) return false;
    Xfer* x = NULL;
    u8 inFlight = 0u;
    for (int i = 0; i < kTxData; ++i) {
        if (Rd(g_txData[i].busy) != 0) ++inFlight;
        else if (!x) x = &g_txData[i];
    }
    if (!x) return false;
    UsbBwLoad load;
    UsbBt_GetBandwidthLoad(&load);
    if (UsbBw_Request(&g_bw, load, AnyLink_NowMs(), len, inFlight) < len) { WifiThread_RetrySoon(); return false; }
    if (Rd(x->done) != 0 && Rd(x->status) != 0) ++g_s.errors;
    memcpy(x->buf, data, len);
    Submit(x, g_s.outData, len);
    return true;
}

bool DrvRandom(void*, u8* out, u32 len) {
    XeCryptRandom(out, len);
    return true;
}

// Sin MAC propia: la del Bluetooth marcada como local, que no cambia de un
// arranque a otro; si no se conoce, al azar.
bool DrvMac(void*, u8 mac[6]) {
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

// Entrega lo recibido y vuelve a pedir, sin alterar el orden del endpoint.
void ServiceRing(RxRing* r, bool shared, u32 now) {
    if (r->endpoint == 0u) return;
    while (r->armed != 0 && Rd(r->x[r->next].busy) == 0) {
        Xfer* x = &r->x[r->next];
        __lwsync();
        const u32 n = WifiUsb_RxBytes(x->ctrl.received, r->bytes);
        if (Rd(x->status) == 0) {
            g_s.errors = 0;
            if (shared) g_rxShare.debt += n;
            AicWifi_OnRx(g_w, x->buf, n, now);
        } else {
            ++g_s.errors;
        }
        InterlockedExchange(&x->done, 0);
        r->next = (r->next + 1) % r->count;
        --r->armed;
    }
    if (Leaving() || g_s.errors >= kMaxErrors) return;
    UsbBwLoad load;
    UsbBt_GetBandwidthLoad(&load);
    while (r->armed < r->count) {
        if (shared && !AicWifi_MayArmRx(&g_rxShare, &g_bw, load, now, static_cast<u8>(r->armed))) {
            if (g_rxShare.debt != 0u) WifiThread_RetrySoon();
            break;
        }
        Submit(&r->x[r->arm], r->endpoint, r->bytes);
        r->arm = (r->arm + 1) % r->count;
        ++r->armed;
    }
}

void Pump(u32 now) {
    if (Rd(g_txMsg.done) != 0) {
        if (Rd(g_txMsg.status) != 0) ++g_s.errors;
        InterlockedExchange(&g_txMsg.done, 0);
        Wifi_SecureZero(g_txMsg.buf, kTxMsgBytes);      // ha podido llevar una clave
    }
    ServiceRing(&g_msgRing, false, now);
    ServiceRing(&g_dataRing, true, now);
    if (!Leaving()) AicWifi_Tick(g_w, now);
}

// --- Fuente de red (hilo del Wi-Fi) -------------------------------------------

void SourceStart(void*, u32 now) {
    WifiCoreHost host;
    memset(&host, 0, sizeof(host));
    WifiThread_FillCoreHost(&host);
    WifiLinkHost link;
    WifiStore_FillLinkHost(&link, DrvLog);
    if (!AicWifi_StartNet(g_w, &host, &link, now)) LogError("[WIFI-AIC] El nucleo Wi-Fi no acepto el driver.");
    g_nextStatsMs = now + kStatsMs;
}

void SourceTick(void*, u32 now) {
    Pump(now);
    if (g_w->running && g_w->core.state == WIFI_ST_CONNECTED && static_cast<LONG>(now - g_nextStatsMs) >= 0) {
        g_nextStatsMs = now + kStatsMs;
        const AicWifiStats& s = g_w->stats;
        LogInfo("[WIFI-AIC] Trafico: rx=%u tx=%u, senal %d dBm; descartes: sin descifrar=%u repetidas=%u "
                "fragmentos=%u tarde=%u huecos=%u ilegibles=%u cola llena=%u.",
                s.rxFrames, s.txFrames, static_cast<int>(g_w->rssi), s.rxUndecrypted, s.rxReplays, s.rxFragments,
                s.rxOld, s.rxTimeouts, s.rxBad, s.txFull);
    }
}

bool SourceSend(void*, const u8* eth, u32 len, u32 now) { return AicWifi_SendEthernet(g_w, eth, len, now); }
void SourceStop(void*) { AicWifi_StopNet(g_w); }

WifiNetSource g_source = { "AIC8800D80", NULL, { 0, 0, 0, 0, 0, 0 }, SourceStart, SourceTick, SourceSend, SourceStop };

// --- Hilo de servicio ---------------------------------------------------------

void Quarantine(const char* what) {
    InterlockedExchange(&g_s.quarantine, 1);
    LogError("[WIFI-AIC] %s no termina; Wi-Fi del adaptador en cuarentena hasta reiniciar.", what);
}

bool ControlLocked(u8 type, u8 req, u16 value, u16 index, u16 len) {
    if (Leaving() || Rd(g_s.quarantine) != 0 || g_s.ep0 == 0u) return false;
    memset(&g_ctl.ctrl, 0, sizeof(g_ctl.ctrl));
    memset(g_ctlBuf, 0, sizeof(g_ctlBuf));
    g_ctl.ctrl.bmRequestType = type;
    g_ctl.ctrl.bRequest = req;
    g_ctl.ctrl.wValue = Swap16(value);
    g_ctl.ctrl.wIndex = Swap16(index);
    g_ctl.ctrl.wLength = Swap16(len);
    g_ctl.trb.buffer = len != 0u ? g_ctlBuf : NULL;
    g_ctl.trb.length = len;
    Arm(&g_ctl, g_s.ep0);
    Queue(&g_ctl);
    if (WaitXfer(&g_ctl, kCtrlTimeoutMs)) return Rd(g_ctl.status) == 0;
    UsbdDpc_CancelAsync(&g_ctl.trb);
    if (!WaitXfer(&g_ctl, kCancelGraceMs)) Quarantine("Una peticion de control");
    return false;
}

bool Control(u8 type, u8 req, u16 value, u16 index, u16 len) {
    if (!g_s.combo) return ControlLocked(type, req, value, index, len);
    UsbBt_Ep0Lock();
    const bool ok = ControlLocked(type, req, value, index, len);
    UsbBt_Ep0Unlock();
    return ok;
}

bool OpenPipe(u8 addr, u32* out) {
    *out = 0u;
    if (addr == 0u) return true;
    const long st = UsbdDpc_OpenEndpoint(g_s.device, kEpTypeBulk, addr, g_s.eps.maxPkt, 0u, out);
    if (NT_SUCCESS(st) && *out != 0u) return true;
    *out = 0u;
    LogError("[WIFI-AIC] No se pudo abrir el endpoint %02X (0x%08X).", static_cast<unsigned>(addr),
             static_cast<unsigned>(st));
    return false;
}

void ClosePipe(u32* endpoint, bool isDefault) {
    if (*endpoint == 0u || Rd(g_s.quarantine) != 0) return;
    memset(&g_ctl.ctrl, 0, sizeof(g_ctl.ctrl));
    Arm(&g_ctl, *endpoint);
    UsbdDpc_CloseEndpoint(g_s.device, &g_ctl.trb, isDefault);
    if (!WaitXfer(&g_ctl, 2u * kCancelGraceMs)) { Quarantine("Un cierre USB"); return; }
    *endpoint = 0u;
}

void SetupRing(RxRing* r, Xfer* x, int count, u32 bytes, u32 endpoint) {
    r->x = x;
    r->count = count;
    r->next = r->arm = r->armed = 0;
    r->bytes = bytes;
    r->endpoint = endpoint;
}

bool EnsureMemory() {
    if (!g_w) g_w = static_cast<AicWifi*>(MmAllocatePhysicalMemory(2u, sizeof(AicWifi), PAGE_READWRITE));
    if (!g_dma) g_dma = static_cast<u8*>(MmAllocatePhysicalMemory(2u, kDmaBytes, PAGE_READWRITE));
    if (!g_w || !g_dma) {
        LogError("[WIFI-AIC] Sin memoria para el driver (%u + %u bytes).", static_cast<unsigned>(sizeof(AicWifi)),
                 static_cast<unsigned>(kDmaBytes));
        return false;
    }
    u8* p = g_dma;
    int i;
    for (i = 0; i < kRxData; ++i) { g_rxData[i].buf = p; p += AICW_RX_BYTES; }
    for (i = 0; i < kRxMsg; ++i) { g_rxMsg[i].buf = p; p += AICW_MSG_RX_BYTES; }
    for (i = 0; i < kTxData; ++i) { g_txData[i].buf = p; p += kTxDataBytes; }
    g_txMsg.buf = p;
    return true;
}

bool OpenAdapter(bool again) {
    if (g_s.eps.maxPkt != 512u) {
        LogError("[WIFI-AIC] Adaptador conectado sin USB de alta velocidad; prueba otro puerto o sin hub.");
        return false;
    }
    if (!EnsureMemory()) return false;
    // La configuracion ya la puso USBD al enumerar. Repetirla reinicia los endpoints, y en
    // el combo tambien los del Bluetooth: solo sin combo y tras un fallo.
    if (!g_s.combo || again) {
        const long st = UsbdDpc_OpenDefaultEndpoint(g_s.device, &g_s.ep0);
        if (!NT_SUCCESS(st)) g_s.ep0 = 0u;
    }
    if (!g_s.combo) {
        if (g_s.ep0 == 0u) { LogError("[WIFI-AIC] No se pudo abrir el adaptador."); return false; }
        if (again && !Control(0x00u, 0x09u, 1u, 0u, 0u)) {
            LogError("[WIFI-AIC] SET_CONFIGURATION fallo.");
            return false;
        }
    }
    if (again && g_s.ep0 != 0u) {
        // Tras un fallo, los dos lados deben volver a contar desde DATA0.
        const u8 addr[4] = { g_s.eps.dataIn, g_s.eps.msgIn, g_s.eps.dataOut, g_s.eps.msgOut };
        for (int i = 0; i < 4; ++i) if (addr[i] != 0u) Control(0x02u, 0x01u, 0u, addr[i], 0u);
    }
    if (Leaving() || Rd(g_s.quarantine) != 0) return false;
    if (!OpenPipe(g_s.eps.dataIn, &g_s.inData) || !OpenPipe(g_s.eps.msgIn, &g_s.inMsg) ||
        !OpenPipe(g_s.eps.dataOut, &g_s.outData) || !OpenPipe(g_s.eps.msgOut, &g_s.outMsg)) return false;
    SetupRing(&g_dataRing, g_rxData, kRxData, AICW_RX_BYTES, g_s.inData);
    SetupRing(&g_msgRing, g_rxMsg, kRxMsg, AICW_MSG_RX_BYTES, g_s.inMsg);
    g_s.errors = 0;
    g_rxShare.debt = 0u;
    UsbBw_Init(&g_bw, AnyLink_NowMs());
    LogInfo("[WIFI-AIC] %04X:%04X interfaz %u abierta: datos %02X/%02X, mensajes %02X/%02X, pais %s.",
            static_cast<unsigned>(g_s.vid), static_cast<unsigned>(g_s.pid), static_cast<unsigned>(g_s.eps.ifNum),
            static_cast<unsigned>(g_s.eps.dataIn), static_cast<unsigned>(g_s.eps.dataOut),
            static_cast<unsigned>(g_s.eps.msgIn), static_cast<unsigned>(g_s.eps.msgOut), g_reg.cc);
    return true;
}

Xfer* const kAll[] = { &g_rxData[0], &g_rxData[1], &g_rxData[2], &g_rxData[3], &g_rxMsg[0], &g_rxMsg[1],
                       &g_txData[0], &g_txData[1], &g_txData[2], &g_txData[3], &g_txMsg };
static const int kAllCount = sizeof(kAll) / sizeof(kAll[0]);

// Con el hilo del Wi-Fi ya fuera: cancela, espera y cierra.
void CloseAdapter() {
    if (Rd(g_s.quarantine) != 0) return;
    int i;
    for (i = 0; i < kAllCount; ++i) if (Rd(kAll[i]->busy) != 0) UsbdDpc_CancelAsync(&kAll[i]->trb);
    const u32 t0 = AnyLink_NowMs();
    for (i = 0; i < kAllCount; ++i) {
        const u32 spent = AnyLink_NowMs() - t0;
        if (!WaitXfer(kAll[i], spent < kCancelGraceMs ? kCancelGraceMs - spent : 1u)) {
            Quarantine("Una transferencia");
            return;
        }
        InterlockedExchange(&kAll[i]->done, 0);
    }
    Wifi_SecureZero(g_txMsg.buf, g_txMsg.buf ? kTxMsgBytes : 0u);
    ClosePipe(&g_s.inData, false);
    ClosePipe(&g_s.inMsg, false);
    ClosePipe(&g_s.outData, false);
    ClosePipe(&g_s.outMsg, false);
    ClosePipe(&g_s.ep0, true);
}

bool Nap(u32 ms) {
    const u32 t0 = AnyLink_NowMs();
    while (AnyLink_NowMs() - t0 < ms) {
        if (Leaving()) return false;
        Sleep(20);
    }
    return !Leaving();
}

// Una sesion entera: abrir, poner en marcha, entregar y vigilar. Vuelve cuando
// el adaptador se va, AnyLink se cierra o algo falla (true: vale la pena otra).
// Un arranque del chip que falla no se repite hasta reiniciar la consola. *held: la
// ha cortado el Bluetooth para reiniciar el adaptador.
bool Session(bool again, bool* held) {
    WifiUi_Set(WIFI_UI_STARTING);
    *held = g_s.combo &&
            !UsbComboHold_WifiMayOpen(g_usbComboHold, UsbCombo_Key(g_s.vid, g_s.pid), AnyLink_NowMs());
    if (*held) return true;
    if (!OpenAdapter(again)) {
        CloseAdapter();
        return true;
    }
    AicWifiIo io;
    io.user = NULL;
    io.sendMsg = DrvSendMsg;
    io.sendData = DrvSendData;
    io.log = DrvLog;
    io.random = DrvRandom;
    io.fallbackMac = DrvMac;
    AicWifi_Init(g_w, &io, &g_reg, g_s.combo, AnyLink_NowMs());
    while (!Leaving() && !Held() && g_w->phase == AICW_BRINGUP && g_s.errors < kMaxErrors) {
        Pump(AnyLink_NowMs());
        Sleep(1);
    }
    bool attached = false;
    if (!Leaving() && !Held() && g_w->phase == AICW_READY) {
        WifiStore_DriverStarted();
        memcpy(g_source.mac, g_w->mac, 6u);
        attached = WifiThread_Attach(&g_source);
        if (!attached) LogError("[WIFI-AIC] El hilo del Wi-Fi no esta disponible: sin red en este arranque.");
        while (attached && !Leaving() && !Held() && g_w->phase == AICW_READY && g_s.errors < kMaxErrors) {
            Health_StackMark(HS_WIFI_AIC);
            Sleep(20);
        }
        WifiThread_Detach(&g_source);
        if (!attached) { AicWifi_StopNet(g_w); CloseAdapter(); return false; }
    }
    if (!Leaving() && g_s.errors >= kMaxErrors) {
        LogError("[WIFI-AIC] El USB del adaptador falla: %d errores seguidos.", g_s.errors);
    }
    *held = Held();
    const bool failed = !Leaving() && !*held && !attached && g_s.errors < kMaxErrors && WifiStore_DriverFailed();
    AicWifi_StopNet(g_w);
    CloseAdapter();
    return !failed;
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
            LogInfo("[WIFI-AIC] El Bluetooth del adaptador no esta listo tras %u s; el Wi-Fi sigue sin el.",
                    static_cast<unsigned>(kBtSettleMs / 1000u));
            break;
        }
        Sleep(50);
    }
    return Nap(500u);
}

// Con poca memoria espera sin tocar el adaptador; el Bluetooth no depende de esto. false:
// el adaptador se va.
bool WaitForMemory() {
    static MemWait s_wait;
    MemWait_Clear(s_wait);
    const u32 need = (g_w ? 0u : static_cast<u32>(sizeof(AicWifi))) + (g_dma ? 0u : kDmaBytes);
    while (!Health_MayOpen("Wi-Fi", LT_MEM_LOW_WIFI, s_wait, need, true)) {
        WifiUi_Set(WIFI_UI_LOW_MEMORY);
        if (Held()) return true;        // la sesion ya sabe esperar al Bluetooth
        if (!Nap(200u)) return false;
    }
    return true;
}

// false: el adaptador se va. Al volver, el Bluetooth ya esta listo o ha pasado su
// plazo.
bool WaitHeld() {
    LogInfo("[WIFI-AIC] El Bluetooth reinicia el adaptador: el Wi-Fi espera.");
    while (Held()) if (!Nap(50u)) return false;
    return WaitForBluetooth();
}

void Serve() {
    while (!UsbBt_BootGuardReadyForEnet()) {
        if (Leaving()) return;
        Sleep(50);
    }
    WifiUi_Set(WIFI_UI_STARTING);
    LogInfo("[WIFI-AIC] %04X:%04X: firmware en marcha; empieza el Wi-Fi%s.", static_cast<unsigned>(g_s.vid),
            static_cast<unsigned>(g_s.pid), g_s.combo ? " junto al Bluetooth del mismo adaptador" : "");
    if (!WaitForBluetooth()) return;
    WifiStore_Attach(g_s.vid, g_s.pid, WIFI_DRV_AIC8800);
    if (WifiStore_NextDriver() == WIFI_DRV_NONE) {
        WifiUi_Set(WIFI_UI_NO_DRIVER);
        LogError("[WIFI-AIC] Este adaptador ya fallo en este arranque: reinicia la consola para volver a probar.");
        while (!Leaving()) Sleep(50);
        return;
    }
    bool opened = false;
    for (int tries = 0; !Leaving() && Rd(g_s.quarantine) == 0; ++tries) {
        if (!WaitForMemory()) return;
        const u32 t0 = AnyLink_NowMs();
        bool held = false;
        const bool more = Session(opened, &held);
        opened = true;
        UsbComboHold_WifiClosed(g_usbComboHold);
        if (Leaving()) return;
        if (held && Rd(g_s.quarantine) == 0) {
            if (!WaitHeld()) return;
            --tries;                    // no ha fallado nada
            continue;
        }
        WifiUi_Set(WIFI_UI_ADAPTER_ERROR);
        if (AnyLink_NowMs() - t0 > 300000u) tries = 0;      // iba bien: cuenta nueva
        if (!more || tries >= kMaxRetries || Rd(g_s.quarantine) != 0) {
            LogError("[WIFI-AIC] Wi-Fi parado. Desenchufa el adaptador y vuelve a enchufarlo. El Bluetooth no "
                     "depende de esto.");
            break;
        }
        LogInfo("[WIFI-AIC] Otro intento en %u s.", static_cast<unsigned>(kRetryMs / 1000u));
        if (!Nap(kRetryMs)) return;
    }
    while (!Leaving()) Sleep(50);
}

DWORD WINAPI ServiceProc(LPVOID) {
    Health_StackMark(HS_WIFI_AIC);
    __try {
        Serve();
        // Serve deja todo cerrado, salvo en cuarentena.
        if (Rd(g_s.quarantine) == 0) {
            InterlockedExchange(&g_s.closed, 1);
            if (Rd(g_s.removing) != 0) {
                LogInfo("[WIFI-AIC] %04X:%04X desconectado.", static_cast<unsigned>(g_s.vid),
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
        LogError("[WIFI-AIC] Excepcion en el hilo del adaptador: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        WifiThread_Detach(&g_source);
        WifiUi_Set(WIFI_UI_ADAPTER_ERROR);
    }
    Health_StackLeave(HS_WIFI_AIC);
    InterlockedExchange(&g_threadAlive, 0);
    return 0;
}

} // namespace

bool AicWifiUsb_Initialize() {
    if (Rd(g_ready) != 0) return true;
    memset(&g_s, 0, sizeof(g_s));
    WifiReg_Resolve(&g_regNext, "", 0u);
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

void AicWifiUsb_SetAppsDir(const char* dir) {
    _snprintf(g_appsDir, sizeof(g_appsDir) - 1u, "%s", dir ? dir : "");
    g_appsDir[sizeof(g_appsDir) - 1u] = '\0';
}

void AicWifiUsb_SetCountry(const char* configured, u32 consoleCountry) {
    WifiReg_Resolve(&g_regNext, configured, consoleCountry);
}

bool AicWifiUsb_MatchInterface(const u8* ifDesc, u16 vid, u16 pid) {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0 || !WifiThread_WantsDriver() || !UsbdDpc_IsSerialized() ||
        !AicWifi_IsRunningId(vid, pid)) return false;
    const u32 key = (static_cast<u32>(vid) << 16) | pid;
    if (key != g_matchKey || ifDesc[2] == 0u) memset(&g_match, 0, sizeof(g_match));     // enumeracion nueva
    g_matchKey = key;
    AicWifiEndpoints eps;
    // Los endpoints van detras de la interfaz, en la misma configuracion.
    u32 len = 0u;
    while (len < 64u && IsMemoryAddressValid(ifDesc + len) && IsMemoryAddressValid(ifDesc + len + 8u)) {
        const u8 n = ifDesc[len];
        if (n < 2u || n > 64u || (len != 0u && ifDesc[len + 1u] != 0x05u && ifDesc[len + 1u] < 0x21u)) break;
        len += n;
    }
    if (g_s.device != NULL || !AicWifi_ParseInterface(ifDesc, len, &eps)) {
        g_match.lastWasOurs = false;
        if (ifDesc[5] == 0xE0u) g_match.otherMatch = true;
        else if (ifDesc[5] == 0xFFu && g_s.device != NULL) InterlockedExchange(&g_missed, 1);
        return false;
    }
    g_matchEps = eps;
    g_match.pending = true;
    g_match.lastWasOurs = true;
    return true;
}

bool AicWifiUsb_TryAddDevice(void* device, u16 vid, u16 pid) {
    if (!device || Rd(g_ready) == 0 || !g_match.pending || g_matchKey != ((static_cast<u32>(vid) << 16) | pid)) {
        if (g_matchKey == ((static_cast<u32>(vid) << 16) | pid)) g_match.otherAdd = true;
        return false;
    }
    const u8* ep = NULL;
    __try {
        ep = g_pGetEndpoint(device, 0, kEpTypeBulk, 1);
        if (ep && !IsMemoryAddressValid(ep)) ep = NULL;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ep = NULL;
    }
    if (!AicWifi_IsOurNode(&g_match, ep ? ep[2] : static_cast<u8>(0), g_matchEps.dataIn)) {
        g_match.otherAdd = true;
        return false;
    }
    g_match.pending = false;
    if (g_s.device != NULL || Rd(g_stop) != 0 || Rd(g_s.quarantine) != 0) {
        g_pAddComplete(device, static_cast<NTSTATUS>(0xC0000001L));
        return true;
    }
    InterlockedExchange(&g_s.removing, 0);
    InterlockedExchange(&g_s.closed, 0);
    g_s.vid = vid;
    g_s.pid = pid;
    g_s.eps = g_matchEps;
    g_s.combo = g_matchEps.ifNum != 0u;
    g_s.ep0 = g_s.inData = g_s.inMsg = g_s.outData = g_s.outMsg = 0u;
    __lwsync();
    g_s.device = device;
    g_pAddComplete(device, 0);
    return true;
}

bool AicWifiUsb_IsDevice(void* device) { return device != NULL && device == g_s.device; }

void AicWifiUsb_RemoveDevice(void* device) {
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
    for (int i = 0; i < kAllCount; ++i) if (Rd(kAll[i]->busy) != 0) g_pCancelAsync(&kAll[i]->trb);
    WifiThread_Wake();
}

void AicWifiUsb_TickPassive() {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0) return;
    // Sin firmware no aparece esta interfaz: decirlo tambien aqui.
    static u32 seen = 0u;
    if (WifiThread_WantsDriver()) {
        AicBootStatus st;
        AicBoot_GetStatus(&st);
        if (st.seq != seen) {
            seen = st.seq;
            if (st.state == AIC_BOOT_MISSING || st.state == AIC_BOOT_CORRUPT || st.state == AIC_BOOT_FAILED) {
                LogError("[WIFI-AIC] Sin Wi-Fi: el adaptador no tiene su firmware (%s%s). Ver las lineas [BT-AIC].",
                         st.state == AIC_BOOT_MISSING ? "falta " :
                         st.state == AIC_BOOT_CORRUPT ? "danado: " : "la carga fallo", st.file);
            }
        }
    }
    if (InterlockedExchange(&g_missed, 0) != 0) {
        LogError("[WIFI-AIC] El adaptador ha vuelto antes de soltar la conexion anterior (o hay otro igual): su "
                 "Wi-Fi queda sin usar. Desenchufalo, espera dos segundos y vuelve a enchufarlo.");
    }
    if (g_s.device == NULL || Rd(g_s.quarantine) != 0 || Rd(g_threadAlive) != 0) return;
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
    if (!told) LogError("[WIFI-AIC] No se pudo crear el hilo del adaptador (0x%08X).", static_cast<unsigned>(status));
    told = true;
}

u8 AicWifiUsb_UiState() {
    const u8 ui = WifiUi_Get();
    if (ui != WIFI_UI_NONE || !WifiThread_WantsDriver()) return ui;
    AicBootStatus st;
    AicBoot_GetStatus(&st);
    return AicWifi_BootUi(st.state, AnyLink_NowMs() - st.sinceMs);
}

void AicWifiUsb_Shutdown() {
    if (Rd(g_ready) == 0 || InterlockedExchange(&g_stop, 1) != 0) return;
    for (int i = 0; i < 1200 && Rd(g_threadAlive) != 0; ++i) Sleep(10);
    const bool exited = Rd(g_threadAlive) == 0;
    if (g_thread != NULL) {
        if (exited) WaitForSingleObject(g_thread, 1000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    // Reclamado, pero sin haber llegado a abrir nada.
    if (exited && g_s.device != NULL && Rd(g_s.quarantine) == 0) InterlockedExchange(&g_s.closed, 1);
    InterlockedExchange(&g_shutdown, 1);
    if (exited && g_s.device != NULL && Rd(g_s.closed) != 0 && Rd(g_s.removing) != 0) {
        void* dev = g_s.device;
        g_s.device = NULL;
        UsbdDpc_RemoveComplete(dev);
    }
}

#endif // ANYLINK_WIFI_AIC && _XBOX
