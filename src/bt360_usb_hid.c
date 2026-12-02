#include "bt360_usb_hid.h"
#include "bt360_usb_audio.h"
#include "bt360_hid_parse.h"
#include "bt360_xinput.h"
#include "bt360_remap.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include <string.h>

/*
 * BT360 Wired USB HID Controller Driver (100% static, ZERO CRT in DISPATCH_LEVEL!)
 *
 * - Runs alongside our CSR8510 Bluetooth dongle on the same UsbdRegisterDriverObject.
 * - Matches USB HID Class 0x03 / SubClass 0x00 / Protocol 0x00 (all USB gamepads:
 *   DualShock 3, DualShock 4, DualSense, Nintendo Switch Pro, Android/Generic HID).
 * - Leaves Boot Keyboards (SubClass 1, Proto 1) and Mice (SubClass 1, Proto 2) untouched.
 * - All XAM/XInput/Notify/HID-parsing runs at PASSIVE_LEVEL; CPU 2 only handles USBD I/O.
 */

#define USB_HID_MAX_SLOTS         4u
#define USB_HID_REPORT_MAX        64u
#define USB_HID_DESC_MAX          1024u
#define USB_REQ_SET_CONFIGURATION 0x09u

static __inline USHORT uh_bswap16(USHORT v) {
    return (USHORT)((v >> 8) | (v << 8));
}

typedef enum _USB_HID_INIT_STEP {
    UH_STEP_IDLE = 0,
    UH_STEP_SET_CONFIG,
    UH_STEP_DS3_PAIR_F5,
    UH_STEP_DS3_ENABLE_F4,
    UH_STEP_DS4_GET_MAC_12,
    UH_STEP_DS4_SET_KEY_13,
    UH_STEP_GET_DESC,
    UH_STEP_READY
} USB_HID_INIT_STEP;

typedef struct _USB_HID_SLOT {
    volatile BOOL     inUse;
    volatile BOOL     removing;
    volatile BOOL     ready;
    PVOID             device;
    USHORT            vid;
    USHORT            pid;
    BYTE              ifNum;
    BT360_PAD_TYPE    padType;

    /* Endpoints */
    BOOL              ep0Open;
    BOOL              intInOpen;
    BOOL              intOutOpen;
    volatile BOOL     intInPending;
    volatile BOOL     intOutBusy;
    volatile BOOL     ctrlBusy;
    BYTE              intInAddr;
    USHORT            intInMaxPkt;
    BYTE              intInInterval;
    BYTE              intOutAddr;
    USHORT            intOutMaxPkt;
    BYTE              intOutInterval;
    ULONG             intInErrCount;

    USB_HID_INIT_STEP initStep;
    BYTE              switchInitStage; /* 0=80 02, 1=80 04, 2=subcmd 03 30, 3=subcmd 30 LED, 4=done */
    uint8_t           switchCounter;
    BOOL              ds3PairedBt;
    BOOL              ds3LedPending;
    BOOL              firstReportLogged;

    /* TRBs (dedicated close TRB per endpoint — NEVER reuse an active TRB inside its own callback!) */
    USB_CONTROL_TRB   ctrlTrb;
    USB_TRB           intInTrb;
    USB_TRB           intOutTrb;
    USB_TRB           intOutCloseTrb;
    USB_TRB           intInCloseTrb;
    USB_TRB           ep0CloseTrb;
    BYTE              closeStage; /* 0=out, 1=in, 2=ep0 */
    volatile BOOL     closeInProgress;
    volatile LONG     inFlight;   /* Strict OHCI in-flight TRB counter: close ONLY when inFlight == 0! */

    /* PASSIVE <-> CPU2 state (protected by g_uhLock) */
    volatile BOOL     needAttach;
    volatile BOOL     needDetach;
    volatile BOOL     needNotifyPair;
    volatile BOOL     hasNewReport;
    uint16_t          rxLen;
    uint8_t           rxReport[USB_HID_REPORT_MAX];

    /* Generic HID Report Descriptor (dedicated copy, never aliased with DMA buffer!) */
    uint16_t          hidDescLen;
    uint8_t           hidDesc[USB_HID_DESC_MAX];

    /* Pending OUT packet (rumble / LED / Switch handshake) */
    volatile BOOL     outQueued;
    BOOL              outUseCtrlSetReport; /* DS3 USB uses Control SET_REPORT(OUTPUT, 0x01) */
    uint16_t          outLen;
    uint8_t           outBuf[USB_HID_REPORT_MAX];
    DWORD             lastIntRetryTick; /* Soft recovery timer for 2.4 GHz receivers waking from charging dock */

    /* XInput binding (PASSIVE_LEVEL only) */
    int               xinputSlot;
    uint8_t           userIndex;
} USB_HID_SLOT;

static USB_HID_SLOT g_slots[USB_HID_MAX_SLOTS];
static ULONG        g_uhLock = 0;
static KDPC_K       g_uhOutDpc;
static BOOL         g_uhDpcInit = FALSE;

static BOOL         g_localBtValid = FALSE;
static uint8_t      g_localBtAddr[6];

static volatile BOOL g_ds4PairReady = FALSE;
static uint8_t       g_ds4PairAddr[6];
static uint8_t       g_ds4PairKey[16];

/* 128-byte Xenon L2 cache-line aligned DMA buffers (strictly static, zero heap!) */
__declspec(align(128)) static uint8_t g_dmaCtrlBuf[USB_HID_MAX_SLOTS][USB_HID_DESC_MAX];
__declspec(align(128)) static uint8_t g_dmaInBuf[USB_HID_MAX_SLOTS][USB_HID_REPORT_MAX];
__declspec(align(128)) static uint8_t g_dmaOutBuf[USB_HID_MAX_SLOTS][USB_HID_REPORT_MAX];

/* Forward declarations */
static VOID OnCtrlComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnIntInComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnIntOutComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnCloseComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID advance_close_chain(int idx);
static VOID try_begin_close_if_idle(int idx);

