// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_modeswitch.h"
#include "wifi_device_db.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Parte pura.
// ---------------------------------------------------------------------------

MswVerdict Msw_Decide(int setting, u16 vid, u16 pid, u8 ifClass, u8 ifSub, u8 ifProto,
                      u8 altSetting, u8 numEndpoints) {
    if (setting != USB_MSW_TABLE && setting != USB_MSW_AMBIGUOUS) return MSW_IGNORE;
    // Bulk-Only (50h) con comandos SCSI (06h) o de CD-ROM (02h, 05h).
    if (ifClass != 0x08u || ifProto != 0x50u || altSetting != 0u || numEndpoints < 2u) return MSW_IGNORE;
    if (ifSub != 0x06u && ifSub != 0x02u && ifSub != 0x05u) return MSW_IGNORE;
    const WifiDevice* d = Wifi_FindDevice(vid, pid);
    if (!d || (d->flags & WIFI_F_STORAGE) == 0) return MSW_IGNORE;
    if ((d->flags & WIFI_F_AMBIGUOUS_ID) != 0) {
        return setting == USB_MSW_AMBIGUOUS ? MSW_CLAIM_CHECK_PRODUCT : MSW_IGNORE;
    }
    return MSW_CLAIM;
}

bool Msw_NeedsWifi(u16 vid, u16 pid) {
    const WifiDevice* d = Wifi_FindDevice(vid, pid);
    return d && (d->flags & WIFI_F_WIFI_ONLY) != 0;
}

bool Msw_IsKnown88M80(const char* product) {
    return product && strncmp(product, "88M80", 5) == 0;
}

bool Msw_BuildCbw(u8 command, u32 tag, u8 lun, u8 out[31]) {
    if (!out || lun > 15u) return false;
    memset(out, 0, MSW_CBW_BYTES);
    out[0] = 'U'; out[1] = 'S'; out[2] = 'B'; out[3] = 'C';
    out[4] = static_cast<u8>(tag);
    out[5] = static_cast<u8>(tag >> 8);
    out[6] = static_cast<u8>(tag >> 16);
    out[7] = static_cast<u8>(tag >> 24);
    // 8..11 dCBWDataTransferLength = 0 y 12 bmCBWFlags = 0: sin datos.
    out[13] = lun;
    u8* cdb = out + 15;
    switch (command) {
        case MSW_CMD_START_STOP:
            out[14] = 6u;
            cdb[0] = 0x1Bu;
            cdb[4] = 0x02u;
            return true;
        case MSW_CMD_ALLOW_REMOVAL:
            out[14] = 6u;
            cdb[0] = 0x1Eu;
            return true;
        case MSW_CMD_AIC_88M80:
            // Clon 1111:1111 con producto "88M80": no atiende la expulsion. El
            // CDB FD 00.. F2 (16 bytes) esta publicado en
            // https://github.com/olamellberg/AIC8800D80 (Ola Mellberg, MIT) y lo
            // repite https://github.com/shenmintao/aic8800d80. No se envia a
            // ningun otro VID:PID: esas fuentes solo lo dan para este.
            out[14] = 16u;
            cdb[0] = 0xFDu;
            cdb[15] = 0xF2u;
            return true;
        default:
            return false;
    }
}

u8 Msw_CheckCsw(const u8* csw, u32 len, u32 tag) {
    if (!csw || len != MSW_CSW_BYTES) return MSW_RES_NO_ANSWER;
    if (csw[0] != 'U' || csw[1] != 'S' || csw[2] != 'B' || csw[3] != 'S') return MSW_RES_NO_ANSWER;
    const u32 t = static_cast<u32>(csw[4]) | (static_cast<u32>(csw[5]) << 8) |
                  (static_cast<u32>(csw[6]) << 16) | (static_cast<u32>(csw[7]) << 24);
    if (t != tag || csw[12] > 2u) return MSW_RES_NO_ANSWER;
    if (csw[12] == 2u) return MSW_RES_NO_ANSWER; // error de fase: exige recuperar el transporte
    return csw[12] == 0u ? MSW_RES_OK : MSW_RES_FAILED;
}

enum {
    MSW_PH_IDLE = 0,
    MSW_PH_EJECT1,
    MSW_PH_WAIT1,
    MSW_PH_ALLOW,
    MSW_PH_EJECT2,
    MSW_PH_WAIT2,
    MSW_PH_DONE
};

void Msw_SequenceInit(MswSequence* s, bool vendorCommand) {
    s->phase = MSW_PH_IDLE;
    s->vendor = vendorCommand ? 1u : 0u;
    s->sent = 0u;
}

static MswStep MswSend(MswSequence* s, u8 phase, u8 command) {
    MswStep r;
    s->phase = phase;
    ++s->sent;
    r.action = MSW_ACT_SEND;
    r.command = command;
    r.waitMs = 0u;
    return r;
}

static MswStep MswWait(MswSequence* s, u8 phase) {
    MswStep r;
    s->phase = phase;
    r.action = MSW_ACT_WAIT;
    r.command = MSW_CMD_NONE;
    r.waitMs = MSW_REENUM_WAIT_MS;
    return r;
}

