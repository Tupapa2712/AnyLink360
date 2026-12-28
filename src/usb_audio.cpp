// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_audio.h"
#include "anylink_time.h"
#include "usb_bt_driver.h"
#include "config_store.h"
#include "ampjack_bridge.h"
#include "logger.h"
#include "lang.h"
#include "xbox_hooks.h"
#include "once_buffer.h"
#include "health.h"

#include <string.h>
#include <math.h>

#ifdef _XBOX
#include <xtl.h>
#include <stdio.h>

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

static bool IsSupportedKernelBuildAudio(unsigned short build) {
    switch (build) {
        case 17559: case 17511: case 17489: case 17349: case 17150: case 16747:
        case 16537: case 16202: case 15574: case 14719: case 14699:
        case 13604: case 13599: case 12611:
            return true;
        default:
            return false;
    }
}

typedef struct _XBOX_KRNL_VERSION_BT {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION_BT, *PXBOX_KRNL_VERSION_BT;

extern "C" {
    extern PXBOX_KRNL_VERSION_BT XboxKrnlVersion;
}

namespace {

// ---------------------------------------------------------------------------
// ABI minima de USBD (duplicada de usb_bt_driver.cpp para no acoplar modulos).
// ---------------------------------------------------------------------------
static const u32 ORD_USBD_ADD_DEVICE_COMPLETE     = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER   = 741u;
static const u32 ORD_USBD_OPEN_DEFAULT_ENDPOINT   = 746u;
static const u32 ORD_USBD_OPEN_ENDPOINT           = 747u;
static const u32 ORD_USBD_QUEUE_ASYNC_TRANSFER    = 748u;
static const u32 ORD_USBD_QUEUE_CLOSE_DEFAULT_EP  = 749u;
static const u32 ORD_USBD_QUEUE_CLOSE_ENDPOINT    = 750u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE  = 751u;
static const u32 ORD_USBD_REGISTER_DRIVER_OBJECT  = 755u;
static const u32 ORD_USBD_UNREGISTER_DRIVER_OBJECT= 756u;
static const u32 ORD_USBD_GET_DEVICE_DESCRIPTOR   = 759u;
static const u32 ORD_USBD_QUEUE_ISOCH_TRANSFER    = 895u;

static const int kUsbEpTypeIsoch = 1;
static const int kUsbDirOut      = 0;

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

struct UsbInterfaceDescriptor {
    u8 bLength;
    u8 bDescriptorType;
    u8 bInterfaceNumber;
    u8 bAlternateSetting;
    u8 bNumEndpoints;
    u8 bInterfaceClass;
    u8 bInterfaceSubClass;
    u8 bInterfaceProtocol;
    u8 iInterface;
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

struct UsbIsochTrb {
    u32   next;
    u32   callback;
    u32   endpoint;
    u32   savedEndpoint;
    void* buffer;
    u32   totalLength;
    u8    frameCount;
    u8    reserved[3];
};

struct UsbDriverObject17559 {
    u32  links[2];
    u32  reserved; // ObjectType/DriverLevel/MatchLevel/Flags (MatchLevel=2 -> 0x00020000)
    void (*AddDevice)(void* device);
    void (*RemoveDevice)(void* device);
    u32  (*MatchDevice)(const u8* candidateDesc, const UsbDeviceDescriptor* devDesc,
                        const UsbDriverObject17559* driver);
    void* optionalEvent;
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
typedef void     (*FnRegisterDriver)(UsbDriverObject17559* drv);
typedef void     (*FnUnregisterDriver)(UsbDriverObject17559* drv);
typedef void     (*FnQueueIsoch)(void* dev, UsbIsochTrb* trb, const u16* frameLengths);

static inline u16 Le16(u16 v) { return static_cast<u16>((v >> 8) | (v << 8)); }
static inline u16 ReadLe16(const u8* p) { return static_cast<u16>(p[0] | (p[1] << 8)); }
static inline u32 ReadLe24(const u8* p) { return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16); }
static inline u32 ReadLe32(const u8* p) { return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24); }

static const u32 kRingBytes = 32768u;
static inline void RingWriteLe16(u8* ring, u32& pos, u16 v) {
    ring[pos] = static_cast<u8>(v & 0xFFu);
    pos = (pos + 1u) & (kRingBytes - 1u);
    ring[pos] = static_cast<u8>((v >> 8) & 0xFFu);
    pos = (pos + 1u) & (kRingBytes - 1u);
}

// Escribe una muestra PCM entera en 16/24/32 bits little-endian. El pipeline
// interno es 16-bit; para 24/32 se desplaza y se rellenan los bytes altos.
static inline void RingWriteSample(u8* ring, u32& pos, int sample, u32 bytes) {
    u32 v;
    if (bytes == 2u)      v = static_cast<u16>(sample);
    else if (bytes == 3u) v = static_cast<u32>(sample) << 8;
    else                  v = static_cast<u32>(sample) << 16;
    for (u32 i = 0; i < bytes; ++i) {
        ring[pos] = static_cast<u8>(v & 0xFFu);
        pos = (pos + 1u) & (kRingBytes - 1u);
        v >>= 8;
    }
}
static const int kIsochSlots = 2;
static const int kIsochFrames = 4;
static const u32 kMicRingShorts = 8192u;
static const u32 kMicMaxPacket  = 1024u;
static const int kMicIsochFrames = 4;
static const u32 kBytesPerMsStereo16 = 48u * 2u * 2u; // 192
static const u32 kMaxBytesPerMs      = 48u * 8u * 4u; // 1536: hasta 7.1 / 32-bit

struct UsbAudioState {
    volatile LONG initialized;
    volatile LONG attached;
    volatile LONG ready;
    volatile LONG streaming;
    volatile LONG removing;
    volatile LONG removeRequestedByUsbd;
    volatile LONG removeCompleted;
    volatile LONG needInit;
    volatile LONG addCompleted;
    volatile LONG inFlight;
    volatile LONG packetsSent;
    volatile LONG underruns;
    volatile LONG overruns;
    volatile LONG latencyTrims;
    volatile LONG lastStatus;
    volatile LONG pendingLogAttach; // Log diferido (nada de CRT en callbacks USB)
    volatile LONG pendingLogDetach;
    volatile LONG testActive;
    volatile LONG testChannel;
    volatile LONG testSamples;
    volatile LONG testSamplesPerCh;
    volatile LONG testPhase;
    volatile LONG ctrlPending;
    volatile LONG ctrlStatus;
    volatile LONG closeStage;
    volatile LONG closeDone;
    volatile LONG closeDeadline;

    volatile LONG outputMode; // 0 both, 1 bt, 2 usb, 3 off
    volatile LONG channelMode; // 0 auto, 1 stereo, 2 3.1, 3 4.1, 4 5.1, 5 7.1
    volatile LONG volume;     // 0..100
    volatile LONG muted;

    void* device;
    u32   ep0;
    u32   isochHandle;
    u16   vid;
    u16   pid;
    u16   sampleRate;
    u16   maxPacket;
    u8    channels;
    u8    bitDepth;
    u8    uacVersion;  // 1 o 2
    u8    subslotSize; // bytes por muestra (2/3/4)
    u8    clockId;     // UAC2 Clock Source ID
    u8    acIfNum;     // Audio Control interface number (UAC1)
    u8    featUnitId;  // UAC1 primary Feature Unit ID
    u8    featUnitIds[8]; // All UAC1 Feature Unit IDs (Game + Chat)
    u8    featUnitCount;
    u8    ifNum;
    u8    altSetting;
    u8    epAddr;
    bool  hasMic;
    char  deviceName[64];
    char  lastError[96];

    UsbDriverObject17559 driverObj;
    UsbControlTrb ctrlTrb;
    UsbTrb        closeTrb;
    u16           frameLens[kIsochSlots][kIsochFrames];
    UsbIsochTrb   isochTrb[kIsochSlots];
    volatile LONG isochBusy[kIsochSlots];
    __declspec(align(32)) u8 ctrlData[64];

    // Captura de microfono USB (isochronous IN).
    u32           micHandle;
    u8            micIfNum;
    u8            micAlt;
    u8            micEpAddr;
    u8            micChannels;
    u8            micBitDepth;
    volatile LONG micReady;
    volatile LONG micMonitor;
    u16           micMaxPacket;
    u16           micSampleRate;
    u16           micFrameLens[kIsochSlots][kMicIsochFrames];
    UsbIsochTrb   micTrb[kIsochSlots];
    volatile LONG micBusy[kIsochSlots];
    volatile LONG micHead;
    volatile LONG micTail;
    volatile LONG micPeak;
    DWORD         micPeakTick;

    u16 cfgLen;

    // Anillo g_ringMem, SPSC (productor MEC -> consumidor isoch).
    volatile LONG head;
    volatile LONG tail;

    FnGetDeviceDescriptor pGetDevDesc;
    FnAddComplete         pAddComplete;
    FnOpenDefaultEndpoint pOpenDefault;
    FnOpenEndpoint        pOpenEndpoint;
    FnQueueAsync          pQueueAsync;
    FnCloseDefault        pCloseDefault;
    FnCloseEndpoint       pCloseEndpoint;
    FnRemoveComplete      pRemoveComplete;
    FnCancelAsync         pCancelAsync;
    FnRegisterDriver      pRegister;
    FnUnregisterDriver    pUnregister;
    FnQueueIsoch          pQueueIsoch;
};

static UsbAudioState g_ua;
static volatile LONG g_uaParkedDevice = 0;
__declspec(align(128)) static u8 g_isoDma[kIsochSlots][kMaxBytesPerMs * kIsochFrames];
__declspec(align(128)) static u8 g_micDma[kIsochSlots][kMicMaxPacket * kMicIsochFrames];
// Los pide el hilo principal al iniciar un dispositivo, antes de poner ready / micReady.
static OnceBuffer g_ringMem = NULL;     // u8[kRingBytes]
static OnceBuffer g_micRingMem = NULL;  // short[kMicRingShorts]
// Descriptor de configuracion: se lee y se interpreta antes de abrir ningun endpoint
// isochronous, asi que el bufer de salida esta libre.
static const u32 kCfgBytes = 4096u;
static u8* const g_cfgBuf = &g_isoDma[0][0];
typedef char assert_cfg_fits_in_iso_dma[(sizeof(g_isoDma) >= 4096u) ? 1 : -1];
static volatile LONG g_usbAudioEnabled = 1; // Activo por defecto; main/config lo ajustan
static volatile LONG g_dsAudioEnabled = 0;  // Audio UAC1 en DualSense/Edge (opt-in via ds4_audio_enabled; #44)

static LONG OnAudioCtrlComplete(void* /*trb*/, LONG status) {
    InterlockedExchange(&g_ua.ctrlStatus, status);
    InterlockedExchange(&g_ua.ctrlPending, 0);
    UsbdDpc_DrainFromDpc();
    return 0;
}

static LONG OnAudioCloseComplete(void* /*trb*/, LONG /*status*/) {
    InterlockedExchange(&g_ua.closeDone, 1);
    UsbdDpc_DrainFromDpc();
    return 0;
}

static bool CtrlTransfer(u8 bmReq, u8 req, u16 wValue, u16 wIndex, u16 wLen, void* buf, DWORD timeoutMs) {
    if (!g_ua.device || g_ua.ep0 == 0 || !g_ua.pQueueAsync) return false;
    if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) return false;

    DWORD spin = 0;
    while (InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0 && spin < 200) {
        Sleep(5);
        spin += 5;
    }
    if (InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0) {
        return false;
    }

    void* dmaBuf = buf;
    bool inViaCtrlData = false;
    if ((bmReq & 0x80u) == 0u && buf != NULL && wLen > 0u) {
        if (wLen > sizeof(g_ua.ctrlData)) return false;
        if (buf != g_ua.ctrlData) {
            memcpy(g_ua.ctrlData, buf, wLen);
        }
        dmaBuf = g_ua.ctrlData;
    } else if ((bmReq & 0x80u) != 0u && buf != NULL && wLen > 0u &&
               buf != g_ua.ctrlData && wLen <= sizeof(g_ua.ctrlData)) {
        // IN pequeno (GET_CONFIGURATION, cabecera de config): usar el buffer
        // estatico alineado y copiar al llamador tras completar.
        memset(g_ua.ctrlData, 0, wLen);
        dmaBuf = g_ua.ctrlData;
        inViaCtrlData = true;
    }

    memset(&g_ua.ctrlTrb, 0, sizeof(g_ua.ctrlTrb));
    g_ua.ctrlTrb.packet.bmRequestType = bmReq;
    g_ua.ctrlTrb.packet.bRequest      = req;
    g_ua.ctrlTrb.packet.wValue        = Le16(wValue);
    g_ua.ctrlTrb.packet.wIndex        = Le16(wIndex);
    g_ua.ctrlTrb.packet.wLength       = Le16(wLen);
    g_ua.ctrlTrb.trb.buffer        = dmaBuf;
    g_ua.ctrlTrb.trb.length        = wLen;
    g_ua.ctrlTrb.trb.flags         = 1;
    g_ua.ctrlTrb.trb.endpoint      = g_ua.ep0;
    g_ua.ctrlTrb.trb.savedEndpoint = g_ua.ep0;
    g_ua.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnAudioCtrlComplete);

    InterlockedExchange(&g_ua.ctrlStatus, 0);
    InterlockedExchange(&g_ua.ctrlPending, 1);
    __lwsync();
    if (!UsbdDpc_QueueAsync(g_ua.device, &g_ua.ctrlTrb)) {
        InterlockedExchange(&g_ua.ctrlPending, 0);
        return false;
    }

    DWORD elapsed = 0;
    while (InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0 && elapsed < timeoutMs) {
        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) {
            if (g_ua.pCancelAsync) {
                UsbdDpc_CancelAsync(&g_ua.ctrlTrb.trb);
                for (int w = 0; w < 20 && InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0; ++w) {
                    Sleep(5);
                }
            }
            return false;
        }
        Sleep(5);
        elapsed += 5;
    }
    if (InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0) {
        if (g_ua.pCancelAsync) {
            UsbdDpc_CancelAsync(&g_ua.ctrlTrb.trb);
            for (int w = 0; w < 20 && InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0; ++w) {
                Sleep(5);
            }
        }
        // Leave ctrlPending=1 if USBD never completed the cancel so we never reuse a live TRB.
        return false;
    }
    const bool ok = (InterlockedCompareExchange(&g_ua.ctrlStatus, 0, 0) == 0);
    if (ok && inViaCtrlData && buf != NULL && wLen > 0u) {
        memcpy(buf, g_ua.ctrlData, wLen);
    }
    return ok;
}