static int find_slot_by_device(PVOID dev) {
    int i;
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (g_slots[i].inUse && g_slots[i].device == dev) {
            return i;
        }
    }
    return -1;
}

static int find_slot_by_ctrl(PUSB_TRB trb) {
    int i;
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (&g_slots[i].ctrlTrb.trb == trb) return i;
    }
    return -1;
}

static int find_slot_by_in(PUSB_TRB trb) {
    int i;
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (&g_slots[i].intInTrb == trb) return i;
    }
    return -1;
}

static int find_slot_by_out(PUSB_TRB trb) {
    int i;
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (&g_slots[i].intOutTrb == trb) return i;
    }
    return -1;
}

static int find_slot_by_close(PUSB_TRB trb) {
    int i;
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (&g_slots[i].intOutCloseTrb == trb ||
            &g_slots[i].intInCloseTrb  == trb ||
            &g_slots[i].ep0CloseTrb    == trb) {
            return i;
        }
    }
    return -1;
}

static VOID submit_ctrl(int idx, BYTE reqType, BYTE req, USHORT val, USHORT index, USHORT len, PVOID buf) {
    USB_HID_SLOT* s = &g_slots[idx];
    if (s->removing || !s->inUse || !s->ep0Open || s->ctrlBusy) return;

    s->ctrlTrb.trb.callback      = OnCtrlComplete;
    s->ctrlTrb.trb.savedEndpoint = s->ctrlTrb.trb.endpoint;
    s->ctrlTrb.trb.flags         = 1;
    s->ctrlTrb.trb.buffer        = buf;
    s->ctrlTrb.trb.length        = len;

    s->ctrlTrb.setupPacket.bmRequestType = reqType;
    s->ctrlTrb.setupPacket.bRequest      = req;
    s->ctrlTrb.setupPacket.wValue        = uh_bswap16(val);
    s->ctrlTrb.setupPacket.wIndex        = uh_bswap16(index);
    s->ctrlTrb.setupPacket.wLength       = uh_bswap16(len);

    s->ctrlBusy = TRUE;
    s->inFlight++;
    UsbdQueueAsyncTransfer(s->device, &s->ctrlTrb.trb);
}

static VOID submit_int_in(int idx) {
    USB_HID_SLOT* s = &g_slots[idx];
    ULONG len;
    if (s->removing || !s->inUse || !s->intInOpen || s->intInPending) return;

    len = s->intInMaxPkt;
    if (len == 0 || len > USB_HID_REPORT_MAX) len = USB_HID_REPORT_MAX;

    s->intInTrb.callback      = OnIntInComplete;
    s->intInTrb.savedEndpoint = s->intInTrb.endpoint;
    s->intInTrb.flags         = 1;
    s->intInTrb.buffer        = g_dmaInBuf[idx];
    s->intInTrb.length        = len;

    s->intInPending = TRUE;
    s->inFlight++;
    UsbdQueueAsyncTransfer(s->device, &s->intInTrb);
}

static VOID pump_out_on_cpu2(int idx) {
    USB_HID_SLOT* s = &g_slots[idx];
    KIRQL oldIrql;
    BOOL  hasPkt = FALSE;
    BOOL  useCtrl = FALSE;
    uint16_t len = 0;

    if (s->removing || !s->inUse || !s->ready) return;

    oldIrql = KfAcquireSpinLock(&g_uhLock);
    if (s->outQueued) {
        if (s->outUseCtrlSetReport && !s->ctrlBusy && s->ep0Open) {
            len = s->outLen;
            if (len > USB_HID_REPORT_MAX) len = USB_HID_REPORT_MAX;
            memcpy(g_dmaCtrlBuf[idx], s->outBuf, len);
            useCtrl = TRUE;
            s->outQueued = FALSE;
            hasPkt = TRUE;
        } else if (!s->outUseCtrlSetReport && !s->intOutBusy && s->intOutOpen) {
            len = s->outLen;
            if (len > USB_HID_REPORT_MAX) len = USB_HID_REPORT_MAX;
            memcpy(g_dmaOutBuf[idx], s->outBuf, len);
            useCtrl = FALSE;
            s->outQueued = FALSE;
            hasPkt = TRUE;
        }
    }
    KfReleaseSpinLock(&g_uhLock, oldIrql);

    if (!hasPkt) return;

    if (useCtrl) {
        /* HID SET_REPORT (Output, Report ID = first byte) over EP0 — keep DMA buffer 128-byte aligned! */
        uint8_t repId = g_dmaCtrlBuf[idx][0];
        uint16_t payLen = (len > 1u) ? (uint16_t)(len - 1u) : 0u;
        if (payLen > 0u) {
            memmove(&g_dmaCtrlBuf[idx][0], &g_dmaCtrlBuf[idx][1], payLen);
        }
        submit_ctrl(idx, 0x21u, 0x09u, (USHORT)(0x0200u | repId), s->ifNum, payLen, g_dmaCtrlBuf[idx]);
    } else {
        s->intOutTrb.callback      = OnIntOutComplete;
        s->intOutTrb.savedEndpoint = s->intOutTrb.endpoint;
        s->intOutTrb.flags         = 1;
        s->intOutTrb.buffer        = g_dmaOutBuf[idx];
        s->intOutTrb.length        = len;
        s->intOutBusy = TRUE;
        s->inFlight++;
        UsbdQueueAsyncTransfer(s->device, &s->intOutTrb);
    }
}

static VOID UhOutDpcRoutine(PKDPC_K Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2) {
    int i;
    (void)Dpc; (void)DeferredContext; (void)SystemArgument1; (void)SystemArgument2;
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (g_slots[i].inUse && g_slots[i].ready && !g_slots[i].removing) {
            if (g_slots[i].intInOpen && !g_slots[i].intInPending) {
                /* Re-arm Interrupt IN after 2.4 GHz receiver sleep/dock wake-up */
                g_slots[i].intInErrCount = 0;
                submit_int_in(i);
            }
            pump_out_on_cpu2(i);
        }
    }
}