MswStep Msw_Next(MswSequence* s, u8 result) {
    switch (s->phase) {
        case MSW_PH_IDLE:
            if (s->vendor) return MswSend(s, MSW_PH_EJECT2, MSW_CMD_AIC_88M80);
            return MswSend(s, MSW_PH_EJECT1, MSW_CMD_START_STOP);
        case MSW_PH_EJECT1:
            if (result == MSW_RES_OK) return MswWait(s, MSW_PH_WAIT1);
            return MswSend(s, MSW_PH_ALLOW, MSW_CMD_ALLOW_REMOVAL);
        case MSW_PH_WAIT1:
            return MswSend(s, MSW_PH_ALLOW, MSW_CMD_ALLOW_REMOVAL);
        case MSW_PH_ALLOW:
            return MswSend(s, MSW_PH_EJECT2, MSW_CMD_START_STOP);
        case MSW_PH_EJECT2:
            // Aunque no haya CSW: algunos se van del bus sin contestar.
            return MswWait(s, MSW_PH_WAIT2);
        default:
            break;
    }
    MswStep r;
    s->phase = MSW_PH_DONE;
    r.action = MSW_ACT_GIVE_UP;
    r.command = MSW_CMD_NONE;
    r.waitMs = 0u;
    return r;
}

static u32 MswKey(u16 vid, u16 pid) {
    return (static_cast<u32>(vid) << 16) | pid;
}

void Msw_AttemptsInit(MswAttempts* a) {
    for (int i = 0; i < MSW_ATTEMPT_SLOTS; ++i) {
        a->key[i] = 0u;
        a->used[i] = 0u;
    }
}

bool Msw_AttemptsLeft(const MswAttempts* a, u16 vid, u16 pid) {
    const u32 key = MswKey(vid, pid);
    for (int i = 0; i < MSW_ATTEMPT_SLOTS; ++i) {
        if (a->key[i] == key) return a->used[i] < static_cast<u32>(MSW_MAX_ATTEMPTS);
        if (a->key[i] == 0u) return true;
    }
    return false; // sin sitio para contar: no se intenta
}

static int MswSlot(MswAttempts* a, u16 vid, u16 pid) {
    const u32 key = MswKey(vid, pid);
    for (int i = 0; i < MSW_ATTEMPT_SLOTS; ++i) {
        if (a->key[i] == key) return i;
        if (a->key[i] == 0u) {
            a->used[i] = 0u;
            a->key[i] = key;
            return i;
        }
    }
    return -1;
}

bool Msw_TakeAttempt(MswAttempts* a, u16 vid, u16 pid) {
    const int i = MswSlot(a, vid, pid);
    if (i < 0 || a->used[i] >= static_cast<u32>(MSW_MAX_ATTEMPTS)) return false;
    a->used[i] = a->used[i] + 1u;
    return true;
}

void Msw_BlockForBoot(MswAttempts* a, u16 vid, u16 pid) {
    const int i = MswSlot(a, vid, pid);
    if (i >= 0) a->used[i] = static_cast<u32>(MSW_MAX_ATTEMPTS);
}

bool Msw_FindBulkEndpoints(const u8* cfg, u32 len, u8 ifNum, MswBulkEndpoints* out) {
    if (!cfg || !out || len < 9u || cfg[0] < 9u || cfg[1] != 0x02u) return false;
    memset(out, 0, sizeof(*out));
    u32 total = static_cast<u32>(cfg[2]) | (static_cast<u32>(cfg[3]) << 8);
    if (total > len) total = len;
    out->configValue = cfg[5];
    bool here = false;
    u32 off = cfg[0];
    while (off + 2u <= total) {
        const u8 dl = cfg[off];
        if (dl < 2u || off + dl > total) break;
        const u8* d = cfg + off;
        if (d[1] == 0x04u && dl >= 9u) {
            here = (d[2] == ifNum && d[3] == 0u && d[5] == 0x08u && d[7] == 0x50u);
        } else if (d[1] == 0x05u && dl >= 7u && here && (d[3] & 0x03u) == 0x02u) {
            const u16 mps = static_cast<u16>((d[4] | (static_cast<u32>(d[5]) << 8)) & 0x07FFu);
            if ((d[2] & 0x80u) != 0u) {
                if (out->inAddr == 0u) { out->inAddr = d[2]; out->inMaxPkt = mps; }
            } else if (out->outAddr == 0u) {
                out->outAddr = d[2]; out->outMaxPkt = mps;
            }
        }
        off += dl;
    }
    return out->inAddr != 0u && out->outAddr != 0u && out->inMaxPkt != 0u && out->outMaxPkt != 0u;
}

