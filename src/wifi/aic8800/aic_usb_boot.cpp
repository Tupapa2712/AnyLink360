// SPDX-License-Identifier: GPL-3.0-or-later
// Procedencia: codigo propio sobre los hechos de aic_load_fw
// (https://github.com/radxa-pkg/aic8800, AICSemi / Radxa); licencia sin
// aclarar, ver docs/LICENCIAS_v6.md. Ver aic_usb_boot.h.
#if ANYLINK_WIFI_AIC

#include "aic_usb_boot.h"

#include <stdio.h>
#include <string.h>

// ---------------------------------------------------------------------------
// Parte pura.
// ---------------------------------------------------------------------------

bool Aic_IsBootRom(u16 vid, u16 pid) {
    return vid == 0xA69Cu && (pid == 0x8D80u || pid == 0x8D40u);
}

bool Aic_ShouldClaim(int modeSwitch, u16 vid, u16 pid, u8 ifClass, u8 altSetting, u8 numEndpoints) {
    return modeSwitch > 0 && Aic_IsBootRom(vid, pid) && ifClass == 0xFFu && altSetting == 0u &&
           numEndpoints >= 2u;
}

bool Aic_FindEndpoints(const u8* cfg, u32 len, u8 ifNum, AicEndpoints* out) {
    if (!cfg || !out || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) return false;
    memset(out, 0, sizeof(*out));
    u32 total = static_cast<u32>(cfg[2]) | (static_cast<u32>(cfg[3]) << 8);
    if (total > len) total = len;
    out->configValue = cfg[5];
    bool here = false;
    u32 off = cfg[0];
    while (off + 2u <= total) {
        const u8* d = cfg + off;
        if (d[0] < 2u || off + d[0] > total) break;
        if (d[1] == 0x04u && d[0] >= 9u) {
            here = d[2] == ifNum && d[3] == 0u && d[5] == 0xFFu;
        } else if (here && d[1] == 0x05u && d[0] >= 7u && (d[3] & 0x03u) == 0x02u) {
            const u16 mps = static_cast<u16>((d[4] | (static_cast<u32>(d[5]) << 8)) & 0x07FFu);
            // El primero de cada sentido. Si hay un segundo de salida ("msg"),
            // la ROM del D80 no lo usa.
            if ((d[2] & 0x80u) != 0u) {
                if (out->inAddr == 0u) { out->inAddr = d[2]; out->inMaxPkt = mps; }
            } else if (out->outAddr == 0u) {
                out->outAddr = d[2];
                out->outMaxPkt = mps;
            }
        }
        off += d[0];
    }
    return out->inAddr != 0u && out->outAddr != 0u && out->inMaxPkt != 0u && out->outMaxPkt != 0u;
}

u32 Aic_RetryDelayMs(AicResult r, bool touched, int tries) {
    if (r != AIC_ERR_USB || touched || tries < 1 || tries >= AIC_MAX_USB_TRIES) return 0u;
    return 250u * static_cast<u32>(tries);
}

void Aic_FormatStatus(const AicBootStatus& st, char* out, size_t cap) {
    if (!out || cap == 0u) return;
    const char* file = st.file[0] != '\0' ? st.file : AIC_FW_TABLE;
    switch (st.state) {
        case AIC_BOOT_LOADING: _snprintf(out, cap, "INIT: AIC8800 firmware"); break;
        case AIC_BOOT_STARTED: _snprintf(out, cap, "INIT: AIC8800 firmware OK"); break;
        case AIC_BOOT_MISSING: _snprintf(out, cap, "FIRMWARE MISSING: %s", file); break;
        case AIC_BOOT_CORRUPT: _snprintf(out, cap, "FIRMWARE CORRUPT: %s", file); break;
        case AIC_BOOT_FAILED:  _snprintf(out, cap, "FIRMWARE FAILED: AIC8800D80"); break;
        default:               out[0] = '\0'; break;
    }
    out[cap - 1u] = '\0';
}

// ---------------------------------------------------------------------------
// Modulo de consola. Mismo esquema que usb_modeswitch.cpp, pero con un hilo
// propio: son mas de 1100 transferencias seguidas y lecturas de disco, que no
// caben ni en el bucle principal ni en el hilo Bluetooth.
// ---------------------------------------------------------------------------
#ifdef _XBOX

#include <xtl.h>
#include "../../anylink_time.h"
#include "../../bt_boot_guard.h"
#include "../../health.h"
#include "../../logger.h"
#include "../../sys_mem.h"
#include "../../usb_bt_driver.h"
#include "../../xbox_hooks.h"
#include "../usb_modeswitch.h"
#include "../wifi_sys_thread.h"

typedef LONG NTSTATUS;
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