static VOID queue_out_packet(int idx, const uint8_t* data, uint16_t len, BOOL useCtrl) {
    USB_HID_SLOT* s = &g_slots[idx];
    KIRQL oldIrql;

    if (len == 0 || len > USB_HID_REPORT_MAX || !s->ready || s->removing) return;

    oldIrql = KfAcquireSpinLock(&g_uhLock);
    memcpy(s->outBuf, data, len);
    s->outLen              = len;
    s->outUseCtrlSetReport = useCtrl;
    s->outQueued           = TRUE;
    KfReleaseSpinLock(&g_uhLock, oldIrql);

    if (g_uhDpcInit) {
        KeInsertQueueDpc(&g_uhOutDpc, NULL, NULL);
    }
}

static VOID open_endpoints_and_start(int idx) {
    USB_HID_SLOT* s = &g_slots[idx];
    PUSB_ENDPOINT_DESCRIPTOR ep;
    NTSTATUS st;
    ULONG interval;

    ep = UsbdGetEndpointDescriptor(s->device, 0, USB_ENDPOINT_TYPE_INTERRUPT, USB_DIRECTION_IN);
    if (ep != NULL) {
        USHORT rawMaxPkt = (USHORT)(uh_bswap16(ep->wMaxPacketSize) & 0x07FFu);
        if (rawMaxPkt == 0u) rawMaxPkt = 8u;
        if (rawMaxPkt > USB_HID_REPORT_MAX) rawMaxPkt = USB_HID_REPORT_MAX;
        s->intInAddr     = ep->bEndpointAddress;
        s->intInMaxPkt   = rawMaxPkt;
        s->intInInterval = ep->bInterval;
        interval = (s->intInInterval < 4u) ? 4u : (ULONG)s->intInInterval;
        st = UsbdOpenEndpoint(s->device, USB_ENDPOINT_TYPE_INTERRUPT,
                              s->intInAddr, s->intInMaxPkt, interval, &s->intInTrb.endpoint);
        if (NT_SUCCESS(st)) {
            s->intInOpen = TRUE;
        }
    }

    /* Phase 1: Do NOT open Interrupt OUT (0x02) for DualShock 3 (uses EP0 SET_REPORT only -> less OHCI surface!) */
    if (s->padType != BT_PAD_DS3) {
        ep = UsbdGetEndpointDescriptor(s->device, 0, USB_ENDPOINT_TYPE_INTERRUPT, USB_DIRECTION_OUT);
        if (ep != NULL) {
            s->intOutAddr     = ep->bEndpointAddress;
            s->intOutMaxPkt   = (USHORT)(uh_bswap16(ep->wMaxPacketSize) & 0x07FFu);
            s->intOutInterval = ep->bInterval;
            interval = (s->intOutInterval < 4u) ? 4u : (ULONG)s->intOutInterval;
            st = UsbdOpenEndpoint(s->device, USB_ENDPOINT_TYPE_INTERRUPT,
                                  s->intOutAddr, s->intOutMaxPkt, interval, &s->intOutTrb.endpoint);
            if (NT_SUCCESS(st)) {
                s->intOutOpen = TRUE;
            }
        }
    }

    if (!s->intInOpen) {
        BtLog_Printf("USB HID ERR: No se encontro endpoint Interrupt IN para %04X:%04X",
                     (unsigned)s->vid, (unsigned)s->pid);
        return;
    }

    s->initStep      = UH_STEP_READY;
    s->ready         = TRUE;
    s->intInErrCount = 0;
    s->needAttach    = TRUE;
    BtLog_Printf("USB HID OK: %s (%04X:%04X) listo por cable (IN=0x%02X OUT=0x%02X)!",
                 BtHid_PadTypeName(s->padType), (unsigned)s->vid, (unsigned)s->pid,
                 (unsigned)s->intInAddr, (unsigned)(s->intOutOpen ? s->intOutAddr : 0));

    submit_int_in(idx);

    /* Kick off Switch Pro USB handshake (0x80 0x02) immediately if Nintendo Switch Pro */
    if (s->padType == BT_PAD_SWITCH_PRO && s->intOutOpen) {
        static const uint8_t swHandshake[2] = { 0x80u, 0x02u };
        s->switchInitStage = 0;
        memcpy(g_dmaOutBuf[idx], swHandshake, 2);
        s->intOutTrb.callback      = OnIntOutComplete;
        s->intOutTrb.savedEndpoint = s->intOutTrb.endpoint;
        s->intOutTrb.flags         = 1;
        s->intOutTrb.buffer        = g_dmaOutBuf[idx];
        s->intOutTrb.length        = 2;
        s->intOutBusy = TRUE;
        s->inFlight++;
        UsbdQueueAsyncTransfer(s->device, &s->intOutTrb);
    }
}

