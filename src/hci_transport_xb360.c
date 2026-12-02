#include "hci_transport_xb360.h"
#include "bt360_usb_hid.h"
#include "bt360_usb_audio.h"
#include "bt360_bt_fw.h"
#include "bt360_detour.h"
#include "bt360_log.h"
#include "krnl_usbd.h"
#include "hci.h"
#include <string.h>

/*
 * BT360 USB HCI Transport for Xbox 360 (100% static, ZERO CRT in DISPATCH_LEVEL!)
 *
 * - Dynamically opens EP0, Interrupt IN (HCI Events), Bulk IN (ACL RX), Bulk OUT (ACL TX)
 * - Cleanly closes all 4 endpoints in RemoveDevice with zero leaks
 * - PASSIVE_LEVEL -> CPU 2 DISPATCH_LEVEL uses static spinlock-protected TX ring +
 *   non-blocking static KDPC (TargetNumber = 3 => CPU 2, NO KeCallAndWaitForDpcRoutine!)
 * - CPU 2 DISPATCH_LEVEL -> PASSIVE_LEVEL uses static spinlock-protected RX ring
 * - Also supports DualShock 3 (VID=0x054C, PID=0x0268) USB pairing by writing our
 *   dongle's BD_ADDR to HID Feature Report 0xF5 when plugged into USB!
 */

#define BT_CSR_VID                  0x0A12u
#define BT_CSR_PID                  0x0001u
#define BT_SONY_VID                 0x054Cu
#define BT_DS3_PID                  0x0268u

#define USB_REQ_SET_CONFIGURATION   0x09u

#define BT_TX_QUEUE_CAP             16u
#define BT_RX_QUEUE_CAP             24u
#define BT_MAX_PKT_BYTES            656u /* 4 B HCI ACL header + 640 B ACL payload + margin */

typedef struct _BT_PKT_SLOT {
    uint8_t  type;
    uint16_t len;
    uint8_t  data[BT_MAX_PKT_BYTES];
} BT_PKT_SLOT;

typedef struct _BT_USB_CTX {
    volatile BOOL  attached;
    volatile BOOL  ready;
    volatile BOOL  removing;
    volatile ULONG attachGen;
    PVOID          device;

    USHORT         vid;
    USHORT         pid;
    USHORT         bcdDevice;
    ULONG          speed;

    /* Control EP0 (HCI Commands) */
    BOOL           ctrlEpOpen;
    volatile BOOL  ctrlBusy;
    USB_CONTROL_TRB ctrlTrb;
    USB_TRB        ctrlCloseTrb;

    /* Interrupt IN (HCI Events) */
    BOOL           intEpFound;
    BOOL           intEpOpen;
    volatile BOOL  intPending;
    BYTE           intEpAddr;
    USHORT         intMaxPkt;
    BYTE           intInterval;
    ULONG          intErrCount;
    USB_TRB        intTrb;
    USB_TRB        intCloseTrb;

    /* Bulk IN (HCI ACL Data RX) */
    BOOL           bulkInFound;
    BOOL           bulkInOpen;
    volatile BOOL  bulkInPending;
    BYTE           bulkInAddr;
    USHORT         bulkInMaxPkt;
    ULONG          bulkInErrCount;
    USB_TRB        bulkInTrb;
    USB_TRB        bulkInCloseTrb;

    /* Bulk OUT (HCI ACL Data TX) */
    BOOL           bulkOutFound;
    BOOL           bulkOutOpen;
    volatile BOOL  bulkOutBusy;
    BYTE           bulkOutAddr;
    USHORT         bulkOutMaxPkt;
    USB_TRB        bulkOutTrb;
    USB_TRB        bulkOutCloseTrb;

    /* HCI Event reassembler (320 B so 257-byte EIR + 16-byte USB short-pkt padding = 272 B fits!) */
    uint8_t        evtAsm[320];
    uint16_t       evtAsmLen;
    uint16_t       evtExpectedLen;

    /* HCI ACL RX reassembler (4-byte ACL header + up to 640-byte payload) */
    uint8_t        aclAsm[BT_MAX_PKT_BYTES];
    uint16_t       aclAsmLen;
    uint16_t       aclExpectedLen;

    /* Local dongle BD_ADDR (for DS3 USB pairing) */
    BOOL           localBdValid;
    uint8_t        localBdAddr[6];

    /* Safe CPU 2 cancellation flags for stuck EP0/BulkOut TRBs (NEVER overwrite live TRBs!) */
    volatile BOOL  needCancelCtrl;
    volatile BOOL  needCancelBulkOut;
} BT_USB_CTX;

/* Minimal USB DualShock 3 pairing context (only active while DS3 is plugged into USB) */
typedef struct _BT_DS3_USB_CTX {
    volatile BOOL  active;
    volatile BOOL  pairedNotice;
    PVOID          device;
    BOOL           ep0Open;
    BYTE           step; /* 0=SET_CONFIG, 1=SET_REPORT_F5 */
    USB_CONTROL_TRB ctrlTrb;
    USB_TRB        closeTrb;
} BT_DS3_USB_CTX;

/* Xenon L2 cache-line aligned (128 B) DMA transfer buffers */
__declspec(align(128)) static uint8_t g_dmaCmdBuf[280];
__declspec(align(128)) static uint8_t g_dmaIntBuf[64];
__declspec(align(128)) static uint8_t g_dmaBulkInBuf[512]; /* 512 B for USB 2.0 High-Speed BT 5.x/6.0 dongles */
__declspec(align(128)) static uint8_t g_dmaBulkOutBuf[BT_MAX_PKT_BYTES];
__declspec(align(128)) static uint8_t g_dmaDs3Buf[16];

static BT_USB_CTX        g_usb;
static BT_DS3_USB_CTX    g_ds3;
static USB_DRIVER_OBJECT g_btDriver;
static KDPC_K            g_txDpc;
#define USB_MATCH_NONE 0u
#define USB_MATCH_BT   1u
#define USB_MATCH_UAC  2u
#define USB_MATCH_HID  3u

static volatile BYTE     g_lastMatchKind = USB_MATCH_NONE;
static volatile BYTE     g_lastMatchIf   = 0;
static volatile USHORT   g_lastMatchVid  = 0;
static volatile USHORT   g_lastMatchPid  = 0;

/* Lock-protected static TX queues (separate CMD & ACL so ACL never blocks HCI commands!) */
static ULONG       g_txLock = 0;
static BT_PKT_SLOT g_cmdTxQ[BT_TX_QUEUE_CAP];
static ULONG       g_cmdTxHead = 0;
static ULONG       g_cmdTxTail = 0;

static BT_PKT_SLOT g_aclTxQ[BT_TX_QUEUE_CAP];
static ULONG       g_aclTxHead = 0;
static ULONG       g_aclTxTail = 0;
static BT_PKT_SLOT g_aclMediaTxQ[BT_TX_QUEUE_CAP];
static ULONG       g_aclMediaTxHead = 0;
static ULONG       g_aclMediaTxTail = 0;

static volatile LONG g_txSentEvents   = 0;
static volatile ULONG g_ctrlDoneSeq   = 0;
static volatile ULONG g_bulkOutDoneSeq = 0;

/* Lock-protected static RX queue (CPU 2 -> PASSIVE_LEVEL BTstack thread) */
static ULONG       g_rxLock = 0;
static BT_PKT_SLOT g_rxQ[BT_RX_QUEUE_CAP];
static ULONG       g_rxHead = 0;
static ULONG       g_rxTail = 0;
static volatile ULONG g_rxDrops = 0;

/* BTstack packet handler callback (invoked ONLY at PASSIVE_LEVEL from BtUsb_PollPassive!) */
static void (*g_btstackPacketHandler)(uint8_t packet_type, uint8_t* packet, uint16_t size) = NULL;
static volatile BOOL g_transportOpen = FALSE;

/* Forward declarations */
static VOID OnControlComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnInterruptComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnBulkInComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID OnBulkOutComplete(PUSB_TRB Trb, NTSTATUS Status);
static VOID PumpTxOnCpu2(VOID);

