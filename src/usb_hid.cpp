// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_hid.h"
#include "pad_snapshot.h"
#include "device_report.h"
#include "anylink_time.h"
#include "config_store.h"
#include "usb_filter.h"
#include "remap.h"
#include "periph.h"
#include "pad_map.h"
#include "title_profile.h"
#include "pad_modes.h"
#include "gc_ports.h"
#include "xinput_virtual.h"
#include "compat.h"
#include "logger.h"
#include "lang.h"
#include "utf8_wide.h"
#include "xbox_hooks.h"
#include "kbm_map.h"
#include "audio_capture.h"
#include "usb_bt_driver.h"
#include "hid_stability_policy.h"
#include "health.h"
#include "rumble_proto.h"
#include "flydigi_proto.h"
#include "usb_cfg_walk.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>

typedef LONG NTSTATUS;
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif
#ifndef STATUS_UNSUCCESSFUL
#define STATUS_UNSUCCESSFUL ((NTSTATUS)0xC0000001L)
#endif
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

extern "C" {
    VOID __cdecl XapiThreadStartup(VOID (__cdecl *StartRoutine)(VOID*), VOID* StartContext);
    DWORD __stdcall ExCreateThread(
        PHANDLE pHandle,
        DWORD dwStackSize,
        LPDWORD lpThreadId,
        PVOID apiThreadStartup,
        LPTHREAD_START_ROUTINE lpStartAddress,
        LPVOID lpParameter,
        DWORD dwCreationFlagsMod
    );
    VOID __stdcall KeInitializeEvent(PVOID Event, ULONG Type, BOOLEAN State);
    LONG __stdcall KeSetEvent(PVOID Event, LONG Increment, BOOLEAN Wait);
    LONG __stdcall KeWaitForSingleObject(PVOID Object, ULONG WaitReason, ULONG WaitMode,
                                         BOOLEAN Alertable, LONGLONG* Timeout);
}

namespace {

// Forward: callback de la interrupcion (contexto DPC).
LONG Hid_OnInterruptComplete(void* trb, LONG status);

// ---------------------------------------------------------------------------
// ABI minima de USBD (misma que usb_audio.cpp / usb_bt_driver.cpp).
// ---------------------------------------------------------------------------
static const u32 ORD_USBD_ADD_DEVICE_COMPLETE     = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER   = 741u;
static const u32 ORD_USBD_OPEN_DEFAULT_ENDPOINT   = 746u;
static const u32 ORD_USBD_OPEN_ENDPOINT           = 747u;
static const u32 ORD_USBD_QUEUE_ASYNC_TRANSFER    = 748u;
static const u32 ORD_USBD_QUEUE_CLOSE_DEFAULT_EP  = 749u;
static const u32 ORD_USBD_QUEUE_CLOSE_ENDPOINT    = 750u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE  = 751u;

static const int kEpTypeInterrupt = 3;
static const int kMaxPkt = 64;
static const int kRingReports = 8;
static const int kMatchSlots = 8;

#pragma pack(push, 1)
struct UsbDeviceDescriptor {
    u8  bLength;
    u8  bDescriptorType;
    u16 bcdUSB;
    u8  bDeviceClass;
    u8  bDeviceSubClass;
    u8  bDeviceProtocol;
    u8  bMaxPacketSize0;
    u16 idVendor;
    u16 idProduct;
    u16 bcdDevice;
    u8  iManufacturer;
    u8  iProduct;
    u8  iSerialNumber;
    u8  bNumConfigurations;
};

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

struct UsbSetupPacket {
    u8  bmRequestType;
    u8  bRequest;
    u16 wValue;
    u16 wIndex;
    u16 wLength;
};

struct UsbControlTrb {
    UsbTrb         trb;
    u8             pad[4];
    UsbSetupPacket packet;
};
#pragma pack(pop)

typedef const UsbDeviceDescriptor* (*FnGetDeviceDescriptor)(void* dev);
typedef NTSTATUS (*FnAddComplete)(void* dev, NTSTATUS status);
typedef NTSTATUS (*FnOpenDefaultEndpoint)(void* dev, u32* outEp);
typedef NTSTATUS (*FnOpenEndpoint)(void* dev, int xferType, int epAddr, int maxPkt, int interval, u32* outEp);
typedef void     (*FnQueueAsync)(void* dev, void* trb);
typedef void     (*FnCloseDefault)(void* dev, void* trb);
typedef void     (*FnCloseEndpoint)(void* dev, void* trb);
typedef NTSTATUS (*FnRemoveComplete)(void* dev);
typedef void     (*FnCancelAsync)(void* trb);

static inline u16 Le16(u16 v) { return static_cast<u16>((v >> 8) | (v << 8)); }
static inline u16 ReadLe16(const u8* p) { return static_cast<u16>(p[0] | (p[1] << 8)); }

struct HidReport {
    u16 len;
    u8  data[kMaxPkt];
};

// ---------------------------------------------------------------------------
// Un slot independiente: su propio EP0/EP IN, ring DPC->hilo, TRBs y estado.
// Varios slots permiten dongle + mando con cable (PS3/PS4/Switch) a la vez.
// ---------------------------------------------------------------------------
struct HidUsbSlot {
    volatile LONG attached;
    volatile LONG ready;
    volatile LONG needInit;
    volatile LONG removing;
    volatile LONG removeRequestedByUsbd;
    volatile LONG removeCompleted;
    volatile LONG armed;
    volatile LONG inFlight;
    // Numero de callbacks de la transferencia de interrupcion en ejecucion.
    // Evita rearmar/cerrar el mismo TRB mientras su callback aun lo usa.
    volatile LONG cbDepth;
    volatile LONG cancelSent;
    volatile LONG outCancelSent;
    volatile LONG ctrlCancelSent;
    volatile LONG closeStage;
    volatile LONG closeDone;
    volatile LONG closeBusy;
    volatile LONG closeQuarantined;
    volatile LONG ctrlPending;
    volatile LONG ctrlStatus;
    volatile LONG outPending;
    volatile LONG outStatus;
    volatile LONG reports;
    volatile LONG dropped;
    volatile LONG errors;
    volatile LONG lastReportMs;
    volatile LONG lastSubmitMs;
    volatile LONG battery;
    volatile LONG padSeq;
    volatile LONG notifyConnected;
    volatile LONG notifyFailed;
    DWORD failMs;           // cuando fallo; 0 = aviso ya dado
    volatile LONG notifyDetached;
    volatile LONG pendingErrorLog;
    volatile LONG lastErrorStatus;
    volatile LONG used;          // slot reservado por AddDevice

    void* device;
    u32   ep0;
    u32   epIn;
    u32   epOut;
    DWORD closeStartMs;
    DWORD closeStepStartMs;
    u8    ifNum;
    u8    subClass;
    u8    protocol;
    u8    epAddr;
    u8    interval;
    u8    epOutAddr;
    u8    epOutInterval;
    u16   maxPkt;
    u16   epOutMaxPkt;
    u16   reportDescLen;
    u16   vid;
    u16   pid;
    u8    isXinput;
    u8    isGip;
    u8    isXid;
    u8    gipSeq;
    u8    prevGuide;
    u8    rumblePkt;
    u8    rumbleProto;     // RumbleProto, elegido al iniciar
    u8    rumbleLicensed;  // licenciado de PS4/PS5: solo vibra si dijo que sabe
    u8    ps5UseVibV2;
    u8    rumbleLogged;
    u8    kbmLogged;
    u8    switchFull;      // Switch Pro: ya llegaron reportes 0x30 (modo completo)
    u8    switchCounter;   // contador del output report 0x01
    u8    switchHsState;   // SwitchProHsState (maquina no bloqueante #55)
    u8    switchFullRetries;
    DWORD switchRetryMs;   // ultimo reintento de 03 30 por USB
    DWORD switchHsMs;      // marca temporal del paso actual de handshake
    u8    steamSeenState;  // Steam Controller: llego al menos un Update 0x01/0x01
    u8    steamLizardDone; // feature report 0x81+0x87 aceptado por el mando
    u8    flydigiV2;       // 1 = 00 14, 2 = 5A A5 EF (SDL3 V2), 0 = V1 (04 FE)
    u8    flydigiDiagLines; // tope 10 lineas [FLYDIGI-DIAG] por dispositivo
    u8    flydigiBattery;  // 0xFF: aun sin respuesta
    DWORD flydigiAskMs;    // ultima vez que se pidio
    u8    flydigiUndecodedLogged; // 1 = primer paquete no decodificado ya registrado
    DWORD addMs;           // AddDevice (para la init minima #55)
    DWORD steamCfgMs;      // ultimo intento de desactivar Lizard Mode
    u16   ps5FwVersion;
    UsbRumble rumble;
    volatile LONG guideLatched;
    volatile LONG targetLeftMotor;
    volatile LONG targetRightMotor;
    volatile LONG targetPlayer;
    volatile LONG rumbleDirty;

    GcPorts       gc;      // hilo HID
    volatile LONG gcReady; // GcPorts_Ready, para los demas hilos

    HidDeviceInfo info;
    HidPadState      pad;
    HidKeyboardState keyboard;
    HidMouseState    mouse;

    char name[48];
    char lastError[96];

    __declspec(align(128)) UsbControlTrb ctrlTrb;
    __declspec(align(128)) UsbTrb        intTrb;
    __declspec(align(128)) UsbTrb        outTrb;
    __declspec(align(128)) UsbTrb        closeTrb;
    // Buffers DMA: alineados a linea de cache L2 PowerPC (128 bytes) para
    // evitar sharing entre estructuras adyacentes durante DMA USB.
    __declspec(align(128)) u8 rx[kMaxPkt];
    __declspec(align(128)) u8 ctrlData[128];
    __declspec(align(128)) u8 outBuf[128];
    __declspec(align(128)) u8 cfgBuf[512];
    __declspec(align(128)) u8 repDesc[512];

    HidReport ring[kRingReports];
    volatile LONG ringHead;
    volatile LONG ringTail;
};

// Tabla de matches pendientes (MatchDevice corre en DPC; AddDevice consume).
enum HidMatchState {
    HID_MATCH_FREE = 0,
    HID_MATCH_WRITING = 1,
    HID_MATCH_READY = 2,
    HID_MATCH_TAKEN = 3
};

struct HidMatchEntry {
    volatile LONG state;
    u32 seq;
    u32 ms;
    u16 vid;
    u16 pid;
    u8  ifNum;
    u8  sub;
    u8  proto;
    u8  devClass;
    u8  isXinput;
    u8  isGip;
    u8  isXid;
};

static HidUsbSlot g_slots[HID_USB_MAX_SLOTS];

// Puertos de GameCube que no son el principal del slot. Solo los del primer adaptador:
// la 360 tiene cuatro jugadores.
struct GcExtraPad {
    volatile LONG padSeq;
    volatile LONG guideLatched;
    volatile LONG leftMotor;
    volatile LONG rightMotor;
    HidPadState pad;
    u8 prevGuide;
};
static GcExtraPad g_gcExtra[GC_PORTS];
static volatile LONG g_gcOwner = 0;     // slot + 1

static HidUsbSlot* GcExtraSlot(u32 index) {
    if (index < static_cast<u32>(HID_USB_MAX_SLOTS) || index >= static_cast<u32>(HID_USB_SOURCES)) return NULL;
    const LONG owner = InterlockedCompareExchange(&g_gcOwner, 0, 0);
    if (owner < 1 || owner > HID_USB_MAX_SLOTS) return NULL;
    HidUsbSlot& s = g_slots[owner - 1];
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return NULL;
    const LONG bit = 1 << (4 + (index - HID_USB_MAX_SLOTS));
    return (InterlockedCompareExchange(&s.gcReady, 0, 0) & bit) ? &s : NULL;
}

// Freno de bucle (#55): tabla usada desde los callbacks de USBD.
static HidReconnectLoopPolicy::Table g_loopTable;
static volatile LONG g_loopLogPending = 0;
static volatile LONG g_loopLogVidPid = 0;
static volatile LONG g_loopLogIf = 0;

// Contadores de diagnostico por slot; sobreviven a la desconexion.
static volatile LONG g_diagAttaches[HID_USB_MAX_SLOTS];
static volatile LONG g_diagSnapFails[HID_USB_MAX_SLOTS];
static volatile LONG g_reportSlot = 0; // slot + 1 pendiente de leer descriptores
static HidMatchEntry g_matches[kMatchSlots];

// Dispositivos cuya init fallo o cuya interfaz vendor fue ignorada: sus
// endpoints estan cerrados y esperan a que USBD llame a RemoveDevice sin
// enviar UsbdRemoveDeviceComplete antes de tiempo (evita double-complete).
static const int kMaxParkedDevices = 16;
static volatile LONG g_parkedDevices[kMaxParkedDevices];
// VID:PID e interfaz del aparcado, para contarlo en el freno de bucle.
struct HidParkedInfo {
    u32 vidPid;
    u8  ifNum;
};
static HidParkedInfo g_parkedInfo[kMaxParkedDevices];

static bool ParkDevice(void* dev, u16 vid, u16 pid, u8 ifNum) {
    if (!dev) return false;
    const LONG key = reinterpret_cast<LONG>(dev);
    for (int i = 0; i < kMaxParkedDevices; ++i) {
        if (InterlockedCompareExchange(&g_parkedDevices[i], 0, 0) == key) {
            return true;
        }
    }
    for (int i = 0; i < kMaxParkedDevices; ++i) {
        if (InterlockedCompareExchange(&g_parkedDevices[i], key, 0) == 0) {
            g_parkedInfo[i].vidPid = (static_cast<u32>(vid) << 16) | pid;
            g_parkedInfo[i].ifNum = ifNum;
            return true;
        }
    }
    return false;
}

static bool HasParkedDevice(void* dev) {
    if (!dev) return false;
    const LONG key = reinterpret_cast<LONG>(dev);
    for (int i = 0; i < kMaxParkedDevices; ++i) {
        if (InterlockedCompareExchange(&g_parkedDevices[i], 0, 0) == key) {
            return true;
        }
    }
    return false;
}

static bool TakeParkedDevice(void* dev, HidParkedInfo* outInfo = NULL) {
    if (!dev) return false;
    const LONG key = reinterpret_cast<LONG>(dev);
    for (int i = 0; i < kMaxParkedDevices; ++i) {
        if (InterlockedCompareExchange(&g_parkedDevices[i], 0, key) == key) {
            if (outInfo) *outInfo = g_parkedInfo[i];
            return true;
        }
    }
    return false;
}

// Registro DPC-safe de VID/PID con interfaz de Audio USB (0x01) para no
// reclamar botones de volumen/mute de cascos o DACs USB compuestos.
struct HidAudioNote {
    u16 vid;
    u16 pid;
};
static const int kAudioNoteSlots = 8;
static HidAudioNote g_audioNotes[kAudioNoteSlots];
static volatile LONG g_audioNoteIdx = 0;

static bool IsDualShockAudioAllowed(u16 vid, u16 pid) {
    return (vid == 0x054Cu &&
            (pid == 0x05C4u || pid == 0x05C5u || pid == 0x09CCu || pid == 0x0BA0u ||
             pid == 0x0CE6u || pid == 0x0DF2u));
}

static bool IsNotedAudioDevice(u16 vid, u16 pid) {
    if (vid == 0 || IsDualShockAudioAllowed(vid, pid)) return false;
    for (int i = 0; i < kAudioNoteSlots; ++i) {
        if (g_audioNotes[i].vid == vid && g_audioNotes[i].pid == pid) {
            return true;
        }
    }
    return false;
}

// Deseos de configuracion (sobreviven al memset de Initialize). Por defecto
// la captura HID esta APAGADA: es opt-in para no tocar teclado/raton/dongles.
static volatile LONG g_wantEnabled = 0;
static volatile LONG g_wantGeneric = 0;
static volatile LONG g_wantKbm = 0;

static volatile LONG g_initialized = 0;
static volatile LONG g_enabled = 0;
static volatile LONG g_genericMode = 0;
static volatile LONG g_keyboardMouse = 0;
static volatile LONG g_preserveNativeMouse = 0;
static volatile LONG g_ds4AudioEnabled = 0; // experimental: audio jack DS4/DualSense por USB
static u32 g_ds4TonePhase = 0;              // fase del tono de prueba (solo hilo trabajador)
static AudioCapture* g_audioCapture = NULL; // PCM real de la consola (48 kHz stereo)
static volatile LONG g_workerRunning = 0;
static volatile LONG g_shuttingDown = 0;
static volatile LONG g_generation = 0;
static volatile LONG g_slotLimitPending = 0;
static volatile LONG g_flydigi2412Seen = 0;
static volatile LONG g_flydigi2412LastDetachMs = 0;
static volatile LONG g_flydigi2412LastReports = 0;
static volatile LONG g_flydigi2412TransitionSeen = 0;
static volatile LONG g_guideLatched = 0;
static volatile LONG g_matchSeq = 0;
static HANDLE g_workerThread = NULL;

// KEVENT real del kernel (16 bytes; el del SDK es opaco y mas pequeno).
struct HidKevent {
    u8            type;
    u8            absolute;
    u8            size;
    u8            inserted;
    volatile LONG signalState;
    void*         waitFlink;
    void*         waitBlink;
};
typedef char assert_hid_kevent[(sizeof(HidKevent) == 16u) ? 1 : -1];

// Despierta al worker en AddDevice/RemoveDevice/handshake Switch Pro y completa
// transferencias CTRL/OUT con stepMs=0 sin Sleep (~15 ms en Xbox 360).
static __declspec(align(16)) HidKevent g_hidWakeEvent;
static __declspec(align(16)) HidKevent g_hidCtrlEvent;
static __declspec(align(16)) HidKevent g_hidOutEvent;
static volatile LONG g_hidWakeReady = 0; // 0=sin init, 1=iniciando, 2=listo
static volatile LONG g_hidCtrlWait = 0;
static volatile LONG g_hidOutWait = 0;

// Diagnostico diferido (nunca se escribe en el log desde DPC).
static volatile LONG g_matchLogPending = 0;
static volatile LONG g_lastMatchVid = 0;
static volatile LONG g_lastMatchPid = 0;
static volatile LONG g_lastMatchIf = 0;
static volatile LONG g_addFailPending = 0;
static volatile LONG g_addFailReason = 0;
static volatile LONG g_addFailVid = 0;
static volatile LONG g_addFailPid = 0;

// API USBD resuelta una sola vez (compartida por todos los slots).
struct UsbdApi {
    FnGetDeviceDescriptor pGetDevDesc;
    FnAddComplete         pAddComplete;
    FnOpenDefaultEndpoint pOpenDefault;
    FnOpenEndpoint        pOpenEndpoint;
    FnQueueAsync          pQueueAsync;
    FnCloseDefault        pCloseDefault;
    FnCloseEndpoint       pCloseEndpoint;
    FnRemoveComplete      pRemoveComplete;
    FnCancelAsync         pCancelAsync;
};
static UsbdApi g_api;

static bool IsKnownGamepadVid(u16 vid) {
    return UsbFilter_IsKnownGamepadVid(vid);
}

static int SlotIndex(const HidUsbSlot* s) {
    return static_cast<int>(s - &g_slots[0]);
}

static HidUsbSlot* SlotFromTrb(void* trb) {
    const u32 p = reinterpret_cast<u32>(trb);
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        if (p == reinterpret_cast<u32>(&g_slots[i].intTrb) ||
            p == reinterpret_cast<u32>(&g_slots[i].outTrb) ||
            p == reinterpret_cast<u32>(&g_slots[i].ctrlTrb.trb) ||
            p == reinterpret_cast<u32>(&g_slots[i].closeTrb)) {
            return &g_slots[i];
        }
    }
    return NULL;
}

// lastError es el texto tecnico del log (siempre en espanol). El aviso en
// pantalla dice que paso en el idioma elegido, sin mezclar los dos.
static const wchar_t* HidErrorText(const char* err) {
    if (strstr(err, "sin endpoint") != NULL) return LT(LT_HID_ERR_NO_INPUT);
    if (strstr(err, "config") != NULL || strstr(err, "descriptor") != NULL ||
        strstr(err, "wTotalLength") != NULL) {
        return LT(LT_HID_ERR_DESC);
    }
    return LT(LT_HID_ERR_USB);
}

static void SetError(HidUsbSlot& s, const char* msg) {
    _snprintf(s.lastError, sizeof(s.lastError) - 1, "%s", msg);
    s.lastError[sizeof(s.lastError) - 1] = '\0';
    InterlockedExchange(&s.notifyFailed, 1);
}

static LONG OnHidCtrlComplete(void* trb, LONG status) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) {
        UsbdDpc_DrainFromDpc();
        return 0;
    }
    InterlockedExchange(&s->ctrlStatus, status);
    InterlockedExchange(&s->ctrlPending, 0);
    if (InterlockedCompareExchange(&g_hidCtrlWait, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
        KeSetEvent(&g_hidCtrlEvent, 0, FALSE);
    }
    UsbdDpc_DrainFromDpc();
    return 0;
}