static void OnIsochCompleteImpl(UsbIsochTrb* trb, LONG status, const u16* actual, const u8* frameStatus);

static void UsbAudioIsochCompleteThunk(UsbIsochTrb* trb, LONG status, const u16* actual, const u8* frameStatus) {
    OnIsochCompleteImpl(trb, status, actual, frameStatus);
}

static void PumpIsochSlot(int slot) {
    bool inFlightInc = false;
    __try {
    if (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0 ||
        g_ua.isochHandle == 0 || g_ua.device == NULL || !g_ua.pQueueIsoch) return;
    const u8* const ring = static_cast<const u8*>(OnceBuffer_Get(g_ringMem));
    if (!ring) return;
    if (InterlockedCompareExchange(&g_ua.isochBusy[slot], 1, 0) != 0) return;

    const u32 bytesPerMs = static_cast<u32>(g_ua.channels) * (g_ua.bitDepth / 8u) * 48u;
    u32 toRead = bytesPerMs * kIsochFrames;
    if (toRead > sizeof(g_isoDma[slot])) toRead = sizeof(g_isoDma[slot]);

    u8* dst = g_isoDma[slot];
    const u32 head = static_cast<u32>(InterlockedCompareExchange(&g_ua.head, 0, 0));
    __lwsync();
    u32 tail = static_cast<u32>(g_ua.tail);
    // Mantener el backlog USB en ~40 ms: si el productor MEC se adelanta, se
    // descarta lo mas viejo (el consumidor es el unico que mueve tail).
    const u32 targetBytes = bytesPerMs * 40u;
    u32 avail = head - tail;
    if (avail > targetBytes) {
        const u32 frameBytes = static_cast<u32>(g_ua.channels) * (g_ua.bitDepth / 8u);
        u32 drop = avail - targetBytes;
        if (frameBytes > 0u) drop -= drop % frameBytes;
        if (drop > 0u) {
            tail += drop;
            __lwsync();
            InterlockedExchange(&g_ua.tail, static_cast<LONG>(tail));
            InterlockedIncrement(&g_ua.latencyTrims);
            avail = head - tail;
        }
    }
    if (avail >= toRead) {
        u32 pos = tail & (kRingBytes - 1u);
        u32 remaining = toRead;
        u32 out = 0;
        while (remaining > 0) {
            u32 chunk = kRingBytes - pos;
            if (chunk > remaining) chunk = remaining;
            memcpy(dst + out, &ring[pos], chunk);
            pos = (pos + chunk) & (kRingBytes - 1u);
            out += chunk;
            remaining -= chunk;
        }
        __lwsync();
        InterlockedExchange(&g_ua.tail, static_cast<LONG>(tail + toRead));
    } else {
        memset(dst, 0, toRead);
        InterlockedIncrement(&g_ua.underruns);
    }

    for (int i = 0; i < kIsochFrames; ++i) {
        g_ua.frameLens[slot][i] = static_cast<u16>(bytesPerMs);
    }

    UsbIsochTrb* trb = &g_ua.isochTrb[slot];
    memset(trb, 0, sizeof(*trb));
    trb->endpoint      = g_ua.isochHandle;
    trb->savedEndpoint = g_ua.isochHandle;
    trb->buffer        = dst;
    trb->totalLength   = toRead;
    trb->frameCount    = static_cast<u8>(kIsochFrames);
    trb->callback      = reinterpret_cast<u32>(UsbAudioIsochCompleteThunk);

    InterlockedIncrement(&g_ua.inFlight);
    inFlightInc = true;
    g_ua.pQueueIsoch(g_ua.device, trb, g_ua.frameLens[slot]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (inFlightInc) InterlockedDecrement(&g_ua.inFlight);
        InterlockedExchange(&g_ua.lastStatus, static_cast<LONG>(0xE0000002u));
        InterlockedExchange(&g_ua.isochBusy[slot], 0);
    }
}

static void OnIsochCompleteImpl(UsbIsochTrb* trb, LONG status, const u16* /*actual*/, const u8* /*frameStatus*/) {
    __try {
    int slot = (trb == &g_ua.isochTrb[1]) ? 1 : 0;
    InterlockedExchange(&g_ua.isochBusy[slot], 0);
    InterlockedDecrement(&g_ua.inFlight);
    if (status != 0) {
        InterlockedExchange(&g_ua.lastStatus, status);
    } else {
        InterlockedIncrement(&g_ua.packetsSent);
    }
    if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) {
        return;
    }
    if (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0) {
        return;
    }
    PumpIsochSlot(slot);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_ua.lastStatus, static_cast<LONG>(0xE0000001u));
    }
}

// ---------------------------------------------------------------------------
// Captura de microfono USB (isochronous IN)
// ---------------------------------------------------------------------------
static void PumpMicSlot(int slot);
static void OnMicIsochCompleteImpl(UsbIsochTrb* trb, LONG status,
                                   const u16* actual, const u8* frameStatus);

static void UsbAudioMicIsochCompleteThunk(UsbIsochTrb* trb, LONG status,
                                          const u16* actual, const u8* frameStatus) {
    OnMicIsochCompleteImpl(trb, status, actual, frameStatus);
}

static int ReadPcmSample(const u8* p, u32 bytes) {
    if (bytes == 2u) {
        return static_cast<short>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
    }
    if (bytes == 3u) {
        int v = static_cast<int>(p[0]) | (static_cast<int>(p[1]) << 8) |
                (static_cast<int>(p[2]) << 16);
        if (v & 0x00800000) v |= static_cast<int>(0xFF000000);
        return v >> 8;
    }
    if (bytes == 4u) {
        int v = static_cast<int>(p[0]) | (static_cast<int>(p[1]) << 8) |
                (static_cast<int>(p[2]) << 16) | (static_cast<int>(p[3]) << 24);
        return v >> 16;
    }
    return 0;
}

static void OnMicIsochCompleteImpl(UsbIsochTrb* trb, LONG status,
                                   const u16* actual, const u8* /*frameStatus*/) {
    __try {
        const int slot = (trb == &g_ua.micTrb[1]) ? 1 : 0;
        InterlockedExchange(&g_ua.micBusy[slot], 0);
        InterlockedDecrement(&g_ua.inFlight);
        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) {
            return;
        }
        short* const micRing = static_cast<short*>(OnceBuffer_Get(g_micRingMem));
        if (micRing && status == 0 && InterlockedCompareExchange(&g_ua.micReady, 0, 0) != 0) {
            const u32 bps = static_cast<u32>(g_ua.micBitDepth / 8u);
            const u32 ch  = static_cast<u32>(g_ua.micChannels ? g_ua.micChannels : 1u);
            if ((bps == 2u || bps == 3u || bps == 4u) && ch >= 1u) {
                u32 off = 0;
                int peak = static_cast<int>(InterlockedCompareExchange(&g_ua.micPeak, 0, 0));
                for (int f = 0; f < kMicIsochFrames; ++f) {
                    u32 len = actual ? actual[f] : 0u;
                    if (len > kMicMaxPacket) len = kMicMaxPacket;
                    if (off + len > sizeof(g_micDma[slot])) break;
                    const u8* p = &g_micDma[slot][off];
                    const u32 frameBytes = bps * ch;
                    const u32 frames = frameBytes ? (len / frameBytes) : 0u;
                    for (u32 i = 0; i < frames; ++i) {
                        int sum = 0;
                        u32 used = 0;
                        const u8* q = p + i * frameBytes;
                        for (u32 c = 0; c < ch && c < 2u; ++c) {
                            sum += ReadPcmSample(q + c * bps, bps);
                            ++used;
                        }
                        int v = used ? (sum / static_cast<int>(used)) : 0;
                        if (v > 32767) v = 32767;
                        if (v < -32768) v = -32768;
                        const u32 av = static_cast<u32>(v < 0 ? -v : v);
                        if (static_cast<int>(av) > peak) peak = static_cast<int>(av);
                        const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_ua.micHead, 0, 0));
                        const u32 r = static_cast<u32>(g_ua.micTail);
                        if ((w - r) < kMicRingShorts) {
                            micRing[w & (kMicRingShorts - 1u)] = static_cast<short>(v);
                            __lwsync();
                            InterlockedExchange(&g_ua.micHead, static_cast<LONG>(w + 1u));
                        }
                    }
                    off += len;
                }
                if (peak > static_cast<int>(InterlockedCompareExchange(&g_ua.micPeak, 0, 0))) {
                    InterlockedExchange(&g_ua.micPeak, peak);
                    g_ua.micPeakTick = AnyLink_NowMs();
                }
            }
        }
        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) == 0 &&
            InterlockedCompareExchange(&g_ua.micReady, 0, 0) != 0) {
            PumpMicSlot(slot);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_ua.lastStatus, static_cast<LONG>(0xE0000003u));
    }
}