/* Push a complete HCI Event or ACL Data packet into RX queue (CPU 2 @ DISPATCH_LEVEL) */
static VOID rx_queue_push(uint8_t pktType, const uint8_t* data, uint16_t len) {
    KIRQL oldIrql;
    ULONG nextHead;

    if (len == 0 || len > BT_MAX_PKT_BYTES) {
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_rxLock);
    nextHead = (g_rxHead + 1u) % BT_RX_QUEUE_CAP;
    if (nextHead != g_rxTail) {
        g_rxQ[g_rxHead].type = pktType;
        g_rxQ[g_rxHead].len  = len;
        memcpy(g_rxQ[g_rxHead].data, data, len);
        g_rxHead = nextHead;
    } else {
        g_rxDrops++;
    }
    KfReleaseSpinLock(&g_rxLock, oldIrql);
}

/* Arm Interrupt IN (CPU 2 @ DISPATCH_LEVEL) */
static VOID submit_interrupt_in(VOID) {
    USHORT reqLen;
    if (!g_usb.attached || g_usb.removing || !g_usb.intEpOpen) {
        return;
    }
    reqLen = g_usb.intMaxPkt;
    if (reqLen == 0 || reqLen > sizeof(g_dmaIntBuf)) {
        reqLen = 16u;
    }
    memset(g_dmaIntBuf, 0, reqLen);
    g_usb.intTrb.savedEndpoint = g_usb.intTrb.endpoint;
    g_usb.intTrb.callback      = OnInterruptComplete;
    g_usb.intTrb.flags         = 1;
    g_usb.intTrb.buffer        = g_dmaIntBuf;
    g_usb.intTrb.length        = reqLen;
    g_usb.intPending           = TRUE;
    UsbdQueueAsyncTransfer(g_usb.device, &g_usb.intTrb);
}

/* Arm Bulk IN (CPU 2 @ DISPATCH_LEVEL) */
static VOID submit_bulk_in(VOID) {
    USHORT reqLen;
    if (!g_usb.attached || g_usb.removing || !g_usb.bulkInOpen) {
        return;
    }
    reqLen = g_usb.bulkInMaxPkt;
    if (reqLen == 0 || reqLen > sizeof(g_dmaBulkInBuf)) {
        reqLen = 64u;
    }
    memset(g_dmaBulkInBuf, 0, reqLen);
    g_usb.bulkInTrb.savedEndpoint = g_usb.bulkInTrb.endpoint;
    g_usb.bulkInTrb.callback      = OnBulkInComplete;
    g_usb.bulkInTrb.flags         = 1;
    g_usb.bulkInTrb.buffer        = g_dmaBulkInBuf;
    g_usb.bulkInTrb.length        = reqLen;
    g_usb.bulkInPending           = TRUE;
    UsbdQueueAsyncTransfer(g_usb.device, &g_usb.bulkInTrb);
}

/* Drain pending HCI Command & ACL OUT queues on CPU 2 @ DISPATCH_LEVEL */
static VOID PumpTxOnCpu2(VOID) {
    KIRQL    oldIrql;
    uint16_t cmdLen = 0;
    uint16_t aclLen = 0;

    if (!g_usb.attached || g_usb.removing || !g_usb.ready) {
        return;
    }

    oldIrql = KfAcquireSpinLock(&g_txLock);

    if (!g_usb.ctrlBusy && g_usb.ctrlEpOpen && g_cmdTxTail != g_cmdTxHead) {
        cmdLen = g_cmdTxQ[g_cmdTxTail].len;
        if (cmdLen > sizeof(g_dmaCmdBuf)) {
            cmdLen = (uint16_t)sizeof(g_dmaCmdBuf);
        }
        memcpy(g_dmaCmdBuf, g_cmdTxQ[g_cmdTxTail].data, cmdLen);
        g_cmdTxTail = (g_cmdTxTail + 1u) % BT_TX_QUEUE_CAP;
        g_usb.ctrlBusy = TRUE;
    }

    if (!g_usb.bulkOutBusy && g_usb.bulkOutOpen) {
        if (g_aclTxTail != g_aclTxHead) {
            /* High-priority ACL (HID gamepads, L2CAP signaling, SDP) ALWAYS goes first! */
            aclLen = g_aclTxQ[g_aclTxTail].len;
            if (aclLen > sizeof(g_dmaBulkOutBuf)) {
                aclLen = (uint16_t)sizeof(g_dmaBulkOutBuf);
            }
            memcpy(g_dmaBulkOutBuf, g_aclTxQ[g_aclTxTail].data, aclLen);
            g_aclTxTail = (g_aclTxTail + 1u) % BT_TX_QUEUE_CAP;
            g_usb.bulkOutBusy = TRUE;
        } else if (g_aclMediaTxTail != g_aclMediaTxHead) {
            /* Low-priority ACL (A2DP media packets) drains whenever HID/Control queue is empty */
            aclLen = g_aclMediaTxQ[g_aclMediaTxTail].len;
            if (aclLen > sizeof(g_dmaBulkOutBuf)) {
                aclLen = (uint16_t)sizeof(g_dmaBulkOutBuf);
            }
            memcpy(g_dmaBulkOutBuf, g_aclMediaTxQ[g_aclMediaTxTail].data, aclLen);
            g_aclMediaTxTail = (g_aclMediaTxTail + 1u) % BT_TX_QUEUE_CAP;
            g_usb.bulkOutBusy = TRUE;
        }
    }

    KfReleaseSpinLock(&g_txLock, oldIrql);

    if (cmdLen > 0) {
        g_usb.ctrlTrb.trb.savedEndpoint         = g_usb.ctrlTrb.trb.endpoint;
        g_usb.ctrlTrb.trb.callback              = OnControlComplete;
        g_usb.ctrlTrb.trb.flags                 = 1;
        g_usb.ctrlTrb.trb.buffer                = g_dmaCmdBuf;
        g_usb.ctrlTrb.trb.length                = cmdLen;
        g_usb.ctrlTrb.setupPacket.bmRequestType = 0x20u;
        g_usb.ctrlTrb.setupPacket.bRequest      = 0x00u;
        g_usb.ctrlTrb.setupPacket.wValue        = 0x0000u;
        g_usb.ctrlTrb.setupPacket.wIndex        = 0x0000u;
        g_usb.ctrlTrb.setupPacket.wLength       = bt_bswap16(cmdLen);
        UsbdQueueAsyncTransfer(g_usb.device, &g_usb.ctrlTrb);
    }

    if (aclLen > 0) {
        g_usb.bulkOutTrb.savedEndpoint = g_usb.bulkOutTrb.endpoint;
        g_usb.bulkOutTrb.callback      = OnBulkOutComplete;
        g_usb.bulkOutTrb.flags         = 1;
        g_usb.bulkOutTrb.buffer        = g_dmaBulkOutBuf;
        g_usb.bulkOutTrb.length        = aclLen;
        UsbdQueueAsyncTransfer(g_usb.device, &g_usb.bulkOutTrb);
    }
}

/* Non-blocking DPC targeted to CPU 2 (TargetNumber = 3) */
static VOID UsbTxDpcRoutine(PKDPC_K Dpc, PVOID DeferredContext, PVOID SysArg1, PVOID SysArg2) {
    (void)Dpc;
    (void)DeferredContext;
    (void)SysArg1;
    (void)SysArg2;
    if (g_usb.attached && !g_usb.removing && g_usb.ready) {
        if (g_usb.needCancelCtrl) {
            g_usb.needCancelCtrl = FALSE;
            if (g_usb.ctrlBusy) {
                UsbdCancelAsyncTransfer(&g_usb.ctrlTrb.trb);
            }
        }
        if (g_usb.needCancelBulkOut) {
            g_usb.needCancelBulkOut = FALSE;
            if (g_usb.bulkOutBusy) {
                UsbdCancelAsyncTransfer(&g_usb.bulkOutTrb);
            }
        }
        if (g_usb.intEpOpen && !g_usb.intPending) {
            submit_interrupt_in();
        }
        if (g_usb.bulkInOpen && !g_usb.bulkInPending) {
            submit_bulk_in();
        }
    }
    PumpTxOnCpu2();
}