static VOID OnCtrlComplete(PUSB_TRB Trb, NTSTATUS Status) {
    int idx = find_slot_by_ctrl(Trb);
    USB_HID_SLOT* s;
    if (idx < 0) return;
    s = &g_slots[idx];
    s->ctrlBusy = FALSE;
    if (s->inFlight > 0) s->inFlight--;
    if (s->removing) {
        try_begin_close_if_idle(idx);
        return;
    }
    if (!s->inUse) {
        return;
    }

    if (s->initStep == UH_STEP_SET_CONFIG) {
        if (!NT_SUCCESS(Status)) {
            BtLog_Printf("USB HID ERR: SET_CONFIGURATION fallo 0x%08lX (%04X:%04X)",
                         (unsigned long)Status, (unsigned)s->vid, (unsigned)s->pid);
            return;
        }
        if (s->padType == BT_PAD_DS3) {
            if (g_localBtValid) {
                /* Write our CSR8510 Bluetooth dongle MAC so unplugging switches straight to BT! */
                g_dmaCtrlBuf[idx][0] = 0x01u;
                g_dmaCtrlBuf[idx][1] = 0x00u;
                memcpy(&g_dmaCtrlBuf[idx][2], g_localBtAddr, 6);
                s->initStep = UH_STEP_DS3_PAIR_F5;
                submit_ctrl(idx, 0x21u, 0x09u, 0x03F5u, s->ifNum, 8u, g_dmaCtrlBuf[idx]);
                return;
            }
            /* Wake DS3 operational mode over USB (Feature 0x03F4: 42 0C 00 00) */
            g_dmaCtrlBuf[idx][0] = 0x42u;
            g_dmaCtrlBuf[idx][1] = 0x0Cu;
            g_dmaCtrlBuf[idx][2] = 0x00u;
            g_dmaCtrlBuf[idx][3] = 0x00u;
            s->initStep = UH_STEP_DS3_ENABLE_F4;
            submit_ctrl(idx, 0x21u, 0x09u, 0x03F4u, s->ifNum, 4u, g_dmaCtrlBuf[idx]);
            return;
        }
        if (s->padType == BT_PAD_DS4 && g_localBtValid) {
            /* PlayStation 4 console method: read DS4 MAC (Feature 0x12), then write Host MAC + Link Key (Feature 0x13)! */
            memset(g_dmaCtrlBuf[idx], 0, 32u);
            s->initStep = UH_STEP_DS4_GET_MAC_12;
            submit_ctrl(idx, 0xA1u, 0x01u, 0x0312u, s->ifNum, 16u, g_dmaCtrlBuf[idx]);
            return;
        }
        if (s->padType == BT_PAD_GENERIC_HID) {
            /* Fetch USB HID Report Descriptor (0x2200) into static 1 KB DMA buffer */
            memset(g_dmaCtrlBuf[idx], 0, USB_HID_DESC_MAX);
            s->initStep = UH_STEP_GET_DESC;
            submit_ctrl(idx, 0x81u, 0x06u, 0x2200u, s->ifNum, 512u, g_dmaCtrlBuf[idx]);
            return;
        }
        open_endpoints_and_start(idx);
        return;
    }

    if (s->initStep == UH_STEP_DS3_PAIR_F5) {
        if (NT_SUCCESS(Status)) {
            s->ds3PairedBt    = TRUE;
            s->needNotifyPair = TRUE;
            BtLog_Printf("DS3 USB: Master BD_ADDR %02X:%02X:%02X:%02X:%02X:%02X grabado OK (listo BT + cable)!",
                         g_localBtAddr[0], g_localBtAddr[1], g_localBtAddr[2],
                         g_localBtAddr[3], g_localBtAddr[4], g_localBtAddr[5]);
        }
        /* Now wake DS3 for immediate wired USB gameplay + rumble! */
        g_dmaCtrlBuf[idx][0] = 0x42u;
        g_dmaCtrlBuf[idx][1] = 0x0Cu;
        g_dmaCtrlBuf[idx][2] = 0x00u;
        g_dmaCtrlBuf[idx][3] = 0x00u;
        s->initStep = UH_STEP_DS3_ENABLE_F4;
        submit_ctrl(idx, 0x21u, 0x09u, 0x03F4u, s->ifNum, 4u, g_dmaCtrlBuf[idx]);
        return;
    }

    if (s->initStep == UH_STEP_DS3_ENABLE_F4) {
        s->ds3LedPending = TRUE;
        open_endpoints_and_start(idx);
        return;
    }

    if (s->initStep == UH_STEP_DS4_GET_MAC_12) {
        if (NT_SUCCESS(Status) && Trb->length >= 7u) {
            uint8_t ds4Addr[6];
            uint8_t linkKey[16];
            int k;
            /* DS4 Feature 0x12 bytes [1..6] are DS4's own BD_ADDR in reverse byte order */
            ds4Addr[0] = g_dmaCtrlBuf[idx][6];
            ds4Addr[1] = g_dmaCtrlBuf[idx][5];
            ds4Addr[2] = g_dmaCtrlBuf[idx][4];
            ds4Addr[3] = g_dmaCtrlBuf[idx][3];
            ds4Addr[4] = g_dmaCtrlBuf[idx][2];
            ds4Addr[5] = g_dmaCtrlBuf[idx][1];

            /* Deterministic 16-byte Link Key derived from host + DS4 MACs (ZERO CRT!) */
            for (k = 0; k < 16; k++) {
                linkKey[k] = (uint8_t)(g_localBtAddr[k % 6] ^ ds4Addr[(k + 2) % 6] ^ (uint8_t)(0x5Au + k * 19));
            }
            memcpy(g_ds4PairAddr, ds4Addr, 6);
            memcpy(g_ds4PairKey,  linkKey, 16);

            /* Build Feature Report 0x13 (23 bytes): [0]=0x13, [1..6]=Host MAC reversed, [7..22]=Link Key */
            g_dmaCtrlBuf[idx][0] = 0x13u;
            g_dmaCtrlBuf[idx][1] = g_localBtAddr[5];
            g_dmaCtrlBuf[idx][2] = g_localBtAddr[4];
            g_dmaCtrlBuf[idx][3] = g_localBtAddr[3];
            g_dmaCtrlBuf[idx][4] = g_localBtAddr[2];
            g_dmaCtrlBuf[idx][5] = g_localBtAddr[1];
            g_dmaCtrlBuf[idx][6] = g_localBtAddr[0];
            memcpy(&g_dmaCtrlBuf[idx][7], linkKey, 16);

            BtLog_Printf("DS4 USB: MAC del mando %02X:%02X:%02X:%02X:%02X:%02X -> escribiendo Feature 0x13 (Link Key)...",
                         ds4Addr[0], ds4Addr[1], ds4Addr[2], ds4Addr[3], ds4Addr[4], ds4Addr[5]);
            s->initStep = UH_STEP_DS4_SET_KEY_13;
            submit_ctrl(idx, 0x21u, 0x09u, 0x0313u, s->ifNum, 23u, g_dmaCtrlBuf[idx]);
            return;
        }
        open_endpoints_and_start(idx);
        return;
    }

    if (s->initStep == UH_STEP_DS4_SET_KEY_13) {
        if (NT_SUCCESS(Status)) {
            g_ds4PairReady = TRUE;
            BtLog_Printf("DS4 USB: Feature 0x13 (Host MAC + Link Key) escrito OK! Desconecta USB y pulsa PS.");
        } else {
            BtLog_Printf("DS4 USB: Feature 0x13 fallo 0x%08lX (continuando modo cable USB).", (unsigned long)Status);
        }
        open_endpoints_and_start(idx);
        return;
    }

    if (s->initStep == UH_STEP_GET_DESC) {
        if (NT_SUCCESS(Status) && Trb->length > 0 && Trb->length <= USB_HID_DESC_MAX) {
            uint16_t dLen = (uint16_t)Trb->length;
            /* Trim Xbox 360 USBD trailing zero-padding so generic HID parser never sees junk zeros */
            while (dLen > 0u && g_dmaCtrlBuf[idx][dLen - 1u] == 0x00u) {
                dLen--;
            }
            if (dLen > 0u && (g_dmaCtrlBuf[idx][0] == 0x05u || g_dmaCtrlBuf[idx][0] == 0x06u)) {
                /* Reject USB headset/multimedia HID interfaces (Consumer Control 0x0C / Telephony 0x0B)
                 * that do NOT declare Gamepad (0x01/0x05) or Joystick (0x01/0x04)! */
                BOOL hasGamepad = FALSE;
                BOOL hasConsumerOrTel = FALSE;
                uint16_t k;
                for (k = 0; (uint16_t)(k + 1u) < dLen; k++) {
                    if (g_dmaCtrlBuf[idx][k] == 0x05u &&
                        (g_dmaCtrlBuf[idx][k + 1u] == 0x0Cu || g_dmaCtrlBuf[idx][k + 1u] == 0x0Bu)) {
                        hasConsumerOrTel = TRUE;
                    }
                    if (g_dmaCtrlBuf[idx][k] == 0x09u &&
                        (g_dmaCtrlBuf[idx][k + 1u] == 0x04u || g_dmaCtrlBuf[idx][k + 1u] == 0x05u)) {
                        hasGamepad = TRUE;
                    }
                }
                if (hasConsumerOrTel && !hasGamepad) {
                    BtLog_Printf("USB HID SKIP: %04X:%04X es interfaz multimedia/telefonia (sin Gamepad/Joystick), ignorando.",
                                 (unsigned)s->vid, (unsigned)s->pid);
                    s->initStep = UH_STEP_IDLE;
                    return;
                }
                {
                    KIRQL oldIrql = KfAcquireSpinLock(&g_uhLock);
                    memcpy(s->hidDesc, g_dmaCtrlBuf[idx], dLen);
                    s->hidDescLen = dLen;
                    KfReleaseSpinLock(&g_uhLock, oldIrql);
                }
                BtLog_Printf("USB HID: Descriptor generico leido (%u bytes reales) para %04X:%04X",
                             (unsigned)dLen, (unsigned)s->vid, (unsigned)s->pid);
            } else {
                s->hidDescLen = 0u;
                BtLog_Printf("USB HID: Descriptor %04X:%04X no estandar -> usando modo fallback seguro",
                             (unsigned)s->vid, (unsigned)s->pid);
            }
        }
        open_endpoints_and_start(idx);
        return;
    }

    /* Post-ready Control OUT (e.g. DS3 USB rumble/LED SET_REPORT) finished */
    pump_out_on_cpu2(idx);
}