static void PumpMicSlot(int slot) {
    bool inFlightInc = false;
    __try {
        if (InterlockedCompareExchange(&g_ua.micReady, 0, 0) == 0 ||
            InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0 ||
            g_ua.micHandle == 0 || g_ua.device == NULL || !g_ua.pQueueIsoch) {
            return;
        }
        if (slot < 0 || slot >= kIsochSlots) return;
        if (InterlockedCompareExchange(&g_ua.micBusy[slot], 1, 0) != 0) return;

        u32 pkt = g_ua.micMaxPacket;
        if (pkt == 0u || pkt > kMicMaxPacket) pkt = kMicMaxPacket;

        UsbIsochTrb* trb = &g_ua.micTrb[slot];
        memset(trb, 0, sizeof(*trb));
        trb->endpoint      = g_ua.micHandle;
        trb->savedEndpoint = g_ua.micHandle;
        trb->buffer        = &g_micDma[slot][0];
        trb->totalLength   = pkt * kMicIsochFrames;
        trb->frameCount    = static_cast<u8>(kMicIsochFrames);
        trb->callback      = reinterpret_cast<u32>(UsbAudioMicIsochCompleteThunk);

        for (int i = 0; i < kMicIsochFrames; ++i) {
            g_ua.micFrameLens[slot][i] = static_cast<u16>(pkt);
        }
        InterlockedIncrement(&g_ua.inFlight);
        inFlightInc = true;
        g_ua.pQueueIsoch(g_ua.device, trb, g_ua.micFrameLens[slot]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (inFlightInc) InterlockedDecrement(&g_ua.inFlight);
        InterlockedExchange(&g_ua.micBusy[slot], 0);
        InterlockedExchange(&g_ua.lastStatus, static_cast<LONG>(0xE0000004u));
    }
}

static size_t ReadMicSamples(short* dst, u32 maxSamples) {
    if (!dst || maxSamples == 0u) return 0;
    const short* const micRing = static_cast<const short*>(OnceBuffer_Get(g_micRingMem));
    if (!micRing) return 0;
    const u32 w = static_cast<u32>(InterlockedCompareExchange(&g_ua.micHead, 0, 0));
    __lwsync();
    const u32 r = static_cast<u32>(g_ua.micTail);
    u32 n = w - r;
    if (n > maxSamples) n = maxSamples;
    for (u32 i = 0; i < n; ++i) {
        dst[i] = micRing[(r + i) & (kMicRingShorts - 1u)];
    }
    if (n) {
        __lwsync();
        InterlockedExchange(&g_ua.micTail, static_cast<LONG>(r + n));
    }
    return n;
}

static void ConsiderMicCandidate(
    u8 ifN, u8 alt, u8 ep, u16 maxPkt, u8 ch, u8 depthBits, u32 rate,
    u32& bestScore, u8& bIf, u8& bAlt, u8& bEp, u16& bMax, u8& bCh, u8& bDepth)
{
    if (ep == 0u || ch == 0u || ch > 2u || rate == 0u) return;
    if (depthBits != 16u && depthBits != 24u && depthBits != 32u) return;
    const u32 bytesPerMs = 48u * static_cast<u32>(ch) * static_cast<u32>(depthBits / 8u);
    if (maxPkt < bytesPerMs) return;
    u32 score = 100u + (ch == 1u ? 40u : 20u) + (depthBits == 16u ? 10u : 0u);
    if (score > bestScore) {
        bestScore = score;
        bIf = ifN; bAlt = alt; bEp = ep; bMax = maxPkt;
        bCh = ch; bDepth = depthBits;
    }
}

static u8 TargetChannelsForMode(u8 mode) {
    switch (mode) {
        case 1: return 2;
        case 2: return 4; // 3.1
        case 3: return 5; // 4.1
        case 4: return 6; // 5.1
        case 5: return 8; // 7.1
        default: return 0; // Auto
    }
}

static void ConsiderUsbCandidate(
    u8 ifN, u8 alt, u8 ep, u16 maxPkt, u8 ch, u8 depthBits, u32 rate, u16 outTermType,
    u32& bestScore, u8& bIf, u8& bAlt, u8& bEp, u16& bMax, u8& bCh, u8& bDepth, u32& bRate)
{
    if (ep == 0 || ch == 0 || ch > 8 || rate == 0) return;
    if (depthBits != 16u && depthBits != 24u && depthBits != 32u) return;
    const u32 bytesPerSample = static_cast<u32>(depthBits / 8u);
    const u32 bytesPerMs = 48u * static_cast<u32>(ch) * bytesPerSample;
    if (maxPkt < bytesPerMs) return;
    // Auto: preferir 48k y el mayor numero de canales. Manual: priorizar el
    // numero de canales pedido; si no existe, se usa el mejor disponible.
    // En headsets duales Game+Chat (ej. RIG 800 HX en modo PC), priorizar
    // Speaker/Headphones (0x0301..0x0305) sobre canales Chat/Headset/Telephony.
    const u8 target = TargetChannelsForMode(static_cast<u8>(InterlockedCompareExchange(&g_ua.channelMode, 0, 0)));
    u32 score = 100u + static_cast<u32>(ch) * 10u;
    if (outTermType == 0x0301u || outTermType == 0x0302u ||
        outTermType == 0x0304u || outTermType == 0x0305u) {
        score += 60u;
    }
    if (depthBits >= 24u) {
        score += 15u;
    }
    if (target != 0 && ch == target) score += 1000u;
    LogInfo("[USB-AUDIO] AS OUT cand: if=%u alt=%u ep=0x%02X ch=%u %u-bit maxPkt=%u outType=0x%04X score=%u",
            static_cast<unsigned>(ifN), static_cast<unsigned>(alt),
            static_cast<unsigned>(ep), static_cast<unsigned>(ch),
            static_cast<unsigned>(depthBits), static_cast<unsigned>(maxPkt),
            static_cast<unsigned>(outTermType), static_cast<unsigned>(score));
    if (score > bestScore) {
        bestScore = score;
        bIf = ifN; bAlt = alt; bEp = ep; bMax = maxPkt;
        bCh = ch; bDepth = depthBits; bRate = rate;
    }
}

struct UacOutTermNode { u8 id; u16 termType; u8 srcId; };
struct UacFeatNode    { u8 id; u8 srcId; };
struct UacMixNode     { u8 id; u8 nrIn; u8 srcIds[4]; };

static u16 ResolveOutputTerminalType(
    u8 termLink,
    const UacOutTermNode* outs, int outCount,
    const UacFeatNode* feats, int featCount,
    const UacMixNode* mixes, int mixCount)
{
    if (termLink == 0u) return 0u;
    // Traza hacia adelante desde Input Terminal (termLink) hasta Output Terminal.
    u8 frontier[16];
    int fCount = 1;
    frontier[0] = termLink;
    bool visited[256];
    memset(visited, 0, sizeof(visited));
    visited[termLink] = true;

    for (int depth = 0; depth < 8 && fCount > 0; ++depth) {
        u8 nextFrontier[16];
        int nCount = 0;
        for (int i = 0; i < fCount; ++i) {
            const u8 src = frontier[i];
            for (int o = 0; o < outCount; ++o) {
                if (outs[o].srcId == src) {
                    return outs[o].termType;
                }
            }
            for (int f = 0; f < featCount; ++f) {
                if (feats[f].srcId == src && !visited[feats[f].id] && nCount < 16) {
                    visited[feats[f].id] = true;
                    nextFrontier[nCount++] = feats[f].id;
                }
            }
            for (int m = 0; m < mixCount; ++m) {
                for (u8 k = 0; k < mixes[m].nrIn && k < 4u; ++k) {
                    if (mixes[m].srcIds[k] == src && !visited[mixes[m].id] && nCount < 16) {
                        visited[mixes[m].id] = true;
                        nextFrontier[nCount++] = mixes[m].id;
                        break;
                    }
                }
            }
        }
        memcpy(frontier, nextFrontier, static_cast<size_t>(nCount));
        fCount = nCount;
    }
    return 0u;
}

static void ParseConfigurationDescriptor() {
    g_ua.acIfNum = 0u;
    g_ua.featUnitId = 0u;
    g_ua.featUnitCount = 0u;
    memset(g_ua.featUnitIds, 0, sizeof(g_ua.featUnitIds));
    const u8* cfg = g_cfgBuf;
    const u16 total = g_ua.cfgLen;
    if (total < 9) return;

    UacOutTermNode outs[16];
    UacFeatNode    feats[16];
    UacMixNode     mixes[8];
    int outCount = 0, featCount = 0, mixCount = 0;

    bool inAC = false;
    bool inAS = false;
    u8 candIf = 0, candAlt = 0, candEp = 0, candCh = 0, candDepth = 0, candTermLink = 0;
    u16 candMaxPkt = 0, candFmtTag = 0x0001u;
    u32 candRate = 0;
    bool candHasEp = false, candHasFmt = false;

    bool found = false;
    u32 bestScore = 0;
    u8 bIf = 0, bAlt = 0, bEp = 0, bCh = 0, bDepth = 0;
    u16 bMax = 0;
    u32 bRate = 0;
    u8 uacVer = 1;
    u8 parsedClock = 0;
    u8 asChannels = 0;
    u16 off = 0;
    while (off + 2 <= total) {
        const u8 bLen = cfg[off];
        const u8 bType = cfg[off + 1];
        if (bLen < 2 || off + bLen > total) break;

        if (bType == 0x04 && bLen >= 9) { // INTERFACE
            // Cerrar candidato anterior eligiendo el mejor (canal Game + mas canales).
            if (inAS && candHasEp && candHasFmt && (candFmtTag == 0x0001u || candFmtTag == 0u)) {
                const u16 outType = ResolveOutputTerminalType(
                    candTermLink, outs, outCount, feats, featCount, mixes, mixCount);
                ConsiderUsbCandidate(candIf, candAlt, candEp, candMaxPkt, candCh, candDepth, candRate, outType,
                                     bestScore, bIf, bAlt, bEp, bMax, bCh, bDepth, bRate);
            }
            const u8 ifNum = cfg[off + 2];
            const u8 alt   = cfg[off + 3];
            const u8 ifCls = cfg[off + 5];
            const u8 ifSub = cfg[off + 6];
            inAC = (ifCls == 0x01u && ifSub == 0x01u);
            if (inAC) {
                g_ua.acIfNum = ifNum;
            }
            inAS = (ifCls == 0x01u && ifSub == 0x02u && alt > 0);
            if (inAS) {
                candIf = ifNum; candAlt = alt; candEp = 0; candCh = 0; candDepth = 0;
                candMaxPkt = 0; candRate = 0; candHasEp = false; candHasFmt = false;
                candTermLink = 0; candFmtTag = 0x0001u;
                asChannels = 0;
            }
        } else if (bType == 0x24 && bLen >= 3) { // CS_INTERFACE (AC y AS)
            const u8 sub = cfg[off + 2];
            // AC_HEADER solo dentro de AudioControl (en AudioStreaming 0x01 es AS_GENERAL).
            if (inAC && sub == 0x01u && bLen >= 6u) {
                const u16 bcdADC = ReadLe16(&cfg[off + 3]);
                const u8 major = static_cast<u8>(bcdADC >> 8);
                if (major != 1u && major != 2u && major != 3u) {
                    _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1,
                              "UAC 0x%04X no soportado", static_cast<unsigned>(bcdADC));
                    g_ua.lastError[sizeof(g_ua.lastError) - 1] = '\0';
                    LogError("[USB-AUDIO] %s", g_ua.lastError);
                    return;
                }
                uacVer = major;
                g_ua.uacVersion = uacVer;
                LogInfo("[USB-AUDIO] UAC %u.%u detectado.",
                        static_cast<unsigned>(major), static_cast<unsigned>(bcdADC & 0xFFu));
            } else if (inAC && sub == 0x03u && bLen >= 9u) { // OUTPUT_TERMINAL
                if (outCount < 16) {
                    outs[outCount].id       = cfg[off + 3];
                    outs[outCount].termType = ReadLe16(&cfg[off + 4]);
                    outs[outCount].srcId    = cfg[off + 7];
                    ++outCount;
                }
            } else if (inAC && (sub == 0x04u || sub == 0x05u) && bLen >= 6u) { // MIXER / SELECTOR
                if (mixCount < 8) {
                    mixes[mixCount].id   = cfg[off + 3];
                    mixes[mixCount].nrIn = cfg[off + 4];
                    for (u8 k = 0; k < 4u; ++k) {
                        mixes[mixCount].srcIds[k] = (k < mixes[mixCount].nrIn && (5u + k) < bLen) ? cfg[off + 5u + k] : 0u;
                    }
                    ++mixCount;
                }
            } else if (inAC && sub == 0x06u && bLen >= 6u) { // FEATURE_UNIT
                const u8 fuId  = cfg[off + 3];
                const u8 fuSrc = cfg[off + 4];
                if (featCount < 16) {
                    feats[featCount].id    = fuId;
                    feats[featCount].srcId = fuSrc;
                    ++featCount;
                }
                bool seen = false;
                for (u8 u = 0; u < g_ua.featUnitCount; ++u) {
                    if (g_ua.featUnitIds[u] == fuId) { seen = true; break; }
                }
                if (!seen && g_ua.featUnitCount < 8u && fuId != 0u) {
                    g_ua.featUnitIds[g_ua.featUnitCount++] = fuId;
                }
                if (g_ua.featUnitId == 0u) {
                    g_ua.featUnitId = fuId;
                }
            } else if (inAS && sub == 0x01u) { // AS_GENERAL
                if (uacVer >= 2u && bLen >= 12u) {
                    // UAC2/3 AS_GENERAL: bTerminalLink, bmControls, wFormatTag,
                    // bmFormats(4), bNrChannels (offset 11).
                    candTermLink = cfg[off + 3];
                    candFmtTag   = ReadLe16(&cfg[off + 5]);
                    asChannels   = cfg[off + 11];
                } else if (uacVer == 1u && bLen >= 7u) {
                    candTermLink = cfg[off + 3];
                    candFmtTag   = ReadLe16(&cfg[off + 5]);
                }
            } else if (uacVer >= 2u && inAC && sub == 0x0Au && bLen >= 4u) {
                // Clock Source ID (AC descriptor).
                if (parsedClock == 0u) parsedClock = cfg[off + 3];
            } else if (uacVer >= 2u && inAC && sub == 0x02u && bLen >= 9u) {
                // UAC2/3 Input Terminal (descriptor AC): bCSourceID offset 7.
                if (parsedClock == 0u) parsedClock = cfg[off + 7];
            } else if (inAS && sub == 0x02u) { // FORMAT_TYPE_I
                u8 ch = 0, subframe = 0, bitRes = 0, sfType = 0;
                u32 rate = 0;
                if (uacVer == 1u) {
                    if (bLen < 8u) goto next_desc;
                    ch       = cfg[off + 4];
                    subframe = cfg[off + 5];
                    bitRes   = cfg[off + 6];
                    sfType   = cfg[off + 7];
                    if (cfg[off + 3] != 0x01u) goto next_desc;
                    if (sfType == 0u && bLen >= 14u) {
                        const u32 minR = ReadLe24(&cfg[off + 8]);
                        const u32 maxR = ReadLe24(&cfg[off + 11]);
                        if (minR <= 48000u && maxR >= 48000u) rate = 48000u;
                    } else {
                        for (u8 i = 0; i < sfType; ++i) {
                            if (off + 8u + i * 3u + 3u > static_cast<u16>(off + bLen)) break;
                            if (ReadLe24(&cfg[off + 8 + i * 3]) == 48000u) { rate = 48000u; break; }
                        }
                    }
                } else {
                    // UAC2/3 FORMAT_TYPE_I son 6 bytes: bFormatType,
                    // bSubslotSize, bBitResolution. La frecuencia NO vive aqui,
                    // sino en el Clock Source del AudioControl (se fija a 48 kHz
                    // con SET_CUR en RunInitSequence).
                    if (bLen < 6u || cfg[off + 3] != 0x01u) goto next_desc;
                    subframe = cfg[off + 4];
                    bitRes   = cfg[off + 5];
                    ch       = asChannels;
                    rate     = 48000u;
                }
                if (rate == 48000u && ch > 0u && ch <= 8u &&
                    (subframe == 2u || subframe == 3u || subframe == 4u)) {
                    candCh = ch;
                    candDepth = static_cast<u8>(subframe * 8u); // 16/24/32
                    candRate = rate;
                    candHasFmt = true;
                    LogInfo("[USB-AUDIO] FORMAT UAC%u: ch=%u subframe=%u bits=%u -> 48000 Hz",
                            static_cast<unsigned>(uacVer), static_cast<unsigned>(ch),
                            static_cast<unsigned>(subframe), static_cast<unsigned>(bitRes));
                }
            }
        } else if (bType == 0x05 && inAS && bLen >= 7) { // ENDPOINT

            const u8 ep = cfg[off + 2];
            const u8 attr = cfg[off + 3];
            const u16 maxPkt = static_cast<u16>(ReadLe16(&cfg[off + 4]) & 0x7FFu);
            LogInfo("[USB-AUDIO] ENDPOINT: addr=0x%02X attr=0x%02X maxPkt=%u",
                    static_cast<unsigned>(ep), static_cast<unsigned>(attr),
                    static_cast<unsigned>(maxPkt));
            if ((attr & 0x03u) == 0x01u && (ep & 0x80u) == 0u) {
                candEp = ep; candMaxPkt = maxPkt; candHasEp = true;
            }
        }
next_desc:
        off = static_cast<u16>(off + bLen);
    }

    if (inAS && candHasEp && candHasFmt && (candFmtTag == 0x0001u || candFmtTag == 0u)) {
        const u16 outType = ResolveOutputTerminalType(
            candTermLink, outs, outCount, feats, featCount, mixes, mixCount);
        ConsiderUsbCandidate(candIf, candAlt, candEp, candMaxPkt, candCh, candDepth, candRate, outType,
                             bestScore, bIf, bAlt, bEp, bMax, bCh, bDepth, bRate);
    }
    if (bestScore > 0) {
        found = true;
        g_ua.ifNum = bIf;
        g_ua.altSetting = bAlt;
        g_ua.epAddr = bEp;
        g_ua.maxPacket = bMax;
        g_ua.channels = bCh;
        g_ua.bitDepth = bDepth;
        g_ua.sampleRate = bRate;
        g_ua.uacVersion = uacVer;
        g_ua.subslotSize = static_cast<u8>(bDepth / 8u);
        g_ua.clockId = (parsedClock != 0u) ? parsedClock : 1u;
    }

    LogInfo("[USB-AUDIO] Parse final: found=%d if=%u alt=%u ep=0x%02X maxPkt=%u ch=%u depth=%u rate=%u",
            found ? 1 : 0, static_cast<unsigned>(g_ua.ifNum), static_cast<unsigned>(g_ua.altSetting),
            static_cast<unsigned>(g_ua.epAddr), static_cast<unsigned>(g_ua.maxPacket),
            static_cast<unsigned>(g_ua.channels), static_cast<unsigned>(g_ua.bitDepth),
            static_cast<unsigned>(g_ua.sampleRate));
    if (!found) {
        _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1,
                  "UAC: no se encontro PCM 48k isoch OUT");
        g_ua.lastError[sizeof(g_ua.lastError) - 1] = '\0';
        LogError("[USB-AUDIO] %s", g_ua.lastError);
        return;
    }

    const u32 sampleBytes = static_cast<u32>(g_ua.bitDepth / 8u);
    if (g_ua.maxPacket < 48u * g_ua.channels * sampleBytes) {
        _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1,
                  "UAC: wMaxPacketSize %u insuficiente para %u ch/%u-bit",
                  static_cast<unsigned>(g_ua.maxPacket),
                  static_cast<unsigned>(g_ua.channels),
                  static_cast<unsigned>(g_ua.bitDepth));
        g_ua.lastError[sizeof(g_ua.lastError) - 1] = '\0';
        LogError("[USB-AUDIO] %s", g_ua.lastError);
        return;
    }

    LogInfo("[USB-AUDIO] UAC%u seleccionado: if=%u alt=%u ep=0x%02X maxPkt=%u ch=%u %u-bit/48kHz",
            static_cast<unsigned>(g_ua.uacVersion),
            static_cast<unsigned>(g_ua.ifNum),
            static_cast<unsigned>(g_ua.altSetting),
            static_cast<unsigned>(g_ua.epAddr),
            static_cast<unsigned>(g_ua.maxPacket),
            static_cast<unsigned>(g_ua.channels),
            static_cast<unsigned>(g_ua.bitDepth));
}