/* Control EP0 transfer completion (CPU 2 @ DISPATCH_LEVEL) */
static VOID OnControlComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    g_usb.ctrlBusy = FALSE;

    if (g_usb.removing || !g_usb.attached) {
        return;
    }

    if (!NT_SUCCESS(Status)) {
        BtLog_Printf("USB CTRL: Error status=0x%08lX (ready=%d)",
                     (unsigned long)Status, (int)g_usb.ready);
        if (g_usb.ready) {
            InterlockedIncrement(&g_txSentEvents);
            PumpTxOnCpu2();
        }
        return;
    }

    if (!g_usb.ready) {
        /* SET_CONFIGURATION(1) completed! Open INT IN, BULK IN, BULK OUT dynamically */
        NTSTATUS st;
        ULONG    interval;

        BtLog_Printf("USB CTRL: SET_CONFIGURATION(1) OK! Abriendo endpoints HCI...");

        if (!g_usb.intEpFound || !g_usb.bulkInFound || !g_usb.bulkOutFound) {
            BtLog_Printf("USB ERR: Faltan endpoints HCI (int=%d bin=%d bout=%d)",
                         (int)g_usb.intEpFound, (int)g_usb.bulkInFound, (int)g_usb.bulkOutFound);
            return;
        }

        interval = (g_usb.intInterval < 2u) ? 2u : (ULONG)g_usb.intInterval;
        st = UsbdOpenEndpoint(g_usb.device, USB_ENDPOINT_TYPE_INTERRUPT,
                              g_usb.intEpAddr, g_usb.intMaxPkt, interval,
                              &g_usb.intTrb.endpoint);
        if (!NT_SUCCESS(st)) {
            BtLog_Printf("USB ERR: UsbdOpenEndpoint(INT IN 0x%02X) fallo 0x%08lX",
                         (unsigned)g_usb.intEpAddr, (unsigned long)st);
            return;
        }
        g_usb.intEpOpen = TRUE;

        st = UsbdOpenEndpoint(g_usb.device, USB_ENDPOINT_TYPE_BULK,
                              g_usb.bulkInAddr, g_usb.bulkInMaxPkt, 0,
                              &g_usb.bulkInTrb.endpoint);
        if (!NT_SUCCESS(st)) {
            BtLog_Printf("USB ERR: UsbdOpenEndpoint(BULK IN 0x%02X) fallo 0x%08lX",
                         (unsigned)g_usb.bulkInAddr, (unsigned long)st);
            return;
        }
        g_usb.bulkInOpen = TRUE;

        st = UsbdOpenEndpoint(g_usb.device, USB_ENDPOINT_TYPE_BULK,
                              g_usb.bulkOutAddr, g_usb.bulkOutMaxPkt, 0,
                              &g_usb.bulkOutTrb.endpoint);
        if (!NT_SUCCESS(st)) {
            BtLog_Printf("USB ERR: UsbdOpenEndpoint(BULK OUT 0x%02X) fallo 0x%08lX",
                         (unsigned)g_usb.bulkOutAddr, (unsigned long)st);
            return;
        }
        g_usb.bulkOutOpen = TRUE;

        BtLog_Printf("USB EP OK: INT=0x%02X BULK_IN=0x%02X BULK_OUT=0x%02X listos para BTstack!",
                     (unsigned)g_usb.intEpAddr, (unsigned)g_usb.bulkInAddr, (unsigned)g_usb.bulkOutAddr);

        g_usb.intErrCount    = 0;
        g_usb.bulkInErrCount = 0;
        g_usb.evtAsmLen      = 0;
        g_usb.evtExpectedLen = 0;
        g_usb.aclAsmLen      = 0;
        g_usb.aclExpectedLen = 0;
        g_usb.ready          = TRUE;
        g_usb.attachGen++;

        submit_interrupt_in();
        submit_bulk_in();
        PumpTxOnCpu2();
        return;
    }

    /* Normal HCI Command transfer finished */
    g_ctrlDoneSeq++;
    InterlockedIncrement(&g_txSentEvents);
    PumpTxOnCpu2();
}

/* Interrupt IN transfer completion — HCI Events (CPU 2 @ DISPATCH_LEVEL) */
static VOID OnInterruptComplete(PUSB_TRB Trb, NTSTATUS Status) {
    ULONG rxLen;

    g_usb.intPending = FALSE;
    if (g_usb.removing || !g_usb.attached) {
        return;
    }

    if (!NT_SUCCESS(Status)) {
        if (Status != STATUS_CANCELLED) {
            BtLog_Printf("USB INT: Error status=0x%08lX (retry=%lu)",
                         (unsigned long)Status, (unsigned long)g_usb.intErrCount);
            if ((ULONG)Status != 0xC0051011u && g_usb.intErrCount < 8u &&
                !g_usb.removing && g_usb.attached && g_usb.intEpOpen) {
                g_usb.intErrCount++;
                submit_interrupt_in();
            }
        }
        return;
    }
    g_usb.intErrCount = 0;

    rxLen = Trb->length;
    if (rxLen > sizeof(g_dmaIntBuf)) {
        rxLen = sizeof(g_dmaIntBuf);
    }

    if (rxLen > 0) {
        if (g_usb.evtAsmLen == 0 && rxLen >= 2u) {
            g_usb.evtExpectedLen = (uint16_t)(2u + g_dmaIntBuf[1]);
        }
        if ((ULONG)g_usb.evtAsmLen + rxLen <= sizeof(g_usb.evtAsm)) {
            memcpy(&g_usb.evtAsm[g_usb.evtAsmLen], g_dmaIntBuf, rxLen);
            g_usb.evtAsmLen = (uint16_t)(g_usb.evtAsmLen + rxLen);
        } else {
            g_usb.intErrCount    = 0;
        g_usb.bulkInErrCount = 0;
        g_usb.evtAsmLen      = 0;
            g_usb.evtExpectedLen = 0;
        }
        if (g_usb.evtExpectedLen == 0 && g_usb.evtAsmLen >= 2u) {
            g_usb.evtExpectedLen = (uint16_t)(2u + g_dmaIntBuf[1]);
        }
        if (g_usb.evtExpectedLen >= 2u && g_usb.evtAsmLen >= g_usb.evtExpectedLen) {
            rx_queue_push(HCI_EVENT_PACKET, g_usb.evtAsm, g_usb.evtExpectedLen);
            g_usb.evtAsmLen      = 0;
            g_usb.evtExpectedLen = 0;
        }
    }

    if (!g_usb.removing && g_usb.attached && g_usb.intEpOpen) {
        submit_interrupt_in();
    }
}

/* Bulk IN transfer completion — HCI ACL Data (CPU 2 @ DISPATCH_LEVEL) */
static VOID OnBulkInComplete(PUSB_TRB Trb, NTSTATUS Status) {
    ULONG rxLen;

    g_usb.bulkInPending = FALSE;
    if (g_usb.removing || !g_usb.attached) {
        return;
    }

    if (!NT_SUCCESS(Status)) {
        if (Status != STATUS_CANCELLED) {
            BtLog_Printf("USB BULK IN: Error status=0x%08lX (retry=%lu)",
                         (unsigned long)Status, (unsigned long)g_usb.bulkInErrCount);
            if ((ULONG)Status != 0xC0051011u && g_usb.bulkInErrCount < 8u &&
                !g_usb.removing && g_usb.attached && g_usb.bulkInOpen) {
                g_usb.bulkInErrCount++;
                submit_bulk_in();
            }
        }
        return;
    }
    g_usb.bulkInErrCount = 0;

    rxLen = Trb->length;
    if (rxLen > sizeof(g_dmaBulkInBuf)) {
        rxLen = sizeof(g_dmaBulkInBuf);
    }

    if (rxLen > 0) {
        if ((ULONG)g_usb.aclAsmLen + rxLen <= sizeof(g_usb.aclAsm)) {
            memcpy(&g_usb.aclAsm[g_usb.aclAsmLen], g_dmaBulkInBuf, rxLen);
            g_usb.aclAsmLen = (uint16_t)(g_usb.aclAsmLen + rxLen);
        } else {
            /* Oversized ACL frame guard: reset reassembler */
            g_usb.aclAsmLen      = 0;
            g_usb.aclExpectedLen = 0;
        }

        if (g_usb.aclExpectedLen == 0 && g_usb.aclAsmLen >= 4u) {
            uint16_t payloadLen = (uint16_t)((uint16_t)g_usb.aclAsm[2] | ((uint16_t)g_usb.aclAsm[3] << 8));
            g_usb.aclExpectedLen = (uint16_t)(4u + payloadLen);
            if (g_usb.aclExpectedLen > sizeof(g_usb.aclAsm)) {
                g_usb.aclAsmLen      = 0;
                g_usb.aclExpectedLen = 0;
            }
        }

        if (g_usb.aclExpectedLen >= 4u && g_usb.aclAsmLen >= g_usb.aclExpectedLen) {
            rx_queue_push(HCI_ACL_DATA_PACKET, g_usb.aclAsm, g_usb.aclExpectedLen);
            g_usb.aclAsmLen      = 0;
            g_usb.aclExpectedLen = 0;
        }
    }

    if (!g_usb.removing && g_usb.attached && g_usb.bulkInOpen) {
        submit_bulk_in();
    }
}