namespace {

static const u32 ORD_USBD_ADD_DEVICE_COMPLETE    = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER  = 741u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE = 751u;
static const u8  kEpTypeBulk = 2u;
static const u32 kCtrlTimeoutMs = 800u;
static const u32 kBulkTimeoutMs = 2000u;
static const u32 kCancelGraceMs = 1000u;
static const u32 kSettleMs = 100u;          // tras SET_CONFIGURATION
static const u32 kFirstSearchMs = 20000u;   // el USB o el disco pueden tardar en montarse
static const u32 kSearchStepMs = 2000u;
static const u32 kRecheckStepMs = 10000u;   // luego, por si conectan la memoria mas tarde
static const int kMaxRechecks = 30;
static const u32 kLeaveBusMs = 10000u;
static const u32 kChipIdReg = 0x40500000u;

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
    u8     pad[4];
    u8     bmRequestType;
    u8     bRequest;
    u16    wValue;
    u16    wIndex;
    u16    wLength;
};
#pragma pack(pop)

typedef NTSTATUS (*FnAddComplete)(void* dev, NTSTATUS status);
typedef NTSTATUS (*FnRemoveComplete)(void* dev);
typedef void     (*FnCancelAsync)(void* trb);

enum Phase {
    PH_NEW = 0,     // reclamado, sin abrir
    PH_SEARCH,      // abierto; buscando los archivos
    PH_STARTED,     // firmware arrancado; se espera a que se vaya del bus
    PH_HOLD         // nada mas que hacer hasta que lo desenchufen
};

struct State {
    void* volatile device;
    volatile LONG  removing;
    volatile LONG  pending;
    volatile LONG  status;
    volatile LONG  closing;     // lo que hay en vuelo es un cierre: no se cancela
    volatile LONG  closed;
    void* volatile liveTrb;
    volatile LONG  rxPending;   // la recepcion va aparte: queda puesta mientras se envia
    volatile LONG  rxStatus;
    bool  rxUnread;
    bool  timedOut;
    bool  quarantine;
    bool  touched;
    int   phase;
    int   rechecks;
    u16   vid;
    u16   pid;
    u8    ifNum;
    u32   searchStartMs;
    u32   nextSearchMs;
    u32   startedMs;
    u32   chipWord;     // lo que contesto la ROM; 0 = nada todavia
    u32   ep0;
    u32   bulkIn;
    u32   bulkOut;
    AicEndpoints eps;
    __declspec(align(128)) UsbControlTrb ctrl;
    __declspec(align(128)) UsbTrb        bulk;
    __declspec(align(128)) UsbTrb        close;
    __declspec(align(128)) u8            buf[AIC_RX_BYTES];
    __declspec(align(128)) UsbTrb        rx;
    __declspec(align(128)) u8            rxBuf[AIC_RX_BYTES];
};

State g_ab;
// Solo durante la carga: lo pide y lo suelta el hilo del cargador. Ninguna transferencia
// apunta aqui (IoSend e IoRecv copian por g_ab.buf y g_ab.rxBuf).
AicLoader* g_loader = NULL;

void FreeLoader() {
    SysMem_Free(g_loader);
    g_loader = NULL;
}
AicFolder g_folder;
AicBudget g_budget;
AicBootStatus g_status;
CRITICAL_SECTION g_statusLock;
HANDLE g_thread = NULL;
volatile LONG g_threadAlive = 0;
volatile LONG g_ready = 0;
volatile LONG g_stop = 0;
volatile LONG g_shutdown = 0;
volatile LONG g_matchKey = 0;
volatile LONG g_matchIf = 0;
volatile LONG g_retry = 0;
FnAddComplete    g_pAddComplete = NULL;
FnRemoveComplete g_pRemoveComplete = NULL;
FnCancelAsync    g_pCancelAsync = NULL;

inline u16  Swap16(u16 v) { return static_cast<u16>((v >> 8) | (v << 8)); }
inline LONG Rd(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }
inline LONG Key(u16 vid, u16 pid) { return static_cast<LONG>((static_cast<u32>(vid) << 16) | pid); }

void SetStatus(u8 state, const char* file, const char* reason) {
    EnterCriticalSection(&g_statusLock);
    ++g_status.seq;
    g_status.sinceMs = AnyLink_NowMs();
    g_status.state = state;
    g_status.vid = g_ab.vid;
    g_status.pid = g_ab.pid;
    _snprintf(g_status.file, sizeof(g_status.file) - 1u, "%s", file ? file : "");
    _snprintf(g_status.reason, sizeof(g_status.reason) - 1u, "%s", reason ? reason : "");
    g_status.file[sizeof(g_status.file) - 1u] = '\0';
    g_status.reason[sizeof(g_status.reason) - 1u] = '\0';
    LeaveCriticalSection(&g_statusLock);
}

LONG OnTransferComplete(void* /*trb*/, LONG status) {
    InterlockedExchange(&g_ab.status, status);
    InterlockedExchange(&g_ab.pending, 0);
    UsbdDpc_DrainFromDpc();
    return 0;
}

LONG OnRxComplete(void* /*trb*/, LONG status) {
    InterlockedExchange(&g_ab.rxStatus, status);
    InterlockedExchange(&g_ab.rxPending, 0);
    UsbdDpc_DrainFromDpc();
    return 0;
}

bool Leaving() {
    return Rd(g_ab.removing) != 0 || Rd(g_stop) != 0;
}

void Arm(UsbTrb* trb, u32 endpoint) {
    trb->flags = 1;
    trb->endpoint = endpoint;
    trb->savedEndpoint = endpoint;
    trb->callback = reinterpret_cast<u32>(OnTransferComplete);
    g_ab.liveTrb = trb;
    InterlockedExchange(&g_ab.status, 0);
    InterlockedExchange(&g_ab.pending, 1);
    __lwsync();
}

