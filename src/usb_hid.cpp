#include "usb_hid.h"
#include "usb_filter.h"
#include "remap.h"
#include "compat.h"
#include "logger.h"
#include "lang.h"
#include "xbox_hooks.h"
#include "kbm_map.h"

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
    volatile LONG removeCompleted;
    volatile LONG armed;
    volatile LONG inFlight;
    volatile LONG cancelSent;
    volatile LONG closeStage;
    volatile LONG closeDone;
    volatile LONG closeBusy;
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
    volatile LONG notifyDetached;
    volatile LONG pendingErrorLog;
    volatile LONG lastErrorStatus;
    volatile LONG used;          // slot reservado por AddDevice

    void* device;
    u32   ep0;
    u32   epIn;
    u32   epOut;
    DWORD closeStartMs;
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
    u8    lastPlayer;
    u8    rumblePkt;
    u8    rumbleDisabled;
    u8    rumbleFailCount;
    u16   lastLeftMotor;
    u16   lastRightMotor;
    DWORD lastRumbleMs;
    volatile LONG guideLatched;
    volatile LONG targetLeftMotor;
    volatile LONG targetRightMotor;
    volatile LONG targetPlayer;
    volatile LONG rumbleDirty;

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
    __declspec(align(128)) u8 ctrlData[64];
    __declspec(align(128)) u8 outBuf[64];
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
static HidMatchEntry g_matches[kMatchSlots];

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
            (pid == 0x05C4u || pid == 0x09CCu || pid == 0x0BA0u ||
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
static volatile LONG g_workerRunning = 0;
static volatile LONG g_shuttingDown = 0;
static volatile LONG g_generation = 0;
static volatile LONG g_slotLimitPending = 0;
static volatile LONG g_guideLatched = 0;
static volatile LONG g_matchSeq = 0;
static HANDLE g_workerThread = NULL;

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

static void SetError(HidUsbSlot& s, const char* msg) {
    _snprintf(s.lastError, sizeof(s.lastError) - 1, "%s", msg);
    s.lastError[sizeof(s.lastError) - 1] = '\0';
    InterlockedExchange(&s.notifyFailed, 1);
}

static LONG OnHidCtrlComplete(void* trb, LONG status) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) return 0;
    InterlockedExchange(&s->ctrlStatus, status);
    InterlockedExchange(&s->ctrlPending, 0);
    return 0;
}

static LONG OnHidOutComplete(void* trb, LONG status) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) return 0;
    InterlockedExchange(&s->outStatus, status);
    InterlockedExchange(&s->outPending, 0);
    return 0;
}

static void OnHidCloseComplete(void* trb, LONG /*status*/) {
    HidUsbSlot* s = SlotFromTrb(trb);
    if (!s) return;
    InterlockedExchange(&s->closeDone, 1);
}