/* Bulk OUT transfer completion (CPU 2 @ DISPATCH_LEVEL) */
static VOID OnBulkOutComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    g_usb.bulkOutBusy = FALSE;
    g_bulkOutDoneSeq++;

    if (!NT_SUCCESS(Status) && Status != STATUS_CANCELLED) {
        BtLog_Printf("USB BULK OUT: Error status=0x%08lX", (unsigned long)Status);
    }

    if (!g_usb.removing && g_usb.attached && g_usb.ready) {
        InterlockedIncrement(&g_txSentEvents);
        PumpTxOnCpu2();
    }
}

/* Clean 4-endpoint close chain on RemoveDevice: Bulk OUT -> Bulk IN -> INT IN -> EP0 */
static VOID OnCtrlCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    PVOID dev = g_usb.device;
    KIRQL oldIrql;
    (void)Trb;

    BtLog_Printf("USB: EP0 cerrado (0x%08lX), completando RemoveDevice.", (unsigned long)Status);

    oldIrql = KfAcquireSpinLock(&g_txLock);
    g_cmdTxHead      = g_cmdTxTail      = 0;
    g_aclTxHead      = g_aclTxTail      = 0;
    g_aclMediaTxHead = g_aclMediaTxTail = 0;
    KfReleaseSpinLock(&g_txLock, oldIrql);

    g_usb.ctrlEpOpen = FALSE;
    g_usb.ctrlBusy   = FALSE;
    g_usb.attached   = FALSE;
    g_usb.ready      = FALSE;
    g_usb.removing   = FALSE;
    g_usb.device     = NULL;

    if (dev != NULL) {
        UsbdRemoveDeviceComplete(dev);
    }
}

static VOID OnIntCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    BtLog_Printf("USB: INT IN cerrado (0x%08lX).", (unsigned long)Status);
    g_usb.intEpOpen  = FALSE;
    g_usb.intPending = FALSE;

    if (g_usb.ctrlEpOpen && g_usb.device != NULL) {
        memset(&g_usb.ctrlCloseTrb, 0, sizeof(g_usb.ctrlCloseTrb));
        g_usb.ctrlCloseTrb.endpoint      = g_usb.ctrlTrb.trb.endpoint;
        g_usb.ctrlCloseTrb.savedEndpoint = g_usb.ctrlTrb.trb.endpoint;
        g_usb.ctrlCloseTrb.callback      = OnCtrlCloseComplete;
        UsbdQueueCloseDefaultEndpoint(g_usb.device, &g_usb.ctrlCloseTrb);
    } else {
        OnCtrlCloseComplete(&g_usb.ctrlCloseTrb, STATUS_SUCCESS);
    }
}

static VOID OnBulkInCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    BtLog_Printf("USB: BULK IN cerrado (0x%08lX).", (unsigned long)Status);
    g_usb.bulkInOpen    = FALSE;
    g_usb.bulkInPending = FALSE;

    if (g_usb.intEpOpen && g_usb.device != NULL) {
        memset(&g_usb.intCloseTrb, 0, sizeof(g_usb.intCloseTrb));
        g_usb.intCloseTrb.endpoint      = g_usb.intTrb.endpoint;
        g_usb.intCloseTrb.savedEndpoint = g_usb.intTrb.endpoint;
        g_usb.intCloseTrb.callback      = OnIntCloseComplete;
        UsbdQueueCloseEndpoint(g_usb.device, &g_usb.intCloseTrb);
    } else {
        OnIntCloseComplete(&g_usb.intCloseTrb, STATUS_SUCCESS);
    }
}

static VOID OnBulkOutCloseComplete(PUSB_TRB Trb, NTSTATUS Status) {
    (void)Trb;
    BtLog_Printf("USB: BULK OUT cerrado (0x%08lX).", (unsigned long)Status);
    g_usb.bulkOutOpen = FALSE;
    g_usb.bulkOutBusy = FALSE;

    if (g_usb.bulkInOpen && g_usb.device != NULL) {
        memset(&g_usb.bulkInCloseTrb, 0, sizeof(g_usb.bulkInCloseTrb));
        g_usb.bulkInCloseTrb.endpoint      = g_usb.bulkInTrb.endpoint;
        g_usb.bulkInCloseTrb.savedEndpoint = g_usb.bulkInTrb.endpoint;
        g_usb.bulkInCloseTrb.callback      = OnBulkInCloseComplete;
        UsbdQueueCloseEndpoint(g_usb.device, &g_usb.bulkInCloseTrb);
    } else {
        OnBulkInCloseComplete(&g_usb.bulkInCloseTrb, STATUS_SUCCESS);
    }
}