bool WaitIdle(u32 ms, bool untilLeaving) {
    const u32 t0 = AnyLink_NowMs();
    while (Rd(g_ab.pending) != 0) {
        if (AnyLink_NowMs() - t0 >= ms || (untilLeaving && Leaving())) return false;
        Sleep(1);
    }
    return true;
}

// Espera la transferencia en vuelo. Si vence, la cancela una vez; si ni asi
// termina, el TRB puede seguir en manos de USBD y no se reutiliza nada.
bool Finish(u32 timeoutMs) {
    g_ab.timedOut = false;
    if (WaitIdle(timeoutMs, true)) return Rd(g_ab.status) == 0;
    g_ab.timedOut = !Leaving();
    // Al retirarlo ya cancela RemoveDevice; darle un momento antes de repetir.
    if (Rd(g_ab.removing) != 0 && WaitIdle(kCancelGraceMs, false)) return false;
    UsbdDpc_CancelAsync(g_ab.liveTrb);
    if (!WaitIdle(kCancelGraceMs, false)) {
        g_ab.quarantine = true;
        LogError("[BT-AIC] %04X:%04X: una transferencia no termina; adaptador en cuarentena hasta reiniciar.",
                 static_cast<unsigned>(g_ab.vid), static_cast<unsigned>(g_ab.pid));
    }
    return false;
}

// No llego a la cola de USBD: nada en vuelo, solo soltar el estado.
bool NotQueued() {
    InterlockedExchange(&g_ab.pending, 0);
    return false;
}

bool Control(u8 type, u8 req, u16 value, u16 index, u16 len) {
    if (Leaving() || g_ab.quarantine) return false;
    memset(&g_ab.ctrl, 0, sizeof(g_ab.ctrl));
    if (len != 0u) memset(g_ab.buf, 0, len);
    g_ab.ctrl.bmRequestType = type;
    g_ab.ctrl.bRequest = req;
    g_ab.ctrl.wValue = Swap16(value);
    g_ab.ctrl.wIndex = Swap16(index);
    g_ab.ctrl.wLength = Swap16(len);
    g_ab.ctrl.trb.buffer = len != 0u ? g_ab.buf : NULL;
    g_ab.ctrl.trb.length = len;
    Arm(&g_ab.ctrl.trb, g_ab.ep0);
    if (!UsbdDpc_QueueAsync(g_ab.device, &g_ab.ctrl)) return NotQueued();
    return Finish(kCtrlTimeoutMs);
}

bool Bulk(u32 endpoint, u32 len) {
    if (Leaving() || g_ab.quarantine) return false;
    memset(&g_ab.bulk, 0, sizeof(g_ab.bulk));
    g_ab.bulk.buffer = g_ab.buf;
    g_ab.bulk.length = len;
    Arm(&g_ab.bulk, endpoint);
    if (!UsbdDpc_QueueAsync(g_ab.device, &g_ab.bulk)) return NotQueued();
    return Finish(kBulkTimeoutMs);
}

bool WaitRx(u32 ms, bool untilLeaving) {
    const u32 t0 = AnyLink_NowMs();
    while (Rd(g_ab.rxPending) != 0) {
        if (AnyLink_NowMs() - t0 >= ms || (untilLeaving && Leaving())) return false;
        Sleep(1);
    }
    return true;
}

bool ArmRx() {
    if (Rd(g_ab.rxPending) != 0) return true;
    if (Leaving() || g_ab.quarantine) return false;
    memset(&g_ab.rx, 0, sizeof(g_ab.rx));
    g_ab.rx.flags = 1;
    g_ab.rx.endpoint = g_ab.bulkIn;
    g_ab.rx.savedEndpoint = g_ab.bulkIn;
    g_ab.rx.callback = reinterpret_cast<u32>(OnRxComplete);
    g_ab.rx.buffer = g_ab.rxBuf;
    g_ab.rx.length = sizeof(g_ab.rxBuf);
    g_ab.rxUnread = true;
    InterlockedExchange(&g_ab.rxStatus, 0);
    InterlockedExchange(&g_ab.rxPending, 1);
    __lwsync();
    if (UsbdDpc_QueueAsync(g_ab.device, &g_ab.rx)) return true;
    g_ab.rxUnread = false;
    InterlockedExchange(&g_ab.rxPending, 0);
    return false;
}

// Antes de cerrar el pipe de entrada. false: USBD no suelta el TRB.
bool CancelRx() {
    g_ab.rxUnread = false;
    if (Rd(g_ab.rxPending) == 0) return true;
    if (Rd(g_ab.removing) != 0 && WaitRx(kCancelGraceMs, false)) return true;
    UsbdDpc_CancelAsync(&g_ab.rx);
    if (WaitRx(kCancelGraceMs, false)) return true;
    g_ab.quarantine = true;
    LogError("[BT-AIC] %04X:%04X: la recepcion no termina; adaptador en cuarentena hasta reiniciar.",
             static_cast<unsigned>(g_ab.vid), static_cast<unsigned>(g_ab.pid));
    return false;
}

