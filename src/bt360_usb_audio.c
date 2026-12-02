#include "bt360_usb_audio.h"
#include "bt360_xinput.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include <string.h>

/*
 * USB Audio Class 1.0 (UAC1) Isochronous OUT Driver for Xbox 360:
 * - 48,000 Hz, 16-bit little-endian stereo PCM = 48 frames/ms * 4 bytes = 192 bytes/ms.
 * - Uses double-buffered 128-byte aligned DMA buffers + UsbdQueueIsochTransfer (ord 895).
 * - Strict OHCI teardown: cancel -> wait inFlight == 0 -> close Isoch OUT -> close EP0 -> RemoveDeviceComplete.
 */
#define UAC_PACKET_BYTES     192u  /* 48 stereo samples * 4 bytes/sample (1 ms @ 48 kHz) */
#define UAC_RING_FRAMES      2048u /* ~42 ms static PCM ring buffer (16-bit stereo LE) */
#define UAC_DMA_SLOTS        2u

static __inline USHORT uac_bswap16(USHORT v) {
    return (USHORT)((v >> 8) | (v << 8));
}

typedef enum _UAC_INIT_STEP {
    UAC_STEP_IDLE = 0,
    UAC_STEP_SET_CONFIG,
    UAC_STEP_SET_INTERFACE,
    UAC_STEP_SET_RATE_48K,
    UAC_STEP_READY
} UAC_INIT_STEP;

typedef struct _BT_UAC_CTX {
    volatile BOOL  attached;
    volatile BOOL  ready;
    volatile BOOL  removing;
    volatile BOOL  closeInProgress;
    volatile LONG  inFlight;
    BYTE           closeStage; /* 0=isoch, 1=ep0 */

    PVOID          device;
    USHORT         vid;
    USHORT         pid;
    BYTE           ifNum;
    BYTE           isochOutAddr;
    USHORT         isochMaxPkt;

    BOOL           ep0Open;
    BOOL           isochOpen;
    volatile BOOL  ctrlBusy;
    volatile BOOL  isochBusy[UAC_DMA_SLOTS];

    UAC_INIT_STEP  initStep;
    USB_CONTROL_TRB ctrlTrb;
    USB_TRB        isochTrb[UAC_DMA_SLOTS];
    USB_TRB        isochCloseTrb;
    USB_TRB        ep0CloseTrb;

    volatile BOOL  needNotifyAttach;
    volatile BOOL  needNotifyDetach;
    volatile ULONG packetsSent;
} BT_UAC_CTX;

__declspec(align(128)) static uint8_t g_uacCtrlBuf[16];
__declspec(align(128)) static uint8_t g_uacDmaBuf[UAC_DMA_SLOTS][256];

/* Static 48 kHz 16-bit LE stereo PCM ring buffer (PASSIVE/MEC -> CPU 2 Isoch OUT) */
static uint8_t        g_uacRing[UAC_RING_FRAMES * 4u];
static volatile ULONG g_uacRingHead = 0;
static volatile ULONG g_uacRingTail = 0;
static ULONG          g_uacLock     = 0;

static BT_UAC_CTX     g_uac;
static KDPC_K         g_uacDpc;
static BOOL           g_uacDpcInit  = FALSE;
static volatile uint8_t g_outputMode = BT360_AUDIO_OUT_AUTO;

static VOID OnUacCtrlComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnUacIsochComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnUacCloseComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID uac_try_begin_close_if_idle(VOID);

static VOID uac_submit_ctrl(BYTE reqType, BYTE req, USHORT val, USHORT idx, USHORT len, PVOID buf) {
    if (g_uac.removing || !g_uac.attached || !g_uac.ep0Open || g_uac.ctrlBusy) return;
    g_uac.ctrlTrb.trb.callback      = OnUacCtrlComplete;
    g_uac.ctrlTrb.trb.savedEndpoint = g_uac.ctrlTrb.trb.endpoint;
    g_uac.ctrlTrb.trb.flags         = 1;
    g_uac.ctrlTrb.trb.buffer        = buf;
    g_uac.ctrlTrb.trb.length        = len;
    g_uac.ctrlTrb.setupPacket.bmRequestType = reqType;
    g_uac.ctrlTrb.setupPacket.bRequest      = req;
    g_uac.ctrlTrb.setupPacket.wValue        = uac_bswap16(val);
    g_uac.ctrlTrb.setupPacket.wIndex        = uac_bswap16(idx);
    g_uac.ctrlTrb.setupPacket.wLength       = uac_bswap16(len);
    g_uac.ctrlBusy = TRUE;
    g_uac.inFlight++;
    UsbdQueueAsyncTransfer(g_uac.device, &g_uac.ctrlTrb.trb);
}