/* --- USBD Driver MatchDevice / AddDevice / RemoveDevice --- */
static BOOL BtMatchDevice(
    const USB_INTERFACE_DESCRIPTOR* InterfaceDesc,
    const USB_DEVICE_DESCRIPTOR*    DeviceDesc,
    PUSB_DRIVER_OBJECT              DriverObject
) {
    USHORT vid;
    USHORT pid;
    BOOL   isCsr;
    BOOL   isBtDevClass;
    BOOL   isBtIfClass;

    (void)DriverObject;
    if (DeviceDesc == NULL) {
        return FALSE;
    }

    vid = bt_bswap16(DeviceDesc->idVendor);
    pid = bt_bswap16(DeviceDesc->idProduct);

    /* Remember ANY composite device that exposes USB Audio Class (0x01) so its volume/mute HID is NEVER claimed as a gamepad! */
    if (InterfaceDesc != NULL && InterfaceDesc->bInterfaceClass == 0x01u) {
        BtUsbAudio_RememberAudioVidPid(vid, pid);
    }

    /* Match USB Audio Class 1.0 (UAC1) headphones & speakers (Class 0x01, SubClass 0x02 AudioStreaming) */
    if (InterfaceDesc != NULL &&
        BtUsbAudio_MatchDevice(vid, pid, InterfaceDesc->bInterfaceClass,
                               InterfaceDesc->bInterfaceSubClass, InterfaceDesc->bInterfaceProtocol)) {
        g_lastMatchKind = USB_MATCH_UAC;
        g_lastMatchIf   = InterfaceDesc->bInterfaceNumber;
        g_lastMatchVid  = vid;
        g_lastMatchPid  = pid;
        BtLog_Printf("USB MATCH: UAC 1.0 AudioStreaming VID=%04X PID=%04X Dev=%02X/%02X/%02X If=%u (%02X/%02X/%02X)",
                     (unsigned)vid, (unsigned)pid,
                     (unsigned)DeviceDesc->bDeviceClass, (unsigned)DeviceDesc->bDeviceSubClass, (unsigned)DeviceDesc->bDeviceProtocol,
                     (unsigned)InterfaceDesc->bInterfaceNumber,
                     (unsigned)InterfaceDesc->bInterfaceClass, (unsigned)InterfaceDesc->bInterfaceSubClass, (unsigned)InterfaceDesc->bInterfaceProtocol);
        return TRUE;
    }

    /* Match wired USB HID controllers (DS3, DS4, DualSense, Switch Pro, Android/Generic HID).
     * Sony DS4/DualSense expose Audio UAC on if=0..2 AND Gamepad HID on if=3 simultaneously!
     * All other Audio devices (USB headsets like 3654:4A55) have their HID interfaces strictly blocked! */
    if (InterfaceDesc != NULL &&
        (((InterfaceDesc->bInterfaceNumber == 0) && !BtUsbAudio_IsKnownAudioDevice(vid, pid)) ||
         (vid == 0x054Cu && (pid == 0x05C4u || pid == 0x09CCu || pid == 0x0CE6u || pid == 0x0DF2u) &&
          InterfaceDesc->bInterfaceClass == 0x03u)) &&
        BtUsbHid_MatchDevice(vid, pid, DeviceDesc->bDeviceClass,
                             InterfaceDesc->bInterfaceClass,
                             InterfaceDesc->bInterfaceSubClass,
                             InterfaceDesc->bInterfaceProtocol)) {
        g_lastMatchKind = USB_MATCH_HID;
        g_lastMatchIf   = InterfaceDesc->bInterfaceNumber;
        g_lastMatchVid  = vid;
        g_lastMatchPid  = pid;
        return TRUE;
    }

    isCsr = (vid == BT_CSR_VID && pid == BT_CSR_PID) || BtFw_IsKnownVendorDongle(vid, pid);
    isBtDevClass = (DeviceDesc->bDeviceClass == USB_CLASS_WIRELESS &&
                    DeviceDesc->bDeviceSubClass == USB_SUBCLASS_RF_CONTROLLER &&
                    DeviceDesc->bDeviceProtocol == USB_PROTOCOL_BLUETOOTH);
    isBtIfClass = (InterfaceDesc != NULL &&
                   InterfaceDesc->bInterfaceClass == USB_CLASS_WIRELESS &&
                   InterfaceDesc->bInterfaceSubClass == USB_SUBCLASS_RF_CONTROLLER &&
                   InterfaceDesc->bInterfaceProtocol == USB_PROTOCOL_BLUETOOTH);

    if (!isCsr && !isBtDevClass && !isBtIfClass) {
        if (vid != 0x045Eu && (InterfaceDesc == NULL || InterfaceDesc->bInterfaceNumber == 0)) {
            BtLog_Printf("USB SKIP: VID=%04X PID=%04X Dev=%02X/%02X/%02X If=%02X/%02X/%02X",
                         (unsigned)vid, (unsigned)pid,
                         (unsigned)DeviceDesc->bDeviceClass,
                         (unsigned)DeviceDesc->bDeviceSubClass,
                         (unsigned)DeviceDesc->bDeviceProtocol,
                         InterfaceDesc ? (unsigned)InterfaceDesc->bInterfaceClass : 0xFFu,
                         InterfaceDesc ? (unsigned)InterfaceDesc->bInterfaceSubClass : 0xFFu,
                         InterfaceDesc ? (unsigned)InterfaceDesc->bInterfaceProtocol : 0xFFu);
        }
        return FALSE;
    }
    if (InterfaceDesc != NULL && InterfaceDesc->bInterfaceNumber != 0) {
        return FALSE;
    }
    if (g_usb.attached || g_usb.removing) {
        return FALSE;
    }

    g_lastMatchKind = USB_MATCH_BT;
    g_lastMatchIf   = InterfaceDesc ? InterfaceDesc->bInterfaceNumber : 0u;
    g_lastMatchVid  = vid;
    g_lastMatchPid  = pid;
    BtLog_Printf("USB MATCH: Dongle BT VID=%04X PID=%04X Dev=%02X/%02X/%02X If=%02X/%02X/%02X",
                 (unsigned)vid, (unsigned)pid,
                 (unsigned)DeviceDesc->bDeviceClass,
                 (unsigned)DeviceDesc->bDeviceSubClass,
                 (unsigned)DeviceDesc->bDeviceProtocol,
                 InterfaceDesc ? (unsigned)InterfaceDesc->bInterfaceClass : 0xFFu,
                 InterfaceDesc ? (unsigned)InterfaceDesc->bInterfaceSubClass : 0xFFu,
                 InterfaceDesc ? (unsigned)InterfaceDesc->bInterfaceProtocol : 0xFFu);
    return TRUE;
}

static VOID BtAddDevice(PVOID DeviceHandle) {
    PUSB_DEVICE_DESCRIPTOR   devDesc;
    PUSB_ENDPOINT_DESCRIPTOR epIntIn;
    PUSB_ENDPOINT_DESCRIPTOR epBulkIn;
    PUSB_ENDPOINT_DESCRIPTOR epBulkOut;
    NTSTATUS                 st;
    USHORT                   vid = 0;
    USHORT                   pid = 0;
    BOOL                     isBtDongle = FALSE;

    devDesc = UsbdGetDeviceDescriptor(DeviceHandle);
    if (devDesc != NULL) {
        vid = bt_bswap16(devDesc->idVendor);
        pid = bt_bswap16(devDesc->idProduct);
    }

    epIntIn   = UsbdGetEndpointDescriptor(DeviceHandle, 0, USB_ENDPOINT_TYPE_INTERRUPT, USB_DIRECTION_IN);
    epBulkIn  = UsbdGetEndpointDescriptor(DeviceHandle, 0, USB_ENDPOINT_TYPE_BULK,      USB_DIRECTION_IN);
    epBulkOut = UsbdGetEndpointDescriptor(DeviceHandle, 0, USB_ENDPOINT_TYPE_BULK,      USB_DIRECTION_OUT);

    /* Recognize BT dongles matched by known VID/PID, DeviceClass E0/01/01, OR Interface 0 E0/01/01 (BT 3.0-6.0)! */
    if ((vid == BT_CSR_VID && pid == BT_CSR_PID) ||
        BtFw_IsKnownVendorDongle(vid, pid) ||
        (devDesc != NULL && devDesc->bDeviceClass == USB_CLASS_WIRELESS &&
         devDesc->bDeviceSubClass == USB_SUBCLASS_RF_CONTROLLER &&
         devDesc->bDeviceProtocol == USB_PROTOCOL_BLUETOOTH) ||
        (g_lastMatchKind == USB_MATCH_BT && g_lastMatchVid == vid && g_lastMatchPid == pid &&
         epIntIn != NULL && epBulkIn != NULL && epBulkOut != NULL)) {
        isBtDongle = TRUE;
    }

    /* Route USB Audio (UAC 1.0) or wired USB HID controllers (STRICT separation: UAC NEVER falls through to HID!) */
    if (!isBtDongle) {
        if (g_lastMatchKind == USB_MATCH_UAC && g_lastMatchVid == vid && g_lastMatchPid == pid) {
            /* Let BtUsbAudio_AddDevice read the full Configuration Descriptor via EP0
             * (AudioControl Feature Units + AudioStreaming Alt-Settings 1..N + CS_ENDPOINT)! */
            if (BtUsbAudio_AddDevice(DeviceHandle, vid, pid, g_lastMatchIf)) {
                return;
            }
            UsbdAddDeviceComplete(DeviceHandle, (NTSTATUS)0xC0000001L);
            return;
        }

        if (g_lastMatchKind == USB_MATCH_HID &&
            (!BtUsbAudio_IsKnownAudioDevice(vid, pid) ||
             (vid == 0x054Cu && (pid == 0x05C4u || pid == 0x09CCu || pid == 0x0CE6u || pid == 0x0DF2u))) &&
            BtUsbHid_AddDevice(DeviceHandle, vid, pid, g_lastMatchIf)) {
            return;
        }
        UsbdAddDeviceComplete(DeviceHandle, (NTSTATUS)0xC0000001L);
        return;
    }

    /* Preserve attachGen and localBdAddr across hot-plug cycles */
    {
        ULONG   prevGen   = g_usb.attachGen;
        BOOL    bdValid   = g_usb.localBdValid;
        uint8_t bdSave[6];
        memcpy(bdSave, g_usb.localBdAddr, 6);
        memset(&g_usb, 0, sizeof(g_usb));
        g_usb.attachGen    = prevGen;
        g_usb.localBdValid = bdValid;
        memcpy(g_usb.localBdAddr, bdSave, 6);
    }

    g_usb.attached = TRUE;
    g_usb.device   = DeviceHandle;
    g_usb.speed    = UsbdGetDeviceSpeed(DeviceHandle);

    if (devDesc != NULL) {
        g_usb.vid       = vid;
        g_usb.pid       = pid;
        g_usb.bcdDevice = bt_bswap16(devDesc->bcdDevice);
        BtLog_Printf("USB ADD: dev=%p speed=%lu VID=%04X PID=%04X REV=%04X",
                     DeviceHandle, (unsigned long)g_usb.speed,
                     (unsigned)g_usb.vid, (unsigned)g_usb.pid, (unsigned)g_usb.bcdDevice);
    }

    if (epIntIn != NULL) {
        g_usb.intEpFound  = TRUE;
        g_usb.intEpAddr   = epIntIn->bEndpointAddress;
        g_usb.intMaxPkt   = (USHORT)(bt_bswap16(epIntIn->wMaxPacketSize) & 0x07FFu);
        g_usb.intInterval = epIntIn->bInterval;
    }
    if (epBulkIn != NULL) {
        g_usb.bulkInFound  = TRUE;
        g_usb.bulkInAddr   = epBulkIn->bEndpointAddress;
        g_usb.bulkInMaxPkt = (USHORT)(bt_bswap16(epBulkIn->wMaxPacketSize) & 0x07FFu);
    }
    if (epBulkOut != NULL) {
        g_usb.bulkOutFound  = TRUE;
        g_usb.bulkOutAddr   = epBulkOut->bEndpointAddress;
        g_usb.bulkOutMaxPkt = (USHORT)(bt_bswap16(epBulkOut->wMaxPacketSize) & 0x07FFu);
    }

    st = UsbdOpenDefaultEndpoint(DeviceHandle, &g_usb.ctrlTrb.trb.endpoint);
    if (!NT_SUCCESS(st)) {
        BtLog_Printf("USB ERR: UsbdOpenDefaultEndpoint fallo 0x%08lX", (unsigned long)st);
        g_usb.attached = FALSE;
        g_usb.device   = NULL;
        UsbdAddDeviceComplete(DeviceHandle, st);
        return;
    }

    g_usb.ctrlEpOpen = TRUE;
    UsbdAddDeviceComplete(DeviceHandle, STATUS_SUCCESS);

    g_usb.ctrlBusy                          = TRUE;
    g_usb.ctrlTrb.trb.savedEndpoint         = g_usb.ctrlTrb.trb.endpoint;
    g_usb.ctrlTrb.trb.callback              = OnControlComplete;
    g_usb.ctrlTrb.trb.flags                 = 1;
    g_usb.ctrlTrb.trb.buffer                = NULL;
    g_usb.ctrlTrb.trb.length                = 0;
    g_usb.ctrlTrb.setupPacket.bmRequestType = 0x00u;
    g_usb.ctrlTrb.setupPacket.bRequest      = USB_REQ_SET_CONFIGURATION;
    g_usb.ctrlTrb.setupPacket.wValue        = bt_bswap16(1u);
    g_usb.ctrlTrb.setupPacket.wIndex        = 0x0000u;
    g_usb.ctrlTrb.setupPacket.wLength       = 0x0000u;

    UsbdQueueAsyncTransfer(DeviceHandle, &g_usb.ctrlTrb);
}