// Nodo: +4 driver, +8 bit 7 (se va), +0Ah direccion, +0Bh tipo (bits 0-2; 5: interfaz),
// +0Dh padre, +0Eh primer hijo, +0Fh hermano. FFh: ninguno.
bool Msw_LastDevice(const u8* pool, u8 root, MswColdView* out) {
    memset(out, 0, sizeof(*out));
    u8 todo[MSW_POOL_NODES];
    bool seen[MSW_POOL_NODES];
    memset(seen, 0, sizeof(seen));
    u32 count = 0u;
    u8 best = 0u;
    if (root >= MSW_POOL_NODES) return false;
    seen[root] = true;
    todo[count++] = root;
    for (u32 at = 0u; at < count; ++at) {
        const u8 self = todo[at];
        for (u8 c = pool[self * 16u + 14u]; c != 0xFFu; c = pool[c * 16u + 15u]) {
            if (c >= MSW_POOL_NODES || seen[c] || pool[c * 16u + 13u] != self) return false;
            seen[c] = true;
            const u8* n = pool + c * 16u;
            if ((n[11] & 7u) == 5u) continue;           // interfaz: la cuenta su padre
            todo[count++] = c;
            if ((n[8] & 0x80u) != 0u || n[10] < best) continue;
            out->sure = n[10] > best;
            best = n[10];
            out->node = c;
        }
    }
    if (best == 0u) return false;
    const u8* d = pool + out->node * 16u;
    for (u8 c = 0xFEu; c != 0xFFu;) {                   // el nodo y, despues, sus interfaces
        const u8* n = c == 0xFEu ? d : pool + c * 16u;
        const u32 drv = (static_cast<u32>(n[4]) << 24) | (static_cast<u32>(n[5]) << 16) |
                        (static_cast<u32>(n[6]) << 8) | n[7];
        if (drv != 0u) { ++out->owned; out->driver = drv; }
        if (c != 0xFEu) ++out->parts;
        c = c == 0xFEu ? d[14] : n[15];
    }
    return true;
}

bool Msw_CanColdReset(int setting, u16 vid, u16 pid, const MswColdView& view, u32 driverClass) {
    // Los ambiguos nunca se tocan en frio: aun no se ha podido leer su producto.
    if (Msw_Decide(setting, vid, pid, 0x08u, 0x06u, 0x50u, 0u, 2u) != MSW_CLAIM) return false;
    return view.sure && view.parts <= 1u && view.owned == 1u && driverClass == MSW_DRIVER_STORAGE;
}

// ---------------------------------------------------------------------------
// Modulo de consola.
// ---------------------------------------------------------------------------
#ifdef _XBOX

#include <xtl.h>
#include <stdio.h>
#include "../anylink_time.h"
#include "../bt_boot_guard.h"
#include "wifi_thread.h"
#include "../logger.h"
#include "../usb_bt_driver.h"
#include "../xbox_hooks.h"

typedef LONG NTSTATUS;
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

