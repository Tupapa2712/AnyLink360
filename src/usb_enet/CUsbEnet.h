#pragma once
#include "stdafx.h"
#include "UsbEnetTransport.h"

enum {
    // Memoria del sistema, la misma que usan la Guia y la carga de cada titulo: con 48 y 64
    // eran 2,2 MB y quedaban ~400 KB libres dentro de un juego. Linux usa 10 y 4 (r8152).
    // Los de envio, siempre por encima de MaximumPendingXmitCount.
    RECV_PACKET_COUNT = 24,
    XMIT_TRACKER_COUNT = 32,
    XMIT_BUFFER_COUNT = XMIT_TRACKER_COUNT,
    XMIT_PACKET_COUNT = 80,
    // 24 KiB matches the Linux ax88179_178a USB 2.0 gigabit bulk-in profile
    // (rx_urb_size = 1024 * (0x16 + 2)); fewer, fuller RX completions per MiB.
    // The experimental AX88179 RX size switches enlarge it to match.
#if USBENET_AX88179_RX_32K_UNTESTED
    ReceiveBufferSize = 0x8000,
#elif USBENET_AX88179_RX_26K
    ReceiveBufferSize = 0x6800,
#else
    ReceiveBufferSize = 0x6000,
#endif
    // Chipsets whose hardware RX aggregation is tuned for the original buffers.
    LegacyReceiveAggregateSize = 0x4000,
    // 16 KiB TX buffers match the Linux r8152 aggregate size. Chipsets whose TX
    // aggregation limit is unverified keep the original 12 KiB aggregate.
    XmitBufferSize = 0x4000,
    LegacyXmitAggregateSize = 0x3000,
    XmitBufferOffset = RECV_PACKET_COUNT * ReceiveBufferSize,
    DmaBufferSize = XmitBufferOffset + XMIT_BUFFER_COUNT * XmitBufferSize,
    ControlScratchBufferSize = 8,
    InterruptStatusBufferSize = 8,
    InterruptStatusBufferOffset = DmaBufferSize + ControlScratchBufferSize,
    PhysicalBufferSize = InterruptStatusBufferOffset + InterruptStatusBufferSize,
    MaximumAggregateSize = 0x3FFC,
    // Submit an open aggregate once another full-size frame might not fit.
    XmitSubmitHeadroom = 0x600,
    MaximumFramesPerXmit = 10,
    MaximumDebugFramesPerXmit = 8,
    DebugImmediateFrameSize = 256,
    MaximumPendingXmitCount = 24,
    MaximumTitlePendingXmitCount = MaximumPendingXmitCount - 1,
    EnableDispatchLevelDirectXmit = 1, // Submit directly only when already on USB processor 2 at DISPATCH_LEVEL.
    TitleReceiveFilterMask = 0x1A,
    DebugReceiveFilterMask = 0x14,
    ThroughputStatsPeriod = 5000,
    MinimumReceiveFrameSize = 42
};

enum NIC_LINK_STATE_FLAGS {
    NIC_LINK_STATE_ACTIVE = 0x00000001,
    NIC_LINK_STATE_100_MBPS = 0x00000002,
    NIC_LINK_STATE_10_MBPS = 0x00000004,
    NIC_LINK_STATE_FULL_DUPLEX = 0x00000008,
    NIC_LINK_STATE_HALF_DUPLEX = 0x00000010,
    NIC_LINK_STATE_WIRELESS = 0x00000020,
    NIC_LINK_STATE_1000_MBPS = 0x00000040,
    NIC_LINK_STATE_NEGOTIATION_COMPLETE = 0x00010000,
    NIC_LINK_STATE_TX_FLOW_CONTROL = 0x00020000
};

enum MII_REGISTER {
    MII_BMCR = 0,
    MII_BMSR = 1,
    MII_ADVERTISE = 4,
    MII_LPA = 5,
    MII_CTRL1000 = 9,
    MII_STAT1000 = 10
};