static VOID BtRemoveDevice(PVOID DeviceHandle) {
    if (BtUsbAudio_RemoveDevice(DeviceHandle)) {
        return;
    }
    if (BtUsbHid_RemoveDevice(DeviceHandle)) {
        return;
    }

    if (DeviceHandle != g_usb.device) {
        UsbdRemoveDeviceComplete(DeviceHandle);
        return;
    }

    BtLog_Printf("USB REMOVE: Dongle Bluetooth desconectado (dev=%p).", DeviceHandle);
    g_usb.removing = TRUE;
    g_usb.ready    = FALSE;

    if (g_usb.intPending) {
        UsbdCancelAsyncTransfer(&g_usb.intTrb);
    }
    if (g_usb.bulkInPending) {
        UsbdCancelAsyncTransfer(&g_usb.bulkInTrb);
    }

    if (g_usb.bulkOutOpen) {
        memset(&g_usb.bulkOutCloseTrb, 0, sizeof(g_usb.bulkOutCloseTrb));
        g_usb.bulkOutCloseTrb.endpoint      = g_usb.bulkOutTrb.endpoint;
        g_usb.bulkOutCloseTrb.savedEndpoint = g_usb.bulkOutTrb.endpoint;
        g_usb.bulkOutCloseTrb.callback      = OnBulkOutCloseComplete;
        UsbdQueueCloseEndpoint(DeviceHandle, &g_usb.bulkOutCloseTrb);
    } else {
        OnBulkOutCloseComplete(&g_usb.bulkOutCloseTrb, STATUS_SUCCESS);
    }
}

/* --- BTstack hci_transport_t implementation (called strictly at PASSIVE_LEVEL!) --- */
static void xb360_transport_init(const void* config) {
    (void)config;
}

static int xb360_transport_open(void) {
    g_transportOpen = TRUE;
    return 0;
}

static int xb360_transport_close(void) {
    g_transportOpen = FALSE;
    return 0;
}

static void xb360_transport_register_packet_handler(void (*handler)(uint8_t packet_type, uint8_t* packet, uint16_t size)) {
    g_btstackPacketHandler = handler;
}

static int xb360_transport_can_send_packet_now(uint8_t packet_type) {
    KIRQL oldIrql;
    int   canSend = 0;

    if (!g_usb.ready || g_usb.removing) {
        return 0;
    }

    oldIrql = KfAcquireSpinLock(&g_txLock);
    if (packet_type == HCI_COMMAND_DATA_PACKET) {
        canSend = (((g_cmdTxHead + 1u) % BT_TX_QUEUE_CAP) != g_cmdTxTail) ? 1 : 0;
    } else if (packet_type == HCI_ACL_DATA_PACKET) {
        canSend = ((((g_aclTxHead + 1u) % BT_TX_QUEUE_CAP) != g_aclTxTail) &&
                   (((g_aclMediaTxHead + 1u) % BT_TX_QUEUE_CAP) != g_aclMediaTxTail)) ? 1 : 0;
    }
    KfReleaseSpinLock(&g_txLock, oldIrql);
    return canSend;
}

static int xb360_transport_send_packet(uint8_t packet_type, uint8_t* packet, int size) {
    KIRQL oldIrql;
    ULONG nextHead;
    int   rc = -1;

    if (!g_usb.ready || g_usb.removing || packet == NULL || size <= 0 || size > (int)BT_MAX_PKT_BYTES) {
        return -1;
    }

    oldIrql = KfAcquireSpinLock(&g_txLock);
    if (packet_type == HCI_COMMAND_DATA_PACKET) {
        nextHead = (g_cmdTxHead + 1u) % BT_TX_QUEUE_CAP;
        if (nextHead != g_cmdTxTail) {
            g_cmdTxQ[g_cmdTxHead].type = packet_type;
            g_cmdTxQ[g_cmdTxHead].len  = (uint16_t)size;
            memcpy(g_cmdTxQ[g_cmdTxHead].data, packet, (size_t)size);
            g_cmdTxHead = nextHead;
            rc = 0;
        }
    } else if (packet_type == HCI_ACL_DATA_PACKET) {
        /* Route large A2DP media payloads (>= 160 B) to low-priority media queue so HID/Control preempts! */
        if (size >= 160) {
            nextHead = (g_aclMediaTxHead + 1u) % BT_TX_QUEUE_CAP;
            if (nextHead != g_aclMediaTxTail) {
                g_aclMediaTxQ[g_aclMediaTxHead].type = packet_type;
                g_aclMediaTxQ[g_aclMediaTxHead].len  = (uint16_t)size;
                memcpy(g_aclMediaTxQ[g_aclMediaTxHead].data, packet, (size_t)size);
                g_aclMediaTxHead = nextHead;
                rc = 0;
            }
        } else {
            nextHead = (g_aclTxHead + 1u) % BT_TX_QUEUE_CAP;
            if (nextHead != g_aclTxTail) {
                g_aclTxQ[g_aclTxHead].type = packet_type;
                g_aclTxQ[g_aclTxHead].len  = (uint16_t)size;
                memcpy(g_aclTxQ[g_aclTxHead].data, packet, (size_t)size);
                g_aclTxHead = nextHead;
                rc = 0;
            }
        }
    }
    KfReleaseSpinLock(&g_txLock, oldIrql);

    if (rc == 0) {
        /* Non-blocking dispatch to CPU 2 (TargetNumber = 3) — NO KeCallAndWaitForDpcRoutine! */
        KeInsertQueueDpc(&g_txDpc, NULL, NULL);
    }
    return rc;
}