static void ParseMicDescriptor() {
    g_ua.hasMic    = false;
    g_ua.micIfNum  = 0;
    g_ua.micAlt    = 0;
    g_ua.micEpAddr = 0;
    g_ua.micChannels = 0;
    g_ua.micBitDepth = 0;
    g_ua.micMaxPacket = 0;
    g_ua.micSampleRate = 0;

    const u8* cfg = g_cfgBuf;
    const u16 total = g_ua.cfgLen;
    if (total < 9u) return;

    u8 uacVer = g_ua.uacVersion ? g_ua.uacVersion : 1u;
    bool inAS = false, hasEp = false, hasFmt = false;
    u8 curIf = 0, curAlt = 0, ch = 0, depth = 0, ep = 0;
    u16 maxPkt = 0;
    u32 rate = 0;
    u8 asChannels = 0;

    u32 bestScore = 0;
    u8 bIf = 0, bAlt = 0, bEp = 0, bCh = 0, bDepth = 0;
    u16 bMax = 0;

    auto flush = [&]() {
        if (!inAS || !hasEp || !hasFmt) return;
        ConsiderMicCandidate(curIf, curAlt, ep, maxPkt, ch, depth, rate,
                             bestScore, bIf, bAlt, bEp, bMax, bCh, bDepth);
    };

    u16 off = 0;
    while (off + 2u <= total) {
        const u8 bLen = cfg[off];
        const u8 bType = cfg[off + 1];
        if (bLen < 2u || off + bLen > total) break;

        // Version UAC en el descriptor AC Header (tambien valido si no hay OUT).
        if (bType == 0x24u && bLen >= 6u && cfg[off + 2] == 0x01u && !inAS) {
            const u8 major = static_cast<u8>(ReadLe16(&cfg[off + 3]) >> 8);
            if (major == 1u || major == 2u || major == 3u) uacVer = major;
        }

        if (bType == 0x04u && bLen >= 9u) { // INTERFACE
            flush();
            curIf  = cfg[off + 2];
            curAlt = cfg[off + 3];
            const u8 ifCls = cfg[off + 5];
            const u8 ifSub = cfg[off + 6];
            inAS = (ifCls == 0x01u && ifSub == 0x02u && curAlt > 0u);
            hasEp = false; hasFmt = false; ch = 0; depth = 0; ep = 0;
            maxPkt = 0; rate = 0; asChannels = 0;
        } else if (bType == 0x24u && inAS && bLen >= 3u) {
            const u8 sub = cfg[off + 2];
            if (uacVer >= 2u && sub == 0x01u && bLen >= 12u) {
                asChannels = cfg[off + 11]; // AS_GENERAL UAC2/3
            } else if (sub == 0x02u) { // FORMAT_TYPE_I
                u8 subframe = 0, bitRes = 0, sfType = 0;
                u32 r = 0;
                if (uacVer == 1u) {
                    if (bLen < 8u || cfg[off + 3] != 0x01u) goto mic_next;
                    ch       = cfg[off + 4];
                    subframe = cfg[off + 5];
                    bitRes   = cfg[off + 6];
                    sfType   = cfg[off + 7];
                    if (sfType == 0u && bLen >= 14u) {
                        const u32 minR = ReadLe24(&cfg[off + 8]);
                        const u32 maxR = ReadLe24(&cfg[off + 11]);
                        if (minR <= 48000u && maxR >= 48000u) r = 48000u;
                    } else {
                        for (u8 i = 0; i < sfType; ++i) {
                            if (off + 8u + i * 3u + 3u > static_cast<u16>(off + bLen)) break;
                            if (ReadLe24(&cfg[off + 8 + i * 3]) == 48000u) { r = 48000u; break; }
                        }
                    }
                } else {
                    // UAC2/3 FORMAT_TYPE_I (6 bytes): sin lista de frecuencias.
                    if (bLen < 6u || cfg[off + 3] != 0x01u) goto mic_next;
                    subframe = cfg[off + 4];
                    bitRes   = cfg[off + 5];
                    ch       = asChannels;
                    r        = 48000u;
                }
                if (r == 48000u && ch > 0u && ch <= 2u &&
                    (subframe == 2u || subframe == 3u || subframe == 4u)) {
                    depth = static_cast<u8>(subframe * 8u);
                    rate = r;
                    hasFmt = true;
                }
            }
        } else if (bType == 0x05u && inAS && bLen >= 7u) { // ENDPOINT
            const u8 addr = cfg[off + 2];
            const u8 attr = cfg[off + 3];
            const u16 mp = static_cast<u16>(ReadLe16(&cfg[off + 4]) & 0x7FFu);
            if ((attr & 0x03u) == 0x01u && (addr & 0x80u) != 0u) { // isoch IN
                ep = addr;
                maxPkt = mp;
                hasEp = true;
            }
        }
mic_next:
        off = static_cast<u16>(off + bLen);
    }
    flush();

    if (bestScore > 0u) {
        g_ua.micIfNum      = bIf;
        g_ua.micAlt        = bAlt;
        g_ua.micEpAddr     = bEp;
        g_ua.micMaxPacket  = bMax;
        g_ua.micChannels   = bCh;
        g_ua.micBitDepth   = bDepth;
        g_ua.micSampleRate = 48000u;
        g_ua.uacVersion    = uacVer;
        g_ua.hasMic        = true;
        LogInfo("[USB-AUDIO] Microfono USB: if=%u alt=%u ep=0x%02X maxPkt=%u ch=%u %u-bit 48kHz",
                static_cast<unsigned>(bIf), static_cast<unsigned>(bAlt),
                static_cast<unsigned>(bEp), static_cast<unsigned>(bMax),
                static_cast<unsigned>(bCh), static_cast<unsigned>(bDepth));
    } else {
        LogInfo("[USB-AUDIO] Sin endpoint de microfono PCM 48k reconocido.");
    }
}