static VOID uac_pump_isoch_slot(int slot) {
    KIRQL oldIrql;
    ULONG avail;
    ULONG toRead = UAC_PACKET_BYTES;
    ULONG i;

    if (g_uac.removing || !g_uac.attached || !g_uac.ready || !g_uac.isochOpen || g_uac.isochBusy[slot]) {
        return;
    }
    if (!BtUsbAudio_ShouldStream()) {
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_uacLock);
    avail = (g_uacRingHead - g_uacRingTail) % sizeof(g_uacRing);
    if (avail >= toRead) {
        for (i = 0; i < toRead; i++) {
            g_uacDmaBuf[slot][i] = g_uacRing[g_uacRingTail];
            g_uacRingTail = (g_uacRingTail + 1u) % sizeof(g_uacRing);
        }
    } else {
        /* Underrun: emit clean digital silence (zero-pop) */
        memset(g_uacDmaBuf[slot], 0, toRead);
    }
    KfReleaseSpinLock(&g_uacLock, oldIrql);

    g_uac.isochTrb[slot].savedEndpoint = g_uac.isochTrb[slot].endpoint;
    g_uac.isochTrb[slot].callback      = OnUacIsochComplete;
    g_uac.isochTrb[slot].flags         = 1;
    g_uac.isochTrb[slot].buffer        = g_uacDmaBuf[slot];
    g_uac.isochTrb[slot].length        = toRead;
    g_uac.isochBusy[slot]              = TRUE;
    g_uac.inFlight++;
    UsbdQueueIsochTransfer(g_uac.device, &g_uac.isochTrb[slot], 0u);
}

static VOID UacDpcRoutine(PKDPC_K Dpc, PVOID DeferredContext, PVOID SysArg1, PVOID SysArg2) {
    int s;
    (void)Dpc; (void)DeferredContext; (void)SysArg1; (void)SysArg2;
    for (s = 0; s < (int)UAC_DMA_SLOTS; s++) {
        uac_pump_isoch_slot(s);
    }
}

static VOID uac_advance_close_chain(VOID) {
    if (g_uac.closeStage == 0) {
        g_uac.closeStage = 1;
        if (g_uac.isochOpen && g_uac.device != NULL) {
            g_uac.isochOpen = FALSE;
            memset(&g_uac.isochCloseTrb, 0, sizeof(g_uac.isochCloseTrb));
            g_uac.isochCloseTrb.endpoint      = g_uac.isochTrb[0].endpoint;
            g_uac.isochCloseTrb.savedEndpoint = g_uac.isochTrb[0].endpoint;
            g_uac.isochCloseTrb.callback      = OnUacCloseComplete;
            UsbdQueueCloseEndpoint(g_uac.device, &g_uac.isochCloseTrb);
            return;
        }
    }
    if (g_uac.closeStage == 1) {
        g_uac.closeStage = 2;
        if (g_uac.ep0Open && g_uac.device != NULL) {
            g_uac.ep0Open = FALSE;
            memset(&g_uac.ep0CloseTrb, 0, sizeof(g_uac.ep0CloseTrb));
            g_uac.ep0CloseTrb.endpoint      = g_uac.ctrlTrb.trb.endpoint;
            g_uac.ep0CloseTrb.savedEndpoint = g_uac.ctrlTrb.trb.endpoint;
            g_uac.ep0CloseTrb.callback      = OnUacCloseComplete;
            UsbdQueueCloseDefaultEndpoint(g_uac.device, &g_uac.ep0CloseTrb);
            return;
        }
    }
    {
        PVOID dev = g_uac.device;
        g_uac.device          = NULL;
        g_uac.attached        = FALSE;
        g_uac.ready           = FALSE;
        g_uac.removing        = FALSE;
        g_uac.closeInProgress = FALSE;
        g_uac.inFlight        = 0;
        if (dev != NULL) {
            UsbdRemoveDeviceComplete(dev);
        }
    }
}