static LONG OnHidOutComplete(void* trb, LONG status) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) {
        UsbdDpc_DrainFromDpc();
        return 0;
    }
    InterlockedExchange(&s->outStatus, status);
    InterlockedExchange(&s->outPending, 0);
    if (InterlockedCompareExchange(&g_hidOutWait, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
        KeSetEvent(&g_hidOutEvent, 0, FALSE);
    }
    UsbdDpc_DrainFromDpc();
    return 0;
}

static LONG OnHidCloseComplete(void* trb, LONG /*status*/) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) {
        UsbdDpc_DrainFromDpc();
        return 0;
    }
    InterlockedExchange(&s->closeDone, 1);
    if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
        KeSetEvent(&g_hidWakeEvent, 0, FALSE);
    }
    UsbdDpc_DrainFromDpc();
    return 0;
}

// Encola en EP0 sin esperar. Con ctrlPending a cero y dmaBuf del slot.
static bool QueueControl(HidUsbSlot& s, u8 bmReq, u8 req, u16 wValue, u16 wIndex,
                         u16 wLen, void* dmaBuf) {
    memset(&s.ctrlTrb, 0, sizeof(s.ctrlTrb));
    s.ctrlTrb.packet.bmRequestType = bmReq;
    s.ctrlTrb.packet.bRequest      = req;
    s.ctrlTrb.packet.wValue        = Le16(wValue);
    s.ctrlTrb.packet.wIndex        = Le16(wIndex);
    s.ctrlTrb.packet.wLength       = Le16(wLen);
    s.ctrlTrb.trb.buffer        = dmaBuf;
    s.ctrlTrb.trb.length        = wLen;
    s.ctrlTrb.trb.flags         = 1;
    s.ctrlTrb.trb.endpoint      = s.ep0;
    s.ctrlTrb.trb.savedEndpoint = s.ep0;
    s.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnHidCtrlComplete);

    InterlockedExchange(&s.ctrlStatus, 0);
    InterlockedExchange(&s.ctrlPending, 1);
    if (!UsbdDpc_QueueAsync(s.device, &s.ctrlTrb)) {
        InterlockedExchange(&s.ctrlPending, 0);
        return false;
    }
    return true;
}

// Encola en el endpoint interrupt OUT sin esperar. Con outPending a cero.
static bool QueueInterruptOut(HidUsbSlot& s, const u8* payload, u16 len) {
    memcpy(s.outBuf, payload, len);
    memset(&s.outTrb, 0, sizeof(s.outTrb));
    s.outTrb.endpoint      = s.epOut;
    s.outTrb.savedEndpoint = s.epOut;
    s.outTrb.buffer        = s.outBuf;
    s.outTrb.length        = len;
    s.outTrb.flags         = 1;
    s.outTrb.callback      = reinterpret_cast<u32>(OnHidOutComplete);

    InterlockedExchange(&s.outStatus, 0);
    InterlockedExchange(&s.outPending, 1);
    if (!UsbdDpc_QueueAsync(s.device, &s.outTrb)) {
        InterlockedExchange(&s.outPending, 0);
        return false;
    }
    return true;
}

static bool IsSlotAborting(const HidUsbSlot& s) {
    return InterlockedCompareExchange(const_cast<volatile LONG*>(&s.removing), 0, 0) != 0 ||
           InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0;
}

static bool WaitHidPreTransfer(HidUsbSlot& s, volatile LONG& pending,
                               HidKevent& ev, volatile LONG& waitFlag,
                               bool useEvent, DWORD maxMs, DWORD legacyIters) {
    if (InterlockedCompareExchange(&pending, 0, 0) == 0) return !IsSlotAborting(s);
    if (useEvent) {
        InterlockedExchange(&waitFlag, 1);
        const DWORD t0 = AnyLink_NowMs();
        while (InterlockedCompareExchange(&pending, 0, 0) != 0) {
            if (IsSlotAborting(s)) {
                InterlockedExchange(&waitFlag, 0);
                return false;
            }
            const DWORD spent = static_cast<DWORD>(AnyLink_NowMs() - t0);
            if (spent >= maxMs) break;
            DWORD rem = maxMs - spent;
            if (rem > 10u) rem = 10u;
            LONGLONG wait = -static_cast<LONGLONG>(rem) * 10000LL;
            KeWaitForSingleObject(&ev, 0u, 0u, FALSE, &wait);
        }
        InterlockedExchange(&waitFlag, 0);
    } else {
        for (DWORD w = 0; w < legacyIters && InterlockedCompareExchange(&pending, 0, 0) != 0; ++w) {
            if (IsSlotAborting(s)) return false;
            Sleep(5);
        }
    }
    return InterlockedCompareExchange(&pending, 0, 0) == 0 && !IsSlotAborting(s);
}

static bool WaitHidActiveTransfer(HidUsbSlot& s, volatile LONG& pending,
                                  volatile LONG& status, void* cancelTrb,
                                  volatile LONG* cancelSent,
                                  HidKevent& ev, volatile LONG& waitFlag,
                                  DWORD timeoutMs, DWORD stepMs, bool useEvent) {
    const DWORD pollMs = stepMs ? stepMs : 1u;
    const bool useWallClock = (stepMs == 0u);
    const DWORD startMs = AnyLink_NowMs();
    DWORD elapsed = 0;
    bool abort = false;

    while (InterlockedCompareExchange(&pending, 0, 0) != 0) {
        if (IsSlotAborting(s)) {
            abort = true;
            break;
        }
        if (useWallClock) {
            const DWORD spent = static_cast<DWORD>(AnyLink_NowMs() - startMs);
            if (spent >= timeoutMs) break;
            if (useEvent) {
                DWORD rem = timeoutMs - spent;
                if (rem > 20u) rem = 20u;
                LONGLONG wait = -static_cast<LONGLONG>(rem) * 10000LL;
                KeWaitForSingleObject(&ev, 0u, 0u, FALSE, &wait);
            } else {
                Sleep(pollMs);
            }
        } else {
            if (elapsed >= timeoutMs) break;
            Sleep(pollMs);
            elapsed += pollMs;
        }
    }

    if (InterlockedCompareExchange(&pending, 0, 0) != 0) {
        if (g_api.pCancelAsync) {
            const bool needCancel = !abort || !cancelSent ||
                                    (InterlockedExchange(cancelSent, 1) == 0);
            if (needCancel) {
                UsbdDpc_CancelAsync(cancelTrb);
            }
            if (useEvent) {
                const DWORD c0 = AnyLink_NowMs();
                while (InterlockedCompareExchange(&pending, 0, 0) != 0) {
                    const DWORD cSpent = static_cast<DWORD>(AnyLink_NowMs() - c0);
                    if (cSpent >= 100u) break;
                    DWORD rem = 100u - cSpent;
                    if (rem > 10u) rem = 10u;
                    LONGLONG wait = -static_cast<LONGLONG>(rem) * 10000LL;
                    KeWaitForSingleObject(&ev, 0u, 0u, FALSE, &wait);
                }
            } else {
                for (int w = 0; w < 20 && InterlockedCompareExchange(&pending, 0, 0) != 0; ++w) {
                    Sleep(5);
                }
            }
        }
        // Do not force-clear pending if USBD has not completed cancel yet.
        if (useEvent) InterlockedExchange(&waitFlag, 0);
        return false;
    }

    if (useEvent) InterlockedExchange(&waitFlag, 0);
    if (abort) return false;
    return InterlockedCompareExchange(&status, 0, 0) == 0;
}

static bool CtrlTransfer(HidUsbSlot& s, u8 bmReq, u8 req, u16 wValue, u16 wIndex,
                         u16 wLen, void* buf, DWORD timeoutMs, DWORD stepMs = 5) {
    if (!s.device || s.ep0 == 0 || !g_api.pQueueAsync || IsSlotAborting(s)) return false;

    const bool useEvent = (stepMs == 0u && InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2);
    if (!WaitHidPreTransfer(s, s.ctrlPending, g_hidCtrlEvent, g_hidCtrlWait, useEvent, 200u, 40u)) {
        return false;
    }

    void* dmaBuf = buf;
    if ((bmReq & 0x80u) == 0 && buf != NULL && wLen > 0u) {
        if (wLen > sizeof(s.ctrlData)) return false;
        if (buf != s.ctrlData) {
            memcpy(s.ctrlData, buf, wLen);
        }
        dmaBuf = s.ctrlData;
    }

    if (useEvent) InterlockedExchange(&g_hidCtrlWait, 1);
    if (!QueueControl(s, bmReq, req, wValue, wIndex, wLen, dmaBuf)) {
        if (useEvent) InterlockedExchange(&g_hidCtrlWait, 0);
        return false;
    }

    return WaitHidActiveTransfer(s, s.ctrlPending, s.ctrlStatus, &s.ctrlTrb.trb, &s.ctrlCancelSent,
                                 g_hidCtrlEvent, g_hidCtrlWait, timeoutMs, stepMs, useEvent);
}

static bool SendInterruptOut(HidUsbSlot& s, const u8* payload, u16 len, DWORD timeoutMs,
                             DWORD stepMs = 5) {
    if (!s.device || s.epOut == 0 || !g_api.pQueueAsync || !payload || len == 0 ||
        len > sizeof(s.outBuf) || IsSlotAborting(s)) {
        return false;
    }
    const bool useEvent = (stepMs == 0u && InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2);
    // Puede quedar en vuelo un paquete de vibracion, que se manda sin esperar.
    if (!WaitHidPreTransfer(s, s.outPending, g_hidOutEvent, g_hidOutWait, useEvent, 50u, 10u)) {
        return false;
    }

    if (useEvent) InterlockedExchange(&g_hidOutWait, 1);
    if (!QueueInterruptOut(s, payload, len)) {
        if (useEvent) InterlockedExchange(&g_hidOutWait, 0);
        return false;
    }

    return WaitHidActiveTransfer(s, s.outPending, s.outStatus, &s.outTrb, &s.outCancelSent,
                                 g_hidOutEvent, g_hidOutWait, timeoutMs, stepMs, useEvent);
}

static void SubmitInterruptIn(HidUsbSlot& s, bool fromDpc) {
    bool inFlightInc = false;
    __try {
        if (!s.device || s.epIn == 0 || !g_api.pQueueAsync) return;
        if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) return;
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) return;
        if (InterlockedCompareExchange(&s.armed, 1, 0) != 0) return;

        memset(s.rx, 0, s.maxPkt);
        s.intTrb.endpoint      = s.epIn;
        s.intTrb.savedEndpoint = s.epIn;
        s.intTrb.buffer        = s.rx;
        s.intTrb.length        = s.maxPkt;
        s.intTrb.flags         = 1;
        s.intTrb.callback      = reinterpret_cast<u32>(Hid_OnInterruptComplete);
        InterlockedExchange(&s.lastSubmitMs, static_cast<LONG>(AnyLink_NowMs()));
        InterlockedIncrement(&s.inFlight);
        inFlightInc = true;
        if (fromDpc) {
            g_api.pQueueAsync(s.device, &s.intTrb);
        } else if (!UsbdDpc_QueueAsync(s.device, &s.intTrb)) {
            InterlockedDecrement(&s.inFlight);
            InterlockedExchange(&s.armed, 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (inFlightInc) {
            InterlockedDecrement(&s.inFlight);
        }
        InterlockedExchange(&s.armed, 0);
    }
}

// Callback en contexto DPC: solo copia el reporte a un ring y rearma.
LONG Hid_OnInterruptComplete(void* trb, LONG status) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) return 0;

    // Marcar el callback como activo ANTES de soltar armed/inFlight: el
    // watchdog y AdvanceClose deben esperar a que termine de leer rx/TRB.
    InterlockedIncrement(&s->cbDepth);
    InterlockedExchange(&s->armed, 0);
    InterlockedDecrement(&s->inFlight);
    __try {
        if (s->device == NULL ||
            InterlockedCompareExchange(&s->removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            InterlockedDecrement(&s->cbDepth);
            if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
                KeSetEvent(&g_hidWakeEvent, 0, FALSE);
            }
            UsbdDpc_DrainFromDpc();
            return 0;
        }
        if (status == 0) {
            InterlockedExchange(&s->errors, 0);
            u32 len = s->intTrb.length;
            if (len > s->maxPkt) len = s->maxPkt;
            if (len > 0) {
                DevReport_CaptureInput(DEVREP_SRC_USB, SlotIndex(s), s->rx, static_cast<u16>(len));
                const LONG head = InterlockedCompareExchange(&s->ringHead, 0, 0);
                const LONG tail = InterlockedCompareExchange(&s->ringTail, 0, 0);
                if (head - tail < kRingReports) {
                    HidReport& slot = s->ring[head & (kRingReports - 1)];
                    slot.len = static_cast<u16>(len);
                    memcpy(slot.data, s->rx, len);
                    InterlockedExchange(&s->ringHead, head + 1);
                    const u8 hs = static_cast<volatile const u8&>(s->switchHsState);
                    if ((hs == SW_HS_WAIT_INIT || hs == SW_HS_SENT_02) &&
                        InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
                        KeSetEvent(&g_hidWakeEvent, 0, FALSE);
                    }
                } else {
                    InterlockedIncrement(&s->dropped);
                }
            }
            InterlockedExchange(&s->lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
        } else if (status != static_cast<LONG>(0xC0000120L)) {
            // Error transitorio: no se hace I/O aqui; solo se cuenta.
            InterlockedIncrement(&s->dropped);
            const LONG errs = InterlockedIncrement(&s->errors);
            if (errs == 16) {
                // Nada de CRT/Log en DPC: solo se marca para el hilo pasivo.
                InterlockedExchange(&s->lastErrorStatus, status);
                InterlockedExchange(&s->pendingErrorLog, 1);
            }
        }
        if (InterlockedCompareExchange(&s->ready, 0, 0) != 0 &&
            InterlockedCompareExchange(&s->errors, 0, 0) < 32) {
            SubmitInterruptIn(*s, true);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar desde DPC.
    }
    InterlockedDecrement(&s->cbDepth);
    UsbdDpc_DrainFromDpc();
    return 0;
}

static bool ParseConfigurationForInterface(HidUsbSlot& s) {
    const u8* cfg = s.cfgBuf;
    const u16 total = ReadLe16(&cfg[2]);
    if (total < 9) return false;

    bool inTarget = false;
    bool foundIn = false;
    u16 off = 0;
    const u16 limit = (total < sizeof(s.cfgBuf)) ? total : static_cast<u16>(sizeof(s.cfgBuf));

    while (off + 2 <= limit) {
        const u8 bLen = cfg[off];
        const u8 bType = cfg[off + 1];
        if (bLen < 2 || off + bLen > limit) break;

        if (bType == 0x04u && bLen >= 9) { // INTERFACE
            const u8 ifNum = cfg[off + 2];
            const u8 alt   = cfg[off + 3];
            const bool match = (ifNum == s.ifNum && alt == 0);
            if (inTarget && !match) {
                break;
            }
            inTarget = match;
            if (inTarget) {
                s.subClass = cfg[off + 6];
                s.protocol = cfg[off + 7];
            }
        } else if (bType == 0x21u && bLen >= 9 && inTarget) { // HID descriptor
            s.reportDescLen = ReadLe16(&cfg[off + 7]);
        } else if (bType == 0x05u && bLen >= 7 && inTarget) { // ENDPOINT
            const u8 ep = cfg[off + 2];
            const u8 attr = cfg[off + 3];
            const u16 maxPkt = static_cast<u16>(ReadLe16(&cfg[off + 4]) & 0x7FFu);
            const u8 interval = cfg[off + 6];
            if ((attr & 0x03u) == 0x03u) {
                if ((ep & 0x80u) != 0u && !foundIn) {
                    s.epAddr = ep;
                    s.maxPkt = (maxPkt == 0 || maxPkt > kMaxPkt) ? kMaxPkt : maxPkt;
                    s.interval = (interval < 4u) ? 4u : interval;
                    foundIn = true;
                } else if ((ep & 0x80u) == 0u && s.epOutAddr == 0u) {
                    s.epOutAddr = ep;
                    s.epOutMaxPkt = (maxPkt == 0 || maxPkt > 64u) ? 64u : maxPkt;
                    s.epOutInterval = (interval < 4u) ? 4u : interval;
                }
            }
        }
        off = static_cast<u16>(off + bLen);
    }
    return foundIn;
}

static void BuildDefaultName(HidUsbSlot& s) {
    const char* kind = Hid_KindName(s.info.kind);
    const char* brand = Hid_BrandName(s.info.brand);
    const char* model = Hid_ModelName(s.info.model);
    if (s.info.model != HID_MODEL_GENERIC && s.info.model != HID_MODEL_UNKNOWN) {
        _snprintf(s.name, sizeof(s.name) - 1, "%s %s (%s)", brand, model, kind);
    } else {
        _snprintf(s.name, sizeof(s.name) - 1, "%s %s %04X:%04X", brand, kind,
                  static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid));
    }
    s.name[sizeof(s.name) - 1] = '\0';
}

// Reporte de salida 0x01 del Switch Pro por USB. Debe llevar el cuerpo
// completo de 48 bytes (contador, 8 de rumble, subcomando, argumento y
// relleno). El firmware del Vader 4 Pro (y algunos Pro Controller) ignora
// los reportes cortos de 11/12 bytes y sigue en modo de emparejamiento,
// apagandose a los pocos segundos.
static bool SendSwitchProSubcmdUsb(HidUsbSlot& s, u8 subcmd, u8 arg) {
    if (!s.device) return false;
    const u8 counter = static_cast<u8>(s.switchCounter++ & 0x0Fu);
    if (s.epOut != 0u) {
        u8 pkt[49];
        memset(pkt, 0, sizeof(pkt));
        pkt[0] = 0x01u;        // report ID
        pkt[1] = counter;
        pkt[10] = subcmd;
        pkt[11] = arg;
        return SendInterruptOut(s, pkt, sizeof(pkt), 900, 0u);
    }

    u8 body[48];
    memset(body, 0, sizeof(body));
    body[0] = counter;
    body[9] = subcmd;
    body[10] = arg;
    memcpy(s.ctrlData, body, sizeof(body));
    return CtrlTransfer(s, 0x21u, 0x09u, 0x0201u, s.ifNum, sizeof(body), s.ctrlData, 1000, 0u);
}

// Handshake USB del Switch Pro no bloqueante (#55): ejecuta el paso
// indicado por SwitchProHandshakePolicy DESPUES de armar Interrupt IN, para
// que el mando pueda vaciar sus respuestas 0x81 sin reiniciar el enlace USB.
static void SendSwitchProRawPair(HidUsbSlot& s, u8 b0, u8 b1) {
    const u8 pkt[2] = { b0, b1 };
    if (s.epOut != 0u) {
        SendInterruptOut(s, pkt, 2u, 400, 0u);
    } else {
        s.ctrlData[0] = b0;
        s.ctrlData[1] = b1;
        CtrlTransfer(s, 0x21u, 0x09u, 0x0280u, s.ifNum, 2u, s.ctrlData, 500, 0u);
    }
}

static void ExecuteSwitchProHsAction(HidUsbSlot& s, int act, DWORD now) {
    if (act == SW_HS_ACT_NONE) return;
    s.switchHsMs = now ? now : 1u;
    if (act == SW_HS_ACT_SEND_02) {
        SendSwitchProRawPair(s, 0x80u, 0x02u);
    } else if (act == SW_HS_ACT_SEND_04) {
        SendSwitchProRawPair(s, 0x80u, 0x04u);
    } else if (act == SW_HS_ACT_SEND_FULL_MODE) {
        SendSwitchProSubcmdUsb(s, 0x48u, 0x01u); // habilitar vibracion
        SendSwitchProSubcmdUsb(s, 0x03u, 0x30u); // input report mode: full 0x30
        SendSwitchProSubcmdUsb(s, 0x30u, 0x01u); // LED jugador 1
    }
}

// Pide la bateria al Flydigi una vez por minuto, sin esperar y sin quitarle el sitio a la
// vibracion. Solo cuando ya manda informes V1.
static void ServiceFlydigiBattery(HidUsbSlot& s, DWORD now) {
    if (s.info.family != HID_FAMILY_FLYDIGI || s.vid != 0x04B4u || s.flydigiV2 != 0u || s.epOut == 0u) return;
    if (InterlockedCompareExchange(&s.reports, 0, 0) < 50 || s.rumble.Busy() ||
        InterlockedCompareExchange(&s.outPending, 0, 0) != 0) return;
    if (s.flydigiAskMs != 0u && now - s.flydigiAskMs < FlydigiInfo::kPollMs) return;
    s.flydigiAskMs = now ? now : 1u;
    static const u8 kAsk[FlydigiInfo::kRequestLen] = { 0x05u, 0xECu };
    QueueInterruptOut(s, kAsk, sizeof(kAsk));
}