static bool CtrlTransfer(HidUsbSlot& s, u8 bmReq, u8 req, u16 wValue, u16 wIndex,
                         u16 wLen, void* buf, DWORD timeoutMs) {
    if (!s.device || s.ep0 == 0 || !g_api.pQueueAsync) return false;

    DWORD spin = 0;
    while (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0 && spin < 200) {
        Sleep(5);
        spin += 5;
    }
    if (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0) return false;

    void* dmaBuf = buf;
    if ((bmReq & 0x80u) == 0 && buf != NULL && wLen > 0u) {
        if (wLen > sizeof(s.ctrlData)) return false;
        if (buf != s.ctrlData) {
            memcpy(s.ctrlData, buf, wLen);
        }
        dmaBuf = s.ctrlData;
    }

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
    g_api.pQueueAsync(s.device, &s.ctrlTrb);

    DWORD elapsed = 0;
    while (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0 && elapsed < timeoutMs) {
        if (InterlockedCompareExchange(&s.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            if (g_api.pCancelAsync) {
                g_api.pCancelAsync(&s.ctrlTrb.trb);
                for (int w = 0; w < 20 && InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0; ++w) {
                    Sleep(5);
                }
            }
            InterlockedExchange(&s.ctrlPending, 0);
            return false;
        }
        Sleep(5);
        elapsed += 5;
    }
    if (InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0) {
        if (g_api.pCancelAsync) {
            g_api.pCancelAsync(&s.ctrlTrb.trb);
            for (int w = 0; w < 20 && InterlockedCompareExchange(&s.ctrlPending, 0, 0) != 0; ++w) {
                Sleep(5);
            }
        }
        InterlockedExchange(&s.ctrlPending, 0);
        return false;
    }
    return InterlockedCompareExchange(&s.ctrlStatus, 0, 0) == 0;
}

static bool SendInterruptOut(HidUsbSlot& s, const u8* payload, u16 len, DWORD timeoutMs) {
    if (!s.device || s.epOut == 0 || !g_api.pQueueAsync || !payload || len == 0 || len > sizeof(s.outBuf)) {
        return false;
    }
    if (InterlockedCompareExchange(&s.outPending, 0, 0) != 0) return false;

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
    g_api.pQueueAsync(s.device, &s.outTrb);

    DWORD elapsed = 0;
    while (InterlockedCompareExchange(&s.outPending, 0, 0) != 0 && elapsed < timeoutMs) {
        if (InterlockedCompareExchange(&s.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            if (g_api.pCancelAsync) g_api.pCancelAsync(&s.outTrb);
            InterlockedExchange(&s.outPending, 0);
            return false;
        }
        Sleep(5);
        elapsed += 5;
    }
    if (InterlockedCompareExchange(&s.outPending, 0, 0) != 0) {
        if (g_api.pCancelAsync) {
            g_api.pCancelAsync(&s.outTrb);
            for (int w = 0; w < 20 && InterlockedCompareExchange(&s.outPending, 0, 0) != 0; ++w) {
                Sleep(5);
            }
        }
        InterlockedExchange(&s.outPending, 0);
        return false;
    }
    return InterlockedCompareExchange(&s.outStatus, 0, 0) == 0;
}

static void SubmitInterruptIn(HidUsbSlot& s) {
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
        InterlockedExchange(&s.lastSubmitMs, static_cast<LONG>(GetTickCount()));
        InterlockedIncrement(&s.inFlight);
        inFlightInc = true;
        g_api.pQueueAsync(s.device, &s.intTrb);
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

    InterlockedExchange(&s->armed, 0);
    InterlockedDecrement(&s->inFlight);
    __try {
        if (s->device == NULL ||
            InterlockedCompareExchange(&s->removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) {
            return 0;
        }
        if (status == 0) {
            InterlockedExchange(&s->errors, 0);
            u32 len = s->intTrb.length;
            if (len > s->maxPkt) len = s->maxPkt;
            if (len > 0) {
                const LONG head = InterlockedCompareExchange(&s->ringHead, 0, 0);
                const LONG tail = InterlockedCompareExchange(&s->ringTail, 0, 0);
                if (head - tail < kRingReports) {
                    HidReport& slot = s->ring[head & (kRingReports - 1)];
                    slot.len = static_cast<u16>(len);
                    memcpy(slot.data, s->rx, len);
                    InterlockedExchange(&s->ringHead, head + 1);
                } else {
                    InterlockedIncrement(&s->dropped);
                }
            }
            InterlockedExchange(&s->lastReportMs, static_cast<LONG>(GetTickCount()));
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
            SubmitInterruptIn(*s);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar desde DPC.
    }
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

// Handshake USB del Switch Pro: envia 80 02, 80 04 y output report 0x01 con
// subcomando 03 30 (full report mode). Prefiere Interrupt OUT (epOut) y cae a
// control EP0 si el mando no expone endpoint OUT.
static void SendSwitchProHandshake(HidUsbSlot& s) {
    static const u8 kHs02[2] = { 0x80u, 0x02u };
    static const u8 kHs04[2] = { 0x80u, 0x04u };
    static const u8 kMode30[12] = {
        0x01u, 0x00u,
        0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
        0x03u, 0x30u
    };

    if (s.epOut != 0u) {
        SendInterruptOut(s, kHs02, 2u, 600);
        Sleep(40);
        SendInterruptOut(s, kHs04, 2u, 600);
        Sleep(40);
        SendInterruptOut(s, kMode30, 12u, 800);
        return;
    }

    memcpy(s.ctrlData, kHs02, 2u);
    CtrlTransfer(s, 0x21u, 0x09u, 0x0280u, s.ifNum, 1u, s.ctrlData, 700);
    s.ctrlData[0] = 0x80u;
    s.ctrlData[1] = 0x04u;
    CtrlTransfer(s, 0x21u, 0x09u, 0x0280u, s.ifNum, 2u, s.ctrlData, 700);

    memset(s.ctrlData, 0, 11u);
    s.ctrlData[9]  = 0x03u; // subcomando: input report mode
    s.ctrlData[10] = 0x30u; // standard full report
    CtrlTransfer(s, 0x21u, 0x09u, 0x0201u, s.ifNum, 11u, s.ctrlData, 900);
}

static bool RunInitSequence(HidUsbSlot& s) {
    if (!s.device) return false;

    // Abrir el endpoint de control (USBD_OpenDefaultEndpoint) AQUI, en hilo
    // pasivo. En AddDevice correria a DISPATCH_LEVEL y este I/O congelaba la
    // consola al conectar un mando (issues de freeze por cable).
    if (s.ep0 == 0) {
        if (!g_api.pOpenDefault ||
            !NT_SUCCESS(g_api.pOpenDefault(s.device, &s.ctrlTrb.trb.endpoint)) ||
            s.ctrlTrb.trb.endpoint == 0) {
            SetError(s, "OpenDefaultEndpoint fallo");
            return false;
        }
        s.ep0 = s.ctrlTrb.trb.endpoint;
    }

    // 1) Descriptor de configuracion (cabecera + completo).
    memset(s.cfgBuf, 0, sizeof(s.cfgBuf));
    if (!CtrlTransfer(s, 0x80u, 0x06u, 0x0200u, 0, 9, s.cfgBuf, 800)) {
        SetError(s, "GET config header fallo");
        return false;
    }
    const u16 total = ReadLe16(&s.cfgBuf[2]);
    if (total < 9u) {
        SetError(s, "wTotalLength invalido");
        return false;
    }
    const u16 want = (total < sizeof(s.cfgBuf)) ? total : static_cast<u16>(sizeof(s.cfgBuf));
    if (!CtrlTransfer(s, 0x80u, 0x06u, 0x0200u, 0, want, s.cfgBuf, 1200)) {
        SetError(s, "GET config full fallo");
        return false;
    }

    if (!ParseConfigurationForInterface(s) || s.epAddr == 0) {
        SetError(s, "HID sin endpoint interrupt IN");
        return false;
    }

    // 2) SET_CONFIGURATION(1) best effort.
    CtrlTransfer(s, 0x00u, 0x09u, 0x0001u, 0u, 0u, NULL, 800);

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
        CtrlTransfer(s, 0x21u, 0x0Au, 0x0000u, s.ifNum, 0, NULL, 600);

        // 4) SET_PROTOCOL(1 = Report Protocol) si es un dispositivo boot.
        if (s.subClass == 0x01u) {
            CtrlTransfer(s, 0x21u, 0x0Bu, 0x0001u, s.ifNum, 0, NULL, 600);
        }

        // 5) Report descriptor. Usar el wDescriptorLength del HID descriptor si
        // esta disponible; para familias conocidas con layout fijo hay fallback.
        memset(s.repDesc, 0, sizeof(s.repDesc));
        u16 reqLen = s.reportDescLen;
        if (reqLen < 2u || reqLen > static_cast<u16>(sizeof(s.repDesc))) {
            reqLen = static_cast<u16>(sizeof(s.repDesc));
        }
        const bool gotDesc = CtrlTransfer(s, 0x81u, 0x06u, 0x2200u, s.ifNum,
                                          reqLen, s.repDesc, 1200);
        s.info.vid = s.vid;
        s.info.pid = s.pid;
        if (gotDesc) {
            u16 descLen = static_cast<u16>(s.ctrlTrb.trb.length);
            if (descLen == 0u || descLen > reqLen) {
                descLen = reqLen;
            }
            parsed = Hid_ParseReportDescriptor(s.repDesc, descLen, s.info);
        }
        if (!parsed) {
            HidProfile prof;
            Hid_LookupProfile(s.vid, s.pid, prof);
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

    // 6) Abrir endpoint interrupt IN (y OUT opcional si existe).
    const NTSTATUS st = g_api.pOpenEndpoint(s.device, kEpTypeInterrupt, s.epAddr,
                                            s.maxPkt, s.interval, &s.intTrb.endpoint);
    if (!NT_SUCCESS(st) || s.intTrb.endpoint == 0) {
        SetError(s, "OpenEndpoint interrupt fallo");
        return false;
    }
    s.epIn = s.intTrb.endpoint;
    s.intTrb.savedEndpoint = s.intTrb.endpoint;

    if (s.epOutAddr != 0u) {
        const NTSTATUS stOut = g_api.pOpenEndpoint(s.device, kEpTypeInterrupt, s.epOutAddr,
                                                   s.epOutMaxPkt, s.epOutInterval, &s.outTrb.endpoint);
        if (NT_SUCCESS(stOut) && s.outTrb.endpoint != 0u) {
            s.epOut = s.outTrb.endpoint;
            s.outTrb.savedEndpoint = s.outTrb.endpoint;
        }
    }

    // 6b) Inicializacion por familia DESPUES de abrir los endpoints.
    if (s.info.family == HID_FAMILY_XBOX_GIP) {
        if (s.epOut != 0u) {
            static const u8 kGipOn1[5] = { 0x05u, 0x20u, 0x00u, 0x01u, 0x00u };
            static const u8 kGipOn2[6] = { 0x06u, 0x20u, 0x01u, 0x02u, 0x01u, 0x00u };
            SendInterruptOut(s, kGipOn1, 5u, 500);
            Sleep(20);
            SendInterruptOut(s, kGipOn2, 6u, 500);
        }
    } else if (s.info.family == HID_FAMILY_XINPUT) {
        if (s.epOut != 0u) {
            static const u8 kXinputLedP1[3] = { 0x01u, 0x03u, 0x06u };
            SendInterruptOut(s, kXinputLedP1, 3u, 500);
        }
    } else if (Hid_FamilyNeedsUsbHandshake(s.info.family)) {
        SendSwitchProHandshake(s);
    } else if (s.info.family == HID_FAMILY_PS3) {
        static const u8 kDs3Handshake[4] = { 0x42u, 0x0Cu, 0x00u, 0x00u };
        memcpy(s.ctrlData, kDs3Handshake, sizeof(kDs3Handshake));
        bool ok = CtrlTransfer(s, 0x21u, 0x09u, 0x03F4u, s.ifNum, 4u, s.ctrlData, 900);
        if (!ok && s.ifNum != 0u) {
            memcpy(s.ctrlData, kDs3Handshake, sizeof(kDs3Handshake));
            ok = CtrlTransfer(s, 0x21u, 0x09u, 0x03F4u, 0u, 4u, s.ctrlData, 900);
        }
        LogInfo("[HID-USB] slot %d: handshake DS3 0xF4 %s.",
                SlotIndex(&s), ok ? "OK" : "sin respuesta (se continua)");
    } else if (s.info.family == HID_FAMILY_GAMECUBE) {
        static const u8 kGcInit[1] = { 0x13u };
        if (s.epOut != 0u) {
            SendInterruptOut(s, kGcInit, 1u, 500);
        } else {
            memcpy(s.ctrlData, kGcInit, 1u);
            CtrlTransfer(s, 0x21u, 0x09u, 0x0213u, s.ifNum, 1u, s.ctrlData, 500);
        }
    }

    if (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI) {
        memset(&s.pad, 0, sizeof(s.pad));
        s.pad.hat = 0xFF;
        s.pad.battery = 0xFF;
        s.pad.valid = 1;
    }

    InterlockedExchange(&s.ringHead, 0);
    InterlockedExchange(&s.ringTail, 0);
    InterlockedExchange(&s.reports, 0);
    InterlockedExchange(&s.dropped, 0);
    InterlockedExchange(&s.errors, 0);
    InterlockedExchange(&s.lastReportMs, static_cast<LONG>(GetTickCount()));
    InterlockedExchange(&s.lastSubmitMs, 0);
    InterlockedExchange(&s.ready, 1);
    InterlockedIncrement(&g_generation);
    BuildDefaultName(s);
    SubmitInterruptIn(s);
    InterlockedExchange(&s.notifyConnected, 1);
    return true;
}

static void ReleaseSlotOnFailure(HidUsbSlot& s) {
    InterlockedExchange(&s.ready, 0);
    InterlockedExchange(&s.cancelSent, 0);
    s.closeStartMs = GetTickCount();
    InterlockedExchange(&s.closeStage, 0);
    InterlockedExchange(&s.closeDone, 0);
    InterlockedExchange(&s.removing, 1);
}

struct CloseLockGuard {
    volatile LONG* flag;
    explicit CloseLockGuard(volatile LONG* f) : flag(f) {}
    ~CloseLockGuard() { InterlockedExchange(flag, 0); }
};

static void AdvanceClose(HidUsbSlot& s) {
    if (InterlockedCompareExchange(&s.removing, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&s.removeCompleted, 0, 0) != 0) return;

    const DWORD now = GetTickCount();
    const bool timedOut = (s.closeStartMs != 0u) && ((now - s.closeStartMs) > 1500u);
    if (InterlockedCompareExchange(&s.inFlight, 0, 0) != 0 && !timedOut) return;
    if (InterlockedCompareExchange(&s.closeBusy, 1, 0) != 0) return;
    CloseLockGuard closeGuard(&s.closeBusy);

    const LONG stage = InterlockedCompareExchange(&s.closeStage, 0, 0);
    if (stage == 0) {
        InterlockedExchange(&s.closeDone, 0);
        if (s.epIn != 0 && g_api.pCloseEndpoint && !timedOut) {
            memset(&s.closeTrb, 0, sizeof(s.closeTrb));
            s.closeTrb.endpoint      = s.epIn;
            s.closeTrb.savedEndpoint = s.epIn;
            s.closeTrb.flags         = 1;
            s.closeTrb.callback      = reinterpret_cast<u32>(OnHidCloseComplete);
            g_api.pCloseEndpoint(s.device, &s.closeTrb);
        } else {
            InterlockedExchange(&s.closeDone, 1);
        }
        InterlockedExchange(&s.closeStage, 1);
    } else if (stage == 1) {
        if (InterlockedCompareExchange(&s.closeDone, 0, 0) == 0 && !timedOut) return;
        InterlockedExchange(&s.closeDone, 0);
        if (s.epOut != 0 && g_api.pCloseEndpoint && !timedOut) {
            memset(&s.closeTrb, 0, sizeof(s.closeTrb));
            s.closeTrb.endpoint      = s.epOut;
            s.closeTrb.savedEndpoint = s.epOut;
            s.closeTrb.flags         = 1;
            s.closeTrb.callback      = reinterpret_cast<u32>(OnHidCloseComplete);
            g_api.pCloseEndpoint(s.device, &s.closeTrb);
        } else {
            InterlockedExchange(&s.closeDone, 1);
        }
        InterlockedExchange(&s.closeStage, 2);
    } else if (stage == 2) {
        if (InterlockedCompareExchange(&s.closeDone, 0, 0) == 0 && !timedOut) return;
        InterlockedExchange(&s.closeDone, 0);
        if (s.ep0 != 0 && g_api.pCloseDefault && !timedOut) {
            memset(&s.closeTrb, 0, sizeof(s.closeTrb));
            s.closeTrb.endpoint      = s.ep0;
            s.closeTrb.savedEndpoint = s.ep0;
            s.closeTrb.flags         = 1;
            s.closeTrb.callback      = reinterpret_cast<u32>(OnHidCloseComplete);
            g_api.pCloseDefault(s.device, &s.closeTrb);
        } else {
            InterlockedExchange(&s.closeDone, 1);
        }
        InterlockedExchange(&s.closeStage, 3);
    } else if (stage == 3) {
        if (InterlockedCompareExchange(&s.closeDone, 0, 0) == 0 && !timedOut) return;
        void* dev = s.device;
        s.device = NULL;
        s.ep0 = 0;
        s.epIn = 0;
        s.epOut = 0;
        if (dev && g_api.pRemoveComplete) {
            g_api.pRemoveComplete(dev);
        }
        InterlockedExchange(&s.inFlight, 0);
        InterlockedExchange(&s.cancelSent, 0);
        InterlockedExchange(&s.removeCompleted, 1);
        InterlockedExchange(&s.attached, 0);
        InterlockedExchange(&s.ready, 0);
        InterlockedExchange(&s.removing, 0);
        InterlockedExchange(&s.closeStage, 0);
        InterlockedExchange(&s.used, 0);
        InterlockedIncrement(&g_generation);
    }
}

static void ReadPadSnapshot(HidUsbSlot& s, HidPadState& out) {
    for (int i = 0; i < 4; ++i) {
        const LONG s1 = InterlockedCompareExchange(&s.padSeq, 0, 0);
        if ((s1 & 1) != 0) continue;
        memcpy(&out, &s.pad, sizeof(out));
        const LONG s2 = InterlockedCompareExchange(&s.padSeq, 0, 0);
        if (s1 == s2) return;
    }
    memset(&out, 0, sizeof(out));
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
            if (guideNow != 0u) st.buttons |= HID_PAD_GUIDE_BIT;
            else                st.buttons = static_cast<u16>(st.buttons & ~HID_PAD_GUIDE_BIT);
            st.valid = 1u;
            if (guideNow != 0u && s.prevGuide == 0u) {
                InterlockedExchange(&g_guideLatched, 1);
                InterlockedExchange(&s.guideLatched, 1);
            }
            s.prevGuide = guideNow;
            InterlockedIncrement(&s.padSeq);
            memcpy(&s.pad, &st, sizeof(st));
            InterlockedIncrement(&s.padSeq);
            if ((data[1] & 0x10u) != 0u && s.epOut != 0u) {
                u8 ack[13] = {
                    0x01u, 0x20u, data[2], 0x09u, 0x00u, 0x07u, 0x20u,
                    0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
                };
                SendInterruptOut(s, ack, 13u, 150);
            }
            InterlockedIncrement(&s.reports);
            InterlockedExchange(&s.lastReportMs, static_cast<LONG>(GetTickCount()));
            ++tail;
            InterlockedExchange(&s.ringTail, tail);
            continue;
        }

        if (s.info.kind == HID_KIND_GAMEPAD || s.info.kind == HID_KIND_MULTI) {
            HidPadState st;
            memset(&st, 0, sizeof(st));
            if (Hid_DecodeGamepad(s.info, data, len, st)) {
                const u8 knownBatt = Hid_ExtractKnownBattery(s.vid, s.pid, s.info, data, len);
                if (knownBatt != 0xFFu) st.battery = knownBatt;
                Remap_Apply(st);
                const u8 guideNow = ((st.buttons & HID_PAD_GUIDE_BIT) != 0u) ? 1u : 0u;
                if (guideNow != 0u && s.prevGuide == 0u) {
                    InterlockedExchange(&g_guideLatched, 1);
                    InterlockedExchange(&s.guideLatched, 1);
                }
                s.prevGuide = guideNow;
                InterlockedIncrement(&s.padSeq);   // seqlock: impar mientras se escribe
                memcpy(&s.pad, &st, sizeof(st));
                InterlockedIncrement(&s.padSeq);
                InterlockedExchange(&s.battery, (knownBatt != 0xFFu) ? knownBatt : st.battery);
            }
        }
        if (s.info.kind == HID_KIND_KEYBOARD || s.info.kind == HID_KIND_MULTI) {
            HidKeyboardState kb;
            memset(&kb, 0, sizeof(kb));
            if (Hid_DecodeKeyboard(s.info, data, len, kb) ||
                Hid_DecodeKeyboardBoot(data, len, kb)) {
                memcpy(&s.keyboard, &kb, sizeof(kb));
                Kbm_UpdateKeyboard(kb);
            }
        }
        if (s.info.kind == HID_KIND_MOUSE || s.info.kind == HID_KIND_MULTI) {
            HidMouseState ms;
            memset(&ms, 0, sizeof(ms));
            if (Hid_DecodeMouse(s.info, data, len, ms) ||
                Hid_DecodeMouseBoot(data, len, ms)) {
                memcpy(&s.mouse, &ms, sizeof(ms));
                Kbm_UpdateMouse(ms);
            }
        }

        InterlockedIncrement(&s.reports);
        InterlockedExchange(&s.lastReportMs, static_cast<LONG>(GetTickCount()));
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
    const DWORD lastSubmit = static_cast<DWORD>(InterlockedCompareExchange(&s.lastSubmitMs, 0, 0));

    if (armed == 0 && inFlight == 0) {
        if ((now - lastSubmit) > 300u) {
            SubmitInterruptIn(s);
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

    if (InterlockedExchange(&s.notifyConnected, 0) != 0) {
        wchar_t msg[160];
        wchar_t name[64];
        int ni = 0;
        for (; ni < 63 && s.name[ni] != '\0'; ++ni) name[ni] = static_cast<wchar_t>(s.name[ni]);
        name[ni] = L'\0';
        _snwprintf(msg, 159, LT(LT_HID_CONNECTED), name);
        msg[159] = L'\0';
        ShowConsoleNotification(msg);
        LogInfo("[HID-USB] slot %d conectado: %s (VID=0x%04X PID=0x%04X if=%u sub=%u proto=%u "
                "ep=0x%02X maxPkt=%u int=%u campos=%u reportIds=%u tipo=%s familia=%s protocolo=%s)",
                idx, s.name,
                static_cast<unsigned>(s.vid), static_cast<unsigned>(s.pid),
                static_cast<unsigned>(s.ifNum), static_cast<unsigned>(s.subClass),
                static_cast<unsigned>(s.protocol),
                static_cast<unsigned>(s.epAddr),
                static_cast<unsigned>(s.maxPkt), static_cast<unsigned>(s.interval),
                static_cast<unsigned>(s.info.fieldCount),
                static_cast<unsigned>(s.info.hasReportIds),
                Hid_KindName(s.info.kind), Hid_FamilyName(s.info.family),
                Hid_ProtocolName(s.info.protocol));
    }

    if (InterlockedExchange(&s.notifyFailed, 0) != 0) {
        wchar_t msg[200];
        wchar_t err[96];
        int ei = 0;
        for (; ei < 95 && s.lastError[ei] != '\0'; ++ei) err[ei] = static_cast<wchar_t>(s.lastError[ei]);
        err[ei] = L'\0';
        _snwprintf(msg, 199, LT(LT_HID_FAILED), err);
        msg[199] = L'\0';
        ShowConsoleNotification(msg);
        LogError("[HID-USB] slot %d fallo: %s", idx, s.lastError);
    }

    if (InterlockedExchange(&s.notifyDetached, 0) != 0) {
        wchar_t msg[160];
        wchar_t name[64];
        int ni = 0;
        for (; ni < 63 && s.name[ni] != '\0'; ++ni) name[ni] = static_cast<wchar_t>(s.name[ni]);
        name[ni] = L'\0';
        _snwprintf(msg, 159, LT(LT_HID_DISCONNECTED), name);
        msg[159] = L'\0';
        ShowConsoleNotification(msg);
        LogInfo("[HID-USB] slot %d desconectado: %s", idx, s.name);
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

static void ServiceSlotRumble(HidUsbSlot& s, DWORD now) {
    if (s.rumbleDisabled != 0u) return;
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) return;
    if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) return;

    const u16 left  = static_cast<u16>(InterlockedCompareExchange(&s.targetLeftMotor, 0, 0) & 0xFFFF);
    const u16 right = static_cast<u16>(InterlockedCompareExchange(&s.targetRightMotor, 0, 0) & 0xFFFF);
    const u8  pl    = static_cast<u8>(InterlockedCompareExchange(&s.targetPlayer, 0, 0) & 0x03);
    const bool dirty = (InterlockedCompareExchange(&s.rumbleDirty, 0, 0) != 0);
    const bool keepAlive = (s.lastLeftMotor > 0u || s.lastRightMotor > 0u) && ((now - s.lastRumbleMs) >= 450u);
    if (!dirty && !keepAlive) return;

    const bool immediate = (left == 0u && right == 0u) || (pl != s.lastPlayer);
    if (dirty && !immediate && !keepAlive && (now - s.lastRumbleMs) < 50u) return;

    InterlockedExchange(&s.rumbleDirty, 0);
    const u8 left8  = static_cast<u8>((left >> 8) & 0xFFu);
    const u8 right8 = static_cast<u8>((right >> 8) & 0xFFu);
    bool sent = false;
    bool attempted = false;

    if (s.info.family == HID_FAMILY_XINPUT) {
        if (s.epOut != 0u) {
            attempted = true;
            if (pl != s.lastPlayer) {
                u8 led[3] = { 0x01u, 0x03u, static_cast<u8>(0x06u + pl) };
                SendInterruptOut(s, led, 3u, 150);
            }
            u8 rumb[8] = { 0x00u, 0x08u, 0x00u, left8, right8, 0x00u, 0x00u, 0x00u };
            sent = SendInterruptOut(s, rumb, 8u, 150);
        }
    } else if (s.info.family == HID_FAMILY_PS3) {
        attempted = true;
        memset(s.ctrlData, 0, 48);
        s.ctrlData[1] = (right > 0u) ? 0xFEu : 0x00u;
        s.ctrlData[2] = (right > 0u) ? 0x01u : 0x00u;
        s.ctrlData[3] = (left > 0u)  ? 0xFEu : 0x00u;
        s.ctrlData[4] = left8;
        s.ctrlData[9] = static_cast<u8>(0x02u << pl);
        static const u8 kLedCfg[5] = { 0xFFu, 0x27u, 0x10u, 0x00u, 0x32u };
        memcpy(&s.ctrlData[10], kLedCfg, 5);
        memcpy(&s.ctrlData[15], kLedCfg, 5);
        memcpy(&s.ctrlData[20], kLedCfg, 5);
        memcpy(&s.ctrlData[25], kLedCfg, 5);
        sent = CtrlTransfer(s, 0x21u, 0x09u, 0x0201u, s.ifNum, 48u, s.ctrlData, 250);
    } else if (s.info.family == HID_FAMILY_PS4) {
        attempted = true;
        u8 buf[32];
        memset(buf, 0, sizeof(buf));
        buf[0] = 0x05u;
        buf[1] = 0xFFu;
        buf[4] = right8;
        buf[5] = left8;
        if (pl == 0u)      { buf[6] = 0x00u; buf[7] = 0x00u; buf[8] = 0x40u; }
        else if (pl == 1u) { buf[6] = 0x40u; buf[7] = 0x00u; buf[8] = 0x00u; }
        else if (pl == 2u) { buf[6] = 0x00u; buf[7] = 0x40u; buf[8] = 0x00u; }
        else               { buf[6] = 0x40u; buf[7] = 0x00u; buf[8] = 0x40u; }
        if (s.epOut != 0u) {
            sent = SendInterruptOut(s, buf, 32u, 150);
        } else {
            // DS4 por USB suele no exponer EP OUT: usar SET_REPORT(0x05).
            sent = CtrlTransfer(s, 0x21u, 0x09u, 0x0205u, s.ifNum, 32u, buf, 250);
        }
    } else if (s.info.family == HID_FAMILY_PS5) {
        attempted = true;
        u8 buf[48];
        memset(buf, 0, sizeof(buf));
        buf[0] = 0x02u;
        buf[1] = 0x03u;
        buf[2] = 0x00u;
        buf[3] = right8;
        buf[4] = left8;
        if (s.epOut != 0u) {
            sent = SendInterruptOut(s, buf, 48u, 150);
        } else {
            // DualSense por USB: Output Report 0x02 por SET_REPORT.
            sent = CtrlTransfer(s, 0x21u, 0x09u, 0x0202u, s.ifNum, 48u, buf, 250);
        }
    } else if (s.info.family == HID_FAMILY_SWITCH_PRO) {
        if (s.epOut != 0u) {
            attempted = true;
            u8 buf[10];
            buf[0] = 0x10u;
            buf[1] = static_cast<u8>(s.rumblePkt++ & 0x0Fu);
            if (left == 0u && right == 0u) {
                static const u8 kNeutral[8] = { 0x00u, 0x01u, 0x40u, 0x40u, 0x00u, 0x01u, 0x40u, 0x40u };
                memcpy(&buf[2], kNeutral, 8);
            } else {
                const u8 ampL = static_cast<u8>((left8  > 0u) ? (0x20u + (left8  >> 2)) : 0x01u);
                const u8 ampR = static_cast<u8>((right8 > 0u) ? (0x20u + (right8 >> 2)) : 0x01u);
                buf[2] = 0x28u; buf[3] = 0x88u; buf[4] = ampL; buf[5] = 0x60u;
                buf[6] = 0x28u; buf[7] = 0x88u; buf[8] = ampR; buf[9] = 0x60u;
            }
            sent = SendInterruptOut(s, buf, 10u, 150);
        }
    } else if (s.info.family == HID_FAMILY_XBOX_GIP) {
        if (s.epOut != 0u) {
            attempted = true;
            const u8 left100  = static_cast<u8>((static_cast<u32>(left8)  * 100u) / 255u);
            const u8 right100 = static_cast<u8>((static_cast<u32>(right8) * 100u) / 255u);
            u8 rumb[13] = {
                0x09u, 0x00u, s.gipSeq++, 0x09u, 0x00u, 0x0Fu, 0x00u, 0x00u,
                left100, right100, (left == 0u && right == 0u) ? 0x00u : 0xFFu, 0x00u, 0x01u
            };
            sent = SendInterruptOut(s, rumb, 13u, 150);
        }
    } else if (s.info.family == HID_FAMILY_XBOX_XID) {
        attempted = true;
        u8 rumb[6] = { 0x00u, 0x06u, 0x00u, left8, 0x00u, right8 };
        if (s.epOut != 0u) {
            sent = SendInterruptOut(s, rumb, 6u, 150);
        } else {
            sent = CtrlTransfer(s, 0x21u, 0x09u, 0x0200u, s.ifNum, 6u, rumb, 250);
        }
    } else if (s.epOut != 0u) {
        // Generic / 8BitDo / DirectInput USB gamepad fallback when an Interrupt OUT
        // endpoint is exposed. Automatically disabled after 3 failures if unsupported.
        attempted = true;
        u8 rumb[8] = { 0x00u, 0x08u, 0x00u, left8, right8, 0x00u, 0x00u, 0x00u };
        sent = SendInterruptOut(s, rumb, 8u, 120);
    }

    if (attempted) {
        if (sent) {
            s.rumbleFailCount = 0u;
            s.lastLeftMotor   = left;
            s.lastRightMotor  = right;
            s.lastPlayer      = pl;
            s.lastRumbleMs    = now;
        } else {
            if (++s.rumbleFailCount >= 3u) {
                s.rumbleDisabled = 1u;
                LogInfo("[HID-USB] slot %d: vibracion deshabilitada tras fallos repetidos.", SlotIndex(&s));
            }
        }
    }
}

static void ServiceSlot(HidUsbSlot& s, DWORD now) {
    ServiceSlotNotifications(s);

    if (InterlockedCompareExchange(&s.needInit, 0, 0) != 0) {
        if (InterlockedExchange(&s.needInit, 0) != 0) {
            if (!RunInitSequence(s)) {
                if (s.lastError[0] != '\0') {
                    LogError("[HID-USB] slot %d inicializacion fallida: %s", SlotIndex(&s), s.lastError);
                }
                ReleaseSlotOnFailure(s);
            }
        }
    }

    if (InterlockedCompareExchange(&s.removing, 0, 0) != 0) {
        if (g_api.pCancelAsync &&
            InterlockedCompareExchange(&s.inFlight, 0, 0) != 0 &&
            InterlockedExchange(&s.cancelSent, 1) == 0) {
            g_api.pCancelAsync(&s.intTrb);
        }
        AdvanceClose(s);
        return;
    }

    if (InterlockedCompareExchange(&s.ready, 0, 0) != 0) {
        DecodePendingReports(s);
        ServiceWatchdog(s, now);
        ServiceSlotRumble(s, now);
    }
}

static void PurgeExpiredMatches();

static void ServiceAllSlots() {
    const DWORD now = GetTickCount();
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
            g_matches[i].ms = GetTickCount();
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
    const DWORD now = GetTickCount();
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
    const DWORD now = GetTickCount();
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
    const DWORD now = GetTickCount();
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
        __try {
            ServiceAllSlots();

            // Log de telemetria cada 15 s si hay algun dispositivo.
            const DWORD now = GetTickCount();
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
        Sleep(10);
    }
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
        g_keyboardMouse = g_wantKbm;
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
        InterlockedExchange(&g_shuttingDown, 1);
        InterlockedExchange(&g_workerRunning, 0);
        // Esperar a que el hilo HID salga antes de tocar closeStage/TRBs.
        for (int w = 0; w < 200 && InterlockedCompareExchange(&g_workerRunning, 0, 0) != 0; ++w) {
            Sleep(10);
        }
        for (int i = 0; i < HID_USB_MAX_SLOTS; ++i) {
            HidUsbSlot& s = g_slots[i];
            if (s.device == NULL) continue;
            InterlockedExchange(&s.removing, 1);
            InterlockedExchange(&s.ready, 0);
            for (int w = 0; w < 30 && s.device != NULL; ++w) {
                if (g_api.pCancelAsync && InterlockedCompareExchange(&s.inFlight, 0, 0) != 0) {
                    g_api.pCancelAsync(&s.intTrb);
                }
                AdvanceClose(s);
                Sleep(10);
            }
            if (s.device != NULL && g_api.pRemoveComplete) {
                void* dev = s.device;
                s.device = NULL;
                g_api.pRemoveComplete(dev);
            }
        }
        InterlockedExchange(&g_workerRunning, 0);
        if (g_workerThread) {
            WaitForSingleObject(g_workerThread, 2000);
            CloseHandle(g_workerThread);
            g_workerThread = NULL;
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
        if (InterlockedCompareExchange(&g_enabled, 0, 0) == 0) return false;
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) return false;

        if (ifDesc[0] < 9u || ifDesc[1] != 0x04u) return false;
        if (ifDesc[3] != 0u) return false;             // Alternate Setting 0

        const UsbDeviceDescriptor* dd = reinterpret_cast<const UsbDeviceDescriptor*>(devDesc);
        if (dd->bLength < sizeof(UsbDeviceDescriptor)) return false;

        const u16 vid = ReadLe16(reinterpret_cast<const u8*>(&dd->idVendor));
        const u16 pid = ReadLe16(reinterpret_cast<const u8*>(&dd->idProduct));
        const bool isXinput = (ifDesc[5] == 0xFFu && ifDesc[6] == 0x5Du && ifDesc[7] == 0x01u);
        const bool isGip    = (ifDesc[5] == 0xFFu && ifDesc[6] == 0x47u && ifDesc[7] == 0xD0u &&
                               ifDesc[2] == 0u &&
                               (vid != 0x045Eu || Hid_IsKnownGipController(vid, pid)));
        const bool isXid    = (ifDesc[5] == 0x58u && ifDesc[6] == 0x42u);

        if (!UsbFilter_ShouldClaim(
                vid, pid, dd->bDeviceClass,
                ifDesc[5], ifDesc[6], ifDesc[7], ifDesc[2],
                InterlockedCompareExchange(&g_genericMode, 0, 0) != 0,
                InterlockedCompareExchange(&g_keyboardMouse, 0, 0) != 0,
                IsNotedAudioDevice(vid, pid),
                Compat_IsUsbdSecPatchActive())) {
            return false;
        }

        // USBD puede consultar la misma interfaz varias veces antes de
        // AddDevice; no duplicar la entrada pendiente.
        if (HasFreshMatch(vid, pid, ifDesc[2])) return true;

        const u8 sub = ifDesc[6];
        const u8 proto = ifDesc[7];
        if (!isXinput && !isGip && !isXid) {
            const bool known = IsKnownGamepadVid(vid);
            if (!known && InterlockedCompareExchange(&g_genericMode, 0, 0) == 0) return false;

            if (sub == 0x01u && (proto == 0x01u || proto == 0x02u)) {
                // Teclado/raton boot: solo si el usuario lo habilita, sea cual sea
                // el VID (nunca se debe robar el teclado/raton nativo por error).
                if (InterlockedCompareExchange(&g_keyboardMouse, 0, 0) == 0) return false;
            } else if (sub != 0x00u && sub != 0x01u) {
                if (InterlockedCompareExchange(&g_genericMode, 0, 0) == 0) return false;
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
    const DWORD now = GetTickCount();
    for (int i = 0; i < kMatchSlots; ++i) {
        HidMatchEntry& m = g_matches[i];
        if (InterlockedCompareExchange(&m.state, 0, 0) != HID_MATCH_READY) continue;
        if ((now - m.ms) > 3000u) continue;
        if ((vid == 0u && pid == 0u) || (m.vid == vid && m.pid == pid)) {
            return true;
        }
    }
    return false;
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
            const bool hasMatch = HidUsb_HasPendingMatch(vid, pid);
            if ((vid == 0x045Eu && !Hid_IsKnownGipController(vid, pid) && !hasMatch) ||
                cls == 0x08u || cls == 0x09u ||
                cls == 0x01u || cls == 0xEFu || cls == 0xE0u) {
                InterlockedExchange(&slot->used, 0);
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
        InterlockedExchange(&slot->removeCompleted, 0);
        InterlockedExchange(&slot->armed, 0);
        InterlockedExchange(&slot->inFlight, 0);
        InterlockedExchange(&slot->cancelSent, 0);
        InterlockedExchange(&slot->closeStage, 0);
        InterlockedExchange(&slot->closeDone, 0);
        InterlockedExchange(&slot->closeBusy, 0);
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
        slot->lastPlayer = 0xFFu;
        slot->rumblePkt = 0u;
        slot->rumbleDisabled = 0u;
        slot->rumbleFailCount = 0u;
        slot->lastLeftMotor = 0u;
        slot->lastRightMotor = 0u;
        slot->lastRumbleMs = 0u;
        InterlockedExchange(&slot->guideLatched, 0);
        InterlockedExchange(&slot->targetLeftMotor, 0);
        InterlockedExchange(&slot->targetRightMotor, 0);
        InterlockedExchange(&slot->targetPlayer, 0);
        InterlockedExchange(&slot->rumbleDirty, 0);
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

void HidUsb_RemoveDevice(void* device) {
    __try {
        HidUsbSlot* slot = FindSlotByDevice(device);
        if (slot) {
            if (InterlockedCompareExchange(&slot->removing, 0, 0) != 0) return;
            slot->closeStartMs = GetTickCount();
            InterlockedExchange(&slot->ready, 0);
            InterlockedExchange(&slot->cancelSent, 0);
            InterlockedExchange(&slot->closeStage, 0);
            InterlockedExchange(&slot->closeDone, 0);
            InterlockedExchange(&slot->removing, 1);
            if (InterlockedCompareExchange(&slot->attached, 0, 0) != 0) {
                InterlockedExchange(&slot->notifyDetached, 1);
            }
            if (g_api.pCancelAsync &&
                InterlockedCompareExchange(&slot->inFlight, 0, 0) != 0 &&
                InterlockedExchange(&slot->cancelSent, 1) == 0) {
                g_api.pCancelAsync(&slot->intTrb);
            }
            InterlockedIncrement(&g_generation);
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
    return FindSlotByDevice(device) != NULL;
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
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return false;
    HidUsbSlot& s = g_slots[index];
    if (InterlockedCompareExchange(&s.ready, 0, 0) == 0) return false;
    if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) return false;
    ReadPadSnapshot(s, out);
    return out.valid != 0;
}

bool HidUsb_IsSlotGamepadReady(u32 index) {
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return false;
    const HidUsbSlot& s = g_slots[index];
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.ready), 0, 0) == 0) return false;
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
    if (index >= static_cast<u32>(HID_USB_MAX_SLOTS)) return false;
    return InterlockedExchange(&g_slots[index].guideLatched, 0) != 0;
}

void HidUsb_SetSlotRumble(u32 index, u16 left, u16 right, u8 playerIdx) {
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
void HidUsb_NoteAudioDevice(u16, u16) {}
void HidUsb_AddDevice(void*) {}
void HidUsb_RemoveDevice(void*) {}
bool HidUsb_IsDevice(void*) { return false; }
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
void HidUsb_SetGenericMode(bool) {}
bool HidUsb_GetGenericMode() { return false; }
void HidUsb_SetKeyboardMouse(bool) {}
bool HidUsb_GetKeyboardMouse() { return false; }

#endif