// La recepcion se pone antes de enviar, como hace el driver de Linux.
bool IoSend(void*, const u8* data, u32 len) {
    if (len > sizeof(g_ab.buf) || !ArmRx()) return false;
    memcpy(g_ab.buf, data, len);
    return Bulk(g_ab.bulkOut, len);
}

int IoRecv(void*, u8* data, u32 cap) {
    if (!g_ab.rxUnread && !ArmRx()) return -1;
    if (!WaitRx(kBulkTimeoutMs, true)) return -1;   // sigue puesta para la proxima
    g_ab.rxUnread = false;
    if (Rd(g_ab.rxStatus) != 0) return -1;
    u32 n = g_ab.rx.length;
    if (n > sizeof(g_ab.rxBuf)) n = sizeof(g_ab.rxBuf);
    if (n > cap) n = cap;
    memcpy(data, g_ab.rxBuf, n);
    return static_cast<int>(n);
}

void IoDelay(void*, u32 ms) { Sleep(ms); }
bool IoAborted(void*) { return Leaving() || g_ab.quarantine; }

void Hold(u8 state, const char* file, const char* reason) {
    g_ab.phase = PH_HOLD;
    SetStatus(state, file, reason);
}

void Fail(const char* reason) {
    if (Leaving()) return;
    Hold(AIC_BOOT_FAILED, "", reason);
    LogError("[BT-AIC] %04X:%04X: %s. Desenchufa el adaptador y vuelve a enchufarlo para otro intento.",
             static_cast<unsigned>(g_ab.vid), static_cast<unsigned>(g_ab.pid), reason);
}

void CloseOne(u32* endpoint, bool isDefault) {
    if (*endpoint == 0u || g_ab.quarantine) return;
    memset(&g_ab.close, 0, sizeof(g_ab.close));
    InterlockedExchange(&g_ab.closing, 1);
    Arm(&g_ab.close, *endpoint);
    UsbdDpc_CloseEndpoint(g_ab.device, &g_ab.close, isDefault);
    if (!WaitIdle(2u * kCancelGraceMs, false)) {
        g_ab.quarantine = true;
        LogError("[BT-AIC] Un cierre USB no termina; adaptador en cuarentena hasta reiniciar.");
        return;
    }
    InterlockedExchange(&g_ab.closing, 0);
    *endpoint = 0u;
}

bool OpenBulk() {
    if (Leaving() || g_ab.quarantine) return false;
    long st = UsbdDpc_OpenEndpoint(g_ab.device, kEpTypeBulk, g_ab.eps.inAddr, g_ab.eps.inMaxPkt, 0u, &g_ab.bulkIn);
    if (!NT_SUCCESS(st)) g_ab.bulkIn = 0u;
    if (g_ab.bulkIn == 0u) return false;
    st = UsbdDpc_OpenEndpoint(g_ab.device, kEpTypeBulk, g_ab.eps.outAddr, g_ab.eps.outMaxPkt, 0u, &g_ab.bulkOut);
    if (!NT_SUCCESS(st)) g_ab.bulkOut = 0u;
    return g_ab.bulkOut != 0u;
}

int EndpointHalted(u8 addr) {
    return Control(0x82u, 0x00u, 0u, addr, 2u) ? (g_ab.buf[0] & 1) : -1;
}

// Deja los dos pipes como recien abiertos en la consola y en el adaptador.
bool RecoverPipes(bool setConfig) {
    const int inHalt = EndpointHalted(g_ab.eps.inAddr);
    const int outHalt = EndpointHalted(g_ab.eps.outAddr);
    if (!CancelRx()) return false;
    CloseOne(&g_ab.bulkIn, false);
    CloseOne(&g_ab.bulkOut, false);
    if (g_ab.quarantine) return false;
    bool cfg = true;
    if (setConfig) {
        Control(0x00u, 0x09u, 0u, 0u, 0u);
        Sleep(kSettleMs);
        cfg = Control(0x00u, 0x09u, g_ab.eps.configValue, 0u, 0u);
        Control(0x01u, 0x0Bu, 0u, g_ab.ifNum, 0u);
        Sleep(kSettleMs);
    }
    const bool in = Control(0x02u, 0x01u, 0u, g_ab.eps.inAddr, 0u);
    const bool out = Control(0x02u, 0x01u, 0u, g_ab.eps.outAddr, 0u);
    const bool open = OpenBulk();
    LogInfo("[BT-AIC] Recuperacion: parado in=%d out=%d (-1 = no contesta), limpiar in=%d out=%d, config=%d, abrir=%d.",
            inHalt, outHalt, in ? 1 : 0, out ? 1 : 0, setConfig ? (cfg ? 1 : 0) : -1, open ? 1 : 0);
    return open;
}