static void ServiceSwitchProHandshake(HidUsbSlot& s, DWORD now) {
    if (s.info.family != HID_FAMILY_SWITCH_PRO) return;
    bool full = (s.switchFull != 0u);
    const int act = SwitchProHandshakePolicy::OnTickAt(
        s.switchHsState, full, now, s.switchHsMs, s.switchFullRetries);
    if (act != SW_HS_ACT_NONE) {
        ExecuteSwitchProHsAction(s, act, now);
    }
}

// Valve Steam Controller: desactiva Lizard Mode con Feature Reports reales.
//  - 0x81 len 0: CLEAR_DIGITAL_MAPPINGS (quita teclado/raton emulados).
//  - 0x87 len 6: LEFT_TRACKPAD_MODE=NONE (7), RIGHT_TRACKPAD_MODE=NONE (8).
// El reporte de feature es de 64 bytes sin Report ID (wValue=0x0300).
static bool SteamDisableLizard(HidUsbSlot& s) {
    if (!s.device || s.ep0 == 0) return false;
    if (s.vid != 0x28DEu || s.info.family != HID_FAMILY_STEAM) return false;

    memset(s.ctrlData, 0, 64u);
    s.ctrlData[0] = 0x81u; // CLEAR_DIGITAL_MAPPINGS
    s.ctrlData[1] = 0x00u;
    const bool ok1 = CtrlTransfer(s, 0x21u, 0x09u, 0x0300u, s.ifNum, 64u, s.ctrlData, 300);

    memset(s.ctrlData, 0, 64u);
    s.ctrlData[0] = 0x87u; // SET_SETTINGS_VALUES
    s.ctrlData[1] = 0x06u; // 2 ajustes x 3 bytes
    s.ctrlData[2] = 0x07u; s.ctrlData[3] = 0x00u; s.ctrlData[4] = 0x00u; // LEFT_TRACKPAD_MODE = NONE
    s.ctrlData[5] = 0x08u; s.ctrlData[6] = 0x00u; s.ctrlData[7] = 0x00u; // RIGHT_TRACKPAD_MODE = NONE
    const bool ok2 = CtrlTransfer(s, 0x21u, 0x09u, 0x0300u, s.ifNum, 64u, s.ctrlData, 300);

    LogInfo("[HID-USB] Steam Controller (if=%u PID=0x%04X) Lizard OFF: clearMappings=%d trackpadsNone=%d.",
            static_cast<unsigned>(s.ifNum), static_cast<unsigned>(s.pid), ok1 ? 1 : 0, ok2 ? 1 : 0);
    return ok1 || ok2;
}

// Estado limpio y publicacion del slot antes de armar Interrupt IN.
static void ResetPadAndCounters(HidUsbSlot& s) {
    if (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI) {
        memset(&s.pad, 0, sizeof(s.pad));
        s.pad.hat = 0xFF;
        s.pad.battery = 0xFF;
        // Los slots vacios del dongle Steam y los Switch Pro durante handshake
        // no deben publicarse como mandos validos hasta recibir un reporte real
        // (evita duplicacion fantasma P2..P4 en bucles de reconexion, #55).
        s.pad.valid = SwitchProHandshakePolicy::ShouldStartPadValid(s.info.family) ? 1u : 0u;
    }

    if (s.info.kind == HID_KIND_KEYBOARD || s.info.kind == HID_KIND_MOUSE || s.info.kind == HID_KIND_MULTI) {
        Kbm_NotifyDeviceAttached();
    }

    InterlockedExchange(&s.ringHead, 0);
    InterlockedExchange(&s.ringTail, 0);
    InterlockedExchange(&s.reports, 0);
    InterlockedExchange(&s.dropped, 0);
    InterlockedExchange(&s.errors, 0);
    InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
    InterlockedExchange(&s.lastSubmitMs, 0);
    // Antes de publicar el slot: el mando virtual lee la clase al vincularlo.
    Periph_Attach(XV_SRC_USB, static_cast<u32>(SlotIndex(&s)), s.info);
    InterlockedExchange(&s.ready, 1);
    InterlockedIncrement(&g_generation);
    BuildDefaultName(s);
}

// Desconexiones seguidas de un 057E:2009 sin un solo informe: a la segunda se prueba la init
// minima aunque no este puesta en config.ini.
static volatile LONG g_switchEmptyDetach = 0;

static bool IsSwitchProUsbTarget(const HidUsbSlot& s) {
    return SwitchProMinimalInit::IsTarget(s.vid, s.pid) &&
           s.isXinput == 0u && s.isGip == 0u && s.isXid == 0u;
}

static bool UseSwitchMinimalInit(const HidUsbSlot& s) {
    const bool on = Config_GetSwitchMinimalInit() ||
        SwitchProMinimalInit::AutoAfter(static_cast<uint32_t>(InterlockedCompareExchange(&g_switchEmptyDetach, 0, 0)));
    return SwitchProMinimalInit::Applies(s.vid, s.pid, on) && IsSwitchProUsbTarget(s);
}

// Init minima 057E:2009 (#55, hid_switch_minimal_init=1): Interrupt IN armado
// cuanto antes. Escribe una sola linea al terminar o al cortarse.
static void SelectSlotRumble(HidUsbSlot& s);

static bool RunSwitchMinimalInit(HidUsbSlot& s) {
    const u32 poll = SwitchProMinimalInit::kPollStepMs;
    int lastDone = SWMIN_STEP_COUNT;
    const char* fail = NULL;
    for (int i = 0; i < SWMIN_STEP_COUNT && !fail; ++i) {
        if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) {
            fail = "cortada";
            break;
        }
        const int step = SwitchProMinimalInit::StepAt(i);
        switch (step) {
        case SWMIN_OPEN_EP0: {
            u32 ep = 0u;
            const long st = UsbdDpc_OpenDefaultEndpoint(s.device, &ep, poll);
            if (!NT_SUCCESS(st) || ep == 0u) { fail = "OpenDefaultEndpoint fallo"; break; }
            s.ctrlTrb.trb.endpoint = ep;
            s.ep0 = ep;
            break;
        }
        case SWMIN_SET_CONFIG:
            if (!CtrlTransfer(s, 0x00u, 0x09u, 0x0001u, 0u, 0u, NULL, 800, poll)) {
                fail = "SET_CONFIGURATION fallo";
            }
            break;
        case SWMIN_GET_REPORT_DESC:
            // El resultado no se usa: perfil fijo.
            CtrlTransfer(s, 0x81u, 0x06u, 0x2200u, s.ifNum,
                         static_cast<u16>(sizeof(s.repDesc)), s.repDesc,
                         SwitchProMinimalInit::kDescTimeoutMs, poll);
            break;
        case SWMIN_OPEN_IN: {
            s.epAddr = SwitchProMinimalInit::kEpIn;
            s.maxPkt = SwitchProMinimalInit::kMaxPacket;
            s.interval = SwitchProMinimalInit::kInterval;
            u32 ep = 0u;
            const long st = UsbdDpc_OpenEndpoint(s.device, kEpTypeInterrupt, s.epAddr,
                                                 s.maxPkt, s.interval, &ep, poll);
            if (!NT_SUCCESS(st) || ep == 0u) { fail = "OpenEndpoint IN fallo"; break; }
            s.epIn = ep;
            s.intTrb.endpoint = ep;
            s.intTrb.savedEndpoint = ep;
            break;
        }
        case SWMIN_ARM_IN: {
            HidProfile prof;
            Hid_LookupProfile(s.vid, s.pid, prof);
            memset(&s.info, 0, sizeof(s.info));
            s.info.kind = HID_KIND_GAMEPAD;
            s.info.hasReportIds = 1;
            s.info.family = prof.family;
            s.info.brand = prof.brand;
            s.info.model = prof.model;
            s.info.protocol = prof.protocol;
            s.info.vid = s.vid;
            s.info.pid = s.pid;
            s.switchFull = 0u;
            s.switchFullRetries = 0u;
            s.switchHsState = SW_HS_WAIT_INIT;
            ResetPadAndCounters(s);
            SubmitInterruptIn(s, false);
            const DWORD hsNow = AnyLink_NowMs();
            s.switchHsMs = hsNow ? hsNow : 1u;
            break;
        }
        case SWMIN_OPEN_OUT: {
            s.epOutAddr = SwitchProMinimalInit::kEpOut;
            s.epOutMaxPkt = SwitchProMinimalInit::kMaxPacket;
            s.epOutInterval = SwitchProMinimalInit::kInterval;
            u32 ep = 0u;
            const long st = UsbdDpc_OpenEndpoint(s.device, kEpTypeInterrupt, s.epOutAddr,
                                                 s.epOutMaxPkt, s.epOutInterval, &ep, poll);
            if (!NT_SUCCESS(st) || ep == 0u) { fail = "OpenEndpoint OUT fallo"; break; }
            s.epOut = ep;
            s.outTrb.endpoint = ep;
            s.outTrb.savedEndpoint = ep;
            break;
        }
        }
        if (!fail) lastDone = step;
    }
    const bool removing = (InterlockedCompareExchange(&s.removing, 0, 0) != 0);
    LogInfo("[HID-USB] slot %d init minima 057E:2009: %s, ultimo paso=%s, %u ms desde AddDevice.",
            SlotIndex(&s), removing ? "cortada por desconexion" : (fail ? fail : "completa"),
            SwitchProMinimalInit::StepName(lastDone),
            static_cast<unsigned>(AnyLink_NowMs() - s.addMs));
    if (removing) return false;
    if (fail) {
        SetError(s, fail);
        return false;
    }
    SelectSlotRumble(s);
    InterlockedExchange(&s.notifyConnected, 1);
    return true;
}