static VOID uac_try_begin_close_if_idle(VOID) {
    if (!g_uac.removing || g_uac.closeInProgress) return;
    if (g_uac.inFlight > 0 || g_uac.ctrlBusy || g_uac.isochBusy[0] || g_uac.isochBusy[1]) return;
    g_uac.closeInProgress = TRUE;
    uac_advance_close_chain();
}

static VOID OnUacCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb; (void)Status;
    uac_advance_close_chain();
}

static VOID OnUacIsochComplete(PUSB_TRB Trb, NTSTATUS Status) {
    int slot = (Trb == &g_uac.isochTrb[1]) ? 1 : 0;
    g_uac.isochBusy[slot] = FALSE;
    if (g_uac.inFlight > 0) g_uac.inFlight--;
    if (g_uac.removing) {
        uac_try_begin_close_if_idle();
        return;
    }
    if (NT_SUCCESS(Status)) {
        g_uac.packetsSent++;
        uac_pump_isoch_slot(slot);
    }
}

static VOID uac_open_isoch_and_start(VOID) {
    PUSB_ENDPOINT_DESCRIPTOR ep;
    NTSTATUS st;

    ep = UsbdGetEndpointDescriptor(g_uac.device, 0, USB_ENDPOINT_TYPE_ISOCHRONOUS, USB_DIRECTION_OUT);
    if (ep == NULL) {
        BtLog_Printf("USB AUDIO WARN: No se encontro endpoint Isochronous OUT para %04X:%04X",
                     (unsigned)g_uac.vid, (unsigned)g_uac.pid);
        return;
    }

    g_uac.isochOutAddr = ep->bEndpointAddress;
    g_uac.isochMaxPkt  = (USHORT)(uac_bswap16(ep->wMaxPacketSize) & 0x07FFu);
    if (g_uac.isochMaxPkt < UAC_PACKET_BYTES) {
        g_uac.isochMaxPkt = UAC_PACKET_BYTES;
    }

    st = UsbdOpenEndpoint(g_uac.device, USB_ENDPOINT_TYPE_ISOCHRONOUS,
                          g_uac.isochOutAddr, g_uac.isochMaxPkt, 1u, &g_uac.isochTrb[0].endpoint);
    if (!NT_SUCCESS(st)) {
        BtLog_Printf("USB AUDIO ERR: UsbdOpenEndpoint Isoch fallo 0x%08lX", (unsigned long)st);
        return;
    }

    g_uac.isochTrb[1].endpoint = g_uac.isochTrb[0].endpoint;
    g_uac.isochOpen            = TRUE;
    g_uac.initStep             = UAC_STEP_READY;
    g_uac.ready                = TRUE;
    g_uac.needNotifyAttach     = TRUE;

    BtLog_Printf("USB AUDIO OK: UAC 1.0 %04X:%04X listo (EP=0x%02X MaxPkt=%u, 48 kHz 16-bit estereo)!",
                 (unsigned)g_uac.vid, (unsigned)g_uac.pid,
                 (unsigned)g_uac.isochOutAddr, (unsigned)g_uac.isochMaxPkt);
}