static const hci_transport_t g_xb360Transport = {
    "usb_xb360",
    xb360_transport_init,
    xb360_transport_open,
    xb360_transport_close,
    xb360_transport_register_packet_handler,
    xb360_transport_can_send_packet_now,
    xb360_transport_send_packet,
    NULL, /* set_baudrate */
    NULL, /* reset_link */
    NULL  /* set_sco_config */
};

/*
 * Apply UsbdSecPatch security descriptor bypasses ONLY — NEVER call UsbdPowerDown()/UsbdDriverEntry()!
 * Resetting USBD via UsbdDriverEntry() wipes already-registered XAM/XNet USB class drivers (such as
 * the Xbox 360 Slim/E internal Wi-Fi module and Phat USB Wi-Fi adapter), breaking Wi-Fi completely.
 */
static VOID apply_usbd_sec_patch_safe(VOID) {
    BOOL isDevkit;
    WORD build = (XboxKrnlVersion != NULL) ? XboxKrnlVersion->Build : 0;

    if (build != 17559u && build != 17489u) {
        return;
    }

    isDevkit = (*(volatile uint32_t*)0x8010D334u == 0u) ? TRUE : FALSE;
    if (isDevkit) {
        *(volatile DWORD*)0x80116298u = 0x48000018u;
        *(volatile DWORD*)0x801132A4u = 0x48000018u;
        BtDetour_FlushRange((void*)0x80116298u, 1u);
        BtDetour_FlushRange((void*)0x801132A4u, 1u);
    } else if (build == 17559u) {
        *(volatile DWORD*)0x800E05E4u = 0x48000018u;
        *(volatile DWORD*)0x800DD8E0u = 0x48000018u;
        BtDetour_FlushRange((void*)0x800E05E4u, 1u);
        BtDetour_FlushRange((void*)0x800DD8E0u, 1u);
    } else {
        return;
    }

    BtLog_Printf("USBD: UsbdSecPatch aplicado (sin reiniciar bus USB -> Wi-Fi intacto).");
}

/*
 * Phase 2: Selective OHCI root-hub port reset (ONLY disabled ports with CCS=1 && PES=0).
 *
 * Verified on xboxkrnl 2.0.17559.0:
 * - UsbdEnableDisableRootHubPort (ord 825 @ 0x800D8B60) is a stub returning STATUS_ACCESS_DENIED (0xC0000022).
 * - Calling UsbdPowerDown()+UsbdDriverEntry() wipes XAM/XNet's Wi-Fi USB driver from UsbdDriverObjectList.
 * - g_UsbControllers[0..1] map OHCI0 @ 0x7FEA3000 (4 external ports) and OHCI1 @ 0x7FEA5000 (5 ports incl. Slim Wi-Fi).
 * - Any port already active (PES == 1: internal/USB Wi-Fi, USB HDD, Kinect, native RF) is NEVER touched!
 * - Only ports with CCS == 1 && PES == 0 (device plugged in at boot but disabled before UsbdSecPatch) get PortReset.
 */