static VOID OnIntInComplete(PUSB_TRB Trb, NTSTATUS Status) {
    int idx = find_slot_by_in(Trb);
    USB_HID_SLOT* s;
    ULONG rxLen;
    KIRQL oldIrql;

    if (idx < 0) return;
    s = &g_slots[idx];
    s->intInPending = FALSE;
    if (s->inFlight > 0) s->inFlight--;
    if (s->removing) {
        try_begin_close_if_idle(idx);
        return;
    }
    if (!s->inUse) {
        return;
    }

    if (!NT_SUCCESS(Status)) {
        if (Status != STATUS_CANCELLED && (ULONG)Status != 0xC0051011u && s->intInErrCount < 8u) {
            s->intInErrCount++;
            submit_int_in(idx);
        }
        return;
    }
    s->intInErrCount = 0;

    rxLen = Trb->length;
    if (rxLen > USB_HID_REPORT_MAX) rxLen = USB_HID_REPORT_MAX;
    if (rxLen > 0) {
        oldIrql = KfAcquireSpinLock(&g_uhLock);
        memcpy(s->rxReport, g_dmaInBuf[idx], rxLen);
        s->rxLen        = (uint16_t)rxLen;
        s->hasNewReport = TRUE;
        KfReleaseSpinLock(&g_uhLock, oldIrql);
    }

    submit_int_in(idx);
}