enum MII_CONTROL_FLAGS {
    MII_BMCR_SPEED1000 = 0x0040,
    MII_BMCR_FULL_DUPLEX = 0x0100,
    MII_BMCR_RESTART_AUTONEG = 0x0200,
    MII_BMCR_AUTONEG_ENABLE = 0x1000,
    MII_BMCR_SPEED100 = 0x2000,
    MII_BMCR_RESET = 0x8000
};

enum MII_STATUS_FLAGS {
    MII_BMSR_LINK_STATUS = 0x0004,
    MII_BMSR_AUTONEG_COMPLETE = 0x0020
};

enum MII_ADVERTISEMENT_FLAGS {
    MII_ADVERTISE_10_HALF = 0x0020,
    MII_ADVERTISE_10_FULL = 0x0040,
    MII_ADVERTISE_100_HALF = 0x0080,
    MII_ADVERTISE_100_FULL = 0x0100
};

enum MII_GIGABIT_CONTROL_FLAGS {
    MII_CTRL1000_HALF = 0x0100,
    MII_CTRL1000_FULL = 0x0200
};

enum MII_GIGABIT_STATUS_FLAGS {
    MII_STAT1000_LP_HALF = 0x0400,
    MII_STAT1000_LP_FULL = 0x0800
};

enum USBENET_FLAGS {
    ReceiveRunning                          = 0x00000001,
    ControlOutstanding                      = 0x00000002,
    USBENET_STATE_REFRESH_PHY_REGISTERS      = 0x00000004,
    USBENET_STATE_NOTIFY_LINK_STATE          = 0x00000008,
    USBENET_STATE_00080000                  = 0x00080000,
    USBENET_STATE_00100000                  = 0x00100000,
    USBENET_STATE_CALLBACK_IN_PROGRESS      = 0x00200000,
    USBENET_STATE_READ_ALL_PHY_REGISTERS    = 0x00400000,
    USBENET_STATE_LINK_STATE_UPDATE_PENDING = 0x00800000,
    USBENET_STATE_PHY_WRITE_IN_PROGRESS     = 0x01000000,
    USBENET_STATE_PHY_READ_IN_PROGRESS      = 0x02000000,
    USBENET_STATE_SERIAL_MGMT_CONTROL       = 0x04000000,
    USBENET_STATE_ACTIVE                    = 0x08000000,
    USBENET_STATE_TRANSFER_IN_PROGRESS      = 0x10000000,
    USBENET_STATE_CAN_USER_TRANSFER         = 0x20000000,
    USBENET_STATE_STOPPING                  = 0x40000000,
    USBENET_STATE_RESETTING                 = 0x80000000
};

enum XMIT_FLAG {
    // Clase del usuario del tracker, fijada en NicXmit: despues de un detach ya
    // no se puede leer Tracker->FirstPacket->User.
    XMIT_FLAG_LOW_LATENCY_USER = 0x04000000,
    XMIT_FLAG_DEBUG_USER  = 0x08000000,
    XMIT_FLAG_USER_CLASS  = XMIT_FLAG_LOW_LATENCY_USER | XMIT_FLAG_DEBUG_USER,
    XMIT_FLAG_WAITING     = 0x10000000,
    XMIT_FLAG_CRC_PADDING = 0x20000000,
    XMIT_FLAG_BUSY        = 0x40000000,
    XMIT_FLAG_QUEUED      = 0x80000000
};

#pragma pack(push, 1)

typedef struct _USB_ENET_USER_ENTRY {
    LIST_ENTRY Link;   
    CNicUser* User;   
} USB_ENET_USER_ENTRY, * PUSB_ENET_USER_ENTRY;

typedef struct _XMIT_PACKET XMIT_PACKET;
typedef XMIT_PACKET* PXMIT_PACKET;