// Primer comando de la referencia, nada mas abrir y antes de leer archivos: saber si la ROM
// escucha. Solo lee. Se apunta cuanto acepto, para distinguir "no acepta" de "no responde".
bool ProbeRom() {
    static const u8 addr[4] = { 0x00u, 0x00u, 0x50u, 0x40u };   // kChipIdReg
    u8 msg[AIC_TX_OVERHEAD + sizeof(addr)];
    const u32 n = Aic_BuildMessage(msg, sizeof(msg), AIC_MSG_MEM_READ, addr, sizeof(addr));
    if (n == 0u) return false;
    const u32 t0 = AnyLink_NowMs();
    const bool sent = IoSend(NULL, msg, n);
    const u32 sentMs = AnyLink_NowMs() - t0;
    const LONG sendStatus = Rd(g_ab.status);
    const u32 accepted = g_ab.bulk.length;
    int got = -1;
    bool ok = false;
    static u8 rx[AIC_RX_BYTES];     // solo el hilo del cargador
    if (sent) {
        got = IoRecv(NULL, rx, sizeof(rx));
        const u8* reply = NULL;
        u32 len = 0u;
        ok = got > 0 && Aic_FindReply(rx, static_cast<u32>(got), AIC_MSG_MEM_READ_CFM, &reply, &len);
        if (ok && reply && len >= 8u) {
            g_ab.chipWord = reply[4] | (static_cast<u32>(reply[5]) << 8) | (static_cast<u32>(reply[6]) << 16) |
                            (static_cast<u32>(reply[7]) << 24);
        }
    }
    if (Leaving()) return false;
    LogInfo("[BT-AIC] Prueba de la ROM (0x%08X): enviado=%d (0x%08X, %u de %u bytes, %u ms), recibido=%d "
            "(0x%08X), respuesta valida=%d, chip=0x%08X MCU %d.", static_cast<unsigned>(kChipIdReg), sent ? 1 : 0,
            static_cast<unsigned>(sendStatus), static_cast<unsigned>(accepted), static_cast<unsigned>(n),
            static_cast<unsigned>(sentMs), got, static_cast<unsigned>(Rd(g_ab.rxStatus)), ok ? 1 : 0,
            static_cast<unsigned>(g_ab.chipWord), g_ab.chipWord == 0u ? -1 : Aic_IsMcu1(g_ab.chipWord) ? 1 : 0);
    return ok;
}

bool OpenDevice() {
    long st = UsbdDpc_OpenDefaultEndpoint(g_ab.device, &g_ab.ep0);
    if (!NT_SUCCESS(st)) g_ab.ep0 = 0u;
    if (g_ab.ep0 == 0u) { Fail("no se pudo abrir el adaptador"); return false; }
    if (!Control(0x80u, 0x06u, 0x0200u, 0u, 255u) ||
        !Aic_FindEndpoints(g_ab.buf, g_ab.ctrl.trb.length < 255u ? g_ab.ctrl.trb.length : 255u,
                           g_ab.ifNum, &g_ab.eps)) {
        Fail("configuracion USB ilegible");
        return false;
    }
    if (g_ab.eps.inMaxPkt != 512u || g_ab.eps.outMaxPkt != 512u) {
        Fail("conectado sin USB de alta velocidad; prueba otro puerto o sin hub");
        return false;
    }
    // Sin GET ni SET_CONFIGURATION: USBD ya la puso al enumerar, antes de avisar, y Linux
    // tampoco la repite. Con ella la ROM contestaba por control y rechazaba el primer envio.
    if (!OpenBulk()) { Fail("no se pudieron abrir los endpoints bulk"); return false; }
    bool ok = ProbeRom();
    LogInfo("[BT-AIC] Abierto: config=%u (la de USBD, sin repetir) in=0x%02X out=0x%02X, contesta=%d.",
            static_cast<unsigned>(g_ab.eps.configValue),
            static_cast<unsigned>(g_ab.eps.inAddr), static_cast<unsigned>(g_ab.eps.outAddr), ok ? 1 : 0);
    // Sin reiniciar su puerto: solo se limpia lo suyo, y a la segunda se configura desde cero.
    for (int i = 0; i < 2 && !ok && !Leaving() && !g_ab.quarantine; ++i) ok = RecoverPipes(i == 1) && ProbeRom();
    if (ok || Leaving() || g_ab.quarantine || !CancelRx()) return ok;
    LogError("[BT-AIC] La ROM contesta por control pero no acepta datos; se deja quieta hasta que la desenchufen.");
    Fail("la carga del firmware fallo");
    return false;
}

void LogWhereToCopy() {
    LogError("[BT-AIC] Instala el firmware de AnyLink (Apps\\AnyLink 360\\firmware) o copialo en "
             "AnyLink\\firmware\\aic8800 de una unidad (docs/wifi/AIC8800_BT.md).");
    const u32 chip = AicBoot_ChipWord();
    LogError("[BT-AIC] Este chip (0x%08X) pide: %s, %s, %s y %s%s.", static_cast<unsigned>(chip),
             Aic_TableFileFor(chip), AIC_FW_ADID, Aic_PatchFileFor(chip), Aic_MainFileFor(chip),
             Aic_IsMcu1(chip) ? "" : ", mas fw_patch_8800d80_u02_ext0.bin");
}