static bool RunInitSequence(HidUsbSlot& s) {
    if (!s.device) return false;
    if (UseSwitchMinimalInit(s)) return RunSwitchMinimalInit(s);
    const u32 poll = SwitchProMinimalInit::InitPollMs(s.vid, s.pid);

    // Abrir el endpoint de control (USBD_OpenDefaultEndpoint) serializado en el
    // DPC de USBD (CPU 2) para no competir con AddDevice/RemoveDevice de otros
    // mandos (p. ej. al cambiar PS5 -> Xbox Series S).
    if (s.ep0 == 0) {
        if (IsSlotAborting(s)) return false;
        u32 openedEp0 = 0u;
        const long stEp0 = UsbdDpc_OpenDefaultEndpoint(s.device, &openedEp0, poll);
        if (!NT_SUCCESS(stEp0) || openedEp0 == 0u) {
            if (!IsSlotAborting(s)) SetError(s, "OpenDefaultEndpoint fallo");
            return false;
        }
        s.ctrlTrb.trb.endpoint = openedEp0;
        s.ep0 = openedEp0;
    }

    // 1) Descriptor de configuracion (cabecera + completo).
    memset(s.cfgBuf, 0, sizeof(s.cfgBuf));
    if (!CtrlTransfer(s, 0x80u, 0x06u, 0x0200u, 0, 9, s.cfgBuf, 800, poll)) {
        if (!IsSlotAborting(s)) SetError(s, "GET config header fallo");
        return false;
    }
    const u16 total = ReadLe16(&s.cfgBuf[2]);
    if (total < 9u) {
        SetError(s, "wTotalLength invalido");
        return false;
    }
    const u16 want = (total < sizeof(s.cfgBuf)) ? total : static_cast<u16>(sizeof(s.cfgBuf));
    if (!CtrlTransfer(s, 0x80u, 0x06u, 0x0200u, 0, want, s.cfgBuf, 1200, poll)) {
        if (IsSlotAborting(s)) return false;
        // Reintento unico: algunos mandos que conmutan de modo (Flydigi,
        // receptores 2.4G) tardan un instante en responder el config completo.
        Sleep(15);
        if (!CtrlTransfer(s, 0x80u, 0x06u, 0x0200u, 0, want, s.cfgBuf, 1200, poll)) {
            if (!IsSlotAborting(s)) SetError(s, "GET config full fallo");
            return false;
        }
    }

    // Mando 360 completo: con el driver de la consola aceptando informes largos, su parte HID
    // seria un segundo jugador.
    if (s.isXinput == 0u && Hid_IsXbox360HidPad(s.vid, s.pid) && XInputWgcLen_IsActive() &&
        UsbCfgWalk::Has(s.cfgBuf, want, 0xFFu, 0x5Du, 0x01u)) {
        LogInfo("[HID-USB] slot %d: %04X:%04X if=%u lo lleva la consola por XInput; HID sin usar.",
                SlotIndex(&s), static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid),
                static_cast<unsigned>(s.ifNum));
        return false;
    }

    if (!ParseConfigurationForInterface(s) || s.epAddr == 0) {
        SetError(s, "HID sin endpoint interrupt IN");
        return false;
    }

    // 2) SET_CONFIGURATION(1) solo si el dispositivo no esta configurado ya
    // (evita resetear interfaces hermanas en dispositivos compuestos).
    s.ctrlData[0] = 0u;
    const bool gotCfg = CtrlTransfer(s, 0x80u, 0x08u, 0x0000u, 0u, 1u, s.ctrlData, 400, poll);
    if (IsSlotAborting(s)) return false;
    if (!gotCfg || s.ctrlData[0] == 0u) {
        CtrlTransfer(s, 0x00u, 0x09u, 0x0001u, 0u, 0u, NULL, 800, poll);
        if (IsSlotAborting(s)) return false;
    }

    bool parsed = false;
    if (s.isXid != 0u) {
        memset(&s.info, 0, sizeof(s.info));
        s.info.kind = HID_KIND_GAMEPAD;
        s.info.hasReportIds = 0;
        s.info.family = HID_FAMILY_XBOX_XID;
        s.info.brand = HID_BRAND_MICROSOFT;
        s.info.model = HID_MODEL_XBOX_CLASSIC;
        s.info.protocol = HID_PROTO_XINPUT;
        s.info.vid = s.vid;
        s.info.pid = s.pid;
        parsed = true;
        LogInfo("[HID-USB] slot %d: Xbox Clasica XID (%04X:%04X) detectada.",
                SlotIndex(&s), static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid));
    } else if (s.isGip != 0u) {
        HidProfile prof;
        Hid_LookupProfile(s.vid, s.pid, prof);
        memset(&s.info, 0, sizeof(s.info));
        s.info.kind = HID_KIND_GAMEPAD;
        s.info.hasReportIds = 0;
        s.info.family = HID_FAMILY_XBOX_GIP;
        s.info.brand = prof.brand;
        s.info.model = (prof.model != HID_MODEL_GENERIC) ? prof.model : HID_MODEL_XBOX_ONE;
        s.info.protocol = HID_PROTO_GIP;
        s.info.vid = s.vid;
        s.info.pid = s.pid;
        parsed = true;
    } else if (s.isXinput != 0u) {
        HidProfile prof;
        Hid_LookupProfile(s.vid, s.pid, prof);
        memset(&s.info, 0, sizeof(s.info));
        s.info.kind = HID_KIND_GAMEPAD;
        s.info.hasReportIds = 0;
        s.info.family = HID_FAMILY_XINPUT;
        s.info.brand = prof.brand;
        s.info.model = prof.model;
        s.info.protocol = HID_PROTO_XINPUT;
        s.info.vid = s.vid;
        s.info.pid = s.pid;
        parsed = true;
    } else {
        // 3) SET_IDLE(0) best effort (muchos mandos no lo soportan).
        CtrlTransfer(s, 0x21u, 0x0Au, 0x0000u, s.ifNum, 0, NULL, 600, poll);

        // 4) SET_PROTOCOL(1 = Report Protocol) si es un dispositivo boot.
        if (s.subClass == 0x01u) {
            CtrlTransfer(s, 0x21u, 0x0Bu, 0x0001u, s.ifNum, 0, NULL, 600, poll);
        }

        // 5) Report descriptor. Usar el wDescriptorLength del HID descriptor si
        // esta disponible; para familias conocidas con layout fijo hay fallback.
        if (IsSlotAborting(s)) return false;
        memset(s.repDesc, 0, sizeof(s.repDesc));
        u16 reqLen = s.reportDescLen;
        if (reqLen < 2u || reqLen > static_cast<u16>(sizeof(s.repDesc))) {
            reqLen = static_cast<u16>(sizeof(s.repDesc));
        }
        const bool gotDesc = CtrlTransfer(s, 0x81u, 0x06u, 0x2200u, s.ifNum,
                                          reqLen, s.repDesc, 1200, poll);
        if (IsSlotAborting(s)) return false;
        s.info.vid = s.vid;
        s.info.pid = s.pid;
        if (gotDesc) {
            u16 descLen = static_cast<u16>(s.ctrlTrb.trb.length);
            if (descLen == 0u || descLen > reqLen) {
                descLen = reqLen;
            }
            parsed = Hid_ParseReportDescriptor(s.repDesc, descLen, s.info);
        }
        // Valve Steam Controller (cable 1102 if2 / dongle 1142 if1..4): el
        // descriptor vendor solo declara un blob de 64 bytes. El layout real
        // es el protocolo Valve (reporte 0x01 subtipo Update) y se decodifica
        // con familia fija. Las interfaces de teclado/raton ya se rechazaron.
        const bool steamIf = (s.vid == 0x28DEu) &&
            ((s.pid == 0x1102u && s.ifNum == 2u) ||
             (s.pid == 0x1142u && s.ifNum >= 1u && s.ifNum <= 4u));
        if (steamIf) {
            memset(&s.info, 0, sizeof(s.info));
            s.info.kind = HID_KIND_GAMEPAD;
            s.info.hasReportIds = 0;
            s.info.family = HID_FAMILY_STEAM;
            s.info.brand = HID_BRAND_VALVE;
            s.info.model = HID_MODEL_STEAM_CONTROLLER;
            s.info.protocol = HID_PROTO_GENERIC;
            s.info.vid = s.vid;
            s.info.pid = s.pid;
            s.info.inputMaxBits = 64u * 8u;
            s.info.outputMaxBits = 64u * 8u;
            s.info.featureMaxBits = 64u * 8u;
            s.steamSeenState = 0u;
            s.steamLizardDone = 0u;
            s.steamCfgMs = 0u;
            parsed = true;
            LogInfo("[HID-USB] slot %d: Steam Controller %s (%04X:%04X if=%u).",
                    SlotIndex(&s), (s.pid == 0x1102u) ? "USB" : "dongle wireless",
                    static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid),
                    static_cast<unsigned>(s.ifNum));
        }
        // Receptores que se identifican como mando 360 con cable pero enumeran
        // la entrada por HID: el descriptor no es un gamepad estandar, el
        // reporte es el paquete XInput de 20 bytes (00 14 ...). Forzar ese
        // layout solo para este ID; el mando 360 real nunca llega aqui porque
        // su interfaz XInput nativa no se reclama.
        if (Hid_IsXbox360HidPad(s.vid, s.pid) &&
            (!parsed || s.info.kind != HID_KIND_GAMEPAD || s.info.fieldCount == 0u)) {
            memset(&s.info, 0, sizeof(s.info));
            s.info.kind = HID_KIND_GAMEPAD;
            s.info.hasReportIds = 0;
            s.info.family = HID_FAMILY_XINPUT;
            s.info.brand = HID_BRAND_MICROSOFT;
            s.info.model = HID_MODEL_XBOX360_WIRED;
            s.info.protocol = HID_PROTO_XINPUT;
            s.info.vid = s.vid;
            s.info.pid = s.pid;
            parsed = true;
            LogInfo("[HID-USB] slot %d: mando 360 por HID (%04X:%04X), layout XInput.",
                    SlotIndex(&s), static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid));
        }
        // Flydigi Vader/Apex: interfaz HID vendor 2 con reporte propietario V1.
        // El descriptor no expone Home ni los campos con usages estandar; se
        // decodifica con la tabla conocida. En el modo XInput del mando
        // (045E:028E) esta interfaz tambien existe y permite que el mando
        // funcione en consolas cuyo driver XInput nativo es demasiado antiguo.
        const bool flydigiVendorIf =
            ((s.ifNum == 2u) &&
             ((s.vid == 0x04B4u && s.pid == 0x2412u) ||
              (s.vid == 0x045Eu && s.pid == 0x028Eu))) ||
            (s.vid == 0x37D7u && (s.ifNum == 1u || s.ifNum == 2u));
        if (flydigiVendorIf) {
            memset(&s.info, 0, sizeof(s.info));
            s.info.kind = HID_KIND_GAMEPAD;
            s.info.hasReportIds = 1u;
            s.info.family = HID_FAMILY_FLYDIGI;
            s.info.brand = HID_BRAND_GENERIC;
            s.info.model = HID_MODEL_GENERIC;
            s.info.protocol = HID_PROTO_GENERIC;
            s.info.vid = s.vid;
            s.info.pid = s.pid;
            parsed = true;
            LogInfo("[HID-USB] slot %d: Flydigi vendor if=%u (%04X:%04X), layout V1/V2.",
                    SlotIndex(&s), static_cast<unsigned>(s.ifNum),
                    static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid));
        }
        if (s.subClass == 0x01u && (s.protocol == 0x01u || s.protocol == 0x02u) &&
            (!parsed || s.reportDescLen > static_cast<u16>(sizeof(s.repDesc)) ||
             (s.protocol == 0x01u && s.info.kind != HID_KIND_KEYBOARD && s.info.kind != HID_KIND_MULTI) ||
             (s.protocol == 0x02u && s.info.kind != HID_KIND_MOUSE && s.info.kind != HID_KIND_MULTI))) {
            // Usar Boot Protocol (0) para teclados/ratones boot sin descriptor usable.
            CtrlTransfer(s, 0x21u, 0x0Bu, 0x0000u, s.ifNum, 0, NULL, 600);
            memset(&s.info, 0, sizeof(s.info));
            s.info.kind = (s.protocol == 0x01u) ? HID_KIND_KEYBOARD : HID_KIND_MOUSE;
            s.info.vid  = s.vid;
            s.info.pid  = s.pid;
            parsed = true;
            LogInfo("[HID-USB] slot %d: usando protocolo Boot HID (%s).",
                    SlotIndex(&s), Hid_KindName(s.info.kind));
        }
        if (!parsed) {
            HidProfile prof;
            Hid_LookupProfile(s.vid, s.pid, prof);
            if (prof.family == HID_FAMILY_GENERIC) {
                // AnyLink no conoce este VID:PID: tabla de tipos de SDL. Con descriptor
                // valido no se usa, porque el parser generico ya lo decodifica.
                const u8 type = PadType_Lookup(s.vid, s.pid);
                if (type == PADT_PS4) {
                    prof.family = HID_FAMILY_PS4;
                    prof.model = HID_MODEL_PS4_DS4;
                    prof.protocol = HID_PROTO_PS4;
                } else if (type == PADT_PS5) {
                    prof.family = HID_FAMILY_PS5;
                    prof.model = HID_MODEL_PS5_DUALSENSE;
                    prof.protocol = HID_PROTO_PS5;
                } else if (type == PADT_SWITCH) {
                    prof.family = HID_FAMILY_SWITCH_PRO;
                    prof.model = HID_MODEL_SWITCH_PRO;
                    prof.protocol = HID_PROTO_SWITCH;
                }
            }
            if (prof.family == HID_FAMILY_PS3 || prof.family == HID_FAMILY_PS4 ||
                prof.family == HID_FAMILY_PS5 || prof.family == HID_FAMILY_SWITCH_PRO ||
                prof.family == HID_FAMILY_GAMECUBE) {
                memset(&s.info, 0, sizeof(s.info));
                s.info.kind = HID_KIND_GAMEPAD;
                s.info.hasReportIds = 1;
                s.info.family = prof.family;
                s.info.brand = prof.brand;
                s.info.model = prof.model;
                s.info.protocol = prof.protocol;
                s.info.vid = s.vid;
                s.info.pid = s.pid;
                parsed = true;
                LogInfo("[HID-USB] slot %d: usando perfil fijo %s (%04X:%04X) sin descriptor.",
                        SlotIndex(&s), Hid_FamilyName(prof.family),
                        static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid));
            } else if (gotDesc && s.info.fieldCount == 0 && s.info.kind == HID_KIND_OTHER) {
                LogInfo("[HID-USB] slot %d: interfaz vendor sin controles (VID=0x%04X PID=0x%04X if=%u), ignorada.",
                        SlotIndex(&s), static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid),
                        static_cast<unsigned>(s.ifNum));
                return false;
            }
        }
        if (!parsed) {
            SetError(s, gotDesc ? "report descriptor no interpretable" : "GET report descriptor fallo");
            return false;
        }
        s.info.vid = s.vid;
        s.info.pid = s.pid;
    }

    // 6) Abrir endpoint interrupt IN (y OUT opcional si existe) serializado en DPC USBD.
    if (IsSlotAborting(s)) return false;
    u32 openedEpIn = 0u;
    const NTSTATUS st = static_cast<NTSTATUS>(UsbdDpc_OpenEndpoint(
        s.device, kEpTypeInterrupt, s.epAddr, s.maxPkt, s.interval, &openedEpIn, poll));
    if (!NT_SUCCESS(st) || openedEpIn == 0u) {
        if (!IsSlotAborting(s)) SetError(s, "OpenEndpoint interrupt fallo");
        return false;
    }
    s.intTrb.endpoint = openedEpIn;
    s.epIn = openedEpIn;
    s.intTrb.savedEndpoint = openedEpIn;

    if (s.epOutAddr != 0u && !IsSlotAborting(s)) {
        u32 openedEpOut = 0u;
        const NTSTATUS stOut = static_cast<NTSTATUS>(UsbdDpc_OpenEndpoint(
            s.device, kEpTypeInterrupt, s.epOutAddr, s.epOutMaxPkt, s.epOutInterval, &openedEpOut, poll));
        if (NT_SUCCESS(stOut) && openedEpOut != 0u) {
            s.outTrb.endpoint = openedEpOut;
            s.epOut = openedEpOut;
            s.outTrb.savedEndpoint = openedEpOut;
        }
    }
    if (IsSlotAborting(s)) return false;

    // 6b) Inicializacion por familia DESPUES de abrir los endpoints.
    if (s.info.family == HID_FAMILY_STEAM) {
        s.steamCfgMs = AnyLink_NowMs();
        // Cable: el mando ya esta activo; desactivar Lizard de inmediato.
        // Dongle: cada interfaz 1..4 puede estar vacia; se envia al recibir
        // el primer reporte real de su mando (ServiceSlot).
        if (s.pid == 0x1102u) {
            if (SteamDisableLizard(s)) s.steamLizardDone = 1u;
        }
    } else if (s.info.family == HID_FAMILY_XBOX_GIP) {
        if (s.epOut != 0u) {
            static const u8 kGipOn1[5] = { 0x05u, 0x20u, 0x00u, 0x01u, 0x00u };
            static const u8 kGipOn2[6] = { 0x06u, 0x20u, 0x01u, 0x02u, 0x01u, 0x00u };
            SendInterruptOut(s, kGipOn1, 5u, 500);
            Sleep(20);
            SendInterruptOut(s, kGipOn2, 6u, 500);
        }
    } else if (s.info.family == HID_FAMILY_XINPUT) {
        if (s.isXinput != 0u) {
            // Lectura de capacidades que hacen la consola, xpad y SDL a todo mando con
            // la interfaz FF/5D/01: hay clones que no se encienden sin ella. No importa
            // si falla ni lo que conteste.
            CtrlTransfer(s, 0xC1u, 0x01u, 0x0100u, 0u, 20u, s.ctrlData, 100);
        }
        if (s.epOut != 0u) {
            static const u8 kXinputLedP1[3] = { 0x01u, 0x03u, 0x06u };
            SendInterruptOut(s, kXinputLedP1, 3u, 500);
        }
    } else if (Hid_FamilyNeedsUsbHandshake(s.info.family)) {
        // #55: NO enviar 80 02 / 80 04 antes de armar Interrupt IN; los clones
        // Switch Pro (NexiGo NS32) vacian su respuesta 0x81 sobre EP IN y se
        // reinician si nadie la lee. La maquina no bloqueante corre tras armar IN.
        s.switchFull = 0u;
        s.switchFullRetries = 0u;
        s.switchHsState = SW_HS_WAIT_INIT;
    } else if (Hid_NeedsPs3UsbInitialization(s.info.family)) {
        static const u8 kDs3Handshake[4] = { 0x42u, 0x0Cu, 0x00u, 0x00u };
        memcpy(s.ctrlData, kDs3Handshake, sizeof(kDs3Handshake));
        bool ok = CtrlTransfer(s, 0x21u, 0x09u, 0x03F4u, s.ifNum, 4u, s.ctrlData, 900);
        if (!ok && s.ifNum != 0u) {
            memcpy(s.ctrlData, kDs3Handshake, sizeof(kDs3Handshake));
            ok = CtrlTransfer(s, 0x21u, 0x09u, 0x03F4u, 0u, 4u, s.ctrlData, 900);
        }
        LogInfo("[HID-USB] slot %d: handshake DS3 0xF4 %s.",
                SlotIndex(&s), ok ? "OK" : "sin respuesta (se continua)");
        // sixpair: grabar el BD_ADDR del adaptador BT como maestro del DualShock 3.
        // El DS3 no es descubrible en un escaneo normal: hay que escribirle la
        // direccion del host por USB (HID SET_REPORT feature 0xF5) para que luego
        // pague a esta consola por Bluetooth. Sin esto solo funciona por cable.
        {
            u8 localBd[6];
            if (BtDriver_GetLocalBdAddr(localBd)) {
                u8 pair[8];
                pair[0] = 0x01u;
                pair[1] = 0x00u;
                // sixpair envia la MAC en el orden legible AA:BB:CC:DD:EE:FF.
                pair[2] = localBd[5];
                pair[3] = localBd[4];
                pair[4] = localBd[3];
                pair[5] = localBd[2];
                pair[6] = localBd[1];
                pair[7] = localBd[0];
                bool pairOk = CtrlTransfer(s, 0x21u, 0x09u, 0x03F5u, s.ifNum, 8u, pair, 900);
                if (!pairOk && s.ifNum != 0u) {
                    pairOk = CtrlTransfer(s, 0x21u, 0x09u, 0x03F5u, 0u, 8u, pair, 900);
                }
                LogInfo("[HID-USB] slot %d: sixpair master BD_ADDR %s -> %02X:%02X:%02X:%02X:%02X:%02X.",
                        SlotIndex(&s), pairOk ? "OK" : "sin respuesta",
                        static_cast<unsigned>(localBd[5]), static_cast<unsigned>(localBd[4]),
                        static_cast<unsigned>(localBd[3]), static_cast<unsigned>(localBd[2]),
                        static_cast<unsigned>(localBd[1]), static_cast<unsigned>(localBd[0]));
            } else {
                LogInfo("[HID-USB] slot %d: sixpair omitido (adaptador BT aun sin BD_ADDR).",
                        SlotIndex(&s));
            }
        }
    } else if (s.info.family == HID_FAMILY_PS5) {
        memset(s.ctrlData, 0, 64u);
        s.ps5FwVersion = 0u;
        s.ps5UseVibV2 = 1u;
        if (CtrlTransfer(s, 0xA1u, 0x01u, 0x0320u, s.ifNum, 64u, s.ctrlData, 600) &&
            s.ctrlData[0] == 0x20u) {
            s.ps5FwVersion = ReadLe16(&s.ctrlData[44]);
            s.ps5UseVibV2 = (s.pid == 0x0DF2u || s.ps5FwVersion >= 0x0224u) ? 1u : 0u;
        }
        LogInfo("[HID-USB] slot %d: DualSense USB fw=0x%04X vibV2=%u.",
                SlotIndex(&s), static_cast<unsigned>(s.ps5FwVersion),
                static_cast<unsigned>(s.ps5UseVibV2));
    } else if (s.info.family == HID_FAMILY_GAMECUBE) {
        static const u8 kGcInit[1] = { 0x13u };
        if (s.epOut != 0u) {
            SendInterruptOut(s, kGcInit, 1u, 500);
        } else {
            memcpy(s.ctrlData, kGcInit, 1u);
            CtrlTransfer(s, 0x21u, 0x09u, 0x0213u, s.ifNum, 1u, s.ctrlData, 500);
        }
    }

    if (IsSlotAborting(s)) return false;
    ResetPadAndCounters(s);
    SubmitInterruptIn(s, false);
    if (s.info.family == HID_FAMILY_SWITCH_PRO) {
        const DWORD hsNow = AnyLink_NowMs();
        s.switchHsMs = hsNow ? hsNow : 1u;
    }
    if (SwitchProMinimalInit::IsTarget(s.vid, s.pid)) {
        LogInfo("[HID-USB] slot %d init 057E:2009: completa, %u ms desde AddDevice.",
                SlotIndex(&s), static_cast<unsigned>(AnyLink_NowMs() - s.addMs));
    }
    SelectSlotRumble(s);
    InterlockedExchange(&s.notifyConnected, 1);
    return true;
}

static void ReleaseSlotOnFailure(HidUsbSlot& s) {
    InterlockedExchange(&s.ready, 0);
    if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) return;
    InterlockedExchange(&s.cancelSent, 0);
    InterlockedExchange(&s.outCancelSent, 0);
    InterlockedExchange(&s.ctrlCancelSent, 0);
    const DWORD now = AnyLink_NowMs();
    s.closeStartMs = now ? now : 1u;
    s.closeStepStartMs = s.closeStartMs;
    InterlockedExchange(&s.closeStage, 0);
    InterlockedExchange(&s.closeDone, 0);
    InterlockedExchange(&s.removing, 1);
}

struct CloseLockGuard {
    volatile LONG* flag;
    explicit CloseLockGuard(volatile LONG* f) : flag(f) {}
    ~CloseLockGuard() { InterlockedExchange(flag, 0); }
};

static void QuarantineSlotOnStuckClose(HidUsbSlot& s, const char* why) {
    // Fail-closed: NUNCA llamar a UsbdRemoveDeviceComplete mientras haya TRBs
    // vivos o endpoints sin cerrar (corrompe listas de USBD y congela la consola
    // al conectar el siguiente mando). Dejamos s.used=1 para no reutilizar DMA.
    LogError("[HID-USB] slot %d en cuarentena durante cierre (%s; in=%ld cb=%ld out=%ld ctrl=%ld ep=%08X/%08X/%08X).",
             SlotIndex(&s), why ? why : "timeout",
             static_cast<long>(InterlockedCompareExchange(&s.inFlight, 0, 0)),
             static_cast<long>(InterlockedCompareExchange(&s.cbDepth, 0, 0)),
             static_cast<long>(InterlockedCompareExchange(&s.outPending, 0, 0)),
             static_cast<long>(InterlockedCompareExchange(&s.ctrlPending, 0, 0)),
             static_cast<unsigned>(s.epIn), static_cast<unsigned>(s.epOut),
             static_cast<unsigned>(s.ep0));
    InterlockedExchange(&s.closeQuarantined, 1);
    InterlockedExchange(&s.removeCompleted, 1);
    InterlockedExchange(&s.attached, 0);
    InterlockedExchange(&s.ready, 0);
    InterlockedExchange(&s.removing, 0);
    InterlockedIncrement(&g_generation);
}

static void AdvanceClose(HidUsbSlot& s) {
    if (InterlockedCompareExchange(&s.removing, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&s.removeCompleted, 0, 0) != 0) return;

    const DWORD now = AnyLink_NowMs();
    const DWORD totalElapsed = (s.closeStartMs != 0u) ? (now - s.closeStartMs) : 0u;
    const bool anyTransferBusy =
        (InterlockedCompareExchange(&s.inFlight, 0, 0) != 0) ||
        (InterlockedCompareExchange(&s.cbDepth, 0, 0) != 0) ||
        (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0) ||
        (InterlockedCompareExchange(&s.outPending, 0, 0) != 0);

    const int xferDecision = HidClosePolicy::EvaluateTransferWait(anyTransferBusy, totalElapsed, 2500u);
    if (xferDecision == HID_CLOSE_WAIT) return;
    if (xferDecision == HID_CLOSE_QUARANTINE) {
        QuarantineSlotOnStuckClose(s, "transferencias activas");
        return;
    }

    if (InterlockedCompareExchange(&s.closeBusy, 1, 0) != 0) return;
    CloseLockGuard closeGuard(&s.closeBusy);

    const DWORD stepElapsed = (s.closeStepStartMs != 0u) ? (now - s.closeStepStartMs) : 0u;
    const LONG stage = InterlockedCompareExchange(&s.closeStage, 0, 0);
    if (stage == 0) {
        InterlockedExchange(&s.closeDone, 0);
        s.closeStepStartMs = now ? now : 1u;
        if (s.epIn != 0 && g_api.pCloseEndpoint) {
            memset(&s.closeTrb, 0, sizeof(s.closeTrb));
            s.closeTrb.endpoint      = s.epIn;
            s.closeTrb.savedEndpoint = s.epIn;
            s.closeTrb.flags         = 1;
            s.closeTrb.callback      = reinterpret_cast<u32>(OnHidCloseComplete);
            UsbdDpc_CloseEndpoint(s.device, &s.closeTrb, false);
        } else {
            InterlockedExchange(&s.closeDone, 1);
        }
        InterlockedExchange(&s.closeStage, 1);
    } else if (stage == 1) {
        const int epDec = HidClosePolicy::EvaluateEndpointCloseWait(
            InterlockedCompareExchange(&s.closeDone, 0, 0) != 0, stepElapsed, 1500u);
        if (epDec == HID_CLOSE_WAIT) return;
        if (epDec == HID_CLOSE_QUARANTINE) {
            QuarantineSlotOnStuckClose(s, "cierre epIn");
            return;
        }
        s.epIn = 0;
        InterlockedExchange(&s.closeDone, 0);
        s.closeStepStartMs = now ? now : 1u;
        if (s.epOut != 0 && g_api.pCloseEndpoint) {
            memset(&s.closeTrb, 0, sizeof(s.closeTrb));
            s.closeTrb.endpoint      = s.epOut;
            s.closeTrb.savedEndpoint = s.epOut;
            s.closeTrb.flags         = 1;
            s.closeTrb.callback      = reinterpret_cast<u32>(OnHidCloseComplete);
            UsbdDpc_CloseEndpoint(s.device, &s.closeTrb, false);
        } else {
            InterlockedExchange(&s.closeDone, 1);
        }
        InterlockedExchange(&s.closeStage, 2);
    } else if (stage == 2) {
        const int epDec = HidClosePolicy::EvaluateEndpointCloseWait(
            InterlockedCompareExchange(&s.closeDone, 0, 0) != 0, stepElapsed, 1500u);
        if (epDec == HID_CLOSE_WAIT) return;
        if (epDec == HID_CLOSE_QUARANTINE) {
            QuarantineSlotOnStuckClose(s, "cierre epOut");
            return;
        }
        s.epOut = 0;
        InterlockedExchange(&s.closeDone, 0);
        s.closeStepStartMs = now ? now : 1u;
        if (s.ep0 != 0 && g_api.pCloseDefault) {
            memset(&s.closeTrb, 0, sizeof(s.closeTrb));
            s.closeTrb.endpoint      = s.ep0;
            s.closeTrb.savedEndpoint = s.ep0;
            s.closeTrb.flags         = 1;
            s.closeTrb.callback      = reinterpret_cast<u32>(OnHidCloseComplete);
            UsbdDpc_CloseEndpoint(s.device, &s.closeTrb, true);
        } else {
            InterlockedExchange(&s.closeDone, 1);
        }
        InterlockedExchange(&s.closeStage, 3);
    } else if (stage == 3) {
        const int epDec = HidClosePolicy::EvaluateEndpointCloseWait(
            InterlockedCompareExchange(&s.closeDone, 0, 0) != 0, stepElapsed, 1500u);
        if (epDec == HID_CLOSE_WAIT) return;
        if (epDec == HID_CLOSE_QUARANTINE) {
            QuarantineSlotOnStuckClose(s, "cierre ep0");
            return;
        }
        void* dev = s.device;
        s.ep0 = 0;
        s.epIn = 0;
        s.epOut = 0;
        const bool usbdRemoved = (InterlockedCompareExchange(&s.removeRequestedByUsbd, 0, 0) != 0);
        if (HidClosePolicy::CanCompleteUsbdRemove(true, true, usbdRemoved)) {
            s.device = NULL;
            if (dev && g_api.pRemoveComplete) {
                UsbdDpc_RemoveComplete(dev);
            }
            InterlockedExchange(&s.inFlight, 0);
            InterlockedExchange(&s.cancelSent, 0);
            InterlockedExchange(&s.outCancelSent, 0);
            InterlockedExchange(&s.ctrlCancelSent, 0);
            InterlockedExchange(&s.removeCompleted, 1);
            InterlockedExchange(&s.attached, 0);
            InterlockedExchange(&s.ready, 0);
            InterlockedExchange(&s.removing, 0);
            InterlockedExchange(&s.closeStage, 0);
            InterlockedExchange(&s.removeRequestedByUsbd, 0);
            InterlockedExchange(&s.used, 0);
            InterlockedIncrement(&g_generation);
        } else {
            const bool parked = (dev != NULL) && ParkDevice(dev, s.vid, s.pid, s.ifNum);
            if (parked) {
                s.device = NULL;
                if (InterlockedCompareExchange(&s.removeRequestedByUsbd, 0, 0) != 0) {
                    if (TakeParkedDevice(dev) && g_api.pRemoveComplete) {
                        UsbdDpc_RemoveComplete(dev);
                    }
                }
                InterlockedExchange(&s.inFlight, 0);
                InterlockedExchange(&s.cancelSent, 0);
                InterlockedExchange(&s.removeCompleted, 0);
                InterlockedExchange(&s.attached, 0);
                InterlockedExchange(&s.ready, 0);
                InterlockedExchange(&s.removing, 0);
                InterlockedExchange(&s.closeStage, 0);
                InterlockedExchange(&s.removeRequestedByUsbd, 0);
                InterlockedExchange(&s.used, 0);
                InterlockedIncrement(&g_generation);
            } else {
                InterlockedExchange(&s.inFlight, 0);
                InterlockedExchange(&s.cancelSent, 0);
                InterlockedExchange(&s.removeCompleted, 0);
                InterlockedExchange(&s.attached, 0);
                InterlockedExchange(&s.ready, 0);
                InterlockedExchange(&s.removing, 0);
                InterlockedExchange(&s.closeStage, 0);
            }
        }
    }
}