static VOID OnIntOutComplete(PUSB_TRB Trb, NTSTATUS Status) {
    int idx = find_slot_by_out(Trb);
    USB_HID_SLOT* s;
    (void)Status;
    if (idx < 0) return;
    s = &g_slots[idx];
    s->intOutBusy = FALSE;
    if (s->inFlight > 0) s->inFlight--;
    if (s->removing) {
        try_begin_close_if_idle(idx);
        return;
    }
    if (!s->inUse) {
        return;
    }

    /* Advance Switch Pro USB init chain: 0x80 0x02 -> 0x80 0x04 -> subcmd 0x03 0x30 */
    if (s->padType == BT_PAD_SWITCH_PRO && s->switchInitStage < 3u) {
        s->switchInitStage++;
        if (s->switchInitStage == 1u) {
            static const uint8_t hidOnly[2] = { 0x80u, 0x04u };
            memcpy(g_dmaOutBuf[idx], hidOnly, 2);
            s->intOutTrb.callback      = OnIntOutComplete;
            s->intOutTrb.savedEndpoint = s->intOutTrb.endpoint;
            s->intOutTrb.flags         = 1;
            s->intOutTrb.buffer        = g_dmaOutBuf[idx];
            s->intOutTrb.length        = 2;
            s->intOutBusy = TRUE;
            UsbdQueueAsyncTransfer(s->device, &s->intOutTrb);
            return;
        } else if (s->switchInitStage == 2u) {
            uint8_t modeArg = 0x30u;
            uint16_t len = BtHid_BuildSwitchProSubcmd(g_dmaOutBuf[idx], USB_HID_REPORT_MAX,
                                                      s->switchCounter++, 0x03u, &modeArg, 1u);
            if (len > 0) {
                s->intOutTrb.callback      = OnIntOutComplete;
                s->intOutTrb.savedEndpoint = s->intOutTrb.endpoint;
                s->intOutTrb.flags         = 1;
                s->intOutTrb.buffer        = g_dmaOutBuf[idx];
                s->intOutTrb.length        = len;
                s->intOutBusy = TRUE;
                UsbdQueueAsyncTransfer(s->device, &s->intOutTrb);
                return;
            }
        }
    }

    pump_out_on_cpu2(idx);
}

static VOID advance_close_chain(int idx) {
    USB_HID_SLOT* s = &g_slots[idx];
    if (s->closeStage == 0) {
        s->closeStage = 1;
        if (s->intOutOpen && s->device != NULL) {
            s->intOutOpen = FALSE;
            memset(&s->intOutCloseTrb, 0, sizeof(s->intOutCloseTrb));
            s->intOutCloseTrb.endpoint      = s->intOutTrb.endpoint;
            s->intOutCloseTrb.savedEndpoint = s->intOutTrb.endpoint;
            s->intOutCloseTrb.callback      = OnCloseComplete;
            UsbdQueueCloseEndpoint(s->device, &s->intOutCloseTrb);
            return;
        }
    }
    if (s->closeStage == 1) {
        s->closeStage = 2;
        if (s->intInOpen && s->device != NULL) {
            s->intInOpen = FALSE;
            memset(&s->intInCloseTrb, 0, sizeof(s->intInCloseTrb));
            s->intInCloseTrb.endpoint      = s->intInTrb.endpoint;
            s->intInCloseTrb.savedEndpoint = s->intInTrb.endpoint;
            s->intInCloseTrb.callback      = OnCloseComplete;
            UsbdQueueCloseEndpoint(s->device, &s->intInCloseTrb);
            return;
        }
    }
    if (s->closeStage == 2) {
        s->closeStage = 3;
        if (s->ep0Open && s->device != NULL) {
            s->ep0Open = FALSE;
            memset(&s->ep0CloseTrb, 0, sizeof(s->ep0CloseTrb));
            s->ep0CloseTrb.endpoint      = s->ctrlTrb.trb.endpoint;
            s->ep0CloseTrb.savedEndpoint = s->ctrlTrb.trb.endpoint;
            s->ep0CloseTrb.callback      = OnCloseComplete;
            UsbdQueueCloseDefaultEndpoint(s->device, &s->ep0CloseTrb);
            return;
        }
    }
    {
        PVOID dev = s->device;
        s->device          = NULL;
        s->ready           = FALSE;
        s->closeInProgress = FALSE;
        s->removing        = FALSE;
        s->inUse           = FALSE;
        s->inFlight        = 0;
        if (dev != NULL) {
            UsbdRemoveDeviceComplete(dev);
        }
    }
}

static VOID try_begin_close_if_idle(int idx) {
    USB_HID_SLOT* s = &g_slots[idx];
    if (!s->removing || s->closeInProgress) {
        return;
    }
    /* Strict OHCI invariant: NEVER call UsbdQueueCloseEndpoint while ANY TRB is still in flight! */
    if (s->inFlight > 0 || s->intInPending || s->intOutBusy || s->ctrlBusy) {
        return;
    }
    s->closeInProgress = TRUE;
    advance_close_chain(idx);
}

static VOID OnCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    int idx = find_slot_by_close(Trb);
    (void)Status;
    if (idx < 0) return;
    advance_close_chain(idx);
}

/* --- Public API --- */
VOID BtUsbHid_Init(VOID) {
    int i;
    memset(g_slots, 0, sizeof(g_slots));
    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        g_slots[i].xinputSlot = -1;
        g_slots[i].userIndex  = 0xFFu;
    }
    g_uhLock = 0;
    KeInitializeDpc(&g_uhOutDpc, UhOutDpcRoutine, NULL);
    g_uhOutDpc.TargetNumber = 3; /* CPU 2 */
    g_uhDpcInit = TRUE;
}

VOID BtUsbHid_SetLocalBtAddr(const uint8_t bdAddr[6], BOOL valid) {
    if (valid && bdAddr != NULL) {
        memcpy(g_localBtAddr, bdAddr, 6);
        g_localBtValid = TRUE;
    } else {
        g_localBtValid = FALSE;
    }
}

BOOL BtUsbHid_ConsumeDs4PairedKey(uint8_t outBdAddr[6], uint8_t outLinkKey[16]) {
    if (g_ds4PairReady) {
        g_ds4PairReady = FALSE;
        if (outBdAddr)  memcpy(outBdAddr,  g_ds4PairAddr, 6);
        if (outLinkKey) memcpy(outLinkKey, g_ds4PairKey,  16);
        return TRUE;
    }
    return FALSE;
}