void OnMissing(const char* file) {
    const u32 now = AnyLink_NowMs();
    if (now - g_ab.searchStartMs < kFirstSearchMs) {
        g_ab.nextSearchMs = now + kSearchStepMs;
        return;
    }
    if (g_ab.rechecks == 0) {
        SetStatus(AIC_BOOT_MISSING, file, "Instalar el firmware de AnyLink y reconectar");
        LogError("[BT-AIC] %04X:%04X sin Bluetooth: falta el firmware (%s)%s%s.",
                 static_cast<unsigned>(g_ab.vid), static_cast<unsigned>(g_ab.pid), file,
                 g_folder.dir[0] != '\0' ? " en " : "", g_folder.dir);
        LogWhereToCopy();
    }
    if (++g_ab.rechecks > kMaxRechecks) {
        g_ab.phase = PH_HOLD;
        return;
    }
    g_ab.nextSearchMs = now + kRecheckStepMs;
}

void TryLoad() {
    if (static_cast<LONG>(AnyLink_NowMs() - g_ab.nextSearchMs) < 0) return;
    const int found = AicFw_PickFolder(kAicFwDirs, kAicFwDirCount, AicBoot_ChipWord(), &g_folder);
    if (found < AIC_FOLDER_COMPLETE && (found == 0 || AnyLink_NowMs() - g_ab.searchStartMs < kFirstSearchMs)) {
        OnMissing(Aic_TableFileFor(AicBoot_ChipWord()));
        return;
    }
    if (!g_loader) g_loader = static_cast<AicLoader*>(SysMem_Alloc(sizeof(AicLoader)));
    if (!g_loader) {
        // Sin gastar intento: el adaptador no se ha tocado y se vuelve a mirar.
        if (g_ab.rechecks == 0) {
            LogError("[BT-AIC] Sin memoria para cargar el firmware (%u KB); se vuelve a intentar.",
                     static_cast<unsigned>(sizeof(AicLoader) / 1024u + 1u));
        }
        if (++g_ab.rechecks > kMaxRechecks) Hold(AIC_BOOT_FAILED, "", "sin memoria");
        else g_ab.nextSearchMs = AnyLink_NowMs() + kRecheckStepMs;
        return;
    }
    if (!Aic_BudgetTake(&g_budget, AnyLink_NowMs())) {
        Hold(AIC_BOOT_FAILED, "", "intentos agotados; reinicia la consola");
        LogError("[BT-AIC] Agotados los intentos de carga (%d fallidos, o %d seguidos en un minuto). No se "
                 "vuelve a tocar el adaptador hasta reiniciar la consola.",
                 AIC_MAX_FAILED_LOADS, AIC_MAX_QUICK_LOADS);
        return;
    }
    AicIo io;
    io.user = NULL;
    io.send = IoSend;
    io.recv = IoRecv;
    io.delayMs = IoDelay;
    io.aborted = IoAborted;
    AicFiles files;
    AicFw_BindFiles(&g_folder, &files);
    Aic_Init(g_loader, io, files);
    if (g_ab.rechecks == 0) SetStatus(AIC_BOOT_LOADING, "", "");
    const u32 t0 = AnyLink_NowMs();
    AicResult r = Aic_Load(g_loader);
    for (int tries = 1; !Leaving() && !g_ab.quarantine; ++tries) {
        const u32 waitMs = Aic_RetryDelayMs(r, g_loader->touched, tries);
        if (r == AIC_ERR_USB) {
            LogError("[BT-AIC] Fallo USB en el intento %d: %s (envio=0x%08X vencido=%d, recepcion=0x%08X "
                     "pendiente=%d).", tries, g_loader->error, static_cast<unsigned>(Rd(g_ab.status)),
                     g_ab.timedOut ? 1 : 0, static_cast<unsigned>(Rd(g_ab.rxStatus)),
                     static_cast<int>(Rd(g_ab.rxPending)));
        }
        if (waitMs == 0u) break;
        if (!RecoverPipes(tries >= 2)) break;
        Sleep(waitMs);
        Aic_Init(g_loader, io, files);
        r = Aic_Load(g_loader);
    }
    const u32 took = AnyLink_NowMs() - t0;
    if (!g_loader->touched) Aic_BudgetRefund(&g_budget);
    else g_ab.touched = true;

    if (r == AIC_OK) {
        g_ab.phase = PH_STARTED;
        g_ab.startedMs = AnyLink_NowMs();
        BtAic_NoteLoaded(Aic_MainFileFor(g_loader->chipWord));
        LogInfo("[BT-AIC] Firmware arrancado desde %s: %s, chip=0x%08X version=0x%08X, %u bytes en %u ms, "
                "estado de bloques=0x%X. Debe volver como A69C:8D81 o 368B:8D81.",
                g_folder.dir, Aic_MainFileFor(g_loader->chipWord), static_cast<unsigned>(g_loader->chipWord),
                static_cast<unsigned>(g_loader->fwVersion), static_cast<unsigned>(g_loader->bytesSent),
                static_cast<unsigned>(took), static_cast<unsigned>(g_loader->blockStatus));
        SetStatus(AIC_BOOT_STARTED, "", "");
    } else if (r == AIC_ERR_MISSING && !g_loader->touched) {
        OnMissing(g_loader->file);
    } else if (r == AIC_ERR_BAD_FILE) {
        Hold(AIC_BOOT_CORRUPT, g_loader->file, g_loader->error);
        LogError("[BT-AIC] Firmware danado: %s\\%s (%s)%s.", g_folder.dir, g_loader->file, g_loader->error,
                 g_loader->touched ? "; carga a medias" : "; no se ha escrito nada en el adaptador");
        LogWhereToCopy();
    } else if (!Leaving()) {
        LogError("[BT-AIC] Carga interrumpida en %s tras %u bytes: %s (chip=0x%08X).",
                 g_loader->file[0] != '\0' ? g_loader->file : "la identificacion",
                 static_cast<unsigned>(g_loader->bytesSent),
                 g_loader->error[0] != '\0' ? g_loader->error : "archivo no disponible",
                 static_cast<unsigned>(g_loader->chipWord));
        Fail(r == AIC_ERR_CHIP ? "version del chip sin soporte" : "la carga del firmware fallo");
    }
}