static void ReadPadSnapshot(HidUsbSlot& s, HidPadState& out) {
    if (!PadSnapshot_Read(&s.padSeq, &s.pad, &out)) {
        InterlockedIncrement(&g_diagSnapFails[SlotIndex(&s)]);
    }
}

static void PublishPad(volatile LONG& seq, HidPadState& dst, const HidPadState& st,
                       u8& prevGuide, volatile LONG& guide) {
    const u8 guideNow = ((st.buttons & HID_PAD_GUIDE_BIT) != 0u) ? 1u : 0u;
    if (guideNow != 0u && prevGuide == 0u) {
        InterlockedExchange(&g_guideLatched, 1);
        InterlockedExchange(&guide, 1);
    }
    prevGuide = guideNow;
    InterlockedIncrement(&seq);   // seqlock: impar mientras se escribe
    __lwsync();
    memcpy(&dst, &st, sizeof(st));
    __lwsync();
    InterlockedIncrement(&seq);
}

// Adaptador de GameCube: el puerto principal sale por el slot y los demas como fuentes
// aparte.
static void DecodeGameCubePorts(HidUsbSlot& s, const u8* data, u16 len) {
    const int self = SlotIndex(&s);
    LONG owner = InterlockedCompareExchange(&g_gcOwner, 0, 0);
    if (owner != self + 1) {
        const bool taken = owner >= 1 && owner <= HID_USB_MAX_SLOTS &&
            InterlockedCompareExchange(&g_slots[owner - 1].ready, 0, 0) != 0 &&
            g_slots[owner - 1].info.family == HID_FAMILY_GAMECUBE;
        if (!taken) {
            for (int p = 0; p < GC_PORTS; ++p) {
                InterlockedExchange(&g_gcExtra[p].leftMotor, 0);
                InterlockedExchange(&g_gcExtra[p].rightMotor, 0);
            }
            owner = self + 1;
            InterlockedExchange(&g_gcOwner, owner);
        }
    }
    const u32 before = static_cast<u32>(InterlockedCompareExchange(&s.gcReady, 0, 0));
    const u8 fresh = GcPorts_Update(s.gc, data, len);
    for (int p = 0; p < GC_PORTS; ++p) {
        if (!(fresh & (1u << p))) continue;
        const bool extra = p != s.gc.primary;
        if (extra && owner != self + 1) continue;
        const u32 index = static_cast<u32>(extra ? HID_USB_MAX_SLOTS + p : self);
        u8 d[9];
        HidPadState st;
        NativePad n;
        GcPorts_Calibrated(s.gc, p, data, d);
        Hid_DecodeGameCubePort(d, st);
        GcPorts_Native(d, s.gc.port[p].wireless != 0u, n);
        PadModes_ApplyGc(n, st);
        PadModes_Publish(XV_SRC_USB, index, n);
        TitleProfile_Chain(TPROF_USB, index, static_cast<u16>(p + 1), s.info, data, len, st);
        if (extra) {
            GcExtraPad& x = g_gcExtra[p];
            PublishPad(x.padSeq, x.pad, st, x.prevGuide, x.guideLatched);
        } else {
            PublishPad(s.padSeq, s.pad, st, s.prevGuide, s.guideLatched);
        }
    }
    const u32 ready = GcPorts_Ready(s.gc);
    if (ready == before) return;
    // Un mando retirado no deja nada pulsado.
    HidPadState off;
    memset(&off, 0, sizeof(off));
    off.hat = 0xFFu;
    off.battery = 0xFFu;
    if ((before & 1u) && !(ready & 1u)) {
        PublishPad(s.padSeq, s.pad, off, s.prevGuide, s.guideLatched);
        PadModes_Clear(XV_SRC_USB, static_cast<u32>(self));
    }
    for (int p = 0; p < GC_PORTS && owner == self + 1; ++p) {
        const u32 bit = 1u << (4 + p);
        if (!(before & bit) || (ready & bit)) continue;
        GcExtraPad& x = g_gcExtra[p];
        PublishPad(x.padSeq, x.pad, off, x.prevGuide, x.guideLatched);
        InterlockedExchange(&x.leftMotor, 0);
        InterlockedExchange(&x.rightMotor, 0);
        PadModes_Clear(XV_SRC_USB, static_cast<u32>(HID_USB_MAX_SLOTS + p));
    }
    InterlockedExchange(&s.gcReady, static_cast<LONG>(ready));
    LogInfo("[HID-USB] slot %d GameCube: puertos con mando 1=%u 2=%u 3=%u 4=%u.", self,
            static_cast<unsigned>(s.gc.port[0].present), static_cast<unsigned>(s.gc.port[1].present),
            static_cast<unsigned>(s.gc.port[2].present), static_cast<unsigned>(s.gc.port[3].present));
}

static void DecodePendingReports(HidUsbSlot& s) {
    const LONG head = InterlockedCompareExchange(&s.ringHead, 0, 0);
    LONG tail = InterlockedCompareExchange(&s.ringTail, 0, 0);
    if (head == tail) return;

    int budget = 8;
    while (tail != head && budget-- > 0) {
        const HidReport& slot = s.ring[tail & (kRingReports - 1)];
        const u8* data = slot.data;
        const u16 len = slot.len;

        if (s.info.family == HID_FAMILY_XBOX_GIP && len >= 5u && data[0] == 0x07u) {
            const u8 guideNow = (data[4] & 0x01u) ? 1u : 0u;
            HidPadState st;
            ReadPadSnapshot(s, st);
            TitleProfile_Fresh(st);
            if (guideNow != 0u) st.buttons |= HID_PAD_GUIDE_BIT;
            else                st.buttons = static_cast<u16>(st.buttons & ~HID_PAD_GUIDE_BIT);
            st.valid = 1u;
            if (guideNow != 0u && s.prevGuide == 0u) {
                InterlockedExchange(&g_guideLatched, 1);
                InterlockedExchange(&s.guideLatched, 1);
            }
            s.prevGuide = guideNow;
            InterlockedIncrement(&s.padSeq);
            __lwsync();
            memcpy(&s.pad, &st, sizeof(st));
            __lwsync();
            InterlockedIncrement(&s.padSeq);
            if ((data[1] & 0x10u) != 0u && s.epOut != 0u) {
                u8 ack[13] = {
                    0x01u, 0x20u, data[2], 0x09u, 0x00u, 0x07u, 0x20u,
                    0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
                };
                SendInterruptOut(s, ack, 13u, 150);
            }
            InterlockedIncrement(&s.reports);
            InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
            ++tail;
            InterlockedExchange(&s.ringTail, tail);
            continue;
        }

        if (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI) {
            if (s.info.family == HID_FAMILY_SWITCH_PRO && len >= 1u) {
                bool swFull = (s.switchFull != 0u);
                const int hsAct = SwitchProHandshakePolicy::OnInputReport(
                    s.switchHsState, data[0], (len >= 2u) ? data[1] : 0u, swFull);
                if (swFull) s.switchFull = 1u;
                if (hsAct != SW_HS_ACT_NONE) {
                    ExecuteSwitchProHsAction(s, hsAct, AnyLink_NowMs());
                }
            }
            const bool gcPorts = s.info.family == HID_FAMILY_GAMECUBE && GcPorts_IsReport(data, len);
            if (gcPorts) DecodeGameCubePorts(s, data, len);
            if (s.info.family == HID_FAMILY_FLYDIGI && len >= 2u) {
                if ((len >= 3u && data[0] == 0x5Au && data[1] == 0xA5u && data[2] == 0xEFu) ||
                    (len >= 4u && data[1] == 0x5Au && data[2] == 0xA5u && data[3] == 0xEFu)) {
                    s.flydigiV2 = 2u;
                } else if ((data[0] == 0x00u && data[1] == 0x14u) ||
                    (len >= 3u && data[0] == 0x04u && data[1] == 0x00u && data[2] == 0x14u)) {
                    s.flydigiV2 = 1u;
                } else if (data[0] == 0x04u && data[1] == 0xFEu) {
                    s.flydigiV2 = 0u;
                }
            }
            if (s.vid == 0x04B4u && s.pid == 0x2412u &&
                Config_GetDiagVerbose() &&
                s.flydigiDiagLines < 10u &&
                InterlockedCompareExchange(&g_flydigi2412TransitionSeen, 0, 0) == 0) {
                const u32 curRep = static_cast<u32>(InterlockedCompareExchange(&s.reports, 0, 0));
                if (curRep == 0u || (curRep % 250u) == 0u) {
                    const int slotIdx = static_cast<int>(&s - g_slots);
                    ++s.flydigiDiagLines;
                    LogInfo("[FLYDIGI-DIAG] 04B4:2412 slot=%d rep=%u len=%u hdr=%02X %02X %02X %02X (v2=%u, %u/10)",
                            slotIdx, static_cast<unsigned>(curRep + 1u), static_cast<unsigned>(len),
                            len > 0u ? data[0] : 0u, len > 1u ? data[1] : 0u,
                            len > 2u ? data[2] : 0u, len > 3u ? data[3] : 0u,
                            static_cast<unsigned>(s.flydigiV2),
                            static_cast<unsigned>(s.flydigiDiagLines));
                }
            }
            HidPadState st;
            memset(&st, 0, sizeof(st));
            if (s.info.family == HID_FAMILY_FLYDIGI && FlydigiInfo::IsReply(data, len)) {
                s.flydigiBattery = FlydigiInfo::Percent(data[11]);
            } else if (!gcPorts && Hid_DecodeGamepad(s.info, data, len, st)) {
                if (s.info.family == HID_FAMILY_SWITCH_PRO && len >= 1u &&
                    data[0] == 0x30u) {
                    s.switchFull = 1u;
                }
                if (s.info.family == HID_FAMILY_STEAM) {
                    s.steamSeenState = 1u;
                }
                const u8 knownBatt = s.info.family == HID_FAMILY_FLYDIGI && s.flydigiBattery != 0xFFu
                    ? s.flydigiBattery : Hid_ExtractKnownBattery(s.vid, s.pid, s.info, data, len);
                if (knownBatt != 0xFFu) st.battery = knownBatt;
                TitleProfile_Chain(TPROF_USB, static_cast<u32>(SlotIndex(&s)), 0u, s.info, data, len, st);
                PublishPad(s.padSeq, s.pad, st, s.prevGuide, s.guideLatched);
                InterlockedExchange(&s.battery, (knownBatt != 0xFFu) ? knownBatt : st.battery);
            } else if (s.info.family == HID_FAMILY_FLYDIGI && s.flydigiUndecodedLogged == 0u && len >= 2u) {
                s.flydigiUndecodedLogged = 1u;
                char hexBuf[64];
                int pos = 0;
                const u16 dumpLen = (len < 16u) ? len : 16u;
                for (u16 bi = 0u; bi < dumpLen && pos + 3 < static_cast<int>(sizeof(hexBuf)); ++bi) {
                    pos += _snprintf(hexBuf + pos, sizeof(hexBuf) - pos, "%02X ", static_cast<unsigned>(data[bi]));
                }
                hexBuf[sizeof(hexBuf) - 1] = '\0';
                LogInfo("[HID-USB] Flydigi %04X:%04X if=%u reporte no decodificado (len=%u): %s",
                        static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid),
                        static_cast<unsigned>(s.ifNum), static_cast<unsigned>(len), hexBuf);
            }
        }
        if (s.info.kind == HID_KIND_KEYBOARD || s.info.kind == HID_KIND_MULTI) {
            HidKeyboardState kb;
            memset(&kb, 0, sizeof(kb));
            bool kbOk = Hid_DecodeKeyboard(s.info, data, len, kb);
            if (!kbOk && s.info.kind == HID_KIND_KEYBOARD) {
                // Fallback boot SOLO para un teclado real sin descriptor util.
                // En un HID compuesto (MULTI) un reporte de 8 bytes puede ser
                // del mando, no del teclado: no se adivina.
                kbOk = Hid_DecodeKeyboardBoot(data, len, kb);
            }
            if (kbOk) {
                memcpy(&s.keyboard, &kb, sizeof(kb));
                Kbm_UpdateKeyboard(kb);
                if (s.kbmLogged == 0u && (kb.keyCount > 0u || kb.modifiers != 0u)) {
                    s.kbmLogged = 1u;
                    LogInfo("[KBM] slot %d primer teclado: mod=0x%02X cnt=%u k0=0x%02X len=%u.",
                            SlotIndex(&s), static_cast<unsigned>(kb.modifiers),
                            static_cast<unsigned>(kb.keyCount),
                            static_cast<unsigned>(kb.keys[0]), static_cast<unsigned>(len));
                }
            }
        }
        if (s.info.kind == HID_KIND_MOUSE || s.info.kind == HID_KIND_MULTI) {
            HidMouseState ms;
            memset(&ms, 0, sizeof(ms));
            bool msOk = Hid_DecodeMouse(s.info, data, len, ms);
            if (!msOk && s.info.kind == HID_KIND_MOUSE) {
                // Idem: boot de raton solo si el dispositivo es raton.
                msOk = Hid_DecodeMouseBoot(data, len, ms);
            }
            if (msOk) {
                memcpy(&s.mouse, &ms, sizeof(ms));
                Kbm_UpdateMouse(ms);
                if (s.kbmLogged == 0u && (ms.buttons != 0u || ms.deltaX != 0 || ms.deltaY != 0)) {
                    s.kbmLogged = 1u;
                    LogInfo("[KBM] slot %d primer raton: btn=0x%02X dx=%d dy=%d len=%u.",
                            SlotIndex(&s), static_cast<unsigned>(ms.buttons),
                            static_cast<int>(ms.deltaX), static_cast<int>(ms.deltaY),
                            static_cast<unsigned>(len));
                }
            }
        }

        InterlockedIncrement(&s.reports);
        InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
        ++tail;
        InterlockedExchange(&s.ringTail, tail);
    }
}

// Watchdog de rearme: re-somete el URB SOLO si se perdio el callback
// (armed=0 e inFlight=0). Un URB de interrupcion pendiente es normal: espera
// a que el mando envie su siguiente reporte, asi que no se cancela ni se
// pone el slot en cuarentena por "no reports" (eso fue un falso positivo).
static void ServiceWatchdog(HidUsbSlot& s, DWORD now) {
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) return;

    const LONG armed = InterlockedCompareExchange(&s.armed, 0, 0);
    const LONG inFlight = InterlockedCompareExchange(&s.inFlight, 0, 0);
    const LONG cbDepth = InterlockedCompareExchange(&s.cbDepth, 0, 0);
    const DWORD lastSubmit = static_cast<DWORD>(InterlockedCompareExchange(&s.lastSubmitMs, 0, 0));

    if (armed == 0 && inFlight == 0 && cbDepth == 0) {
        if ((now - lastSubmit) > 300u) {
            SubmitInterruptIn(s, false);
        }
    }
}

static void ServiceSlotNotifications(HidUsbSlot& s) {
    const int idx = SlotIndex(&s);

    if (InterlockedExchange(&g_matchLogPending, 0) != 0) {
        LogInfo("[HID-USB] match aceptado VID=0x%04X PID=0x%04X if=%u (pendiente de AddDevice).",
                static_cast<unsigned>(InterlockedCompareExchange(&g_lastMatchVid, 0, 0)),
                static_cast<unsigned>(InterlockedCompareExchange(&g_lastMatchPid, 0, 0)),
                static_cast<unsigned>(InterlockedCompareExchange(&g_lastMatchIf, 0, 0)));
    }
    if (InterlockedExchange(&g_addFailPending, 0) != 0) {
        LogError("[HID-USB] AddDevice fallo (motivo=%d VID=0x%04X PID=0x%04X).",
                 static_cast<int>(InterlockedCompareExchange(&g_addFailReason, 0, 0)),
                 static_cast<unsigned>(InterlockedCompareExchange(&g_addFailVid, 0, 0)),
                 static_cast<unsigned>(InterlockedCompareExchange(&g_addFailPid, 0, 0)));
    }

    if (InterlockedExchange(&s.pendingErrorLog, 0) != 0) {
        LogError("[HID-USB] slot %d: errores de interrupcion repetidos (ultimo 0x%08X).",
                 idx, static_cast<unsigned>(InterlockedCompareExchange(&s.lastErrorStatus, 0, 0)));
    }

    static DWORD lastPadMs = 0u;
    if (InterlockedExchange(&s.notifyConnected, 0) != 0) {
        lastPadMs = AnyLink_NowMs();
        wchar_t msg[160];
        wchar_t name[64];
        Utf8ToWideSafe(name, 64u, s.name);
        _snwprintf(msg, 159, LT(LT_HID_CONNECTED), name);
        msg[159] = L'\0';
        ShowConsoleNotification(msg);
        LogInfo("[HID-USB] slot %d conectado: %s (VID=0x%04X PID=0x%04X if=%u sub=%u proto=%u "
                "ep=0x%02X epOut=0x%02X(h=0x%08X) maxPkt=%u int=%u campos=%u reportIds=%u tipo=%s familia=%s protocolo=%s)",
                idx, s.name,
                static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid),
                static_cast<unsigned>(s.ifNum), static_cast<unsigned>(s.subClass),
                static_cast<unsigned>(s.protocol),
                static_cast<unsigned>(s.epAddr),
                static_cast<unsigned>(s.epOutAddr),
                static_cast<unsigned>(s.epOut),
                static_cast<unsigned>(s.maxPkt), static_cast<unsigned>(s.interval),
                static_cast<unsigned>(s.info.fieldCount),
                static_cast<unsigned>(s.info.hasReportIds),
                Hid_KindName(s.info.kind), Hid_FamilyName(s.info.family),
                Hid_ProtocolName(s.info.protocol));
    }

    // Un mando que cambia de modo falla una vez y vuelve bien (#38): el aviso en pantalla
    // espera 4 s y se calla si entretanto se fue o conecto.
    if (InterlockedExchange(&s.notifyFailed, 0) != 0) {
        LogError("[HID-USB] slot %d fallo: %s", idx, s.lastError);
        s.failMs = AnyLink_NowMs();
        if (s.failMs == 0u) s.failMs = 1u;
    }
    if (s.failMs != 0u && (InterlockedCompareExchange(&s.removing, 0, 0) != 0 || !s.device ||
                           (lastPadMs != 0u && static_cast<LONG>(lastPadMs - s.failMs) >= 0))) {
        s.failMs = 0u;
    }
    if (s.failMs != 0u && AnyLink_NowMs() - s.failMs >= 4000u) {
        s.failMs = 0u;
        wchar_t msg[200];
        _snwprintf(msg, 199, LT(LT_HID_FAILED), HidErrorText(s.lastError));
        msg[199] = L'\0';
        ShowConsoleNotification(msg);
    }

    if (InterlockedExchange(&s.notifyDetached, 0) != 0) {
        wchar_t msg[160];
        wchar_t name[64];
        Utf8ToWideSafe(name, 64u, s.name);
        _snwprintf(msg, 159, LT(LT_HID_DISCONNECTED), name);
        msg[159] = L'\0';
        ShowConsoleNotification(msg);
        LogInfo("[HID-USB] slot %d desconectado: %s", idx, s.name);
        if (s.vid == 0x04B4u && s.pid == 0x2412u) {
            const u32 reps = static_cast<u32>(InterlockedCompareExchange(&s.reports, 0, 0));
            InterlockedExchange(&g_flydigi2412LastDetachMs, static_cast<LONG>(AnyLink_NowMs()));
            InterlockedExchange(&g_flydigi2412LastReports, static_cast<LONG>(reps));
            InterlockedExchange(&g_flydigi2412Seen, 1);
            if (Config_GetDiagVerbose() &&
                s.flydigiDiagLines < 10u &&
                InterlockedCompareExchange(&g_flydigi2412TransitionSeen, 0, 0) == 0) {
                ++s.flydigiDiagLines;
                LogInfo("[FLYDIGI-DIAG] 04B4:2412 desconectado en slot=%d tras %u reportes (vigilando ciclo -> 045E:028E, %u/10).",
                        idx, static_cast<unsigned>(reps), static_cast<unsigned>(s.flydigiDiagLines));
            }
        }
    }

    if (InterlockedExchange(&g_slotLimitPending, 0) != 0) {
        wchar_t msg[160];
        _snwprintf(msg, 159, LT(LT_HID_SLOT_LIMIT), static_cast<unsigned>(HID_USB_MAX_SLOTS));
        msg[159] = L'\0';
        ShowConsoleNotification(msg);
        LogError("[HID-USB] limite de %d slots HID alcanzado; dispositivo no reclamado.",
                 HID_USB_MAX_SLOTS);
    }
}