static bool StartMicCapture() {
    if (!g_ua.hasMic || !g_ua.pOpenEndpoint || g_ua.device == NULL) return false;
    if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) return false;
    // Apple USB-C/USB-A a 3.5 mm (05AC): su UAC2 + HID auxiliar congela la
    // consola al activar el endpoint isochronous IN de microfono. Se conserva
    // siempre la salida de audio y se descarta limpiamente la captura.
    if (g_ua.vid == 0x05ACu) {
        LogInfo("[USB-AUDIO] Apple 0x%04X:%04X: captura de microfono omitida por seguridad; solo salida.",
                static_cast<unsigned>(g_ua.vid), static_cast<unsigned>(g_ua.pid));
        return false;
    }
    // DualSense / DualSense Edge (054C:0CE6/0DF2) por cable: abrir ademas el
    // isoch IN de microfono junto al isoch OUT de 4 canales + HID provocaba
    // desconexiones aleatorias en XeUnshackle/Corona (#44). Se mantiene la
    // salida UAC y se omite la captura de microfono.
    if (g_ua.vid == 0x054Cu && (g_ua.pid == 0x0CE6u || g_ua.pid == 0x0DF2u)) {
        LogInfo("[USB-AUDIO] DualSense 0x%04X:%04X: captura de microfono omitida (estabilidad USB); solo salida.",
                static_cast<unsigned>(g_ua.vid), static_cast<unsigned>(g_ua.pid));
        return false;
    }
    const u32 micBps = static_cast<u32>(g_ua.micBitDepth / 8u);
    const u32 micCh  = static_cast<u32>(g_ua.micChannels ? g_ua.micChannels : 1u);
    const u32 micNeed = 48u * micCh * micBps;
    if (g_ua.micMaxPacket == 0u || g_ua.micMaxPacket > kMicMaxPacket ||
        g_ua.micChannels == 0u || g_ua.micChannels > 2u ||
        (g_ua.micBitDepth != 16u && g_ua.micBitDepth != 24u && g_ua.micBitDepth != 32u) ||
        g_ua.micMaxPacket < micNeed || g_ua.micEpAddr == 0u) {
        LogInfo("[USB-AUDIO] Endpoint de microfono invalido (ep=0x%02X pkt=%u ch=%u bits=%u); solo salida.",
                static_cast<unsigned>(g_ua.micEpAddr), static_cast<unsigned>(g_ua.micMaxPacket),
                static_cast<unsigned>(g_ua.micChannels), static_cast<unsigned>(g_ua.micBitDepth));
        return false;
    }
    if (AmpJack_IsIsochActive() != 0) {
        LogInfo("[USB-AUDIO] AmpJack isoch activo; captura de microfono USB omitida.");
        return false;
    }
    if (!OnceBuffer_Ensure(g_micRingMem, kMicRingShorts * sizeof(short))) {
        LogError("[USB-AUDIO] Sin memoria para el microfono USB (%u KB); solo salida.",
                 static_cast<unsigned>(kMicRingShorts * sizeof(short) / 1024u));
        return false;
    }
    if (g_ua.micIfNum == g_ua.ifNum && g_ua.micAlt != g_ua.altSetting) {
        LogInfo("[USB-AUDIO] Microfono en el mismo interface pero distinto alt; "
                "se mantiene solo la salida.");
        return false;
    }
    if (g_ua.micIfNum != g_ua.ifNum) {
        if (!CtrlTransfer(0x01u, 0x0Bu, g_ua.micAlt, g_ua.micIfNum, 0, NULL, 800)) {
            LogInfo("[USB-AUDIO] SET_INTERFACE microfono if=%u alt=%u fallo.",
                    static_cast<unsigned>(g_ua.micIfNum), static_cast<unsigned>(g_ua.micAlt));
            return false;
        }
    }
    if (g_ua.uacVersion >= 2u) {
        u8 freq4[4] = {0x80u, 0xBBu, 0x00u, 0x00u};
        const u8 clock = g_ua.clockId ? g_ua.clockId : 1u;
        u16 wIndex = static_cast<u16>((static_cast<u16>(clock) << 8) | 0u);
        if (!CtrlTransfer(0x21u, 0x01u, 0x0100u, wIndex, 4, freq4, 600)) {
            CtrlTransfer(0x21u, 0x01u, 0x0100u,
                         static_cast<u16>((static_cast<u16>(clock) << 8) | g_ua.micIfNum),
                         4, freq4, 600);
        }
    } else {
        u8 freq[3] = {0x80u, 0xBBu, 0x00u};
        CtrlTransfer(0x22u, 0x01u, 0x0100u, g_ua.micEpAddr, 3, freq, 600);
    }

    u32 handle = 0;
    if (!NT_SUCCESS(UsbdDpc_OpenEndpoint(g_ua.device, kUsbEpTypeIsoch, g_ua.micEpAddr,
                                         g_ua.micMaxPacket, 1, &handle)) || handle == 0) {
        LogError("[USB-AUDIO] OpenEndpoint microfono isoch IN 0x%02X fallo.",
                 static_cast<unsigned>(g_ua.micEpAddr));
        return false;
    }
    g_ua.micHandle = handle;
    InterlockedExchange(&g_ua.micHead, 0);
    InterlockedExchange(&g_ua.micTail, 0);
    InterlockedExchange(&g_ua.micPeak, 0);
    g_ua.micPeakTick = AnyLink_NowMs();
    InterlockedExchange(&g_ua.micBusy[0], 0);
    InterlockedExchange(&g_ua.micBusy[1], 0);
    __lwsync();
    InterlockedExchange(&g_ua.micReady, 1);
    PumpMicSlot(0);
    PumpMicSlot(1);
    LogInfo("[USB-AUDIO] Microfono USB listo (ep=0x%02X, %u ch, %u-bit).",
            static_cast<unsigned>(g_ua.micEpAddr),
            static_cast<unsigned>(g_ua.micChannels),
            static_cast<unsigned>(g_ua.micBitDepth));
    return true;
}

static bool RunInitSequence() {
    if (!g_ua.device || g_ua.ep0 == 0) return false;
    LogInfo("[USB-AUDIO] Init UAC1: EP0=0x%08X; leyendo configuracion...", static_cast<unsigned>(g_ua.ep0));

    // 1) GET_DESCRIPTOR(Configuration, 9)
    memset(g_cfgBuf, 0, kCfgBytes);
    if (!CtrlTransfer(0x80u, 0x06u, 0x0200u, 0, 9, g_cfgBuf, 800)) {
        _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "GET config header fallo");
        return false;
    }
    const u16 total = ReadLe16(&g_cfgBuf[2]);
    if (total < 9 || total > kCfgBytes) {
        _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "wTotalLength invalido (%u)", static_cast<unsigned>(total));
        return false;
    }
    // 2) GET_DESCRIPTOR(Configuration, total)
    if (!CtrlTransfer(0x80u, 0x06u, 0x0200u, 0, total, g_cfgBuf, 1200)) {
        _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "GET config full fallo");
        return false;
    }
    g_ua.cfgLen = total;
    LogInfo("[USB-AUDIO] Config descriptor OK (%u bytes).", static_cast<unsigned>(total));
    ParseConfigurationDescriptor();
    ParseMicDescriptor();
    if (g_ua.epAddr == 0 && !g_ua.hasMic) return false;

    // 2.5) Verificar configuracion activa antes de SET_CONFIGURATION. En
    // dispositivos compuestos (Apple USB-C, DualSense, GameSir) un SET_CONFIG
    // incondicional resetea interfaces hermanas y puede colgar USBD/OHCI.
    u8 curCfg = 0u;
    const bool gotCfg = CtrlTransfer(0x80u, 0x08u, 0x0000u, 0u, 1u, &curCfg, 500);
    if (!gotCfg || curCfg != 1u) {
        CtrlTransfer(0x00u, 0x09u, 0x0001u, 0u, 0u, NULL, 800);
    }

    if (g_ua.epAddr != 0) {
        // 3) SET_INTERFACE de salida
        if (!CtrlTransfer(0x01u, 0x0Bu, g_ua.altSetting, g_ua.ifNum, 0, NULL, 800)) {
            _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "SET_INTERFACE fallo");
            LogError("[USB-AUDIO] SET_INTERFACE if=%u alt=%u fallo.", g_ua.ifNum, g_ua.altSetting);
            return false;
        }
        LogInfo("[USB-AUDIO] SET_INTERFACE OK (if=%u alt=%u).", static_cast<unsigned>(g_ua.ifNum), static_cast<unsigned>(g_ua.altSetting));

        // 4) Fijar 48 kHz. UAC1 usa el endpoint (3 bytes); UAC2/3 usa el Clock
        // Source (4 bytes). Si el dispositivo no lo soporta, se usa su reloj.
        if (g_ua.uacVersion >= 2u) {
            u8 freq4[4] = {0x80u, 0xBBu, 0x00u, 0x00u}; // 48000 LE
            const u8 clock = g_ua.clockId ? g_ua.clockId : 1u;
            u16 wIndex = static_cast<u16>((static_cast<u16>(clock) << 8) | 0u);
            bool ok = CtrlTransfer(0x21u, 0x01u, 0x0100u, wIndex, 4, freq4, 600);
            if (!ok) {
                wIndex = static_cast<u16>((static_cast<u16>(clock) << 8) | g_ua.ifNum);
                ok = CtrlTransfer(0x21u, 0x01u, 0x0100u, wIndex, 4, freq4, 600);
            }
            if (!ok) {
                LogInfo("[USB-AUDIO] UAC%u SET_CUR 48kHz no soportado; se usa el reloj del DAC.",
                        static_cast<unsigned>(g_ua.uacVersion));
            }
        } else {
            u8 freq[3] = {0x80u, 0xBBu, 0x00u}; // 48000 = 0x00BB80
            if (!CtrlTransfer(0x22u, 0x01u, 0x0100u, g_ua.epAddr, 3, freq, 600)) {
                LogInfo("[USB-AUDIO] SET_CUR sampling freq no soportado; se usa el reloj del DAC.");
            }
        }

        // 4b) Desmutear y fijar ganancia 0 dB en TODAS las Feature Units UAC1 (Game + Chat)
        if (g_ua.uacVersion == 1u && g_ua.featUnitCount > 0u) {
            int unmuteHits = 0;
            for (u8 u = 0; u < g_ua.featUnitCount && u < 8u; ++u) {
                const u8 fu = g_ua.featUnitIds[u];
                if (fu == 0u) continue;
                const u16 wIdx = static_cast<u16>((static_cast<u16>(fu) << 8) | g_ua.acIfNum);
                u8 unmute = 0u;
                bool fuOk = false;
                for (u16 ch = 0u; ch <= 2u; ++ch) {
                    if (CtrlTransfer(0x21u, 0x01u, static_cast<u16>(0x0100u | ch), wIdx, 1u, &unmute, 350)) {
                        fuOk = true;
                    }
                }
                u8 volZero[2] = { 0x00u, 0x00u };
                for (u16 ch = 0u; ch <= 2u; ++ch) {
                    CtrlTransfer(0x21u, 0x01u, static_cast<u16>(0x0200u | ch), wIdx, 2u, volZero, 300);
                }
                if (fuOk) ++unmuteHits;
            }
            LogInfo("[USB-AUDIO] Feature Units (acIf=%u, total=%u) unmuted=%d.",
                    static_cast<unsigned>(g_ua.acIfNum),
                    static_cast<unsigned>(g_ua.featUnitCount),
                    unmuteHits);
        }

        // 5) Abrir endpoint isochronous OUT
        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) {
            return false;
        }
        if (AmpJack_IsIsochActive() != 0) {
            _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "AmpJack audio isoch activo");
            LogInfo("[USB-AUDIO] AmpJack audio isoch activo; salida USB omitida para evitar colision OHCI.");
            return false;
        }
        u32 handle = 0;
        const int interval = 1;
        const u16 outPkt = (g_ua.maxPacket > kMaxBytesPerMs)
            ? static_cast<u16>(kMaxBytesPerMs) : g_ua.maxPacket;
        if (!NT_SUCCESS(UsbdDpc_OpenEndpoint(g_ua.device, kUsbEpTypeIsoch, g_ua.epAddr,
                                             outPkt, interval, &handle)) || handle == 0) {
            _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "OpenEndpoint isoch fallo");
            LogError("[USB-AUDIO] UsbdOpenEndpoint(isoch 0x%02X) fallo.", g_ua.epAddr);
            return false;
        }
        g_ua.isochHandle = handle;
        LogInfo("[USB-AUDIO] OpenEndpoint OK (handle=0x%08X, ep=0x%02X).",
                static_cast<unsigned>(handle), static_cast<unsigned>(g_ua.epAddr));

        InterlockedExchange(&g_ua.head, 0);
        InterlockedExchange(&g_ua.tail, 0);
        InterlockedExchange(&g_ua.isochBusy[0], 0);
        InterlockedExchange(&g_ua.isochBusy[1], 0);
        __lwsync();
        InterlockedExchange(&g_ua.ready, 1);
        InterlockedExchange(&g_ua.streaming, 1);
        LogInfo("[USB-AUDIO] Stream USB listo (ep=0x%02X).", g_ua.epAddr);
        PumpIsochSlot(0);
        PumpIsochSlot(1);
    }

    if (g_ua.hasMic) {
        StartMicCapture();
    }

    if (g_ua.epAddr == 0) {
        if (g_ua.micReady) {
            LogInfo("[USB-AUDIO] Modo solo microfono USB listo.");
            ShowConsoleNotification(LT(LT_USB_AUDIO_ON));
            return true;
        }
        return false;
    }
    ShowConsoleNotification(LT(LT_USB_AUDIO_ON));
    return true;
}