namespace {

static const u32 ORD_USBD_ADD_DEVICE_COMPLETE    = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER  = 741u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE = 751u;
static const u32 ORD_USBD_GET_DEVICE_DESCRIPTOR  = 759u;
static const u8  kEpTypeBulk = 2u;
static const u32 kCtrlTimeoutMs = 800u;
static const u32 kCancelGraceMs = 1000u;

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

typedef NTSTATUS  (*FnAddComplete)(void* dev, NTSTATUS status);
typedef NTSTATUS  (*FnRemoveComplete)(void* dev);
typedef void      (*FnCancelAsync)(void* trb);
typedef const u8* (*FnGetDeviceDescriptor)(void* dev);

enum Phase {
    PH_IDLE = 0,
    PH_OPEN,            // reclamado: abrir EP0
    PH_GET_CONFIG,
    PH_GET_CURRENT,
    PH_SET_CONFIG,
    PH_GET_PRODUCT,     // solo VID:PID ambiguo
    PH_OPEN_BULK,
    PH_SEND_CBW,
    PH_READ_CSW,
    PH_RESET_BOT,       // recuperacion Bulk-Only: 21h/FFh y los dos halts
    PH_CLEAR_IN,
    PH_CLEAR_OUT,
    PH_CLOSE_IN,
    PH_CLOSE_OUT,
    PH_NEXT,            // pedir el paso siguiente a Msw_Next
    PH_WAIT_REENUM,
    PH_HOLD             // sin nada mas que hacer hasta que lo desenchufen
};

struct State {
    void* volatile device;
    volatile LONG  removing;
    volatile LONG  pending;     // transferencia (o cierre) en vuelo
    volatile LONG  status;
    volatile LONG  addLog;
    volatile LONG  closeStage;
    LONG  phase;
    bool  cancelled;
    bool  quarantine;
    bool  checkProduct;
    u16   vid;
    u16   pid;
    u8    ifNum;
    u8    iProduct;
    u8    lastResult;
    u32   attachMs;
    u32   deadlineMs;
    u32   tag;
    u32   ep0;
    u32   bulkIn;
    u32   bulkOut;
    MswBulkEndpoints eps;
    MswSequence seq;
    MswStep     step;
    __declspec(align(128)) UsbControlTrb ctrl;
    __declspec(align(128)) UsbTrb        bulk;
    __declspec(align(128)) UsbTrb        close;
    __declspec(align(128)) u8            buf[256];
};

State g_ms;
MswAttempts g_attempts;
volatile LONG g_mode = USB_MSW_UNSET;
volatile LONG g_ready = 0;
volatile LONG g_shutdown = 0;
volatile LONG g_tickBusy = 0;
volatile LONG g_matchKey = 0;
volatile LONG g_matchIf = 0;
volatile LONG g_matchCheck = 0;
volatile LONG g_giveBack = 0;
FnAddComplete         g_pAddComplete = NULL;
FnRemoveComplete      g_pRemoveComplete = NULL;
FnCancelAsync         g_pCancelAsync = NULL;
FnGetDeviceDescriptor g_pGetDevDesc = NULL;

inline u16 Swap16(u16 v) { return static_cast<u16>((v >> 8) | (v << 8)); }
inline LONG Rd(volatile LONG& v) { return InterlockedCompareExchange(&v, 0, 0); }

const char* CommandName(u8 c) {
    switch (c) {
        case MSW_CMD_START_STOP:    return "START STOP UNIT (expulsar)";
        case MSW_CMD_ALLOW_REMOVAL: return "PREVENT ALLOW MEDIUM REMOVAL (permitir)";
        case MSW_CMD_AIC_88M80:     return "comando del clon 88M80";
        default:                    return "-";
    }
}

LONG OnTransferComplete(void* /*trb*/, LONG status) {
    InterlockedExchange(&g_ms.status, status);
    InterlockedExchange(&g_ms.pending, 0);
    UsbdDpc_DrainFromDpc();
    return 0;
}

void Arm(u32 timeoutMs) {
    g_ms.cancelled = false;
    g_ms.deadlineMs = AnyLink_NowMs() + timeoutMs;
    InterlockedExchange(&g_ms.status, 0);
    InterlockedExchange(&g_ms.pending, 1);
    __lwsync();
}

void Queue(void* trb) {
    if (UsbdDpc_QueueAsync(g_ms.device, trb)) return;
    InterlockedExchange(&g_ms.status, -1);
    InterlockedExchange(&g_ms.pending, 0);
}

void StartControl(u8 type, u8 req, u16 value, u16 index, u16 len) {
    memset(&g_ms.ctrl, 0, sizeof(g_ms.ctrl));
    if (len != 0u) memset(g_ms.buf, 0, len);
    g_ms.ctrl.bmRequestType = type;
    g_ms.ctrl.bRequest = req;
    g_ms.ctrl.wValue = Swap16(value);
    g_ms.ctrl.wIndex = Swap16(index);
    g_ms.ctrl.wLength = Swap16(len);
    g_ms.ctrl.trb.buffer = len != 0u ? g_ms.buf : NULL;
    g_ms.ctrl.trb.length = len;
    g_ms.ctrl.trb.flags = 1;
    g_ms.ctrl.trb.endpoint = g_ms.ep0;
    g_ms.ctrl.trb.savedEndpoint = g_ms.ep0;
    g_ms.ctrl.trb.callback = reinterpret_cast<u32>(OnTransferComplete);
    Arm(kCtrlTimeoutMs);
    Queue(&g_ms.ctrl);
}

void StartBulk(u32 endpoint, u32 len, u32 timeoutMs) {
    memset(&g_ms.bulk, 0, sizeof(g_ms.bulk));
    g_ms.bulk.buffer = g_ms.buf;
    g_ms.bulk.length = len;
    g_ms.bulk.flags = 1;
    g_ms.bulk.endpoint = endpoint;
    g_ms.bulk.savedEndpoint = endpoint;
    g_ms.bulk.callback = reinterpret_cast<u32>(OnTransferComplete);
    Arm(timeoutMs);
    Queue(&g_ms.bulk);
}

void StartClose(u32 endpoint, bool isDefault) {
    memset(&g_ms.close, 0, sizeof(g_ms.close));
    g_ms.close.endpoint = endpoint;
    g_ms.close.savedEndpoint = endpoint;
    g_ms.close.flags = 1;
    g_ms.close.callback = reinterpret_cast<u32>(OnTransferComplete);
    Arm(kCancelGraceMs);
    UsbdDpc_CloseEndpoint(g_ms.device, &g_ms.close, isDefault);
}

bool IsClosing() {
    return g_ms.phase == PH_CLOSE_IN || g_ms.phase == PH_CLOSE_OUT || Rd(g_ms.closeStage) != 0;
}

void* LiveTrb() {
    if (g_ms.phase == PH_SEND_CBW || g_ms.phase == PH_READ_CSW) return &g_ms.bulk;
    return &g_ms.ctrl.trb;
}

// true: nada en vuelo. Al vencer el plazo cancela una vez; si ni asi termina,
// el TRB puede seguir en manos de USBD y no se reutiliza nada (cuarentena).
bool TransferSettled(bool removing) {
    if (Rd(g_ms.pending) == 0) return true;
    const DWORD now = AnyLink_NowMs();
    if (!removing && static_cast<LONG>(now - g_ms.deadlineMs) < 0) return false;
    if (!g_ms.cancelled) {
        g_ms.cancelled = true;
        g_ms.deadlineMs = now + kCancelGraceMs;
        if (!IsClosing()) UsbdDpc_CancelAsync(LiveTrb());
        return false;
    }
    if (static_cast<LONG>(now - g_ms.deadlineMs) >= 0) {
        g_ms.quarantine = true;
        LogError("[WIFI-USB] %04X:%04X: una transferencia no termina; dispositivo en cuarentena hasta reiniciar.",
                 static_cast<unsigned>(g_ms.vid), static_cast<unsigned>(g_ms.pid));
    }
    return false;
}

void Hold(const char* why) {
    g_ms.phase = PH_HOLD;
    LogInfo("[WIFI-USB] %04X:%04X: %s. No se envia nada mas; desenchufalo y vuelve a enchufarlo para otro intento "
            "(maximo %d por arranque).",
            static_cast<unsigned>(g_ms.vid), static_cast<unsigned>(g_ms.pid), why, MSW_MAX_ATTEMPTS);
}

void ApplyStep(u8 result) {
    g_ms.step = Msw_Next(&g_ms.seq, result);
    if (g_ms.step.action == MSW_ACT_SEND) {
        g_ms.phase = PH_SEND_CBW;
        ++g_ms.tag;
        Msw_BuildCbw(g_ms.step.command, g_ms.tag, 0u, g_ms.buf);
        LogInfo("[WIFI-USB] %04X:%04X: envio %u, %s.", static_cast<unsigned>(g_ms.vid),
                static_cast<unsigned>(g_ms.pid), static_cast<unsigned>(g_ms.seq.sent),
                CommandName(g_ms.step.command));
        StartBulk(g_ms.bulkOut, MSW_CBW_BYTES, MSW_CBW_TIMEOUT_MS);
    } else if (g_ms.step.action == MSW_ACT_WAIT) {
        g_ms.phase = PH_WAIT_REENUM;
        g_ms.deadlineMs = AnyLink_NowMs() + g_ms.step.waitMs;
    } else {
        Hold("no ha cambiado de modo");
    }
}

void OnCommandResult(u8 result) {
    g_ms.lastResult = result;
    LogInfo("[WIFI-USB] %04X:%04X: %s -> %s.", static_cast<unsigned>(g_ms.vid),
            static_cast<unsigned>(g_ms.pid), CommandName(g_ms.step.command),
            result == MSW_RES_OK ? "aceptado" :
            result == MSW_RES_FAILED ? "rechazado por el dispositivo" : "sin respuesta valida");
    g_ms.phase = (result == MSW_RES_NO_ANSWER) ? PH_RESET_BOT : PH_NEXT;
    if (g_ms.phase == PH_RESET_BOT) StartControl(0x21u, 0xFFu, 0u, g_ms.ifNum, 0u);
}

bool OpenBulk() {
    long st = UsbdDpc_OpenEndpoint(g_ms.device, kEpTypeBulk, g_ms.eps.inAddr, g_ms.eps.inMaxPkt, 0u,
                                   &g_ms.bulkIn);
    if (!NT_SUCCESS(st)) g_ms.bulkIn = 0u;
    if (g_ms.bulkIn == 0u) return false;
    st = UsbdDpc_OpenEndpoint(g_ms.device, kEpTypeBulk, g_ms.eps.outAddr, g_ms.eps.outMaxPkt, 0u,
                              &g_ms.bulkOut);
    if (!NT_SUCCESS(st)) g_ms.bulkOut = 0u;
    return g_ms.bulkOut != 0u;
}

void ReadProductString(char* out, u32 cap) {
    u32 end = g_ms.ctrl.trb.length;
    if (end > sizeof(g_ms.buf)) end = sizeof(g_ms.buf);
    if (g_ms.buf[0] < end) end = g_ms.buf[0];
    u32 n = 0u;
    if (end >= 4u && g_ms.buf[1] == 0x03u) {
        for (u32 i = 2u; i + 1u < end && n + 1u < cap; i += 2u) {
            const u8 c = g_ms.buf[i];
            out[n++] = (g_ms.buf[i + 1u] == 0u && c >= 0x20u && c < 0x7Fu) ? static_cast<char>(c) : '?';
        }
    }
    out[n] = '\0';
}

// Un paso. true si el siguiente puede ir en la misma vuelta.
bool Advance() {
    const bool ok = (Rd(g_ms.status) == 0) && !g_ms.cancelled;
    switch (g_ms.phase) {
        case PH_OPEN: {
            const long st = UsbdDpc_OpenDefaultEndpoint(g_ms.device, &g_ms.ep0);
            if (!NT_SUCCESS(st) || g_ms.ep0 == 0u) {
                g_ms.ep0 = 0u;
                Hold("no se pudo abrir el dispositivo");
                return false;
            }
            g_ms.phase = PH_GET_CONFIG;
            StartControl(0x80u, 0x06u, 0x0200u, 0u, 255u);
            return true;
        }
        case PH_GET_CONFIG: {
            u32 got = g_ms.ctrl.trb.length;
            if (got > 255u) got = 255u;
            if (!ok || !Msw_FindBulkEndpoints(g_ms.buf, got, g_ms.ifNum, &g_ms.eps)) {
                Hold("configuracion USB ilegible");
                return false;
            }
            g_ms.phase = PH_GET_CURRENT;
            StartControl(0x80u, 0x08u, 0u, 0u, 1u);
            return true;
        }
        case PH_GET_CURRENT:
            if (!ok || g_ms.buf[0] != g_ms.eps.configValue) {
                g_ms.phase = PH_SET_CONFIG;
                StartControl(0x00u, 0x09u, g_ms.eps.configValue, 0u, 0u);
                return true;
            }
            // sigue: ya configurado
        case PH_SET_CONFIG:
            if (g_ms.phase == PH_SET_CONFIG && !ok) {
                Hold("SET_CONFIGURATION fallo");
                return false;
            }
            if (g_ms.checkProduct) {
                if (g_ms.iProduct == 0u) {
                    memset(g_ms.buf, 0, sizeof(g_ms.buf));
                    g_ms.ctrl.trb.length = 0u;
                    InterlockedExchange(&g_ms.status, 0);
                    g_ms.phase = PH_GET_PRODUCT;
                    return true;
                }
                g_ms.phase = PH_GET_PRODUCT;
                StartControl(0x80u, 0x06u, static_cast<u16>(0x0300u | g_ms.iProduct), 0x0409u, 254u);
                return true;
            }
            g_ms.phase = PH_OPEN_BULK;
            return true;
        case PH_GET_PRODUCT: {
            char product[48];
            if (!ok) g_ms.ctrl.trb.length = 0u;
            ReadProductString(product, sizeof(product));
            if (!Msw_IsKnown88M80(product)) {
                // No es el clon conocido: puede ser cualquier memoria. Ni un
                // comando; se devuelve al driver de la consola.
                LogInfo("[WIFI-USB] %04X:%04X: producto \"%s\", no es un 88M80. No se le envia nada y se devuelve a la consola.",
                        static_cast<unsigned>(g_ms.vid), static_cast<unsigned>(g_ms.pid), product);
                Msw_BlockForBoot(&g_attempts, g_ms.vid, g_ms.pid);
                g_ms.phase = PH_HOLD;
                InterlockedExchange(&g_giveBack, reinterpret_cast<LONG>(g_ms.device));
                return false;
            }
            LogInfo("[WIFI-USB] %04X:%04X: producto \"%s\", clon AIC8800 confirmado.",
                    static_cast<unsigned>(g_ms.vid), static_cast<unsigned>(g_ms.pid), product);
            g_ms.phase = PH_OPEN_BULK;
            return true;
        }
        case PH_OPEN_BULK:
            if (!OpenBulk()) {
                Hold("no se pudieron abrir los endpoints bulk");
                return false;
            }
            ApplyStep(g_ms.lastResult);
            return true;
        case PH_SEND_CBW:
            if (!ok) {
                OnCommandResult(MSW_RES_NO_ANSWER);
                return true;
            }
            g_ms.phase = PH_READ_CSW;
            memset(g_ms.buf, 0, MSW_CSW_BYTES);
            StartBulk(g_ms.bulkIn, MSW_CSW_BYTES, MSW_CSW_TIMEOUT_MS);
            return true;
        case PH_READ_CSW:
            OnCommandResult(ok ? Msw_CheckCsw(g_ms.buf, g_ms.bulk.length, g_ms.tag)
                               : static_cast<u8>(MSW_RES_NO_ANSWER));
            return true;
        // Tras un fallo de transporte se siguen todos los pasos aunque alguno
        // falle: el dispositivo puede estar ya marchandose.
        case PH_RESET_BOT:
            g_ms.phase = PH_CLEAR_IN;
            StartControl(0x02u, 0x01u, 0u, g_ms.eps.inAddr, 0u);
            return true;
        case PH_CLEAR_IN:
            g_ms.phase = PH_CLEAR_OUT;
            StartControl(0x02u, 0x01u, 0u, g_ms.eps.outAddr, 0u);
            return true;
        case PH_CLEAR_OUT:
            // Cerrar y reabrir los pipes reinicia tambien el toggle de la consola.
            g_ms.phase = PH_CLOSE_IN;
            StartClose(g_ms.bulkIn, false);
            return true;
        case PH_CLOSE_IN:
            g_ms.bulkIn = 0u;
            g_ms.phase = PH_CLOSE_OUT;
            StartClose(g_ms.bulkOut, false);
            return true;
        case PH_CLOSE_OUT:
            g_ms.bulkOut = 0u;
            g_ms.phase = PH_OPEN_BULK;
            return true;
        case PH_NEXT:
            ApplyStep(g_ms.lastResult);
            return true;
        case PH_WAIT_REENUM:
            if (static_cast<LONG>(AnyLink_NowMs() - g_ms.deadlineMs) < 0) return false;
            ApplyStep(MSW_RES_WAIT_OVER);
            return true;
        default:
            return false;
    }
}

// Cierre ordenado: bulk IN, bulk OUT, EP0 y, si USBD ya aviso de la retirada,
// RemoveDeviceComplete. Con algo en vuelo no se completa nada.
void AdvanceClose(bool usbdRemoved) {
    if (!TransferSettled(true)) return;
    const LONG stage = Rd(g_ms.closeStage);
    if (stage == 0) {
        InterlockedExchange(&g_ms.closeStage, 1);
        if (g_ms.phase == PH_CLOSE_IN) g_ms.bulkIn = 0u;
        if (g_ms.phase == PH_CLOSE_OUT) g_ms.bulkOut = 0u;
        if (g_ms.bulkIn != 0u) StartClose(g_ms.bulkIn, false);
    } else if (stage == 1) {
        g_ms.bulkIn = 0u;
        InterlockedExchange(&g_ms.closeStage, 2);
        if (g_ms.bulkOut != 0u) StartClose(g_ms.bulkOut, false);
    } else if (stage == 2) {
        g_ms.bulkOut = 0u;
        InterlockedExchange(&g_ms.closeStage, 3);
        if (g_ms.ep0 != 0u) StartClose(g_ms.ep0, true);
    } else if (stage == 3) {
        g_ms.ep0 = 0u;
        InterlockedExchange(&g_ms.closeStage, 4);
    }
    if (Rd(g_ms.closeStage) == 4 && usbdRemoved) {
        void* dev = g_ms.device;
        const bool wasSwitching = (g_ms.seq.sent != 0u);
        InterlockedCompareExchange(&g_giveBack, 0, reinterpret_cast<LONG>(dev));
        g_ms.phase = PH_IDLE;
        if (wasSwitching) {
            LogInfo("[WIFI-USB] %04X:%04X se ha ido del bus %u ms despues de conectarse; si cambio de modo, "
                    "debe aparecer con otro VID:PID.",
                    static_cast<unsigned>(g_ms.vid), static_cast<unsigned>(g_ms.pid),
                    static_cast<unsigned>(AnyLink_NowMs() - g_ms.attachMs));
        }
        __lwsync();
        g_ms.device = NULL;
        if (dev) UsbdDpc_RemoveComplete(dev);
    }
}

bool TakeTick() { return InterlockedCompareExchange(&g_tickBusy, 1, 0) == 0; }
void ReleaseTick() { InterlockedExchange(&g_tickBusy, 0); }

} // namespace