// ---------------------------------------------------------------------------
// Vibracion: rumble_policy.h decide cuando y rumble_proto.h que bytes. Aqui solo
// se encola y se mira si termino; nunca se espera al mando.
// ---------------------------------------------------------------------------
static int RumbleSubmit(void* ctx, const RumbleStep& st) {
    HidUsbSlot& s = *static_cast<HidUsbSlot*>(ctx);
    if (!s.device || !g_api.pQueueAsync) return -1;
    if (st.via == RUMBLE_VIA_INT) {
        if (s.epOut == 0u) return -1;
        if (InterlockedCompareExchange(&s.outPending, 0, 0) != 0) return 0;
        return QueueInterruptOut(s, st.data, st.len) ? 1 : -1;
    }
    if (s.ep0 == 0u) return -1;
    if (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0) return 0;
    memcpy(s.ctrlData, st.data, st.len);
    return QueueControl(s, 0x21u, 0x09u, st.wValue, s.ifNum, st.len, s.ctrlData) ? 1 : -1;
}

static int RumblePoll(void* ctx, u8 via) {
    HidUsbSlot& s = *static_cast<HidUsbSlot*>(ctx);
    const bool isInt = via == RUMBLE_VIA_INT;
    if (InterlockedCompareExchange(isInt ? &s.outPending : &s.ctrlPending, 0, 0) != 0) return 0;
    return InterlockedCompareExchange(isInt ? &s.outStatus : &s.ctrlStatus, 0, 0) == 0 ? 1 : -1;
}

static void RumbleCancel(void* ctx, u8 via) {
    HidUsbSlot& s = *static_cast<HidUsbSlot*>(ctx);
    if (!g_api.pCancelAsync) return;
    UsbdDpc_CancelAsync(via == RUMBLE_VIA_INT ? &s.outTrb : &s.ctrlTrb.trb);
}

static void ServiceSlotRumble(HidUsbSlot& s, DWORD now) {
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) return;
    if (s.rumbleProto == RUMBLE_NONE) return;
    if (s.rumbleProto == RUMBLE_FLYDIGI &&
        InterlockedCompareExchange(&s.reports, 0, 0) == 0) return; // aun sin saber V1/V2
    if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) return;

    UsbRumble& q = s.rumble;
    const RumbleIo io = { &s, RumbleSubmit, RumblePoll, RumbleCancel };
    const u8 failsBefore = q.fails;
    UsbRumble::Event ev = q.Pump(io, now);
    if (ev == UsbRumble::kNothing && !q.Busy()) {
        // Primero la marca y luego los valores: si cambian en medio, queda otra marca.
        if (InterlockedExchange(&s.rumbleDirty, 0) != 0) q.want = 1u;
        RumbleBuild b;
        memset(&b, 0, sizeof(b));
        b.left   = static_cast<u16>(InterlockedCompareExchange(&s.targetLeftMotor, 0, 0) & 0xFFFF);
        b.right  = static_cast<u16>(InterlockedCompareExchange(&s.targetRightMotor, 0, 0) & 0xFFFF);
        b.player = static_cast<u8>(InterlockedCompareExchange(&s.targetPlayer, 0, 0) & 0x03);
        if (s.rumbleProto == RUMBLE_GAMECUBE) {
            // Un solo paquete para los cuatro puertos: el conjunto hace de fuerza pedida.
            const bool mine = InterlockedCompareExchange(&g_gcOwner, 0, 0) == SlotIndex(&s) + 1;
            bool on[GC_PORTS];
            for (int p = 0; p < GC_PORTS; ++p) {
                on[p] = (p == s.gc.primary) ? (b.left != 0u || b.right != 0u)
                    : (mine && (InterlockedCompareExchange(&g_gcExtra[p].leftMotor, 0, 0) != 0 ||
                                InterlockedCompareExchange(&g_gcExtra[p].rightMotor, 0, 0) != 0));
            }
            b.gcMask = GcPorts_RumbleMask(s.gc, on);
            b.left = b.gcMask;
            b.right = 0u;
        }
        if (b.left != q.left || b.right != q.right) q.want = 1u;
        if (!q.Due(now, b.left, b.right, b.player, Rumble_UsbTiming(s.rumbleProto, s.rumbleLicensed != 0u,
                                                      s.rumbleProto == RUMBLE_FLYDIGI && s.flydigiV2 == 0u))) return;
        b.proto = s.rumbleProto;
        b.hasOut = (s.epOut != 0u) ? 1u : 0u;
        b.playerChanged = (b.player != q.player) ? 1u : 0u;
        b.ps5Fw = s.ps5FwVersion;
        b.ps5V2 = s.ps5UseVibV2;
        b.flydigiV2 = s.flydigiV2;
        b.outId = s.info.outputFirstId;
        b.outBits = s.info.outputFirstBits;
        b.seq = &s.rumblePkt;
        if (!Rumble_BuildUsb(b, q.plan)) return;
        q.Start(now, b.left, b.right, b.player);
        ev = q.Pump(io, now);
    }

    if (ev == UsbRumble::kDelivered) {
        if (failsBefore != 0u) {
            LogInfo("[HID-USB] slot %d: la vibracion vuelve a llegar tras %u fallos.",
                    SlotIndex(&s), static_cast<unsigned>(failsBefore));
        } else if (s.rumbleLogged == 0u && q.maybeOn != 0u) {
            s.rumbleLogged = 1u;
            LogInfo("[HID-USB] slot %d: primera vibracion entregada (%s, formato %u).",
                    SlotIndex(&s), Hid_FamilyName(s.info.family), static_cast<unsigned>(s.rumbleProto));
        }
    } else if (ev == UsbRumble::kFailed && q.fails == 3u) {
        LogInfo("[HID-USB] slot %d: el mando no acepta la vibracion (%s, formato %u, outSt=0x%08X ctrlSt=0x%08X); se reintenta cada vez mas despacio.",
                SlotIndex(&s), Hid_FamilyName(s.info.family), static_cast<unsigned>(s.rumbleProto),
                static_cast<unsigned>(InterlockedCompareExchange(&s.outStatus, 0, 0)),
                static_cast<unsigned>(InterlockedCompareExchange(&s.ctrlStatus, 0, 0)));
    }
}

// Elige el formato de vibracion cuando ya se conoce el descriptor. A los mandos con
// licencia de PS4/PS5 se les pregunta antes que saben hacer, como hace SDL.
static void SelectSlotRumble(HidUsbSlot& s) {
    RumblePadId id;
    memset(&id, 0, sizeof(id));
    id.vid = s.vid;
    id.pid = s.pid;
    id.family = s.info.family;
    id.hasOut = (s.epOut != 0u) ? 1u : 0u;
    id.outHasId = s.info.hasReportIds;
    id.outBits = s.info.outputFirstBits;
    if (s.info.kind == HID_KIND_GAMEPAD && Hid_DetectFamily(s.vid, s.pid) == HID_FAMILY_GENERIC) {
        const u8 type = PadType_Lookup(s.vid, s.pid);
        if (type == PADT_PS4 || type == PADT_PS5) {
            id.family = HID_FAMILY_GENERIC;
            s.rumbleLicensed = 1u;
            memset(s.ctrlData, 0, 48u);
            const bool ok = CtrlTransfer(s, 0xA1u, 0x01u, 0x0303u, s.ifNum, 48u, s.ctrlData, 300);
            const u16 got = ok ? static_cast<u16>(s.ctrlTrb.trb.length) : 0u;
            id.licensedOk = Rumble_LicensedPadVibrates(type, s.vid, s.pid, s.ctrlData, got) ? 1u : 0u;
        }
    }
    s.rumbleProto = Rumble_SelectProto(id);
    LogInfo("[HID-USB] slot %d: formato de vibracion %u (salida id=%u bits=%u epOut=%u).",
            SlotIndex(&s), static_cast<unsigned>(s.rumbleProto),
            static_cast<unsigned>(s.info.outputFirstId),
            static_cast<unsigned>(s.info.outputFirstBits), static_cast<unsigned>(id.hasOut));
}

// Audio por jack DS4 por USB (experimental): envia el informe 0x11 (78 bytes)
// con un tono de 440 Hz para validar el camino en hardware. El rumble/LED va
// en los primeros bytes y el audio PCM en los bytes 4..77.
static void ServiceSlotDs4Audio(HidUsbSlot& s) {
    if (InterlockedCompareExchange(&g_ds4AudioEnabled, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return;
    if (s.info.family != HID_FAMILY_PS4) return;
    if (s.rumble.Busy()) return; // usa el mismo endpoint; la siguiente vuelta es en 10 ms

    const u8 right8 = static_cast<u8>((InterlockedCompareExchange(&s.targetRightMotor, 0, 0) >> 8) & 0xFFu);
    const u8 left8  = static_cast<u8>((InterlockedCompareExchange(&s.targetLeftMotor, 0, 0) >> 8) & 0xFFu);
    const u8 pl     = static_cast<u8>(InterlockedCompareExchange(&s.targetPlayer, 0, 0) & 0x03u);

    u8 buf[78];
    memset(buf, 0, sizeof(buf));
    buf[0] = 0x11u;
    buf[1] = 0xC0u;
    buf[2] = right8;
    buf[3] = left8;

    // Audio: si hay captura de PCM real, enrutarla (mono 48 kHz); si no, tono
    // de prueba de 440 Hz. El PCM 16-bit mono va en los bytes 4..77 del 0x11.
    short stereo[74];
    size_t got = 0u;
    if (g_audioCapture) {
        got = g_audioCapture->ReadPcmStereo16(AUDIO_READER_DS4_USB, stereo, 74u);
    }
    if (got >= 74u) {
        for (int i = 0; i < 37; ++i) {
            const int mono = (static_cast<int>(stereo[i * 2]) + static_cast<int>(stereo[i * 2 + 1])) >> 1;
            buf[4 + i * 2]     = static_cast<u8>(mono & 0xFF);
            buf[4 + i * 2 + 1] = static_cast<u8>((mono >> 8) & 0xFF);
        }
    } else {
        for (int i = 0; i < 37; ++i) {
            const u32 p = (g_ds4TonePhase + static_cast<u32>(i)) % 109u;
            const short smp = (p < 55u) ? (short)6000 : (short)-6000;
            buf[4 + i * 2]     = static_cast<u8>(smp & 0xFF);
            buf[4 + i * 2 + 1] = static_cast<u8>((smp >> 8) & 0xFF);
        }
        g_ds4TonePhase = (g_ds4TonePhase + 37u) % 109u;
    }

    if (s.epOut != 0u) {
        SendInterruptOut(s, buf, 78u, 150);
    } else {
        CtrlTransfer(s, 0x21u, 0x09u, 0x0211u, s.ifNum, 78u, buf, 250);
    }
}

static void RunPendingInit(HidUsbSlot& s) {
    if (InterlockedCompareExchange(&s.needInit, 0, 0) == 0) return;
    if (InterlockedExchange(&s.needInit, 0) == 0) return;
    if (!RunInitSequence(s)) {
        if (s.lastError[0] != '\0') {
            LogError("[HID-USB] slot %d inicializacion fallida: %s", SlotIndex(&s), s.lastError);
        }
        ReleaseSlotOnFailure(s);
    }
}

// Lectura de descriptores para el informe de dispositivo (hilo HID, dueno de EP0).
static bool ReportRead(void* ctx, u8 bmRequestType, u16 wValue, u16 wIndex,
                       u8* dmaBuf, u16 len, u16* got) {
    HidUsbSlot& s = *static_cast<HidUsbSlot*>(ctx);
    *got = 0u;
    if (!CtrlTransfer(s, bmRequestType, 0x06u, wValue, wIndex, len, dmaBuf, 500)) return false;
    const u32 n = s.ctrlTrb.trb.length;
    *got = static_cast<u16>(n < len ? n : len);
    return true;
}

static void ServiceReportRequest() {
    const LONG req = InterlockedExchange(&g_reportSlot, 0);
    if (req < 1 || req > HID_USB_MAX_SLOTS) return;
    HidUsbSlot& s = g_slots[req - 1];
    if (InterlockedCompareExchange(&s.ready, 0, 0) != 0 &&
        InterlockedCompareExchange(&s.removing, 0, 0) == 0 && s.ep0 != 0u) {
        DevReport_ReadUsbDescriptors(ReportRead, &s);
    }
    DevReport_DescriptorsDone();
}

static void ServiceSlot(HidUsbSlot& s, DWORD now) {
    ServiceSlotNotifications(s);

    if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) {
        InterlockedExchange(&s.needInit, 0);
        if (g_api.pCancelAsync) {
            if (InterlockedCompareExchange(&s.inFlight, 0, 0) != 0 &&
                InterlockedExchange(&s.cancelSent, 1) == 0) {
                UsbdDpc_CancelAsync(&s.intTrb);
            }
            if (InterlockedCompareExchange(&s.outPending, 0, 0) != 0 &&
                InterlockedExchange(&s.outCancelSent, 1) == 0) {
                UsbdDpc_CancelAsync(&s.outTrb);
            }
            if (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0 &&
                InterlockedExchange(&s.ctrlCancelSent, 1) == 0) {
                UsbdDpc_CancelAsync(&s.ctrlTrb.trb);
            }
        }
        AdvanceClose(s);
        return;
    }

    RunPendingInit(s);

    if (InterlockedCompareExchange(&s.ready, 0, 0) != 0) {
        DecodePendingReports(s);
        // Initialization and report handling can update timestamps after the
        // service loop sampled now, or block on USB transfers.
        now = AnyLink_NowMs();
        if (s.info.family == HID_FAMILY_SWITCH_PRO)
            ServiceSwitchProHandshake(s, now);
        ServiceFlydigiBattery(s, now);
        if (s.info.family == HID_FAMILY_STEAM && s.pid == 0x1142u &&
            s.steamSeenState != 0u && s.steamLizardDone == 0u &&
            (s.steamCfgMs == 0u || (now - s.steamCfgMs) >= 1000u)) {
            s.steamCfgMs = now ? now : 1u;
            if (SteamDisableLizard(s)) s.steamLizardDone = 1u;
        }
        ServiceWatchdog(s, now);
        ServiceSlotRumble(s, now);
        ServiceSlotDs4Audio(s);
    }
}

static void PurgeExpiredMatches();

static void ServiceAllSlots() {
    // La init de 057E:2009 (#55) va antes que las notificaciones: cada linea de log
    // sincrono tarda unos 16 ms y el mando no espera.
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        __try {
            HidUsbSlot& s = g_slots[i];
            if (InterlockedCompareExchange(&s.needInit, 0, 0) != 0 &&
                InterlockedCompareExchange(&s.removing, 0, 0) == 0 &&
                IsSwitchProUsbTarget(s)) {
                RunPendingInit(s);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            LogError("[HID-USB] Excepcion en slot %d: 0x%08X", i,
                     static_cast<unsigned>(GetExceptionCode()));
        }
    }
    if (InterlockedExchange(&g_loopLogPending, 0) != 0) {
        const u32 vp = static_cast<u32>(InterlockedCompareExchange(&g_loopLogVidPid, 0, 0));
        LogError("[HID-USB] bucle conectar/desconectar en %04X:%04X if=%u (%d veces en %u s sin reportes): no se reclama durante %u s.",
                 static_cast<unsigned>(vp >> 16), static_cast<unsigned>(vp & 0xFFFFu),
                 static_cast<unsigned>(InterlockedCompareExchange(&g_loopLogIf, 0, 0)),
                 HidReconnectLoopPolicy::kCycles,
                 static_cast<unsigned>(HidReconnectLoopPolicy::kWindowMs / 1000u),
                 static_cast<unsigned>(HidReconnectLoopPolicy::kBlockMs / 1000u));
    }
    ServiceReportRequest();
    const DWORD now = AnyLink_NowMs();
    PurgeExpiredMatches();
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        __try {
            ServiceSlot(g_slots[i], now);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            LogError("[HID-USB] Excepcion en slot %d: 0x%08X", i,
                     static_cast<unsigned>(GetExceptionCode()));
        }
    }
}

static void FlushMatches() {
    for (int i = 0; i < kMatchSlots; ++i) {
        InterlockedExchange(&g_matches[i].state, HID_MATCH_FREE);
    }
}

static HidMatchEntry* ClaimMatch() {
    for (int i = 0; i < kMatchSlots; ++i) {
        if (InterlockedCompareExchange(&g_matches[i].state, HID_MATCH_WRITING, HID_MATCH_FREE) == HID_MATCH_FREE) {
            g_matches[i].seq = static_cast<u32>(InterlockedIncrement(&g_matchSeq));
            g_matches[i].ms = AnyLink_NowMs();
            return &g_matches[i];
        }
    }
    return NULL;
}

static void PublishMatch(HidMatchEntry* m) {
    if (!m) return;
    InterlockedExchange(&m->state, HID_MATCH_READY);
}

static void ReleaseMatch(HidMatchEntry* m) {
    if (!m) return;
    InterlockedExchange(&m->state, HID_MATCH_FREE);
}

static void PurgeExpiredMatches() {
    const DWORD now = AnyLink_NowMs();
    for (int i = 0; i < kMatchSlots; ++i) {
        HidMatchEntry& m = g_matches[i];
        const LONG st = InterlockedCompareExchange(&m.state, 0, 0);
        if (st == HID_MATCH_READY && (now - m.ms) > 3000u) {
            ReleaseMatch(&m);
        } else if (st == HID_MATCH_WRITING && (now - m.ms) > 1000u) {
            ReleaseMatch(&m);
        }
    }
}

static bool HasFreshMatch(u16 vid, u16 pid, u8 ifNum) {
    const DWORD now = AnyLink_NowMs();
    for (int i = 0; i < kMatchSlots; ++i) {
        HidMatchEntry& m = g_matches[i];
        if (InterlockedCompareExchange(&m.state, 0, 0) != HID_MATCH_READY) continue;
        if (m.vid == vid && m.pid == pid && m.ifNum == ifNum && (now - m.ms) < 2000u) {
            return true;
        }
    }
    return false;
}

static HidMatchEntry* TakeMatchFor(u16 vid, u16 pid) {
    HidMatchEntry* best = NULL;
    HidMatchEntry* any = NULL;
    const DWORD now = AnyLink_NowMs();
    for (int i = 0; i < kMatchSlots; ++i) {
        HidMatchEntry& m = g_matches[i];
        if (InterlockedCompareExchange(&m.state, 0, 0) != HID_MATCH_READY) continue;
        if (now - m.ms > 3000u) {
            ReleaseMatch(&m);
            continue;
        }
        if (!any || m.seq < any->seq) any = &m;
        if (m.vid == vid && m.pid == pid) {
            if (!best || m.seq < best->seq) best = &m;
        }
    }
    HidMatchEntry* pick = best ? best : ((vid == 0u && pid == 0u) ? any : NULL);
    if (!pick) return NULL;
    if (InterlockedCompareExchange(&pick->state, HID_MATCH_TAKEN, HID_MATCH_READY) == HID_MATCH_READY) {
        return pick;
    }
    return NULL;
}

static int BusySlotCount() {
    int n = 0;
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].used, 0, 0) != 0) ++n;
    }
    return n;
}

static int PendingMatchCount() {
    int n = 0;
    for (int i = 0; i < kMatchSlots; ++i) {
        if (InterlockedCompareExchange(&g_matches[i].state, 0, 0) != HID_MATCH_FREE) ++n;
    }
    return n;
}

static int GamepadSlotCount() {
    int n = 0;
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        const HidUsbSlot& s = g_slots[i];
        if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.used), 0, 0) == 0) continue;
        if (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI) ++n;
    }
    return n;
}

static HidUsbSlot* FindSlotByDevice(void* device) {
    if (!device) return NULL;
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        if (g_slots[i].device == device) return &g_slots[i];
    }
    return NULL;
}