static void AdvanceClose() {
    if (InterlockedCompareExchange(&g_ua.removing, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_ua.removeCompleted, 0, 0) != 0) return;

    if (InterlockedCompareExchange(&g_ua.inFlight, 0, 0) != 0) {
        const DWORD now = AnyLink_NowMs();
        if (static_cast<LONG>(now - static_cast<DWORD>(g_ua.closeDeadline)) > 0) {
            LogError("[USB-AUDIO] Teardown: transfers isoch aun en vuelo; se deja el slot en cuarentena.");
            InterlockedExchange(&g_ua.removeCompleted, 1);
        }
        return;
    }

    const LONG stage = InterlockedCompareExchange(&g_ua.closeStage, 0, 0);
    if (stage == 0) {
        InterlockedExchange(&g_ua.closeDone, 0);
        if (g_ua.micHandle != 0 && g_ua.pCloseEndpoint) {
            memset(&g_ua.closeTrb, 0, sizeof(g_ua.closeTrb));
            g_ua.closeTrb.endpoint      = g_ua.micHandle;
            g_ua.closeTrb.savedEndpoint = g_ua.micHandle;
            g_ua.closeTrb.flags         = 1;
            g_ua.closeTrb.callback      = reinterpret_cast<u32>(OnAudioCloseComplete);
            UsbdDpc_CloseEndpoint(g_ua.device, &g_ua.closeTrb, false);
            g_ua.micHandle = 0;
        } else {
            InterlockedExchange(&g_ua.closeDone, 1);
        }
        InterlockedExchange(&g_ua.closeStage, 1);
    } else if (stage == 1) {
        if (InterlockedCompareExchange(&g_ua.closeDone, 0, 0) == 0) return;
        InterlockedExchange(&g_ua.closeDone, 0);
        if (g_ua.isochHandle != 0 && g_ua.pCloseEndpoint) {
            memset(&g_ua.closeTrb, 0, sizeof(g_ua.closeTrb));
            g_ua.closeTrb.endpoint      = g_ua.isochHandle;
            g_ua.closeTrb.savedEndpoint = g_ua.isochHandle;
            g_ua.closeTrb.flags         = 1;
            g_ua.closeTrb.callback      = reinterpret_cast<u32>(OnAudioCloseComplete);
            UsbdDpc_CloseEndpoint(g_ua.device, &g_ua.closeTrb, false);
            g_ua.isochHandle = 0;
        } else {
            InterlockedExchange(&g_ua.closeDone, 1);
        }
        InterlockedExchange(&g_ua.closeStage, 2);
    } else if (stage == 2) {
        if (InterlockedCompareExchange(&g_ua.closeDone, 0, 0) == 0) return;
        InterlockedExchange(&g_ua.closeDone, 0);
        if (g_ua.ep0 != 0 && g_ua.pCloseDefault) {
            memset(&g_ua.closeTrb, 0, sizeof(g_ua.closeTrb));
            g_ua.closeTrb.endpoint      = g_ua.ep0;
            g_ua.closeTrb.savedEndpoint = g_ua.ep0;
            g_ua.closeTrb.flags         = 1;
            g_ua.closeTrb.callback      = reinterpret_cast<u32>(OnAudioCloseComplete);
            UsbdDpc_CloseEndpoint(g_ua.device, &g_ua.closeTrb, true);
        } else {
            InterlockedExchange(&g_ua.closeDone, 1);
        }
        InterlockedExchange(&g_ua.closeStage, 3);
    } else if (stage == 3) {
        if (InterlockedCompareExchange(&g_ua.closeDone, 0, 0) == 0) return;
        void* dev = g_ua.device;
        g_ua.ep0 = 0;
        g_ua.isochHandle = 0;
        g_ua.micHandle = 0;
        InterlockedExchange(&g_ua.micReady, 0);
        if (dev) {
            InterlockedExchange(&g_uaParkedDevice, reinterpret_cast<LONG>(dev));
        }
        g_ua.device = NULL;
        const bool usbdRemoved = (InterlockedCompareExchange(&g_ua.removeRequestedByUsbd, 0, 0) != 0);
        if (usbdRemoved && dev &&
            InterlockedCompareExchange(&g_uaParkedDevice, 0, reinterpret_cast<LONG>(dev)) == reinterpret_cast<LONG>(dev)) {
            if (g_ua.pRemoveComplete) {
                UsbdDpc_RemoveComplete(dev);
            }
            InterlockedExchange(&g_ua.removeCompleted, 1);
            ShowConsoleNotification(LT(LT_USB_AUDIO_OFF));
        } else {
            InterlockedExchange(&g_ua.removeCompleted, 0);
        }
        InterlockedExchange(&g_ua.attached, 0);
        InterlockedExchange(&g_ua.removing, 0);
        InterlockedExchange(&g_ua.closeStage, 0);
        InterlockedExchange(&g_ua.removeRequestedByUsbd, 0);
        LogInfo("[USB-AUDIO] Dispositivo de audio USB liberado.");
    }
}

static u32 UsbAudioMatchDevice(
    const u8* candidateDesc,
    const UsbDeviceDescriptor* devDesc,
    const UsbDriverObject17559* /*drv*/
) {
    __try {
        if (!candidateDesc || !devDesc) return 0;
        if (!IsMemoryAddressValid(candidateDesc) || !IsMemoryAddressValid(devDesc)) return 0;
        if (devDesc->bLength < sizeof(UsbDeviceDescriptor)) return 0;
        if (candidateDesc[0] < sizeof(UsbInterfaceDescriptor) || candidateDesc[1] != 0x04u) return 0;
        if (InterlockedCompareExchange(&g_ua.attached, 0, 0) != 0) return 0;
        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) return 0;
        if (InterlockedCompareExchange(&g_usbAudioEnabled, 0, 0) == 0) return 0;

        const u16 vid = Le16(devDesc->idVendor);
        if (vid == 0x045Eu) return 0;
        if (devDesc->bDeviceClass == 0x08u || candidateDesc[5] == 0x08u) return 0;
        if (devDesc->bDeviceClass == 0x09u) return 0;
        if (candidateDesc[5] == 0xE0u && candidateDesc[6] == 0x01u && candidateDesc[7] == 0x01u) return 0;

        // Mandos Sony: el DualShock 3/4 usa audio propietario por HID (se excluye
        // para no chocar con la interfaz HID del mando). El DualSense / DualSense Edge
        // (0CE6/0DF2) expone UAC1 real, pero reclamarlo por defecto junto con HID-USB
        // provoca contencion EP0/isoch y desconexiones cada ~34 s (#44). Solo se
        // reclama UAC1 en DualSense si el usuario activa ds4_audio_enabled=1.
        if (vid == 0x054Cu) {
            const u16 pid = Le16(devDesc->idProduct);
            if (pid == 0x0268u || pid == 0x05C4u || pid == 0x09CCu || pid == 0x0BA0u) {
                return 0;
            }
            if ((pid == 0x0CE6u || pid == 0x0DF2u) &&
                InterlockedCompareExchange(&g_dsAudioEnabled, 0, 0) == 0) {
                return 0;
            }
        }

        // AudioStreaming (01/02) alt 0. No exigimos que sea la interfaz 0.
        if (candidateDesc[5] != 0x01u || candidateDesc[6] != 0x02u) return 0;
        if (candidateDesc[3] != 0u) return 0;

        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

static void UsbAudioAddDevice(void* device) {
    __try {
        if (!device || !g_ua.pOpenDefault || !g_ua.pAddComplete) return;
        if (InterlockedCompareExchange(&g_ua.attached, 0, 0) != 0) {
            g_ua.pAddComplete(device, STATUS_UNSUCCESSFUL);
            return;
        }

        memset(&g_ua.ctrlTrb, 0, sizeof(g_ua.ctrlTrb));
        InterlockedExchange(&g_ua.ctrlPending, 0);
        InterlockedExchange(&g_ua.ctrlStatus, 0);
        InterlockedExchange(&g_ua.closeStage, 0);
        InterlockedExchange(&g_ua.closeDone, 0);
        InterlockedExchange(&g_ua.inFlight, 0);
        InterlockedExchange(&g_ua.ready, 0);
        InterlockedExchange(&g_ua.streaming, 0);
        InterlockedExchange(&g_ua.removing, 0);
        InterlockedExchange(&g_ua.removeRequestedByUsbd, 0);
        InterlockedExchange(&g_ua.removeCompleted, 0);
        InterlockedExchange(&g_ua.head, 0);
        InterlockedExchange(&g_ua.tail, 0);
        g_ua.ep0 = 0;
        g_ua.isochHandle = 0;
        g_ua.micHandle = 0;
        g_ua.epAddr = 0;
        g_ua.vid = 0;
        g_ua.pid = 0;
        g_ua.acIfNum = 0;
        g_ua.featUnitId = 0;
        g_ua.featUnitCount = 0;
        memset(g_ua.featUnitIds, 0, sizeof(g_ua.featUnitIds));
        g_ua.ifNum = 0;
        g_ua.altSetting = 0;
        g_ua.channels = 0;
        g_ua.bitDepth = 0;
        g_ua.lastError[0] = '\0';
        g_ua.device = device;
        if (g_ua.pGetDevDesc) {
            const UsbDeviceDescriptor* dd = g_ua.pGetDevDesc(device);
            if (dd && IsMemoryAddressValid(dd) && dd->bLength >= sizeof(UsbDeviceDescriptor)) {
                g_ua.vid = Le16(dd->idVendor);
                g_ua.pid = Le16(dd->idProduct);
            }
        }

        u32 ep0 = 0;
        if (!NT_SUCCESS(g_ua.pOpenDefault(device, &ep0)) || ep0 == 0) {
            g_ua.device = NULL;
            g_ua.pAddComplete(device, STATUS_UNSUCCESSFUL);
            return;
        }
        g_ua.ep0 = ep0;
        InterlockedExchange(&g_ua.attached, 1);
        InterlockedExchange(&g_ua.needInit, 1);
        InterlockedExchange(&g_ua.addCompleted, 1);
        g_ua.pAddComplete(device, STATUS_SUCCESS);
        InterlockedExchange(&g_ua.pendingLogAttach, 1); // log diferido a TickPassive
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_ua.pAddComplete) g_ua.pAddComplete(device, STATUS_UNSUCCESSFUL);
    }
}

static void UsbAudioRemoveDevice(void* device) {
    __try {
        if (!device || device != g_ua.device) {
            if (device &&
                InterlockedCompareExchange(&g_uaParkedDevice, 0, reinterpret_cast<LONG>(device)) == reinterpret_cast<LONG>(device)) {
                if (g_ua.pRemoveComplete) g_ua.pRemoveComplete(device);
                return;
            }
            if (g_ua.pRemoveComplete && device) g_ua.pRemoveComplete(device);
            return;
        }
        InterlockedExchange(&g_ua.removeRequestedByUsbd, 1);
        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) return;
        InterlockedExchange(&g_ua.removing, 1);
        InterlockedExchange(&g_ua.ready, 0);
        InterlockedExchange(&g_ua.streaming, 0);
        InterlockedExchange(&g_ua.closeStage, 0);
        InterlockedExchange(&g_ua.closeDone, 0);
        InterlockedExchange(&g_ua.closeDeadline, static_cast<LONG>(AnyLink_NowMs() + 300u));

        // NUNCA pasar UsbIsochTrb* a UsbdCancelAsyncTransfer (layout incompatible
        // con UsbTrb; corrompe la lista async de USBD). Con ready=0 / micReady=0 /
        // removing=1 los TRBs isoch completan solos en <=4 ms sin rearmarse.
        InterlockedExchange(&g_ua.micReady, 0);
        if (g_ua.pCancelAsync && InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0) {
            g_ua.pCancelAsync(&g_ua.ctrlTrb.trb);
        }
        InterlockedExchange(&g_ua.pendingLogDetach, 1); // log diferido a TickPassive
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (g_ua.pRemoveComplete) g_ua.pRemoveComplete(device);
    }
}

} // namespace

// Anillo de salida, antes de tocar el dispositivo. Sin sitio, el dispositivo se queda
// acoplado y quieto, y se vuelve a mirar cada pocos segundos.
static MemWait g_memWait;
static bool AudioMemoryReady() {
    if (OnceBuffer_Get(g_ringMem)) return true;
    const u32 need = kRingBytes + kMicRingShorts * sizeof(short);
    if (!Health_MayOpen("Audio USB", LT_MEM_LOW_AUDIO, g_memWait, need, false)) return false;
    if (OnceBuffer_Ensure(g_ringMem, kRingBytes)) {
        MemWait_Clear(g_memWait);
        return true;
    }
    Health_NoMemory("Audio USB", LT_MEM_LOW_AUDIO, g_memWait, kRingBytes);
    return false;
}

int UsbAudio_TakeMemory(void** out) {
    out[0] = OnceBuffer_Take(g_ringMem);
    out[1] = OnceBuffer_Take(g_micRingMem);
    return 2;
}

bool UsbAudio_Initialize() {
    if (InterlockedCompareExchange(&g_ua.initialized, 1, 0) != 0) {
        return true;
    }

    __try {
        memset(&g_ua, 0, sizeof(g_ua));
        InterlockedExchange(&g_uaParkedDevice, 0);
        g_ua.outputMode = 0;
        g_ua.volume = 100;
        g_ua.muted = 0;
        g_ua.initialized = 1;

        g_ua.pGetDevDesc    = reinterpret_cast<FnGetDeviceDescriptor>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_DEVICE_DESCRIPTOR));
        g_ua.pAddComplete   = reinterpret_cast<FnAddComplete>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_ADD_DEVICE_COMPLETE));
        g_ua.pOpenDefault   = reinterpret_cast<FnOpenDefaultEndpoint>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_OPEN_DEFAULT_ENDPOINT));
        g_ua.pOpenEndpoint  = reinterpret_cast<FnOpenEndpoint>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_OPEN_ENDPOINT));
        g_ua.pQueueAsync    = reinterpret_cast<FnQueueAsync>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_ASYNC_TRANSFER));
        g_ua.pCloseDefault  = reinterpret_cast<FnCloseDefault>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_CLOSE_DEFAULT_EP));
        g_ua.pCloseEndpoint = reinterpret_cast<FnCloseEndpoint>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_CLOSE_ENDPOINT));
        g_ua.pRemoveComplete= reinterpret_cast<FnRemoveComplete>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REMOVE_DEVICE_COMPLETE));
        g_ua.pCancelAsync   = reinterpret_cast<FnCancelAsync>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_CANCEL_ASYNC_TRANSFER));
        g_ua.pRegister      = reinterpret_cast<FnRegisterDriver>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REGISTER_DRIVER_OBJECT));
        g_ua.pUnregister    = reinterpret_cast<FnUnregisterDriver>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_UNREGISTER_DRIVER_OBJECT));
        g_ua.pQueueIsoch    = reinterpret_cast<FnQueueIsoch>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_ISOCH_TRANSFER));

        if (!g_ua.pRegister || !g_ua.pQueueIsoch || !g_ua.pOpenEndpoint || !g_ua.pOpenDefault ||
            !g_ua.pAddComplete || !g_ua.pRemoveComplete || !g_ua.pQueueAsync) {
            LogError("[USB-AUDIO] Faltan exports USBD; audio USB deshabilitado.");
            return false;
        }

        const WORD build = (IsMemoryAddressValid(XboxKrnlVersion) ? XboxKrnlVersion->Build : 0);
        if (!IsSupportedKernelBuildAudio(build)) {
            LogError("[USB-AUDIO] Kernel %u no verificado; audio USB omitido.", static_cast<unsigned>(build));
            return false;
        }

        // NO registramos un segundo USB_DRIVER_OBJECT: eso colgaba la enumeracion.
        // El audio se integra en el MISMO driver USBD del HCI mediante
        // UsbAudio_MatchInterface / UsbAudio_AddDevice / UsbAudio_RemoveDevice.
        LogInfo("[USB-AUDIO] Modulo UAC1 listo (integrado en el driver USBD del HCI).");
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[USB-AUDIO] Excepcion al inicializar: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        return false;
    }
}

