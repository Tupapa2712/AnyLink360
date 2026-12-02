#ifndef BT360_KRNL_USBD_H
#define BT360_KRNL_USBD_H

#include <xtl.h>
#include <stddef.h>
#include <stdarg.h>

typedef long NTSTATUS;
typedef BYTE KIRQL;

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

#define STATUS_SUCCESS              ((NTSTATUS)0x00000000L)
#define STATUS_CANCELLED            ((NTSTATUS)0xC0000120L)

#define OBJ_CASE_INSENSITIVE        0x00000040UL

#define FILE_SUPERSEDE              0x00000000UL
#define FILE_OPEN                   0x00000001UL
#define FILE_CREATE                 0x00000002UL
#define FILE_OPEN_IF                0x00000003UL
#define FILE_OVERWRITE              0x00000004UL
#define FILE_OVERWRITE_IF           0x00000005UL

#define FILE_WRITE_THROUGH          0x00000002UL
#define FILE_SYNCHRONOUS_IO_NONALERT 0x00000020UL
#define FILE_NON_DIRECTORY_FILE      0x00000040UL

#define EX_CREATE_FLAG_SUSPENDED    0x00000001UL
#define EX_CREATE_FLAG_SYSTEM       0x00000002UL

/* USB descriptor & transfer type constants (USB 2.0 spec) */
#define USB_ENDPOINT_TYPE_CONTROL     0
#define USB_ENDPOINT_TYPE_ISOCHRONOUS 1
#define USB_ENDPOINT_TYPE_BULK        2
#define USB_ENDPOINT_TYPE_INTERRUPT   3

#define USB_DIRECTION_OUT             0
#define USB_DIRECTION_IN              1

#define USB_CLASS_WIRELESS            0xE0
#define USB_SUBCLASS_RF_CONTROLLER    0x01
#define USB_PROTOCOL_BLUETOOTH        0x01