// Nada en vuelo aqui salvo la recepcion: lo demas se espera en Finish.
void CloseDevice() {
    if (Rd(g_ab.closed) != 0 || !CancelRx()) return;
    CloseOne(&g_ab.bulkIn, false);
    CloseOne(&g_ab.bulkOut, false);
    CloseOne(&g_ab.ep0, true);
    if (!g_ab.quarantine) InterlockedExchange(&g_ab.closed, 1);
}

void ReleaseDevice() {
    void* dev = g_ab.device;
    __lwsync();
    g_ab.device = NULL;
    if (dev) UsbdDpc_RemoveComplete(dev);
}

// Una vuelta. false: no queda dispositivo que atender.
bool Service() {
    if (g_ab.device == NULL) return false;
    if (g_ab.quarantine) return false;
    if (Rd(g_ab.removing) != 0) {
        CloseDevice();
        if (Rd(g_ab.closed) == 0) return false;
        if (g_ab.phase == PH_STARTED) {
            Aic_BudgetSuccess(&g_budget, AnyLink_NowMs());
            LogInfo("[BT-AIC] La ROM se ha ido del bus %u ms despues de arrancar el firmware.",
                    static_cast<unsigned>(AnyLink_NowMs() - g_ab.startedMs));
        } else {
            LogInfo("[BT-AIC] %04X:%04X desconectado.", static_cast<unsigned>(g_ab.vid),
                    static_cast<unsigned>(g_ab.pid));
            SetStatus(AIC_BOOT_IDLE, "", "");
        }
        ReleaseDevice();
        return false;
    }
    if (!UsbBt_BootGuardReadyForEnet()) return true; // nada de trafico USB antes de superar el logo
    if (InterlockedExchange(&g_retry, 0) != 0 && !g_ab.touched && g_ab.bulkOut != 0u &&
        (g_ab.phase == PH_SEARCH || g_ab.phase == PH_HOLD)) {
        g_ab.phase = PH_SEARCH;
        g_ab.rechecks = 0;
        g_ab.nextSearchMs = AnyLink_NowMs();
    }
    if (g_ab.phase == PH_NEW) {
        LogInfo("[BT-AIC] %04X:%04X: AIC8800D80 en modo ROM; se le va a cargar el firmware.",
                static_cast<unsigned>(g_ab.vid), static_cast<unsigned>(g_ab.pid));
        SetStatus(AIC_BOOT_LOADING, "", "");
        if (OpenDevice()) {
            g_ab.phase = PH_SEARCH;
            g_ab.searchStartMs = AnyLink_NowMs();
            g_ab.nextSearchMs = g_ab.searchStartMs;
        }
    } else if (g_ab.phase == PH_SEARCH) {
        TryLoad();
        FreeLoader();
    } else if (g_ab.phase == PH_STARTED && AnyLink_NowMs() - g_ab.startedMs > kLeaveBusMs) {
        Fail("el firmware no arranco: el adaptador no se ha ido del bus");
    }
    return true;
}

DWORD WINAPI BootThreadProc(LPVOID) {
    __try {
        Health_StackMark(HS_AIC_BOOT);
        while (Rd(g_stop) == 0 && Service()) Sleep(20);
        if (Rd(g_stop) != 0 && g_ab.device != NULL && !g_ab.quarantine) CloseDevice();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_ab.quarantine = true;
        LogError("[BT-AIC] Excepcion en la carga del firmware: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
    FreeLoader();
    Health_StackLeave(HS_AIC_BOOT);
    InterlockedExchange(&g_threadAlive, 0);
    return 0;
}

} // namespace

bool AicBoot_Initialize() {
    if (Rd(g_ready) != 0) return true;
    memset(&g_ab, 0, sizeof(g_ab));
    memset(&g_budget, 0, sizeof(g_budget));
    memset(&g_status, 0, sizeof(g_status));
    InitializeCriticalSection(&g_statusLock);
    g_pAddComplete = reinterpret_cast<FnAddComplete>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_ADD_DEVICE_COMPLETE));
    g_pRemoveComplete = reinterpret_cast<FnRemoveComplete>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REMOVE_DEVICE_COMPLETE));
    g_pCancelAsync = reinterpret_cast<FnCancelAsync>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_CANCEL_ASYNC_TRANSFER));
    if (!g_pAddComplete || !g_pRemoveComplete || !g_pCancelAsync) {
        LogError("[BT-AIC] Faltan exports USBD; carga de firmware AIC desactivada.");
        return false;
    }
    InterlockedExchange(&g_ready, 1);
    return true;
}