void UsbAudio_Shutdown() {
    __try {
        if (g_ua.device != NULL) {
            InterlockedExchange(&g_ua.removing, 1);
            InterlockedExchange(&g_ua.ready, 0);
            InterlockedExchange(&g_ua.micReady, 0);
            InterlockedExchange(&g_ua.streaming, 0);
            if (g_ua.pCancelAsync && InterlockedCompareExchange(&g_ua.ctrlPending, 0, 0) != 0) {
                g_ua.pCancelAsync(&g_ua.ctrlTrb.trb);
            }
            InterlockedExchange(&g_ua.closeDeadline, static_cast<LONG>(AnyLink_NowMs() + 200u));
            for (int i = 0; i < 20 && g_ua.device != NULL; ++i) {
                AdvanceClose();
                Sleep(10);
            }
            if (g_ua.device != NULL) {
                if (InterlockedCompareExchange(&g_ua.removeRequestedByUsbd, 0, 0) != 0) {
                    void* dev = g_ua.device;
                    g_ua.device = NULL;
                    if (g_ua.pRemoveComplete) g_ua.pRemoveComplete(dev);
                } else {
                    InterlockedExchange(&g_uaParkedDevice, reinterpret_cast<LONG>(g_ua.device));
                    g_ua.device = NULL;
                }
            }
        }
        InterlockedExchange(&g_ua.initialized, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar en shutdown.
    }
}

// Reintentos del arranque: recien encendida la consola un DAC puede no contestar, y tras
// soltarlo no se vuelve a ofrecer (#38).
static const int kInitTries = 4;
static const DWORD kInitRetryMs = 1500u;
static int   g_initTries = 0;
static DWORD g_initAtMs = 0u;

void UsbAudio_TickPassive() {
    __try {
        // Logs diferidos: los callbacks USB no pueden hacer I/O/CRT (DISPATCH_LEVEL).
        if (InterlockedExchange(&g_ua.pendingLogAttach, 0) != 0) {
            MemWait_Clear(g_memWait);       // conexion nueva: se vuelve a avisar
            g_initTries = 0;
            LogInfo("[USB-AUDIO] Dispositivo de audio USB acoplado; inicializando UAC1...");
        }
        if (InterlockedExchange(&g_ua.pendingLogDetach, 0) != 0) {
            LogInfo("[USB-AUDIO] Desconectando dispositivo de audio USB...");
        }

        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) {
            InterlockedExchange(&g_ua.needInit, 0);     // se fue antes de iniciarse
        }
        if (InterlockedCompareExchange(&g_ua.needInit, 0, 0) != 0 && AudioMemoryReady() &&
            (g_initTries == 0 || AnyLink_NowMs() - g_initAtMs >= kInitRetryMs)) {
            if (InterlockedExchange(&g_ua.needInit, 0) != 0) {
                g_ua.lastError[0] = '\0';
                if (RunInitSequence()) {
                    g_initTries = 0;
                } else if (g_ua.lastError[0] != '\0' && ++g_initTries < kInitTries &&
                           g_ua.isochHandle == 0u && g_ua.micHandle == 0u &&
                           InterlockedCompareExchange(&g_ua.removing, 0, 0) == 0) {
                    g_initAtMs = AnyLink_NowMs();
                    LogInfo("[USB-AUDIO] %s; reintento %d.", g_ua.lastError, g_initTries);
                    InterlockedExchange(&g_ua.needInit, 1);
                } else {
                    if (g_ua.lastError[0] == '\0') {
                        _snprintf(g_ua.lastError, sizeof(g_ua.lastError) - 1, "Inicializacion UAC fallida");
                    }
                    LogError("[USB-AUDIO] %s", g_ua.lastError);
                    InterlockedExchange(&g_ua.ready, 0);
                    InterlockedExchange(&g_ua.streaming, 0);
                    // Liberar el dispositivo para no dejarlo reclamado.
                    InterlockedExchange(&g_ua.removing, 1);
                    InterlockedExchange(&g_ua.closeStage, 0);
                    InterlockedExchange(&g_ua.closeDone, 0);
                    InterlockedExchange(&g_ua.closeDeadline, static_cast<LONG>(AnyLink_NowMs() + 200u));
                }
            }
        }

        if (InterlockedCompareExchange(&g_ua.removing, 0, 0) != 0) {
            AdvanceClose();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[USB-AUDIO] Excepcion en TickPassive: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
}

bool UsbAudio_PushStereo16(const short* pcm, u32 frames) {
    if (!pcm || frames == 0) return false;
    if (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0) return false;
    if (!UsbAudio_IsUsbRouteEnabled()) return false;
    u8* const ring = static_cast<u8*>(OnceBuffer_Get(g_ringMem));
    if (!ring) return false;

    const u32 ch = g_ua.channels;
    if (ch == 0u || ch > 8u) return false;
    const u32 bytesPerSample = g_ua.bitDepth / 8u;
    if (bytesPerSample < 2u || bytesPerSample > 4u) return false;

    const u32 outBytes = frames * ch * bytesPerSample;
    const u32 head = static_cast<u32>(InterlockedCompareExchange(&g_ua.head, 0, 0));
    const u32 tail = static_cast<u32>(g_ua.tail);
    const u32 used = head - tail;
    if (used + outBytes > kRingBytes) {
        InterlockedIncrement(&g_ua.overruns);
        return false;
    }

    const float g = UsbAudio_GetGain();
    u32 pos = head & (kRingBytes - 1u);
    for (u32 i = 0; i < frames; ++i) {
        int l = pcm[i * 2];
        int r = pcm[i * 2 + 1];
        if (InterlockedCompareExchange(&g_ua.micMonitor, 0, 0) != 0 &&
            InterlockedCompareExchange(&g_ua.micReady, 0, 0) != 0) {
            short m = 0;
            if (ReadMicSamples(&m, 1u) == 1u) {
                const int mg = static_cast<int>(Config_GetMicGainPercent());
                const int ms = (mg <= 0) ? 0 : ((mg >= 100) ? static_cast<int>(m) : ((static_cast<int>(m) * mg) / 100));
                l += ms;
                r += ms;
            }
        }
        if (g <= 0.0f) { l = 0; r = 0; }
        else if (g != 1.0f) { l = static_cast<int>(l * g); r = static_cast<int>(r * g); }
        if (l > 32767) l = 32767;
        if (l < -32768) l = -32768;
        if (r > 32767) r = 32767;
        if (r < -32768) r = -32768;
        if (ch == 1u) {
            RingWriteSample(ring, pos, (l + r) / 2, bytesPerSample);
        } else {
            RingWriteSample(ring, pos, l, bytesPerSample);
            RingWriteSample(ring, pos, r, bytesPerSample);
            // Si el dispositivo expone mas de 2 canales, completar el frame
            // con silencio para no desalinear las muestras.
            for (u32 c = 2u; c < ch; ++c) {
                RingWriteSample(ring, pos, 0, bytesPerSample);
            }
        }
    }
    __lwsync();
    InterlockedExchange(&g_ua.head, static_cast<LONG>(head + outBytes));
    return true;
}

u8 UsbAudio_GetChannels() {
    if (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0) return 0;
    return g_ua.channels;
}

size_t UsbAudio_ReadMic16(short* dst, u32 maxSamples) {
    if (InterlockedCompareExchange(&g_ua.micReady, 0, 0) == 0) return 0;
    return ReadMicSamples(dst, maxSamples);
}

u16 UsbAudio_GetMicLevel() {
    if (InterlockedCompareExchange(&g_ua.micReady, 0, 0) == 0) return 0;
    LONG peak = InterlockedCompareExchange(&g_ua.micPeak, 0, 0);
    const DWORD now = AnyLink_NowMs();
    if (peak > 0 && (now - g_ua.micPeakTick) >= 60u) {
        peak = (peak * 7) / 10;
        InterlockedExchange(&g_ua.micPeak, peak);
        g_ua.micPeakTick = now;
    }
    return static_cast<u16>(peak < 0 ? 0 : (peak > 32767 ? 32767 : peak));
}

bool UsbAudio_IsMicReady() {
    return InterlockedCompareExchange(&g_ua.micReady, 0, 0) != 0;
}

void UsbAudio_SetMicMonitor(bool enabled) {
    InterlockedExchange(&g_ua.micMonitor, enabled ? 1 : 0);
}

bool UsbAudio_IsMicMonitor() {
    return InterlockedCompareExchange(&g_ua.micMonitor, 0, 0) != 0;
}

// Envia 6 canales MEC (FL,FR,FC,LFE,BL,BR) al dispositivo, adaptando el numero
// de canales detectado: 1 (mono), 2, 3 (2.1), 4 (3.1), 5 (4.1), 6 (5.1),
// 7 (6.1), 8 (7.1). El volumen USB se aplica aqui.
bool UsbAudio_PushSurround16(const short* pcm6, u32 frames) {
    if (!pcm6 || frames == 0) return false;
    if (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0) return false;
    if (!UsbAudio_IsUsbRouteEnabled()) return false;
    u8* const ring = static_cast<u8*>(OnceBuffer_Get(g_ringMem));
    if (!ring) return false;

    const u32 ch = g_ua.channels;
    if (ch == 0u || ch > 8u) return false;
    const u32 bytesPerSample = g_ua.bitDepth / 8u;
    if (bytesPerSample < 2u || bytesPerSample > 4u) return false;

    const u32 outBytes = frames * ch * bytesPerSample;
    const u32 head = static_cast<u32>(InterlockedCompareExchange(&g_ua.head, 0, 0));
    const u32 tail = static_cast<u32>(g_ua.tail);
    if ((head - tail) + outBytes > kRingBytes) {
        InterlockedIncrement(&g_ua.overruns);
        return false;
    }

    const float g = UsbAudio_GetGain();
    u32 pos = head & (kRingBytes - 1u);
    for (u32 i = 0; i < frames; ++i) {
        const short* s6 = pcm6 + i * 6;
        int v[6];
        for (int c = 0; c < 6; ++c) {
            int x = s6[c];
            if (g <= 0.0f) x = 0;
            else if (g != 1.0f) x = static_cast<int>(x * g);
            if (x > 32767) x = 32767;
            if (x < -32768) x = -32768;
            v[c] = x;
        }
        switch (ch) {
            case 1: {
                int m = (v[0] + v[1] + v[2] + v[4] + v[5]) / 5;
                RingWriteSample(ring, pos, m, bytesPerSample);
                break;
            }
            case 2: {
                int l = v[0] + ((v[2] * 46341) >> 16) + ((v[3] * 22938) >> 16) + (v[4] >> 1);
                int r = v[1] + ((v[2] * 46341) >> 16) + ((v[3] * 22938) >> 16) + (v[5] >> 1);
                if (l > 32767) l = 32767; if (l < -32768) l = -32768;
                if (r > 32767) r = 32767; if (r < -32768) r = -32768;
                RingWriteSample(ring, pos, l, bytesPerSample);
                RingWriteSample(ring, pos, r, bytesPerSample);
                break;
            }
            case 3: // 2.1: FL,FR,LFE
                RingWriteSample(ring, pos, v[0], bytesPerSample);
                RingWriteSample(ring, pos, v[1], bytesPerSample);
                RingWriteSample(ring, pos, v[3], bytesPerSample);
                break;
            case 4: // 3.1: FL,FR,FC,LFE
                RingWriteSample(ring, pos, v[0], bytesPerSample);
                RingWriteSample(ring, pos, v[1], bytesPerSample);
                RingWriteSample(ring, pos, v[2], bytesPerSample);
                RingWriteSample(ring, pos, v[3], bytesPerSample);
                break;
            case 5: // 4.1: FL,FR,BL,BR,LFE
                RingWriteSample(ring, pos, v[0], bytesPerSample);
                RingWriteSample(ring, pos, v[1], bytesPerSample);
                RingWriteSample(ring, pos, v[4], bytesPerSample);
                RingWriteSample(ring, pos, v[5], bytesPerSample);
                RingWriteSample(ring, pos, v[3], bytesPerSample);
                break;
            case 6: // 5.1: FL,FR,FC,LFE,BL,BR
                RingWriteSample(ring, pos, v[0], bytesPerSample);
                RingWriteSample(ring, pos, v[1], bytesPerSample);
                RingWriteSample(ring, pos, v[2], bytesPerSample);
                RingWriteSample(ring, pos, v[3], bytesPerSample);
                RingWriteSample(ring, pos, v[4], bytesPerSample);
                RingWriteSample(ring, pos, v[5], bytesPerSample);
                break;
            case 7: { // 6.1: FL,FR,FC,LFE,BL,BR,BC
                int bc = (v[4] + v[5]) / 2;
                RingWriteSample(ring, pos, v[0], bytesPerSample);
                RingWriteSample(ring, pos, v[1], bytesPerSample);
                RingWriteSample(ring, pos, v[2], bytesPerSample);
                RingWriteSample(ring, pos, v[3], bytesPerSample);
                RingWriteSample(ring, pos, v[4], bytesPerSample);
                RingWriteSample(ring, pos, v[5], bytesPerSample);
                RingWriteSample(ring, pos, bc, bytesPerSample);
                break;
            }
            case 8: // 7.1: FL,FR,FC,LFE,BL,BR,SL,SR (BL/BR tambien como side)
                RingWriteSample(ring, pos, v[0], bytesPerSample);
                RingWriteSample(ring, pos, v[1], bytesPerSample);
                RingWriteSample(ring, pos, v[2], bytesPerSample);
                RingWriteSample(ring, pos, v[3], bytesPerSample);
                RingWriteSample(ring, pos, v[4], bytesPerSample);
                RingWriteSample(ring, pos, v[5], bytesPerSample);
                RingWriteSample(ring, pos, v[4], bytesPerSample);
                RingWriteSample(ring, pos, v[5], bytesPerSample);
                break;
            default:
                break;
        }
    }
    __lwsync();
    InterlockedExchange(&g_ua.head, static_cast<LONG>(head + outBytes));
    return true;
}

void UsbAudio_GetStatus(UsbAudioRuntimeStatus& out) {
    memset(&out, 0, sizeof(out));
    out.enabled     = (InterlockedCompareExchange(&g_usbAudioEnabled, 0, 0) != 0);
    out.attached    = (InterlockedCompareExchange(&g_ua.attached, 0, 0) != 0);
    out.ready       = (InterlockedCompareExchange(&g_ua.ready, 0, 0) != 0);
    out.streaming   = (InterlockedCompareExchange(&g_ua.streaming, 0, 0) != 0);
    out.hasMic      = g_ua.hasMic;
    out.micReady    = (InterlockedCompareExchange(&g_ua.micReady, 0, 0) != 0);
    out.micLevel    = UsbAudio_GetMicLevel();
    out.vid         = g_ua.vid;
    out.pid         = g_ua.pid;
    out.sampleRate  = g_ua.sampleRate;
    out.maxPacket   = g_ua.maxPacket;
    out.channels    = g_ua.channels;
    out.bitDepth    = g_ua.bitDepth;
    out.channelMode = UsbAudio_GetChannelMode();
    out.ifNum       = g_ua.ifNum;
    out.altSetting  = g_ua.altSetting;
    out.epAddr      = g_ua.epAddr;
    out.packetsSent = static_cast<u32>(InterlockedCompareExchange(&g_ua.packetsSent, 0, 0));
    out.underruns   = static_cast<u32>(InterlockedCompareExchange(&g_ua.underruns, 0, 0));
    out.overruns    = static_cast<u32>(InterlockedCompareExchange(&g_ua.overruns, 0, 0));
    out.lastStatus  = static_cast<u32>(InterlockedCompareExchange(&g_ua.lastStatus, 0, 0));
    _snprintf(out.deviceName, sizeof(out.deviceName) - 1, "UAC%u 0x%04X:0x%04X",
              static_cast<unsigned>(g_ua.uacVersion ? g_ua.uacVersion : 1u), g_ua.vid, g_ua.pid);
    _snprintf(out.lastError, sizeof(out.lastError) - 1, "%s", g_ua.lastError);
    out.deviceName[sizeof(out.deviceName) - 1] = '\0';
    out.lastError[sizeof(out.lastError) - 1] = '\0';
}

void UsbAudio_SetOutputMode(u8 mode) {
    InterlockedExchange(&g_ua.outputMode, static_cast<LONG>(mode % 4u));
}

u8 UsbAudio_GetOutputMode() {
    return static_cast<u8>(InterlockedCompareExchange(&g_ua.outputMode, 0, 0) % 4);
}

void UsbAudio_SetChannelMode(u8 mode) {
    InterlockedExchange(&g_ua.channelMode, static_cast<LONG>(mode > 5u ? 0u : mode));
}

u8 UsbAudio_GetChannelMode() {
    return static_cast<u8>(InterlockedCompareExchange(&g_ua.channelMode, 0, 0));
}

void UsbAudio_StartChannelTest(u32 msPerChannel) {
    if (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0) return;
    u32 per = (msPerChannel ? msPerChannel : 600u) * 48u;
    if (per < 480u) per = 480u;
    InterlockedExchange(&g_ua.testChannel, 0);
    InterlockedExchange(&g_ua.testSamplesPerCh, static_cast<LONG>(per));
    InterlockedExchange(&g_ua.testSamples, static_cast<LONG>(per));
    InterlockedExchange(&g_ua.testPhase, 0);
    InterlockedExchange(&g_ua.testActive, 1);
}

bool UsbAudio_IsChannelTestActive() {
    return InterlockedCompareExchange(&g_ua.testActive, 0, 0) != 0;
}

// Rellena el buffer de 6 canales MEC con un tono en el canal actual del test.
void UsbAudio_FillChannelTest(short* pcm6, u32 frames) {
    if (!pcm6 || frames == 0) return;
    const u8 ch = g_ua.channels;
    if (ch == 0 || ch > 8) return;

    static const u8 kMap[9][8] = {
        {0,0,0,0,0,0,0,0}, // 0 (no usado)
        {0,0,0,0,0,0,0,0}, // 1 mono
        {0,1,0,0,0,0,0,0}, // 2 stereo
        {0,1,3,0,0,0,0,0}, // 3: FL,FR,LFE (2.1)
        {0,1,2,3,0,0,0,0}, // 4: FL,FR,FC,LFE (3.1)
        {0,1,4,5,3,0,0,0}, // 5: FL,FR,BL,BR,LFE (4.1)
        {0,1,2,3,4,5,0,0}, // 6: 5.1
        {0,1,2,3,4,5,4,0}, // 7: 6.1
        {0,1,2,3,4,5,4,5}  // 8: 7.1
    };

    u32 phase = static_cast<u32>(InterlockedCompareExchange(&g_ua.testPhase, 0, 0));
    LONG remaining = InterlockedCompareExchange(&g_ua.testSamples, 0, 0);
    LONG chIdx = InterlockedCompareExchange(&g_ua.testChannel, 0, 0);
    const LONG per = InterlockedCompareExchange(&g_ua.testSamplesPerCh, 0, 0);

    for (u32 i = 0; i < frames; ++i) {
        if (remaining <= 0) {
            ++chIdx;
            if (chIdx >= static_cast<LONG>(ch)) {
                InterlockedExchange(&g_ua.testActive, 0);
                memset(pcm6 + i * 6, 0, static_cast<size_t>(frames - i) * 6u * sizeof(short));
                break;
            }
            remaining = per;
            phase = 0;
        }
        const double t = static_cast<double>(phase) * (2.0 * 3.14159265358979323846 / 4294967296.0);
        const short s = static_cast<short>(9000.0 * sin(t));
        phase += 39370534u; // 440 Hz @ 48 kHz

        short* f = pcm6 + i * 6;
        f[0] = f[1] = f[2] = f[3] = f[4] = f[5] = 0;
        const u8 mc = kMap[ch][static_cast<int>(chIdx) & 7];
        if (mc < 6) f[mc] = s;
        --remaining;
    }
    InterlockedExchange(&g_ua.testPhase, static_cast<LONG>(phase));
    InterlockedExchange(&g_ua.testSamples, remaining);
    InterlockedExchange(&g_ua.testChannel, chIdx);
}

bool UsbAudio_IsUsbRouteEnabled() {
    const LONG m = InterlockedCompareExchange(&g_ua.outputMode, 0, 0);
    if (m == 2) return true;   // Solo USB
    if (m == 0) return (InterlockedCompareExchange(&g_ua.ready, 0, 0) != 0); // Auto: USB si hay DAC listo
    return false;
}

bool UsbAudio_IsBtRouteEnabled() {
    const LONG m = InterlockedCompareExchange(&g_ua.outputMode, 0, 0);
    if (m == 1) return true;   // Solo BT
    if (m == 0) return (InterlockedCompareExchange(&g_ua.ready, 0, 0) == 0); // Auto: BT si no hay USB
    return false;
}

void UsbAudio_SetVolume(u8 volumePercent) {
    if (volumePercent > 100u) volumePercent = 100u;
    InterlockedExchange(&g_ua.volume, static_cast<LONG>(volumePercent));
}

u8 UsbAudio_GetVolume() {
    return static_cast<u8>(InterlockedCompareExchange(&g_ua.volume, 0, 0));
}

void UsbAudio_SetMute(bool muted) {
    InterlockedExchange(&g_ua.muted, muted ? 1 : 0);
}

bool UsbAudio_IsMuted() {
    return InterlockedCompareExchange(&g_ua.muted, 0, 0) != 0;
}

void UsbAudio_SetEnabled(bool enabled) {
    InterlockedExchange(&g_usbAudioEnabled, enabled ? 1 : 0);
}

bool UsbAudio_IsEnabled() {
    return InterlockedCompareExchange(&g_usbAudioEnabled, 0, 0) != 0;
}

void UsbAudio_SetDualSenseAudioEnabled(bool enabled) {
    InterlockedExchange(&g_dsAudioEnabled, enabled ? 1 : 0);
}

bool UsbAudio_MatchInterface(const unsigned char* ifDesc, const void* devDesc) {
    return UsbAudioMatchDevice(ifDesc, reinterpret_cast<const UsbDeviceDescriptor*>(devDesc), NULL) != 0;
}

void UsbAudio_AddDevice(void* device) {
    UsbAudioAddDevice(device);
}

void UsbAudio_RemoveDevice(void* device) {
    UsbAudioRemoveDevice(device);
}

bool UsbAudio_IsDevice(void* device) {
    if (!device) return false;
    return device == g_ua.device ||
           reinterpret_cast<LONG>(device) == InterlockedCompareExchange(&g_uaParkedDevice, 0, 0);
}

float UsbAudio_GetGain() {
    if (InterlockedCompareExchange(&g_ua.muted, 0, 0) != 0) return 0.0f;
    const LONG v = InterlockedCompareExchange(&g_ua.volume, 0, 0);
    const float n = static_cast<float>(v) * 0.01f;
    return n * n; // curva cuadratica segura, igual que BT
}

extern "C" int UsbAudio_IsIsochActive(void) {
    if (InterlockedCompareExchange(&g_ua.initialized, 0, 0) == 0) return 0;
    return (InterlockedCompareExchange(&g_ua.ready, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_ua.micReady, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_ua.inFlight, 0, 0) > 0) ? 1 : 0;
}

#else

bool UsbAudio_Initialize() { return false; }
void UsbAudio_Shutdown() {}
int UsbAudio_TakeMemory(void**) { return 0; }
void UsbAudio_TickPassive() {}
bool UsbAudio_PushStereo16(const short*, u32) { return false; }
bool UsbAudio_PushSurround16(const short*, u32) { return false; }
u8 UsbAudio_GetChannels() { return 0; }
void UsbAudio_StartChannelTest(u32) {}
bool UsbAudio_IsChannelTestActive() { return false; }
void UsbAudio_FillChannelTest(short*, u32) {}
void UsbAudio_GetStatus(UsbAudioRuntimeStatus& out) { memset(&out, 0, sizeof(out)); }
void UsbAudio_SetOutputMode(u8) {}
u8 UsbAudio_GetOutputMode() { return 0; }
bool UsbAudio_IsUsbRouteEnabled() { return false; }
bool UsbAudio_IsBtRouteEnabled() { return true; }
void UsbAudio_SetVolume(u8) {}
u8 UsbAudio_GetVolume() { return 100; }
void UsbAudio_SetMute(bool) {}
bool UsbAudio_IsMuted() { return false; }
void UsbAudio_SetEnabled(bool) {}
bool UsbAudio_IsEnabled() { return false; }
void UsbAudio_SetDualSenseAudioEnabled(bool) {}
bool UsbAudio_MatchInterface(const unsigned char*, const void*) { return false; }
void UsbAudio_AddDevice(void*) {}
void UsbAudio_RemoveDevice(void*) {}
bool UsbAudio_IsDevice(void*) { return false; }
float UsbAudio_GetGain() { return 1.0f; }
extern "C" int UsbAudio_IsIsochActive(void) { return 0; }

#endif