static VOID OnUacCtrlComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    g_uac.ctrlBusy = FALSE;
    if (g_uac.inFlight > 0) g_uac.inFlight--;
    if (g_uac.removing) {
        uac_try_begin_close_if_idle();
        return;
    }
    if (!g_uac.attached) return;

    if (g_uac.initStep == UAC_STEP_SET_CONFIG) {
        if (!NT_SUCCESS(Status)) {
            BtLog_Printf("USB AUDIO ERR: SET_CONFIGURATION fallo 0x%08lX", (unsigned long)Status);
            return;
        }
        /* Select Alt-Setting 1 on AudioStreaming OUT interface */
        g_uac.initStep = UAC_STEP_SET_INTERFACE;
        uac_submit_ctrl(0x01u, 0x0Bu, 1u, g_uac.ifNum, 0u, NULL);
        return;
    }

    if (g_uac.initStep == UAC_STEP_SET_INTERFACE) {
        PUSB_ENDPOINT_DESCRIPTOR ep = UsbdGetEndpointDescriptor(
            g_uac.device, 0, USB_ENDPOINT_TYPE_ISOCHRONOUS, USB_DIRECTION_OUT);
        if (ep != NULL) {
            /* UAC 1.0 SET_CUR Sampling Frequency = 48000 Hz (0x00BB80 LE = 80 BB 00) */
            g_uacCtrlBuf[0] = 0x80u;
            g_uacCtrlBuf[1] = 0xBBu;
            g_uacCtrlBuf[2] = 0x00u;
            g_uac.initStep  = UAC_STEP_SET_RATE_48K;
            uac_submit_ctrl(0x22u, 0x01u, 0x0100u, (USHORT)ep->bEndpointAddress, 3u, g_uacCtrlBuf);
            return;
        }
        uac_open_isoch_and_start();
        return;
    }

    if (g_uac.initStep == UAC_STEP_SET_RATE_48K) {
        /* Even if fixed-rate 48kHz device STALLs SET_CUR, proceed to open Isoch OUT! */
        uac_open_isoch_and_start();
        return;
    }
}

/* --- Public API --- */
VOID BtUsbAudio_Init(VOID) {
    memset(&g_uac, 0, sizeof(g_uac));
    g_uacRingHead = 0;
    g_uacRingTail = 0;
    g_uacLock     = 0;
    g_outputMode  = BT360_AUDIO_OUT_AUTO;
    KeInitializeDpc(&g_uacDpc, UacDpcRoutine, NULL);
    g_uacDpc.TargetNumber = 3; /* CPU 2 */
    g_uacDpcInit = TRUE;
}

BOOL BtUsbAudio_MatchDevice(USHORT vid, USHORT pid, BYTE ifClass, BYTE ifSub, BYTE ifProto) {
    (void)pid; (void)ifProto;
    if (vid == 0x045Eu) return FALSE;
    if (g_uac.attached || g_uac.removing) return FALSE;
    /* USB Audio Class (0x01), AudioStreaming SubClass (0x02) */
    if (ifClass == 0x01u && ifSub == 0x02u) {
        return TRUE;
    }
    return FALSE;
}

BOOL BtUsbAudio_AddDevice(PVOID device, USHORT vid, USHORT pid, BYTE ifNum) {
    NTSTATUS st;
    if (g_uac.attached || g_uac.removing) return FALSE;

    memset(&g_uac, 0, sizeof(g_uac));
    g_uac.attached = TRUE;
    g_uac.device   = device;
    g_uac.vid      = vid;
    g_uac.pid      = pid;
    g_uac.ifNum    = ifNum;

    BtLog_Printf("USB AUDIO ADD: UAC 1.0 (%04X:%04X) if=%u", (unsigned)vid, (unsigned)pid, (unsigned)ifNum);

    st = UsbdOpenDefaultEndpoint(device, &g_uac.ctrlTrb.trb.endpoint);
    if (!NT_SUCCESS(st)) {
        BtLog_Printf("USB AUDIO ERR: UsbdOpenDefaultEndpoint fallo 0x%08lX", (unsigned long)st);
        g_uac.attached = FALSE;
        g_uac.device   = NULL;
        UsbdAddDeviceComplete(device, st);
        return TRUE;
    }
    g_uac.ep0Open = TRUE;
    UsbdAddDeviceComplete(device, STATUS_SUCCESS);

    g_uac.initStep = UAC_STEP_SET_CONFIG;
    uac_submit_ctrl(0x00u, 0x09u, 1u, 0u, 0u, NULL);
    return TRUE;
}

BOOL BtUsbAudio_RemoveDevice(PVOID device) {
    if (!g_uac.attached || g_uac.device != device) {
        return FALSE;
    }
    BtLog_Printf("USB AUDIO REMOVE: UAC 1.0 (%04X:%04X) desconectado.", (unsigned)g_uac.vid, (unsigned)g_uac.pid);
    g_uac.removing         = TRUE;
    g_uac.ready            = FALSE;
    g_uac.needNotifyDetach = TRUE;
    g_uac.closeStage       = 0;
    g_uac.closeInProgress  = FALSE;

    if (g_uac.isochBusy[0]) UsbdCancelAsyncTransfer(&g_uac.isochTrb[0]);
    if (g_uac.isochBusy[1]) UsbdCancelAsyncTransfer(&g_uac.isochTrb[1]);
    if (g_uac.ctrlBusy)     UsbdCancelAsyncTransfer(&g_uac.ctrlTrb.trb);

    uac_try_begin_close_if_idle();
    return TRUE;
}