static __inline ULONG bt_bswap32(ULONG v) {
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

static BOOL  g_deferredRetryDone = FALSE;
static DWORD g_registerTick      = 0;
static int   g_savedBtOhciCtrl   = -1;
static ULONG g_savedBtOhciPort   = 0;

static VOID reset_ohci_port_safe(int ctrlIdx, ULONG portIdx) {
    static const DWORD ohciBases[2] = { 0x7FEA3000u, 0x7FEA5000u };
    volatile ULONG* portRegs;
    LARGE_INTEGER_K delay;

    if (ctrlIdx < 0 || ctrlIdx > 1 || portIdx >= 5u) return;
    portRegs = (volatile ULONG*)(uintptr_t)(ohciBases[ctrlIdx] + 0x54u);

    /* Pulse ONLY SetPortReset (bit 4 = 0x10 LE) — NEVER ClearPortPower (0x200),
     * because cutting OHCI port power on Xbox 360 Slim drops the port permanently until physical replug! */
    portRegs[portIdx] = bt_bswap32(0x00000010u);
    __eieio();
    delay.QuadPart = -600000LL; /* 60 ms */
    KeDelayExecutionThread(0, FALSE, &delay);
}

static VOID reenumerate_disabled_ohci_ports_safe(VOID) {
    static const DWORD ohciBases[2] = { 0x7FEA3000u, 0x7FEA5000u };
    static const ULONG portCounts[2] = { 4u, 5u };
    int c;
    ULONG p;
    ULONG resetCount = 0;
    WORD build = (XboxKrnlVersion != NULL) ? XboxKrnlVersion->Build : 0;

    if (build != 17559u) {
        return;
    }

    for (c = 0; c < 2; c++) {
        volatile ULONG* portRegs = (volatile ULONG*)(uintptr_t)(ohciBases[c] + 0x54u);
        for (p = 0; p < portCounts[c]; p++) {
            ULONG stLe = bt_bswap32(portRegs[p]);
            BOOL  ccs  = ((stLe & 0x00000001u) != 0u) ? TRUE : FALSE; /* CurrentConnectStatus */
            BOOL  pes  = ((stLe & 0x00000002u) != 0u) ? TRUE : FALSE; /* PortEnableStatus     */

            if (ccs && !pes) {
                /* Device physically plugged in but port disabled (rejected before UsbdSecPatch)!
                 * Pulse SetPortReset (bit 4 = 0x10 LE) — NEVER touches active Wi-Fi/HDD/Kinect (PES=1)! */
                BtLog_Printf("USBD: Re-enumerando puerto deshabilitado OHCI%d P%lu (st=0x%08lX) sin tocar Wi-Fi...",
                             c, (unsigned long)(p + 1u), (unsigned long)stLe);
                if (g_savedBtOhciCtrl < 0 && c == 0) {
                    g_savedBtOhciCtrl = c;
                    g_savedBtOhciPort = p;
                }
                portRegs[p] = bt_bswap32(0x00000010u);
                __eieio();
                resetCount++;
            }
        }
    }

    if (resetCount > 0u) {
        LARGE_INTEGER_K wait60ms;
        wait60ms.QuadPart = -600000LL; /* 60 ms */
        KeDelayExecutionThread(0, FALSE, &wait60ms);
        BtLog_Printf("USBD: Re-enumeracion selectiva completada (%lu puerto(s) reactivado(s), Wi-Fi intacto).",
                     (unsigned long)resetCount);
    } else {
        BtLog_Printf("USBD: Ningun puerto OHCI deshabilitado pendiente (Wi-Fi intacto).");
    }
}

VOID BtUsb_TryDeferredBootRetry(BOOL btStackWorking) {
    DWORD now;
    if (g_deferredRetryDone || btStackWorking) {
        return;
    }
    now = GetTickCount();
    if (g_registerTick == 0u || (now - g_registerTick) < 5000u) {
        return;
    }
    g_deferredRetryDone = TRUE;
    if (!g_usb.attached) {
        BtLog_Printf("USBD: Reintento diferido (5s) -> buscando puertos OHCI externos deshabilitados sin tocar Wi-Fi...");
        reenumerate_disabled_ohci_ports_safe();
    } else if (g_savedBtOhciCtrl == 0) {
        /* Dongle attached during cold boot but HCI Reset hung -> one clean SetPortReset on OHCI0 port! */
        BtLog_Printf("USBD: Dongle BT no respondio a HCI Reset en 5s -> SetPortReset en OHCI0 P%lu (Wi-Fi intacto)...",
                     (unsigned long)(g_savedBtOhciPort + 1u));
        reset_ohci_port_safe(0, g_savedBtOhciPort);
    }
}

/* --- Public API --- */
VOID BtUsb_RegisterDriver(VOID) {
    memset(&g_usb, 0, sizeof(g_usb));
    memset(&g_ds3, 0, sizeof(g_ds3));
    memset(&g_btDriver, 0, sizeof(g_btDriver));

    BtUsbHid_Init();
    BtUsbAudio_Init();

    /* Initialize static non-blocking KDPC targeted to CPU 2 (TargetNumber = 2 + 1 = 3) */
    KeInitializeDpc(&g_txDpc, UsbTxDpcRoutine, NULL);
    g_txDpc.TargetNumber = 3u;

    g_btDriver.ListEntry.Flink = NULL;
    g_btDriver.ListEntry.Blink = NULL;
    g_btDriver.Flags           = 0x00020000u;
    g_btDriver.AddDevice       = BtAddDevice;
    g_btDriver.RemoveDevice    = BtRemoveDevice;
    g_btDriver.MatchDevice     = BtMatchDevice;
    g_btDriver.OptionalNotify  = NULL;

    /* Apply UsbdSecPatch without resetting USBD so Xbox 360 Wi-Fi stays 100% functional! */
    apply_usbd_sec_patch_safe();
    BtLog_Printf("USBD: Registrando driver BT360 (Bluetooth HCI + Mandos USB HID)...");
    UsbdRegisterDriverObject(&g_btDriver);
    BtLog_Printf("USBD: Driver registrado OK!");

    /* Phase 2: Selectively wake any pre-plugged disabled OHCI port (CCS=1, PES=0) without touching Wi-Fi */
    g_registerTick      = GetTickCount();
    g_deferredRetryDone = FALSE;
    reenumerate_disabled_ohci_ports_safe();
}

const hci_transport_t* BtUsb_GetTransport(VOID) {
    return &g_xb360Transport;
}

BOOL BtUsb_IsDongleReady(VOID) {
    return g_usb.ready;
}

ULONG BtUsb_GetAttachGeneration(VOID) {
    return g_usb.attachGen;
}

VOID BtUsb_GetDongleInfo(USHORT* vid, USHORT* pid, USHORT* rev, BYTE* epInt, BYTE* epBulkIn, BYTE* epBulkOut) {
    if (vid)       *vid       = g_usb.vid;
    if (pid)       *pid       = g_usb.pid;
    if (rev)       *rev       = g_usb.bcdDevice;
    if (epInt)     *epInt     = g_usb.intEpAddr;
    if (epBulkIn)  *epBulkIn  = g_usb.bulkInAddr;
    if (epBulkOut) *epBulkOut = g_usb.bulkOutAddr;
}

VOID BtUsb_SetLocalBdAddr(const uint8_t bdAddr[6]) {
    if (bdAddr != NULL) {
        memcpy(g_usb.localBdAddr, bdAddr, 6);
        g_usb.localBdValid = TRUE;
        BtUsbHid_SetLocalBtAddr(bdAddr, TRUE);
    }
}

BOOL BtUsb_ConsumeDs3PairedFlag(VOID) {
    if (g_ds3.pairedNotice) {
        g_ds3.pairedNotice = FALSE;
        return TRUE;
    }
    return FALSE;
}

VOID BtUsb_PollPassive(VOID) {
    static const uint8_t pktSentEvent[2] = { HCI_EVENT_TRANSPORT_PACKET_SENT, 0 };
    static BT_PKT_SLOT   localPkt;
    KIRQL       oldIrql;
    BOOL        hasPkt;
    LONG        sentCount;
    int         budget = 16;

    /* 0. Poll USB Audio (UAC 1.0) passive-level state machine (works even without BT dongle!) */
    BtUsbAudio_TickPassive();

    if (!g_transportOpen || g_btstackPacketHandler == NULL) {
        return;
    }

    /* 1. Drain RX packets from CPU 2 into BTstack */
    while (budget-- > 0) {
        hasPkt = FALSE;
        oldIrql = KfAcquireSpinLock(&g_rxLock);
        if (g_rxTail != g_rxHead) {
            localPkt.type = g_rxQ[g_rxTail].type;
            localPkt.len  = g_rxQ[g_rxTail].len;
            memcpy(localPkt.data, g_rxQ[g_rxTail].data, localPkt.len);
            g_rxTail = (g_rxTail + 1u) % BT_RX_QUEUE_CAP;
            hasPkt = TRUE;
        }
        KfReleaseSpinLock(&g_rxLock, oldIrql);

        if (!hasPkt) {
            break;
        }

        /* CSR8510 REV_2520 quirk logging on non-zero Command Complete / Status and raw Inquiry events */
        if (localPkt.type == HCI_EVENT_PACKET && localPkt.len >= 3u) {
            uint8_t evt = localPkt.data[0];
            if (evt == 0x0Eu && localPkt.len >= 6u && localPkt.data[5] != 0x00u) {
                uint16_t op = (uint16_t)((uint16_t)localPkt.data[3] | ((uint16_t)localPkt.data[4] << 8));
                BtLog_Printf("HCI QUIRK: Command_Complete op=0x%04X status=0x%02X",
                             (unsigned)op, (unsigned)localPkt.data[5]);
            } else if (evt == 0x0Fu && localPkt.len >= 6u && localPkt.data[2] != 0x00u) {
                uint16_t op = (uint16_t)((uint16_t)localPkt.data[4] | ((uint16_t)localPkt.data[5] << 8));
                BtLog_Printf("HCI QUIRK: Command_Status op=0x%04X status=0x%02X",
                             (unsigned)op, (unsigned)localPkt.data[2]);
            } else if (evt == 0x02u || evt == 0x22u || evt == 0x2Fu) {
                BtLog_Printf("HCI RAW INQ: evt=0x%02X len=%u num=%u [%02X %02X %02X %02X %02X %02X]",
                             (unsigned)evt, (unsigned)localPkt.len, (unsigned)localPkt.data[2],
                             (unsigned)(localPkt.len > 3 ? localPkt.data[3] : 0),
                             (unsigned)(localPkt.len > 4 ? localPkt.data[4] : 0),
                             (unsigned)(localPkt.len > 5 ? localPkt.data[5] : 0),
                             (unsigned)(localPkt.len > 6 ? localPkt.data[6] : 0),
                             (unsigned)(localPkt.len > 7 ? localPkt.data[7] : 0),
                             (unsigned)(localPkt.len > 8 ? localPkt.data[8] : 0));
            }
        }

        g_btstackPacketHandler(localPkt.type, localPkt.data, localPkt.len);
    }

    /* 2. Notify BTstack of completed TX packets */
    sentCount = InterlockedExchange(&g_txSentEvents, 0);
    if (sentCount > 0) {
        g_btstackPacketHandler(HCI_EVENT_PACKET, (uint8_t*)pktSentEvent, sizeof(pktSentEvent));
    }

    /* 3. Passive watchdog: safely cancel genuinely stuck ctrlBusy / bulkOutBusy on CPU 2 (NEVER reuse live TRB!) */
    if (g_usb.attached && !g_usb.removing && g_usb.ready) {
        static DWORD ctrlBusySince = 0;
        static ULONG lastCtrlSeq   = 0;
        static DWORD bulkBusySince = 0;
        static ULONG lastBulkSeq   = 0;
        DWORD now = GetTickCount();

        if (g_usb.ctrlBusy) {
            ULONG curSeq = g_ctrlDoneSeq;
            if (ctrlBusySince == 0u || curSeq != lastCtrlSeq) {
                ctrlBusySince = now ? now : 1u;
                lastCtrlSeq   = curSeq;
            } else if ((now - ctrlBusySince) >= 2000u) {
                ctrlBusySince        = now ? now : 1u;
                g_usb.needCancelCtrl = TRUE;
                BtLog_Printf("USB WATCHDOG: Cancelando EP0 ctrlTrb atascado de forma segura en CPU 2...");
                KeInsertQueueDpc(&g_txDpc, NULL, NULL);
            }
        } else {
            ctrlBusySince = 0u;
        }

        if (g_usb.bulkOutBusy) {
            ULONG curSeq = g_bulkOutDoneSeq;
            if (bulkBusySince == 0u || curSeq != lastBulkSeq) {
                bulkBusySince = now ? now : 1u;
                lastBulkSeq   = curSeq;
            } else if ((now - bulkBusySince) >= 2000u) {
                bulkBusySince           = now ? now : 1u;
                g_usb.needCancelBulkOut = TRUE;
                BtLog_Printf("USB WATCHDOG: Cancelando BulkOut TRB atascado de forma segura en CPU 2...");
                KeInsertQueueDpc(&g_txDpc, NULL, NULL);
            }
        } else {
            bulkBusySince = 0u;
        }

        if ((!g_usb.intPending && g_usb.intEpOpen) || (!g_usb.bulkInPending && g_usb.bulkInOpen)) {
            KeInsertQueueDpc(&g_txDpc, NULL, NULL);
        }
    }
}