/* Xbox 360 kernel basic structs */
typedef struct _STRING {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING, *PANSI_STRING;

typedef struct _OBJECT_ATTRIBUTES {
    HANDLE       RootDirectory;
    PANSI_STRING ObjectName;
    ULONG        Attributes;
} OBJECT_ATTRIBUTES, *POBJECT_ATTRIBUTES;

typedef struct _IO_STATUS_BLOCK {
    union {
        NTSTATUS Status;
        PVOID    Pointer;
    } u;
    ULONG_PTR Information;
} IO_STATUS_BLOCK, *PIO_STATUS_BLOCK;

typedef union _LARGE_INTEGER_K {
    struct {
        ULONG LowPart;
        LONG  HighPart;
    } u;
    LONGLONG QuadPart;
} LARGE_INTEGER_K, *PLARGE_INTEGER_K;

typedef struct _XBOX_KRNL_VERSION {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION, *PXBOX_KRNL_VERSION;

/*
 * Xbox 360 KDPC layout verified directly against xboxkrnld.exe:
 * - KeInitializeDpc (0x80099680): Type=+0x00 (0x13), Inserted=+0x02 (0),
 *   TargetNumber=+0x03 (0), DeferredRoutine=+0x0C, DeferredContext=+0x10.
 * - KeInsertQueueDpc (0x800996A0): TargetNumber = ProcessorNumber + 1 (CPU 2 => 3).
 */
struct _KDPC_K;
typedef VOID (*PKDEFERRED_ROUTINE_K)(
    struct _KDPC_K* Dpc,
    PVOID           DeferredContext,
    PVOID           SystemArgument1,
    PVOID           SystemArgument2
);

typedef struct _KDPC_K {
    USHORT               Type;            /* +0x00: 0x0013 */
    BYTE                 Inserted;        /* +0x02 */
    BYTE                 TargetNumber;    /* +0x03: ProcessorNumber + 1 (CPU 2 = 3) */
    LIST_ENTRY           DpcListEntry;    /* +0x04..+0x0B */
    PKDEFERRED_ROUTINE_K DeferredRoutine; /* +0x0C */
    PVOID                DeferredContext; /* +0x10 */
    PVOID                SystemArgument1; /* +0x14 */
    PVOID                SystemArgument2; /* +0x18 */
} KDPC_K, *PKDPC_K;

/* Standard USB 2.0 descriptors (multi-byte fields are LITTLE-ENDIAN on wire) */
#pragma pack(push, 1)
typedef struct _USB_DEVICE_DESCRIPTOR {
    BYTE   bLength;
    BYTE   bDescriptorType;
    USHORT bcdUSB;
    BYTE   bDeviceClass;
    BYTE   bDeviceSubClass;
    BYTE   bDeviceProtocol;
    BYTE   bMaxPacketSize0;
    USHORT idVendor;
    USHORT idProduct;
    USHORT bcdDevice;
    BYTE   iManufacturer;
    BYTE   iProduct;
    BYTE   iSerialNumber;
    BYTE   bNumConfigurations;
} USB_DEVICE_DESCRIPTOR, *PUSB_DEVICE_DESCRIPTOR;

typedef struct _USB_INTERFACE_DESCRIPTOR {
    BYTE bLength;
    BYTE bDescriptorType;
    BYTE bInterfaceNumber;
    BYTE bAlternateSetting;
    BYTE bNumEndpoints;
    BYTE bInterfaceClass;
    BYTE bInterfaceSubClass;
    BYTE bInterfaceProtocol;
    BYTE iInterface;
} USB_INTERFACE_DESCRIPTOR, *PUSB_INTERFACE_DESCRIPTOR;

typedef struct _USB_ENDPOINT_DESCRIPTOR {
    BYTE   bLength;
    BYTE   bDescriptorType;
    BYTE   bEndpointAddress;
    BYTE   bmAttributes;
    USHORT wMaxPacketSize;
    BYTE   bInterval;
} USB_ENDPOINT_DESCRIPTOR, *PUSB_ENDPOINT_DESCRIPTOR;

typedef struct _USB_SETUP_PACKET {
    BYTE   bmRequestType;
    BYTE   bRequest;
    USHORT wValue;   /* little-endian */
    USHORT wIndex;   /* little-endian */
    USHORT wLength;  /* little-endian */
} USB_SETUP_PACKET, *PUSB_SETUP_PACKET;
#pragma pack(pop)

/* Xbox 360 kernel USB Transfer Request Block (verified in OHCI/EHCI) */
struct _USB_TRB;
typedef VOID (*PUSB_TRB_CALLBACK)(struct _USB_TRB* Trb, NTSTATUS Status);

typedef struct _USB_TRB {
    DWORD             endpoint;        /* +0x00 */
    PUSB_TRB_CALLBACK callback;        /* +0x04 */
    DWORD             savedEndpoint;   /* +0x08 */
    DWORD             nextLink;        /* +0x0C */
    BYTE              flags;           /* +0x10 */
    BYTE              state;           /* +0x11 */
    BYTE              controllerIndex; /* +0x12 */
    BYTE              endpointIndex;   /* +0x13 */
    PVOID             buffer;          /* +0x14 */
    DWORD             length;          /* +0x18 */
} USB_TRB, *PUSB_TRB;

typedef struct _USB_CONTROL_TRB {
    USB_TRB          trb;              /* +0x00..+0x1B */
    DWORD            reserved;         /* +0x1C..+0x1F */
    USB_SETUP_PACKET setupPacket;      /* +0x20..+0x27 */
} USB_CONTROL_TRB, *PUSB_CONTROL_TRB;

/* Xbox 360 kernel USB_DRIVER_OBJECT (verified at 0x8010E010 / 0x8010A838) */
struct _USB_DRIVER_OBJECT;

typedef VOID (*PUSB_ADD_DEVICE_FN)(PVOID DeviceHandle);
typedef VOID (*PUSB_REMOVE_DEVICE_FN)(PVOID DeviceHandle);
typedef BOOL (*PUSB_MATCH_DEVICE_FN)(
    const USB_INTERFACE_DESCRIPTOR* InterfaceDesc,
    const USB_DEVICE_DESCRIPTOR*    DeviceDesc,
    struct _USB_DRIVER_OBJECT*      DriverObject
);
typedef VOID (*PUSB_NOTIFY_FN)(PVOID DeviceHandle, DWORD Arg1, PVOID Arg2);

typedef struct _USB_DRIVER_OBJECT {
    LIST_ENTRY            ListEntry;     /* +0x00: MUST be { NULL, NULL } */
    DWORD                 Flags;         /* +0x08: 0x00020000 */
    PUSB_ADD_DEVICE_FN    AddDevice;     /* +0x0C */
    PUSB_REMOVE_DEVICE_FN RemoveDevice;  /* +0x10 */
    PUSB_MATCH_DEVICE_FN  MatchDevice;   /* +0x14 */
    PUSB_NOTIFY_FN        OptionalNotify;/* +0x18: NULL */
} USB_DRIVER_OBJECT, *PUSB_DRIVER_OBJECT;

/* Compile-time ABI offset checks against xboxkrnld.exe */
typedef char bt360_assert_dpc_num  [(offsetof(KDPC_K, TargetNumber)         == 0x03) ? 1 : -1];
typedef char bt360_assert_dpc_rtn  [(offsetof(KDPC_K, DeferredRoutine)      == 0x0C) ? 1 : -1];
typedef char bt360_assert_dpc_ctx  [(offsetof(KDPC_K, DeferredContext)      == 0x10) ? 1 : -1];
typedef char bt360_assert_trb_cb   [(offsetof(USB_TRB, callback)            == 0x04) ? 1 : -1];
typedef char bt360_assert_trb_ep   [(offsetof(USB_TRB, savedEndpoint)       == 0x08) ? 1 : -1];
typedef char bt360_assert_trb_buf  [(offsetof(USB_TRB, buffer)              == 0x14) ? 1 : -1];
typedef char bt360_assert_trb_len  [(offsetof(USB_TRB, length)              == 0x18) ? 1 : -1];
typedef char bt360_assert_ctrl_pkt [(offsetof(USB_CONTROL_TRB, setupPacket) == 0x20) ? 1 : -1];
typedef char bt360_assert_drv_add  [(offsetof(USB_DRIVER_OBJECT, AddDevice) == 0x0C) ? 1 : -1];
typedef char bt360_assert_drv_rem  [(offsetof(USB_DRIVER_OBJECT, RemoveDevice) == 0x10) ? 1 : -1];
typedef char bt360_assert_drv_mat  [(offsetof(USB_DRIVER_OBJECT, MatchDevice)  == 0x14) ? 1 : -1];
typedef char bt360_assert_drv_opt  [(offsetof(USB_DRIVER_OBJECT, OptionalNotify) == 0x18) ? 1 : -1];

#ifdef __cplusplus
extern "C" {
#endif

extern PXBOX_KRNL_VERSION XboxKrnlVersion;

VOID     DbgPrint(const char* Format, ...);
VOID     RtlInitAnsiString(PANSI_STRING DestinationString, const char* SourceString);
int      RtlSnprintf(char* Buffer, size_t Count, const char* Format, ...);
int      RtlVsnprintf(char* Buffer, size_t Count, const char* Format, va_list Args);

KIRQL    KfAcquireSpinLock(PULONG SpinLock);
VOID     KfReleaseSpinLock(PULONG SpinLock, KIRQL NewIrql);

VOID     KeInitializeDpc(PKDPC_K Dpc, PKDEFERRED_ROUTINE_K DeferredRoutine, PVOID DeferredContext);
BOOLEAN  KeInsertQueueDpc(PKDPC_K Dpc, PVOID SystemArgument1, PVOID SystemArgument2);
BOOLEAN  KeRemoveQueueDpc(PKDPC_K Dpc);

NTSTATUS NtCreateFile(
    PHANDLE            FileHandle,
    ULONG              DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    PIO_STATUS_BLOCK   IoStatusBlock,
    PLARGE_INTEGER_K   AllocationSize,
    ULONG              FileAttributes,
    ULONG              ShareAccess,
    ULONG              CreateDisposition,
    ULONG              CreateOptions
);

NTSTATUS NtReadFile(
    HANDLE           FileHandle,
    HANDLE           Event,
    PVOID            ApcRoutine,
    PVOID            ApcContext,
    PIO_STATUS_BLOCK IoStatusBlock,
    PVOID            Buffer,
    ULONG            Length,
    PLARGE_INTEGER_K ByteOffset
);

NTSTATUS NtWriteFile(
    HANDLE           FileHandle,
    HANDLE           Event,
    PVOID            ApcRoutine,
    PVOID            ApcContext,
    PIO_STATUS_BLOCK IoStatusBlock,
    PVOID            Buffer,
    ULONG            Length,
    PLARGE_INTEGER_K ByteOffset
);

NTSTATUS NtClose(HANDLE Handle);

NTSTATUS KeDelayExecutionThread(ULONG WaitMode, BOOLEAN Alertable, PLARGE_INTEGER_K Interval);

typedef VOID (*PTHREAD_START_FN_K)(PVOID StartContext);
typedef VOID (*PAPI_THREAD_STARTUP_FN_K)(PTHREAD_START_FN_K StartRoutine, PVOID StartContext);

NTSTATUS ExCreateThread(
    PHANDLE                  ThreadHandle,
    ULONG                    StackSize,
    PULONG                   ThreadId,
    PAPI_THREAD_STARTUP_FN_K ApiThreadStartup,
    PTHREAD_START_FN_K       StartRoutine,
    PVOID                    Parameter,
    ULONG                    CreationFlags
);

VOID     XapiThreadStartup(PTHREAD_START_FN_K StartRoutine, PVOID StartContext);

NTSTATUS XexGetModuleHandle(const char* ModuleName, PHANDLE ModuleHandle);
NTSTATUS XexGetProcedureAddress(HANDLE ModuleHandle, ULONG Ordinal, PVOID* Address);

/* Xbox 360 USBD kernel exports (linked directly via xboxkrnl.lib) */
VOID UsbdRegisterDriverObject(PUSB_DRIVER_OBJECT DriverObject);
VOID UsbdUnregisterDriverObject(PUSB_DRIVER_OBJECT DriverObject);

/* The routines below MUST be called on CPU 2 at IRQL == DISPATCH_LEVEL */
VOID UsbdAddDeviceComplete(PVOID DeviceHandle, NTSTATUS Status);
VOID UsbdRemoveDeviceComplete(PVOID DeviceHandle);

PUSB_DEVICE_DESCRIPTOR   UsbdGetDeviceDescriptor(PVOID DeviceHandle);
PUSB_ENDPOINT_DESCRIPTOR UsbdGetEndpointDescriptor(
    PVOID DeviceHandle,
    ULONG EndpointIndex,
    ULONG TransferType,
    ULONG Direction
);
ULONG    UsbdGetDeviceSpeed(PVOID DeviceHandle);

NTSTATUS UsbdOpenDefaultEndpoint(PVOID DeviceHandle, DWORD* OutEndpoint);
NTSTATUS UsbdOpenEndpoint(
    PVOID  DeviceHandle,
    ULONG  TransferType,
    ULONG  EndpointAddress,
    ULONG  MaxPacketLength,
    ULONG  Interval,
    DWORD* OutEndpoint
);

/* Xbox 360 kernel Isochronous TRB (verified in OHCI_QueueIsoch @ 0x800DC9A8 on 2.0.17559.0) */
struct _USB_ISOCH_TRB;
typedef VOID (*PUSB_ISOCH_CALLBACK)(
    struct _USB_ISOCH_TRB* Trb,
    NTSTATUS               Status,
    const USHORT*          ActualLengths,
    const BYTE*            FrameStatuses
);

typedef struct _USB_ISOCH_TRB {
    DWORD               next;          /* +0x00 */
    PUSB_ISOCH_CALLBACK callback;      /* +0x04 */
    DWORD               endpoint;      /* +0x08 */
    DWORD               savedEndpoint; /* +0x0C */
    PVOID               buffer;        /* +0x10 (128-byte aligned DMA buffer) */
    ULONG               totalLength;   /* +0x14 (sum of FrameLengths[]) */
    BYTE                frameCount;    /* +0x18 (1..8 frames per OHCI ITD) */
    BYTE                reserved[3];   /* +0x19..+0x1B */
} USB_ISOCH_TRB, *PUSB_ISOCH_TRB;

VOID     UsbdQueueAsyncTransfer(PVOID DeviceHandle, PVOID Trb);
VOID     UsbdQueueIsochTransfer(PVOID DeviceHandle, PUSB_ISOCH_TRB IsochTrb, const USHORT* FrameLengths);
VOID     UsbdCancelAsyncTransfer(PVOID Trb);
VOID     UsbdQueueCloseDefaultEndpoint(PVOID DeviceHandle, PVOID Trb);
VOID     UsbdQueueCloseEndpoint(PVOID DeviceHandle, PVOID Trb);

#ifdef __cplusplus
}
#endif

static __inline USHORT bt_bswap16(USHORT v) {
    return (USHORT)((v >> 8) | (v << 8));
}

#endif /* BT360_KRNL_USBD_H */