typedef struct _XMIT_TRACKER {
    USBD_TRANSFER_REQUEST Transfer; // +0x00
    KDPC CompletionDpc;             // +0x20
    PXMIT_PACKET FirstPacket;       // +0x3C
    DWORD Flags;                    // +0x40
} XMIT_TRACKER, * PXMIT_TRACKER;
C_ASSERT(sizeof(XMIT_TRACKER) == 0x44);

typedef struct _XMIT_PACKET {
    CNicUser* User;
    PVOID CompletionContext;
    PXMIT_TRACKER Tracker;
    DWORD Length;
} XMIT_PACKET;
C_ASSERT(sizeof(XMIT_PACKET) == 0x10);

enum {
    ReceiveDeliveryBatchSize = 32,
    ReceiveDeliveryMaximumUsers = 16
};

typedef struct _USBENET_RX_DELIVERY {
    PBYTE Frame;
    DWORD Length;
    NIC_RECV_DEST Destination;
} USBENET_RX_DELIVERY, *PUSBENET_RX_DELIVERY;

typedef struct _RECV_TRANSFER {
    USBD_TRANSFER_REQUEST Transfer;	// 0x00
    ULONG InFlight;		            // 0x20
} RECV_TRANSFER, *PRECV_TRANSFER;
C_ASSERT(sizeof(RECV_TRANSFER) == 0x24);
#pragma pack(pop)

class CUsbEnet : public CNicBase
{
public:
    // Stock CUsbEnet device extension. The field names expose the portions that
    // are used by the reconstructed driver while preserving the recovered ABI.
    // Desde NextXmitPacket las posiciones anotadas son las del original (64/48).
    volatile LONG DeviceAttached;                          // +0x160
    DWORD InitStage;                                       // +0x164
    PVOID PhysicalMemory;                                  // +0x168
    PUSBD_DEVICE_NODE DeviceNode;                          // +0x16C
    PVOID DefaultEndpoint;                                 // +0x170
    PVOID ReceiveEndpoint;                                 // +0x174
    PVOID TransmitEndpoint;                                // +0x178
    USHORT TransmitMaxPacketSize;                          // +0x17C
    BYTE ReceiveEndpointAddress;                           // +0x17E
    BYTE TransmitEndpointAddress;                          // +0x17F
    USBD_ASYNC_REQUEST CloseRequest;                       // +0x180
    KDPC ControlDpc;                                       // +0x194
    USBD_CONTROL_REQUEST ControlRequest;                   // +0x1B0
    KEVENT ControlEvent;                                   // +0x1D8
    USHORT CurrentPhyRegister;                             // +0x1E8
    USHORT CurrentPhyValue;                                // +0x1EA
    USHORT PhyAddress;                                     // +0x1EC
    USHORT PhyRegisters[12];                               // +0x1EE
    BYTE Reserved206[2];                                   // +0x206
    DWORD LinkPollTick;                                    // +0x208
    DWORD LinkState;                                       // +0x20C
    XMIT_PACKET XmitPackets[XMIT_PACKET_COUNT];            // +0x210
    XMIT_TRACKER XmitTrackers[XMIT_TRACKER_COUNT];         // +0x710
    PXMIT_PACKET NextXmitPacket;                           // +0x1810
    PXMIT_TRACKER NextXmitTracker;                         // +0x1814
    DWORD ActiveXmitCount;                                 // +0x1818
    DWORD PendingXmitCount;                                // +0x181C
    RECV_TRANSFER RecvPackets[RECV_PACKET_COUNT];          // +0x1820
    DWORD TimerTick;                                       // +0x1EE0
    CEnetAddr NodeId;                                      // +0x1EE8
    BYTE Reserved1EEA[2];                                  // +0x1EEA
    DWORD Flags;                                           // +0x1EEC

    // needed to track CNicUser because it does not contain a unique list for UsbEnet anymore
    LIST_ENTRY m_UserList;
    KSPIN_LOCK m_UserListLock;