void UsbModeSwitch_SetMode(int setting) {
    if (setting < USB_MSW_UNSET || setting > USB_MSW_AMBIGUOUS) setting = USB_MSW_OFF;
    InterlockedExchange(&g_mode, setting);
}

int UsbModeSwitch_GetMode() {
    return static_cast<int>(Rd(g_mode));
}

bool UsbModeSwitch_Initialize() {
    if (Rd(g_ready) != 0) return true;
    memset(&g_ms, 0, sizeof(g_ms));
    Msw_AttemptsInit(&g_attempts);
    InterlockedExchange(&g_matchKey, 0);
    InterlockedExchange(&g_giveBack, 0);
    InterlockedExchange(&g_shutdown, 0);
    g_pAddComplete = reinterpret_cast<FnAddComplete>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_ADD_DEVICE_COMPLETE));
    g_pRemoveComplete = reinterpret_cast<FnRemoveComplete>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REMOVE_DEVICE_COMPLETE));
    g_pCancelAsync = reinterpret_cast<FnCancelAsync>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_CANCEL_ASYNC_TRANSFER));
    g_pGetDevDesc = reinterpret_cast<FnGetDeviceDescriptor>(
        ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_DEVICE_DESCRIPTOR));
    if (!g_pAddComplete || !g_pRemoveComplete || !g_pCancelAsync) {
        LogError("[WIFI-USB] Faltan exports USBD; cambio de modo desactivado.");
        return false;
    }
    InterlockedExchange(&g_ready, 1);
    return true;
}