static void FillStatus(HidUsbSlot& s, HidUsbStatus& out) {
    memset(&out, 0, sizeof(out));
    out.attached = static_cast<u8>(InterlockedCompareExchange(&s.attached, 0, 0) ? 1 : 0);
    out.ready = static_cast<u8>(InterlockedCompareExchange(&s.ready, 0, 0) ? 1 : 0);
    out.kind = s.info.kind;
    out.brand = s.info.brand;
    out.model = s.info.model;
    out.hidProtocol = s.info.protocol;
    out.transport = 1; // HID por USB
    out.ifNum = s.ifNum;
    out.protocol = s.protocol;
    out.epAddr = s.epAddr;
    out.interval = s.interval;
    out.index = static_cast<u8>(SlotIndex(&s));
    out.vid = s.vid;
    out.pid = s.pid;
    out.maxPacket = s.maxPkt;
    out.reportLen = s.info.inputMaxBits ? static_cast<u16>((s.info.inputMaxBits + 7) / 8) : 0;
    out.reports = static_cast<u32>(InterlockedCompareExchange(&s.reports, 0, 0));
    out.dropped = static_cast<u32>(InterlockedCompareExchange(&s.dropped, 0, 0));
    out.lastReportMs = static_cast<u32>(InterlockedCompareExchange(&s.lastReportMs, 0, 0));
    const LONG b = InterlockedCompareExchange(&s.battery, 0, 0);
    out.battery = (b < 0 || b > 100) ? 0xFF : static_cast<u8>(b);
    ReadPadSnapshot(s, out.pad);
    memcpy(&out.keyboard, &s.keyboard, sizeof(out.keyboard));
    memcpy(&out.mouse, &s.mouse, sizeof(out.mouse));
    _snprintf(out.name, sizeof(out.name) - 1, "%s", s.name);
    out.name[sizeof(out.name) - 1] = '\0';
    _snprintf(out.lastError, sizeof(out.lastError) - 1, "%s", s.lastError);
    out.lastError[sizeof(out.lastError) - 1] = '\0';

    int count = 0;
    int pads = 0;
    u8 mask = 0;
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].attached, 0, 0) != 0) {
            ++count;
            mask |= static_cast<u8>(1u << i);
            if (g_slots[i].info.kind == HID_KIND_GAMEPAD || g_slots[i].info.kind == HID_KIND_MULTI) {
                ++pads;
            }
        }
    }
    out.count = static_cast<u8>(count);
    out.gamepadCount = static_cast<u8>(pads);
    out.slotMask = mask;
}

static void HidWorkerLoop() {
    DWORD lastLog = 0;
    while (InterlockedCompareExchange(&g_workerRunning, 0, 0) != 0 &&
           InterlockedCompareExchange(&g_shuttingDown, 0, 0) == 0) {
        Health_Beat(HT_HID, "bucle");
        __try {
            ServiceAllSlots();

            // Log de telemetria cada 15 s si hay algun dispositivo.
            const DWORD now = AnyLink_NowMs();
            if (now - lastLog > 15000u) {
                lastLog = now;
                for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
                    HidUsbSlot& s = g_slots[i];
                    if (InterlockedCompareExchange(&s.attached, 0, 0) == 0) continue;
                    LogInfo("[HID-USB] slot %d %s reports=%u dropped=%u battery=%d ready=%d "
                            "armed=%d inFlight=%d errors=%d ep=0x%08X",
                            i, s.name,
                            static_cast<unsigned>(InterlockedCompareExchange(&s.reports, 0, 0)),
                            static_cast<unsigned>(InterlockedCompareExchange(&s.dropped, 0, 0)),
                            static_cast<int>(InterlockedCompareExchange(&s.battery, 0, 0)),
                            static_cast<int>(InterlockedCompareExchange(&s.ready, 0, 0)),
                            static_cast<int>(InterlockedCompareExchange(&s.armed, 0, 0)),
                            static_cast<int>(InterlockedCompareExchange(&s.inFlight, 0, 0)),
                            static_cast<int>(InterlockedCompareExchange(&s.errors, 0, 0)),
                            static_cast<unsigned>(s.epIn));
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            LogError("[HID-USB] Excepcion en worker: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        }
        if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
            LONGLONG timeout = -100000LL; // 10 ms
            KeWaitForSingleObject(&g_hidWakeEvent, 0u, 0u, FALSE, &timeout);
        } else {
            Sleep(10);
        }
    }
    Health_Stop(HT_HID);
    InterlockedExchange(&g_workerRunning, 0);
}

static DWORD WINAPI HidWorkerProc(LPVOID /*param*/) {
    HidWorkerLoop();
    return 0;
}

} // namespace

bool HidUsb_Initialize() {
    if (InterlockedCompareExchange(&g_initialized, 1, 0) != 0) return true;

    __try {
        memset(g_slots, 0, sizeof(g_slots));
        memset(g_matches, 0, sizeof(g_matches));
        memset(const_cast<LONG*>(g_parkedDevices), 0, sizeof(g_parkedDevices));
        memset(&g_loopTable, 0, sizeof(g_loopTable));
        memset(g_audioNotes, 0, sizeof(g_audioNotes));
        memset(&g_api, 0, sizeof(g_api));
        g_audioNoteIdx = 0;
        g_initialized = 1;
        // Respetar la configuracion desde el primer match: si la captura esta
        // activada, un mando presente en el arranque debe reclamarse durante
        // la enumeracion (antes solo se activaba despues y habia que
        // desconectarlo/reconectarlo). Si esta desactivada, nunca se reclama.
        g_enabled = g_wantEnabled;
        g_genericMode = g_wantGeneric;
        g_keyboardMouse = g_wantKbm &&
            (InterlockedCompareExchange(&g_preserveNativeMouse, 0, 0) == 0);
        g_generation = 0;
        g_slotLimitPending = 0;

        g_api.pGetDevDesc  = reinterpret_cast<FnGetDeviceDescriptor>(ResolveModuleExport("xboxkrnl.exe", 759u));
        g_api.pAddComplete = reinterpret_cast<FnAddComplete>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_ADD_DEVICE_COMPLETE));
        g_api.pOpenDefault = reinterpret_cast<FnOpenDefaultEndpoint>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_OPEN_DEFAULT_ENDPOINT));
        g_api.pOpenEndpoint= reinterpret_cast<FnOpenEndpoint>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_OPEN_ENDPOINT));
        g_api.pQueueAsync  = reinterpret_cast<FnQueueAsync>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_ASYNC_TRANSFER));
        g_api.pCloseDefault= reinterpret_cast<FnCloseDefault>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_CLOSE_DEFAULT_EP));
        g_api.pCloseEndpoint=reinterpret_cast<FnCloseEndpoint>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_CLOSE_ENDPOINT));
        g_api.pRemoveComplete=reinterpret_cast<FnRemoveComplete>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REMOVE_DEVICE_COMPLETE));
        g_api.pCancelAsync = reinterpret_cast<FnCancelAsync>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_CANCEL_ASYNC_TRANSFER));

        if (!g_api.pAddComplete || !g_api.pOpenDefault || !g_api.pOpenEndpoint || !g_api.pQueueAsync ||
            !g_api.pCloseDefault || !g_api.pCloseEndpoint || !g_api.pRemoveComplete || !g_api.pCancelAsync) {
            LogError("[HID-USB] Faltan exports USBD; HID USB deshabilitado.");
            return false;
        }

        if (InterlockedCompareExchange(&g_hidWakeReady, 1, 0) == 0) {
            KeInitializeEvent(&g_hidWakeEvent, 1u /* SynchronizationEvent */, FALSE);
            KeInitializeEvent(&g_hidCtrlEvent, 1u /* SynchronizationEvent */, FALSE);
            KeInitializeEvent(&g_hidOutEvent,  1u /* SynchronizationEvent */, FALSE);
            __lwsync();
            InterlockedExchange(&g_hidWakeReady, 2);
        }
        InterlockedExchange(&g_workerRunning, 1);
        DWORD tid = 0;
        ExCreateThread(
            &g_workerThread,
            0x10000,
            &tid,
            (PVOID)XapiThreadStartup,
            HidWorkerProc,
            NULL,
            0x02
        );
        if (g_workerThread) {
            XSetThreadProcessor(g_workerThread, 3);
            ResumeThread(g_workerThread);
        } else {
            LogError("[HID-USB] No se pudo crear el hilo HID; se usara el bucle principal.");
        }

        LogInfo("[HID-USB] Modulo HID USB listo: %d slots, mismo driver USBD (sin segundo registro). Captura %s.",
                HID_USB_MAX_SLOTS,
                (InterlockedCompareExchange(&g_enabled, 0, 0) != 0) ? "ACTIVADA" : "DESACTIVADA");
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[HID-USB] Excepcion al inicializar: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

void HidUsb_Shutdown() {
    __try {
        // Xv_Shutdown ya pidio parar los motores: un momento para que llegue.
        for (int w = 0; w < 15 && g_workerThread != NULL; ++w) {
            bool owed = false;
            for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
                HidUsbSlot& s = g_slots[i];
                if (InterlockedCompareExchange(&s.ready, 0, 0) != 0 && s.rumble.OwesStop()) owed = true;
            }
            if (!owed) break;
            Sleep(10);
        }
        InterlockedExchange(&g_shuttingDown, 1);
        InterlockedExchange(&g_workerRunning, 0);
        if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
            KeSetEvent(&g_hidWakeEvent, 0, FALSE);
            KeSetEvent(&g_hidCtrlEvent, 0, FALSE);
            KeSetEvent(&g_hidOutEvent,  0, FALSE);
        }
        // Esperar a que el hilo HID termine completamente ANTES de tocar closeStage/TRBs.
        if (g_workerThread) {
            WaitForSingleObject(g_workerThread, 2000);
            CloseHandle(g_workerThread);
            g_workerThread = NULL;
        }
        for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
            HidUsbSlot& s = g_slots[i];
            if (s.device == NULL) continue;
            InterlockedExchange(&s.needInit, 0);
            InterlockedExchange(&s.removing, 1);
            InterlockedExchange(&s.ready, 0);
            for (int w = 0; w < 30 && s.device != NULL; ++w) {
                if (g_api.pCancelAsync && InterlockedCompareExchange(&s.inFlight, 0, 0) != 0) {
                    UsbdDpc_CancelAsync(&s.intTrb);
                }
                // La vibracion se manda sin esperar: puede quedar algo en vuelo.
                if (InterlockedCompareExchange(&s.outPending, 0, 0) != 0 &&
                    InterlockedExchange(&s.outCancelSent, 1) == 0) {
                    UsbdDpc_CancelAsync(&s.outTrb);
                }
                if (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0 &&
                    InterlockedExchange(&s.ctrlCancelSent, 1) == 0) {
                    UsbdDpc_CancelAsync(&s.ctrlTrb.trb);
                }
                AdvanceClose(s);
                Sleep(10);
            }
            if (s.device != NULL) {
                if (InterlockedCompareExchange(&s.removeRequestedByUsbd, 0, 0) != 0) {
                    void* dev = s.device;
                    s.device = NULL;
                    if (g_api.pRemoveComplete) {
                        UsbdDpc_RemoveComplete(dev);
                    }
                } else if (ParkDevice(s.device, s.vid, s.pid, s.ifNum)) {
                    s.device = NULL;
                }
            }
        }
        FlushMatches();
        InterlockedExchange(&g_initialized, 0);
        InterlockedExchange(&g_shuttingDown, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar en shutdown.
    }
}

void HidUsb_TickPassive() {
    __try {
        // Si no se pudo crear el hilo HID, todo el trabajo se hace aqui.
        if (g_workerThread == NULL) {
            ServiceAllSlots();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[HID-USB] Excepcion en TickPassive: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
}

bool HidUsb_MatchInterface(const u8* ifDesc, const void* devDesc) {
    __try {
        if (!ifDesc || !devDesc) return false;
        if (!IsMemoryAddressValid(ifDesc) || !IsMemoryAddressValid(devDesc)) return false;
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) return false;

        if (ifDesc[0] < 9u || ifDesc[1] != 0x04u) return false;
        if (ifDesc[3] != 0u) return false;             // Alternate Setting 0

        const UsbDeviceDescriptor* dd = reinterpret_cast<const UsbDeviceDescriptor*>(devDesc);
        if (dd->bLength < sizeof(UsbDeviceDescriptor)) return false;

        const u16 vid = ReadLe16(reinterpret_cast<const u8*>(&dd->idVendor));
        const u16 pid = ReadLe16(reinterpret_cast<const u8*>(&dd->idProduct));

        // La captura HID (g_enabled) controla si se reclama el dispositivo.
        // Con la configuracion por defecto (hid_enabled=1) los mandos conocidos
        // se reclaman; si el usuario la desactiva, se dejan al driver nativo.
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) return false;
        const bool kbmAllowed =
            (InterlockedCompareExchange(&g_keyboardMouse, 0, 0) != 0) &&
            (InterlockedCompareExchange(&g_preserveNativeMouse, 0, 0) == 0);

        const bool isXinput = (ifDesc[5] == 0xFFu && ifDesc[6] == 0x5Du && ifDesc[7] == 0x01u);
        const bool isGip    = false; // Handled exclusively by AmpJack GIP driver
        const bool isXid    = (ifDesc[5] == 0x58u && ifDesc[6] == 0x42u);

        if (!UsbFilter_ShouldClaim(
                vid, pid, dd->bDeviceClass,
                ifDesc[5], ifDesc[6], ifDesc[7], ifDesc[2],
                InterlockedCompareExchange(&g_genericMode, 0, 0) != 0,
                kbmAllowed,
                IsNotedAudioDevice(vid, pid),
                Compat_IsUsbdSecPatchActive())) {
            return false;
        }

        // Frenado por bucle conectar/desconectar (#55): no abrir slots.
        if (HidReconnectLoopPolicy::IsBlocked(g_loopTable, vid, pid, ifDesc[2], AnyLink_NowMs())) {
            return false;
        }

        // USBD puede consultar la misma interfaz varias veces antes de
        // AddDevice; no duplicar la entrada pendiente.
        if (HasFreshMatch(vid, pid, ifDesc[2])) return true;

        const u8 sub = ifDesc[6];
        const u8 proto = ifDesc[7];
        if (!isXinput && !isGip && !isXid) {
            const bool isKbm = ((sub == 0x01u || sub == 0x00u) && (proto == 0x01u || proto == 0x02u));
            if (isKbm) {
                if (!kbmAllowed) return false;
            } else {
                const bool known = IsKnownGamepadVid(vid) || UsbFilter_IsRaphnetWii(vid, pid);
                if (!known && InterlockedCompareExchange(&g_genericMode, 0, 0) == 0) return false;
                if (sub != 0x00u && sub != 0x01u) {
                    if (InterlockedCompareExchange(&g_genericMode, 0, 0) == 0) return false;
                }
            }
        }

        // Limite de slots: dongle + mando por cable + teclado/raton. Si esta
        // lleno se deja el dispositivo al driver nativo y se avisa (nunca se
        // bloquea el bus ni se expulsa a otro mando).
        PurgeExpiredMatches();
        if ((BusySlotCount() + PendingMatchCount()) >= HID_USB_MAX_SLOTS) {
            InterlockedExchange(&g_slotLimitPending, 1);
            return false;
        }

        HidMatchEntry* m = ClaimMatch();
        if (!m) {
            InterlockedExchange(&g_slotLimitPending, 1);
            return false;
        }
        m->vid = vid;
        m->pid = pid;
        m->ifNum = ifDesc[2];
        m->sub = sub;
        m->proto = proto;
        m->devClass = dd->bDeviceClass;
        m->isXinput = isXinput ? 1u : 0u;
        m->isGip = isGip ? 1u : 0u;
        m->isXid = isXid ? 1u : 0u;
        PublishMatch(m);
        InterlockedExchange(&g_lastMatchVid, vid);
        InterlockedExchange(&g_lastMatchPid, pid);
        InterlockedExchange(&g_lastMatchIf, ifDesc[2]);
        InterlockedExchange(&g_matchLogPending, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void HidUsb_NoteAudioDevice(u16 vid, u16 pid) {
    if (vid == 0u || IsDualShockAudioAllowed(vid, pid)) return;
    for (int i = 0; i < kAudioNoteSlots; ++i) {
        if (g_audioNotes[i].vid == vid && g_audioNotes[i].pid == pid) return;
    }
    const LONG idx = InterlockedIncrement(&g_audioNoteIdx) & (kAudioNoteSlots - 1);
    g_audioNotes[idx].vid = vid;
    g_audioNotes[idx].pid = pid;
}

bool HidUsb_HasPendingMatch(u16 vid, u16 pid) {
    return HidUsb_HasPendingMatchEx(vid, pid, NULL, NULL);
}

bool HidUsb_HasPendingMatchEx(u16 vid, u16 pid, bool* outAllowComposite, bool* outIsHidOrXid) {
    if (outAllowComposite) *outAllowComposite = false;
    if (outIsHidOrXid) *outIsHidOrXid = false;
    const DWORD now = AnyLink_NowMs();
    for (int i = 0; i < kMatchSlots; ++i) {
        HidMatchEntry& m = g_matches[i];
        if (InterlockedCompareExchange(&m.state, 0, 0) != HID_MATCH_READY) continue;
        if ((now - m.ms) > 3000u) continue;
        if ((vid == 0u && pid == 0u) || (m.vid == vid && m.pid == pid)) {
            if (outAllowComposite) {
                *outAllowComposite = (m.isXinput != 0u || m.isGip != 0u || m.devClass == 0xEFu);
            }
            if (outIsHidOrXid) {
                *outIsHidOrXid = (m.isXid != 0u || (m.isXinput == 0u && m.isGip == 0u));
            }
            return true;
        }
    }
    return false;
}

void HidUsb_DiscardPendingMatch(u16 vid, u16 pid) {
    for (int i = 0; i < kMatchSlots; ++i) {
        HidMatchEntry& m = g_matches[i];
        if (InterlockedCompareExchange(&m.state, 0, 0) != HID_MATCH_READY) continue;
        if (m.vid == vid && m.pid == pid) {
            InterlockedCompareExchange(&m.state, HID_MATCH_FREE, HID_MATCH_READY);
        }
    }
}

void HidUsb_AddDevice(void* device) {
    HidUsbSlot* slot = NULL;
    HidMatchEntry* match = NULL;
    u16 vid = 0;
    u16 pid = 0;
    __try {
        if (!device || !g_api.pAddComplete) return;

        // Reservar el primer slot libre (sin tocar I/O en el callback).
        for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
            if (InterlockedCompareExchange(&g_slots[i].used, 1, 0) == 0) {
                slot = &g_slots[i];
                break;
            }
        }
        if (!slot) {
            InterlockedExchange(&g_addFailReason, 1);
            InterlockedExchange(&g_addFailPending, 1);
            g_api.pAddComplete(device, STATUS_UNSUCCESSFUL);
            return;
        }

        const UsbDeviceDescriptor* dd = NULL;
        if (g_api.pGetDevDesc) {
            dd = g_api.pGetDevDesc(device);
        }
        if (dd && IsMemoryAddressValid(dd) && dd->bLength >= sizeof(UsbDeviceDescriptor)) {
            vid = ReadLe16(reinterpret_cast<const u8*>(&dd->idVendor));
            pid = ReadLe16(reinterpret_cast<const u8*>(&dd->idProduct));
            const u8 cls = dd->bDeviceClass;
            bool allowComp = false;
            bool isHidOrXid = false;
            const bool hasMatch = HidUsb_HasPendingMatchEx(vid, pid, &allowComp, &isHidOrXid);
            if ((vid == 0x045Eu && !Hid_IsKnownGipController(vid, pid) &&
                 !Hid_IsXbox360HidPad(vid, pid) && (!hasMatch || !isHidOrXid)) ||
                cls == 0x08u || cls == 0x09u ||
                cls == 0x01u || (cls == 0xEFu && !allowComp) || cls == 0xE0u) {
                InterlockedExchange(&slot->used, 0);
                HidUsb_DiscardPendingMatch(vid, pid);
                InterlockedExchange(&g_addFailVid, vid);
                InterlockedExchange(&g_addFailPid, pid);
                InterlockedExchange(&g_addFailReason, 4);
                InterlockedExchange(&g_addFailPending, 1);
                g_api.pAddComplete(device, STATUS_UNSUCCESSFUL);
                return;
            }
        }

        match = TakeMatchFor(vid, pid);
        if (!match) {
            InterlockedExchange(&slot->used, 0);
            InterlockedExchange(&g_addFailVid, vid);
            InterlockedExchange(&g_addFailPid, pid);
            InterlockedExchange(&g_addFailReason, 2);
            InterlockedExchange(&g_addFailPending, 1);
            g_api.pAddComplete(device, STATUS_UNSUCCESSFUL);
            return;
        }

        InterlockedExchange(&slot->attached, 0);
        InterlockedExchange(&slot->ready, 0);
        InterlockedExchange(&slot->needInit, 0);
        InterlockedExchange(&slot->removing, 0);
        InterlockedExchange(&slot->removeRequestedByUsbd, 0);
        InterlockedExchange(&slot->removeCompleted, 0);
        InterlockedExchange(&slot->armed, 0);
        InterlockedExchange(&slot->inFlight, 0);
        InterlockedExchange(&slot->cancelSent, 0);
        InterlockedExchange(&slot->outCancelSent, 0);
        InterlockedExchange(&slot->ctrlCancelSent, 0);
        InterlockedExchange(&slot->closeStage, 0);
        InterlockedExchange(&slot->closeDone, 0);
        InterlockedExchange(&slot->closeBusy, 0);
        InterlockedExchange(&slot->closeQuarantined, 0);
        InterlockedExchange(&slot->ctrlPending, 0);
        InterlockedExchange(&slot->ctrlStatus, 0);
        InterlockedExchange(&slot->outPending, 0);
        InterlockedExchange(&slot->outStatus, 0);
        InterlockedExchange(&slot->reports, 0);
        InterlockedExchange(&slot->dropped, 0);
        InterlockedExchange(&slot->errors, 0);
        InterlockedExchange(&slot->lastReportMs, 0);
        InterlockedExchange(&slot->lastSubmitMs, 0);
        InterlockedExchange(&slot->battery, 0xFF);
        InterlockedExchange(&slot->padSeq, 0);
        InterlockedExchange(&slot->notifyConnected, 0);
        InterlockedExchange(&slot->notifyFailed, 0);
        slot->failMs = 0u;
        InterlockedExchange(&slot->notifyDetached, 0);
        InterlockedExchange(&slot->pendingErrorLog, 0);
        InterlockedExchange(&slot->lastErrorStatus, 0);
        InterlockedExchange(&slot->ringHead, 0);
        InterlockedExchange(&slot->ringTail, 0);
        memset(&slot->ctrlTrb, 0, sizeof(slot->ctrlTrb));
        memset(&slot->intTrb, 0, sizeof(slot->intTrb));
        memset(&slot->outTrb, 0, sizeof(slot->outTrb));
        memset(&slot->closeTrb, 0, sizeof(slot->closeTrb));
        memset(slot->lastError, 0, sizeof(slot->lastError));
        memset(slot->name, 0, sizeof(slot->name));
        memset(&slot->info, 0, sizeof(slot->info));
        memset(&slot->pad, 0, sizeof(slot->pad));
        memset(&slot->keyboard, 0, sizeof(slot->keyboard));
        memset(&slot->mouse, 0, sizeof(slot->mouse));
        slot->ep0 = 0;
        slot->epIn = 0;
        slot->epOut = 0;
        slot->closeStartMs = 0;
        slot->closeStepStartMs = 0;
        slot->epAddr = 0;
        slot->epOutAddr = 0;
        slot->epOutInterval = 4;
        slot->epOutMaxPkt = 64;
        slot->ifNum = match->ifNum;
        slot->subClass = match->sub;
        slot->protocol = match->proto;
        slot->vid = vid ? vid : match->vid;
        slot->pid = pid ? pid : match->pid;
        slot->isXinput = match->isXinput;
        slot->isGip = match->isGip;
        slot->isXid = match->isXid;
        slot->gipSeq = 0u;
        slot->prevGuide = 0u;
        slot->rumblePkt = 0u;
        slot->rumbleProto = RUMBLE_NONE;
        slot->rumbleLicensed = 0u;
        GcPorts_Reset(slot->gc);
        InterlockedCompareExchange(&g_gcOwner, 0, SlotIndex(slot) + 1);
        InterlockedExchange(&slot->gcReady, 0);
        slot->rumble.Reset();
        slot->ps5UseVibV2 = 0u;
        slot->rumbleLogged = 0u;
        slot->kbmLogged = 0u;
        slot->switchFull = 0u;
        slot->switchCounter = 0u;
        slot->switchHsState = SW_HS_IDLE;
        slot->switchFullRetries = 0u;
        slot->switchRetryMs = 0u;
        slot->switchHsMs = 0u;
        slot->steamSeenState = 0u;
        slot->steamLizardDone = 0u;
        slot->flydigiV2 = 0u;
        slot->flydigiDiagLines = 0u;
        slot->flydigiUndecodedLogged = 0u;
        slot->flydigiBattery = 0xFFu;
        slot->flydigiAskMs = 0u;
        if (slot->vid == 0x04B4u && slot->pid == 0x2412u) {
            InterlockedExchange(&g_flydigi2412TransitionSeen, 0);
        }
        slot->steamCfgMs = 0u;
        slot->ps5FwVersion = 0u;
        InterlockedExchange(&slot->guideLatched, 0);
        InterlockedExchange(&slot->targetLeftMotor, 0);
        InterlockedExchange(&slot->targetRightMotor, 0);
        InterlockedExchange(&slot->targetPlayer, 0);
        InterlockedExchange(&slot->rumbleDirty, 0);
        slot->addMs = AnyLink_NowMs();
        InterlockedIncrement(&g_diagAttaches[SlotIndex(slot)]);
        slot->maxPkt = kMaxPkt;
        slot->interval = 4;
        slot->reportDescLen = 0;
        slot->device = device;
        ReleaseMatch(match);
        match = NULL;

        // NO se hace I/O aqui: AddDevice corre a DISPATCH_LEVEL. El endpoint de
        // control (USBD_OpenDefaultEndpoint) se abre en RunInitSequence (hilo
        // pasivo). Si falla, ReleaseSlotOnFailure limpia el slot.
        InterlockedExchange(&slot->attached, 1);
        InterlockedExchange(&slot->needInit, 1);
        g_api.pAddComplete(device, STATUS_SUCCESS);
        if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
            KeSetEvent(&g_hidWakeEvent, 0, FALSE);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ReleaseMatch(match);
        if (slot) {
            slot->device = NULL;
            InterlockedExchange(&slot->used, 0);
        }
        InterlockedExchange(&g_addFailVid, vid);
        InterlockedExchange(&g_addFailPid, pid);
        InterlockedExchange(&g_addFailReason, 4);
        InterlockedExchange(&g_addFailPending, 1);
        if (g_api.pAddComplete) {
            g_api.pAddComplete(device, STATUS_UNSUCCESSFUL);
        }
    }
}

// Contexto DPC: solo memoria; la linea de log la escribe el hilo.
static void NoteDetachForLoop(u16 vid, u16 pid, u8 ifNum, void* node, u32 reports) {
    if (vid == 0x057Eu && pid == 0x2009u) {
        if (reports != 0u) InterlockedExchange(&g_switchEmptyDetach, 0);
        else InterlockedIncrement(&g_switchEmptyDetach);
    }
    if (HidReconnectLoopPolicy::OnDetach(g_loopTable, vid, pid, ifNum,
                                         reinterpret_cast<u32>(node), reports, AnyLink_NowMs())) {
        InterlockedExchange(&g_loopLogVidPid, static_cast<LONG>((static_cast<u32>(vid) << 16) | pid));
        InterlockedExchange(&g_loopLogIf, ifNum);
        InterlockedExchange(&g_loopLogPending, 1);
    }
}

bool HidUsb_IsLoopBlocked(u16 vid, u16 pid) {
    return HidReconnectLoopPolicy::IsBlockedVidPid(g_loopTable, vid, pid, AnyLink_NowMs());
}

void HidUsb_RequestDescriptors(u32 index) {
    InterlockedExchange(&g_reportSlot, static_cast<LONG>(index) + 1);
}

void HidUsb_GetDiagCounters(u32 index, u32& outAttaches, u32& outDropped,
                            u32& outErrors, u32& outSnapshotFails) {
    outAttaches = outDropped = outErrors = outSnapshotFails = 0u;
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return;
    HidUsbSlot& s = g_slots[index];
    outAttaches = static_cast<u32>(InterlockedCompareExchange(&g_diagAttaches[index], 0, 0));
    outDropped = static_cast<u32>(InterlockedCompareExchange(&s.dropped, 0, 0));
    outErrors = static_cast<u32>(InterlockedCompareExchange(&s.errors, 0, 0));
    outSnapshotFails = static_cast<u32>(InterlockedCompareExchange(&g_diagSnapFails[index], 0, 0));
}

void HidUsb_RemoveDevice(void* device) {
    __try {
        HidUsbSlot* slot = FindSlotByDevice(device);
        if (slot) {
            if (InterlockedExchange(&slot->removeRequestedByUsbd, 1) == 0) {
                NoteDetachForLoop(slot->vid, slot->pid, slot->ifNum, device,
                                  static_cast<u32>(InterlockedCompareExchange(&slot->reports, 0, 0)));
            }
            if (InterlockedCompareExchange(&slot->removing, 0, 0) != 0) {
                if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
                    KeSetEvent(&g_hidWakeEvent, 0, FALSE);
                }
                return;
            }
            const DWORD remNow = AnyLink_NowMs();
            slot->closeStartMs = remNow ? remNow : 1u;
            slot->closeStepStartMs = slot->closeStartMs;
            InterlockedExchange(&slot->needInit, 0);
            InterlockedExchange(&slot->ready, 0);
            InterlockedExchange(&slot->cancelSent, 0);
            InterlockedExchange(&slot->outCancelSent, 0);
            InterlockedExchange(&slot->ctrlCancelSent, 0);
            InterlockedExchange(&slot->closeStage, 0);
            InterlockedExchange(&slot->closeDone, 0);
            InterlockedExchange(&slot->removing, 1);
            if (InterlockedCompareExchange(&slot->attached, 0, 0) != 0) {
                InterlockedExchange(&slot->notifyDetached, 1);
            }
            if (g_api.pCancelAsync) {
                if (InterlockedCompareExchange(&slot->inFlight, 0, 0) != 0 &&
                    InterlockedExchange(&slot->cancelSent, 1) == 0) {
                    g_api.pCancelAsync(&slot->intTrb);
                }
                if (InterlockedCompareExchange(&slot->outPending, 0, 0) != 0 &&
                    InterlockedExchange(&slot->outCancelSent, 1) == 0) {
                    g_api.pCancelAsync(&slot->outTrb);
                }
                if (InterlockedCompareExchange(&slot->ctrlPending, 0, 0) != 0 &&
                    InterlockedExchange(&slot->ctrlCancelSent, 1) == 0) {
                    g_api.pCancelAsync(&slot->ctrlTrb.trb);
                }
            }
            InterlockedIncrement(&g_generation);
            if (InterlockedCompareExchange(&g_hidWakeReady, 0, 0) == 2) {
                KeSetEvent(&g_hidWakeEvent, 0, FALSE);
                if (InterlockedCompareExchange(&g_hidCtrlWait, 0, 0) != 0) {
                    KeSetEvent(&g_hidCtrlEvent, 0, FALSE);
                }
                if (InterlockedCompareExchange(&g_hidOutWait, 0, 0) != 0) {
                    KeSetEvent(&g_hidOutEvent, 0, FALSE);
                }
            }
            return;
        }
        HidParkedInfo parked;
        if (TakeParkedDevice(device, &parked)) {
            NoteDetachForLoop(static_cast<u16>(parked.vidPid >> 16),
                              static_cast<u16>(parked.vidPid & 0xFFFFu), parked.ifNum, device, 0u);
            if (g_api.pRemoveComplete) {
                g_api.pRemoveComplete(device);
            }
            return;
        }
        if (device && g_api.pRemoveComplete) {
            g_api.pRemoveComplete(device);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_api.pRemoveComplete && device) {
            g_api.pRemoveComplete(device);
        }
    }
}

bool HidUsb_IsDevice(void* device) {
    return FindSlotByDevice(device) != NULL || HasParkedDevice(device);
}

bool HidUsb_HasActiveVidPid(u16 vid, u16 pid) {
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        HidUsbSlot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.used, 0, 0) == 0) continue;
        if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) continue;
        if (s.vid == vid && s.pid == pid) return true;
    }
    return false;
}