bool AicBoot_MatchInterface(const u8* ifDesc, u16 vid, u16 pid) {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0 || g_ab.device != NULL || !UsbdDpc_IsSerialized()) return false;
    if (!Aic_ShouldClaim(UsbModeSwitch_GetMode(), vid, pid, ifDesc[5], ifDesc[3], ifDesc[4])) return false;
    InterlockedExchange(&g_matchIf, ifDesc[2]);
    InterlockedExchange(&g_matchKey, Key(vid, pid));
    return true;
}

bool AicBoot_TryAddDevice(void* device, u16 vid, u16 pid) {
    if (!device || Rd(g_ready) == 0) return false;
    const LONG key = Key(vid, pid);
    if (key == 0 || InterlockedCompareExchange(&g_matchKey, 0, key) != key) return false;
    if (g_ab.device != NULL || Rd(g_stop) != 0) {
        g_pAddComplete(device, static_cast<NTSTATUS>(0xC0000001L));
        return true;
    }
    InterlockedExchange(&g_ab.removing, 0);
    InterlockedExchange(&g_ab.pending, 0);
    InterlockedExchange(&g_ab.rxPending, 0);
    g_ab.rxUnread = false;
    InterlockedExchange(&g_ab.closing, 0);
    InterlockedExchange(&g_ab.closed, 0);
    InterlockedExchange(&g_retry, 0);
    g_ab.touched = false;
    g_ab.chipWord = 0u;
    g_ab.phase = PH_NEW;
    g_ab.rechecks = 0;
    g_ab.vid = vid;
    g_ab.pid = pid;
    g_ab.ifNum = static_cast<u8>(Rd(g_matchIf));
    g_ab.ep0 = 0u;
    g_ab.bulkIn = 0u;
    g_ab.bulkOut = 0u;
    __lwsync();
    g_ab.device = device;
    g_pAddComplete(device, 0);
    return true;
}

bool AicBoot_IsDevice(void* device) {
    return device != NULL && device == g_ab.device;
}

void AicBoot_RemoveDevice(void* device) {
    if (!device || device != g_ab.device) return;
    if (InterlockedExchange(&g_ab.removing, 1) != 0) return;
    if (Rd(g_shutdown) != 0) {
        // Ya no hay hilo que cierre nada: completar solo si quedo todo cerrado.
        if (Rd(g_ab.closed) != 0) {
            g_ab.device = NULL;
            g_pRemoveComplete(device);
        }
        return;
    }
    if (Rd(g_ab.pending) != 0 && Rd(g_ab.closing) == 0) g_pCancelAsync(g_ab.liveTrb);
    if (Rd(g_ab.rxPending) != 0) g_pCancelAsync(&g_ab.rx);
}

void AicBoot_TickPassive() {
    if (Rd(g_ready) == 0 || Rd(g_stop) != 0 || g_ab.device == NULL || g_ab.quarantine) return;
    if (Rd(g_threadAlive) != 0) return;
    if (g_thread != NULL) {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    InterlockedExchange(&g_threadAlive, 1);
    DWORD status = 0u;
    g_thread = WifiSys_StartThread(BootThreadProc, 64u * 1024u, &status);
    if (g_thread != NULL) return;
    InterlockedExchange(&g_threadAlive, 0);     // se reintenta en la vuelta siguiente
    static bool told = false;
    if (!told) LogError("[BT-AIC] No se pudo crear el hilo de carga (0x%08X).", static_cast<unsigned>(status));
    told = true;
}

void AicBoot_GetStatus(AicBootStatus* out) {
    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (Rd(g_ready) == 0) return;
    EnterCriticalSection(&g_statusLock);
    *out = g_status;
    LeaveCriticalSection(&g_statusLock);
}

u32 AicBoot_ChipWord() {
    return g_ab.chipWord != 0u ? g_ab.chipWord : AIC_CHIP_UNKNOWN;
}

void AicBoot_RequestRetry() {
    if (Rd(g_ready) != 0) InterlockedExchange(&g_retry, 1);
}

void AicBoot_Shutdown() {
    if (Rd(g_ready) == 0 || InterlockedExchange(&g_stop, 1) != 0) return;
    // El hilo sale en cuanto termina la transferencia en curso y cierra.
    for (int i = 0; i < 800 && Rd(g_threadAlive) != 0; ++i) Sleep(10);
    const bool exited = Rd(g_threadAlive) == 0;
    if (g_thread != NULL) {
        if (exited) WaitForSingleObject(g_thread, 1000);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    __try {
        if (exited && g_ab.device != NULL && !g_ab.quarantine) CloseDevice(); // hilo nunca creado
        InterlockedExchange(&g_shutdown, 1);
        if (exited && g_ab.device != NULL && Rd(g_ab.closed) != 0 && Rd(g_ab.removing) != 0) ReleaseDevice();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_shutdown, 1);
    }
}

#endif // _XBOX
#endif // ANYLINK_WIFI_AIC