BOOL BtUsbHid_MatchDevice(USHORT vid, USHORT pid, BYTE devClass, BYTE ifClass, BYTE ifSub, BYTE ifProto) {
    /*
     * NEVER steal native/composite XInput controllers or 2.4 GHz receivers:
     * - Any XInput interface (Class 0xFF, SubClass 0x5D, Protocol 0x01/0x02/0x03) -> WgcAddDevice native!
     * - Microsoft (045E), GameSir XInput (3537), composite IAD (devClass 0xEF).
     * - 8BitDo (2DC8) in XInput PIDs (e.g. 3106, 6012) -> let WgcAddDevice handle XInput natively;
     *   only claim 8BitDo when Interface 0 is pure HID (03/00/00) in D-Input mode!
     */
    if (ifClass == 0xFFu && ifSub == 0x5Du) {
        return FALSE;
    }
    if (ifClass == 0x01u) {
        return FALSE;
    }
    /* Block HID interfaces on composite USB headsets/speakers, EXCEPT Sony DS4/DualSense (whose if=3 is the Gamepad!) */
    if (BtUsbAudio_IsKnownAudioDevice(vid, pid) &&
        !(vid == 0x054Cu && (pid == 0x05C4u || pid == 0x09CCu || pid == 0x0CE6u || pid == 0x0DF2u))) {
        return FALSE;
    }
    if (vid == 0x045Eu || vid == 0x3537u || devClass == 0xEFu) {
        return FALSE;
    }
    if (vid == 0x2DC8u && ifClass != 0x03u) {
        return FALSE;
    }

    /* Known Sony / Nintendo USB HID controllers */
    if (vid == 0x054Cu && (pid == 0x0268u || pid == 0x05C4u || pid == 0x09CCu ||
                           pid == 0x0BA0u || pid == 0x0CE6u || pid == 0x0DF2u)) {
        return TRUE;
    }
    if (vid == 0x057Eu && pid == 0x2009u) {
        return TRUE;
    }
    /* Pure generic USB HID gamepads (Class 0x03, SubClass 0x00, Protocol 0x00 — never keyboards/mice!) */
    if (ifClass == 0x03u && ifSub == 0x00u && ifProto == 0x00u) {
        return TRUE;
    }
    return FALSE;
}

BOOL BtUsbHid_AddDevice(PVOID device, USHORT vid, USHORT pid, BYTE ifNum) {
    int idx = -1;
    int i;
    USB_HID_SLOT* s;
    NTSTATUS st;

    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        if (!g_slots[i].inUse && !g_slots[i].needDetach) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return FALSE;
    }

    s = &g_slots[idx];
    memset(s, 0, sizeof(*s));
    s->inUse      = TRUE;
    s->device     = device;
    s->vid        = vid;
    s->pid        = pid;
    s->ifNum      = ifNum;
    s->padType    = BtHid_DetectPadType(NULL, vid, pid, FALSE);
    s->xinputSlot = -1;
    s->userIndex  = 0xFFu;

    BtLog_Printf("USB HID ADD: %s (%04X:%04X) if=%u slot=%d",
                 BtHid_PadTypeName(s->padType), (unsigned)vid, (unsigned)pid, (unsigned)ifNum, idx);

    /* Open default EP0 BEFORE UsbdAddDeviceComplete (strict Xbox 360 USBD contract!) */
    st = UsbdOpenDefaultEndpoint(device, &s->ctrlTrb.trb.endpoint);
    if (!NT_SUCCESS(st)) {
        BtLog_Printf("USB HID ERR: UsbdOpenDefaultEndpoint fallo 0x%08lX", (unsigned long)st);
        s->inUse  = FALSE;
        s->device = NULL;
        UsbdAddDeviceComplete(device, st);
        return TRUE;
    }
    s->ep0Open = TRUE;
    UsbdAddDeviceComplete(device, STATUS_SUCCESS);

    s->initStep = UH_STEP_SET_CONFIG;
    submit_ctrl(idx, 0x00u, USB_REQ_SET_CONFIGURATION, 1u, 0u, 0u, NULL);
    return TRUE;
}

BOOL BtUsbHid_RemoveDevice(PVOID device) {
    int idx = find_slot_by_device(device);
    USB_HID_SLOT* s;
    if (idx < 0) {
        return FALSE;
    }
    s = &g_slots[idx];
    BtLog_Printf("USB HID REMOVE: %s (%04X:%04X) desconectado.",
                 BtHid_PadTypeName(s->padType), (unsigned)s->vid, (unsigned)s->pid);
    s->removing        = TRUE;
    s->ready           = FALSE;
    s->outQueued       = FALSE;
    s->needDetach      = TRUE;
    s->closeStage      = 0;
    s->closeInProgress = FALSE;

    /* Phase 1: Strictly cancel in-flight TRBs and wait for inFlight == 0 before closing OHCI endpoints! */
    if (s->intInPending) {
        UsbdCancelAsyncTransfer(&s->intInTrb);
    }
    if (s->intOutBusy) {
        UsbdCancelAsyncTransfer(&s->intOutTrb);
    }
    if (s->ctrlBusy) {
        UsbdCancelAsyncTransfer(&s->ctrlTrb.trb);
    }

    try_begin_close_if_idle(idx);
    return TRUE;
}

static VOID notify_usb_pad_connected(uint8_t userIndex, BT360_PAD_TYPE padType) {
    WCHAR msg[96];
    char  ascii[96];
    size_t i;
    RtlSnprintf(ascii, sizeof(ascii) - 1u, "BT360 USB: %s connected (Player %u)",
                BtHid_PadTypeName(padType), (unsigned)(userIndex + 1u));
    ascii[sizeof(ascii) - 1u] = '\0';
    for (i = 0; i < 95u && ascii[i]; i++) {
        msg[i] = (WCHAR)(unsigned char)ascii[i];
    }
    msg[i] = L'\0';
    BtXInput_Notify(msg);
}