bool HidUsb_CheckRecentFlydigi2412Cycle(u32* outElapsedMs, u32* outPrevReports) {
    if (outElapsedMs) *outElapsedMs = 0u;
    if (outPrevReports) *outPrevReports = 0u;
    if (InterlockedCompareExchange(&g_flydigi2412Seen, 0, 0) == 0) return false;
    if (InterlockedCompareExchange(&g_flydigi2412TransitionSeen, 0, 0) != 0) return false;
    const DWORD now = AnyLink_NowMs();
    const DWORD detachMs = static_cast<DWORD>(InterlockedCompareExchange(&g_flydigi2412LastDetachMs, 0, 0));
    const u32 elapsed = static_cast<u32>(now - detachMs);
    if (elapsed > 30000u) return false;
    if (InterlockedCompareExchange(&g_flydigi2412TransitionSeen, 1, 0) != 0) return false;
    if (outElapsedMs) *outElapsedMs = elapsed;
    if (outPrevReports) {
        *outPrevReports = static_cast<u32>(InterlockedCompareExchange(&g_flydigi2412LastReports, 0, 0));
    }
    return true;
}

void HidUsb_GetStatus(HidUsbStatus& out) {
    // Preferir un mando listo; si no, el primer dispositivo ocupado.
    HidUsbSlot* chosen = NULL;
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        HidUsbSlot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.attached, 0, 0) == 0) continue;
        if (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI) {
            chosen = &s;
            break;
        }
    }
    if (!chosen) {
        for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
            HidUsbSlot& s = g_slots[i];
            if (InterlockedCompareExchange(&s.attached, 0, 0) != 0) {
                chosen = &s;
                break;
            }
        }
    }
    if (!chosen) chosen = &g_slots[0];
    FillStatus(*chosen, out);
}

bool HidUsb_GetSlotStatus(u32 index, HidUsbStatus& out) {
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) {
        memset(&out, 0, sizeof(out));
        return false;
    }
    FillStatus(g_slots[index], out);
    return InterlockedCompareExchange(&g_slots[index].attached, 0, 0) != 0;
}

bool HidUsb_GetGamepadStateSlot(u32 index, HidPadState& out) {
    if (GcExtraSlot(index)) {
        const GcExtraPad& x = g_gcExtra[index - HID_USB_MAX_SLOTS];
        PadSnapshot_Read(&x.padSeq, &x.pad, &out);
        return out.valid != 0;
    }
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return false;
    HidUsbSlot& s = g_slots[index];
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return false;
    if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) return false;
    ReadPadSnapshot(s, out);
    return out.valid != 0;
}

bool HidUsb_IsSlotGamepadReady(u32 index) {
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return GcExtraSlot(index) != NULL;
    const HidUsbSlot& s = g_slots[index];
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.ready), 0, 0) == 0) return false;
    if (s.info.family == HID_FAMILY_STEAM && s.steamSeenState == 0u) return false;
    if (s.info.family == HID_FAMILY_SWITCH_PRO && s.pad.valid == 0u) return false;
    // Un adaptador de GameCube sin mandos no ocupa jugador.
    if (s.info.family == HID_FAMILY_GAMECUBE &&
        (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.gcReady), 0, 0) & 1) == 0) return false;
    return (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI);
}

bool HidUsb_GetGamepadState(HidPadState& out) {
    // Un solo mando virtual XInput por ahora: se usa el primer slot con un
    // mando valido y activo. Con varios mandos, el resto queda visible en el
    // Manager (Fase 2 asignara un jugador por slot).
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        HidUsbSlot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) continue;
        if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) continue;
        HidPadState st;
        ReadPadSnapshot(s, st);
        if (st.valid) {
            memcpy(&out, &st, sizeof(out));
            return true;
        }
    }
    memset(&out, 0, sizeof(out));
    return false;
}

u32 HidUsb_GetGeneration() {
    return static_cast<u32>(InterlockedCompareExchange(&g_generation, 0, 0));
}

u32 HidUsb_GetDeviceCount() {
    u32 n = 0;
    for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].attached, 0, 0) != 0) ++n;
    }
    return n;
}

u32 HidUsb_GetGamepadCount() {
    return static_cast<u32>(GamepadSlotCount());
}

u32 HidUsb_GetSlotCount() {
    return static_cast<u32>(HID_USB_MAX_SLOTS);
}

bool HidUsb_ConsumeGuidePressed() {
    return InterlockedExchange(&g_guideLatched, 0) != 0;
}

bool HidUsb_ConsumeSlotGuidePressed(u32 index) {
    if (GcExtraSlot(index)) {
        return InterlockedExchange(&g_gcExtra[index - HID_USB_MAX_SLOTS].guideLatched, 0) != 0;
    }
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return false;
    return InterlockedExchange(&g_slots[index].guideLatched, 0) != 0;
}

void HidUsb_SetSlotRumble(u32 index, u16 left, u16 right, u8 playerIdx) {
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS) && index < static_cast<u32>(HID_USB_SOURCES)) {
        GcExtraPad& x = g_gcExtra[index - HID_USB_MAX_SLOTS];
        InterlockedExchange(&x.leftMotor, static_cast<LONG>(left));
        InterlockedExchange(&x.rightMotor, static_cast<LONG>(right));
        const LONG owner = InterlockedCompareExchange(&g_gcOwner, 0, 0);
        if (owner >= 1 && owner <= HID_USB_MAX_SLOTS) InterlockedExchange(&g_slots[owner - 1].rumbleDirty, 1);
        return;
    }
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return;
    HidUsbSlot& s = g_slots[index];
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return;
    InterlockedExchange(&s.targetLeftMotor, static_cast<LONG>(left));
    InterlockedExchange(&s.targetRightMotor, static_cast<LONG>(right));
    InterlockedExchange(&s.targetPlayer, static_cast<LONG>(playerIdx & 3u));
    InterlockedExchange(&s.rumbleDirty, 1);
}

void HidUsb_SetEnabled(bool enabled) {
    InterlockedExchange(&g_wantEnabled, enabled ? 1 : 0);
    InterlockedExchange(&g_enabled, enabled ? 1 : 0);
    if (!enabled) {
        FlushMatches();
        InterlockedExchange(&g_slotLimitPending, 0);
    }
}

bool HidUsb_IsEnabled() {
    return InterlockedCompareExchange(&g_wantEnabled, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_enabled, 0, 0) != 0;
}

void HidUsb_SetDs4AudioEnabled(bool enabled) {
    InterlockedExchange(&g_ds4AudioEnabled, enabled ? 1 : 0);
}

void HidUsb_BindAudioCapture(AudioCapture* capture) {
    g_audioCapture = capture;
}

void HidUsb_SetGenericMode(bool enabled) {
    InterlockedExchange(&g_wantGeneric, enabled ? 1 : 0);
    InterlockedExchange(&g_genericMode, enabled ? 1 : 0);
}

bool HidUsb_GetGenericMode() {
    return InterlockedCompareExchange(&g_wantGeneric, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_genericMode, 0, 0) != 0;
}

void HidUsb_SetKeyboardMouse(bool enabled) {
    InterlockedExchange(&g_wantKbm, enabled ? 1 : 0);
    InterlockedExchange(&g_keyboardMouse, enabled ? 1 : 0);
}

void HidUsb_SetPreserveNativeMouse(bool preserve) {
    InterlockedExchange(&g_preserveNativeMouse, preserve ? 1 : 0);
    if (preserve) {
        InterlockedExchange(&g_keyboardMouse, 0);
    } else {
        InterlockedExchange(&g_keyboardMouse,
                            InterlockedCompareExchange(&g_wantKbm, 0, 0) ? 1 : 0);
    }
}

bool HidUsb_GetKeyboardMouse() {
    return InterlockedCompareExchange(&g_wantKbm, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_keyboardMouse, 0, 0) != 0;
}

#else // !_XBOX

bool HidUsb_Initialize() { return false; }
void HidUsb_Shutdown() {}
void HidUsb_TickPassive() {}
bool HidUsb_MatchInterface(const u8*, const void*) { return false; }
bool HidUsb_HasPendingMatch(u16, u16) { return false; }
bool HidUsb_HasPendingMatchEx(u16, u16, bool*, bool*) { return false; }
void HidUsb_DiscardPendingMatch(u16, u16) {}
void HidUsb_NoteAudioDevice(u16, u16) {}
void HidUsb_AddDevice(void*) {}
void HidUsb_RemoveDevice(void*) {}
bool HidUsb_IsLoopBlocked(u16, u16) { return false; }
void HidUsb_RequestDescriptors(u32) {}
void HidUsb_GetDiagCounters(u32, u32& a, u32& d, u32& e, u32& f) { a = d = e = f = 0u; }
bool HidUsb_IsDevice(void*) { return false; }
bool HidUsb_HasActiveVidPid(u16, u16) { return false; }
bool HidUsb_CheckRecentFlydigi2412Cycle(u32*, u32*) { return false; }
void HidUsb_GetStatus(HidUsbStatus& out) { memset(&out, 0, sizeof(out)); }
bool HidUsb_GetSlotStatus(u32, HidUsbStatus& out) { memset(&out, 0, sizeof(out)); return false; }
bool HidUsb_GetGamepadState(HidPadState& out) { memset(&out, 0, sizeof(out)); return false; }
bool HidUsb_GetGamepadStateSlot(u32, HidPadState& out) { memset(&out, 0, sizeof(out)); return false; }
bool HidUsb_IsSlotGamepadReady(u32) { return false; }
u32 HidUsb_GetGeneration() { return 0; }
u32 HidUsb_GetDeviceCount() { return 0; }
u32 HidUsb_GetGamepadCount() { return 0; }
u32 HidUsb_GetSlotCount() { return 0; }
bool HidUsb_ConsumeGuidePressed() { return false; }
bool HidUsb_ConsumeSlotGuidePressed(u32) { return false; }
void HidUsb_SetSlotRumble(u32, u16, u16, u8) {}
void HidUsb_SetEnabled(bool) {}
bool HidUsb_IsEnabled() { return false; }
void HidUsb_SetDs4AudioEnabled(bool) {}
void HidUsb_BindAudioCapture(AudioCapture*) {}
void HidUsb_SetGenericMode(bool) {}
bool HidUsb_GetGenericMode() { return false; }
void HidUsb_SetKeyboardMouse(bool) {}
void HidUsb_SetPreserveNativeMouse(bool) {}
bool HidUsb_GetKeyboardMouse() { return false; }

#endif