BOOL BtUsbAudio_ShouldStream(VOID) {
    if (!g_uac.ready || g_uac.removing) return FALSE;
    return (g_outputMode == BT360_AUDIO_OUT_AUTO || g_outputMode == BT360_AUDIO_OUT_USB) ? TRUE : FALSE;
}

VOID BtUsbAudio_PushPcm48k(const int16_t* stereoPcm, ULONG numStereoFrames) {
    KIRQL oldIrql;
    ULONG i;
    ULONG freeBytes;
    ULONG needBytes = numStereoFrames * 4u;

    if (!BtUsbAudio_ShouldStream() || stereoPcm == NULL || numStereoFrames == 0u) {
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_uacLock);
    freeBytes = (sizeof(g_uacRing) - 1u) - ((g_uacRingHead - g_uacRingTail) % sizeof(g_uacRing));
    if (needBytes <= freeBytes) {
        for (i = 0; i < numStereoFrames; i++) {
            /* Convert big-endian PowerPC int16 to little-endian USB Audio PCM16 */
            uint16_t l = (uint16_t)stereoPcm[i * 2u];
            uint16_t r = (uint16_t)stereoPcm[i * 2u + 1u];
            g_uacRing[g_uacRingHead] = (uint8_t)(l & 0xFFu);        g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
            g_uacRing[g_uacRingHead] = (uint8_t)((l >> 8) & 0xFFu); g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
            g_uacRing[g_uacRingHead] = (uint8_t)(r & 0xFFu);        g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
            g_uacRing[g_uacRingHead] = (uint8_t)((r >> 8) & 0xFFu); g_uacRingHead = (g_uacRingHead + 1u) % sizeof(g_uacRing);
        }
    }
    KfReleaseSpinLock(&g_uacLock, oldIrql);

    if (g_uacDpcInit && (!g_uac.isochBusy[0] || !g_uac.isochBusy[1])) {
        KeInsertQueueDpc(&g_uacDpc, NULL, NULL);
    }
}

VOID BtUsbAudio_TickPassive(VOID) {
    if (g_uac.needNotifyAttach) {
        g_uac.needNotifyAttach = FALSE;
        BtXInput_Notify(L"BT360 USB Audio: Connected (48 kHz)");
    }
    if (g_uac.needNotifyDetach) {
        g_uac.needNotifyDetach = FALSE;
        BtXInput_Notify(L"BT360 USB Audio: Disconnected");
    }
}

uint8_t BtUsbAudio_GetOutputMode(VOID) {
    return g_outputMode;
}

BOOL BtUsbAudio_SetOutputMode(DWORD mode) {
    if (mode > BT360_AUDIO_OUT_OFF) return FALSE;
    g_outputMode = (uint8_t)mode;
    BtLog_Printf("AUDIO ROUTE: Modo de salida cambiado a %lu (0=Auto 1=BT 2=USB 3=Off)", (unsigned long)mode);
    return TRUE;
}

BOOL BtUsbAudio_IsAttached(VOID) {
    return g_uac.ready;
}

VOID BtUsbAudio_GetStatus(BT360_IPC_USB_AUDIO_STATUS* outStatus) {
    if (outStatus == NULL) return;
    memset(outStatus, 0, sizeof(*outStatus));
    outStatus->attached    = g_uac.ready ? 1u : 0u;
    outStatus->streaming   = BtUsbAudio_ShouldStream() ? 1u : 0u;
    outStatus->outputMode  = g_outputMode;
    outStatus->vid         = g_uac.vid;
    outStatus->pid         = g_uac.pid;
    outStatus->sampleRate  = 48000u;
    outStatus->packetsSent = g_uac.packetsSent;
    if (g_uac.ready) {
        RtlSnprintf(outStatus->deviceName, sizeof(outStatus->deviceName) - 1u,
                    "USB Audio (%04X:%04X)", (unsigned)g_uac.vid, (unsigned)g_uac.pid);
    }
}