    VOID        __fastcall AbortUserControlTransfer();
    NTSTATUS    __fastcall NicUpdateMcastMembership(CEnetAddr* Address, DWORD Add);
    DWORD       __fastcall NicGetLinkState();
    VOID        __fastcall NicDoTimerWaitForDeviceAdd();
    VOID        __fastcall NicDoTimerAdvanceInitStage();
    NTSTATUS    __fastcall PrepareForUserControlTransfer();
    NTSTATUS    __fastcall WaitForUserControlTransferResult();
    NTSTATUS    __fastcall QueueControlTransfer(PUSBD_ASYNC_COMPLETION_ROUTINE CompletionRoutine, BYTE RequestType, BYTE Request, WORD Value, WORD Index, WORD Length, const PVOID Buffer);
    VOID        __fastcall CompleteControlTransfer();
    VOID        __fastcall ControlSwitchProcs();
    VOID        __fastcall CompleteReceive(PRECV_TRANSFER Packet, NTSTATUS Status);
    VOID        __fastcall DeliverReceiveBatch(PUSBENET_RX_DELIVERY Batch, DWORD BatchCount, CNicUser** Users, DWORD UserCount);
    VOID        __fastcall CompleteStartReceiving(NTSTATUS Status);
    VOID        __fastcall CompleteTransmit(PXMIT_TRACKER Tracker, NTSTATUS Status);
    VOID        __fastcall BulkXmitSwitchProcs(PXMIT_TRACKER Tracker);
    CUsbEnet*   __fastcall AllocDeviceExtension();
    VOID        __fastcall FreeDeviceExtension(PVOID DeviceExtension);
    VOID        __fastcall NicFlushXmitQueue(CNicUser* User);
    VOID        __fastcall NicXmit(CNicUser* User, DWORD Unknown, PVOID Buffer, DWORD Length, PVOID CompletionContext);
    static VOID __fastcall NicTimerWaitForDeviceAddDpc(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
    static VOID __fastcall NicTimerAdvanceInitStageDpc(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
    VOID        __fastcall ContinueAsyncCloseAndDropLock();
    static VOID __fastcall DpcControlSwitchProcsRoutine(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
    static VOID __fastcall AsyncCompletionRoutineBulkRecv(PUSBD_ASYNC_REQUEST Request, NTSTATUS Status);
    static VOID __fastcall AsyncCompletionRoutineInterruptStatus(PUSBD_ASYNC_REQUEST Request, NTSTATUS Status);
    VOID        __fastcall StartInterruptLinkStatus();
    VOID        __fastcall PauseInterruptLinkStatus();
    BOOL        __fastcall IsInterruptLinkStatusInFlight();
    BOOL        __fastcall IsInterruptLinkStatusParked();
    VOID        __fastcall ResetTransportEndpoint(USBENET_TRANSPORT_PIPE Pipe);
    VOID        __fastcall SchedulePipeResetOnUsbCpu(DWORD PipeMask, BOOL RefillReceive);
    static VOID __fastcall DpcPipeResetSwitchProcsRoutine(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
    VOID        __fastcall ResetUsbDevice();
    VOID        __fastcall CompleteInterruptLinkStatus(NTSTATUS Status);
    VOID        __fastcall SubmitReceivePacket(PRECV_TRANSFER Packet);
    VOID        __fastcall SubmitReceive();
    static VOID __fastcall AsyncCompletionRoutineStartReceiving(PUSBD_ASYNC_REQUEST Request, NTSTATUS Status);
    static VOID __fastcall AsyncCompletionRoutineBulkXmit(PUSBD_ASYNC_REQUEST Request, NTSTATUS Status);
    static VOID __fastcall DpcBulkXmitSwitchProcsRoutine(PKDPC Dpc, PVOID DeferredContext, PVOID SystemArgument1, PVOID SystemArgument2);
    VOID        __fastcall BeginPowerDownAndClose();
    BOOL        __fastcall IsPowerDownComplete();
    DWORD       __fastcall GetReceiveInFlightCount();
    VOID        __fastcall BeginRemove();
    VOID        __fastcall DriverEntry();
    static VOID __fastcall AsyncCompletionRoutineClose(PUSBD_ASYNC_REQUEST Request, NTSTATUS Status);
    VOID        __fastcall StartReceiving();
    VOID        __fastcall CompleteStopReceiving(NTSTATUS Status);
    VOID        __fastcall WriteNodeId();
    static VOID __fastcall BeginRemoveDeviceExtension(PVOID DeviceExtension);
    VOID        __fastcall UpdateRecvFilter();
    static VOID __fastcall AsyncCompletionRoutineStopReceiving(PUSBD_ASYNC_REQUEST Request, NTSTATUS Status);
    // ScanGeneration: solo para el escaneo del worker (ver EnetDetachGate).
    VOID        __fastcall NicAttachUser(CNicUser* User, const DWORD* ScanGeneration = NULL);
    BOOL        __fastcall NicDetachUser(CNicUser* User);
    VOID        __fastcall NotifyLinkStateChangedToUsers();
    VOID        __fastcall StopAndRestartReceiving();
    NTSTATUS    __fastcall NicDoSetOpt(CNicUser* User, DWORD Option, const PBYTE OptionValue, DWORD OptionLength, PDWORD Result);
    NTSTATUS    __fastcall NicDoGetOpt(CNicUser* User, DWORD Option, PBYTE OptionValue, DWORD* OptionLength, PDWORD Result);
    VOID        __fastcall PrintThroughputStats(DWORD CurrentTick);
    VOID        __fastcall NoteReceiveRestart();
    VOID        __fastcall NicDoTimerRunning();
    static VOID __fastcall NicTimerRunningDpc(PKDPC Dpc, PVOID Context, PVOID SystemArgument1, PVOID SystemArgument2);
    VOID        __fastcall AdvanceInitStage();
    VOID        __fastcall Init(PUSBD_DEVICE_NODE DeviceNode, const PUSB_ENDPOINT_DESCRIPTOR InterruptEndpointDescriptor, const PUSB_ENDPOINT_DESCRIPTOR ReceiveEndpointDescriptor, const PUSB_ENDPOINT_DESCRIPTOR TransmitEndpointDescriptor);
    VOID        __fastcall NicSetUnicastAddress(CEnetAddr* Address, DWORD AddressSlot);
    static VOID __fastcall InitDeviceExtension(CUsbEnet* DeviceExtension, PUSBD_DEVICE_NODE DeviceNode, const PUSB_ENDPOINT_DESCRIPTOR DefaultEndpoint, const PUSB_ENDPOINT_DESCRIPTOR ReceiveEndpoint, const PUSB_ENDPOINT_DESCRIPTOR TransmitEndpoint);
    BOOL        __fastcall IsUserAttached(CNicUser* User);
    DWORD       SnapshotUsers(CNicUser** Users, DWORD Capacity);
    BOOL        ForgetUser(CNicUser* User);
    VOID        BeginUserDetach();
    VOID        EndUserDetach();
    BOOL        BeginUserScan(DWORD* Generation);

    static __forceinline CNicUser* GetUsbEnetUserFromEntry(PLIST_ENTRY Entry) {
        PUSB_ENET_USER_ENTRY TrackedUser = CONTAINING_RECORD(Entry, USB_ENET_USER_ENTRY, Link);
        return TrackedUser->User;
    }

private:

};
// El original llevaba 64 envios y 48 recepciones; lo recortado se descuenta.
enum {
    UsbEnetTrimmedBytes = (64 - XMIT_TRACKER_COUNT) * 0x44 + (48 - RECV_PACKET_COUNT) * 0x24
};
#if DEVKIT_ONLY
C_ASSERT(sizeof(CUsbEnet) == 0x1EFC - UsbEnetTrimmedBytes);
#else
C_ASSERT(sizeof(CUsbEnet) == 0x1EC4 - UsbEnetTrimmedBytes);
#endif

VOID CUsbEnetServiceDeferredLinkNotifications();

extern CUsbEnet g_UsbEnet;