bool UsbModeSwitch_MatchInterface(const u8* ifDesc, u16 vid, u16 pid) {
    if (Rd(g_ready) == 0 || Rd(g_shutdown) != 0 || !UsbdDpc_IsSerialized()) return false;
    if (g_ms.device != NULL) return false;
    if (Msw_NeedsWifi(vid, pid) && !WifiThread_WantsDriver()) return false;
    const MswVerdict v = Msw_Decide(static_cast<int>(Rd(g_mode)), vid, pid, ifDesc[5], ifDesc[6],
                                    ifDesc[7], ifDesc[3], ifDesc[4]);
    if (v == MSW_IGNORE || !Msw_AttemptsLeft(&g_attempts, vid, pid)) return false;
    InterlockedExchange(&g_matchIf, ifDesc[2]);
    InterlockedExchange(&g_matchCheck, v == MSW_CLAIM_CHECK_PRODUCT ? 1 : 0);
    InterlockedExchange(&g_matchKey, static_cast<LONG>(MswKey(vid, pid)));
    return true;
}

bool UsbModeSwitch_TryAddDevice(void* device, u16 vid, u16 pid) {
    if (!device || Rd(g_ready) == 0) return false;
    const LONG key = static_cast<LONG>(MswKey(vid, pid));
    if (key == 0 || InterlockedCompareExchange(&g_matchKey, 0, key) != key) return false;
    if (g_ms.device != NULL || Rd(g_shutdown) != 0 || !Msw_TakeAttempt(&g_attempts, vid, pid)) {
        g_pAddComplete(device, static_cast<NTSTATUS>(0xC0000001L));
        return true;
    }
    InterlockedExchange(&g_ms.removing, 0);
    InterlockedExchange(&g_ms.pending, 0);
    InterlockedExchange(&g_ms.status, 0);
    InterlockedExchange(&g_ms.closeStage, 0);
    g_ms.cancelled = false;
    g_ms.quarantine = false;
    g_ms.checkProduct = (Rd(g_matchCheck) != 0);
    g_ms.vid = vid;
    g_ms.pid = pid;
    g_ms.ifNum = static_cast<u8>(Rd(g_matchIf));
    g_ms.iProduct = 0u;
    if (g_pGetDevDesc) {
        const u8* dd = g_pGetDevDesc(device);
        if (dd && IsMemoryAddressValid(dd) && dd[0] >= 18u && dd[1] == 1u) g_ms.iProduct = dd[15];
    }
    g_ms.lastResult = MSW_RES_START;
    g_ms.attachMs = AnyLink_NowMs();
    g_ms.ep0 = 0u;
    g_ms.bulkIn = 0u;
    g_ms.bulkOut = 0u;
    Msw_SequenceInit(&g_ms.seq, g_ms.checkProduct);
    g_ms.phase = PH_OPEN;
    InterlockedExchange(&g_ms.addLog, 1);
    __lwsync();
    g_ms.device = device;
    g_pAddComplete(device, 0);
    return true;
}