VOID BtUsbHid_TickPassive(VOID) {
    int i;
    static uint8_t localReport[USB_HID_REPORT_MAX];
    static uint8_t rumbleBuf[USB_HID_REPORT_MAX];

    for (i = 0; i < (int)USB_HID_MAX_SLOTS; i++) {
        USB_HID_SLOT* s = &g_slots[i];

        if (s->needNotifyPair) {
            s->needNotifyPair = FALSE;
            BtXInput_Notify(L"BT360: DualShock 3 paired! Ready for USB & Bluetooth");
        }

        if (s->needDetach) {
            s->needDetach = FALSE;
            if (s->xinputSlot >= 0) {
                BtXInput_DetachSlot(s->xinputSlot);
                s->xinputSlot = -1;
                s->userIndex  = 0xFFu;
                BtXInput_Notify(L"BT360 USB: Controller disconnected");
            }
            continue;
        }

        if (s->needAttach && s->ready) {
            s->needAttach = FALSE;
            if (s->xinputSlot < 0) {
                s->xinputSlot = BtXInput_AttachSlot(&s->userIndex);
                if (s->xinputSlot >= 0) {
                    uint8_t usbId[6];
                    BtRemap_MakeUsbId(s->vid, s->pid, usbId);
                    BtXInput_SetSlotMeta(s->xinputSlot, usbId, TRUE, (uint8_t)s->padType, BtHid_PadTypeName(s->padType));
                    notify_usb_pad_connected(s->userIndex, s->padType);
                    /* Send initial LED/lightbar packet for Sony / Nintendo USB controllers */
                    if (s->padType == BT_PAD_DS3) {
                        uint16_t l = BtHid_BuildDs3LedRumble(rumbleBuf, sizeof(rumbleBuf), s->userIndex, 0u, 0u);
                        if (l > 0) queue_out_packet(i, rumbleBuf, l, TRUE);
                    } else if (s->padType == BT_PAD_DS4 && s->intOutOpen) {
                        uint16_t l = BtHid_BuildDs4UsbRumble(rumbleBuf, sizeof(rumbleBuf), 0u, 0u);
                        if (l > 0) queue_out_packet(i, rumbleBuf, l, FALSE);
                    } else if (s->padType == BT_PAD_DUALSENSE && s->intOutOpen) {
                        uint16_t l = BtHid_BuildDualSenseUsbRumble(rumbleBuf, sizeof(rumbleBuf), 0u, 0u);
                        if (l > 0) queue_out_packet(i, rumbleBuf, l, FALSE);
                    } else if (s->padType == BT_PAD_SWITCH_PRO && s->intOutOpen) {
                        uint8_t ledArg = (uint8_t)(1u << (s->userIndex & 3u));
                        uint16_t l = BtHid_BuildSwitchProSubcmd(rumbleBuf, sizeof(rumbleBuf),
                                                                s->switchCounter++, 0x30u, &ledArg, 1u);
                        if (l > 0) queue_out_packet(i, rumbleBuf, l, FALSE);
                    }
                }
            }
        }

        if (!s->ready || s->removing || s->xinputSlot < 0) {
            continue;
        }

        /* 0. If a 2.4 GHz receiver (e.g. 8BitDo Ultimate 2 dock) went idle/errored and stopped IN polling,
         * softly re-arm Interrupt IN every 500 ms so lifting it off the dock resumes immediately! */
        if (s->intInOpen && !s->intInPending && g_uhDpcInit) {
            DWORD now = GetTickCount();
            if (now - s->lastIntRetryTick >= 500u) {
                s->lastIntRetryTick = now;
                KeInsertQueueDpc(&g_uhOutDpc, NULL, NULL);
            }
        }

        /* 1. Parse latest incoming USB HID report */
        {
            KIRQL    oldIrql;
            uint16_t rLen = 0;
            uint16_t dLen = 0;
            BOOL     got = FALSE;

            oldIrql = KfAcquireSpinLock(&g_uhLock);
            if (s->hasNewReport) {
                rLen = s->rxLen;
                if (rLen > USB_HID_REPORT_MAX) rLen = USB_HID_REPORT_MAX;
                memcpy(localReport, s->rxReport, rLen);
                dLen = s->hidDescLen;
                s->hasNewReport = FALSE;
                got = TRUE;
            }
            KfReleaseSpinLock(&g_uhLock, oldIrql);

            if (got && rLen > 0) {
                XINPUT_GAMEPAD gp;
                BOOL guide = FALSE;
                if (!s->firstReportLogged) {
                    s->firstReportLogged = TRUE;
                    BtLog_Printf("USB HID: Primer reporte recibido %s id=0x%02X len=%u -> Jugador %u!",
                                 BtHid_PadTypeName(s->padType), (unsigned)localReport[0],
                                 (unsigned)rLen, (unsigned)(s->userIndex + 1u));
                }
                if (BtHid_ParseReport(s->padType, localReport, rLen,
                                      (dLen > 0) ? s->hidDesc : NULL,
                                      dLen, &gp, &guide)) {
                    BtXInput_UpdateState(s->xinputSlot, &gp, guide);
                }
            }
        }

        /* 2. Forward XInput vibration to wired USB controller motors! */
        {
            uint8_t left = 0, right = 0;
            if (BtXInput_ConsumeRumble(s->xinputSlot, &left, &right)) {
                uint16_t len = 0;
                if (s->padType == BT_PAD_DS3) {
                    len = BtHid_BuildDs3LedRumble(rumbleBuf, sizeof(rumbleBuf), s->userIndex, left, right);
                    if (len > 0) queue_out_packet(i, rumbleBuf, len, TRUE);
                } else if (s->padType == BT_PAD_DS4 && s->intOutOpen) {
                    len = BtHid_BuildDs4UsbRumble(rumbleBuf, sizeof(rumbleBuf), left, right);
                    if (len > 0) queue_out_packet(i, rumbleBuf, len, FALSE);
                } else if (s->padType == BT_PAD_DUALSENSE && s->intOutOpen) {
                    len = BtHid_BuildDualSenseUsbRumble(rumbleBuf, sizeof(rumbleBuf), left, right);
                    if (len > 0) queue_out_packet(i, rumbleBuf, len, FALSE);
                } else if (s->padType == BT_PAD_SWITCH_PRO && s->intOutOpen) {
                    len = BtHid_BuildSwitchProRumble(rumbleBuf, sizeof(rumbleBuf),
                                                     s->switchCounter++, left, right);
                    if (len > 0) queue_out_packet(i, rumbleBuf, len, FALSE);
                }
            }
        }
    }
}