bool UsbModeSwitch_IsDevice(void* device) {
    return device != NULL && device == g_ms.device;
}

void UsbModeSwitch_RemoveDevice(void* device) {
    if (!device || device != g_ms.device) return;
    if (InterlockedExchange(&g_ms.removing, 1) != 0) return;
    if (Rd(g_shutdown) != 0) {
        // Ya no hay bucle que cierre nada: completar solo si quedo todo cerrado.
        if (Rd(g_ms.closeStage) == 4) {
            g_ms.device = NULL;
            g_pRemoveComplete(device);
        }
        return;
    }
    if (Rd(g_ms.pending) != 0 && !IsClosing()) g_pCancelAsync(LiveTrb());
}

void UsbModeSwitch_TickPassive() {
    if (Rd(g_ready) == 0 || Rd(g_shutdown) != 0 || g_ms.device == NULL || g_ms.quarantine) return;
    if (!TakeTick()) return;
    __try {
        if (InterlockedExchange(&g_ms.addLog, 0) != 0) {
            LogInfo("[WIFI-USB] %04X:%04X en modo almacenamiento: reclamado para el cambio de modo (usb_modeswitch=%d).",
                    static_cast<unsigned>(g_ms.vid), static_cast<unsigned>(g_ms.pid),
                    static_cast<int>(Rd(g_mode)));
        }
        if (Rd(g_ms.removing) != 0) {
            for (int i = 0; i < 6 && g_ms.device != NULL && !g_ms.quarantine; ++i) AdvanceClose(true);
        } else if (UsbBt_BootGuardReadyForEnet()) { // nada de trafico USB antes de superar el logo
            if (g_ms.phase == PH_OPEN) g_ms.attachMs = AnyLink_NowMs();
            if (g_ms.phase != PH_HOLD && g_ms.phase != PH_IDLE &&
                AnyLink_NowMs() - g_ms.attachMs > MSW_TOTAL_LIMIT_MS && Rd(g_ms.pending) == 0) {
                Hold("agotado el tiempo del cambio de modo");
            }
            for (int i = 0; i < 6 && Rd(g_ms.removing) == 0 && TransferSettled(false); ++i) {
                if (!Advance()) break;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_ms.quarantine = true;
        LogError("[WIFI-USB] Excepcion en el cambio de modo: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
    ReleaseTick();
}

void* UsbModeSwitch_TakeGiveBack() {
    return reinterpret_cast<void*>(InterlockedExchange(&g_giveBack, 0));
}

void UsbModeSwitch_Shutdown() {
    if (Rd(g_ready) == 0) return;
    // Primero se quita el turno al bucle; mientras, los callbacks siguen vivos.
    bool mine = false;
    for (int i = 0; i < 200 && !(mine = TakeTick()); ++i) Sleep(5);
    __try {
        if (mine && g_ms.device != NULL && !g_ms.quarantine) {
            for (int i = 0; i < 150 && g_ms.device != NULL && Rd(g_ms.closeStage) != 4 && !g_ms.quarantine; ++i) {
                AdvanceClose(Rd(g_ms.removing) != 0);
                Sleep(10);
            }
        }
        InterlockedExchange(&g_shutdown, 1);
        if (mine && g_ms.device != NULL && Rd(g_ms.closeStage) == 4 && Rd(g_ms.removing) != 0) {
            void* dev = g_ms.device;
            g_ms.device = NULL;
            UsbdDpc_RemoveComplete(dev);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_shutdown, 1);
    }
    // El turno no se devuelve: el bucle no debe volver a entrar.
}

#endif // _XBOX
