// SPDX-License-Identifier: GPL-3.0-or-later
#include "usb_bt_driver.h"
#include "anylink_ipc.h"
#include "anylink_time.h"
#include "dev_restart.h"
#include "device_report.h"
#include "config_store.h"
#include "audio_capture.h"
#include "bt_hid.h"
#include "bt_stack.h"
#include "logger.h"
#include "lang.h"
#include "sbc_encoder.h"
#include "usb_audio.h"
#include "usb_hid.h"
#include "usb_filter.h"
#include "hid_parse.h"
#include "ble_hogp.h"
#include "ble_link.h"
#include "xbox_hooks.h"
#include "ampjack_bridge.h"
#include "usb_hci_core.h"
#include "bt_chipset.h"
#include "firmware_store.h"
#include "dongle_ini.h"
#include "usb_enet.h"
#include "usb_enet_logic.h"
#include "voice_sync.h"
#include "health.h"
#include "bt_scan_policy.h"
#include "bt_worker_policy.h"
#include "bt_node_verify.h"
#include "bt_boot_guard.h"
#include "bt_usbd_state.h"
#include "bt_rx_path.h"
#include "usbd_call_ring.h"
#include "sys_mem.h"
#include "bt_recover_policy.h"
#include "audio_drift_policy.h"
#include "bt_notify_policy.h"
#include "bt_a2dp_policy.h"
#include "audio_capture_policy.h"
#include "usb_cold_owner_policy.h"
#include "wifi/usb_bandwidth_policy.h"
#include "wifi/usb_combo_hold.h"
#include "wifi/usb_combo_owner.h"
#include "wifi/usb_modeswitch.h"
#include "wifi/wifi_thread.h"
#include "wifi/wifi_usb_port.h"
#include "wifi/usb_tether.h"
#include "wifi/usb_tether_proto.h"
#include "new_device.h"
#if ANYLINK_WIFI_AIC
#include "wifi/aic8800/aic_usb_boot.h"
#include "wifi/aic8800/aic_wifi_usb.h"
#endif

#include <math.h>
#include "usb_cfg_walk.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef _XBOX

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

// Kernels retail con ABI USBD/XAM estable (RGH, JTAG, cualquier metodo).
static bool IsSupportedKernelBuild(unsigned short build) {
    switch (build) {
        case 17559: case 17511: case 17489: case 17349: case 17150: case 16747:
        case 16537: case 16202: case 15574: case 14719: case 14699:
        case 13604: case 13599: case 12611:
            return true;
        default:
            return false;
    }
}

// Ordinals verificados en xboxkrnl.lib (SDK 2.0.21256.0)
static const u32 ORD_USBD_ADD_DEVICE_COMPLETE      = 740u;
static const u32 ORD_USBD_CANCEL_ASYNC_TRANSFER    = 741u;
static const u32 ORD_USBD_GET_DEVICE_SPEED         = 742u;
static const u32 ORD_USBD_GET_ENDPOINT_DESCRIPTOR  = 744u;
static const u32 ORD_USBD_OPEN_DEFAULT_ENDPOINT    = 746u;
static const u32 ORD_USBD_OPEN_ENDPOINT            = 747u;
static const u32 ORD_USBD_QUEUE_ASYNC_TRANSFER     = 748u;
static const u32 ORD_USBD_QUEUE_CLOSE_DEFAULT_EP   = 749u;
static const u32 ORD_USBD_QUEUE_CLOSE_ENDPOINT     = 750u;
static const u32 ORD_USBD_REMOVE_DEVICE_COMPLETE   = 751u;
static const u32 ORD_USBD_REGISTER_DRIVER_OBJECT   = 755u;
static const u32 ORD_USBD_UNREGISTER_DRIVER_OBJECT = 756u;
static const u32 ORD_USBD_RESET_DEVICE             = 758u;
static const u32 ORD_USBD_GET_DEVICE_DESCRIPTOR    = 759u;
static const u32 ORD_USBD_GET_ROOT_HUB_DEVICE_NODE = 880u;
static const u32 ORD_USBD_GET_PORT_DEVICE_NODE     = 881u;
static const u32 ORD_USBD_RESET_ENDPOINT           = 892u;
static const u32 ORD_KE_INIT_DPC                   = 0x6Fu;
static const u32 ORD_KE_INSERT_DPC                 = 0x7Bu;

// Clases y tipos USB
static const u8  USB_CLASS_MASS_STORAGE            = 0x08u;
static const int USB_EP_TYPE_CONTROL               = 0x00;
static const int USB_EP_TYPE_BULK                  = 0x02;
static const int USB_EP_TYPE_INTERRUPT             = 0x03;
static const int USB_DIR_OUT                       = 0x00;
static const int USB_DIR_IN                        = 0x01;

// Opcodes HCI Bluetooth (host-order; enviados en wire como Little-Endian)
static const u16 HCI_OP_INQUIRY_REQ                = 0x0401u;
static const u16 HCI_OP_INQUIRY_CANCEL_REQ         = 0x0402u;
static const u16 HCI_OP_REMOTE_NAME_REQ            = 0x0419u;
static const u16 HCI_OP_REMOTE_NAME_CANCEL         = 0x041Au;
static const u16 HCI_OP_SET_EVENT_MASK             = 0x0C01u;
static const u16 HCI_OP_RESET_CTRL                 = 0x0C03u;
static const u16 HCI_OP_SET_EVENT_FILTER           = 0x0C05u;
static const u16 HCI_OP_WRITE_INQUIRY_MODE         = 0x0C45u;
static const u16 HCI_OP_READ_LOCAL_VER             = 0x1001u;
static const u16 HCI_OP_READ_BD_ADDR_CTRL          = 0x1009u;
static const u16 HCI_OP_RTL_READ_ROM_VER           = 0xFC6Du;

// Eventos HCI
static const u8  HCI_EVT_INQUIRY_COMPLETE          = 0x01u;
static const u8  HCI_EVT_INQUIRY_RESULT            = 0x02u;
static const u8  HCI_EVT_REMOTE_NAME_COMPLETE      = 0x07u;
static const u8  HCI_EVT_COMMAND_COMPLETE          = 0x0Eu;
static const u8  HCI_EVT_COMMAND_STATUS            = 0x0Fu;
static const u8  HCI_EVT_INQUIRY_RESULT_RSSI       = 0x22u;
static const u8  HCI_EVT_EXT_INQUIRY_RESULT        = 0x2Fu;

typedef struct _XBOX_KRNL_VERSION_BT {
    WORD Major;
    WORD Minor;
    WORD Build;
    WORD Qfe;
} XBOX_KRNL_VERSION_BT, *PXBOX_KRNL_VERSION_BT;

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
    extern PXBOX_KRNL_VERSION_BT XboxKrnlVersion;
    VOID __stdcall KeInitializeEvent(PVOID Event, ULONG Type, BOOLEAN State);
    LONG __stdcall KeSetEvent(PVOID Event, LONG Increment, BOOLEAN Wait);
    LONG __stdcall KeWaitForSingleObject(PVOID Object, ULONG WaitReason, ULONG WaitMode,
                                         BOOLEAN Alertable, LONGLONG* Timeout);
}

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
    u8  bLength;
    u8  bDescriptorType;
    u8  bInterfaceNumber;
    u8  bAlternateSetting;
    u8  bNumEndpoints;
    u8  bInterfaceClass;
    u8  bInterfaceSubClass;
    u8  bInterfaceProtocol;
    u8  iInterface;
};

struct UsbEndpointDescriptor {
    u8  bLength;
    u8  bDescriptorType;
    u8  bEndpointAddress;
    u8  bmAttributes;
    u16 wMaxPacketSize;
    u8  bInterval;
};

struct UsbSetupPacket {
    u8  bmRequestType;
    u8  bRequest;
    u16 wValue;   // Wire Little-Endian via BT_LE16()
    u16 wIndex;   // Wire Little-Endian via BT_LE16()
    u16 wLength;  // Wire Little-Endian via BT_LE16()
};
#pragma pack(pop)

// ABI exacta del kernel Xbox 360 (Retail 17559 USBD)
struct UsbDriverObject17559 {
    u32  links[2];
    u32  reserved;
    void (*AddDevice)(void* device);
    void (*RemoveDevice)(void* device);
    u32  (*MatchDevice)(const u8* candidateDesc, const UsbDeviceDescriptor* devDesc,
                        const UsbDriverObject17559* driver);
    void* optionalEvent;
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

struct UsbControlTrb {
    UsbTrb         trb;
    u8             pad[4];
    UsbSetupPacket packet;
};

// Validación estática de offsets PowerPC en tiempo de compilación (C++03)
typedef char assert_drv_size[(sizeof(UsbDriverObject17559) == 0x1Cu) ? 1 : -1];
typedef char assert_drv_add[(offsetof(UsbDriverObject17559, AddDevice) == 0x0Cu) ? 1 : -1];
typedef char assert_drv_rem[(offsetof(UsbDriverObject17559, RemoveDevice) == 0x10u) ? 1 : -1];
typedef char assert_drv_match[(offsetof(UsbDriverObject17559, MatchDevice) == 0x14u) ? 1 : -1];
typedef char assert_trb_size[(sizeof(UsbTrb) == 0x1Cu) ? 1 : -1];
typedef char assert_ctrl_size[(sizeof(UsbControlTrb) == 0x28u) ? 1 : -1];
typedef char assert_ctrl_pkt[(offsetof(UsbControlTrb, packet) == 0x20u) ? 1 : -1];

typedef const UsbDeviceDescriptor*   (*UsbdGetDeviceDescriptor_fn)(void* devHandle);
typedef const UsbEndpointDescriptor* (*UsbdGetEndpointDescriptor_fn)(void* devHandle, int index, int xferType, int dir);
typedef NTSTATUS (*UsbdAddDeviceComplete_fn)(void* devHandle, NTSTATUS status);
typedef NTSTATUS (*UsbdRemoveDeviceComplete_fn)(void* devHandle);
typedef NTSTATUS (*UsbdOpenDefaultEndpoint_fn)(void* devHandle, u32* outEp);
typedef NTSTATUS (*UsbdOpenEndpoint_fn)(void* devHandle, int xferType, int epAddr,
                                        int maxPktSize, int interval, u32* outEp);
typedef void     (*UsbdQueueAsyncTransfer_fn)(void* devHandle, void* trb);
typedef NTSTATUS (*UsbdCancelAsyncTransfer_fn)(void* trb);
typedef void     (*UsbdQueueCloseDefaultEp_fn)(void* devHandle, void* closeTrb);
typedef void     (*UsbdQueueCloseEndpoint_fn)(void* devHandle, void* closeTrb);
typedef void     (*UsbdRegisterDriverObject_fn)(UsbDriverObject17559* drv);
typedef void     (*UsbdUnregisterDriverObject_fn)(UsbDriverObject17559* drv);
typedef int      (*UsbdGetDeviceSpeed_fn)(void* devHandle);
// Export 758 (17559) tail-calls the reset implementation with r4=1.
// The R3 observed after return can be a root hub pointer, not an NTSTATUS.
typedef void (*UsbdResetDevice_fn)(void* devHandle);
typedef void*    (*UsbdGetRootHubDeviceNode_fn)(u32 controllerIndex);
typedef void*    (*UsbdGetPortDeviceNode_fn)(void* hubNode, u32 portIndex);
typedef void     (*UsbdResetEndpoint_fn)(void* devHandle, u32 epHandle, int resetDataToggle);

// Layout exacto de USBD_DEVICE_NODE (0x10 bytes) en retail 17559 para inspeccion
// de propiedad de solo lectura en [BT-COLD] sin abrir EP0 sobre drivers ajenos.
struct BtUsbdDeviceNode17559 {
    void* deviceExtension;
    void* driverObject;
    u8    locationFlags;
    u8    ep0MaxPacketSize;
    u8    devAddrEpIndex;
    u8    typeEnumFlags;
    u8    securityNodeIndex;
    u8    parentNodeIndex;
    u8    firstChildNodeIndex;
    u8    nextSiblingNodeIndex;
};
typedef char assert_bt_usbd_node_size[(sizeof(BtUsbdDeviceNode17559) == 0x10u) ? 1 : -1];

enum UsbInternalStage {
    USB_STAGE_NONE = 0,
    USB_STAGE_SET_CONFIG,
    USB_STAGE_READ_CONFIG,
    USB_STAGE_SET_INTERFACE,
    USB_STAGE_HCI_INIT,
    USB_STAGE_READY,
    USB_STAGE_ERROR,
    USB_STAGE_REMOVING
};

enum ColdBootState {
    COLD_IDLE = 0,
    COLD_WAIT_BOOT_GUARD,
    COLD_FAST_PROBE,
    COLD_SURGICAL_RESET,
    COLD_BACKOFF_PROBE,
    COLD_ATTACHED,
    COLD_FAULT_COOLDOWN
};


static bool ColdVoiceHooksDeferPending();

namespace {

static const int kPcmStageCap = 8192;

struct DriverGlobalState {
    // Punteros USBD resueltos dinámicamente de xboxkrnl.exe
    UsbdGetDeviceDescriptor_fn    p_GetDeviceDescriptor;
    UsbdGetEndpointDescriptor_fn  p_GetEndpointDescriptor;
    UsbdAddDeviceComplete_fn      p_AddDeviceComplete;
    UsbdRemoveDeviceComplete_fn   p_RemoveDeviceComplete;
    UsbdOpenDefaultEndpoint_fn    p_OpenDefaultEndpoint;
    UsbdOpenEndpoint_fn           p_OpenEndpoint;
    UsbdQueueAsyncTransfer_fn     p_QueueAsyncTransfer;
    UsbdCancelAsyncTransfer_fn    p_CancelAsyncTransfer;
    UsbdQueueCloseDefaultEp_fn    p_CloseDefaultEndpoint;
    UsbdQueueCloseEndpoint_fn     p_CloseEndpoint;
    UsbdRegisterDriverObject_fn   p_RegisterDriverObject;
    UsbdUnregisterDriverObject_fn p_UnregisterDriverObject;
    UsbdGetDeviceSpeed_fn         p_GetDeviceSpeed;
    UsbdResetDevice_fn            p_ResetDevice;
    UsbdGetRootHubDeviceNode_fn   p_GetRootHubDeviceNode;
    UsbdGetPortDeviceNode_fn      p_GetPortDeviceNode;
    UsbdResetEndpoint_fn          p_ResetEndpoint;

    // Objeto de driver estático registrado en la lista enlazada de USBD
    UsbDriverObject17559 driverObj;
    volatile LONG        driverRegistered;
    volatile LONG        coldBootRetryDone;
    volatile LONG        deviceAttachLock;
    volatile LONG        attachedViaColdBoot;
    volatile LONG        coldBootWorkerProbeDone;
    volatile LONG        coldBootSecondRetryDone;
    volatile LONG        coldBootProbeActive;
    volatile LONG        coldBootResetIssued;
    u8                   coldCtrl;
    u8                   coldPort;
    volatile LONG        coldPortValid;
    volatile LONG        coldPortResetDone;
    u8                   learnedCtrl;
    u8                   learnedPort;
    volatile LONG        learnedPortValid;
    volatile LONG        audioMatchVidPid[4]; // Lock-free pending UAC1 USB audio (vid<<16|pid) table
    volatile LONG        hidObsPending;     // Hay una observacion HID pendiente de log
    u16                  hidObsVid;
    u16                  hidObsPid;
    u8                   hidObsSub;
    u8                   hidObsProto;
    volatile LONG        xinObsSig;         // Firma VID/PID ya anotada (anti-spam)
    volatile LONG        xinObsPending;     // Dispositivo Xbox nativo visto (rechazado, solo log)
    u16                  xinObsVid;
    u16                  xinObsPid;
    u8                   xinObsDevClass;
    u8                   xinObsDevSub;
    u8                   xinObsDevProto;
    volatile LONG        aicSemiObsSig;
    volatile LONG        aicSemiObsPending;
    u16                  aicSemiObsVid;
    u16                  aicSemiObsPid;
    u8                   aicSemiObsDevClass;
    volatile LONG        lateFwRetryCount;
    volatile LONG        ohciRescanDone;    // Re-enumeración OHCI segura ya aplicada
    volatile LONG        nextColdProbeMs;   // Proximo sondeo en frio (GetTickCount absoluto)
    void*                forceDetachDevice; // dispositivo a soltar si el reset USB no re-enumera
    DWORD                forceDetachAtMs;   // instante a partir del cual forzar el cierre
    volatile LONG        coldState;         // ColdBootState
    volatile LONG        coldProbeAttempts; // intentos en el ciclo actual (hotplug lo reinicia)
    volatile LONG        coldResetCount;    // resets quirurgicos por puerto/dispositivo (max 3)
    volatile LONG        coldDirectAttachCount;
    volatile LONG        coldDirectAttachPending; // forzar Direct attach tras reset 0/fallido
    volatile LONG        coldPortKey;       // ctrl/puerto/depth actual
    volatile LONG        coldReportTriedKey; // portKey ya reofertado via UsbdReportDeviceConnect
    volatile LONG        reconfiguringEp0;  // suprime rearme EP 0x81 / 0xC0051004 durante SET_CONFIG(0->1)
    DWORD                coldLastResetMs;
    volatile LONG        coldCooldownUntilMs;
    volatile LONG        hciRecoverAttempts;
    volatile LONG        hciRecoverCooldownUntilMs;
    DWORD                workerStartTicks;
    // Guard de arranque: durante el logo de Xbox no se inicializa HCI ni se
    // resetean puertos USB. Evita cuelgues con auriculares BT ya encendidos.
    volatile LONG        bootGuardEnabled;
    volatile LONG        bootGuardReady;
    volatile LONG        bootGuardLogged;
    volatile LONG        bootWaitLogged;
    volatile LONG        bootAutoRescanDone;
    DWORD                bootGuardUntilMs;
    DWORD                attachCompletedAtMs;
    volatile LONG        coldVoiceDeferLogged;
    volatile LONG        runtimeStallRecoveryPending; // 0xC0051005 en runtime -> FAST_PROBE automatico
    volatile LONG        bootStallDetected;           // 0xC0051005 visto durante boot guard
    volatile LONG        runtimeRecoveryCount;        // recuperaciones runtime recientes (cooldown)
    DWORD                runtimeRecoveryLastMs;
    // Concurrencia USBD universal: nodo activo + generacion monotona de attach.
    // Los callbacks/completados de una instancia previa se ignoran por gen.
    volatile LONG        attachGen;
    volatile LONG        nodeLock;
    volatile LONG        ctrlTrbGen;
    volatile LONG        intrTrbGen;
    volatile LONG        bulkInTrbGen;
    volatile LONG        bulkOutTrbGen[2];
    volatile LONG        closeTrbGen;
    // Transicion limpia AddDevice nuevo con nodo anterior pendiente de desmontaje.
    volatile LONG        pendingAttachFlag;
    volatile LONG        pendingAttachFromUsbd;
    void*                pendingAttachDevice;
    DWORD                pendingAttachSinceMs;
    // Estabilidad HCI para reiniciar g_btRecoverCycles solo tras 30 s READY.
    volatile LONG        hciReadyStableSinceMs;
    volatile LONG        btActivityDepth; // scope de BT-COLD/BT-RECOVER en curso
    volatile LONG        resetReenumPending; // UsbdResetDevice emitido, esperando nodo/RemoveDevice
    // Diagnostico diferido (los callbacks USBD a DISPATCH_LEVEL jamas loguean).
    volatile LONG        staleCompletionIgnored;
    volatile LONG        staleRemoveLogPending;
    volatile LONG        staleRemoveLogNode;
    volatile LONG        staleRemoveLogActive;
    volatile LONG        staleRemoveLogGen;

    // Estado del dispositivo USB activo y bloques TRB (alineados a 128B: cache line L2 PowerPC)
    void*         device;
    u32           bulkInHandle;
    u32           bulkOutHandle;
    u32           bulkTxSlot;

    __declspec(align(128)) UsbControlTrb ctrlTrb;
    __declspec(align(128)) UsbTrb        intrTrb;
    __declspec(align(128)) UsbTrb        bulkInTrb;
    __declspec(align(128)) UsbTrb        bulkOutTrb0;
    __declspec(align(128)) UsbTrb        bulkOutTrb1;
    __declspec(align(128)) UsbTrb        closeTrb;

    // Reensambladores y buffers DMA alineados a linea de cache L2 PowerPC (128 B)
    __declspec(align(128)) u8 cmdBuf[384];
    __declspec(align(128)) u8 cmdBulkBuf[264];
    __declspec(align(128)) u8 cfgDescBuf[512];
    __declspec(align(128)) u8 intrRxChunk[128];
    __declspec(align(128)) u8 bulkRxBuf[512];
    __declspec(align(128)) u8 bulkTxBuf[2][896]; // 7 * 128B por slot; cubre ACL 640B + cabecera HCI
    volatile LONG rxQuiesce;           // sin serializador: no rearmar Interrupt/Bulk IN
    volatile LONG transitionLogPending; // OnCloseCompleteCb -> worker
    volatile LONG bulkOutLostHandle[2]; // handle + 1 del ACL que fallo en el slot
    u16           bulkOutSlotHandle[2];

    // Flags atómicos DPC <-> hilo pasivo
    volatile LONG stage;
    volatile LONG lastUsbError;
    volatile LONG lastBulkError;
    volatile LONG bulkErrorPending;
    volatile LONG ctrlPending;
    volatile LONG ctrlStatus;
    volatile LONG intrArmed;
    volatile LONG intrDepth;
    volatile LONG intrAgain;
    volatile LONG intrArmPosted;
    volatile LONG consecutiveIntrErrors;
    volatile LONG bulkInArmed;
    volatile LONG bulkInArmPosted;
    volatile LONG consecutiveBulkInErrors;
    volatile LONG bulkInDepth;
    volatile LONG bulkInAgain;
    volatile LONG bulkOutPending;
    volatile LONG bulkOutSlotBusy[2];
    volatile LONG bulkOutStatus;
    volatile LONG removing;
    volatile LONG removeCloseStarted;
    volatile LONG shuttingDown;
    volatile LONG workerRunning;
    volatile LONG attachLogPending;
    volatile LONG detachLogPending;
    volatile LONG errorLogPending;
    volatile LONG adapterChangedForUi;
    volatile LONG rejectedMsOrStorageCount;
    volatile LONG matchedVidPid;
    u8           matchedInterface;
    u8           matchedAltSetting;
    u8           matchedBy;          // BtDetectSource
    u8           matchedIfClass;
    u8           matchedIfSubClass;
    u8           matchedIfProtocol;
    u8           lastAttachReason;   // motivo del ultimo fallo de attach
    u32           hciCmdTimeoutOverrideMs;
    volatile LONG dongleIniReloadRequested;
    volatile LONG dongleIniLoadDone;

    // Estado Bluetooth, escaneo y conexión Fase 2.3
    CRITICAL_SECTION   lock;
    bool               lockInit;
    CRITICAL_SECTION   aclTxLock;
    bool               aclTxLockInit;
    HANDLE             workerThread;
    volatile LONG      scanRequested;
    volatile LONG      scanCancelRequested;
    volatile LONG      scanning;
    volatile LONG      lastInquiryTimedOut;
    volatile LONG      scanDeferred;
    volatile LONG      scanBackoffUntilMs;
    volatile LONG      scanRejectCount;
    DWORD              hciRecoverLastMs;
    volatile LONG      recoverRequested;
    volatile LONG      hciInitRetries;
    volatile LONG      hciResetRecoveryDone;
    volatile LONG      bulkOutFailStreak;
    DWORD              lastRecoverTick;
    volatile LONG      connectRequested;
    volatile LONG      disconnectRequested;
    volatile LONG      disconnectPadsRequested;
    u8                 disconnectQueue[8][6];   // con g_drv.lock
    volatile LONG      disconnectQueued;
    BtLinkShown        linkShown[24];  // copia para otros hilos, con g_drv.lock
    u32                linkShownCount;
    volatile LONG      profileModeRequested;
    volatile LONG      pendingProfileMode;
    BtDiscoveredDevice pendingConnectTarget;
    volatile LONG      pendingConnectManual;
    BtStack            btStack;
    bool               bleHciReady;
    AudioCapture*      audioCapture;
    SbcEncoder         sbcEncoder;
    bool               sbcConfiguredForStream;
    u32                a2dpTxFailStreak;
    bool               a2dpTxErrorNotified;
    short              pcmStage[kPcmStageCap];
    int                pcmStageShorts;
    DWORD              lastA2dpTickMs;
    u32                a2dpPktsSent;
    u32                a2dpPktsFailed;
    DWORD              a2dpStreamStartMs;
    LONGLONG           a2dpPerfFreq;
    LONGLONG           a2dpStreamStartQpc;
    LONGLONG           a2dpNextSendQpc;
    LONGLONG           a2dpEncQpcTotal;
    LONGLONG           a2dpUsbQpcTotal;
    u32                a2dpCredStalls;
    u32                a2dpPcmStalls;
    u32                a2dpLatencyTrims;
    u32                a2dpDriftDrops;
    u32                a2dpYieldStreak;
    A2dpBitpoolPolicy  a2dpBitpool;
    A2dpDiag           a2dpDiagLast;
    DWORD              a2dpDiagMs;
    u16                a2dpPeakPcm;
    u32                resamplePhase;
    short              resamplePrevL;
    short              resamplePrevR;
    volatile LONG      testToneRemainingSamples;
    volatile LONG      testToneContinuous;
    volatile LONG      audioExitPauseUntilMs;
    bool               a2dpInTitlePause;
    bool               a2dpPrebufPending;
    DWORD              a2dpPrebufStartMs;
    DWORD              a2dpLastTelemetryMs;
    bool               a2dpSilenceReady;
    u16                a2dpSilenceFrameBytes;
    u8                 a2dpSilence[752];
    HANDLE*            pExecModule;
    HANDLE             lastExecModule;
    u32                testTonePhase;
    volatile LONG      lastBulkOutUsbdStatus;
    bool               pcmCheckLogged;
    char               lastErrorText[128];
    char               appsDir[260];   // ruta Apps\AnyLink 360 (para firmware\)

    BtAdapterInfo      adapterInfo;
    BtDiscoveredDevice discovered[kMaxBtScanDevices];
    volatile LONG      discoveredCount;
};

static DriverGlobalState g_drv;

// Configuracion del boot guard (fuera de g_drv para sobrevivir al memset de
// Initialize y poder consultarse desde USB Ethernet sin carrera de arranque).
static volatile LONG g_bootGuardConfigured = 0;
static volatile LONG g_bootGuardColdBoot = 0;

// Contador persistente de ciclos de recuperacion BT (tope duro 3/3) y
// notificacion unica de agotamiento. No se reinicia en re-enumeraciones.
static volatile LONG g_btRecoverCycles = 0;
static volatile LONG g_btRecoverExhaustedNotified = 0;
static volatile LONG g_btRecoverStoppedLogged = 0;
static volatile LONG g_btActivityEndMs = 0;
static volatile LONG g_btUsbResetCount = 0;
static volatile LONG g_btColdReenumCount = 0;
static BtNotifyPolicy g_btNotifyPolicy;
// Propietario atomico unico para operaciones frias/reset USB BT <-> ENET.
static volatile LONG g_coldUsbOwner = USB_COLD_OWNER_NONE;
static volatile LONG g_coldUsbPauseUntilMs = 0;

// Reoferta de puertos en UnrecognizedPort (0x801A7FA0, retail 17559):
// permite acoplar el dongle BT en frio/reinicio tibio mediante
// UsbdReportDeviceConnect(hub, port) SIN reset de bus USB (mismo mecanismo
// probado en ENET-COLD). Falla cerrado (NULL) en cualquier otro kernel.
typedef void (__fastcall *BtUsbdReportConnectFn)(void* hubNode, u32 portIndex);
struct BtUnrecPortEntry17559 {
    void* hubDeviceNode;
    u8    portMask;
    u8    pad[3];
};
static const u32 kBtUnrecPortTable17559 = 0x801A7FA0u;
static const u32 kBtUnrecPortCount      = 8u;
static BtUsbdReportConnectFn g_pBtReportDeviceConnect = NULL;
static bool g_btReportConnectChecked = false;
static bool g_btColdUnrecLogged = false;
// Puertos sin identificar ya reofertados (solo con el turno USB frio cogido).
static BtColdUnknownPorts g_btColdUnknown;

// AddDevice en DPC jamas acopla ni llama a USBD: encola el nodo para el worker
// pasivo. Los rechazos (nodo distinto con dongle activo operativo o pendiente
// reemplazado) se atienden en el worker con AddDeviceComplete(UNSUCCESSFUL).
static const u32 kBtAddRejectRingCap = 16u;
static volatile LONG g_btAddRejectRing[kBtAddRejectRingCap];
static volatile LONG g_btAddRejectProd = 0;
static volatile LONG g_btAddRejectCons = 0;
static volatile LONG g_btAddRejectDropped = 0;
static volatile LONG g_btDeferredRemoveComplete = 0;

// Espera acotada (solo worker/pasivo) a que el turno USB frio este libre.
// Sin destructor: estas funciones usan SEH (__try) y MSVC no admite objetos
// con unwinding C++ en ellas; se libera explicitamente con Release().
struct UsbColdOwnerHold {
    int  owner;
    bool acquired;
    bool didReset;
    explicit UsbColdOwnerHold(int o) : owner(o), acquired(false), didReset(false) {}
    bool AcquireWait(DWORD maxWaitMs) {
        DWORD waited = 0u;
        for (;;) {
            if (UsbCold_Acquire(owner)) {
                acquired = true;
                return true;
            }
            if (waited >= maxWaitMs) return false;
            Sleep(50);
            waited += 50u;
        }
    }
    void MarkReset() { didReset = true; }
    void Release() {
        if (acquired) {
            UsbCold_Release(owner, didReset);
            acquired = false;
        }
    }
};

// --- Concurrencia USBD universal -------------------------------------------
// Acceso atomico al nodo activo BT y generacion monotona de attach. Un nodo
// previo (o un completado de su generacion) nunca puede tocar el nodo nuevo.
static void* BtGetActiveDevice() {
    const LONG v = InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(&g_drv.device), 0, 0);
    return reinterpret_cast<void*>(static_cast<size_t>(v));
}

static void BtSetActiveDevice(void* node) {
    __lwsync();
    InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_drv.device),
                        static_cast<LONG>(reinterpret_cast<size_t>(node)));
    __lwsync();
}

static LONG BtCurrentAttachGen() {
    return InterlockedCompareExchange(&g_drv.attachGen, 0, 0);
}

static LONG BtNextAttachGen() {
    for (;;) {
        const LONG cur = InterlockedCompareExchange(&g_drv.attachGen, 0, 0);
        const LONG nxt = static_cast<LONG>(
            BtUsbdCallbackPolicy::NextAttachGen(static_cast<uint32_t>(cur)));
        if (InterlockedCompareExchange(&g_drv.attachGen, nxt, cur) == cur) {
            return nxt;
        }
    }
}

static void BtTagTrbGen(volatile LONG* slot) {
    InterlockedExchange(slot, BtCurrentAttachGen());
}

static bool BtIsStaleTrbGen(volatile LONG* slot) {
    const LONG trbGen = InterlockedCompareExchange(slot, 0, 0);
    const LONG curGen = BtCurrentAttachGen();
    return (trbGen != 0 && curGen != 0 && trbGen != curGen);
}

struct BtColdRecoverScope {
    BtColdRecoverScope() { InterlockedIncrement(&g_drv.btActivityDepth); }
    ~BtColdRecoverScope() {
        if (InterlockedDecrement(&g_drv.btActivityDepth) == 0) {
            InterlockedExchange(&g_btActivityEndMs, static_cast<LONG>(AnyLink_NowMs()));
        }
    }
};

static bool BtRecoverCyclesExhausted() {
    return BtRecoverCyclePolicy::IsExhausted(
        static_cast<uint32_t>(InterlockedCompareExchange(&g_btRecoverCycles, 0, 0)));
}

static bool BtNotifyReconnect(const char* reason) {
    const uint32_t now = static_cast<uint32_t>(AnyLink_NowMs());
    if (!g_btNotifyPolicy.ShouldNotify(now)) {
        return false;
    }
    ShowConsoleNotification(LT(LT_BT_RECONNECT_ADAPTER));
    LogInfo("[BT-NOTIFY] Aviso de reconexion del dongle mostrado (%s).",
            reason ? reason : "bt");
    return true;
}

static void BtNotifyRearmReady() {
    g_btNotifyPolicy.OnReady();
}

static void BtNotifyRecoverExhaustedOnce() {
    if (InterlockedExchange(&g_btRecoverExhaustedNotified, 1) == 0) {
        LogError("[BT-RECOVER] 3/3 ciclos agotados: resets USB detenidos por completo; "
                 "USB Ethernet, almacenamiento y resto de consola intactos.");
        BtNotifyReconnect("recover-exhausted");
    }
}

static bool BtTryConsumeRecoverCycle(uint32_t& outCycle) {
    for (;;) {
        const uint32_t cur = static_cast<uint32_t>(InterlockedCompareExchange(&g_btRecoverCycles, 0, 0));
        if (BtRecoverCyclePolicy::IsExhausted(cur)) {
            outCycle = cur;
            BtNotifyRecoverExhaustedOnce();
            return false;
        }
        uint32_t next = cur;
        uint32_t num = 0u;
        if (!BtRecoverCyclePolicy::TryBeginCycle(next, num)) {
            outCycle = cur;
            BtNotifyRecoverExhaustedOnce();
            return false;
        }
        if (InterlockedCompareExchange(&g_btRecoverCycles,
                                       static_cast<LONG>(next),
                                       static_cast<LONG>(cur)) == static_cast<LONG>(cur)) {
            outCycle = num;
            return true;
        }
    }
}

// Opt-in: por defecto NO se resetean puertos OHCI (protege Wi-Fi, HDD y
// cualquier otro USB conectado). Solo se activa con bt_ohci_rescan=1.
static volatile LONG g_audioLowLatency = 0;
static volatile LONG g_bleEnabledRequested = 0;
static u8            g_preInitAudioQuality = 1u;
static u8            g_preInitColdCtrl = 0xFFu;
static u8            g_preInitColdPort = 0xFFu;
static u32           g_preInitHciCmdTimeoutMs = 0u;

static void FormatBtMac(const u8 bdAddr[6], char outMac[18]) {
    _snprintf(outMac, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
              static_cast<unsigned>(bdAddr[5]),
              static_cast<unsigned>(bdAddr[4]),
              static_cast<unsigned>(bdAddr[3]),
              static_cast<unsigned>(bdAddr[2]),
              static_cast<unsigned>(bdAddr[1]),
              static_cast<unsigned>(bdAddr[0]));
    outMac[17] = '\0';
}

static const char* HciVersionToString(u8 hciVer) {
    switch (hciVer) {
        case 0x00: return "1.0b";
        case 0x01: return "1.1";
        case 0x02: return "1.2";
        case 0x03: return "2.0+EDR";
        case 0x04: return "2.1+EDR";
        case 0x05: return "3.0+HS";
        case 0x06: return "4.0";
        case 0x07: return "4.1";
        case 0x08: return "4.2";
        case 0x09: return "5.0";
        case 0x0A: return "5.1";
        case 0x0B: return "5.2";
        case 0x0C: return "5.3";
        case 0x0D: return "5.4";
        case 0x0E: return "6.0";
        default:   return "Desconocida";
    }
}

static bool IsAudioClassOfDevice(u32 cod) {
    // Bit 21 (Major Service Class: Audio = 0x200000) o Major Device Class = 0x04 (Audio/Video)
    const bool audioService = (cod & 0x200000u) != 0;
    const u32 majorDevClass = (cod >> 8) & 0x1Fu;
    return audioService || (majorDevClass == 0x04u);
}

static void SanitizeAsciiName(const u8* raw, int rawLen, char* dst, int dstCap) {
    if (!dst || dstCap <= 0) return;
    int outIdx = 0;
    for (int i = 0; i < rawLen && outIdx < dstCap - 1; ++i) {
        u8 ch = raw[i];
        if (ch == 0) break;
        if (ch >= 0x20u && ch <= 0x7Eu) {
            dst[outIdx++] = static_cast<char>(ch);
        } else {
            dst[outIdx++] = ' ';
        }
    }
    while (outIdx > 0 && dst[outIdx - 1] == ' ') {
        --outIdx;
    }
    dst[outIdx] = '\0';
}

static void TryExtractEirName(const u8* eir, int eirLen, char* outName, int outCap, bool& outFound) {
    outFound = false;
    if (!eir || eirLen <= 0 || !outName || outCap <= 1) return;
    int pos = 0;
    while (pos + 2 <= eirLen) {
        u8 fieldLen = eir[pos];
        if (fieldLen == 0) break;
        if (pos + 1 + static_cast<int>(fieldLen) > eirLen) break;
        u8 adType = eir[pos + 1];
        if (adType == 0x09u || (adType == 0x08u && !outFound)) {
            int nameLen = static_cast<int>(fieldLen) - 1;
            if (nameLen > 0) {
                SanitizeAsciiName(&eir[pos + 2], nameLen, outName, outCap);
                if (outName[0] != '\0') {
                    outFound = true;
                    if (adType == 0x09u) return;
                }
            }
        }
        pos += 1 + static_cast<int>(fieldLen);
    }
}

static int FindOrAddDiscovered(BtDiscoveredDevice* list, int& count, int maxCount, const u8 bdAddr[6]) {
    for (int i = 0; i < count; ++i) {
        if (memcmp(list[i].bdAddr, bdAddr, 6) == 0) {
            return i;
        }
    }
    if (count >= maxCount) {
        return -1;
    }
    int idx = count++;
    memset(&list[idx], 0, sizeof(list[idx]));
    memcpy(list[idx].bdAddr, bdAddr, 6);
    FormatBtMac(bdAddr, list[idx].macStr);
    _snprintf(list[idx].name, sizeof(list[idx].name), "%s", list[idx].macStr);
    list[idx].name[sizeof(list[idx].name) - 1] = '\0';
    return idx;
}

// ---------------------------------------------------------------------------
// Worker por evento (bt_worker_event=1, opt-in) y metricas [BT-WORKER].
// Con bt_worker_event=0 el DPC no senaliza nada y el worker sigue con Sleep.
// ---------------------------------------------------------------------------
// KEVENT real del kernel (16 bytes): KeInitializeEvent los escribe todos y el
// KEVENT del SDK es un tipo opaco mas pequeno, por eso se declara aqui.
struct BtWorkerKevent {
    u8            type;
    u8            absolute;
    u8            size;
    u8            inserted;
    volatile LONG signalState;
    void*         waitFlink;
    void*         waitBlink;
};
typedef char assert_bt_worker_kevent[(sizeof(BtWorkerKevent) == 16u) ? 1 : -1];

// Fuera de g_drv: el memset de Initialize() no debe tocar el evento.
static __declspec(align(16)) BtWorkerKevent g_btWorkerEvent;
static volatile LONG g_btWorkerEventReady = 0;
// Fin de una peticion EP0 del cargador de firmware (ChipsetBridgeVendorControl).
static __declspec(align(16)) BtWorkerKevent g_btCtrlEvent;
static volatile LONG g_btCtrlEventWanted = 0;


// Solo las usa el worker.
static BtWorkerStats g_btWorkerStats;
static u32  g_btLastPopStampUs = 0u;
static u32  g_btLastTickMs = 0u;
static bool g_btHaveLastTick = false;

static u32 BtWorkerNowUs() {
    return static_cast<u32>(__mftb() / 50ULL); // Time Base a 50 MHz
}

static u32 BtWorkerStampFromDpc() {
    if (!Config_GetDiagVerbose()) return 0u;
    const u32 us = BtWorkerNowUs();
    return us ? us : 1u;
}

static bool BtWorkerEventMode() {
    return Config_GetBtWorkerEvent() &&
           InterlockedCompareExchange(&g_btWorkerEventReady, 0, 0) != 0;
}

// Valido en DISPATCH_LEVEL (Wait=FALSE).
static void BtWorkerSignalFromDpc() {
    if (BtWorkerEventMode()) KeSetEvent(&g_btWorkerEvent, 0, FALSE);
}

static void BtWorkerInitEventOnce() {
    if (InterlockedCompareExchange(&g_btWorkerEventReady, 0, 0) != 0) return;
    KeInitializeEvent(&g_btWorkerEvent, 1u /* SynchronizationEvent */, FALSE);
    __lwsync();
    InterlockedExchange(&g_btWorkerEventReady, 1);
}

// Espera entre vueltas: Sleep(ms) de siempre, o el evento con ese timeout.
static void BtWorkerWait(DWORD ms) {
    if (!BtWorkerEventMode()) {
        Sleep(ms);
        return;
    }
    LONGLONG timeout = -static_cast<LONGLONG>(ms) * 10000LL; // relativo, 100 ns
    KeWaitForSingleObject(&g_btWorkerEvent, 0u, 0u, FALSE, &timeout);
}

static u32 BtWorkerTickMs(u32 legacyMs) {
    const u32 now = AnyLink_NowMs();
    const u32 dt = BtWorker_TickMs(BtWorkerEventMode(), g_btHaveLastTick, now,
                                   g_btLastTickMs, legacyMs);
    g_btLastTickMs = now;
    g_btHaveLastTick = true;
    return dt;
}

// Tras sacar un paquete en el bucle principal del worker.
static void BtWorkerNotePacket() {
    if (g_btLastPopStampUs != 0u) {
        BtWorkerStats_Packet(g_btWorkerStats, g_btLastPopStampUs, BtWorkerNowUs());
    }
}

static void BtWorkerNoteLoop() {
    BtWorkerReport rep;
    if (BtWorkerStats_Loop(g_btWorkerStats, Config_GetDiagVerbose(), AnyLink_NowMs(), rep)) {
        LogInfo("[BT-WORKER] event=%d vueltas/s=%u paquetes=%u latencia media=%u us max=%u us (60 s).",
                BtWorkerEventMode() ? 1 : 0,
                static_cast<unsigned>(rep.loopsPerSec), static_cast<unsigned>(rep.packets),
                static_cast<unsigned>(rep.avgUs), static_cast<unsigned>(rep.maxUs));
    }
}

// Reensambladores y anillos de recepcion (DPC -> worker); ver bt_rx_path.h. Son 82 KB
// que solo toca la CPU: se reservan una vez en Initialize, antes de registrar el
// driver USB, y no se liberan nunca (un DPC tardio los encontraria).
static BtRxPath* g_btRx = NULL;

// Empuja un evento HCI completo desde DPC al buffer circular SPSC (cero locks ni E/S).
static void PushHciEventFromDpc(const u8* data, u16 len) {
    if (BtRx_PushEvt(*g_btRx, data, len, BtWorkerStampFromDpc())) BtWorkerSignalFromDpc();
}

static void DiscardQueuedAclForHandle(u16 handle);

static bool PopHciEvent(u8* outData, u16& outLen, u16 cap) {
    if (!BtRx_PopEvt(*g_btRx, outData, outLen, cap, g_btLastPopStampUs)) return false;
    if (outLen >= 6u && outData[0] == HCI_EVT_DISCONN_COMPLETE && outData[2] == 0u) {
        DiscardQueuedAclForHandle(static_cast<u16>(BT_READ_LE16(&outData[3]) & 0x0FFFu));
    }
    return true;
}

static void FlushHciEvents() {
    u8 dumpBuf[kHciEvtMaxBytes];
    u16 dumpLen = 0;
    // Acotado: un dongle que no para de emitir eventos no debe atrapar al worker.
    for (int i = 0; i < 256 && PopHciEvent(dumpBuf, dumpLen, sizeof(dumpBuf)); ++i) {
    }
}

static bool PushAclFromDpc(const u8* data, u16 len) {
    if (!BtRx_PushAcl(*g_btRx, data, len, BtWorkerStampFromDpc())) return false;
    BtWorkerSignalFromDpc();
    return true;
}

static void PushAclFromDpcAdapter(void* /*ctx*/, const u8* packet, u16 len) {
    PushAclFromDpc(packet, len);
}

static void PushHciEventFromDpcAdapter(void* /*ctx*/, const u8* evt, u16 len) {
    PushHciEventFromDpc(evt, len);
}

static bool PopAclPacket(u8* outData, u16& outLen, u16 cap) {
    return BtRx_PopAcl(*g_btRx, outData, outLen, cap, g_btLastPopStampUs);
}

// Forward declarations de callbacks USBD (ejecutan en contexto DPC)
static LONG OnControlCompleteCb(void* trb, LONG status);
static LONG OnInterruptCompleteCb(void* trb, LONG status);
static LONG OnBulkInCompleteCb(void* trb, LONG status);
static LONG OnBulkOutCompleteCb(void* trb, LONG status);
static LONG OnCloseCompleteCb(void* trb, LONG status);
static void SubmitInterruptInFromDpc();
static void SubmitBulkInFromDpc();
static void ResetAclTxQueues();

static inline UsbTrb* GetBulkOutTrb(u32 slot) {
    return ((slot & 1u) == 0u) ? &g_drv.bulkOutTrb0 : &g_drv.bulkOutTrb1;
}

// ---------------------------------------------------------------------------
// Serializador de llamadas USBD en el procesador DPC de USBD (kernel 17559).
// USBD no toma locks internos (manipula las listas OHCI/EHCI directamente):
// llamar a QueueAsyncTransfer/CancelAsyncTransfer/Close/Reset desde el hilo
// worker (CPU 5) mientras los callbacks DPC (Bulk IN 250-800 Hz + Intr IN)
// corren en el procesador de USBD corrompia las listas del kernel y congelaba
// la consola al usar audio BT + mando BT simultaneamente.
// ---------------------------------------------------------------------------
struct Kdpc360Local {
    u16 type;
    u8  inserted;
    u8  target_processor;
    void* flink;
    void* blink;
    void (*routine)(void*, void*, void*, void*);
    void* context;
    void* arg1;
    void* arg2;
};

enum BtUsbdCallOp {
    BT_USBD_OP_NONE = 0,
    BT_USBD_OP_QUEUE_BT,
    BT_USBD_OP_QUEUE_RAW,
    BT_USBD_OP_CANCEL_BT,
    BT_USBD_OP_CANCEL_RAW,
    BT_USBD_OP_ARM_INTR,
    BT_USBD_OP_ARM_BULK_IN,
    BT_USBD_OP_CLOSE_BEGIN,
    BT_USBD_OP_CLOSE_EP_RAW,
    BT_USBD_OP_CLOSE_DEFAULT_RAW,
    BT_USBD_OP_REMOVE_COMPLETE_RAW,
    BT_USBD_OP_RESET_DEV,
    BT_USBD_OP_RESET_EP,
    BT_USBD_OP_ADD_DEVICE_COMPLETE,
    BT_USBD_OP_OPEN_DEFAULT_RAW,
    BT_USBD_OP_OPEN_EP_RAW,
    BT_USBD_OP_REPORT_CONNECT,
    BT_USBD_OP_RESET_RX
};

enum BtUsbdTag {
    BT_USBD_TAG_NONE = 0,
    BT_USBD_TAG_CTRL = 1,
    BT_USBD_TAG_BULKOUT0 = 2,
    BT_USBD_TAG_BULKOUT1 = 3
};

enum BtUsbdRequestState {
    BT_USBD_REQUEST_QUEUED,
    BT_USBD_REQUEST_RUNNING,
    BT_USBD_REQUEST_DONE,
    BT_USBD_REQUEST_DISCARDED
};

struct BtUsbdRequest {
    volatile LONG refs;
    volatile LONG state;
    NTSTATUS      result;
    u32           epHandleOut;
    u8            epType;
    u8            epAddr;
    u8            epInterval;
    u16           epMaxPkt;
};

struct BtUsbdCallEntry {
    volatile LONG  ready;
    u32            op;
    void*          node;
    void*          trb;
    u32            tag;
    u32            gen;
    BtUsbdRequest* request;
};

static const u32 kBtUsbdCallRingCap = 64u; // potencia de 2
typedef void (*KeInitDpc_fn)(Kdpc360Local*, void (*)(void*, void*, void*, void*), void*);
typedef u32  (*KeInsertDpc_fn)(Kdpc360Local*, void*, void*);

static Kdpc360Local    g_btUsbdDpc;
static KeInitDpc_fn    g_pKeInitDpc = NULL;
static KeInsertDpc_fn  g_pKeInsertDpc = NULL;
static volatile LONG   g_btUsbdDpcReady = 0;
static volatile LONG   g_btUsbdDrainBusy = 0;
static UsbdCallRing<BtUsbdCallEntry, kBtUsbdCallRingCap> g_btUsbdCalls;
// Kernel 17559 reconocido: solo entonces se confia en direcciones fijas suyas.
static volatile LONG   g_btUsbdSignature = 0;
// target_processor (CPU + 1) aprendido de los callbacks; 0 = aun sin dato.
static volatile LONG   g_btUsbdLearnedCpu = 0;

// Los callbacks de USBD corren en su DPC: su CPU es la que debe usar el nuestro.
static __forceinline void NoteUsbdCallbackCpu() {
    if (InterlockedCompareExchange(&g_btUsbdSignature, 0, 0) != 0) return;
    if (KeGetCurrentIrql360() < 2u) return;
    InterlockedExchange(&g_btUsbdLearnedCpu, static_cast<LONG>(GetCurrentProcessorNumber() + 1u));
}
// One reference for the passive caller and one for the queue/DPC. A timed-out
// waiter never releases the DPC's reference, even if the ring wraps meanwhile.
static BtUsbdRequest g_btUsbdRequests[kBtUsbdCallRingCap + 1u];

static void FailTaggedBtTransferFromDpc(u32 tag, LONG status) {
    if (tag == BT_USBD_TAG_CTRL) {
        InterlockedExchange(&g_drv.ctrlStatus, status);
        InterlockedExchange(&g_drv.ctrlPending, 0);
    } else if (tag == BT_USBD_TAG_BULKOUT0) {
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
        InterlockedExchange(&g_drv.bulkOutStatus, status);
        if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0) == 0) {
            InterlockedExchange(&g_drv.bulkOutPending, 0);
        }
    } else if (tag == BT_USBD_TAG_BULKOUT1) {
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
        InterlockedExchange(&g_drv.bulkOutStatus, status);
        if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0) == 0) {
            InterlockedExchange(&g_drv.bulkOutPending, 0);
        }
    }
}

static void ExecuteBtUsbdEntryOnDpc(const BtUsbdCallEntry& c) {
    BtUsbdRequest* const request = c.request;
    if (request && InterlockedCompareExchange(&request->state, BT_USBD_REQUEST_RUNNING,
                                               BT_USBD_REQUEST_QUEUED) != BT_USBD_REQUEST_QUEUED) {
        InterlockedDecrement(&request->refs);
        return;
    }
    NTSTATUS result = STATUS_UNSUCCESSFUL;
    bool resetStarted = false;
    __try {
        switch (c.op) {
            case BT_USBD_OP_QUEUE_BT: {
                const LONG curGen = BtCurrentAttachGen();
                const bool genMismatch = (c.gen != 0u && static_cast<LONG>(c.gen) != curGen);
                const bool stale = genMismatch || !c.node || !c.trb ||
                                    c.node != BtGetActiveDevice() ||
                                    !g_drv.p_QueueAsyncTransfer ||
                                    InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0;
                if (stale) {
                    // Una peticion de una generacion previa nunca toca el estado
                    // del nodo nuevo (ni siquiera su ctrlPending/status).
                    if (!genMismatch) {
                        FailTaggedBtTransferFromDpc(c.tag, STATUS_UNSUCCESSFUL);
                    }
                } else {
                    g_drv.p_QueueAsyncTransfer(c.node, c.trb);
                }
                break;
            }
            case BT_USBD_OP_QUEUE_RAW: {
                if (c.node && c.trb && g_drv.p_QueueAsyncTransfer &&
                    IsMemoryAddressValid(c.node) && IsMemoryAddressValid(c.trb)) {
                    g_drv.p_QueueAsyncTransfer(c.node, c.trb);
                }
                break;
            }
            case BT_USBD_OP_CANCEL_BT: {
                if (c.trb && g_drv.p_CancelAsyncTransfer && g_drv.device != NULL) {
                    g_drv.p_CancelAsyncTransfer(c.trb);
                }
                break;
            }
            case BT_USBD_OP_CANCEL_RAW: {
                if (c.trb && g_drv.p_CancelAsyncTransfer && IsMemoryAddressValid(c.trb)) {
                    g_drv.p_CancelAsyncTransfer(c.trb);
                }
                break;
            }
            case BT_USBD_OP_ARM_INTR: {
                InterlockedExchange(&g_drv.intrArmPosted, 0);
                if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0 &&
                    g_drv.device != NULL && g_drv.intrTrb.endpoint != 0) {
                    SubmitInterruptInFromDpc();
                }
                break;
            }
            case BT_USBD_OP_ARM_BULK_IN: {
                InterlockedExchange(&g_drv.bulkInArmPosted, 0);
                if (InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0 &&
                    g_drv.device != NULL && g_drv.bulkInHandle != 0) {
                    SubmitBulkInFromDpc();
                }
                break;
            }
            case BT_USBD_OP_CLOSE_BEGIN: {
                if (g_drv.device != NULL) {
                    g_drv.closeTrb.callback = reinterpret_cast<u32>(OnCloseCompleteCb);
                    OnCloseCompleteCb(NULL, 0);
                }
                break;
            }
            case BT_USBD_OP_CLOSE_EP_RAW: {
                if (c.node && c.trb && g_drv.p_CloseEndpoint &&
                    IsMemoryAddressValid(c.node) && IsMemoryAddressValid(c.trb)) {
                    g_drv.p_CloseEndpoint(c.node, c.trb);
                }
                break;
            }
            case BT_USBD_OP_CLOSE_DEFAULT_RAW: {
                if (c.node && c.trb && g_drv.p_CloseDefaultEndpoint &&
                    IsMemoryAddressValid(c.node) && IsMemoryAddressValid(c.trb)) {
                    g_drv.p_CloseDefaultEndpoint(c.node, c.trb);
                }
                break;
            }
            case BT_USBD_OP_REMOVE_COMPLETE_RAW: {
                if (c.node && g_drv.p_RemoveDeviceComplete && IsMemoryAddressValid(c.node)) {
                    g_drv.p_RemoveDeviceComplete(c.node);
                }
                break;
            }
            case BT_USBD_OP_RESET_DEV: {
                if (c.node && g_drv.p_ResetDevice && IsMemoryAddressValid(c.node) &&
                    c.gen == static_cast<u32>(BtCurrentAttachGen()) &&
                    InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
                    InterlockedExchange(&g_drv.resetReenumPending, 1);
                    resetStarted = true;
                    InterlockedIncrement(&g_btUsbResetCount);
                    g_drv.p_ResetDevice(c.node);
                    result = STATUS_SUCCESS; // La llamada termino; aun falta AddDevice.
                }
                break;
            }
            case BT_USBD_OP_RESET_EP: {
                if (c.node && c.tag != 0u && g_drv.p_ResetEndpoint &&
                    IsMemoryAddressValid(c.node) &&
                    c.node == BtGetActiveDevice() &&
                    c.gen == static_cast<u32>(BtCurrentAttachGen()) &&
                    InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
                    g_drv.p_ResetEndpoint(c.node, c.tag, 1);
                    result = STATUS_SUCCESS;
                }
                break;
            }
            case BT_USBD_OP_ADD_DEVICE_COMPLETE: {
                if (c.node && g_drv.p_AddDeviceComplete && IsMemoryAddressValid(c.node)) {
                    // Si hay TRB, este es el alta del nodo activo. El DPC
                    // encadena SET_CONFIGURATION solo tras completar AddDevice.
                    const bool configure = c.trb && c.node == BtGetActiveDevice() &&
                        c.gen == static_cast<u32>(BtCurrentAttachGen()) && g_drv.p_QueueAsyncTransfer &&
                        InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0;
                    g_drv.p_AddDeviceComplete(c.node, c.trb && !configure
                        ? STATUS_UNSUCCESSFUL : static_cast<NTSTATUS>(c.tag));
                    if (!c.trb) {
                        result = STATUS_SUCCESS;
                    } else if (configure && c.node == BtGetActiveDevice() &&
                               InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0) {
                        g_drv.p_QueueAsyncTransfer(c.node, c.trb);
                        result = STATUS_SUCCESS;
                    }
                }
                break;
            }
            case BT_USBD_OP_OPEN_DEFAULT_RAW: {
                if (c.node && request && g_drv.p_OpenDefaultEndpoint && IsMemoryAddressValid(c.node)) {
                    u32 ep = 0u;
                    result = g_drv.p_OpenDefaultEndpoint(c.node, &ep);
                    request->epHandleOut = NT_SUCCESS(result) ? ep : 0u;
                }
                break;
            }
            case BT_USBD_OP_OPEN_EP_RAW: {
                if (c.node && request && g_drv.p_OpenEndpoint && IsMemoryAddressValid(c.node)) {
                    u32 ep = 0u;
                    result = g_drv.p_OpenEndpoint(c.node, request->epType, request->epAddr,
                                                  request->epMaxPkt, request->epInterval, &ep);
                    request->epHandleOut = NT_SUCCESS(result) ? ep : 0u;
                }
                break;
            }
            case BT_USBD_OP_REPORT_CONNECT: {
                if (c.node && g_pBtReportDeviceConnect && IsMemoryAddressValid(c.node) &&
                    InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
                    InterlockedIncrement(&g_btColdReenumCount);
                    g_pBtReportDeviceConnect(c.node, c.tag);
                    result = STATUS_SUCCESS;
                }
                break;
            }
            case BT_USBD_OP_RESET_RX: {
                // Mismo contexto que Feed/Push: ningun paquete a medio extraer.
                if (c.node == BtGetActiveDevice() && c.gen == static_cast<u32>(BtCurrentAttachGen())) {
                    BtRx_ResetFromProducer(*g_btRx);
                    result = STATUS_SUCCESS;
                }
                break;
            }
            default:
                break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (c.op == BT_USBD_OP_QUEUE_BT) {
            FailTaggedBtTransferFromDpc(c.tag, static_cast<LONG>(GetExceptionCode()));
        } else if (c.op == BT_USBD_OP_ARM_INTR) {
            InterlockedExchange(&g_drv.intrArmPosted, 0);
        } else if (c.op == BT_USBD_OP_ARM_BULK_IN) {
            InterlockedExchange(&g_drv.bulkInArmPosted, 0);
        }
    }
    if (result != STATUS_SUCCESS) {
        if (resetStarted) InterlockedExchange(&g_drv.resetReenumPending, 0);
        if (c.op == BT_USBD_OP_ADD_DEVICE_COMPLETE && c.trb && c.node == BtGetActiveDevice() &&
            c.gen == static_cast<u32>(BtCurrentAttachGen()) &&
            (InterlockedCompareExchange(&g_drv.stage, USB_STAGE_ERROR, USB_STAGE_SET_CONFIG) ==
                 USB_STAGE_SET_CONFIG ||
             InterlockedCompareExchange(&g_drv.stage, USB_STAGE_ERROR, USB_STAGE_READ_CONFIG) ==
                 USB_STAGE_READ_CONFIG)) {
            FailTaggedBtTransferFromDpc(BT_USBD_TAG_CTRL, result);
            InterlockedExchange(&g_drv.lastUsbError, result);
            InterlockedExchange(&g_drv.errorLogPending, 1);
        }
    }
    if (request) {
        request->result = result;
        __lwsync();
        InterlockedExchange(&request->state, BT_USBD_REQUEST_DONE);
        InterlockedDecrement(&request->refs);
    }
}

static void DrainBtUsbdCallsFromDpc() {
    if (InterlockedCompareExchange(&g_btUsbdDpcReady, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_btUsbdDrainBusy, 1, 0) != 0) return;
    __try {
        BtUsbdCallEntry copy;
        while (g_btUsbdCalls.TryPop(copy)) ExecuteBtUsbdEntryOnDpc(copy);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    __lwsync();
    InterlockedExchange(&g_btUsbdDrainBusy, 0);
}

static void BtUsbdCallDpcRoutine(void* /*dpc*/, void* /*ctx*/, void* /*arg1*/, void* /*arg2*/) {
    DrainBtUsbdCallsFromDpc();
}

static void InitBtUsbdDpcSerializer() {
    InterlockedExchange(&g_btUsbdDpcReady, 0);
    InterlockedExchange(&g_btUsbdDrainBusy, 0);
    InterlockedExchange(&g_btUsbdSignature, 0);
    memset(&g_btUsbdCalls, 0, sizeof(g_btUsbdCalls));
    memset(&g_btUsbdDpc, 0, sizeof(g_btUsbdDpc));

    bool signature = false;
    __try {
        signature = *(volatile u32*)0x800D6184u == 0x3D60801Bu &&
                    *(volatile u32*)0x800D618Cu == 0x3BCB8048u &&
                    *(volatile u16*)0x801721D0u == 0x0013u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        signature = false;
    }
    __try {
        g_pKeInitDpc   = reinterpret_cast<KeInitDpc_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_KE_INIT_DPC));
        g_pKeInsertDpc = reinterpret_cast<KeInsertDpc_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_KE_INSERT_DPC));
        if (!g_pKeInitDpc || !g_pKeInsertDpc) {
            LogError("[BT] Serializador DPC USBD no disponible (faltan funciones del kernel); llamadas USBD directas.");
            return;
        }
        // Sin la firma no se conoce el DPC de USBD: se parte de su CPU en 17559
        // (CPU 2, codificada 3) y se corrige con la CPU real de los callbacks.
        const u8 usbdProc = signature ? *(volatile u8*)(0x801721D0u + 3u) : 3u;
        g_pKeInitDpc(&g_btUsbdDpc, BtUsbdCallDpcRoutine, NULL);
        g_btUsbdDpc.target_processor = usbdProc;
        __lwsync();
        InterlockedExchange(&g_btUsbdSignature, signature ? 1 : 0);
        InterlockedExchange(&g_btUsbdDpcReady, 1);
        if (signature) {
            LogInfo("[BT] Serializador DPC USBD activo (proc=%u); todas las llamadas USBD serializadas.",
                    static_cast<unsigned>(usbdProc));
        } else {
            LogInfo("[BT] Serializador DPC USBD activo sin firma 17559 (proc=%u estimado; se ajusta con los callbacks).",
                    static_cast<unsigned>(usbdProc));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_btUsbdDpcReady, 0);
    }
}

static void InsertBtUsbdDpc() {
    const LONG learned = InterlockedCompareExchange(&g_btUsbdLearnedCpu, 0, 0);
    if (learned != 0 && g_btUsbdDpc.target_processor != static_cast<u8>(learned) &&
        g_btUsbdDpc.inserted == 0) {
        g_btUsbdDpc.target_processor = static_cast<u8>(learned);
        __lwsync();
    }
    g_pKeInsertDpc(&g_btUsbdDpc, NULL, NULL);
}

// false = no se encolo (cola llena mucho tiempo): nada quedo a medias y quien llama
// debe liberar su estado. Cerrar y retirar un dispositivo insiste mas, porque USBD
// se queda esperando esa respuesta.
static bool PostBtUsbdCall(u32 op, void* node, void* trb, u32 tag,
                            BtUsbdRequest* request = NULL) {
    BtUsbdCallEntry in;
    in.ready = 1;
    in.op = op;
    in.node = node;
    in.trb = trb;
    in.tag = tag;
    in.gen = static_cast<u32>(BtCurrentAttachGen());
    in.request = request;
    if (InterlockedCompareExchange(&g_btUsbdDpcReady, 0, 0) == 0 || !g_pKeInsertDpc) {
        ExecuteBtUsbdEntryOnDpc(in);
        return true;
    }

    const bool mustArrive = op == BT_USBD_OP_CLOSE_BEGIN || op == BT_USBD_OP_CLOSE_EP_RAW ||
                            op == BT_USBD_OP_CLOSE_DEFAULT_RAW || op == BT_USBD_OP_REMOVE_COMPLETE_RAW;
    const int maxWaits = mustArrive ? 2000 : 200;
    for (int wait = 0; wait < maxWaits;) {
        const UsbdCallPost r = g_btUsbdCalls.TryPost(in);
        if (r == USBD_CALL_OK) {
            __lwsync();
            InsertBtUsbdDpc();
            return true;
        }
        if (r == USBD_CALL_RACE) continue;
        ++wait;
        InsertBtUsbdDpc();
        if (KeGetCurrentIrql360() >= 2u) {
            // En un DPC no se puede dormir. Si es el de USBD, se hace hueco aqui mismo.
            if (wait > 1 || GetCurrentProcessorNumber() + 1u != g_btUsbdDpc.target_processor) break;
            DrainBtUsbdCallsFromDpc();
            continue;
        }
        Sleep(1);
    }
    InterlockedIncrement(&g_btUsbdCalls.dropped);
    return false;
}


static void RequestArmInterruptInFromWorker() {
    if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) != 0) return;
    if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
        g_drv.device == NULL || g_drv.intrTrb.endpoint == 0) {
        return;
    }
    if (InterlockedCompareExchange(&g_drv.intrArmPosted, 1, 0) == 0) {
        if (!PostBtUsbdCall(BT_USBD_OP_ARM_INTR, g_drv.device, NULL, BT_USBD_TAG_NONE)) {
            InterlockedExchange(&g_drv.intrArmPosted, 0);
        }
    }
}

static void RequestArmBulkInFromWorker() {
    if (InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) != 0) return;
    if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
        g_drv.device == NULL || g_drv.bulkInHandle == 0) {
        return;
    }
    if (InterlockedCompareExchange(&g_drv.bulkInArmPosted, 1, 0) == 0) {
        if (!PostBtUsbdCall(BT_USBD_OP_ARM_BULK_IN, g_drv.device, NULL, BT_USBD_TAG_NONE)) {
            InterlockedExchange(&g_drv.bulkInArmPosted, 0);
        }
    }
}

static NTSTATUS WaitBtUsbdCall(u32 op, void* node, void* trb, u32 tag, bool& posted) {
    posted = false;
    BtUsbdRequest* request = NULL;
    for (u32 i = 0; i < ARRAYSIZE(g_btUsbdRequests); ++i) {
        if (InterlockedCompareExchange(&g_btUsbdRequests[i].refs, 2, 0) == 0) {
            request = &g_btUsbdRequests[i];
            break;
        }
    }
    if (!request) return STATUS_UNSUCCESSFUL;
    InterlockedExchange(&request->state, BT_USBD_REQUEST_QUEUED);
    posted = PostBtUsbdCall(op, node, trb, tag, request);
    if (!posted) {
        InterlockedExchange(&request->refs, 0);
        return STATUS_UNSUCCESSFUL;
    }
    const DWORD start = AnyLink_NowMs();
    LONG state;
    while ((state = InterlockedCompareExchange(&request->state, 0, 0)) != BT_USBD_REQUEST_DONE) {
        if (AnyLink_NowMs() - start >= 1000u) {
            if (op == BT_USBD_OP_ADD_DEVICE_COMPLETE) break; // USBD sigue esperando su acuse.
            state = InterlockedCompareExchange(&request->state, BT_USBD_REQUEST_DISCARDED,
                                               BT_USBD_REQUEST_QUEUED);
            if (state != BT_USBD_REQUEST_RUNNING) break;
            // Una vez iniciado, terminar antes de dar paso a un nuevo reset o
            // al attach directo sobre ese puerto.
        }
        Sleep(5);
    }
    NTSTATUS result = STATUS_PENDING;
    if (state == BT_USBD_REQUEST_DONE) {
        __lwsync();
        result = request->result;
    } else if (op == BT_USBD_OP_RESET_DEV) {
        result = STATUS_UNSUCCESSFUL;
    }
    InterlockedDecrement(&request->refs);
    return result;
}

static bool ResetDeviceSerialized(void* devNode) {
    bool posted = false;
    const NTSTATUS result = WaitBtUsbdCall(BT_USBD_OP_RESET_DEV, devNode, NULL, BT_USBD_TAG_NONE, posted);
    if (result != STATUS_SUCCESS) {
        LogInfo("[BT-RECOVER] UsbdResetDevice no confirmado (nodo=%p, encolado=%d).", devNode, posted ? 1 : 0);
    }
    return result == STATUS_SUCCESS;
}

static bool ResetEndpointSerialized(void* devNode, u32 epHandle) {
    if (!devNode || epHandle == 0u || !g_drv.p_ResetEndpoint) return false;
    bool posted = false;
    const NTSTATUS result = WaitBtUsbdCall(BT_USBD_OP_RESET_EP, devNode, NULL, epHandle, posted);
    return result == STATUS_SUCCESS;
}

static BtUsbdReportConnectFn ResolveBtReportDeviceConnect() {
    if (g_btReportConnectChecked) return g_pBtReportDeviceConnect;
    g_btReportConnectChecked = true;
    g_pBtReportDeviceConnect = NULL;
    if (InterlockedCompareExchange(&g_btUsbdSignature, 0, 0) == 0) {
        return NULL;
    }
    const u32 reportAddr = 0x800D7D20u;
    __try {
        if (!IsMemoryAddressValid(reinterpret_cast<const void*>(reportAddr)) ||
            !IsMemoryAddressValid(reinterpret_cast<const void*>(reportAddr + 12u)) ||
            !IsMemoryAddressValid(reinterpret_cast<const void*>(0x800D6184u)) ||
            !IsMemoryAddressValid(reinterpret_cast<const void*>(0x800D618Cu)) ||
            !IsMemoryAddressValid(reinterpret_cast<const void*>(0x801721D0u))) {
            return NULL;
        }
        const volatile u32* code = reinterpret_cast<const volatile u32*>(reportAddr);
        if (code[0] == 0x7D8802A6u && code[1] == 0x9181FFF8u &&
            code[2] == 0xFBE1FFF0u && code[3] == 0x9421FFA0u &&
            *reinterpret_cast<const volatile u32*>(0x800D6184u) == 0x3D60801Bu &&
            *reinterpret_cast<const volatile u32*>(0x800D618Cu) == 0x3BCB8048u &&
            *reinterpret_cast<const volatile u16*>(0x801721D0u) == 0x0013u) {
            g_pBtReportDeviceConnect = reinterpret_cast<BtUsbdReportConnectFn>(reportAddr);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pBtReportDeviceConnect = NULL;
    }
    return g_pBtReportDeviceConnect;
}

static bool ReportDeviceConnectSerialized(void* hubNode, u32 portIndex) {
    if (!hubNode || portIndex >= 8u || ResolveBtReportDeviceConnect() == NULL) return false;
    bool posted = false;
    const NTSTATUS result = WaitBtUsbdCall(BT_USBD_OP_REPORT_CONNECT, hubNode, NULL, portIndex, posted);
    if (result != STATUS_SUCCESS) {
        LogInfo("[BT-COLD] UsbdReportDeviceConnect no confirmado (hub=%p p=%u encolado=%d).",
                hubNode, static_cast<unsigned>(portIndex), posted ? 1 : 0);
    }
    return result == STATUS_SUCCESS;
}

static void BtColdLogUnrecognizedTableOnce() {
    if (g_btColdUnrecLogged) return;
    g_btColdUnrecLogged = true;
    if (ResolveBtReportDeviceConnect() == NULL) return;
    const u32 tableEnd = kBtUnrecPortTable17559 +
        sizeof(BtUnrecPortEntry17559) * kBtUnrecPortCount - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(kBtUnrecPortTable17559)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) {
        return;
    }
    const volatile BtUnrecPortEntry17559* entries =
        reinterpret_cast<const volatile BtUnrecPortEntry17559*>(kBtUnrecPortTable17559);
    unsigned count = 0u;
    __try {
        for (u32 i = 0u; i < kBtUnrecPortCount; ++i) {
            void* hub = entries[i].hubDeviceNode;
            const u8 mask = entries[i].portMask;
            if (hub != NULL && mask != 0u) {
                LogInfo("[BT-COLD] Tabla UnrecognizedPort[%u]: hub=%p mask=0x%02X.",
                        static_cast<unsigned>(i), hub, static_cast<unsigned>(mask));
                ++count;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (count == 0u) {
        LogInfo("[BT-COLD] Tabla UnrecognizedPort (0x801A7FA0): 0 entradas activas.");
    }
}

// Palabra +08h de un driver del kernel: la clase USB que atiende. 0 si no es del kernel.
static u32 ColdDriverClass(u32 driver) {
    if (driver < 0x80040000u || driver >= 0x80200000u || (driver & 3u) != 0u ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(driver + 8u))) return 0u;
    return *reinterpret_cast<const volatile u32*>(driver + 8u);
}

static bool BtColdNodeIsListedHub(void* node) {
    if (!node || ResolveBtReportDeviceConnect() == NULL) return false;
    // La clase que guarda USBD es la del ultimo aparato, que suele colgar del hub.
    if (IsMemoryAddressValid(node) &&
        ColdDriverClass(reinterpret_cast<u32>(static_cast<const BtUsbdDeviceNode17559*>(node)->driverObject)) ==
            MSW_DRIVER_HUB) return true;
    const u32 tableEnd = kBtUnrecPortTable17559 +
        sizeof(BtUnrecPortEntry17559) * kBtUnrecPortCount - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(kBtUnrecPortTable17559)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) {
        return false;
    }
    const volatile BtUnrecPortEntry17559* entries =
        reinterpret_cast<const volatile BtUnrecPortEntry17559*>(kBtUnrecPortTable17559);
    __try {
        for (u32 i = 0u; i < kBtUnrecPortCount; ++i) {
            if (entries[i].hubDeviceNode == node && entries[i].portMask != 0u) {
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

static bool BtColdPortIsUnrecognized(void* hubNode, u32 port) {
    if (!hubNode || port >= 8u || ResolveBtReportDeviceConnect() == NULL) return false;
    const u32 tableEnd = kBtUnrecPortTable17559 +
        sizeof(BtUnrecPortEntry17559) * kBtUnrecPortCount - 1u;
    if (!IsMemoryAddressValid(reinterpret_cast<const void*>(kBtUnrecPortTable17559)) ||
        !IsMemoryAddressValid(reinterpret_cast<const void*>(tableEnd))) {
        return false;
    }
    const volatile BtUnrecPortEntry17559* entries =
        reinterpret_cast<const volatile BtUnrecPortEntry17559*>(kBtUnrecPortTable17559);
    const u8 bit = static_cast<u8>(1u << port);
    __try {
        for (u32 i = 0u; i < kBtUnrecPortCount; ++i) {
            if (entries[i].hubDeviceNode == hubNode && (entries[i].portMask & bit) != 0u) {
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

static const void* BtResolveInterfaceLevelDriverObject() {
    static bool s_checked = false;
    static const void* s_obj = NULL;
    if (s_checked) return s_obj;
    s_checked = true;
    const u32 addr = 0x801721ECu;
    __try {
        if (!IsMemoryAddressValid(reinterpret_cast<const void*>(addr)) ||
            !IsMemoryAddressValid(reinterpret_cast<const void*>(addr + sizeof(UsbDriverObject17559) - 1u))) {
            return NULL;
        }
        const UsbDriverObject17559* drv = reinterpret_cast<const UsbDriverObject17559*>(addr);
        const u32 addFn = reinterpret_cast<u32>(drv->AddDevice);
        const u32 remFn = reinterpret_cast<u32>(drv->RemoveDevice);
        if (addFn >= 0x800D0000u && addFn < 0x80170000u &&
            remFn >= 0x800D0000u && remFn < 0x80170000u &&
            addFn != remFn &&
            IsMemoryAddressValid(reinterpret_cast<const void*>(addFn)) &&
            IsMemoryAddressValid(reinterpret_cast<const void*>(remFn))) {
            const u32 wAdd = *reinterpret_cast<volatile const u32*>(addFn);
            const u32 wRem = *reinterpret_cast<volatile const u32*>(remFn);
            if (wAdd != 0u && wAdd != 0xFFFFFFFFu && wRem != 0u && wRem != 0xFFFFFFFFu) {
                s_obj = drv;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s_obj = NULL;
    }
    return s_obj;
}

static bool BtColdInspectNodeOwnership(void* hubNode, void* parentNode,
                                       bool& outParentNull, bool& outParentIsIfaceDrv,
                                       u32& outValidChildren, u32& outClaimedChildren,
                                       const BtUsbdDeviceNode17559** outChildren = NULL) {
    outParentNull = false;
    outParentIsIfaceDrv = false;
    outValidChildren = 0u;
    outClaimedChildren = 0u;
    if (!hubNode || !parentNode) return false;
    __try {
        if (!IsMemoryAddressValid(parentNode) ||
            !IsMemoryAddressValid(reinterpret_cast<const u8*>(parentNode) + sizeof(BtUsbdDeviceNode17559) - 1u)) {
            return false;
        }
        const BtUsbdDeviceNode17559* dev = static_cast<const BtUsbdDeviceNode17559*>(parentNode);
        outParentNull = (dev->driverObject == NULL);
        const void* ifaceDrv = BtResolveInterfaceLevelDriverObject();
        outParentIsIfaceDrv = (ifaceDrv != NULL && dev->driverObject == ifaceDrv);
        if (!outParentIsIfaceDrv) {
            return true;
        }
        if (dev->parentNodeIndex >= 64u || dev->firstChildNodeIndex == 0xFFu) {
            return true;
        }
        const u8* hubBytes = static_cast<const u8*>(hubNode);
        const size_t hubOffset = static_cast<size_t>(dev->parentNodeIndex) * sizeof(BtUsbdDeviceNode17559);
        if (reinterpret_cast<size_t>(hubBytes) <= hubOffset) return true;
        const u8* poolBase = hubBytes - hubOffset;
        const u8* parentBytes = static_cast<const u8*>(parentNode);
        if (parentBytes <= poolBase) return true;
        const size_t parentDiff = static_cast<size_t>(parentBytes - poolBase);
        if ((parentDiff % sizeof(BtUsbdDeviceNode17559)) != 0u) return true;
        const u32 myIdx = static_cast<u32>(parentDiff / sizeof(BtUsbdDeviceNode17559));
        if (myIdx == 0u || myIdx >= 64u) return true;

        unsigned __int64 visitedMask = 0ULL;
        u8 cIdx = dev->firstChildNodeIndex;
        for (int step = 0; step < 16 && cIdx != 0xFFu; ++step) {
            if (cIdx >= 64u) {
                outValidChildren = 0u;
                outClaimedChildren = 1u;
                return true;
            }
            const unsigned __int64 bit = (1ULL << cIdx);
            if ((visitedMask & bit) != 0ULL) {
                outValidChildren = 0u;
                outClaimedChildren = 1u;
                return true;
            }
            visitedMask |= bit;
            const u8* childAddr = poolBase + static_cast<size_t>(cIdx) * sizeof(BtUsbdDeviceNode17559);
            if (!IsMemoryAddressValid(childAddr) ||
                !IsMemoryAddressValid(childAddr + sizeof(BtUsbdDeviceNode17559) - 1u)) {
                outValidChildren = 0u;
                outClaimedChildren = 1u;
                return true;
            }
            const BtUsbdDeviceNode17559* child = reinterpret_cast<const BtUsbdDeviceNode17559*>(childAddr);
            if (child->parentNodeIndex != static_cast<u8>(myIdx)) {
                outValidChildren = 0u;
                outClaimedChildren = 1u;
                return true;
            }
            if (outChildren) outChildren[outValidChildren] = child;     // 16 como mucho
            ++outValidChildren;
            if (child->driverObject != NULL) {
                ++outClaimedChildren;
            }
            cIdx = child->nextSiblingNodeIndex;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outParentNull = false;
        outParentIsIfaceDrv = false;
        outValidChildren = 0u;
        outClaimedChildren = 1u;
        return false;
    }
}

static NTSTATUS AddDeviceCompleteSerialized(void* devNode, NTSTATUS status, void* configTrb = NULL,
                                             bool* addPosted = NULL) {
    bool posted = false;
    const NTSTATUS result = WaitBtUsbdCall(BT_USBD_OP_ADD_DEVICE_COMPLETE, devNode, configTrb,
                                          static_cast<u32>(status), posted);
    if (addPosted) *addPosted = posted;
    if (result == STATUS_PENDING) {
        LogInfo("[BT] AddDeviceComplete pendiente en DPC (nodo=%p).", devNode);
    } else if (result != STATUS_SUCCESS) {
        LogError("[BT] AddDeviceComplete no confirmado (nodo=%p, encolado=%d).", devNode, posted ? 1 : 0);
    }
    return result;
}

// Cola SPSC DPC -> worker para AddDevice rechazados o reemplazados. En DPC
// solo se tocan enteros atomicos (cero locks, cero USBD, cero logging).
static void PushDeferredAddReject(void* node) {
    if (!node) return;
    const LONG prod = InterlockedCompareExchange(&g_btAddRejectProd, 0, 0);
    const LONG cons = InterlockedCompareExchange(&g_btAddRejectCons, 0, 0);
    if (static_cast<u32>(prod - cons) >= kBtAddRejectRingCap) {
        InterlockedIncrement(&g_btAddRejectDropped);
        return;
    }
    InterlockedExchange(&g_btAddRejectRing[static_cast<u32>(prod) & (kBtAddRejectRingCap - 1u)],
                        static_cast<LONG>(reinterpret_cast<size_t>(node)));
    __lwsync();
    InterlockedExchange(&g_btAddRejectProd, prod + 1);
}

// Worker pasivo: completa en USBD (via serializador DPC) los AddDevice que el
// callback difirio por rechazo/reemplazo.
static void DrainDeferredAddRejects() {
    for (;;) {
        const LONG cons = InterlockedCompareExchange(&g_btAddRejectCons, 0, 0);
        const LONG prod = InterlockedCompareExchange(&g_btAddRejectProd, 0, 0);
        if (cons == prod) break;
        void* node = reinterpret_cast<void*>(static_cast<size_t>(
            InterlockedExchange(&g_btAddRejectRing[static_cast<u32>(cons) & (kBtAddRejectRingCap - 1u)], 0)));
        __lwsync();
        InterlockedExchange(&g_btAddRejectCons, cons + 1);
        if (node) {
            LogInfo("[BT] AddDevice rechazado en DPC (nodo=%p): AddDeviceComplete diferido al worker.", node);
            AddDeviceCompleteSerialized(node, STATUS_UNSUCCESSFUL);
        }
    }
}

// Verificacion estricta antes de un UsbdResetDevice quirurgico: acepta nodos
// BT validos por clase estandar 0xE0/0x01/0x01 o allowlist, excluyendo siempre
// Microsoft 0x045E, Mass Storage 0x08 y hubs 0x09. Nunca rechaza un nodo que
// llego por AddDevice directo (nodo actual) ni un nodo cold-probe ya validado.
static bool IsVerifiedBtResetNode(void* node, bool logRejection = true) {
    if (!node || !g_drv.p_GetDeviceDescriptor) return false;
    __try {
        if (!IsMemoryAddressValid(node)) return false;
        const bool isCurrent = (node == g_drv.device);
        BtNodeDescInfo di;
        if (isCurrent && g_drv.adapterInfo.usbAttached && g_drv.adapterInfo.vendorId != 0u) {
            // Para el nodo BT ya acoplado usar su descriptor real guardado al
            // adjuntar (evita que UsbdGetDeviceDescriptor cacheado por otro
            // dispositivo del mismo controlador lo envenene).
            di.vid = g_drv.adapterInfo.vendorId;
            di.pid = g_drv.adapterInfo.productId;
            di.devClass = g_drv.adapterInfo.devClass;
            di.devSubClass = g_drv.adapterInfo.devSubClass;
            di.devProtocol = g_drv.adapterInfo.devProtocol;
        } else {
            const UsbDeviceDescriptor* dd = g_drv.p_GetDeviceDescriptor(node);
            if (!dd || !IsMemoryAddressValid(dd) || dd->bLength < sizeof(UsbDeviceDescriptor)) return false;
            di.vid = BT_LE16(dd->idVendor);
            di.pid = BT_LE16(dd->idProduct);
            di.devClass = dd->bDeviceClass;
            di.devSubClass = dd->bDeviceSubClass;
            di.devProtocol = dd->bDeviceProtocol;
        }
        const bool knownMatch =
            (g_drv.adapterInfo.vendorId != 0u &&
             di.vid == g_drv.adapterInfo.vendorId &&
             di.pid == g_drv.adapterInfo.productId);
        const bool allowlisted = HciUsb_IsAllowlistedAdapter(di.vid, di.pid);
        const bool directAdd = isCurrent ||
            (InterlockedCompareExchange(&g_drv.attachedViaColdBoot, 0, 0) != 0 && knownMatch);
        const bool ok = BtNodeVerify_IsValidResetTarget(di, allowlisted, knownMatch,
                                                        isCurrent, directAdd);
        if (!ok && logRejection) {
            LogError("[BT-RECOVER] Nodo candidato rechazado para reset: VID=%04X:%04X cls=%02X/%02X/%02X "
                     "allowlist=%d known=%d current=%d direct=%d",
                     static_cast<unsigned>(di.vid), static_cast<unsigned>(di.pid),
                     static_cast<unsigned>(di.devClass), static_cast<unsigned>(di.devSubClass),
                     static_cast<unsigned>(di.devProtocol), allowlisted ? 1 : 0,
                     knownMatch ? 1 : 0, isCurrent ? 1 : 0, directAdd ? 1 : 0);
        }
        return ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Re-localiza pasivamente el PortNode BT actual via RootHub -> PortNode para
// los Ciclos 2/3 y 3/3: nunca se reutiliza a ciegas un puntero que pudo quedar
// obsoleto tras el reset/re-enumeracion del ciclo anterior.
static void* FindVerifiedBtNodeInHub(void* hubNode, int depth) {
    if (!hubNode || !g_drv.p_GetPortDeviceNode || !g_drv.p_GetDeviceDescriptor || depth > 3) {
        return NULL;
    }
    for (u32 port = 0u; port < 8u; ++port) {
        void* node = NULL;
        __try {
            node = g_drv.p_GetPortDeviceNode(hubNode, port);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            node = NULL;
        }
        if (!node || !IsMemoryAddressValid(node)) continue;
        const UsbDeviceDescriptor* dd = NULL;
        __try {
            dd = g_drv.p_GetDeviceDescriptor(node);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            dd = NULL;
        }
        if (!dd || !IsMemoryAddressValid(dd) || dd->bLength < sizeof(UsbDeviceDescriptor) ||
            dd->bDescriptorType != 1u) {
            continue;
        }
        const u16 vid = BT_LE16(dd->idVendor);
        const u16 pid = BT_LE16(dd->idProduct);
        const u16 bcd = BT_LE16(dd->bcdDevice);
        const u8 cls = dd->bDeviceClass;
        if (cls == 0x09u && depth < 3) {
            void* sub = FindVerifiedBtNodeInHub(node, depth + 1);
            if (sub != NULL) return sub;
            continue;
        }
        if (vid == 0x045Eu || cls == USB_CLASS_MASS_STORAGE || cls == 0x09u) continue;
        if (UsbEnetLogic_IsAllowedId(vid, pid, bcd)) continue;
        if (IsVerifiedBtResetNode(node, false)) return node;
    }
    return NULL;
}

static void* FindCurrentVerifiedBtResetNode() {
    if (!g_drv.p_GetRootHubDeviceNode || !g_drv.p_GetPortDeviceNode ||
        !g_drv.p_GetDeviceDescriptor) {
        return NULL;
    }
    void* seenRoots[4];
    int seenCount = 0;
    for (u32 ctrl = 0u; ctrl < 4u; ++ctrl) {
        void* root = NULL;
        __try {
            root = g_drv.p_GetRootHubDeviceNode(ctrl);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            root = NULL;
        }
        if (!root || !IsMemoryAddressValid(root)) continue;
        bool dup = false;
        for (int r = 0; r < seenCount; ++r) {
            if (seenRoots[r] == root) { dup = true; break; }
        }
        if (dup) continue;
        if (seenCount < 4) seenRoots[seenCount++] = root;
        void* found = FindVerifiedBtNodeInHub(root, 0);
        if (found != NULL) return found;
    }
    return NULL;
}

static void SubmitInterruptInFromDpc() {
    __try {
        if (!g_drv.device || g_drv.intrTrb.endpoint == 0 ||
            !g_drv.p_QueueAsyncTransfer ||
            InterlockedCompareExchange(&g_drv.rxQuiesce, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return;
        }
        if (InterlockedCompareExchange(&g_drv.intrArmed, 1, 0) != 0) {
            return; // Ya hay un URB Interrupt IN activo
        }
        u16 maxPkt = g_drv.adapterInfo.intrInMaxPkt;
        if (maxPkt == 0 || maxPkt > 64u) {
            maxPkt = 16u;
        }
        memset(g_drv.intrRxChunk, 0, maxPkt);
        g_drv.intrTrb.buffer        = g_drv.intrRxChunk;
        g_drv.intrTrb.length        = maxPkt;
        g_drv.intrTrb.flags         = 1;
        g_drv.intrTrb.callback      = reinterpret_cast<u32>(OnInterruptCompleteCb);
        g_drv.intrTrb.savedEndpoint = g_drv.intrTrb.endpoint;
        BtTagTrbGen(&g_drv.intrTrbGen);
        g_drv.p_QueueAsyncTransfer(g_drv.device, &g_drv.intrTrb);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_drv.intrArmed, 0);
    }
}

static void SubmitBulkInFromDpc() {
    __try {
        if (!g_drv.device || g_drv.bulkInHandle == 0 ||
            !g_drv.p_QueueAsyncTransfer ||
            InterlockedCompareExchange(&g_drv.rxQuiesce, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return;
        }
        if (InterlockedCompareExchange(&g_drv.bulkInArmed, 1, 0) != 0) {
            return;
        }
        memset(g_drv.bulkRxBuf, 0, sizeof(g_drv.bulkRxBuf));
        g_drv.bulkInTrb.endpoint      = g_drv.bulkInHandle;
        g_drv.bulkInTrb.buffer        = g_drv.bulkRxBuf;
        g_drv.bulkInTrb.length        = static_cast<u32>(sizeof(g_drv.bulkRxBuf));
        g_drv.bulkInTrb.flags         = 1;
        g_drv.bulkInTrb.callback      = reinterpret_cast<u32>(OnBulkInCompleteCb);
        g_drv.bulkInTrb.savedEndpoint = g_drv.bulkInHandle;
        BtTagTrbGen(&g_drv.bulkInTrbGen);
        g_drv.p_QueueAsyncTransfer(g_drv.device, &g_drv.bulkInTrb);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_drv.bulkInArmed, 0);
    }
}

// bulkInArmed e intrArmed se ponen a 0 DESPUES de leer estado, longitud y datos: en
// cuanto valen 0, el worker puede rearmar y borrar el bufer (con llamadas directas,
// desde otra CPU).
static LONG OnBulkInCompleteCb(void* trb, LONG status) {
    NoteUsbdCallbackCpu();
    if (trb == &g_drv.bulkInTrb && BtIsStaleTrbGen(&g_drv.bulkInTrbGen)) {
        InterlockedIncrement(&g_drv.staleCompletionIgnored);
        DrainBtUsbdCallsFromDpc();
        return 0;
    }
    bool released = false;
    __try {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
            g_drv.device == NULL) {
            InterlockedExchange(&g_drv.bulkInArmed, 0);
            return 0;
        }
        bool shouldRearm = false;
        if (status == 0) {
            InterlockedExchange(&g_drv.consecutiveBulkInErrors, 0);
            u32 n = g_drv.bulkInTrb.length;
            if (n == 0 || n > static_cast<u32>(sizeof(g_drv.bulkRxBuf))) {
                u16 aclLen = BT_READ_LE16(&g_drv.bulkRxBuf[2]);
                if (aclLen > 0u && (4u + aclLen) <= static_cast<u32>(sizeof(g_drv.bulkRxBuf))) {
                    n = static_cast<u32>(4u + aclLen);
                } else if (n > static_cast<u32>(sizeof(g_drv.bulkRxBuf))) {
                    n = static_cast<u32>(sizeof(g_drv.bulkRxBuf));
                }
            }
            if (n > 0u && n <= static_cast<u32>(sizeof(g_drv.bulkRxBuf))) {
                // Fase 2: reensamblado entre transferencias Bulk IN. El chunk de
                // 512 B puede contener varios ACL, un ACL partido o la cola de uno
                // seguida del inicio del siguiente. El nucleo valida cabecera
                // (handle/flags/dataLen) y solo entrega paquetes completos.
                HciUsb_AclReasmFeed(&g_btRx->aclReasm, g_drv.bulkRxBuf, static_cast<u16>(n),
                                    PushAclFromDpcAdapter, NULL);
            }
            if (BtRx_AclCount(*g_btRx) >= (kAclRxRingCap - 8)) {
                // Backpressure: no rearmar Bulk IN en DPC hasta que el worker drene.
                InterlockedExchange(&g_btRx->aclBackpressure, 1);
                shouldRearm = false;
            } else {
                shouldRearm = true;
            }
        } else if (status != static_cast<LONG>(0xC0000120L)) {
            InterlockedExchange(&g_drv.lastBulkError, status);
            InterlockedExchange(&g_drv.bulkErrorPending, 1);
            if (InterlockedIncrement(&g_drv.consecutiveBulkInErrors) < 16) {
                shouldRearm = true;
            }
        }
        released = true;
        LF_BARRIER();
        InterlockedExchange(&g_drv.bulkInArmed, 0);

        if (shouldRearm) {
            if (InterlockedCompareExchange(&g_drv.bulkInDepth, 1, 0) != 0) {
                InterlockedExchange(&g_drv.bulkInAgain, 1);
                return 0;
            }
            // Rearme ACOTADO: este callback corre en contexto DPC. Si el dongle
            // siempre tiene datos listos (AVRCP del GM-12 reintentando, rafaga
            // ACL), un do-while sin limite giraba en DISPATCH_LEVEL y congelaba
            // la consola. Maximo 3 rearme aqui; el hilo worker rearma el resto.
            for (int rearm = 0; rearm < 3; ++rearm) {
                InterlockedExchange(&g_drv.bulkInAgain, 0);
                SubmitBulkInFromDpc();
                if (InterlockedExchange(&g_drv.bulkInAgain, 0) == 0) break;
                if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                    break;
                }
            }
            InterlockedExchange(&g_drv.bulkInAgain, 0);
            InterlockedExchange(&g_drv.bulkInDepth, 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_drv.bulkInDepth, 0);
        if (!released) InterlockedExchange(&g_drv.bulkInArmed, 0);
    }
    DrainBtUsbdCallsFromDpc();
    return 0;
}

static LONG OnBulkOutCompleteCb(void* trb, LONG status) {
    NoteUsbdCallbackCpu();
    int slotIdx = -1;
    if (trb == GetBulkOutTrb(0)) slotIdx = 0;
    else if (trb == GetBulkOutTrb(1)) slotIdx = 1;
    if (slotIdx >= 0 && BtIsStaleTrbGen(&g_drv.bulkOutTrbGen[slotIdx])) {
        InterlockedIncrement(&g_drv.staleCompletionIgnored);
        DrainBtUsbdCallsFromDpc();
        return 0;
    }
    // El estado, antes de liberar el slot: quien espera lo lee en cuanto queda libre.
    InterlockedExchange(&g_drv.bulkOutStatus, status);
    if (status != 0 && slotIdx >= 0 && g_drv.bulkOutSlotHandle[slotIdx] != 0u) {
        InterlockedExchange(&g_drv.bulkOutLostHandle[slotIdx], g_drv.bulkOutSlotHandle[slotIdx]);
    }
    LF_BARRIER();
    if (slotIdx == 0) {
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
    } else if (slotIdx == 1) {
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
    } else {
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
        InterlockedExchange(&g_drv.hciInitRetries, 0);
    }
    if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0) == 0) {
        InterlockedExchange(&g_drv.bulkOutPending, 0);
    }
    if (status != 0) {
        if (InterlockedIncrement(&g_drv.bulkOutFailStreak) >= 3) {
            InterlockedExchange(&g_drv.bulkOutFailStreak, 0);
            InterlockedExchange(&g_drv.recoverRequested, 1);
        }
    } else {
        InterlockedExchange(&g_drv.bulkOutFailStreak, 0);
    }
    DrainBtUsbdCallsFromDpc();
    return 0;
}

static void BuildIfInfoFromAdapter(HciUsbIfInfo* out) {
    HciUsb_InitIfInfo(out);
    out->valid = g_drv.adapterInfo.usbAttached ? 1u : 0u;
    out->interfaceNumber = g_drv.adapterInfo.matchedInterface;
    out->alternateSetting = g_drv.adapterInfo.matchedAltSetting;
    out->interfaceClass = g_drv.matchedIfClass;
    out->interfaceSubClass = g_drv.matchedIfSubClass;
    out->interfaceProtocol = g_drv.matchedIfProtocol;
    out->matchedBy = g_drv.adapterInfo.matchedBy;
    out->hasIntrIn = (g_drv.adapterInfo.intrInAddr != 0u) ? 1u : 0u;
    out->intrInAddr = g_drv.adapterInfo.intrInAddr;
    out->intrInMaxPkt = g_drv.adapterInfo.intrInMaxPkt;
    out->intrInInterval = g_drv.adapterInfo.intrInInterval;
    out->hasBulkIn = g_drv.adapterInfo.hasBulkIn ? 1u : 0u;
    out->bulkInAddr = g_drv.adapterInfo.bulkInAddr;
    out->bulkInMaxPkt = g_drv.adapterInfo.bulkInMaxPkt;
    out->hasBulkOut = g_drv.adapterInfo.hasBulkOut ? 1u : 0u;
    out->bulkOutAddr = g_drv.adapterInfo.bulkOutAddr;
    out->bulkOutMaxPkt = g_drv.adapterInfo.bulkOutMaxPkt;
}

static void OpenHciEndpointsAndStart(void* device, const HciUsbIfInfo& info) {
    if (!device || !info.hasIntrIn || info.intrInAddr == 0u) {
        InterlockedExchange(&g_drv.lastUsbError, static_cast<LONG>(0xE0010003L));
        InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
        InterlockedExchange(&g_drv.errorLogPending, 1);
        return;
    }
    g_drv.adapterInfo.matchedInterface = info.interfaceNumber;
    g_drv.adapterInfo.matchedAltSetting = info.alternateSetting;
    g_drv.adapterInfo.matchedBy = info.matchedBy;
    g_drv.adapterInfo.intrInAddr = info.intrInAddr;
    g_drv.adapterInfo.intrInMaxPkt = info.intrInMaxPkt ? info.intrInMaxPkt : 16u;
    g_drv.adapterInfo.intrInInterval = info.intrInInterval ? info.intrInInterval : 1u;
    g_drv.adapterInfo.hasBulkIn = (info.hasBulkIn != 0u);
    g_drv.adapterInfo.bulkInAddr = info.bulkInAddr;
    g_drv.adapterInfo.bulkInMaxPkt = info.bulkInMaxPkt;
    g_drv.adapterInfo.hasBulkOut = (info.hasBulkOut != 0u);
    g_drv.adapterInfo.bulkOutAddr = info.bulkOutAddr;
    g_drv.adapterInfo.bulkOutMaxPkt = info.bulkOutMaxPkt;

    // Abrir Endpoint Interrupt IN (eventos HCI) de la interfaz seleccionada.
    NTSTATUS st = g_drv.p_OpenEndpoint(
        device,
        USB_EP_TYPE_INTERRUPT,
        g_drv.adapterInfo.intrInAddr,
        g_drv.adapterInfo.intrInMaxPkt,
        g_drv.adapterInfo.intrInInterval,
        &g_drv.intrTrb.endpoint
    );
    if (!NT_SUCCESS(st) || g_drv.intrTrb.endpoint == 0) {
        InterlockedExchange(&g_drv.lastUsbError, st);
        InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
        InterlockedExchange(&g_drv.errorLogPending, 1);
        return;
    }

    // Abrir Bulk IN/OUT sobre la misma interfaz si estan presentes.
    if (g_drv.adapterInfo.hasBulkIn) {
        NTSTATUS stIn = g_drv.p_OpenEndpoint(
            device,
            USB_EP_TYPE_BULK,
            g_drv.adapterInfo.bulkInAddr,
            g_drv.adapterInfo.bulkInMaxPkt,
            0,
            &g_drv.bulkInTrb.endpoint
        );
        g_drv.bulkInHandle = NT_SUCCESS(stIn) ? g_drv.bulkInTrb.endpoint : 0;
    }
    if (g_drv.adapterInfo.hasBulkOut) {
        u32 outEp = 0;
        NTSTATUS stOut = g_drv.p_OpenEndpoint(
            device,
            USB_EP_TYPE_BULK,
            g_drv.adapterInfo.bulkOutAddr,
            g_drv.adapterInfo.bulkOutMaxPkt,
            0,
            &outEp
        );
        g_drv.bulkOutHandle = NT_SUCCESS(stOut) ? outEp : 0;
        GetBulkOutTrb(0)->endpoint = g_drv.bulkOutHandle;
        GetBulkOutTrb(1)->endpoint = g_drv.bulkOutHandle;
    }

    // Reensambladores y anillos del adaptador nuevo (DPC, sin entrada armada aun).
    BtRx_ResetFromProducer(*g_btRx);
    BtRx_ClearDropCounters(*g_btRx);
    g_drv.adapterInfo.hciReady = false;
    g_drv.adapterInfo.firmwareState = BT_FW_NOT_ATTEMPTED;

    SubmitInterruptInFromDpc();
    g_drv.attachCompletedAtMs = AnyLink_NowMs();
    InterlockedExchange(&g_drv.stage, USB_STAGE_HCI_INIT);
    InterlockedExchange(&g_drv.attachLogPending, 1);
}

static void FillReadConfigTrb() {
    memset(g_drv.cfgDescBuf, 0, sizeof(g_drv.cfgDescBuf));
    g_drv.ctrlTrb.packet.bmRequestType = 0x80u; // Device->Host | Standard | Device
    g_drv.ctrlTrb.packet.bRequest      = 0x06u; // GET_DESCRIPTOR
    g_drv.ctrlTrb.packet.wValue        = BT_LE16(0x0200u); // CONFIGURATION
    g_drv.ctrlTrb.packet.wIndex        = BT_LE16(0u);
    g_drv.ctrlTrb.packet.wLength       = BT_LE16(static_cast<u16>(sizeof(g_drv.cfgDescBuf)));
    g_drv.ctrlTrb.trb.buffer        = g_drv.cfgDescBuf;
    g_drv.ctrlTrb.trb.length        = static_cast<u32>(sizeof(g_drv.cfgDescBuf));
}

static LONG OnControlCompleteCb(void* trb, LONG status) {
    NoteUsbdCallbackCpu();
    if (trb == &g_drv.ctrlTrb.trb && BtIsStaleTrbGen(&g_drv.ctrlTrbGen)) {
        InterlockedIncrement(&g_drv.staleCompletionIgnored);
        DrainBtUsbdCallsFromDpc();
        return 0;
    }
    InterlockedExchange(&g_drv.ctrlStatus, status);
    InterlockedExchange(&g_drv.ctrlPending, 0);
    if (InterlockedCompareExchange(&g_btCtrlEventWanted, 0, 0) != 0) KeSetEvent(&g_btCtrlEvent, 0, FALSE);

    __try {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
            g_drv.device == NULL) {
            DrainBtUsbdCallsFromDpc();
            return 0;
        }
        const LONG stage = InterlockedCompareExchange(&g_drv.stage, 0, 0);

        // Un STALL al repetir la configuracion no la quita: se sigue con la que puso USBD.
        if (status != 0 && !(stage == USB_STAGE_SET_CONFIG && status == static_cast<LONG>(0xC0051004L))) {
            if (stage == USB_STAGE_SET_CONFIG) {
                InterlockedExchange(&g_drv.lastUsbError, status);
                InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                InterlockedExchange(&g_drv.errorLogPending, 1);
            } else if (stage == USB_STAGE_READ_CONFIG) {
                // Algunos clones no responden GET_DESCRIPTOR por EP0 en este
                // punto: continuar con la interfaz que hizo match (si es clase
                // estandar). Para allowlist se exige validacion de endpoints.
                if (g_drv.adapterInfo.matchedBy == BT_DETECT_ALLOWLIST) {
                    InterlockedExchange(&g_drv.lastUsbError, status);
                    InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                    InterlockedExchange(&g_drv.errorLogPending, 1);
                    DrainBtUsbdCallsFromDpc();
            return 0;
                }
                HciUsbIfInfo fb;
                BuildIfInfoFromAdapter(&fb);
                OpenHciEndpointsAndStart(g_drv.device, fb);
            } else if (stage == USB_STAGE_SET_INTERFACE) {
                InterlockedExchange(&g_drv.lastUsbError, status);
                InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                InterlockedExchange(&g_drv.errorLogPending, 1);
            }
            DrainBtUsbdCallsFromDpc();
            return 0;
        }

        if (stage == USB_STAGE_SET_CONFIG) {
            // Leer el configuration descriptor completo para elegir la interfaz
            // HCI real (soporta compuestos, alt settings y allowlist 0xFF).
            FillReadConfigTrb();
            g_drv.ctrlTrb.trb.flags         = 1;
            g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
            g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;
            InterlockedExchange(&g_drv.stage, USB_STAGE_READ_CONFIG);
            InterlockedExchange(&g_drv.ctrlStatus, 0);
            InterlockedExchange(&g_drv.ctrlPending, 1);
            BtTagTrbGen(&g_drv.ctrlTrbGen);
            g_drv.p_QueueAsyncTransfer(g_drv.device, &g_drv.ctrlTrb);
            DrainBtUsbdCallsFromDpc();
            return 0;
        }

        if (stage == USB_STAGE_READ_CONFIG) {
            const u16 vid = g_drv.adapterInfo.vendorId;
            const u16 pid = g_drv.adapterInfo.productId;
            u8 wantIf = g_drv.adapterInfo.matchedInterface;
            u8 wantAlt = g_drv.adapterInfo.matchedAltSetting;
            DongleIniProfile dp;
            const bool hasDp = DongleIni_FindCached(vid, pid, &dp);
            if (hasDp) {
                if (dp.interfaceNumber != 0xFFu) wantIf = dp.interfaceNumber;
                if (dp.altSetting != 0xFFu) wantAlt = dp.altSetting;
            }
            if (g_drv.adapterInfo.matchedBy == BT_DETECT_NONE) wantAlt = 0xFFu;
            HciUsbIfInfo info;
            bool parsed = HciUsb_ParseConfigDescriptor(g_drv.cfgDescBuf,
                                                       static_cast<u16>(sizeof(g_drv.cfgDescBuf)),
                                                       vid, pid, wantIf, wantAlt, &info);
            if (!parsed && wantAlt != 0xFFu) {
                parsed = HciUsb_ParseConfigDescriptor(g_drv.cfgDescBuf,
                                                      static_cast<u16>(sizeof(g_drv.cfgDescBuf)),
                                                      vid, pid, wantIf, 0xFFu, &info);
            }
            if (!parsed) {
                parsed = HciUsb_ParseConfigDescriptor(g_drv.cfgDescBuf,
                                                      static_cast<u16>(sizeof(g_drv.cfgDescBuf)),
                                                      vid, pid, 0xFFu, 0xFFu, &info);
            }
            if (parsed) {
                if (info.matchedBy == HCI_USB_MATCH_ALLOWLIST &&
                    !HciUsb_ValidateAllowlistInterface(info, vid, pid)) {
                    InterlockedExchange(&g_drv.lastUsbError, static_cast<LONG>(0xE0010004L));
                    InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                    InterlockedExchange(&g_drv.errorLogPending, 1);
                    DrainBtUsbdCallsFromDpc();
                    return 0;
                }
                if (hasDp) info.matchedBy = static_cast<u8>(BT_DETECT_DONGLEINI);
                g_drv.adapterInfo.matchedInterface = info.interfaceNumber;
                g_drv.adapterInfo.matchedAltSetting = info.alternateSetting;
                g_drv.adapterInfo.matchedBy = info.matchedBy;
                g_drv.adapterInfo.intrInAddr = info.intrInAddr;
                g_drv.adapterInfo.intrInMaxPkt = info.intrInMaxPkt ? info.intrInMaxPkt : 16u;
                g_drv.adapterInfo.intrInInterval = info.intrInInterval ? info.intrInInterval : 1u;
                g_drv.adapterInfo.hasBulkIn = (info.hasBulkIn != 0u);
                g_drv.adapterInfo.bulkInAddr = info.bulkInAddr;
                g_drv.adapterInfo.bulkInMaxPkt = info.bulkInMaxPkt;
                g_drv.adapterInfo.hasBulkOut = (info.hasBulkOut != 0u);
                g_drv.adapterInfo.bulkOutAddr = info.bulkOutAddr;
                g_drv.adapterInfo.bulkOutMaxPkt = info.bulkOutMaxPkt;
                g_drv.matchedIfClass = info.interfaceClass;
                g_drv.matchedIfSubClass = info.interfaceSubClass;
                g_drv.matchedIfProtocol = info.interfaceProtocol;

                // Guard 1: SET_INTERFACE solo si la interfaz elegida realmente
                // requiere bAlternateSetting != 0. Nunca SET_INTERFACE(if, 0)
                // redundante (clones CSR/Barrot hacen STALL y se bloquean).
                const u32 quirks = g_drv.adapterInfo.profile.quirks;
                if (info.alternateSetting != 0u && (quirks & BT_QUIRK_NO_SET_INTERFACE) == 0u) {
                    g_drv.ctrlTrb.packet.bmRequestType = 0x01u; // Host->Dev | Standard | Interface
                    g_drv.ctrlTrb.packet.bRequest      = 0x0Bu; // SET_INTERFACE
                    g_drv.ctrlTrb.packet.wValue        = BT_LE16(static_cast<u16>(info.alternateSetting));
                    g_drv.ctrlTrb.packet.wIndex        = BT_LE16(static_cast<u16>(info.interfaceNumber));
                    g_drv.ctrlTrb.packet.wLength       = BT_LE16(0u);
                    g_drv.ctrlTrb.trb.buffer        = NULL;
                    g_drv.ctrlTrb.trb.length        = 0u;
                    g_drv.ctrlTrb.trb.flags         = 1;
                    g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
                    g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;
                    InterlockedExchange(&g_drv.stage, USB_STAGE_SET_INTERFACE);
                    InterlockedExchange(&g_drv.ctrlStatus, 0);
                    InterlockedExchange(&g_drv.ctrlPending, 1);
                    g_drv.p_QueueAsyncTransfer(g_drv.device, &g_drv.ctrlTrb);
                    DrainBtUsbdCallsFromDpc();
            return 0;
                }
                OpenHciEndpointsAndStart(g_drv.device, info);
                DrainBtUsbdCallsFromDpc();
            return 0;
            }

            // Sin interfaz valida en el descriptor: fallback solo para clase
            // estandar ya vista por MatchDevice; allowlist se rechaza.
            if (g_drv.adapterInfo.matchedBy == BT_DETECT_ALLOWLIST) {
                InterlockedExchange(&g_drv.lastUsbError, static_cast<LONG>(0xE0010003L));
                InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                InterlockedExchange(&g_drv.errorLogPending, 1);
                DrainBtUsbdCallsFromDpc();
            return 0;
            }
            HciUsbIfInfo fb;
            BuildIfInfoFromAdapter(&fb);
            OpenHciEndpointsAndStart(g_drv.device, fb);
            DrainBtUsbdCallsFromDpc();
            return 0;
        }

        if (stage == USB_STAGE_SET_INTERFACE) {
            HciUsbIfInfo info;
            BuildIfInfoFromAdapter(&info);
            OpenHciEndpointsAndStart(g_drv.device, info);
            DrainBtUsbdCallsFromDpc();
            return 0;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_drv.lastUsbError, static_cast<LONG>(0xE0010099L));
        InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
        InterlockedExchange(&g_drv.errorLogPending, 1);
    }
    DrainBtUsbdCallsFromDpc();
    return 0;
}

static LONG OnInterruptCompleteCb(void* trb, LONG status) {
    NoteUsbdCallbackCpu();
    if (trb == &g_drv.intrTrb && BtIsStaleTrbGen(&g_drv.intrTrbGen)) {
        InterlockedIncrement(&g_drv.staleCompletionIgnored);
        DrainBtUsbdCallsFromDpc();
        return 0;
    }
    bool released = false;

    __try {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.reconfiguringEp0, 0, 0) != 0 ||
            g_drv.device == NULL) {
            InterlockedExchange(&g_drv.intrArmed, 0);
            DrainBtUsbdCallsFromDpc();
            return 0;
        }

        bool shouldRearm = false;
        if (status == 0) {
            InterlockedExchange(&g_drv.consecutiveIntrErrors, 0);
            size_t rxLen = static_cast<size_t>(g_drv.intrTrb.length);
            if (rxLen > 64u) {
                rxLen = 64u;
            }
            if (rxLen > 0u) {
                // Fase 2: reensamblado de eventos HCI del chunk Interrupt IN en
                // el nucleo (multi-evento, fragmentos, relleno de ceros y
                // contador de descartes por trama invalida).
                HciUsb_EvtReasmFeed(&g_btRx->evtReasm, g_drv.intrRxChunk,
                                    static_cast<u16>(rxLen), PushHciEventFromDpcAdapter, NULL);
            }
            shouldRearm = true;
        } else {
            // Descartar fragmento incompleto si hubo error transitorio y rearmar EP 0x83
            HciUsb_EvtReasmReset(&g_btRx->evtReasm);
            if (status != static_cast<LONG>(0xC0000120L)) {
                InterlockedExchange(&g_drv.lastUsbError, status);
                InterlockedExchange(&g_drv.errorLogPending, 1);
                LONG errs = InterlockedIncrement(&g_drv.consecutiveIntrErrors);
                if (errs < 16) {
                    shouldRearm = true;
                }
            }
        }
        released = true;
        LF_BARRIER();
        InterlockedExchange(&g_drv.intrArmed, 0);

        if (shouldRearm) {
            if (InterlockedCompareExchange(&g_drv.intrDepth, 1, 0) != 0) {
                InterlockedExchange(&g_drv.intrAgain, 1);
                return 0;
            }
            // Rearme acotado en DPC (max 3 intentos); el resto lo rearma el
            // hilo worker via serializador DPC USBD, evitando desbordar la pila.
            for (int rearm = 0; rearm < 3; ++rearm) {
                InterlockedExchange(&g_drv.intrAgain, 0);
                SubmitInterruptInFromDpc();
                if (InterlockedExchange(&g_drv.intrAgain, 0) == 0) break;
                if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                    break;
                }
            }
            InterlockedExchange(&g_drv.intrAgain, 0);
            InterlockedExchange(&g_drv.intrDepth, 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_drv.intrDepth, 0);
        if (!released) {
            HciUsb_EvtReasmReset(&g_btRx->evtReasm);
            InterlockedExchange(&g_drv.intrArmed, 0);
        }
    }
    DrainBtUsbdCallsFromDpc();
    return 0;
}

#include "bt_remove.h"

// Filtro Fail-Safe estricto en DPC (UsbdMatchDevice):
// - Rechaza inmediatamente VID 0x045E (Wi-Fi, Kinect, mandos Microsoft)
static void NoteAudioPendingMatch(u16 vid, u16 pid) {
    const LONG key = static_cast<LONG>((static_cast<u32>(vid) << 16) | static_cast<u32>(pid));
    if (key == 0) return;
    for (int i = 0; i < 4; ++i) {
        if (InterlockedCompareExchange(&g_drv.audioMatchVidPid[i], 0, 0) == key) return;
    }
    for (int i = 0; i < 4; ++i) {
        if (InterlockedCompareExchange(&g_drv.audioMatchVidPid[i], key, 0) == 0) return;
    }
    InterlockedExchange(&g_drv.audioMatchVidPid[0], key);
}

static bool ConsumeAudioPendingMatch(u16 vid, u16 pid) {
    const LONG key = static_cast<LONG>((static_cast<u32>(vid) << 16) | static_cast<u32>(pid));
    if (key == 0) return false;
    for (int i = 0; i < 4; ++i) {
        if (InterlockedCompareExchange(&g_drv.audioMatchVidPid[i], 0, key) == key) {
            return true;
        }
    }
    return false;
}

static void OnPromoteDriverDpc(void* /*dpc*/, void* /*ctx*/, void* arg1, void* arg2) {
    u32* head = reinterpret_cast<u32*>(0x801A8048u);
    u32* node = reinterpret_cast<u32*>(arg1);
    volatile LONG* result = reinterpret_cast<volatile LONG*>(arg2);
    if (!node || !result) return;

    u32 cur = head[0];
    bool found = false;
    for (int i = 0; i < 32 && cur != 0u && cur != 0x801A8048u; ++i) {
        if (cur == reinterpret_cast<u32>(node)) {
            found = true;
            break;
        }
        cur = *reinterpret_cast<u32*>(cur);
    }
    if (!found) {
        InterlockedExchange(result, -1);
        return;
    }
    if (head[0] == reinterpret_cast<u32>(node)) {
        InterlockedExchange(result, 2);
        return;
    }

    u32 next = node[0];
    u32 prev = node[1];
    *reinterpret_cast<u32*>(prev) = next;
    *reinterpret_cast<u32*>(next + 4u) = prev;

    u32 first = head[0];
    node[0] = first;
    node[1] = 0x801A8048u;
    *reinterpret_cast<u32*>(first + 4u) = reinterpret_cast<u32>(node);
    head[0] = reinterpret_cast<u32>(node);
    __lwsync();
    InterlockedExchange(result, 1);
}

static void PromoteDriverToListHead(UsbDriverObject17559* drv) {
    if (!drv) return;
    __try {
        if (*(volatile u32*)0x800D6184u != 0x3D60801Bu ||
            *(volatile u32*)0x800D618Cu != 0x3BCB8048u ||
            *(volatile u16*)0x801721D0u != 0x0013u) {
            return;
        }
        typedef void (*KeInitDpc_fn)(Kdpc360Local*, void (*)(void*, void*, void*, void*), void*);
        typedef u32  (*KeInsertDpc_fn)(Kdpc360Local*, void*, void*);
        KeInitDpc_fn pInitDpc = reinterpret_cast<KeInitDpc_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_KE_INIT_DPC));
        KeInsertDpc_fn pInsertDpc = reinterpret_cast<KeInsertDpc_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_KE_INSERT_DPC));
        if (!pInitDpc || !pInsertDpc) return;

        static Kdpc360Local s_promoteDpc;
        static volatile LONG s_promoteRes = 0;
        memset(&s_promoteDpc, 0, sizeof(s_promoteDpc));
        InterlockedExchange(&s_promoteRes, 0);
        pInitDpc(&s_promoteDpc, OnPromoteDriverDpc, NULL);
        s_promoteDpc.target_processor = *(volatile u8*)(0x801721D0u + 3u);
        pInsertDpc(&s_promoteDpc, drv, const_cast<LONG*>(&s_promoteRes));
        for (int w = 0; w < 100 && InterlockedCompareExchange(&s_promoteRes, 0, 0) == 0; ++w) {
            Sleep(5);
        }
        LogInfo("[BT] Driver USBD promovido al inicio de K_DRIVER_LIST (res=%d).",
                static_cast<int>(InterlockedCompareExchange(&s_promoteRes, 0, 0)));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// - Rechaza inmediatamente clase 0x08 (Mass Storage: pendrives / juegos / ABadAvatar+XeUnshackle/BadUpdate)
// - Acepta ÚNICAMENTE interfaz Bluetooth HCI estándar 0xE0/0x01/0x01 en interfaz 0
static u32 UsbdMatchDeviceCb(
    const u8* candidateDesc,
    const UsbDeviceDescriptor* devDesc,
    const UsbDriverObject17559* /*driver*/
) {
    __try {
        if (InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return 0;
        }
        if (!candidateDesc || !devDesc || !IsMemoryAddressValid(candidateDesc) || !IsMemoryAddressValid(devDesc)) {
            return 0;
        }
        if (devDesc->bLength < sizeof(UsbDeviceDescriptor) || devDesc->bDescriptorType != 1u) {
            return 0;
        }
        if (candidateDesc[0] < sizeof(UsbInterfaceDescriptor) || candidateDesc[1] != 4u) {
            return 0;
        }

        const u16 vid = BT_LE16(devDesc->idVendor);
        const u16 pid = BT_LE16(devDesc->idProduct);

        // Informe de dispositivo: apuntar lo que USBD ofrece, se reclame o no.
        DevReport_NoteMatch(candidateDesc, reinterpret_cast<const u8*>(devDesc));
        // Volcado [WIFI-USB] y reparto de combos: solo copia, no decide nada.
        UsbCombo_NoteMatch(candidateDesc, reinterpret_cast<const u8*>(devDesc));

        // GIP (Xbox One / Series X|S por CABLE): VID 0x045E, interfaz
        // vendor FF/47/D0 en ifNumber 0. NO debe caer en el rechazo de
        // Microsoft; se deja pasar al driver HID para reclamarlo y decodificar
        // el report 0x20. El resto de 0x045E (Wi-Fi/Kinect/360) sigue excluido.
        const bool gipIf =
            (candidateDesc[5] == 0xFFu && candidateDesc[6] == 0x47u &&
             candidateDesc[7] == 0xD0u && candidateDesc[2] == 0u &&
             Hid_IsKnownGipController(vid, pid));
        const bool ajGipIf =
            (candidateDesc[5] == 0xFFu && candidateDesc[6] == 0x47u &&
             candidateDesc[7] == 0xD0u && candidateDesc[2] == 0u);
        const bool ajMt76 =
            (vid == 0x045Eu && (pid == 0x02FEu || pid == 0x02E6u));
        // Adaptadores Xbox Classic -> USB que enumeran como HID estandar
        // (no son XID nativo). Se dejan pasar al driver HID.
        const bool hidIf = (candidateDesc[5] == 0x03u);
        // Xbox Classic nativo (XID): interfaz vendor 0x58/0x42, sin HID.
        const bool xidIf = (candidateDesc[5] == 0x58u && candidateDesc[6] == 0x42u);

        // 1. RECHAZO: Microsoft 0x045E (Wi-Fi, Kinect, mandos 360, XID)
        // SALVO GIP (cable/adaptador MT76), adaptadores HID o XID soportado.
        if (vid == 0x045Eu && !gipIf && !ajGipIf && !ajMt76 && !hidIf && !xidIf) {
            // Anti-spam: MatchDevice se llama por interfaz; solo se anota cuando
            // cambia la firma VID/PID (asi el Wi-Fi no llena el log cada arranque).
            const u32 sig = (static_cast<u32>(vid) << 16) | pid;
            if (static_cast<u32>(g_drv.xinObsSig) != sig) {
                g_drv.xinObsSig      = static_cast<LONG>(sig);
                g_drv.xinObsVid      = vid;
                g_drv.xinObsPid      = pid;
                g_drv.xinObsDevClass = devDesc->bDeviceClass;
                g_drv.xinObsDevSub   = devDesc->bDeviceSubClass;
                g_drv.xinObsDevProto = devDesc->bDeviceProtocol;
                InterlockedExchange(&g_drv.xinObsPending, 1);
            }
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            return 0;
        }

        // 1b. Unica excepcion al rechazo de almacenamiento: adaptadores Wi-Fi de
        // la tabla que arrancan como unidad USB (Msw_Decide). Una memoria USB
        // del usuario nunca entra aqui.
        if (UsbModeSwitch_MatchInterface(candidateDesc, vid, pid)) {
            return 1;
        }
#if ANYLINK_WIFI_AIC
        // 1c. ROM del AIC8800D80: su Bluetooth no existe hasta cargarle firmware.
        if (AicBoot_MatchInterface(candidateDesc, vid, pid)) {
            return 1;
        }
        // 1d. Ya en marcha: su interfaz Wi-Fi, solo con wifi=1. La Bluetooth sigue
        // el camino de siempre.
        if (AicWifiUsb_MatchInterface(candidateDesc, vid, pid)) {
            return 1;
        }
        const bool aicRunning = UsbCombo_IsRunningAic(vid, pid, candidateDesc[5],
                                                      candidateDesc[6], candidateDesc[7]);
#else
        const bool aicRunning = false;
#endif
        // 1e. Interfaz Wi-Fi de los demas chips con driver, tambien solo con wifi=1.
        if (WifiPort_MatchInterface(candidateDesc, vid, pid)) {
            return 1;
        }
        // 1f. Red de un movil con el anclaje USB encendido, solo con usb_tether=1.
        if (UsbTether_MatchInterface(candidateDesc, reinterpret_cast<const u8*>(devDesc))) {
            return 1;
        }

        // 2. RECHAZO ABSOLUTO: Mass Storage 0x08 (a nivel dispositivo o interfaz)
        // AICSemi AIC8800D80 en modo almacenamiento (#38) que no se va a cambiar
        // (usb_modeswitch=0 o intentos agotados): mensaje claro en el Manager.
        if ((!aicRunning && UsbFilter_IsAicSemiStorage(vid, pid, devDesc->bDeviceClass)) ||
            (vid == 0x368Bu && pid == 0x8D81u && candidateDesc[5] == USB_CLASS_MASS_STORAGE)) {
            const u32 sig = (static_cast<u32>(vid) << 16) | pid;
            if (static_cast<u32>(g_drv.aicSemiObsSig) != sig) {
                g_drv.aicSemiObsSig      = static_cast<LONG>(sig);
                g_drv.aicSemiObsVid      = vid;
                g_drv.aicSemiObsPid      = pid;
                g_drv.aicSemiObsDevClass = devDesc->bDeviceClass;
                InterlockedExchange(&g_drv.aicSemiObsPending, 1);
            }
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            return 0;
        }
        if (devDesc->bDeviceClass == USB_CLASS_MASS_STORAGE || candidateDesc[5] == USB_CLASS_MASS_STORAGE) {
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            return 0;
        }

        // 2a-pre. USB Ethernet (Fase E2): allowlist ASIX/Realtek en el despachador
        // USBD existente. Solo activo si usb_eth_enabled=1 y hooks NIC OK.
        if (candidateDesc[5] != 0x09u &&
            UsbEnet_MatchDevice(reinterpret_cast<const unsigned char*>(candidateDesc),
                                reinterpret_cast<const unsigned char*>(devDesc))) {
            return 1;
        }

        // 2a. AmpJack: mandos GIP FF/47/D0 (por cable + jack de auriculares) y adaptador inalambrico MT76
        if (candidateDesc[5] != 0x09u &&
            AmpJack_MatchDevice(candidateDesc, reinterpret_cast<const unsigned char*>(devDesc))) {
            return 1;
        }

        // (Diagnostico de audio eliminado: NO se puede hacer I/O/CRT en MatchDevice,
        // que corre a DISPATCH_LEVEL; eso congelaba la consola.)

        // 2b. HID USB (mandos/teclado/raton) integrado en el MISMO driver USBD.
        // Registrar VID/PID de audio USB para excluir cascos/DACs compuestos
        // (Sony DS4/DualSense se permiten en HidUsb_MatchInterface).
        if (candidateDesc[5] == 0x01u) {
            HidUsb_NoteAudioDevice(vid, pid);
        }
        if (HidUsb_MatchInterface(candidateDesc, devDesc)) {
            return 1;
        }

        // 2c. Audio USB (UAC1) integrado en el MISMO driver USBD (sin segundo registro).
        if (UsbAudio_MatchInterface(candidateDesc, devDesc)) {
            NoteAudioPendingMatch(vid, pid);
            return 1;
        }

        // 2d. Observacion PASIVA de HID (clase 0x03): NO se reclama el dispositivo;
        // el driver nativo sigue atendiendo teclado/raton/mando. Solo se registra
        // VID/PID/subclase/protocolo para diagnostico y para la futura inyeccion.
        if (candidateDesc[5] == 0x03u) {
            // Frenado por bucle (#55): no repetir [HID-OBS] en cada intento.
            if (HidUsb_IsLoopBlocked(vid, pid)) return 0;
            g_drv.hidObsVid   = vid;
            g_drv.hidObsPid   = pid;
            g_drv.hidObsSub   = candidateDesc[6];
            g_drv.hidObsProto = candidateDesc[7];
            InterlockedExchange(&g_drv.hidObsPending, 1);
            if (NewDev_IsUnknownHid(vid, pid, candidateDesc[5], candidateDesc[7])) {
                NewDev_NoteMatch(NEWDEV_HID, candidateDesc, reinterpret_cast<const u8*>(devDesc));
            }
            return 0;
        }

        // 3. Fase 2: deteccion consciente de interfaz. Acepta la clase
        // estandar HCI 0xE0/0x01/0x01 en cualquier interfaz/alt setting y la
        // allowlist VID:PID para dongles 0xFF/compuestos. Nunca HID/Audio/
        // Storage/hubs/0x045E (ya filtrados arriba y en el nucleo).
        if (HciUsb_IsExcludedInterface(vid, pid,
                                       devDesc->bDeviceClass, devDesc->bDeviceSubClass,
                                       devDesc->bDeviceProtocol,
                                       candidateDesc[5], candidateDesc[6], candidateDesc[7],
                                       false)) {
            return 0;
        }
        u8 matchSource = 0;
        if (!HciUsb_MatchesInterface(vid, pid, candidateDesc[5], candidateDesc[6],
                                     candidateDesc[7], candidateDesc[3], &matchSource)) {
            // Un Ethernet de la tabla que no se ha reclamado (otro en uso, o apagado) no es desconocido.
            if (UsbEnet_IsSupported(candidateDesc, reinterpret_cast<const unsigned char*>(devDesc))) return 0;
            UsbCombo_NoteUnclaimed(candidateDesc, reinterpret_cast<const u8*>(devDesc));
            if (UsbCombo_WorthReporting(vid, candidateDesc[5], candidateDesc[6]) && !UsbCombo_IsWifiRelated(vid, pid) &&
                Tether_KindOf(candidateDesc[5], candidateDesc[6], candidateDesc[7]) == TETHER_NONE) {
                NewDev_NoteMatch(NEWDEV_WIRELESS, candidateDesc, reinterpret_cast<const u8*>(devDesc));
            }
            return 0;
        }
        if (NewDev_IsUnknownBt(vid, pid)) {
            NewDev_NoteMatch(NEWDEV_BLUETOOTH, candidateDesc, reinterpret_cast<const u8*>(devDesc));
        }
        // Guard 2: en allowlist la interfaz debe declarar los 3 endpoints HCI
        // (Interrupt IN + Bulk IN + Bulk OUT). Evita reclamar una interfaz de
        // control/vendor sin endpoints o una HID/Audio de un dispositivo compuesto.
        if (matchSource == HCI_USB_MATCH_ALLOWLIST && candidateDesc[4] < 3u) {
            return 0;
        }
        DongleIniProfile dp;
        bool hasDp = DongleIni_FindCached(vid, pid, &dp);
        if (hasDp) {
            if (dp.interfaceNumber != 0xFFu && dp.interfaceNumber != candidateDesc[2]) return 0;
            // alt_setting se resuelve en el configuration descriptor (SET_INTERFACE
            // solo si la alt elegida != 0); no rechazar el match por alt 0/1 aqui.
        }

        // Evitar reclamar un segundo dongle si ya hay uno activo o removiendose
        if (g_drv.device != NULL || InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0) {
            return 0;
        }

        InterlockedExchange(&g_drv.matchedVidPid, (static_cast<u32>(vid) << 16) | pid);
        g_drv.matchedInterface = candidateDesc[2];
        g_drv.matchedAltSetting = candidateDesc[3];
        g_drv.matchedBy = hasDp ? static_cast<u8>(BT_DETECT_DONGLEINI)
            : ((matchSource == HCI_USB_MATCH_ALLOWLIST)
                ? static_cast<u8>(BT_DETECT_ALLOWLIST) : static_cast<u8>(BT_DETECT_CLASS));
        g_drv.matchedIfClass = candidateDesc[5];
        g_drv.matchedIfSubClass = candidateDesc[6];
        g_drv.matchedIfProtocol = candidateDesc[7];
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

static bool AttachUsbDeviceInternal(void* device, bool fromUsbdAddDevice,
                                     bool* completeUsbdAdd = NULL,
                                     const UsbDeviceDescriptor* overrideDd = NULL) {
    if (InterlockedCompareExchange(&g_drv.deviceAttachLock, 1, 0) != 0) {
        return false;
    }

    __try {
        if (!device || BtGetActiveDevice() != NULL ||
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }

        // Re-verificación Fail-Safe (en Direct attach cold-boot se prefiere el
        // descriptor HW leido por EP0 para no depender del cache de USBD).
        const UsbDeviceDescriptor* dd = overrideDd ? overrideDd : g_drv.p_GetDeviceDescriptor(device);
        if (!dd || !IsMemoryAddressValid(dd) ||
            dd->bLength < sizeof(UsbDeviceDescriptor) || dd->bDescriptorType != 1u) {
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }
        const u16 vid = BT_LE16(dd->idVendor);
        const u16 pid = BT_LE16(dd->idProduct);
        const u8 devClass = dd->bDeviceClass;
        if (vid == 0x045Eu ||
            devClass == USB_CLASS_MASS_STORAGE ||
            devClass == 0x09u || // hub
            devClass == 0x01u) { // audio
            // 0xEF composite se permite en la ruta HCI (dongles BT compuestos);
            // la interfaz HCI 0xE0/0x01/0x01 ya se valido en MatchDevice.
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }

        // Fase 2: interfaz real que hizo match (no asumir siempre if=0).
        u8 ifNum = 0u;
        u8 matchAlt = 0u;
        u8 matchBy = BT_DETECT_NONE;
        if (InterlockedCompareExchange(&g_drv.matchedVidPid, 0, 0) ==
                static_cast<LONG>((static_cast<u32>(vid) << 16) | pid) &&
            g_drv.matchedInterface != 0xFFu) {
            ifNum = g_drv.matchedInterface;
            matchAlt = g_drv.matchedAltSetting;
            matchBy = g_drv.matchedBy;
        }
        if (HciUsb_IsExcludedInterface(vid, pid, devClass, dd->bDeviceSubClass,
                                       dd->bDeviceProtocol, g_drv.matchedIfClass,
                                       g_drv.matchedIfSubClass, g_drv.matchedIfProtocol,
                                       false)) {
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }

        // Endpoint obligatorio: Interrupt IN (eventos HCI) en la interfaz real.
        const UsbEndpointDescriptor* intrEp = g_drv.p_GetEndpointDescriptor(
            device, ifNum, USB_EP_TYPE_INTERRUPT, USB_DIR_IN
        );
        if (!intrEp || !IsMemoryAddressValid(intrEp) ||
            intrEp->bLength < sizeof(UsbEndpointDescriptor) ||
            intrEp->bDescriptorType != 5u || (intrEp->bEndpointAddress & 0x80u) == 0) {
            InterlockedExchange(&g_drv.lastUsbError, static_cast<LONG>(0xE0010002L));
            InterlockedExchange(&g_drv.errorLogPending, 1);
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }

        u16 intrMaxPkt = BT_LE16(intrEp->wMaxPacketSize) & 0x7FFu;
        if (intrMaxPkt == 0 || intrMaxPkt > 64u) {
            intrMaxPkt = 16u;
        }
        u8 intrInterval = intrEp->bInterval ? intrEp->bInterval : 1u;

        // Endpoints Bulk IN/OUT en la MISMA interfaz seleccionada (ACL Fase 2.3)
        const UsbEndpointDescriptor* bulkInEp = g_drv.p_GetEndpointDescriptor(
            device, ifNum, USB_EP_TYPE_BULK, USB_DIR_IN
        );
        const UsbEndpointDescriptor* bulkOutEp = g_drv.p_GetEndpointDescriptor(
            device, ifNum, USB_EP_TYPE_BULK, USB_DIR_OUT
        );
        if (matchBy == BT_DETECT_ALLOWLIST &&
            (!bulkInEp || !bulkOutEp ||
             !IsMemoryAddressValid(bulkInEp) || !IsMemoryAddressValid(bulkOutEp) ||
             bulkInEp->bLength < sizeof(UsbEndpointDescriptor) ||
             bulkOutEp->bLength < sizeof(UsbEndpointDescriptor))) {
            // Guard 2: allowlist exige Interrupt IN + Bulk IN + Bulk OUT en la
            // misma interfaz; nunca reclamar una interfaz HID/Audio/Storage/hub.
            InterlockedExchange(&g_drv.lastUsbError, static_cast<LONG>(0xE0010005L));
            InterlockedExchange(&g_drv.errorLogPending, 1);
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }

        memset(&g_drv.ctrlTrb, 0, sizeof(g_drv.ctrlTrb));
        memset(&g_drv.intrTrb, 0, sizeof(g_drv.intrTrb));
        memset(&g_drv.bulkInTrb, 0, sizeof(g_drv.bulkInTrb));
        memset(&g_drv.bulkOutTrb0, 0, sizeof(g_drv.bulkOutTrb0));
        memset(&g_drv.bulkOutTrb1, 0, sizeof(g_drv.bulkOutTrb1));
        memset(&g_drv.closeTrb, 0, sizeof(g_drv.closeTrb));
        g_drv.bulkInHandle  = 0;
        g_drv.bulkOutHandle = 0;
        // Los anillos y reensambladores se reinician en el DPC, en
        // OpenHciEndpointsAndStart, justo antes de armar la entrada.
        InterlockedExchange(&g_drv.rxQuiesce, 0);
        InterlockedExchange(&g_drv.bulkOutLostHandle[0], 0);
        InterlockedExchange(&g_drv.bulkOutLostHandle[1], 0);
        InterlockedExchange(&g_drv.intrArmed, 0);
        InterlockedExchange(&g_drv.intrDepth, 0);
        InterlockedExchange(&g_drv.intrAgain, 0);
        InterlockedExchange(&g_drv.intrArmPosted, 0);
        InterlockedExchange(&g_drv.bulkInArmed, 0);
        InterlockedExchange(&g_drv.bulkInArmPosted, 0);
        InterlockedExchange(&g_drv.ctrlPending, 0);
        InterlockedExchange(&g_drv.ctrlStatus, 0);
        InterlockedExchange(&g_drv.bulkOutPending, 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
        InterlockedExchange(&g_drv.hciInitRetries, 0);
        InterlockedExchange(&g_drv.lateFwRetryCount, 0);
        InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);

        memset(&g_drv.adapterInfo, 0, sizeof(g_drv.adapterInfo));
        g_drv.adapterInfo.driverRegistered = (InterlockedCompareExchange(&g_drv.driverRegistered, 0, 0) != 0);
        g_drv.adapterInfo.usbAttached      = true;
        g_drv.adapterInfo.hciReady         = false;
        g_drv.adapterInfo.vendorId         = vid;
        g_drv.adapterInfo.productId        = pid;
        g_drv.adapterInfo.profile          = ResolveBtAdapterProfile(vid, pid);
        g_drv.adapterInfo.profile.quirks  |= HciUsb_AllowlistQuirks(vid, pid);
        g_drv.adapterInfo.devClass         = devClass;
        g_drv.adapterInfo.devSubClass      = dd->bDeviceSubClass;
        g_drv.adapterInfo.devProtocol      = dd->bDeviceProtocol;
        g_drv.adapterInfo.bcdDevice        = BT_LE16(dd->bcdDevice);
        g_drv.adapterInfo.matchedInterface = ifNum;
        g_drv.adapterInfo.matchedAltSetting = matchAlt;
        g_drv.adapterInfo.matchedBy        = matchBy ? matchBy : static_cast<u8>(BT_DETECT_CLASS);
        g_drv.adapterInfo.quirks           = g_drv.adapterInfo.profile.quirks;
        g_drv.adapterInfo.firmwareState    = BT_FW_NOT_ATTEMPTED;
        g_drv.adapterInfo.hciVersion       = 0u;
        g_drv.adapterInfo.hciRevision      = 0u;
        g_drv.adapterInfo.lmpVersion       = 0u;
        g_drv.adapterInfo.manufacturerId   = 0u;
        g_drv.adapterInfo.lmpSubversion    = 0u;
        g_drv.adapterInfo.preHciVersion    = 0u;
        g_drv.adapterInfo.preLmpVersion    = 0u;
        g_drv.adapterInfo.preHciRevision   = 0u;
        g_drv.adapterInfo.preManufacturerId = 0u;
        g_drv.adapterInfo.preLmpSubversion = 0u;
        g_drv.adapterInfo.postHciVersion   = 0u;
        g_drv.adapterInfo.postLmpVersion   = 0u;
        g_drv.adapterInfo.postHciRevision  = 0u;
        g_drv.adapterInfo.postManufacturerId = 0u;
        g_drv.adapterInfo.postLmpSubversion = 0u;
        g_drv.adapterInfo.chipsetFamily[0] = '\0';
        g_drv.adapterInfo.firmwareFile[0]  = '\0';
        g_drv.adapterInfo.firmwareConfigFile[0] = '\0';
        _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1,
                  "INIT: USB attached");
        g_drv.adapterInfo.statusText[sizeof(g_drv.adapterInfo.statusText) - 1] = '\0';
        _snprintf(g_drv.adapterInfo.reasonText, sizeof(g_drv.adapterInfo.reasonText) - 1,
                  "Waiting HCI initialization");
        g_drv.adapterInfo.reasonText[sizeof(g_drv.adapterInfo.reasonText) - 1] = '\0';
        _snprintf(g_drv.adapterInfo.macStr, sizeof(g_drv.adapterInfo.macStr), "00:00:00:00:00:00");
        _snprintf(g_drv.adapterInfo.hciVersionStr, sizeof(g_drv.adapterInfo.hciVersionStr), "Iniciando");

        g_drv.adapterInfo.intrInAddr     = intrEp->bEndpointAddress;
        g_drv.adapterInfo.intrInMaxPkt   = intrMaxPkt;
        g_drv.adapterInfo.intrInInterval = intrInterval;

        if (bulkInEp && IsMemoryAddressValid(bulkInEp) &&
            bulkInEp->bLength >= sizeof(UsbEndpointDescriptor) &&
            (bulkInEp->bEndpointAddress & 0x80u) != 0) {
            u16 mps = BT_LE16(bulkInEp->wMaxPacketSize) & 0x7FFu;
            if (mps > 0) {
                g_drv.adapterInfo.hasBulkIn    = true;
                g_drv.adapterInfo.bulkInAddr   = bulkInEp->bEndpointAddress;
                g_drv.adapterInfo.bulkInMaxPkt = mps;
            }
        }
        if (bulkOutEp && IsMemoryAddressValid(bulkOutEp) &&
            bulkOutEp->bLength >= sizeof(UsbEndpointDescriptor) &&
            (bulkOutEp->bEndpointAddress & 0x80u) == 0) {
            u16 mps = BT_LE16(bulkOutEp->wMaxPacketSize) & 0x7FFu;
            if (mps > 0) {
                g_drv.adapterInfo.hasBulkOut    = true;
                g_drv.adapterInfo.bulkOutAddr   = bulkOutEp->bEndpointAddress;
                g_drv.adapterInfo.bulkOutMaxPkt = mps;
            }
        }

        const LONG newGen = BtNextAttachGen();
        __lwsync();
        BtSetActiveDevice(device);
        // Consistencia attachGen tambien en Direct attach: los buffers/TRBs y
        // colas ACL de la generacion previa no pueden sobrevivir al nodo nuevo.
        ResetAclTxQueues();
        InterlockedExchange(&g_drv.bulkOutPending, 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
        InterlockedExchange(&g_drv.bulkOutStatus, 0);
        InterlockedExchange(&g_drv.ctrlPending, 0);
        InterlockedExchange(&g_drv.bulkInArmed, 0);
        InterlockedExchange(&g_drv.intrArmed, 0);
        InterlockedExchange(&g_drv.resetReenumPending, 0);
        InterlockedExchange(&g_drv.coldDirectAttachPending, 0);
        if (g_drv.forceDetachDevice != NULL && g_drv.forceDetachDevice != device) {
            g_drv.forceDetachDevice = NULL;
        }
        InterlockedExchange(&g_drv.removing, 0);
        InterlockedExchange(&g_drv.removeCloseStarted, 0);
        InterlockedExchange(&g_drv.runtimeStallRecoveryPending, 0);
        InterlockedExchange(&g_drv.attachedViaColdBoot, fromUsbdAddDevice ? 0 : 1);
        InterlockedExchange(&g_drv.adapterChangedForUi, 1);

        // Abrir EP0 ANTES de completar AddDevice para evitar doble UsbdAddDeviceComplete si falla.
        NTSTATUS stEp0 = g_drv.p_OpenDefaultEndpoint(device, &g_drv.ctrlTrb.trb.endpoint);
        if (!NT_SUCCESS(stEp0) || g_drv.ctrlTrb.trb.endpoint == 0) {
            InterlockedExchange(&g_drv.lastUsbError, stEp0);
            InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
            InterlockedExchange(&g_drv.errorLogPending, 1);
            BtSetActiveDevice(NULL);
            g_drv.adapterInfo.usbAttached = false;
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            return false;
        }

        if (fromUsbdAddDevice && g_drv.p_AddDeviceComplete) {
            g_drv.p_AddDeviceComplete(device, STATUS_SUCCESS);
        }

        // USBD ya configuro el adaptador al enumerarlo. SET_CONFIGURATION (1) solo al tomar en
        // frio un nodo antiguo, para que los dos lados vuelvan a contar desde DATA0.
        g_drv.ctrlTrb.packet.bmRequestType = 0x00u;
        g_drv.ctrlTrb.packet.bRequest      = 0x09u;
        g_drv.ctrlTrb.packet.wValue        = BT_LE16(1u);
        g_drv.ctrlTrb.packet.wIndex        = BT_LE16(0u);
        g_drv.ctrlTrb.packet.wLength       = BT_LE16(0u);

        g_drv.ctrlTrb.trb.buffer        = NULL;
        g_drv.ctrlTrb.trb.length        = 0;
        LONG firstStage = USB_STAGE_SET_CONFIG;
        // Recien enumerado, o combo con el Wi-Fi abierto: repetirla reiniciaria tambien los
        // endpoints del Wi-Fi. Se empieza por leer el descriptor.
        bool configured = fromUsbdAddDevice || completeUsbdAdd != NULL ||
            UsbComboHold_WifiOpen(g_usbComboHold, UsbCombo_Key(vid, pid));
#if ANYLINK_WIFI_AIC
        configured = configured || AicWifi_IsRunningId(vid, pid);
#endif
        if (configured) {
            FillReadConfigTrb();
            firstStage = USB_STAGE_READ_CONFIG;
        }
        g_drv.ctrlTrb.trb.flags         = 1;
        g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
        g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;

        InterlockedExchange(&g_drv.stage, firstStage);
        InterlockedExchange(&g_drv.ctrlPending, 1);
        BtTagTrbGen(&g_drv.ctrlTrbGen);
        if (fromUsbdAddDevice) {
            g_drv.p_QueueAsyncTransfer(device, &g_drv.ctrlTrb);
            return true;
        }
        bool submitted;
        if (completeUsbdAdd) {
            const NTSTATUS ack = AddDeviceCompleteSerialized(device, STATUS_SUCCESS, &g_drv.ctrlTrb,
                                                             completeUsbdAdd);
            if (ack == STATUS_SUCCESS || ack == STATUS_PENDING) return true;
            // Una solicitud ya consumida no se puede reconocer por segunda vez.
            if (*completeUsbdAdd) return false;
            submitted = false;
        } else {
            submitted = PostBtUsbdCall(BT_USBD_OP_QUEUE_BT, device, &g_drv.ctrlTrb, BT_USBD_TAG_CTRL);
        }
        if (!submitted) {
            InterlockedExchange(&g_drv.ctrlPending, 0);
            InterlockedExchange(&g_drv.deviceAttachLock, 0);
            // No dejar un g_drv.device a medio adjuntar: el siguiente sondeo
            // debe poder reintentar el reset oficial en vez de creer que ya
            // hay un adaptador operativo.
            BtSetActiveDevice(NULL);
            g_drv.adapterInfo.usbAttached = false;
            g_drv.ctrlTrb.trb.endpoint = 0;
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (!fromUsbdAddDevice) {
            BtSetActiveDevice(NULL);
            g_drv.adapterInfo.usbAttached = false;
        }
        InterlockedExchange(&g_drv.deviceAttachLock, 0);
        return false;
    }
}

// Encola cancelaciones de TRBs activos desde el worker a traves del
// serializador DPC de USBD (nunca desde el callback RemoveDevice).
static void CancelActiveBtTransfersFromWorker() {
    if (!g_drv.p_CancelAsyncTransfer) return;
    void* dev = BtGetActiveDevice();
    if (!dev) return;
    if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, dev, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
    }
    if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) != 0 && g_drv.intrTrb.endpoint != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, dev, &g_drv.intrTrb, BT_USBD_TAG_NONE);
    }
    if (InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) != 0 && g_drv.bulkInHandle != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, dev, &g_drv.bulkInTrb, BT_USBD_TAG_NONE);
    }
    if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0) != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, dev, GetBulkOutTrb(0), BT_USBD_TAG_NONE);
    }
    if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0) != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, dev, GetBulkOutTrb(1), BT_USBD_TAG_NONE);
    }
}

// Procesa en el worker pasivo el AddDevice BT encolado por el callback DPC.
// Primer acople en frio, re-enumeracion tras UsbdResetDevice y reemplazo con
// nodo anterior pendiente se ejecutan aqui (PASSIVE), nunca en DISPATCH_LEVEL.
static bool ServicePendingBtAddDevice() {
    if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) == 0) return false;
    const void* pActive = BtGetActiveDevice();
    void* pNew = reinterpret_cast<void*>(static_cast<size_t>(
        InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(&g_drv.pendingAttachDevice), 0, 0)));
    if (!pNew) {
        InterlockedExchange(&g_drv.pendingAttachFlag, 0);
        return false;
    }
    if (pActive != NULL) {
        if (pActive == pNew) {
            // Duplicado del nodo ya activo: descartar pendiente.
            InterlockedExchange(&g_drv.pendingAttachFlag, 0);
            InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_drv.pendingAttachDevice), 0);
            return false;
        }
        const bool operational =
            InterlockedCompareExchange(&g_drv.resetReenumPending, 0, 0) == 0 &&
            InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
            InterlockedCompareExchange(&g_drv.stage, 0, 0) != USB_STAGE_REMOVING &&
            g_drv.adapterInfo.hciReady;
        if (operational) {
            const bool fromUsbd = (InterlockedExchange(&g_drv.pendingAttachFromUsbd, 0) != 0);
            InterlockedExchange(&g_drv.pendingAttachFlag, 0);
            InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_drv.pendingAttachDevice), 0);
            LogInfo("[BT] AddDevice de nodo distinto rechazado en worker: activo=%p nuevo=%p.",
                    const_cast<void*>(pActive), pNew);
            if (fromUsbd) AddDeviceCompleteSerialized(pNew, STATUS_UNSUCCESSFUL);
            return false;
        }
        // Transicion limpia: esperar primero a que USBD entregue el
        // RemoveDevice del nodo anterior. Si no llega en 2.5 s, el worker
        // inicia el cierre pasivo del anterior antes de acoplar el nuevo.
        const DWORD since = g_drv.pendingAttachSinceMs;
        const DWORD nowPend = AnyLink_NowMs();
        if (since != 0u && (nowPend - since) < 2500u &&
            InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0) {
            return true; // esperando RemoveDevice del nodo anterior
        }
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
            InterlockedExchange(&g_drv.removing, 1) == 0) {
            InterlockedExchange(&g_drv.stage, USB_STAGE_REMOVING);
            InterlockedExchange(&g_drv.scanning, 0);
            InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
            LogInfo("[BT] Transicion AddDevice: cerrando nodo anterior %p antes de acoplar %p (sin FAST_PROBE).",
                    const_cast<void*>(pActive), pNew);
            CancelActiveBtTransfersFromWorker();
        }
        return false;
    }

    // pActive == NULL (primer acople en frio o nodo anterior ya cerrado):
    // bajar el flag primero y luego tomar el dispositivo; si un DPC alcanza a
    // encolar otro entre ambos pasos, su flag queda en 1 y se procesa despues.
    InterlockedExchange(&g_drv.pendingAttachFlag, 0);
    void* toAttach = reinterpret_cast<void*>(static_cast<size_t>(
        InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_drv.pendingAttachDevice), 0)));
    const bool fromUsbd = (InterlockedExchange(&g_drv.pendingAttachFromUsbd, 0) != 0);
    if (!toAttach) return false;
    LogInfo("[BT] Transicion AddDevice: acoplando nodo nuevo %p (fromUsbd=%d, gen=%ld) en worker pasivo.",
            toAttach, fromUsbd ? 1 : 0, static_cast<long>(BtCurrentAttachGen()));
    bool addPosted = false;
    if (!AttachUsbDeviceInternal(toAttach, false, fromUsbd ? &addPosted : NULL)) {
        LogError("[BT] Transicion AddDevice: fallo al acoplar nodo nuevo %p.", toAttach);
        if (fromUsbd && !addPosted) AddDeviceCompleteSerialized(toAttach, STATUS_UNSUCCESSFUL);
        if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) >= 6) {
            BtNotifyReconnect("attach-failed");
        }
    } else {
        LogInfo("[BT] Nodo de AddDevice entregado al worker: node=%p attachGen=%ld.",
                toAttach, static_cast<long>(BtCurrentAttachGen()));
    }
    return false;
}

// Defensa final antes de reclamar un dispositivo como HID/audio:
// nunca Wi-Fi/Kinect (0x045E), Mass Storage (0x08), hubs (0x09), composite IAD
// (0xEF) ni HCI (0xE0). Para HID tampoco dispositivos de clase audio (0x01).
static bool IsSafeForHidOrAudio(void* device, bool allowAudioClass, bool allowComposite, bool allowMicrosoftHidOrXid) {
    __try {
        if (!device || !g_drv.p_GetDeviceDescriptor) return false;
        const UsbDeviceDescriptor* dd = g_drv.p_GetDeviceDescriptor(device);
        if (!dd || !IsMemoryAddressValid(dd) || dd->bLength < sizeof(UsbDeviceDescriptor)) {
            return false;
        }
        const u16 vid = BT_LE16(dd->idVendor);
        const u16 pid = BT_LE16(dd->idProduct);
        if (vid == 0x045Eu && !Hid_IsKnownGipController(vid, pid) &&
            !Hid_IsXbox360HidPad(vid, pid) && !allowMicrosoftHidOrXid) return false;
        const u8 cls = dd->bDeviceClass;
        if (cls == 0x08u || cls == 0x09u || cls == 0xE0u) return false;
        if (!allowAudioClass && (cls == 0x01u || (cls == 0xEFu && !allowComposite))) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static void ColdState_ResetOnHotplug();

static void UsbdAddDeviceCb(void* device) {
    if (UsbEnet_IsDevice(device)) return; // callback Ethernet duplicado
    u16 vid = 0;
    u16 pid = 0;
    u16 bcd = 0;
    __try {
        if (device && g_drv.p_GetDeviceDescriptor) {
            const UsbDeviceDescriptor* dd = g_drv.p_GetDeviceDescriptor(device);
            if (dd && IsMemoryAddressValid(dd) && dd->bLength >= sizeof(UsbDeviceDescriptor)) {
                vid = BT_LE16(dd->idVendor);
                pid = BT_LE16(dd->idProduct);
                bcd = BT_LE16(dd->bcdDevice);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vid = 0;
        pid = 0;
    }

    if (UsbEnet_TryQueueAddDevice(device, &g_drv.driverObj, vid, pid, bcd)) {
        return;
    }

    if (UsbModeSwitch_TryAddDevice(device, vid, pid)) {
        return;
    }
#if ANYLINK_WIFI_AIC
    if (AicBoot_TryAddDevice(device, vid, pid)) {
        return;
    }
    if (AicWifiUsb_TryAddDevice(device, vid, pid)) {
        return;
    }
#endif
    if (WifiPort_TryAddDevice(device, vid, pid)) {
        return;
    }
    if (UsbTether_TryAddDevice(device, vid, pid)) {
        return;
    }

    ColdState_ResetOnHotplug();

    const int ajKind = AmpJack_ConsumePendingMatch(vid, pid);
    if (ajKind != 0) {
        AmpJack_AddDevice(device, ajKind);
        return;
    }

    bool allowComp = false;
    bool isHidOrXid = false;
    if (HidUsb_HasPendingMatchEx(vid, pid, &allowComp, &isHidOrXid)) {
        if (!IsSafeForHidOrAudio(device, false, allowComp, isHidOrXid)) {
            HidUsb_DiscardPendingMatch(vid, pid);
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            PushDeferredAddReject(device);
            return;
        }
        HidUsb_AddDevice(device);
        return;
    }
    if (ConsumeAudioPendingMatch(vid, pid)) {
        if (!IsSafeForHidOrAudio(device, true, true, false)) {
            InterlockedIncrement(&g_drv.rejectedMsOrStorageCount);
            PushDeferredAddReject(device);
            return;
        }
        UsbAudio_AddDevice(device);
        return;
    }

    // Ruta BT en DISPATCH_LEVEL: SOLO estado atomico O(1). Jamas se acopla,
    // se abren endpoints, se llama a USBD ni se loguea desde el callback.
    // El worker pasivo valida, acopla y completa AddDevice.
    {
        const void* activeDev = BtGetActiveDevice();
        const int action = BtUsbd_ClassifyAddInDpc(
            activeDev != NULL,
            static_cast<uint32_t>(reinterpret_cast<size_t>(activeDev)),
            static_cast<uint32_t>(reinterpret_cast<size_t>(device)),
            InterlockedCompareExchange(&g_drv.resetReenumPending, 0, 0) != 0,
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0,
            g_drv.adapterInfo.hciReady);
        if (action == BT_ADD_DPC_IGNORE) {
            return;
        }
        if (action == BT_ADD_DPC_REJECT) {
            // Dongle activo operativo: el rechazo se completa en el worker.
            PushDeferredAddReject(device);
            return;
        }
        // ENQUEUE (primer acople en frio / re-enumeracion / reemplazo):
        // un unico slot pendiente; si habia otro nodo pendiente se rechaza
        // de forma diferida sin bloquear el callback.
        void* prevPending = reinterpret_cast<void*>(static_cast<size_t>(
            InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_drv.pendingAttachDevice),
                                static_cast<LONG>(reinterpret_cast<size_t>(device)))));
        if (prevPending != NULL && prevPending != device) {
            PushDeferredAddReject(prevPending);
        }
        g_drv.pendingAttachSinceMs = AnyLink_NowMs();
        InterlockedExchange(&g_drv.pendingAttachFromUsbd, 1);
        __lwsync();
        InterlockedExchange(&g_drv.pendingAttachFlag, 1);
    }
}

static bool ColdBootHasInterruptIn(void* devNode, u8 ifNum) {
    if (!g_drv.p_GetEndpointDescriptor) return false;
    const UsbEndpointDescriptor* intr = NULL;
    __try {
        intr = g_drv.p_GetEndpointDescriptor(devNode, static_cast<int>(ifNum),
                                             USB_EP_TYPE_INTERRUPT, USB_DIR_IN);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        intr = NULL;
    }
    return intr != NULL && IsMemoryAddressValid(intr) &&
           intr->bLength >= sizeof(UsbEndpointDescriptor) &&
           intr->bDescriptorType == 5u &&
           (intr->bEndpointAddress & 0x80u) != 0u;
}

__declspec(align(128)) static UsbTrb g_coldCloseTrb;
static volatile LONG g_coldCloseDone = 0;
__declspec(align(128)) static UsbControlTrb g_coldCtrlTrb;
__declspec(align(128)) static u8 g_coldDevDescBuf[32];
static volatile LONG g_coldCtrlPending = 0;
static volatile LONG g_coldCtrlStatus = 0;

static LONG OnColdCloseCompleteCb(void* /*trb*/, LONG /*status*/) {
    InterlockedExchange(&g_coldCloseDone, 1);
    DrainBtUsbdCallsFromDpc();
    return 0;
}

static LONG OnColdCtrlCompleteCb(void* /*trb*/, LONG status) {
    InterlockedExchange(&g_coldCtrlStatus, status);
    InterlockedExchange(&g_coldCtrlPending, 0);
    DrainBtUsbdCallsFromDpc();
    return 0;
}

// Lectura HW EP0 de solo lectura (GET_DESCRIPTOR) en nodos NO reclamados.
// Usa TRB y buffer alineados a 128 B dedicados y cierra EP0 siempre.
static bool ColdBootReadDescriptorEp0(void* devNode, u16 wValue, u8* out, u16 cap,
                                      u8 bmRequestType = 0x80u, u16 wIndex = 0u,
                                      u16* outGot = NULL) {
    if (!devNode || !out || cap < 9u || !g_drv.p_OpenDefaultEndpoint ||
        !g_drv.p_QueueAsyncTransfer) {
        return false;
    }
    if (InterlockedCompareExchange(&g_coldCtrlPending, 0, 0) != 0) {
        return false;
    }

    u32 ep = 0;
    const NTSTATUS st = static_cast<NTSTATUS>(UsbdDpc_OpenDefaultEndpoint(devNode, &ep));
    if (!NT_SUCCESS(st) || ep == 0) {
        return false;
    }

    memset(&g_coldCtrlTrb, 0, sizeof(g_coldCtrlTrb));
    memset(out, 0, cap);
    g_coldCtrlTrb.trb.endpoint      = ep;
    g_coldCtrlTrb.trb.savedEndpoint = ep;
    g_coldCtrlTrb.trb.buffer        = out;
    g_coldCtrlTrb.trb.length        = cap;
    g_coldCtrlTrb.trb.flags         = 1;
    g_coldCtrlTrb.trb.callback      = reinterpret_cast<u32>(OnColdCtrlCompleteCb);
    g_coldCtrlTrb.packet.bmRequestType = bmRequestType;
    g_coldCtrlTrb.packet.bRequest      = 0x06u;
    g_coldCtrlTrb.packet.wValue        = BT_LE16(wValue);
    g_coldCtrlTrb.packet.wIndex        = BT_LE16(wIndex);
    g_coldCtrlTrb.packet.wLength       = BT_LE16(cap);

    InterlockedExchange(&g_coldCtrlStatus, 0);
    InterlockedExchange(&g_coldCtrlPending, 1);
    if (!PostBtUsbdCall(BT_USBD_OP_QUEUE_RAW, devNode, &g_coldCtrlTrb, BT_USBD_TAG_NONE)) {
        InterlockedExchange(&g_coldCtrlPending, 0);
        InterlockedExchange(&g_coldCtrlStatus, static_cast<LONG>(STATUS_UNSUCCESSFUL));
    }

    DWORD elapsed = 0;
    while (InterlockedCompareExchange(&g_coldCtrlPending, 0, 0) != 0 && elapsed < 400u) {
        Sleep(5);
        elapsed += 5u;
    }
    const bool completed = (InterlockedCompareExchange(&g_coldCtrlPending, 0, 0) == 0);
    if (!completed) {
        if (g_drv.p_CancelAsyncTransfer) {
            PostBtUsbdCall(BT_USBD_OP_CANCEL_RAW, devNode, &g_coldCtrlTrb.trb, BT_USBD_TAG_NONE);
        }
        DWORD cancelWait = 0;
        while (InterlockedCompareExchange(&g_coldCtrlPending, 0, 0) != 0 && cancelWait < 200u) {
            Sleep(5);
            cancelWait += 5u;
        }
    }
    if (g_drv.p_CloseDefaultEndpoint) {
        memset(&g_coldCloseTrb, 0, sizeof(g_coldCloseTrb));
        g_coldCloseTrb.endpoint      = ep;
        g_coldCloseTrb.savedEndpoint = ep;
        g_coldCloseTrb.flags         = 1;
        g_coldCloseTrb.callback      = reinterpret_cast<u32>(OnColdCloseCompleteCb);
        InterlockedExchange(&g_coldCloseDone, 0);
        PostBtUsbdCall(BT_USBD_OP_CLOSE_DEFAULT_RAW, devNode, &g_coldCloseTrb, BT_USBD_TAG_NONE);
        DWORD closeWait = 0;
        while (InterlockedCompareExchange(&g_coldCloseDone, 0, 0) == 0 && closeWait < 400u) {
            Sleep(5);
            closeWait += 5u;
        }
    }
    const bool ok = completed && InterlockedCompareExchange(&g_coldCtrlStatus, 0, 0) == 0;
    if (outGot) {
        const u32 got = g_coldCtrlTrb.trb.length;
        *outGot = ok ? static_cast<u16>(got < cap ? got : cap) : 0u;
    }
    return ok;
}

static bool ColdBootReadDeviceDescriptor(void* devNode, UsbDeviceDescriptor& outDd) {
    if (!ColdBootReadDescriptorEp0(devNode, 0x0100u, g_coldDevDescBuf,
                                   static_cast<u16>(sizeof(UsbDeviceDescriptor)))) {
        return false;
    }
    if (g_coldDevDescBuf[0] < sizeof(UsbDeviceDescriptor) || g_coldDevDescBuf[1] != 0x01u) {
        return false;
    }
    memcpy(&outDd, g_coldDevDescBuf, sizeof(UsbDeviceDescriptor));
    return true;
}

// Lectura EP0 de solo lectura para comprobar la interfaz HCI en dispositivos
// cuyo bDeviceClass es 0x00 o compuesto. Usa su propio TRB aislado (nunca
// compite con g_drv.ctrlTrb durante hot-plug).
static bool ColdBootReadConfigDescriptor(void* devNode, u8* out, u16 cap) {
    if (!ColdBootReadDescriptorEp0(devNode, 0x0200u, out, cap)) {
        return false;
    }
    return out[0] >= 9u && out[1] == 0x02u;
}

static bool IsColdBootBtCandidate(void* devNode, const UsbDeviceDescriptor* dd,
                                  u8* outIf, u8* outAlt, u8* outBy) {
    if (outIf) *outIf = 0u;
    if (outAlt) *outAlt = 0u;
    if (outBy) *outBy = static_cast<u8>(BT_DETECT_CLASS);
    if (!devNode || !dd) return false;
    const u16 vid = BT_LE16(dd->idVendor);
    const u16 pid = BT_LE16(dd->idProduct);
    const u16 bcd = BT_LE16(dd->bcdDevice);
    if (vid == 0x045Eu || dd->bDeviceClass == USB_CLASS_MASS_STORAGE ||
        dd->bDeviceClass == 0x09u || dd->bDeviceClass == 0x01u) {
        return false;
    }
    if (UsbEnetLogic_IsAllowedId(vid, pid, bcd)) {
        return false;
    }
    if (HidUsb_IsDevice(devNode) || UsbAudio_IsDevice(devNode) || UsbFilter_IsKnownGamepadVid(vid)) {
        return false;
    }

    const bool directHci = (dd->bDeviceClass == 0xE0u && dd->bDeviceSubClass == 0x01u &&
                            dd->bDeviceProtocol == 0x01u);
    const bool allowOrKnown = HciUsb_IsAllowlistedAdapter(vid, pid);
    // Fase 4: tambien inspeccionar compuestos/vendor (clase 0x00/0xEF/0xFF)
    // aunque su VID:PID no este hardcodeado; solo se aceptan si el config
    // descriptor contiene interfaz HCI estandar 0xE0/01/01 o allowlist.
    const bool compositeCandidate = (dd->bDeviceClass == 0x00u ||
                                     dd->bDeviceClass == 0xEFu ||
                                     dd->bDeviceClass == 0xFFu);
    if (!directHci && !allowOrKnown && !compositeCandidate) {
        return false;
    }

    // Fase 2: inspeccionar el configuration descriptor completo para localizar
    // la interfaz HCI real (clase E0/01/01 o allowlist) y sus endpoints.
    __declspec(align(128)) static u8 cfg[512];
    memset(cfg, 0, sizeof(cfg));
    DongleIniProfile dp;
    const bool hasDp = DongleIni_FindCached(vid, pid, &dp);
    if (ColdBootReadConfigDescriptor(devNode, cfg, sizeof(cfg))) {
        const u16 total = static_cast<u16>(cfg[2] | (static_cast<u16>(cfg[3]) << 8));
        const u16 limit = (total >= 9u && total <= sizeof(cfg)) ? total : static_cast<u16>(sizeof(cfg));
        UsbCombo_NoteConfig(reinterpret_cast<const u8*>(dd), cfg, limit);
        const u8 wantIf = (hasDp && dp.interfaceNumber != 0xFFu) ? dp.interfaceNumber : 0xFFu;
        const u8 wantAlt = (hasDp && dp.altSetting != 0xFFu) ? dp.altSetting : 0xFFu;
        HciUsbIfInfo info;
        if (HciUsb_ParseConfigDescriptor(cfg, limit, vid, pid, wantIf, wantAlt, &info)) {
            if (info.matchedBy == HCI_USB_MATCH_ALLOWLIST &&
                !HciUsb_ValidateAllowlistInterface(info, vid, pid)) {
                return false;
            }
            if (outIf) *outIf = info.interfaceNumber;
            if (outAlt) *outAlt = info.alternateSetting;
            if (outBy) *outBy = hasDp ? static_cast<u8>(BT_DETECT_DONGLEINI)
                : ((info.matchedBy == HCI_USB_MATCH_ALLOWLIST)
                    ? static_cast<u8>(BT_DETECT_ALLOWLIST) : static_cast<u8>(BT_DETECT_CLASS));
            return true;
        }
    }

    // Fallback solo para dispositivos de clase directa HCI sin config readable.
    if (directHci && ColdBootHasInterruptIn(devNode, 0u)) {
        if (outIf) *outIf = 0u;
        if (outAlt) *outAlt = 0u;
        if (outBy) *outBy = static_cast<u8>(BT_DETECT_CLASS);
        return true;
    }
    return false;
}

// Si no reconoce ninguno (NULL), en outHub, outPort y outDepth queda el primer puerto aparcado
// que no contesto, si aun no se reoferto.
static void* FindColdBootBtNodeInHub(void* hubNode, u32 ctrlIdx, int depth,
                                     void*& outHub, u32& outPort, int& outDepth,
                                     UsbDeviceDescriptor& outDd, bool& outHasDd,
                                     bool& outInUnrec) {
    if (!hubNode || !g_drv.p_GetPortDeviceNode || !g_drv.p_GetDeviceDescriptor) {
        return NULL;
    }
    for (u32 port = 0u; port < 8u; ++port) {
        void* devNode = NULL;
        __try {
            devNode = g_drv.p_GetPortDeviceNode(hubNode, port);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            devNode = NULL;
        }
        if (!devNode || !IsMemoryAddressValid(devNode)) {
            continue;
        }
        const UsbDeviceDescriptor* cachedDd = NULL;
        __try {
            cachedDd = g_drv.p_GetDeviceDescriptor(devNode);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            cachedDd = NULL;
        }
        const bool cachedValid = (cachedDd != NULL && IsMemoryAddressValid(cachedDd) &&
                                  cachedDd->bLength >= sizeof(UsbDeviceDescriptor) &&
                                  cachedDd->bDescriptorType == 1u);

        // Recorrer hubs USB (0x09 o listados en UnrecognizedPort) hasta
        // profundidad 3 usando UsbdGetPortDeviceNode(hubNode, port), sin
        // resetear hubs ni tocar dispositivos 0x045E o clase 0x08 (Mass Storage).
        if (depth < 3 && ((cachedValid && cachedDd->bDeviceClass == 0x09u) ||
                          BtColdNodeIsListedHub(devNode))) {
            void* sub = FindColdBootBtNodeInHub(devNode, ctrlIdx, depth + 1,
                                                outHub, outPort, outDepth,
                                                outDd, outHasDd, outInUnrec);
            if (sub != NULL) {
                return sub;
            }
            continue;
        }

        // Verificar propiedad ANTES de abrir EP0: nunca tocar nodos reclamados
        // por drivers ajenos (p. ej. almacenamiento, Wi-Fi, mandos nativos).
        bool parentNull = false, parentIsIfaceDrv = false;
        u32 validChildren = 0u, claimedChildren = 0u;
        const bool ownOk = BtColdInspectNodeOwnership(
            hubNode, devNode, parentNull, parentIsIfaceDrv, validChildren, claimedChildren);
        const bool alreadyManaged = (devNode == BtGetActiveDevice()) ||
                                    HidUsb_IsDevice(devNode) ||
                                    UsbAudio_IsDevice(devNode) ||
                                    UsbEnet_IsDevice(devNode) ||
                                    AmpJack_IsDevice(devNode);
        if (!ownOk || !BtNodeVerify_CanProbeColdEp0(
                parentNull, parentIsIfaceDrv, validChildren, claimedChildren, alreadyManaged)) {
            if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) <= 1 && cachedValid) {
                LogInfo("[BT-COLD] Nodo omitido (driver ajeno/gestionado, EP0 no tocado) c=%u p=%u d=%d ptr=0x%08X",
                        static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port),
                        depth, reinterpret_cast<unsigned>(devNode));
            }
            continue;
        }

        const bool inUnrec = BtColdPortIsUnrecognized(hubNode, port);
        // Si el nodo esta listado por USBD en UnrecognizedPort (EP0 cerrado) y
        // su descriptor cacheado ya lo identifica inequivocamente como dongle BT
        // estandar (0xE0/0x01/0x01) o allowlist (excluyendo siempre 0x045E/0x08/
        // 0x09/0x01/Ethernet/HID), evitar sondeos EP0 redundantes antes de
        // reofertarlo limpiamente via UsbdReportDeviceConnect.
        if (cachedValid && inUnrec) {
            const u16 cVid = BT_LE16(cachedDd->idVendor);
            const u16 cPid = BT_LE16(cachedDd->idProduct);
            const u16 cBcd = BT_LE16(cachedDd->bcdDevice);
            const bool excluded =
                (cVid == 0x045Eu) ||
                (cachedDd->bDeviceClass == USB_CLASS_MASS_STORAGE) ||
                (cachedDd->bDeviceClass == 0x09u) ||
                (cachedDd->bDeviceClass == 0x01u) ||
                UsbFilter_IsAicSemiStorage(cVid, cPid, cachedDd->bDeviceClass) ||
                UsbEnetLogic_IsAllowedId(cVid, cPid, cBcd) ||
                UsbFilter_IsKnownGamepadVid(cVid);
            const bool directHci =
                (cachedDd->bDeviceClass == 0xE0u &&
                 cachedDd->bDeviceSubClass == 0x01u &&
                 cachedDd->bDeviceProtocol == 0x01u);
            const bool allowlisted = HciUsb_IsAllowlistedAdapter(cVid, cPid);
            if (!excluded &&
                BtColdReenumPolicy::ShouldSkipEp0ProbeOnUnrecognized(
                    inUnrec, cachedValid, directHci || allowlisted)) {
                if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) <= 1) {
                    LogInfo("[BT-COLD] Nodo c=%u p=%u d=%d (unrec-cache, EP0 omitido): VID=0x%04X PID=0x%04X cls=0x%02X/%02X/%02X",
                            static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port), depth,
                            static_cast<unsigned>(cVid), static_cast<unsigned>(cPid),
                            static_cast<unsigned>(cachedDd->bDeviceClass),
                            static_cast<unsigned>(cachedDd->bDeviceSubClass),
                            static_cast<unsigned>(cachedDd->bDeviceProtocol));
                }
                InterlockedExchange(&g_drv.matchedVidPid, (static_cast<u32>(cVid) << 16) | cPid);
                g_drv.matchedInterface = 0u;
                g_drv.matchedAltSetting = 0u;
                g_drv.matchedBy = directHci ? static_cast<u8>(BT_DETECT_CLASS)
                                            : static_cast<u8>(BT_DETECT_ALLOWLIST);
                g_drv.matchedIfClass = cachedDd->bDeviceClass;
                g_drv.matchedIfSubClass = cachedDd->bDeviceSubClass;
                g_drv.matchedIfProtocol = cachedDd->bDeviceProtocol;
                outHub     = hubNode;
                outPort    = port;
                outDepth   = depth;
                outDd      = *cachedDd;
                outHasDd   = true;
                outInUnrec = true;
                return devNode;
            }
        }

        // Leer descriptor DEVICE HW real por EP0 (evita cache compartido de
        // UsbdGetDeviceDescriptor que refleja solo el ultimo dispositivo del bus).
        UsbDeviceDescriptor hwDd;
        memset(&hwDd, 0, sizeof(hwDd));
        const bool hwOk = ColdBootReadDeviceDescriptor(devNode, hwDd);
        if (outHub == NULL && g_btColdUnknown.ShouldReoffer(ctrlIdx, depth, port, inUnrec, hwOk)) {
            outHub     = hubNode;
            outPort    = port;
            outDepth   = depth;
        }
        const UsbDeviceDescriptor* dd = hwOk ? &hwDd : (cachedValid ? cachedDd : NULL);
        if (!dd) {
            if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) <= 1)
            LogInfo("[BT-COLD] Nodo sin desc c=%u p=%u d=%d ptr=0x%08X",
                    static_cast<unsigned>(ctrlIdx),
                    static_cast<unsigned>(port),
                    depth,
                    reinterpret_cast<unsigned>(devNode));
            continue;
        }
        const u16 vid = BT_LE16(dd->idVendor);
        const u16 pid = BT_LE16(dd->idProduct);
        const u16 bcd = BT_LE16(dd->bcdDevice);
        if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) <= 1)
        LogInfo("[BT-COLD] Nodo c=%u p=%u d=%d (%s): VID=0x%04X PID=0x%04X cls=0x%02X/%02X/%02X",
                static_cast<unsigned>(ctrlIdx),
                static_cast<unsigned>(port),
                depth,
                hwOk ? "hw-ep0" : "cache",
                static_cast<unsigned>(vid),
                static_cast<unsigned>(pid),
                static_cast<unsigned>(dd->bDeviceClass),
                static_cast<unsigned>(dd->bDeviceSubClass),
                static_cast<unsigned>(dd->bDeviceProtocol));

        if (dd->bDeviceClass == 0x09u && depth < 3) {
            void* sub = FindColdBootBtNodeInHub(devNode, ctrlIdx, depth + 1,
                                                outHub, outPort, outDepth,
                                                outDd, outHasDd, outInUnrec);
            if (sub != NULL) {
                return sub;
            }
            continue;
        }
        if (UsbFilter_IsAicSemiStorage(vid, pid, dd->bDeviceClass)) {
            const u32 sig = (static_cast<u32>(vid) << 16) | pid;
            if (static_cast<u32>(g_drv.aicSemiObsSig) != sig) {
                g_drv.aicSemiObsSig      = static_cast<LONG>(sig);
                g_drv.aicSemiObsVid      = vid;
                g_drv.aicSemiObsPid      = pid;
                g_drv.aicSemiObsDevClass = dd->bDeviceClass;
                InterlockedExchange(&g_drv.aicSemiObsPending, 1);
            }
            continue;
        }
        if (vid == 0x045Eu || dd->bDeviceClass == USB_CLASS_MASS_STORAGE ||
            UsbEnetLogic_IsAllowedId(vid, pid, bcd)) {
            continue;
        }
        u8 coldIf = 0u, coldAlt = 0u, coldBy = static_cast<u8>(BT_DETECT_CLASS);
        if (IsColdBootBtCandidate(devNode, dd, &coldIf, &coldAlt, &coldBy)) {
            InterlockedExchange(&g_drv.matchedVidPid, (static_cast<u32>(vid) << 16) | pid);
            g_drv.matchedInterface = coldIf;
            g_drv.matchedAltSetting = coldAlt;
            g_drv.matchedBy = coldBy;
            g_drv.matchedIfClass = dd->bDeviceClass;
            g_drv.matchedIfSubClass = dd->bDeviceSubClass;
            g_drv.matchedIfProtocol = dd->bDeviceProtocol;
            outHub     = hubNode;
            outPort    = port;
            outDepth   = depth;
            outDd      = *dd;
            outHasDd   = true;
            outInUnrec = inUnrec;
            return devNode;
        }
    }
    return NULL;
}

static void SetDriverLastError(u32 status, const char* fmt, ...) {
    InterlockedExchange(&g_drv.lastBulkOutUsbdStatus, static_cast<LONG>(status));
    if (!fmt) {
        return;
    }
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf(g_drv.lastErrorText, sizeof(g_drv.lastErrorText) - 1, fmt, ap);
        va_end(ap);
        g_drv.lastErrorText[sizeof(g_drv.lastErrorText) - 1] = '\0';
        LeaveCriticalSection(&g_drv.lock);
    }
}

// Diagnostico visible en el Manager/Diagnostico (Fase 0). Se llama solo desde
// el hilo worker o callbacks de attach (nunca desde DPC).
static void SetAdapterDiagStatus(const char* statusText, const char* reasonText) {
    if (!g_drv.lockInit) return;
    EnterCriticalSection(&g_drv.lock);
    if (statusText) {
        _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1, "%s", statusText);
        g_drv.adapterInfo.statusText[sizeof(g_drv.adapterInfo.statusText) - 1] = '\0';
    }
    if (reasonText) {
        _snprintf(g_drv.adapterInfo.reasonText, sizeof(g_drv.adapterInfo.reasonText) - 1, "%s", reasonText);
        g_drv.adapterInfo.reasonText[sizeof(g_drv.adapterInfo.reasonText) - 1] = '\0';
    }
    LeaveCriticalSection(&g_drv.lock);
}


static bool SendHciCommandAndWaitComplete(
    u16 opcode, const u8* params, u8 paramLen,
    u8* outEvt, u16& outEvtLen, DWORD timeoutMs);

static void ResetAclTxQueues();

static u16 ResolveInitDelayMs(u16 vid, u16 pid) {
    DongleIniProfile dp;
    if (DongleIni_FindCached(vid, pid, &dp) && dp.initDelayMs > 0u) return dp.initDelayMs;
    const BtAdapterProfile prof = ResolveBtAdapterProfile(vid, pid);
    if ((prof.quirks & BT_QUIRK_CSR_FAKE_CLONE) != 0u ||
        (vid == 0x0A12u && pid == 0x0001u)) return 900u;
    if ((prof.quirks & BT_QUIRK_NEEDS_FIRMWARE_UPLOAD) != 0u ||
        vid == 0x0BDAu || vid == 0x0A5Cu || vid == 0x2357u || vid == 0x0B05u ||
        vid == 0x2550u || vid == 0x2C4Eu || vid == 0x37ADu || vid == 0x2B89u ||
        vid == 0x8087u || vid == 0x0E8Du || vid == 0x10D7u || vid == 0x33FAu ||
        vid == 0x13D3u || vid == 0x043Eu || vid == 0x04CAu || vid == 0x0489u ||
        vid == 0x35F5u) return 650u;
    return 450u;
}

// Cualquier hot-plug (conexion o desconexion fisica) reinicia la maquina de
// arranque en frio y sus contadores. Se llama desde callbacks USBD (sin I/O).
static void ColdState_ResetOnHotplug() {
    InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_IDLE));
    InterlockedExchange(&g_drv.coldProbeAttempts, 0);
    InterlockedExchange(&g_drv.coldResetCount, 0);
    InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
    // coldDirectAttachPending NO se limpia aqui: se consume al completar el
    // siguiente AttachUsbDeviceInternal (Direct attach validado o AddDevice).
    InterlockedExchange(&g_drv.coldPortKey, 0);
    InterlockedExchange(&g_drv.coldReportTriedKey, 0);
    InterlockedExchange(&g_drv.nextColdProbeMs, 0);
    InterlockedExchange(&g_drv.coldCooldownUntilMs, 0);
    InterlockedExchange(&g_drv.hciRecoverAttempts, 0);
    InterlockedExchange(&g_drv.hciRecoverCooldownUntilMs, 0);
    InterlockedExchange(&g_drv.hciInitRetries, 0);
    g_drv.coldLastResetMs = 0u;
}

static void EnterColdFaultCooldown(u32 ms) {
    const DWORD now = AnyLink_NowMs();
    if (ms < 5000u) ms = 5000u;
    InterlockedExchange(&g_drv.coldCooldownUntilMs, static_cast<LONG>(now + ms));
    InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_FAULT_COOLDOWN));
    InterlockedExchange(&g_drv.hciRecoverCooldownUntilMs, static_cast<LONG>(now + ms));
    InterlockedExchange(&g_drv.hciInitRetries, 0);
    InterlockedExchange(&g_drv.coldBootProbeActive, 0);
    LogInfo("[BT-COLD] Enfriamiento de %u ms tras fallos repetidos; se evitara martillar el dongle.",
            static_cast<unsigned>(ms));
}

// Espera acotada a que una transferencia cancelada termine de verdad.
static bool WaitBtIdle(volatile LONG* a, volatile LONG* b, DWORD limitMs) {
    for (DWORD w = 0u; w < limitMs; w += 10u) {
        if (LfLoad(a) == 0 && LfLoad(b) == 0) return true;
        Sleep(10);
    }
    return LfLoad(a) == 0 && LfLoad(b) == 0;
}

// Deja la recepcion en limpio sin tocarla mientras USBD pueda escribir. Con el
// serializador lo hace el propio DPC de USBD, donde no hay ningun callback a medias;
// con llamadas directas, solo tras confirmar que la entrada paro. false = no se toco
// nada (hay que reintentar).
static bool ResetBtRxSafely() {
    if (LfLoad(&g_btUsbdDpcReady) != 0) {
        bool posted = false;
        return WaitBtUsbdCall(BT_USBD_OP_RESET_RX, BtGetActiveDevice(), NULL,
                              BT_USBD_TAG_NONE, posted) == STATUS_SUCCESS;
    }
    InterlockedExchange(&g_drv.rxQuiesce, 1);
    if (LfLoad(&g_drv.intrArmed) != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.intrTrb, BT_USBD_TAG_NONE);
    }
    if (LfLoad(&g_drv.bulkInArmed) != 0) {
        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.bulkInTrb, BT_USBD_TAG_NONE);
    }
    const bool idle = WaitBtIdle(&g_drv.intrArmed, &g_drv.bulkInArmed, 500u);
    if (idle) BtRx_ResetFromProducer(*g_btRx);
    InterlockedExchange(&g_drv.rxQuiesce, 0);
    return idle;
}

// Solo la usa el worker: el ultimo intento no pudo limpiar la recepcion.
static bool g_btRxResetOwed = false;

static void RecoverHciOnceInner() {
#ifdef _XBOX
    if (!g_drv.device) return;
    InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
    const DWORD now = AnyLink_NowMs();
    const DWORD cdUntil = static_cast<DWORD>(InterlockedCompareExchange(&g_drv.hciRecoverCooldownUntilMs, 0, 0));
    if (cdUntil != 0u && static_cast<LONG>(now - cdUntil) < 0) return;
    if (g_drv.lastRecoverTick != 0u && (now - g_drv.lastRecoverTick) < 1500u) {
        if (g_btRxResetOwed) InterlockedExchange(&g_drv.recoverRequested, 1);
        return;
    }
    g_drv.lastRecoverTick = now;
    g_btRxResetOwed = false;

    const LONG attempt = InterlockedIncrement(&g_drv.hciRecoverAttempts);
    g_drv.hciRecoverLastMs = now;
    if (attempt > 3) {
        // Backoff real: 30 s * ciclos previos, minimo 30 s; no se martillea el
        // dongle ni se desconectan mandos en cada vuelta.
        EnterColdFaultCooldown(30000u * static_cast<u32>(attempt - 3));
        bool keepFwStatus = false;
        if (g_drv.lockInit) {
            EnterCriticalSection(&g_drv.lock);
            keepFwStatus = (strncmp(g_drv.adapterInfo.statusText, "FIRMWARE", 8) == 0);
            g_drv.adapterInfo.hciReady = false;
            LeaveCriticalSection(&g_drv.lock);
        }
        if (!keepFwStatus) {
            SetAdapterDiagStatus("ERROR: HCI recovery failed",
                                 "3 intentos de recuperacion fallidos; cooldown 30 s");
        }
        InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
        InterlockedExchange(&g_drv.adapterChangedForUi, 1);
        LogError("[BT-RECOVER] Limite de 3 intentos alcanzado; cooldown de 30 s.");
        return;
    }

    LogInfo("[BT-RECOVER] Intento %ld/3: reinicio completo de HCI y recarga de firmware si aplica.",
            static_cast<long>(attempt));
    __try {
        // Las salidas pendientes se cancelan y se espera a que terminen. Si alguna no
        // termina, su TRB y su bufer siguen marcados como ocupados y nadie los reutiliza.
        for (u32 i = 0u; i < 2u; ++i) {
            if (LfLoad(&g_drv.bulkOutSlotBusy[i]) != 0) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, GetBulkOutTrb(i), BT_USBD_TAG_NONE);
            }
        }
        if (!WaitBtIdle(&g_drv.bulkOutSlotBusy[0], &g_drv.bulkOutSlotBusy[1], 500u)) {
            LogError("[BT-RECOVER] Una transferencia de salida no termino al cancelarla; su bufer queda apartado.");
        }
        g_drv.btStack.CancelOrDisconnect();
        if (!ResetBtRxSafely()) {
            g_btRxResetOwed = true;
            InterlockedExchange(&g_drv.recoverRequested, 1);
            LogError("[BT-RECOVER] La recepcion USB no se pudo parar; no se toca su memoria y se reintentara.");
            return;
        }
        g_drv.btStack.Reset();
        g_drv.btStack.ResetHidState();
        ResetBtPads();
        ResetAclTxQueues();
        InterlockedExchange(&g_drv.scanning, 0);
        InterlockedExchange(&g_drv.lastInquiryTimedOut, 0);
        InterlockedExchange(&g_drv.bulkOutFailStreak, 0);
        if (g_drv.lockInit) {
            EnterCriticalSection(&g_drv.lock);
            g_drv.adapterInfo.hciReady = false;
            LeaveCriticalSection(&g_drv.lock);
        }
        g_drv.forceDetachDevice = NULL;
        InterlockedExchange(&g_drv.hciInitRetries, 0);
        InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
        // Fase 4: re-ejecuta RunHciInitializationSequence(), que vuelve a
        // seleccionar el modulo, carga firmware + post_reset + version antes READY.
        InterlockedExchange(&g_drv.stage, USB_STAGE_HCI_INIT);
        SetAdapterDiagStatus("INIT: recovery: reloading firmware/HCI",
                             "RecoverHciOnce re-ejecuta BtChipsetOps::load_firmware + post_reset");
        InterlockedExchange(&g_drv.adapterChangedForUi, 1);
        LogInfo("[BT-RECOVER] HCI/stack reiniciados; el worker re-inicializara el controlador y firmware.");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[BT-RECOVER] Excepcion: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
#endif
}

static void RecoverHciOnce() {
    BtColdRecoverScope coldRecoverScope;
    Health_Beat(HT_BT, "recuperacion HCI");
    RecoverHciOnceInner();
}

static volatile LONG g_cold24GhzProbeDone = 0;

struct Cold24Target {
    void* node;
    u16   vid;
    u16   pid;
    u32   ctrlIdx;
    u32   port;
    int   depth;
    bool  wired;   // true: mando HID por cable/dongle PS3; false: dongle 2.4GHz
};

static const int kColdHidMaxTargets = 4;

static void ScanCold24GHzInHub(void* hubNode, u32 ctrlIdx, int depth,
                               Cold24Target outTargets[kColdHidMaxTargets], int& outCount) {
    if (!hubNode || outCount >= kColdHidMaxTargets || !g_drv.p_GetPortDeviceNode ||
        !g_drv.p_GetDeviceDescriptor) return;
    for (u32 port = 0u; port < 8u && outCount < kColdHidMaxTargets; ++port) {
        void* devNode = NULL;
        __try { devNode = g_drv.p_GetPortDeviceNode(hubNode, port); }
        __except (EXCEPTION_EXECUTE_HANDLER) { devNode = NULL; }
        if (!devNode || !IsMemoryAddressValid(devNode)) continue;

        const UsbDeviceDescriptor* dd = NULL;
        __try { dd = g_drv.p_GetDeviceDescriptor(devNode); }
        __except (EXCEPTION_EXECUTE_HANDLER) { dd = NULL; }
        if (!dd || !IsMemoryAddressValid(dd) ||
            dd->bLength < sizeof(UsbDeviceDescriptor) || dd->bDescriptorType != 1u) {
            continue;
        }
        if (dd->bDeviceClass == 0x09u && depth < 3) {
            ScanCold24GHzInHub(devNode, ctrlIdx, depth + 1, outTargets, outCount);
            continue;
        }
        if (dd->bDeviceClass == USB_CLASS_MASS_STORAGE || dd->bDeviceClass == 0x01u ||
            dd->bDeviceClass == 0xE0u) {
            continue;
        }
        const u16 vid = BT_LE16(dd->idVendor);
        const u16 pid = BT_LE16(dd->idProduct);
        const bool is24 = UsbFilter_IsColdBoot24GHzAllowlisted(vid, pid);
        const bool isWired = !is24 && UsbFilter_IsColdBootHidControllerAllowlisted(vid, pid);
        if (!is24 && !isWired) continue;
        // Frenado por bucle (#55): no re-enumerar ni repetir avisos.
        if (HidUsb_IsLoopBlocked(vid, pid)) continue;
        // Nunca resetear un receptor que ya esta reclamado/funcionando.
        if (HidUsb_IsDevice(devNode) || HidUsb_HasActiveVidPid(vid, pid) ||
            UsbAudio_IsDevice(devNode) || devNode == BtGetActiveDevice()) {
            LogInfo("[HID-COLD] %s %04X:%04X (c=%u p=%u d=%d) ya activo; reset omitido.",
                    isWired ? "Mando HID" : "Dongle 2.4GHz",
                    static_cast<unsigned>(vid), static_cast<unsigned>(pid),
                    static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port), depth);
            continue;
        }
        Cold24Target& t = outTargets[outCount++];
        t.node = devNode;
        t.vid = vid;
        t.pid = pid;
        t.ctrlIdx = ctrlIdx;
        t.port = port;
        t.depth = depth;
        t.wired = isWired;
        LogInfo("[HID-COLD] %s en frio detectado (c=%u p=%u d=%d VID=%04X:%04X) -> candidato a re-enumeracion.",
                isWired ? "Mando HID" : "Dongle 2.4GHz",
                static_cast<unsigned>(ctrlIdx), static_cast<unsigned>(port), depth,
                static_cast<unsigned>(vid), static_cast<unsigned>(pid));
    }
}

// Informe de dispositivo (6.0 fase 3): barrido de puertos en el hilo BT. EP0
// solo se abre en nodos sin driver, con la misma comprobacion que el barrido en
// frio; nunca se resetea nada.
static bool DevReportNodeRead(void* node, u8 bmRequestType, u16 wValue, u16 wIndex,
                              u8* buf, u16 len, u16* got) {
    return ColdBootReadDescriptorEp0(node, wValue, buf, len, bmRequestType, wIndex, got);
}

struct DevReportScan {
    DevReportPort ports[kDevReportMaxPorts];
    int   count;
    u16   probeVid;
    u16   probePid;
    void* probeNode;
};

static void DevReportScanHub(void* hubNode, u32 ctrlIdx, int depth, DevReportScan& scan) {
    for (u32 port = 0u; port < 8u && scan.count < kDevReportMaxPorts; ++port) {
        void* node = NULL;
        __try { node = g_drv.p_GetPortDeviceNode(hubNode, port); }
        __except (EXCEPTION_EXECUTE_HANDLER) { node = NULL; }
        DevReportPort& p = scan.ports[scan.count++];
        memset(&p, 0, sizeof(p));
        p.ctrl = static_cast<u8>(ctrlIdx);
        p.port = static_cast<u8>(port);
        p.depth = static_cast<u8>(depth);
        if (!node || !IsMemoryAddressValid(node)) continue;

        const UsbDeviceDescriptor* cached = NULL;
        __try { cached = g_drv.p_GetDeviceDescriptor(node); }
        __except (EXCEPTION_EXECUTE_HANDLER) { cached = NULL; }
        if (cached && (!IsMemoryAddressValid(cached) || cached->bDescriptorType != 1u)) cached = NULL;

        u8 owner = DEVREP_OWNER_NONE;
        if (node == BtGetActiveDevice()) owner = DEVREP_OWNER_BT;
        else if (HidUsb_IsDevice(node)) owner = DEVREP_OWNER_HID;
        else if (UsbAudio_IsDevice(node)) owner = DEVREP_OWNER_AUDIO;
        else if (UsbEnet_IsDevice(node)) owner = DEVREP_OWNER_ETH;
        else if (AmpJack_IsDevice(node)) owner = DEVREP_OWNER_AMPJACK;
        else if (UsbModeSwitch_IsDevice(node) || WifiPort_IsDevice(node) || UsbTether_IsDevice(node)) owner = DEVREP_OWNER_FOREIGN;
#if ANYLINK_WIFI_AIC
        else if (AicBoot_IsDevice(node) || AicWifiUsb_IsDevice(node)) owner = DEVREP_OWNER_FOREIGN;
#endif

        const bool isHub = (cached && cached->bDeviceClass == 0x09u) || BtColdNodeIsListedHub(node);
        if (isHub) {
            owner = DEVREP_OWNER_HUB;
        } else if (owner == DEVREP_OWNER_NONE) {
            bool parentNull = false, parentIsIfaceDrv = false;
            u32 validChildren = 0u, claimedChildren = 0u;
            const bool ownOk = BtColdInspectNodeOwnership(
                hubNode, node, parentNull, parentIsIfaceDrv, validChildren, claimedChildren);
            if (!ownOk || !BtNodeVerify_CanProbeColdEp0(
                    parentNull, parentIsIfaceDrv, validChildren, claimedChildren, false)) {
                owner = DEVREP_OWNER_FOREIGN;
            }
        }
        p.owner = owner;

        UsbDeviceDescriptor hw;
        const bool hwOk = owner == DEVREP_OWNER_NONE && ColdBootReadDeviceDescriptor(node, hw);
        const UsbDeviceDescriptor* dd = hwOk ? &hw : cached;
        if (dd) {
            p.vid = BT_LE16(dd->idVendor);
            p.pid = BT_LE16(dd->idProduct);
            p.devClass = dd->bDeviceClass;
            p.fromCache = hwOk ? 0u : 1u;
        }
        if (owner == DEVREP_OWNER_NONE && dd && !scan.probeNode &&
            p.vid == scan.probeVid && p.pid == scan.probePid &&
            p.devClass != USB_CLASS_MASS_STORAGE) {
            scan.probeNode = node;
        }
        if (isHub && depth < 3) DevReportScanHub(node, ctrlIdx, depth + 1, scan);
    }
}

static void ServiceDeviceReportScan() {
    u16 vid = 0u;
    u16 pid = 0u;
    if (!DevReport_WantsPortScan(vid, pid)) return;
    static DevReportScan scan;
    memset(&scan, 0, sizeof(scan));
    scan.probeVid = vid;
    scan.probePid = pid;
    bool scanned = false;
    if (g_drv.p_GetRootHubDeviceNode && g_drv.p_GetPortDeviceNode && g_drv.p_GetDeviceDescriptor) {
        if (UsbCold_IsBlocked(USB_COLD_OWNER_BT)) return; // reintentar en la vuelta siguiente
        UsbColdOwnerHold coldHold(USB_COLD_OWNER_BT);
        if (!coldHold.AcquireWait(200u)) return;
        void* seenRoots[4];
        int seenCount = 0;
        for (u32 c = 0u; c < 4u; ++c) {
            void* rh = NULL;
            __try { rh = g_drv.p_GetRootHubDeviceNode(c); }
            __except (EXCEPTION_EXECUTE_HANDLER) { rh = NULL; }
            if (!rh || !IsMemoryAddressValid(rh)) continue;
            bool dup = false;
            for (int r = 0; r < seenCount; ++r) {
                if (seenRoots[r] == rh) { dup = true; break; }
            }
            if (dup) continue;
            if (seenCount < 4) seenRoots[seenCount++] = rh;
            DevReportScanHub(rh, c, 0, scan);
        }
        if (scan.probeNode && (vid != 0u || pid != 0u)) {
            DevReport_ReadUsbDescriptors(DevReportNodeRead, scan.probeNode);
        }
        coldHold.Release();
        scanned = true;
    }
    DevReport_DescriptorsDone();
    DevReport_PortScanDone(scan.ports, scanned ? scan.count : 0);
}

static void ProbeAndResetColdBoot24GHzDonglesOnce() {
    if (InterlockedCompareExchange(&g_cold24GhzProbeDone, 0, 0) != 0) return;
    if (!HidUsb_IsEnabled() || !g_drv.p_GetRootHubDeviceNode || !g_drv.p_ResetDevice) {
        InterlockedExchange(&g_cold24GhzProbeDone, 1);
        return;
    }
    if (ColdVoiceHooksDeferPending() || UsbCold_IsBlocked(USB_COLD_OWNER_BT)) return;

    UsbColdOwnerHold coldHold(USB_COLD_OWNER_BT);
    if (!coldHold.AcquireWait(500u)) return;

    InterlockedExchange(&g_cold24GhzProbeDone, 1);
    Cold24Target targets[kColdHidMaxTargets];
    memset(targets, 0, sizeof(targets));
    int count = 0;
    void* seenRoots[4];
    int seenCount = 0;
    for (u32 c = 0u; c < 4u && count < kColdHidMaxTargets; ++c) {
        void* rh = NULL;
        __try { rh = g_drv.p_GetRootHubDeviceNode(c); }
        __except (EXCEPTION_EXECUTE_HANDLER) { rh = NULL; }
        if (!rh || !IsMemoryAddressValid(rh)) continue;
        bool dup = false;
        for (int r = 0; r < seenCount; ++r) {
            if (seenRoots[r] == rh) { dup = true; break; }
        }
        if (dup) continue;
        if (seenCount < 4) seenRoots[seenCount++] = rh;
        ScanCold24GHzInHub(rh, c, 0, targets, count);
    }
    for (int i = 0; i < count; ++i) {
        const Cold24Target& t = targets[i];
        if (t.node != NULL && !HidUsb_IsDevice(t.node) && !HidUsb_HasActiveVidPid(t.vid, t.pid)) {
            const bool ok = ResetDeviceSerialized(t.node);
            LogInfo("[HID-COLD] Reset %s VID=0x%04X PID=0x%04X (c=%u p=%u d=%d) -> ok=%d",
                    t.wired ? "mando HID" : "dongle 2.4GHz",
                    static_cast<unsigned>(t.vid), static_cast<unsigned>(t.pid),
                    static_cast<unsigned>(t.ctrlIdx), static_cast<unsigned>(t.port), t.depth,
                    ok ? 1 : 0);
            if (ok) {
                coldHold.MarkReset();
                Sleep(300u);
            }
        }
    }
    coldHold.Release();
}

// Antes de reiniciar o reconfigurar un adaptador doble: su Wi-Fi suelta los
// endpoints y espera a que el Bluetooth vuelva (usb_combo_hold.h). En los demas no
// hace nada. No llamar con el turno del EP0 cogido: el Wi-Fi lo necesita para cerrar.
static void HoldComboWifi(u16 vid, u16 pid) {
    const LONG key = UsbCombo_Key(vid, pid);
    const u32 t0 = AnyLink_NowMs();
    if (!UsbComboHold_Begin(g_usbComboHold, key, t0)) return;
    LogInfo("[BT-RECOVER] %04X:%04X tambien lleva el Wi-Fi: se para antes de reiniciarlo.",
            static_cast<unsigned>(vid), static_cast<unsigned>(pid));
    while (UsbComboHold_WifiOpen(g_usbComboHold, key) && AnyLink_NowMs() - t0 < USB_COMBO_CLOSE_MS &&
           InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
        Sleep(10);
    }
    LogInfo("[BT-RECOVER] Wi-Fi %s en %u ms.",
            UsbComboHold_WifiOpen(g_usbComboHold, key) ? "sin cerrar" : "cerrado",
            static_cast<unsigned>(AnyLink_NowMs() - t0));
}

// Reset USB del adaptador Bluetooth con el turno cogido; el bucle sigue con el nodo nuevo.
// Devuelve lo que se espera antes de cerrar el viejo; hold.didReset dice si llego a hacerse.
static DWORD ResetBtNodeAndWait(void* node, UsbColdOwnerHold& hold) {
    HoldComboWifi(g_drv.adapterInfo.vendorId, g_drv.adapterInfo.productId);
    g_drv.forceDetachDevice = node;
    InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
    InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_SURGICAL_RESET));
    InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
    if (IsVerifiedBtResetNode(node) && ResetDeviceSerialized(node)) hold.MarkReset();
    else InterlockedExchange(&g_drv.coldDirectAttachPending, 1);
    const DWORD delay = hold.didReset ? 2500u : BT_RECOVER_NO_RESET_RECHECK_MS;
    g_drv.forceDetachAtMs = AnyLink_NowMs() + delay;
    return delay;
}

// Reset USB de un nodo que no es el adaptador Bluetooth. ResetDeviceSerialized
// deja resetReenumPending a 1 y solo lo limpia un acople Bluetooth: sin esto,
// USB Ethernet se quedaria esperando y un dongle activo pareceria a medias.
static bool ResetForeignNodeSerialized(void* node) {
    if (InterlockedCompareExchange(&g_drv.resetReenumPending, 0, 0) != 0) return false;
    const bool ok = ResetDeviceSerialized(node);
    InterlockedExchange(&g_drv.resetReenumPending, 0);
    return ok;
}

// Nodo reclamado para leer su producto que no era un adaptador: el reset hace
// que USBD lo vuelva a ofrecer y, ya bloqueado para AnyLink, lo tome la consola.
static void ServiceModeSwitchGiveBack() {
    void* node = UsbModeSwitch_TakeGiveBack();
    if (!node || !UsbModeSwitch_IsDevice(node)) return;
    const bool ok = ResetForeignNodeSerialized(node);
    LogInfo("[WIFI-USB] Unidad devuelta a la consola (reset USB ok=%d)%s", ok ? 1 : 0,
            ok ? "." : ": desenchufala y vuelve a enchufarla.");
}

#if ANYLINK_WIFI_AIC
// ROM del AIC8800D80 ya conectada antes de cargar el plugin: un reset USB hace
// que USBD la vuelva a ofrecer. Misma cautela que en el cambio de modo: solo si
// no hay duda de cual es y nadie lo ha reclamado.
static void ReofferColdAicRom(void* node, const MswColdView& view, u16 vid, u16 pid, UsbColdOwnerHold& hold) {
    if (AicBoot_IsDevice(node)) return;
    if (!view.sure || view.owned != 0u) {
        LogInfo("[BT-AIC] %04X:%04X ya estaba conectado y no se puede reiniciar sin arriesgar otro dispositivo: "
                "desenchufalo y vuelve a enchufarlo.", static_cast<unsigned>(vid), static_cast<unsigned>(pid));
        return;
    }
    const bool ok = ResetForeignNodeSerialized(node);
    LogInfo("[BT-AIC] Reenumerando %04X:%04X para cargarle el firmware -> ok=%d.",
            static_cast<unsigned>(vid), static_cast<unsigned>(pid), ok ? 1 : 0);
    if (ok) hold.MarkReset();
}

// Estado de la carga en el Manager mientras no haya un adaptador Bluetooth
// acoplado (si lo hay, manda el suyo).
static void ServiceAicBootStatus() {
    static u32 lastCheckMs = 0u;
    static u32 lastSeq = 0u;
    static u32 doneSeq = 0u;    // carga que ya acabo en un adaptador acoplado
    static u32 lostSeq = 0u;
    const u32 now = AnyLink_NowMs();
    if (now - lastCheckMs < 500u || !g_drv.lockInit) return;
    lastCheckMs = now;
    AicBootStatus st;
    AicBoot_GetStatus(&st);
    if (st.seq == 0u) return;
    if (BtGetActiveDevice() != NULL) {
        if (st.state == AIC_BOOT_STARTED) doneSeq = st.seq;
        lastSeq = st.seq;
        return;
    }
    if (st.seq == doneSeq) return;
    if (st.state == AIC_BOOT_STARTED && now - st.sinceMs > 15000u) {
        st.state = AIC_BOOT_FAILED;
        _snprintf(st.reason, sizeof(st.reason) - 1u, "firmware arrancado, pero no aparecio el Bluetooth");
        if (lostSeq != st.seq) {
            lostSeq = st.seq;
            LogError("[BT-AIC] El firmware arranco pero no ha aparecido ningun adaptador Bluetooth en 15 s.");
        }
    }
    char text[96];
    Aic_FormatStatus(st, text, sizeof(text));
    const bool fresh = st.seq != lastSeq;
    lastSeq = st.seq;
    EnterCriticalSection(&g_drv.lock);
    BtAdapterInfo& info = g_drv.adapterInfo;
    const bool ours = strcmp(info.chipsetFamily, "AIC8800D80 ROM") == 0;
    const bool write = st.state == AIC_BOOT_IDLE ? ours : (fresh || strcmp(info.statusText, text) != 0);
    if (write) {
        const bool idle = st.state == AIC_BOOT_IDLE;
        info.vendorId = idle ? 0u : st.vid;
        info.productId = idle ? 0u : st.pid;
        info.hciReady = false;
        info.firmwareState = static_cast<u8>(
            st.state == AIC_BOOT_MISSING ? BT_FW_MISSING :
            (st.state == AIC_BOOT_CORRUPT || st.state == AIC_BOOT_FAILED) ? BT_FW_FAILED : BT_FW_NOT_ATTEMPTED);
        _snprintf(info.chipsetFamily, sizeof(info.chipsetFamily) - 1u, "%s", idle ? "" : "AIC8800D80 ROM");
        _snprintf(info.firmwareFile, sizeof(info.firmwareFile) - 1u, "%s", st.file);
        _snprintf(info.statusText, sizeof(info.statusText) - 1u, "%s", text);
        _snprintf(info.reasonText, sizeof(info.reasonText) - 1u, "%s", st.reason);
    }
    LeaveCriticalSection(&g_drv.lock);
    if (fresh && st.state == AIC_BOOT_MISSING) ShowConsoleNotification(LT(LT_BT_FIRMWARE_MISSING));
}
#endif

// Adaptador solo Wi-Fi ya conectado antes de cargar el plugin: el mismo reset y
// la misma cautela que con la ROM del AIC. A los combos ya los reinicia el
// arranque en frio del Bluetooth.
static void ReofferColdWifi(void* node, const MswColdView& view, u16 vid, u16 pid, UsbColdOwnerHold& hold) {
    if (WifiPort_IsDevice(node)) return;
    if (view.owned != 0u || view.parts > 1u) return;
    if (!view.sure) {
        LogInfo("[WIFI-USB] %04X:%04X ya estaba conectado y no se puede reiniciar sin arriesgar otro dispositivo: "
                "desenchufalo y vuelve a enchufarlo.", static_cast<unsigned>(vid), static_cast<unsigned>(pid));
        return;
    }
    const bool ok = ResetForeignNodeSerialized(node);
    LogInfo("[WIFI-USB] Reenumerando %04X:%04X para usar su Wi-Fi -> ok=%d.",
            static_cast<unsigned>(vid), static_cast<unsigned>(pid), ok ? 1 : 0);
    if (ok) hold.MarkReset();
}

static volatile LONG g_coldModeSwitchDone = 0;
static void* DevNodeAt(void* hub, u32 port);
static bool DevNodeIsHub(void* node, u8* outClass);

// Adaptador en modo almacenamiento ya montado por la consola antes de cargar el
// plugin. Una sola pasada por arranque y sin abrir EP0. USBD guarda un unico
// descriptor por controlador, el del ultimo que enumero (Msw_LastDevice); solo se
// reenumera si ademas lo tiene el driver de almacenamiento (Msw_CanColdReset).
static void ProbeColdModeSwitchOnce() {
    if (InterlockedCompareExchange(&g_coldModeSwitchDone, 0, 0) != 0) return;
    const int mode = UsbModeSwitch_GetMode();
    if (mode == USB_MSW_UNSET) return; // config.ini aun sin leer
    const bool wifi = WifiThread_WantsDriver();
    if ((mode == USB_MSW_OFF && !wifi) || !g_drv.p_GetRootHubDeviceNode || !g_drv.p_GetPortDeviceNode ||
        !g_drv.p_GetDeviceDescriptor || !g_drv.p_ResetDevice || !UsbdDpc_IsSerialized()) {
        InterlockedExchange(&g_coldModeSwitchDone, 1);
        return;
    }
    if (ColdVoiceHooksDeferPending() || UsbCold_IsBlocked(USB_COLD_OWNER_BT)) return;
    if (InterlockedCompareExchange(&g_drv.resetReenumPending, 0, 0) != 0) return;
    UsbColdOwnerHold coldHold(USB_COLD_OWNER_BT);
    if (!coldHold.AcquireWait(500u)) return;
    InterlockedExchange(&g_coldModeSwitchDone, 1);

    void* seenRoots[4];
    int seenCount = 0;
    for (u32 c = 0u; c < 4u; ++c) {
        __try {
            void* rh = g_drv.p_GetRootHubDeviceNode(c);
            if (!rh || !IsMemoryAddressValid(rh)) continue;
            bool dup = false;
            for (int r = 0; r < seenCount; ++r) {
                if (seenRoots[r] == rh) { dup = true; break; }
            }
            if (dup) continue;
            seenRoots[seenCount++] = rh;

            // La raiz no dice su indice; lo dicen sus hijos.
            void* first = NULL;
            for (u32 port = 0u; port < 8u && !first; ++port) first = DevNodeAt(rh, port);
            if (!first) continue;
            const u32 root = static_cast<const BtUsbdDeviceNode17559*>(first)->parentNodeIndex;
            const u8* pool = static_cast<const u8*>(rh) - root * 16u;
            MswColdView view;
            if (root >= MSW_POOL_NODES || !IsMemoryAddressValid(pool) ||
                !IsMemoryAddressValid(pool + MSW_POOL_NODES * 16u - 1u) ||
                !Msw_LastDevice(pool, static_cast<u8>(root), &view)) continue;
            void* node = const_cast<u8*>(pool + view.node * 16u);
            const UsbDeviceDescriptor* dd = g_drv.p_GetDeviceDescriptor(node);
            if (!dd || !IsMemoryAddressValid(dd) || dd->bLength < sizeof(UsbDeviceDescriptor) ||
                dd->bDescriptorType != 1u) {
                continue;
            }
            const u16 vid = BT_LE16(dd->idVendor);
            const u16 pid = BT_LE16(dd->idProduct);
            if (wifi && WifiPort_Handles(vid, pid)) {
                ReofferColdWifi(node, view, vid, pid, coldHold);
                continue;
            }
            if (mode == USB_MSW_OFF) continue;
#if ANYLINK_WIFI_AIC
            if (Aic_IsBootRom(vid, pid)) {
                ReofferColdAicRom(node, view, vid, pid, coldHold);
                continue;
            }
#endif
            const WifiDevice* known = Wifi_FindDevice(vid, pid);
            if (!known || (known->flags & WIFI_F_STORAGE) == 0) continue;
            if (!wifi && Msw_NeedsWifi(vid, pid)) continue;
            // ID generico: con el ajuste por defecto es una memoria cualquiera.
            if ((known->flags & WIFI_F_AMBIGUOUS_ID) != 0 && mode != USB_MSW_AMBIGUOUS) continue;
            if (UsbModeSwitch_IsDevice(node)) continue; // ya reclamado al enumerar
            const u32 driverClass = ColdDriverClass(view.driver);
            const bool allowed = Msw_CanColdReset(mode, vid, pid, view, driverClass);
            LogInfo("[WIFI-USB] %04X:%04X ya estaba conectado en modo almacenamiento (c=%u nodo=%u partes=%u "
                    "duenos=%u clase=%08X seguro=%d).",
                    static_cast<unsigned>(vid), static_cast<unsigned>(pid), static_cast<unsigned>(c),
                    static_cast<unsigned>(view.node), static_cast<unsigned>(view.parts),
                    static_cast<unsigned>(view.owned), static_cast<unsigned>(driverClass), view.sure ? 1 : 0);
            if (!allowed) {
                LogInfo("[WIFI-USB] No se puede cambiar de modo sin arriesgar otra unidad USB: desenchufa el "
                        "adaptador y vuelve a enchufarlo con la consola encendida.");
                continue;
            }
            const bool ok = ResetForeignNodeSerialized(node);
            LogInfo("[WIFI-USB] Reenumerando %04X:%04X para reclamarlo -> ok=%d.",
                    static_cast<unsigned>(vid), static_cast<unsigned>(pid), ok ? 1 : 0);
            if (ok) coldHold.MarkReset();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    coldHold.Release();
}

static volatile LONG g_coldParkedDone = 0;

// Ni AnyLink ni otro driver tienen este nodo ni ninguna de sus interfaces. No toca el aparato.
static bool IsColdNodeFree(void* hub, void* node, bool parked) {
    if (HidUsb_IsDevice(node) || UsbAudio_IsDevice(node) || UsbEnet_IsDevice(node) || AmpJack_IsDevice(node) ||
        UsbModeSwitch_IsDevice(node) || WifiPort_IsDevice(node) || UsbTether_IsDevice(node) ||
        node == BtGetActiveDevice()) return false;
#if ANYLINK_WIFI_AIC
    if (AicBoot_IsDevice(node) || AicWifiUsb_IsDevice(node)) return false;
#endif
    bool parentNull = false, parentIsIfaceDrv = false;
    u32 children = 0u, claimed = 0u;
    if (!BtColdInspectNodeOwnership(hub, node, parentNull, parentIsIfaceDrv, children, claimed)) return false;
    const bool noChildren = static_cast<const BtUsbdDeviceNode17559*>(node)->firstChildNodeIndex == 0xFFu;
    return BtNodeVerify_CanProbeColdEp0(parentNull, parentIsIfaceDrv, children, claimed, false) ||
           BtNodeVerify_IsParkedUnclaimed(parked, parentIsIfaceDrv, noChildren, claimed);
}

// Audio USB o mando de Xbox original que AnyLink aceptaria. Se lee del propio aparato: la
// identidad que guarda USBD puede ser de otro (#73). Solo con IsColdNodeFree.
static bool IsColdWantedNode(void* node) {
    UsbDeviceDescriptor dd;
    if (!ColdBootReadDeviceDescriptor(node, dd)) return false;
    __declspec(align(128)) static u8 cfg[512];
    memset(cfg, 0, sizeof(cfg));
    if (!ColdBootReadConfigDescriptor(node, cfg, sizeof(cfg))) return false;
    const u32 total = static_cast<u32>(cfg[2]) | (static_cast<u32>(cfg[3]) << 8);
    const u32 len = total < sizeof(cfg) ? total : sizeof(cfg);
    if (HidUsb_IsEnabled() && UsbCfgWalk::Has(cfg, len, 0x58u, 0x42u, 0x00u)) return true;
    if (!UsbAudio_IsEnabled() || !UsbCfgWalk::IsColdAudio(cfg, len)) return false;
    u32 off = 0u;
    for (const u8* d = UsbCfgWalk::Next(cfg, len, off); d; d = UsbCfgWalk::Next(cfg, len, off)) {
        if (UsbAudio_MatchInterface(d, &dd)) {
            LogInfo("[USB-AUDIO] %04X:%04X ya estaba conectado al encender y nadie lo usa.",
                    static_cast<unsigned>(BT_LE16(dd.idVendor)), static_cast<unsigned>(BT_LE16(dd.idProduct)));
            return true;
        }
    }
    return false;
}

static void ReofferColdPortsInHub(void* hub, u32 ctrl, int depth, UsbColdOwnerHold& hold) {
    for (u32 port = 0u; port < 8u; ++port) {
        if (InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) return;
        void* node = DevNodeAt(hub, port);
        if (!node) continue;
        const bool parked = BtColdPortIsUnrecognized(hub, port);
        u8 cls = 0u;
        const bool nodeFree = IsColdNodeFree(hub, node, parked);
        // Aparcado y libre: la clase guardada puede ser de otro aparato (#73) y no vale como hub.
        const bool isHub = DevNodeIsHub(node, &cls) && (!parked || !nodeFree || BtColdNodeIsListedHub(node));
        const BtColdPortAction action = BtNodeVerify_ColdPortAction(
            parked, isHub, nodeFree, !g_btColdUnknown.ShouldReoffer(ctrl, depth, port, true, false),
            nodeFree && !parked && !isHub && IsColdWantedNode(node));
        if (action == BT_COLD_PORT_DESCEND) {
            if (depth < 3) ReofferColdPortsInHub(node, ctrl, depth + 1, hold);
            continue;
        }
        if (action == BT_COLD_PORT_SKIP) {
            if (parked && !nodeFree) {
                LogInfo("[USB-COLD] c=%u p=%u d=%d ya tiene driver: no se vuelve a ofrecer.",
                        static_cast<unsigned>(ctrl), static_cast<unsigned>(port), depth);
            }
            continue;
        }
        g_btColdUnknown.MarkTried(ctrl, depth, port);
        const bool ok = parked ? ReportDeviceConnectSerialized(hub, port) : ResetForeignNodeSerialized(node);
        LogInfo("[USB-COLD] Aparato enchufado antes de encender y sin usar (c=%u p=%u d=%d): %s, ok=%d.",
                static_cast<unsigned>(ctrl), static_cast<unsigned>(port), depth,
                parked ? "se vuelve a ofrecer" : "reset USB", ok ? 1 : 0);
        if (ok) {
            hold.MarkReset();
            Sleep(300u);
        }
    }
}

// Lo que ya estaba enchufado al cargar el plugin y nadie reclamo: USBD no lo vuelve a ofrecer y no
// funcionaba hasta reconectarlo (audio del #38, receptor del #61, mando del #64). Una pasada por
// arranque, cuando el Bluetooth ya esta listo o ha tenido tiempo de buscarse.
static void ReofferColdPortsOnce() {
    static u32 since = 0u;
    if (InterlockedCompareExchange(&g_coldParkedDone, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_cold24GhzProbeDone, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_coldModeSwitchDone, 0, 0) == 0) return;
    if (!g_drv.p_GetRootHubDeviceNode || !g_drv.p_GetPortDeviceNode || !g_drv.p_GetDeviceDescriptor ||
        !g_drv.p_ResetDevice || !UsbdDpc_IsSerialized()) {
        InterlockedExchange(&g_coldParkedDone, 1);
        return;
    }
    const u32 now = AnyLink_NowMs();
    if (since == 0u) since = now ? now : 1u;
    const LONG stage = InterlockedCompareExchange(&g_drv.stage, 0, 0);
    if (stage != USB_STAGE_READY && (now - since < 15000u || (stage != USB_STAGE_NONE && stage != USB_STAGE_ERROR))) return;
    if (ColdVoiceHooksDeferPending() || UsbCold_IsBlocked(USB_COLD_OWNER_BT) || g_drv.forceDetachDevice != NULL ||
        InterlockedCompareExchange(&g_drv.resetReenumPending, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) return;
    UsbColdOwnerHold hold(USB_COLD_OWNER_BT);
    if (!hold.AcquireWait(500u)) return;
    InterlockedExchange(&g_coldParkedDone, 1);
    void* seen[4];
    int count = 0;
    for (u32 c = 0u; c < 4u; ++c) {
        void* root = DevNodeAt(NULL, c);
        bool dup = root == NULL;
        for (int i = 0; i < count && !dup; ++i) dup = seen[i] == root;
        if (dup) continue;
        seen[count++] = root;
        ReofferColdPortsInHub(root, c, 0, hold);
    }
    hold.Release();
}

// Espera, acoplando aqui mismo lo que AddDevice haya encolado (DPC O(1)), a que llegue un
// adaptador nuevo. Devuelve lo esperado en ms.
static __declspec(noinline) uint32_t WaitColdAddDevice(uint32_t genBefore, uint32_t waitLimit) {
    uint32_t waited = 0u;
    while (waited < waitLimit && InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
        DrainDeferredAddRejects();
        if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) {
            ServicePendingBtAddDevice();
        }
        const uint32_t genNow = static_cast<uint32_t>(BtCurrentAttachGen());
        if (BtRecover_ReenumDetected(genBefore, genNow) && BtGetActiveDevice() != NULL) break;
        Sleep(BT_RECOVER_REENUM_POLL_MS);
        waited += BT_RECOVER_REENUM_POLL_MS;
    }
    return waited;
}

// Ningun nodo se reconocio, pero hay un puerto aparcado que no contesta: se reoferta para que
// USBD lo enumere de nuevo y decida el filtro del driver. Sin reset ni ciclos de recuperacion.
static bool ReofferUnknownColdPort(void* hub, u32 ctrl, u32 port, int depth) {
    if (hub == NULL) return false;
    g_btColdUnknown.MarkTried(ctrl, depth, port);
    const uint32_t gen = static_cast<uint32_t>(BtCurrentAttachGen());
    const bool ok = ReportDeviceConnectSerialized(hub, port);
    if (ok) WaitColdAddDevice(gen, BT_RECOVER_REENUM_WAIT_MS);
    const bool attached = BtGetActiveDevice() != NULL;
    LogInfo("[BT-COLD] Puerto sin identificar (c=%u, p=%u, d=%d): EP0 no contesta; reofertado una vez, ok=%d, "
            "adaptador=%d.", static_cast<unsigned>(ctrl), static_cast<unsigned>(port), depth, ok ? 1 : 0,
            attached ? 1 : 0);
    if (attached) InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
    return attached;
}

static bool ProbeAndAttachColdBootDongleInner() {
    if (BtGetActiveDevice() != NULL) {
        InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
        return true;
    }
    if (ColdVoiceHooksDeferPending()) {
        return false;
    }
    if (InterlockedCompareExchange(&g_drv.coldBootProbeActive, 1, 0) != 0) {
        return false;
    }
    if (!g_drv.p_GetRootHubDeviceNode || !g_drv.p_GetPortDeviceNode || !g_drv.p_GetDeviceDescriptor) {
        InterlockedExchange(&g_drv.coldBootProbeActive, 0);
        return false;
    }

    BtColdLogUnrecognizedTableOnce();

    void* btNode = NULL;
    void* foundHub = NULL;
    u32 foundCtrl = 0u;
    u32 foundPort = 0u;
    int foundDepth = 0;
    UsbDeviceDescriptor nodeDd;
    memset(&nodeDd, 0, sizeof(nodeDd));
    bool hasNodeDd = false;
    bool foundInUnrec = false;
    bool unknownHub = false;    // foundCtrl ya es el del puerto sin identificar

    void* seenRoots[4];
    int seenRootCount = 0;
    for (u32 ctrlIdx = 0u; ctrlIdx < 4u; ++ctrlIdx) {
        void* rootHub = NULL;
        __try {
            rootHub = g_drv.p_GetRootHubDeviceNode(ctrlIdx);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            rootHub = NULL;
        }
        if (!rootHub || !IsMemoryAddressValid(rootHub)) {
            if (ctrlIdx < 2u && InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) <= 1) {
                LogInfo("[BT-COLD] RootHub c=%u -> 0x00000000", static_cast<unsigned>(ctrlIdx));
            }
            continue;
        }
        bool dupRoot = false;
        for (int r = 0; r < seenRootCount; ++r) {
            if (seenRoots[r] == rootHub) { dupRoot = true; break; }
        }
        if (dupRoot) continue;
        if (seenRootCount < 4) seenRoots[seenRootCount++] = rootHub;
        if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) <= 1) {
            LogInfo("[BT-COLD] RootHub c=%u -> 0x%08X",
                    static_cast<unsigned>(ctrlIdx), reinterpret_cast<unsigned>(rootHub));
        }
        btNode = FindColdBootBtNodeInHub(rootHub, ctrlIdx, 0, foundHub, foundPort, foundDepth,
                                         nodeDd, hasNodeDd, foundInUnrec);
        if (foundHub != NULL && !unknownHub) {
            unknownHub = btNode == NULL;
            foundCtrl = ctrlIdx;
        }
        if (btNode != NULL) {
            foundCtrl = ctrlIdx;
            break;
        }
    }

    if (!btNode) {
        const bool attached = ReofferUnknownColdPort(foundHub, foundCtrl, foundPort, foundDepth);
        InterlockedExchange(&g_drv.coldBootProbeActive, 0);
        return attached;
    }

    u16 nodeVid = hasNodeDd ? BT_LE16(nodeDd.idVendor) : 0u;
    u16 nodePid = hasNodeDd ? BT_LE16(nodeDd.idProduct) : 0u;
    if (!hasNodeDd) {
        __try {
            const UsbDeviceDescriptor* ndd = g_drv.p_GetDeviceDescriptor(btNode);
            if (ndd && IsMemoryAddressValid(ndd) && ndd->bLength >= sizeof(UsbDeviceDescriptor)) {
                nodeDd = *ndd;
                hasNodeDd = true;
                nodeVid = BT_LE16(ndd->idVendor);
                nodePid = BT_LE16(ndd->idProduct);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            nodeVid = 0u; nodePid = 0u;
        }
    }

    LogInfo("[BT-COLD] BT dongle found at (c=%u, p=%u, d=%d, inUnrec=%d) VID=%04X:%04X.",
            static_cast<unsigned>(foundCtrl), static_cast<unsigned>(foundPort),
            foundDepth, foundInUnrec ? 1 : 0,
            static_cast<unsigned>(nodeVid), static_cast<unsigned>(nodePid));

    const u32 portKey = (foundCtrl << 16) | (foundPort << 8) | static_cast<u32>(foundDepth & 0xFF);
    if (static_cast<u32>(InterlockedCompareExchange(&g_drv.coldPortKey, 0, 0)) != portKey) {
        InterlockedExchange(&g_drv.coldPortKey, static_cast<LONG>(portKey));
        InterlockedExchange(&g_drv.coldReportTriedKey, 0);
        InterlockedExchange(&g_drv.coldResetCount, 0);
        InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
        g_drv.coldLastResetMs = 0u;
    }
    if (foundDepth == 0) {
        g_drv.coldCtrl = static_cast<u8>(foundCtrl);
        g_drv.coldPort = static_cast<u8>(foundPort);
        InterlockedExchange(&g_drv.coldPortValid, 1);
    }

    const u16 initDelayMs = ResolveInitDelayMs(nodeVid, nodePid);

    // Step 1a (preferido en UnrecognizedPort): reofertar el puerto verificado
    // via UsbdReportDeviceConnect(hub, port) en el DPC de USBD SIN emitir
    // UsbdResetDevice ni consumir ciclos de recuperacion (evita bloquear MCUs
    // Realtek en reinicios en caliente y preserva 3/3 ciclos si hacen falta).
    const bool directOnly =
        (InterlockedCompareExchange(&g_drv.coldDirectAttachPending, 0, 0) != 0);
    const bool reportAlreadyTried =
        (static_cast<u32>(InterlockedCompareExchange(&g_drv.coldReportTriedKey, 0, 0)) == portKey);
    const int coldOp = BtColdReenumPolicy::ChooseColdReenumOp(
        foundInUnrec, ResolveBtReportDeviceConnect() != NULL,
        reportAlreadyTried, g_drv.p_ResetDevice != NULL);
    if (!directOnly && BtGetActiveDevice() == NULL &&
        coldOp == BT_COLD_OP_REPORT_CONNECT && foundHub != NULL) {
        InterlockedExchange(&g_drv.coldReportTriedKey, static_cast<LONG>(portKey));
        InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_SURGICAL_RESET));
        const uint32_t genBeforeReport = static_cast<uint32_t>(BtCurrentAttachGen());
        const bool reportOk = ReportDeviceConnectSerialized(foundHub, foundPort);
        const uint32_t waitLimit = reportOk ? BT_RECOVER_REENUM_WAIT_MS : 600u;
        LogInfo("[BT-COLD] UsbdReportDeviceConnect(hub=%p, p=%u) ejecutado=%d (sin reset USB, ciclos=0/3); "
                "esperando AddDevice hasta %u ms...",
                foundHub, static_cast<unsigned>(foundPort), reportOk ? 1 : 0,
                static_cast<unsigned>(waitLimit));
        const uint32_t waited = WaitColdAddDevice(genBeforeReport, waitLimit);
        if (BtGetActiveDevice() != NULL) {
            LogInfo("[BT-COLD] Nodo BT recibido por AddDevice tras UsbdReportDeviceConnect "
                    "(espera=%u ms, gen=%u).",
                    static_cast<unsigned>(waited), static_cast<unsigned>(BtCurrentAttachGen()));
            InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
            InterlockedExchange(&g_drv.coldBootProbeActive, 0);
            return true;
        }
        LogInfo("[BT-COLD] UsbdReportDeviceConnect sin AddDevice tras %u ms; pasando a respaldo quirurgico.",
                static_cast<unsigned>(waited));
        InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_FAST_PROBE));
    }

    // Step 1b (surgical fallback): reset ONLY the verified BT dongle node via UsbdResetDevice.
    // Maximo 3 resets quirurgicos por instancia de puerto/dispositivo; nunca
    // VID 0x045E, Mass Storage (0x08), hubs ni registros OHCI.
    // Si se omitio el reset y se cerro limpiamente el nodo obsoleto,
    // coldDirectAttachPending salta directamente al Direct attach validado.
    const DWORD nowResetMs = AnyLink_NowMs();
    const LONG resetCount = InterlockedCompareExchange(&g_drv.coldResetCount, 0, 0);
    if (!directOnly && BtGetActiveDevice() == NULL && g_drv.p_ResetDevice != NULL &&
        resetCount < 3 &&
        (resetCount == 0 || (nowResetMs - g_drv.coldLastResetMs) >= 2500u)) {
        uint32_t cycleNum = 0u;
        if (!BtTryConsumeRecoverCycle(cycleNum)) {
            if (InterlockedExchange(&g_btRecoverStoppedLogged, 1) == 0) {
                LogError("[BT-COLD] Tope 3/3 de ciclos agotado: se omiten resets USB; "
                         "solo se intenta attach pasivo.");
            }
        } else {
            InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_SURGICAL_RESET));
            InterlockedIncrement(&g_drv.coldResetCount);
            g_drv.coldLastResetMs = nowResetMs;
            InterlockedExchange(&g_drv.coldBootResetIssued, 1);
            LogInfo("[BT-COLD] Surgical UsbdResetDevice ciclo %u/3 on verified BT node "
                    "(c=%u, p=%u, d=%d, delay=%u ms)...",
                    static_cast<unsigned>(cycleNum), static_cast<unsigned>(foundCtrl),
                    static_cast<unsigned>(foundPort), foundDepth,
                    static_cast<unsigned>(initDelayMs));
            HoldComboWifi(nodeVid, nodePid);
            const uint32_t genBeforeReset = static_cast<uint32_t>(BtCurrentAttachGen());
            const bool resetExecuted = ResetDeviceSerialized(btNode);
            const uint32_t waitLimit = BtRecoverResetPolicy::ReenumWaitLimit(resetExecuted);
            LogInfo("[BT-COLD] UsbdResetDevice ejecutado=%d; esperando AddDevice hasta %u ms.",
                    resetExecuted ? 1 : 0, static_cast<unsigned>(waitLimit));
            const uint32_t waited = WaitColdAddDevice(genBeforeReset, waitLimit);
            if (BtGetActiveDevice() != NULL) {
                LogInfo("[BT-COLD] Nodo BT recibido por AddDevice "
                        "(espera=%u ms, gen=%u).", static_cast<unsigned>(waited),
                        static_cast<unsigned>(BtCurrentAttachGen()));
                InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
                InterlockedExchange(&g_drv.coldBootProbeActive, 0);
                return true;
            }
            InterlockedExchange(&g_drv.resetReenumPending, 0);
            InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_FAST_PROBE));
        }
    }

    // Step 2 (fallback pasivo): Attach directo sobre el nodo ya enumerado tras
    // agotar los resets quirurgicos. Se repite en el backoff, nunca se agota
    // de forma permanente.
    if (BtGetActiveDevice() == NULL) {
        const LONG directAttempt = InterlockedIncrement(&g_drv.coldDirectAttachCount);
        LogInfo("[BT-COLD] Direct attach fallback on BT node (intento %ld, resets=%ld, directOnly=%d)...",
                static_cast<long>(directAttempt),
                static_cast<long>(InterlockedCompareExchange(&g_drv.coldResetCount, 0, 0)),
                directOnly ? 1 : 0);
        if (AttachUsbDeviceInternal(btNode, false, NULL, hasNodeDd ? &nodeDd : NULL)) {
            LogInfo("[BT-COLD] Direct attach fallback OK: cold-boot dongle initialized (attachGen=%ld).",
                    static_cast<long>(BtCurrentAttachGen()));
            InterlockedExchange(&g_drv.coldDirectAttachPending, 0);
            InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
            InterlockedExchange(&g_drv.coldBootProbeActive, 0);
            return true;
        } else if (InterlockedCompareExchange(&g_drv.coldProbeAttempts, 0, 0) >= 6) {
            BtNotifyReconnect("direct-attach-failed");
        }
    }

    InterlockedExchange(&g_drv.coldBootProbeActive, 0);
    return g_drv.device != NULL;
}

static bool ProbeAndAttachColdBootDongle() {
    if (!UsbCold_Acquire(USB_COLD_OWNER_BT)) {
        return false;
    }
    Health_Beat(HT_BT, "sondeo en frio");
    const LONG resetBefore = InterlockedCompareExchange(&g_btUsbResetCount, 0, 0);
    const LONG reenumBefore = InterlockedCompareExchange(&g_btColdReenumCount, 0, 0);
    InterlockedIncrement(&g_drv.btActivityDepth);
    bool result = false;
    __try {
        result = ProbeAndAttachColdBootDongleInner();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        result = false;
    }
    if (InterlockedDecrement(&g_drv.btActivityDepth) == 0) {
        InterlockedExchange(&g_btActivityEndMs, static_cast<LONG>(AnyLink_NowMs()));
    }
    const bool didReset =
        (InterlockedCompareExchange(&g_btUsbResetCount, 0, 0) != resetBefore) ||
        (InterlockedCompareExchange(&g_btColdReenumCount, 0, 0) != reenumBefore);
    UsbCold_Release(USB_COLD_OWNER_BT, didReset);
    return result;
}

static void UsbdRemoveDeviceCb(void* device) {
    __try {
        if (UsbEnet_IsDevice(device)) {
            UsbEnet_RemoveDevice(device);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    __try {
        if (AmpJack_IsDevice(device)) {
            AmpJack_RemoveDevice(device);
            return;
        }
        if (HidUsb_IsDevice(device)) {
            HidUsb_RemoveDevice(device);
            return;
        }
        if (UsbModeSwitch_IsDevice(device)) {
            UsbModeSwitch_RemoveDevice(device);
            return;
        }
        if (WifiPort_IsDevice(device)) {
            WifiPort_RemoveDevice(device);
            return;
        }
        if (UsbTether_IsDevice(device)) {
            UsbTether_RemoveDevice(device);
            return;
        }
#if ANYLINK_WIFI_AIC
        if (AicBoot_IsDevice(device)) {
            AicBoot_RemoveDevice(device);
            return;
        }
        if (AicWifiUsb_IsDevice(device)) {
            AicWifiUsb_RemoveDevice(device);
            return;
        }
#endif
        if (UsbAudio_IsDevice(device)) {
            UsbAudio_RemoveDevice(device);
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    __try {
        // Si se retira el nodo nuevo aun pendiente de acoplarse, cancelar solo
        // ese pendiente; el nodo activo anterior/actual no se toca.
        if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0 &&
            device != NULL && device == g_drv.pendingAttachDevice) {
            InterlockedExchange(&g_drv.pendingAttachFlag, 0);
            InterlockedExchange(reinterpret_cast<volatile LONG*>(&g_drv.pendingAttachDevice), 0);
            const void* curActive = BtGetActiveDevice();
            InterlockedExchange(&g_drv.staleRemoveLogNode, static_cast<LONG>(reinterpret_cast<size_t>(device)));
            InterlockedExchange(&g_drv.staleRemoveLogActive, static_cast<LONG>(reinterpret_cast<size_t>(curActive)));
            InterlockedExchange(&g_drv.staleRemoveLogGen, BtCurrentAttachGen());
            InterlockedExchange(&g_drv.staleRemoveLogPending, 1);
            return;
        }

        const void* active = BtGetActiveDevice();
        const LONG activeGen = BtCurrentAttachGen();
        if (BtUsbdCallbackPolicy::IsStaleRemove(
                static_cast<uint32_t>(reinterpret_cast<size_t>(active)),
                static_cast<uint32_t>(activeGen), active != NULL,
                static_cast<uint32_t>(reinterpret_cast<size_t>(device)), 0u)) {
            InterlockedExchange(&g_drv.staleRemoveLogNode, static_cast<LONG>(reinterpret_cast<size_t>(device)));
            InterlockedExchange(&g_drv.staleRemoveLogActive, static_cast<LONG>(reinterpret_cast<size_t>(active)));
            InterlockedExchange(&g_drv.staleRemoveLogGen, activeGen);
            InterlockedExchange(&g_drv.staleRemoveLogPending, 1);
            // Ignorar por completo: ni cerrar pipes, ni cancelar URBs activos,
            // ni limpiar attached, ni tocar el nodo nuevo.
            return;
        }

        ColdState_ResetOnHotplug();
        if (InterlockedCompareExchange(&g_drv.removing, 1, 0) != 0) {
            return;
        }
        InterlockedExchange(&g_drv.stage, USB_STAGE_REMOVING);
        InterlockedExchange(&g_drv.scanning, 0);
        InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
        // Callback RemoveDevice en DISPATCH_LEVEL: SOLO atomos O(1). El reset
        // de btStack/BtHid, la cancelacion de TRBs y el cierre de endpoints se
        // ejecutan en WorkerThreadLoop (PASSIVE) via serializador DPC USBD.
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (device != NULL && BtGetActiveDevice() == device) {
            BtSetActiveDevice(NULL);
        }
        InterlockedExchange(&g_drv.removing, 0);
        if (device) {
            InterlockedExchange(&g_btDeferredRemoveComplete,
                                static_cast<LONG>(reinterpret_cast<size_t>(device)));
        }
    }
}

// Envío de comando HCI sobre EP0 Control (Contexto pasivo en hilo HCI, timeout acotado)
// El EP0 (ctrlTrb) es UNICO: dos hilos (worker BT y bucle principal/Manager) que
// envien comandos a la vez pueden cancelar la transferencia del otro al agotar el
// timeout. Con varios dispositivos BT los comandos son mas frecuentes (SSP, link
// policy, create connection, auth...) y esa carrera tumbaba la pila. Se serializa
// toda la transaccion EP0 con un critical section.
static CRITICAL_SECTION g_hciCmdCs;
static volatile LONG    g_hciCmdCsState = 0;
static void EnsureHciCmdCs() {
    if (InterlockedCompareExchange(&g_hciCmdCsState, 1, 0) == 0) {
        InitializeCriticalSection(&g_hciCmdCs);
        InterlockedExchange(&g_hciCmdCsState, 2);
    } else {
        for (int i = 0; i < 2000 && InterlockedCompareExchange(&g_hciCmdCsState, 0, 0) == 1; ++i) {
            Sleep(1);
        }
    }
}

// Limpia los campos internos de USBD en UsbControlTrb (InternalNext,
// CancelPending, HostControllerIndex, DeviceNodeIndex, BytesTransferred)
// conservando trb.endpoint, para que un timeout/CancelAsyncTransfer previo no
// deje residuos en la siguiente transaccion EP0.
static inline void ResetControlTrbUsbdFields(UsbControlTrb& ct) {
    ct.trb.padding[0] = 0u;
    ct.trb.padding[1] = 0u;
    ct.trb.padding[2] = 0u;
    ct.trb.padding[3] = 0u;
    ct.trb.controllerIndex = 0u;
    ct.trb.pad2 = 0u;
    ct.trb.endpointIndex = 0u;
    ct.pad[0] = 0u;
    ct.pad[1] = 0u;
    ct.pad[2] = 0u;
    ct.pad[3] = 0u;
}

static bool SubmitHciCommandEp0Inner(u16 opcode, const u8* params, u8 paramLen, DWORD timeoutMs, u8 bmRequestType) {
    __try {
        if (!g_drv.device || g_drv.ctrlTrb.trb.endpoint == 0 ||
            !g_drv.p_QueueAsyncTransfer ||
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return false;
        }
        if (static_cast<int>(paramLen) > 255) {
            return false;
        }

        // Esperar brevemente si EP0 sigue pendiente de una transferencia anterior
        DWORD spin = 0;
        while (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0 && spin < 250) {
            Sleep(10);
            spin += 10;
        }
        if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
            if (g_drv.p_CancelAsyncTransfer) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
            }
            for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; cw += 10u) {
                Sleep(10);
            }
            if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
                LogError("[BT] EP0 ctrl sigue pendiente tras CancelAsyncTransfer; omitiendo reuso de TRB.");
                return false;
            }
        }

        // Formato HCI Command Packet en wire Little-Endian: [OpLo, OpHi, ParamLen, Params...]
        g_drv.cmdBuf[0] = static_cast<u8>(opcode & 0xFFu);
        g_drv.cmdBuf[1] = static_cast<u8>((opcode >> 8) & 0xFFu);
        g_drv.cmdBuf[2] = paramLen;
        if (paramLen > 0 && params) {
            memcpy(&g_drv.cmdBuf[3], params, paramLen);
        }
        const u16 totalLen = static_cast<u16>(3u + paramLen);
        const u16 hciIfIdx = (g_drv.adapterInfo.matchedInterface != 0xFFu)
            ? static_cast<u16>(g_drv.adapterInfo.matchedInterface) : 0u;

        ResetControlTrbUsbdFields(g_drv.ctrlTrb);
        g_drv.ctrlTrb.packet.bmRequestType = bmRequestType; // 0x20 Class, 0x40 Vendor
        g_drv.ctrlTrb.packet.bRequest      = 0x00u;
        g_drv.ctrlTrb.packet.wValue        = BT_LE16(0u);
        g_drv.ctrlTrb.packet.wIndex        = BT_LE16(hciIfIdx);
        g_drv.ctrlTrb.packet.wLength       = BT_LE16(totalLen);

        g_drv.ctrlTrb.trb.buffer        = g_drv.cmdBuf;
        g_drv.ctrlTrb.trb.length        = totalLen;
        g_drv.ctrlTrb.trb.flags         = 1;
        g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
        g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;

        InterlockedExchange(&g_drv.ctrlStatus, 0);
        InterlockedExchange(&g_drv.ctrlPending, 1);
        BtTagTrbGen(&g_drv.ctrlTrbGen);
        if (!PostBtUsbdCall(BT_USBD_OP_QUEUE_BT, g_drv.device, &g_drv.ctrlTrb, BT_USBD_TAG_CTRL)) {
            InterlockedExchange(&g_drv.ctrlPending, 0);
            return false;
        }

        DWORD elapsed = 0;
        while (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0 && elapsed < timeoutMs) {
            if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                return false;
            }
            Sleep(10);
            elapsed += 10;
        }

        if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
            if (g_drv.p_CancelAsyncTransfer && g_drv.device) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
            }
            for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; cw += 10u) {
                Sleep(10);
            }
            return false;
        }

        return InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        InterlockedExchange(&g_drv.ctrlPending, 0);
        return false;
    }
}

static bool SubmitHciCommandEp0Ex(u16 opcode, const u8* params, u8 paramLen,
                                  DWORD timeoutMs, u8 bmRequestType) {
    EnsureHciCmdCs();
    EnterCriticalSection(&g_hciCmdCs);
    const bool ok = SubmitHciCommandEp0Inner(opcode, params, paramLen, timeoutMs, bmRequestType);
    LeaveCriticalSection(&g_hciCmdCs);
    return ok;
}

static bool SubmitHciCommandEp0(u16 opcode, const u8* params, u8 paramLen, DWORD timeoutMs) {
    return SubmitHciCommandEp0Ex(opcode, params, paramLen, timeoutMs, 0x20u);
}

// Limpia un posible toggle DATA0/DATA1 atascado en EP Interrupt IN tras warm reboot/reset USB
static bool SubmitClearEndpointHaltInner(u8 epAddr) {
    if (epAddr == 0u) return false;
    __try {
        if (!g_drv.device || g_drv.ctrlTrb.trb.endpoint == 0 ||
            !g_drv.p_QueueAsyncTransfer ||
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return false;
        }
        for (DWORD sp = 0; sp < 250u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; sp += 10u) {
            Sleep(10);
        }
        if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
            return false;
        }

        ResetControlTrbUsbdFields(g_drv.ctrlTrb);
        g_drv.ctrlTrb.packet.bmRequestType = 0x02u; // Host->Dev | Standard | Endpoint
        g_drv.ctrlTrb.packet.bRequest      = 0x01u; // CLEAR_FEATURE
        g_drv.ctrlTrb.packet.wValue        = BT_LE16(0u); // ENDPOINT_HALT
        g_drv.ctrlTrb.packet.wIndex        = BT_LE16(static_cast<u16>(epAddr));
        g_drv.ctrlTrb.packet.wLength       = BT_LE16(0u);

        g_drv.ctrlTrb.trb.buffer        = NULL;
        g_drv.ctrlTrb.trb.length        = 0;
        g_drv.ctrlTrb.trb.flags         = 1;
        g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
        g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;

        InterlockedExchange(&g_drv.ctrlStatus, 0);
        InterlockedExchange(&g_drv.ctrlPending, 1);
        BtTagTrbGen(&g_drv.ctrlTrbGen);
        if (!PostBtUsbdCall(BT_USBD_OP_QUEUE_BT, g_drv.device, &g_drv.ctrlTrb, BT_USBD_TAG_CTRL)) {
            InterlockedExchange(&g_drv.ctrlPending, 0);
            return false;
        }

        for (DWORD el = 0; el < 600u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; el += 10u) {
            if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                return false;
            }
            Sleep(10);
        }
        if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
            if (g_drv.p_CancelAsyncTransfer && g_drv.device) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
            }
            for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; cw += 10u) {
                Sleep(10);
            }
            return false;
        }
        return InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static bool SubmitClearEndpointHalt(u8 epAddr) {
    EnsureHciCmdCs();
    EnterCriticalSection(&g_hciCmdCs);
    const bool ok = SubmitClearEndpointHaltInner(epAddr);
    LeaveCriticalSection(&g_hciCmdCs);
    return ok;
}

static bool SubmitSetConfigurationValueInner(u16 configValue, DWORD timeoutMs) {
#ifdef _XBOX
    if (!g_drv.device || g_drv.ctrlTrb.trb.endpoint == 0 || !g_drv.p_QueueAsyncTransfer) {
        return false;
    }
    if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
        return false;
    }
    for (DWORD sp = 0; sp < 300u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; sp += 10u) {
        Sleep(10);
    }
    if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
        if (g_drv.p_CancelAsyncTransfer) {
            PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
        }
        for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; cw += 10u) {
            Sleep(10);
        }
        if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
            return false;
        }
    }
    ResetControlTrbUsbdFields(g_drv.ctrlTrb);
    g_drv.ctrlTrb.packet.bmRequestType = 0x00u;
    g_drv.ctrlTrb.packet.bRequest      = 0x09u; // SET_CONFIGURATION
    g_drv.ctrlTrb.packet.wValue        = BT_LE16(configValue);
    g_drv.ctrlTrb.packet.wIndex        = BT_LE16(0u);
    g_drv.ctrlTrb.packet.wLength       = BT_LE16(0u);
    g_drv.ctrlTrb.trb.buffer        = NULL;
    g_drv.ctrlTrb.trb.length        = 0u;
    g_drv.ctrlTrb.trb.flags         = 1u;
    g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
    g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;
    InterlockedExchange(&g_drv.ctrlStatus, 0);
    InterlockedExchange(&g_drv.ctrlPending, 1);
    BtTagTrbGen(&g_drv.ctrlTrbGen);
    if (!PostBtUsbdCall(BT_USBD_OP_QUEUE_BT, g_drv.device, &g_drv.ctrlTrb, BT_USBD_TAG_CTRL)) {
        InterlockedExchange(&g_drv.ctrlPending, 0);
        return false;
    }
    DWORD elapsed = 0u;
    while (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0 && elapsed < timeoutMs) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return false;
        }
        Sleep(10);
        elapsed += 10u;
    }
    if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
        if (g_drv.p_CancelAsyncTransfer && g_drv.device) {
            PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
        }
        for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; cw += 10u) {
            Sleep(10);
        }
        return false;
    }
    return InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0) == 0;
#else
    (void)configValue; (void)timeoutMs;
    return false;
#endif
}

static bool SubmitSetConfigurationValue(u16 configValue, DWORD timeoutMs) {
    EnsureHciCmdCs();
    EnterCriticalSection(&g_hciCmdCs);
    const bool ok = SubmitSetConfigurationValueInner(configValue, timeoutMs);
    LeaveCriticalSection(&g_hciCmdCs);
    return ok;
}

// Recuperacion de EP0 tras STATUS_CANCELLED (0xC0000120) o STALL (0xC0051004):
// desarma primero Interrupt IN y Bulk IN (evita la tormenta de STALL 0xC0051004
// al desconfigurar el dispositivo), ejecuta desconfiguracion/reconfiguracion
// real USB 2.0 (SET_CONFIGURATION 0 -> 1), reinicia toggles DATA0/DATA1 via
// UsbdResetEndpoint@892 y vuelve a armar EP Interrupt IN limpiamente.
static bool ReissueSetConfigurationEp0() {
#ifdef _XBOX
    if (!g_drv.device || g_drv.ctrlTrb.trb.endpoint == 0 || !g_drv.p_QueueAsyncTransfer) {
        return false;
    }
    HoldComboWifi(g_drv.adapterInfo.vendorId, g_drv.adapterInfo.productId);
    InterlockedExchange(&g_drv.reconfiguringEp0, 1);
    if (g_drv.p_CancelAsyncTransfer) {
        if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) != 0 && g_drv.intrTrb.endpoint != 0u) {
            PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.intrTrb, BT_USBD_TAG_NONE);
        }
        if (InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) != 0 && g_drv.bulkInHandle != 0u) {
            PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.bulkInTrb, BT_USBD_TAG_NONE);
        }
        for (DWORD cw = 0u; cw < 300u &&
             (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) != 0 ||
              InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) != 0); cw += 10u) {
            Sleep(10u);
        }
    }
    ResetEndpointSerialized(g_drv.device, g_drv.ctrlTrb.trb.endpoint);
    if (SubmitSetConfigurationValue(0u, 800u)) {
        Sleep(120u);
    }
    const bool cfg1Ok = SubmitSetConfigurationValue(1u, 1200u);
    if (cfg1Ok) {
        Sleep(120u);
        if (g_drv.intrTrb.endpoint != 0u) {
            ResetEndpointSerialized(g_drv.device, g_drv.intrTrb.endpoint);
        }
        if (g_drv.bulkInHandle != 0u) {
            ResetEndpointSerialized(g_drv.device, g_drv.bulkInHandle);
        }
        if (g_drv.bulkOutHandle != 0u) {
            ResetEndpointSerialized(g_drv.device, g_drv.bulkOutHandle);
        }
    }
    InterlockedExchange(&g_drv.consecutiveIntrErrors, 0);
    InterlockedExchange(&g_drv.reconfiguringEp0, 0);
    if (cfg1Ok && g_drv.intrTrb.endpoint != 0u &&
        InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
        RequestArmInterruptInFromWorker();
    }
    return cfg1Ok;
#else
    return false;
#endif
}

static LONGLONG GetPerfFreq() {
    LARGE_INTEGER f;
    f.QuadPart = 0;
    if (!QueryPerformanceFrequency(&f) || f.QuadPart <= 0) {
        return 50000000LL;
    }
    return f.QuadPart;
}

static LONGLONG GetPerfNow() {
    LARGE_INTEGER c;
    c.QuadPart = 0;
    QueryPerformanceCounter(&c);
    return c.QuadPart;
}

static u32 CaptureHighWatermarkFrames();
static u32 CaptureTargetFrames();

static void AppendAudioToStage(int targetSampleRate, int wantShorts = 2048) {
    if (g_drv.audioCapture == NULL) {
        return;
    }
    if (g_drv.pcmStageShorts < 0) g_drv.pcmStageShorts = 0;
    int availShorts = (kPcmStageCap - g_drv.pcmStageShorts) & ~1;
    if (availShorts < 2) {
        return;
    }
    if (wantShorts < 2) return;
    wantShorts &= ~1;
    if (wantShorts > availShorts) wantShorts = availShorts;

    const u32 curBuf = g_drv.audioCapture->GetBufferedFrames(AUDIO_READER_A2DP);
    const u32 targetFrames = CaptureTargetFrames();
    const u32 stepQ16 = AudioDriftPolicy::DriftStepQ16(
        targetSampleRate, curBuf, AudioDriftPolicy::SoftMark(targetFrames),
        CaptureHighWatermarkFrames());

    // Camino rapido bit-exacto a 48 kHz sin deriva activa ni fase fraccional pendiente.
    // resamplePhase == AUDIO_DRIFT_Q16_ONE indica que ioPrevL/R ya fue emitido y la
    // siguiente muestra a emitir es in[0] (transicion 100% continua, cero repeticiones).
    if (targetSampleRate == 48000 &&
        stepQ16 == AUDIO_DRIFT_Q16_ONE &&
        g_drv.resamplePhase == AUDIO_DRIFT_Q16_ONE) {
        size_t toRead = static_cast<size_t>((wantShorts < 2048) ? wantShorts : 2048);
        size_t got = g_drv.audioCapture->ReadPcmStereo16(
            AUDIO_READER_A2DP, g_drv.pcmStage + g_drv.pcmStageShorts, toRead
        );
        const int gotEven = static_cast<int>(got & ~static_cast<size_t>(1));
        if (gotEven >= 2) {
            g_drv.pcmStageShorts += gotEven;
            g_drv.resamplePrevL = g_drv.pcmStage[g_drv.pcmStageShorts - 2];
            g_drv.resamplePrevR = g_drv.pcmStage[g_drv.pcmStageShorts - 1];
        }
        return;
    }

    // Remuestreo lineal continuo Q16: sirve tanto para 48->44.1/32 kHz como para
    // micro-remuestreo de deriva a 48 kHz (sin descartar muestras crudas).
    const int targetStageShorts = g_drv.pcmStageShorts + wantShorts;
    short inNative[2048];
    for (int chunk = 0; chunk < 4 && g_drv.pcmStageShorts + 2 <= targetStageShorts; ++chunk) {
        const int outFramesLeft = (targetStageShorts - g_drv.pcmStageShorts) / 2;
        if (outFramesLeft <= 0) break;

        int inFramesWant = AudioDriftPolicy::InputFramesNeeded(
            outFramesLeft, g_drv.resamplePhase, stepQ16);
        if (inFramesWant < 1) inFramesWant = 1;
        if (inFramesWant > 1024) inFramesWant = 1024;

        const size_t got = g_drv.audioCapture->ReadPcmStereo16(
            AUDIO_READER_A2DP, inNative, static_cast<size_t>(inFramesWant) * 2u);
        const int inFrames = static_cast<int>(got / 2u);
        if (inFrames <= 0) {
            break;
        }

        const int produced = AudioDriftPolicy::ResampleLinearQ16(
            inNative, inFrames,
            g_drv.pcmStage + g_drv.pcmStageShorts, outFramesLeft,
            stepQ16, g_drv.resamplePhase, g_drv.resamplePrevL, g_drv.resamplePrevR);
        g_drv.pcmStageShorts += produced * 2;
        if (targetSampleRate == 48000 && stepQ16 > AUDIO_DRIFT_Q16_ONE && inFrames > produced) {
            g_drv.a2dpDriftDrops += static_cast<u32>(inFrames - produced);
        }
        if (inFrames < inFramesWant) {
            break;
        }
    }
}

// Only trim capture ring on genuine overflow (e.g. after a title switch/loading stall),
// never during normal playback — eliminates mid-stream clicks/pops (latTrim=0 normally).
static u32 CaptureHighWatermarkFrames() {
    return (InterlockedCompareExchange(&g_audioLowLatency, 0, 0) != 0)
        ? 3072u   // ~64 ms overflow watermark in low-latency mode
        : 6144u;  // ~128 ms overflow watermark in quality mode
}

static u32 CaptureTargetFrames() {
    return (InterlockedCompareExchange(&g_audioLowLatency, 0, 0) != 0)
        ? 1024u   // ~21 ms target after overflow
        : 2048u;  // ~43 ms target after overflow
}

static int PcmStageSoftCapShorts() {
    return (InterlockedCompareExchange(&g_audioLowLatency, 0, 0) != 0)
        ? 4096
        : 6144;
}

static void TrimCaptureBacklog() {
    if (g_drv.audioCapture == NULL) {
        return;
    }
    u32 buffered = g_drv.audioCapture->GetBufferedFrames(AUDIO_READER_A2DP);
    const u32 hardMark = CaptureHighWatermarkFrames();
    if (buffered <= hardMark) {
        // Por debajo de hardMark la deriva se absorbe suavemente por micro-remuestreo
        // lineal Q16 dentro de AppendAudioToStage() (cero cortes y cero zumbido a 53 Hz).
        return;
    }
    const u32 targetFrames = CaptureTargetFrames();
    u32 drop = buffered - targetFrames;
    short tmp[512];
    while (drop > 0) {
        const u32 chunkFrames = (drop < 256u) ? drop : 256u;
        const size_t got = g_drv.audioCapture->ReadPcmStereo16(
            AUDIO_READER_A2DP, tmp, chunkFrames * 2u);
        if (got < 2u) {
            break;
        }
        drop -= static_cast<u32>(got / 2u);
        ++g_drv.a2dpLatencyTrims;
    }
}

static void TrimPcmStage() {
    const int softCap = PcmStageSoftCapShorts();
    int over = g_drv.pcmStageShorts - softCap;
    if (over < 2) {
        return;
    }
    over &= ~1;
    const int keep = g_drv.pcmStageShorts - over;
    if (keep > 0) {
        memmove(g_drv.pcmStage, g_drv.pcmStage + over,
                static_cast<size_t>(keep) * sizeof(short));
    }
    g_drv.pcmStageShorts = keep;
    ++g_drv.a2dpLatencyTrims;
}

static void FillTestToneToStage(int targetSampleRate, u32 dtMs) {
    const bool continuous = (InterlockedCompareExchange(&g_drv.testToneContinuous, 0, 0) != 0);
    LONG rem = InterlockedCompareExchange(&g_drv.testToneRemainingSamples, 0, 0);
    if (!continuous && rem <= 0) {
        return;
    }

    // Drenar PCM real mientras dura el tono para no acumular atraso
    if (g_drv.audioCapture != NULL) {
        short discardBuf[512];
        for (int d = 0; d < 16; ++d) {
            if (g_drv.audioCapture->ReadPcmStereo16(AUDIO_READER_A2DP, discardBuf, 512) < 512u) {
                break;
            }
        }
    }

    int availFrames = (kPcmStageCap - g_drv.pcmStageShorts) / 2;
    if (availFrames <= 0) {
        return;
    }

    int dtFrames = static_cast<int>((dtMs * static_cast<u32>(targetSampleRate)) / 1000u);
    if (g_drv.pcmStageShorts < 1280 && dtFrames < 640) {
        dtFrames = 640;
    }
    if (dtFrames > availFrames) dtFrames = availFrames;
    if (!continuous && dtFrames > static_cast<int>(rem)) dtFrames = static_cast<int>(rem);
    if (dtFrames <= 0) {
        return;
    }

    // Paso de fase 32 bits para onda senoidal pura de 440 Hz (amplitud 0.25 = 8192 PCM nativo PowerPC)
    const u32 step = (targetSampleRate == 44100) ? 42851751u : 39370534u;
    u32 phase = g_drv.testTonePhase;
    for (int i = 0; i < dtFrames; ++i) {
        double angle = static_cast<double>(phase) * (6.283185307179586 / 4294967296.0);
        int val = static_cast<int>(8192.0 * sin(angle));
        short s = static_cast<short>(val);
        g_drv.pcmStage[g_drv.pcmStageShorts++] = s;
        g_drv.pcmStage[g_drv.pcmStageShorts++] = s;
        phase += step;
    }
    g_drv.testTonePhase = phase;
    if (!continuous) {
        InterlockedExchangeAdd(&g_drv.testToneRemainingSamples, -dtFrames);
    }
}

static bool BuildA2dpSilenceSbc(int rate, u8 bitpool, bool jointStereo,
                                u8* out, u16 outCap, u16 expectedFrameBytes) {
    if (!out || expectedFrameBytes == 0u) return false;
    if (static_cast<u32>(expectedFrameBytes) * A2DP_MAX_SILENCE_FRAMES > outCap) return false;
    SbcEncoder silEnc;
    silEnc.Configure(rate, bitpool, jointStereo);
    silEnc.Reset();
    short zeroPcm[256];
    memset(zeroPcm, 0, sizeof(zeroPcm));
    u16 off = 0u;
    for (u32 f = 0u; f < A2DP_MAX_SILENCE_FRAMES; ++f) {
        const u16 fb = silEnc.EncodeFrameFromPcm16(
            zeroPcm, out + off, static_cast<u16>(outCap - off));
        if (fb != expectedFrameBytes) return false;
        off = static_cast<u16>(off + fb);
    }
    return true;
}

static void RunSbcSelfTestOnce() {
    static bool s_done = false;
    if (s_done) {
        return;
    }
    s_done = true;

    SbcEncoder testEnc;
    testEnc.Configure(48000, 32, false);
    testEnc.Reset();

    short pcm[256];
    const u32 step = 39370534u; // 440 Hz @ 48 kHz
    u32 phase = 0u;
    u8 out[96];
    u16 fb = 0u;

    const LONGLONG freq = GetPerfFreq();
    const LONGLONG t0 = GetPerfNow();
    for (int iter = 0; iter < 2; ++iter) {
        for (int i = 0; i < 128; ++i) {
            double angle = static_cast<double>(phase) * (6.283185307179586 / 4294967296.0);
            short s = static_cast<short>(8192.0 * sin(angle));
            pcm[i * 2]     = s;
            pcm[i * 2 + 1] = s;
            phase += step;
        }
        fb = testEnc.EncodeFrameFromPcm16(pcm, out, sizeof(out));
    }
    const LONGLONG dtQpc = GetPerfNow() - t0;
    const unsigned encUs = static_cast<unsigned>((dtQpc * 1000000LL) / (freq * 2LL));

    short silence[256];
    memset(silence, 0, sizeof(silence));
    u8 silOut[96];
    testEnc.Reset();
    testEnc.EncodeFrameFromPcm16(silence, silOut, sizeof(silOut));
    testEnc.EncodeFrameFromPcm16(silence, silOut, sizeof(silOut));

    LogInfo("[BT-SBC-TEST] 440Hz amp=8192 -> len=%u encUs=%u/frame sbc=%02X %02X %02X %02X %02X %02X | Silencio sf=%02X %02X",
            static_cast<unsigned>(fb),
            encUs,
            static_cast<unsigned>(fb > 0u ? out[0] : 0u),
            static_cast<unsigned>(fb > 1u ? out[1] : 0u),
            static_cast<unsigned>(fb > 2u ? out[2] : 0u),
            static_cast<unsigned>(fb > 3u ? out[3] : 0u),
            static_cast<unsigned>(fb > 4u ? out[4] : 0u),
            static_cast<unsigned>(fb > 5u ? out[5] : 0u),
            static_cast<unsigned>(silOut[4]),
            static_cast<unsigned>(silOut[5]));
}

struct AclTxPacket { u16 len; u8 data[660]; };
static AclTxPacket g_hidTxQ[8];
static AclTxPacket g_audioTxQ[8];
static volatile LONG g_hidTxHead = 0, g_hidTxTail = 0;
static volatile LONG g_audioTxHead = 0, g_audioTxTail = 0;

// Vacia desde el lado que lee: head es de quien encola.
static void ResetAclTxQueues() {
    InterlockedExchange(&g_hidTxTail, LfLoad(&g_hidTxHead));
    InterlockedExchange(&g_audioTxTail, LfLoad(&g_audioTxHead));
}

static void DiscardQueuedAclForHandle(u16 handle) {
    // HCI libera los creditos al cerrar el enlace. No enviar esos paquetes
    // despues de que el controlador pueda reutilizar el handle.
    AclTxPacket* const queues[2] = { g_hidTxQ, g_audioTxQ };
    const LONG heads[2] = { LfLoad(&g_hidTxHead), LfLoad(&g_audioTxHead) };
    const LONG tails[2] = { g_hidTxTail, g_audioTxTail };
    for (int q = 0; q < 2; ++q) {
        for (LONG i = tails[q]; i != heads[q]; ++i) {
            AclTxPacket& packet = queues[q][i & 7];
            if (packet.len >= 4u && (BT_READ_LE16(packet.data) & 0x0FFFu) == handle) packet.len = 0u;
        }
    }
}

static bool EnqueueAcl(const u8* data, u16 len, bool audio) {
    if (!data || len == 0 || len > 660) return false;
    if (audio) {
        const LONG h = g_audioTxHead;
        const LONG t = InterlockedCompareExchange(&g_audioTxTail, 0, 0);
        __lwsync();
        if (((h + 1) & 7) == (t & 7)) return false; // cola audio llena: se descarta
        AclTxPacket& p = g_audioTxQ[h & 7];
        p.len = len;
        memcpy(p.data, data, len);
        __lwsync();
        InterlockedExchange(&g_audioTxHead, h + 1);
    } else {
        const LONG h = g_hidTxHead;
        const LONG t = InterlockedCompareExchange(&g_hidTxTail, 0, 0);
        __lwsync();
        if (((h + 1) & 7) == (t & 7)) return false; // cola HID llena: reintentar
        AclTxPacket& p = g_hidTxQ[h & 7];
        p.len = len;
        memcpy(p.data, data, len);
        __lwsync();
        InterlockedExchange(&g_hidTxHead, h + 1);
    }
    return true;
}

static bool SubmitAclPacketBulkOutInner(const u8* data, u16 len, bool asyncMode) {
    __try {
        if (!data || !IsMemoryAddressValid(data) || len == 0 || len > sizeof(g_drv.bulkTxBuf[0]) ||
            !g_drv.device || !IsMemoryAddressValid(g_drv.device) ||
            g_drv.bulkOutHandle == 0 || !g_drv.p_QueueAsyncTransfer ||
            InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return false;
        }

        const LONGLONG perfFreq  = GetPerfFreq();
        const LONGLONG spin14Ms  = (perfFreq * 14LL) / 1000LL;
        const LONGLONG spin6Ms   = (perfFreq * 6LL) / 1000LL;
        const LONGLONG max600Ms  = (perfFreq * 600LL) / 1000LL;

        // Esperar únicamente si la transferencia Bulk OUT anterior sigue en vuelo (doble buffer asíncrono)
        if (InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0) {
            const LONGLONG preStart = GetPerfNow();
            while (InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0) {
                if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                    return false;
                }
                LONGLONG el = GetPerfNow() - preStart;
                if (el >= max600Ms) break;
                if (el < spin14Ms) Sleep(0);
                else Sleep(1);
            }
            if (InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0) {
                if (g_drv.p_CancelAsyncTransfer) {
                    if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0) != 0) {
                        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, GetBulkOutTrb(0), BT_USBD_TAG_NONE);
                    }
                    if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0) != 0) {
                        PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, GetBulkOutTrb(1), BT_USBD_TAG_NONE);
                    }
                }
                for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0; cw += 10u) {
                    Sleep(10);
                }
                SetDriverLastError(0xC00000B5u, "Timeout Bulk OUT previo (len=%u)", static_cast<unsigned>(len));
                LogError("[BT-ACL-TX] Timeout Bulk OUT previo USBD_STATUS=0xC00000B5 (len=%u, busy=%ld/%ld).",
                         static_cast<unsigned>(len),
                         InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0),
                         InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0));
                return false;
            }
        }

        // Revisar el USBD_STATUS del envío asíncrono anterior incluso cuando ya completó
        {
            LONG prevSt = InterlockedExchange(&g_drv.bulkOutStatus, 0);
            if (prevSt != 0) {
                SetDriverLastError(static_cast<u32>(prevSt),
                                   "Fallo Bulk OUT previo USBD_STATUS=0x%08X",
                                   static_cast<unsigned>(prevSt));
                LogError("[BT-ACL-TX] Fallo Bulk OUT previo USBD_STATUS=0x%08X (handle=0x%08X).",
                         static_cast<unsigned>(prevSt),
                         static_cast<unsigned>(g_drv.bulkOutHandle));
                return false;
            }
        }

        u32 slot = g_drv.bulkTxSlot & 1u;
        if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[slot], 0, 0) != 0) {
            slot ^= 1u;
            if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[slot], 0, 0) != 0) {
                LogError("[BT-ACL-TX] Ambos TRB Bulk OUT ocupados; omitiendo envio seguro.");
                return false;
            }
        }
        g_drv.bulkTxSlot = slot ^ 1u;
        memcpy(g_drv.bulkTxBuf[slot], data, len);

        UsbTrb* outTrb = GetBulkOutTrb(slot);
        outTrb->endpoint      = g_drv.bulkOutHandle;
        outTrb->buffer        = g_drv.bulkTxBuf[slot];
        outTrb->length        = len;
        outTrb->flags         = 1;
        outTrb->callback      = reinterpret_cast<u32>(OnBulkOutCompleteCb);
        outTrb->savedEndpoint = g_drv.bulkOutHandle;
        InterlockedExchange(&g_drv.bulkOutTrbGen[slot], BtCurrentAttachGen());
        // Solo los ACL (asincronos) gastan credito; los comandos HCI no.
        g_drv.bulkOutSlotHandle[slot] = asyncMode
            ? static_cast<u16>((BT_READ_LE16(data) & 0x0FFFu) + 1u) : 0u;

        InterlockedExchange(&g_drv.bulkOutStatus, 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[slot], 1);
        InterlockedExchange(&g_drv.bulkOutPending, 1);
        const u32 slotTag = (slot == 0u) ? BT_USBD_TAG_BULKOUT0 : BT_USBD_TAG_BULKOUT1;
        if (!PostBtUsbdCall(BT_USBD_OP_QUEUE_BT, g_drv.device, outTrb, slotTag)) {
            FailTaggedBtTransferFromDpc(slotTag, STATUS_UNSUCCESSFUL);
            return false;
        }

        if (asyncMode) {
            return true;
        }

        // Señalización L2CAP/AVDTP: esperar confirmación síncrona con QPC
        const LONGLONG waitStart = GetPerfNow();
        while (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[slot], 0, 0) != 0) {
            if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                return false;
            }
            LONGLONG elapsed = GetPerfNow() - waitStart;
            if (elapsed >= max600Ms) {
                break;
            }
            if (elapsed < spin6Ms) {
                Sleep(0);
            } else {
                Sleep(1);
            }
        }

        if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[slot], 0, 0) != 0) {
            if (g_drv.p_CancelAsyncTransfer && g_drv.device) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, outTrb, BT_USBD_TAG_NONE);
            }
            for (DWORD cw = 0; cw < 500u && InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[slot], 0, 0) != 0; cw += 10u) {
                Sleep(10);
            }
            SetDriverLastError(0xC00000B5u, "Timeout Bulk OUT USBD_STATUS=0xC00000B5 (len=%u)", static_cast<unsigned>(len));
            LogError("[BT-ACL-TX] Timeout enviando paquete Bulk OUT USBD_STATUS=0xC00000B5 (len=%u slot=%u handle=0x%08X).",
                     static_cast<unsigned>(len),
                     static_cast<unsigned>(slot),
                     static_cast<unsigned>(g_drv.bulkOutHandle));
            return false;
        }

        LONG txSt = InterlockedExchange(&g_drv.bulkOutStatus, 0);
        if (txSt != 0) {
            SetDriverLastError(static_cast<u32>(txSt),
                               "Fallo Bulk OUT USBD_STATUS=0x%08X",
                               static_cast<unsigned>(txSt));
            LogError("[BT-ACL-TX] Fallo Bulk OUT USBD_STATUS=0x%08X (len=%u handle=0x%08X).",
                     static_cast<unsigned>(txSt),
                     static_cast<unsigned>(len),
                     static_cast<unsigned>(g_drv.bulkOutHandle));
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        u32 exc = static_cast<u32>(GetExceptionCode());
        // CRITICO: si p_QueueAsyncTransfer lanza una excepcion (p. ej. 0xC0000005
        // durante una transicion de titulo), el TRB NO quedo encolado, asi que hay
        // que liberar AMBOS slots. Antes solo se reseteaba bulkOutPending y los dos
        // bulkOutSlotBusy quedaban en 1 para siempre -> "Ambos TRB Bulk OUT ocupados"
        // y el audio A2DP dejaba de enviar por completo (no se reconectaba).
        InterlockedExchange(&g_drv.bulkOutPending, 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[0], 0);
        InterlockedExchange(&g_drv.bulkOutSlotBusy[1], 0);
        SetDriverLastError(exc, "Excepcion en Bulk OUT: 0x%08X", static_cast<unsigned>(exc));
        LogError("[BT-ACL-TX] Excepcion en Bulk OUT: 0x%08X (slots liberados).", static_cast<unsigned>(exc));
        // El TRB nunca llego a USBD, asi que OnBulkOutCompleteCb no corre y la racha
        // de fallos no avanza. Contar aqui el fallo y, tras 3 seguidos, pedir la
        // recuperacion HCI (recoverRequested) para que el worker reinicie el
        // controlador en lugar de quedarse con el audio roto para siempre.
        if (InterlockedIncrement(&g_drv.bulkOutFailStreak) >= 3) {
            InterlockedExchange(&g_drv.bulkOutFailStreak, 0);
            InterlockedExchange(&g_drv.recoverRequested, 1);
        }
        return false;
    }
}

// Fase 2: ruta alternativa de comandos HCI por Bulk OUT (quirk o fallback si
// EP0 falla). Reutiliza el envio Bulk OUT serializado y los TRBs existentes.
static bool SubmitHciCommandBulkOut(u16 opcode, const u8* params, u8 paramLen, DWORD timeoutMs) {
    (void)timeoutMs;
    if (!g_drv.device || g_drv.bulkOutHandle == 0 || paramLen > 255u) {
        return false;
    }
    if (paramLen > 0u && !params) return false;
    g_drv.cmdBulkBuf[0] = static_cast<u8>(opcode & 0xFFu);
    g_drv.cmdBulkBuf[1] = static_cast<u8>((opcode >> 8) & 0xFFu);
    g_drv.cmdBulkBuf[2] = paramLen;
    if (paramLen > 0u) {
        memcpy(&g_drv.cmdBulkBuf[3], params, paramLen);
    }
    const u16 totalLen = static_cast<u16>(3u + paramLen);
    return SubmitAclPacketBulkOutInner(g_drv.cmdBulkBuf, totalLen, false);
}

// Politica de envio de comandos HCI: EP0 (class o vendor) o Bulk OUT segun
// quirk del adaptador, con fallback latcheado si EP0 STALLea. Timeouts
// configurables por opcode/quirk (HciUsb_CommandTimeoutMs).
static bool SubmitHciCommandByPolicy(u16 opcode, const u8* params, u8 paramLen, DWORD timeoutMs) {
    u32 quirks = 0u;
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        quirks = g_drv.adapterInfo.profile.quirks;
        LeaveCriticalSection(&g_drv.lock);
    } else {
        quirks = g_drv.adapterInfo.profile.quirks;
    }
    const u32 overrideMs = g_drv.hciCmdTimeoutOverrideMs;
    u32 calcMs = HciUsb_CommandTimeoutMs(opcode, quirks, overrideMs);
    if (overrideMs < 100u && calcMs < timeoutMs) calcMs = timeoutMs;
    if (calcMs > 10000u) calcMs = 10000u;
    timeoutMs = calcMs;

    const bool preferVendor = (quirks & BT_QUIRK_HCI_CMD_VENDOR_REQ) != 0u;
    const bool allowBulk = (quirks & BT_QUIRK_HCI_CMD_BULK_OUT) != 0u;

    // Seguridad: en CSR/Realtek/Broadcom estandar el Bulk OUT es SOLO para ACL.
    // Nunca se envia un comando HCI por Bulk OUT por timeout de EP0 salvo quirk
    // explicito (tabla de chipset o dongle.ini) o peticion dedicada de modulo.
    if (preferVendor) {
        if (SubmitHciCommandEp0Ex(opcode, params, paramLen, timeoutMs, 0x40u)) return true;
    }
    if (allowBulk) {
        if (SubmitHciCommandBulkOut(opcode, params, paramLen, timeoutMs)) return true;
    }
    return SubmitHciCommandEp0Ex(opcode, params, paramLen, timeoutMs, 0x20u);
}

static void PumpAclTx() {
    // Un error asincrono de USB no prueba que el controlador no recibio el paquete.
    for (int i = 0; i < 2; ++i) {
        const LONG lost = InterlockedExchange(&g_drv.bulkOutLostHandle[i], 0);
        if (lost != 0) g_drv.btStack.OnAclTxDropped(static_cast<u16>(lost - 1), true);
    }
    if (InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0) return;
    if (!g_drv.device || g_drv.bulkOutHandle == 0 || !g_drv.p_QueueAsyncTransfer) return;

    AclTxPacket staged;
    const LONG hHid = InterlockedCompareExchange(&g_hidTxHead, 0, 0);
    const LONG tHid = g_hidTxTail;
    const LONG hAud = InterlockedCompareExchange(&g_audioTxHead, 0, 0);
    const LONG tAud = g_audioTxTail;
    __lwsync();
    if (hHid != tHid) {
        const AclTxPacket& p = g_hidTxQ[tHid & 7];
        staged.len = p.len;
        if (staged.len > 660u) staged.len = 660u;
        memcpy(staged.data, p.data, staged.len);
        __lwsync();
        InterlockedExchange(&g_hidTxTail, tHid + 1);
    } else if (hAud != tAud) {
        const AclTxPacket& p = g_audioTxQ[tAud & 7];
        staged.len = p.len;
        if (staged.len > 660u) staged.len = 660u;
        memcpy(staged.data, p.data, staged.len);
        __lwsync();
        InterlockedExchange(&g_audioTxTail, tAud + 1);
    } else {
        return;
    }
    if (staged.len != 0u && !SubmitAclPacketBulkOutInner(staged.data, staged.len, true)) {
        g_drv.btStack.OnAclTxDropped(BT_READ_LE16(staged.data));
    }
}

static bool SubmitAclPacketBulkOut(const u8* data, u16 len, bool asyncMode) {
    // Encola sin bloquear; el worker bombea HID primero y audio despues.
    return EnqueueAcl(data, len, asyncMode);
}

static bool StackSendHciCmdBridge(u16 opcode, const u8* params, u8 paramLen) {
    // Con 4 dispositivos + audio el dongle tarda mas en aceptar comandos EP0.
    // 700 ms hacia que Create_Connection fallara y no se pudiera pasar del 2o.
    DWORD timeout = 700;
    if (opcode == HCI_OP_CREATE_CONNECTION ||
        opcode == HCI_OP_DISCONNECT ||
        opcode == HCI_OP_ACCEPT_CONN_REQ) {
        timeout = 1800;
    }
    return SubmitHciCommandByPolicy(opcode, params, paramLen, timeout);
}

static bool StackSendAclDataBridge(const u8* data, u16 len) {
    if (!data || len < 2u) return false;
    const u16 handle = static_cast<u16>(data[0] | (static_cast<u16>(data[1]) << 8)) & 0x0FFFu;
    const bool isAudio = (handle == g_drv.btStack.GetAudioAclHandle());
    return SubmitAclPacketBulkOut(data, len, isAudio);
}

static bool WaitHciCommandEvent(
    u16 expectedOpcode,
    u8* outEvt,
    u16& outEvtLen,
    bool acceptCmdStatus,
    DWORD timeoutMs
) {
    DWORD elapsed = 0;
    while (elapsed < timeoutMs) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            return false;
        }
        u8 evt[kHciEvtMaxBytes];
        u16 len = 0;
        int evBudget = 32;
        while (evBudget-- > 0 && PopHciEvent(evt, len, sizeof(evt))) {
            if (len >= 5 && evt[0] == HCI_EVT_COMMAND_COMPLETE) {
                u16 op = BT_READ_LE16(&evt[3]);
                if (op == expectedOpcode) {
                    memcpy(outEvt, evt, len);
                    outEvtLen = len;
                    return true;
                }
                g_drv.btStack.OnHciEvent(evt, len);
            } else if (acceptCmdStatus && len >= 6 && evt[0] == HCI_EVT_COMMAND_STATUS) {
                u16 op = BT_READ_LE16(&evt[4]);
                if (op == expectedOpcode) {
                    memcpy(outEvt, evt, len);
                    outEvtLen = len;
                    return true;
                }
                g_drv.btStack.OnHciEvent(evt, len);
            } else {
                // No perder eventos ACL/SSP mientras se espera un Command Complete/Status
                g_drv.btStack.OnHciEvent(evt, len);
            }
        }
        Sleep(10);
        elapsed += 10;
    }
    return false;
}

static bool SendHciCommandAndWaitComplete(
    u16 opcode,
    const u8* params,
    u8 paramLen,
    u8* outEvt,
    u16& outEvtLen,
    DWORD timeoutMs
) {
    if (!SubmitHciCommandByPolicy(opcode, params, paramLen, 800)) {
        return false;
    }
    return WaitHciCommandEvent(opcode, outEvt, outEvtLen, false, timeoutMs);
}

// Puente sincrono para BLE/SMP (HCI_LE_Encrypt, HCI_LE_Rand, etc.).
static bool BleStackSendHciCmdWait(
    u16 opcode,
    const u8* params,
    u8 paramLen,
    u8* outEvt,
    u16 outCap,
    u16* outLen,
    unsigned int timeoutMs
) {
    if (!outEvt || outCap == 0u || !outLen) return false;
    u8 evt[kHciEvtMaxBytes];
    u16 evtLen = 0;
    if (!SendHciCommandAndWaitComplete(opcode, params, paramLen, evt, evtLen, timeoutMs)) {
        return false;
    }
    if (evtLen > outCap) evtLen = outCap;
    memcpy(outEvt, evt, evtLen);
    *outLen = evtLen;
    return true;
}

static bool SendHciCommandAndWaitStatus(
    u16 opcode,
    const u8* params,
    u8 paramLen,
    u8* outStatus,
    DWORD timeoutMs
) {
    if (!SubmitHciCommandByPolicy(opcode, params, paramLen, 800)) {
        return false;
    }
    u8 evt[kHciEvtMaxBytes];
    u16 evtLen = 0;
    if (!WaitHciCommandEvent(opcode, evt, evtLen, true, timeoutMs)) {
        return false;
    }
    if (evt[0] == HCI_EVT_COMMAND_STATUS && evtLen >= 3) {
        *outStatus = evt[2];
        return true;
    }
    if (evt[0] == HCI_EVT_COMMAND_COMPLETE && evtLen >= 6) {
        *outStatus = evt[5];
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Fase 3: puentes entre el driver y los modulos BtChipsetOps. Todos corren en
// el hilo worker (contexto pasivo); ninguno hace I/O en DPC.
// ---------------------------------------------------------------------------
static bool ChipsetBridgeSendWait(void* /*user*/, u16 opcode, const u8* params, u8 paramLen,
                                  u8* outEvt, u16 outCap, u16* outLen, u32 timeoutMs) {
    u8 evt[kHciEvtMaxBytes];
    u16 len = 0;
    const bool ok = SendHciCommandAndWaitComplete(opcode, params, paramLen,
                                                  evt, len, timeoutMs ? timeoutMs : 1000u);
    if (outEvt && outCap > 0u) {
        const u16 copy = (len < outCap) ? len : outCap;
        memcpy(outEvt, evt, copy);
        if (outLen) *outLen = copy;
    } else if (outLen) {
        *outLen = 0u;
    }
    return ok;
}

static bool ChipsetBridgeSendBulkOut(void* /*user*/, u16 opcode, const u8* params, u8 paramLen) {
    // Solo los modulos que lo solicitan de forma explicita (p. ej. carga de
    // firmware dedicada). Nunca se usa por timeout de EP0 en chips estandar.
    return SubmitHciCommandBulkOut(opcode, params, paramLen, 1200u);
}

// Peticion de control que no es una orden HCI (registros y firmware de MediaTek),
// con el mismo TRB y el mismo turno. Son miles seguidas: se espera por evento.
static bool VendorControlInner(u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len, u32 timeoutMs) {
    if (!g_drv.device || g_drv.ctrlTrb.trb.endpoint == 0 || len > sizeof(g_drv.cmdBuf) ||
        InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) return false;
    for (DWORD w = 0u; InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0; w += 10u) {
        if (w >= 500u) return false;
        Sleep(10);
    }
    const bool in = (type & 0x80u) != 0u;
    if (!in && len != 0u) memcpy(g_drv.cmdBuf, buf, len);
    ResetControlTrbUsbdFields(g_drv.ctrlTrb);
    g_drv.ctrlTrb.packet.bmRequestType = type;
    g_drv.ctrlTrb.packet.bRequest      = req;
    g_drv.ctrlTrb.packet.wValue        = BT_LE16(value);
    g_drv.ctrlTrb.packet.wIndex        = BT_LE16(index);
    g_drv.ctrlTrb.packet.wLength       = BT_LE16(len);
    g_drv.ctrlTrb.trb.buffer        = len != 0u ? g_drv.cmdBuf : NULL;
    g_drv.ctrlTrb.trb.length        = len;
    g_drv.ctrlTrb.trb.flags         = 1;
    g_drv.ctrlTrb.trb.callback      = reinterpret_cast<u32>(OnControlCompleteCb);
    g_drv.ctrlTrb.trb.savedEndpoint = g_drv.ctrlTrb.trb.endpoint;
    if (in) memset(g_drv.cmdBuf, 0, len);
    InterlockedExchange(&g_drv.ctrlStatus, 0);
    InterlockedExchange(&g_drv.ctrlPending, 1);
    BtTagTrbGen(&g_drv.ctrlTrbGen);
    if (!PostBtUsbdCall(BT_USBD_OP_QUEUE_BT, g_drv.device, &g_drv.ctrlTrb, BT_USBD_TAG_CTRL)) {
        InterlockedExchange(&g_drv.ctrlPending, 0);
        return false;
    }
    const u32 t0 = AnyLink_NowMs();
    bool cancelled = false;
    while (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) return false;
        const u32 spent = AnyLink_NowMs() - t0;
        if (spent >= timeoutMs + 500u) return false;
        if (spent >= timeoutMs && !cancelled) {
            cancelled = true;
            PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
        }
        LONGLONG t = -100000LL;     // 10 ms
        KeWaitForSingleObject(&g_btCtrlEvent, 0u, 0u, FALSE, &t);
    }
    if (cancelled) return false;
    if (InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0) != 0) {
        ResetEndpointSerialized(g_drv.device, g_drv.ctrlTrb.trb.endpoint);
        return false;
    }
    if (in && len != 0u) memcpy(buf, g_drv.cmdBuf, len);
    return true;
}

static bool ChipsetBridgeVendorControl(void* /*user*/, u8 type, u8 req, u16 value, u16 index,
                                       u8* buf, u16 len, u32 timeoutMs) {
    static bool s_eventReady = false;       // solo el worker
    Health_Beat(HT_BT, "firmware del adaptador");
    EnsureHciCmdCs();
    EnterCriticalSection(&g_hciCmdCs);
    if (!s_eventReady) KeInitializeEvent(&g_btCtrlEvent, 1u, FALSE);
    s_eventReady = true;
    InterlockedExchange(&g_btCtrlEventWanted, 1);
    const bool ok = VendorControlInner(type, req, value, index, buf, len, timeoutMs);
    InterlockedExchange(&g_btCtrlEventWanted, 0);
    LeaveCriticalSection(&g_hciCmdCs);
    return ok;
}

static bool ChipsetBridgePopVendorEvent(void* /*user*/, u8 wanted, u8* out, u16 cap) {
    u8 evt[kHciEvtMaxBytes];
    u16 len = 0;
    for (int i = 0; i < 64 && PopHciEvent(evt, len, sizeof(evt)); ++i) {
        if (len >= 2u && evt[0] == wanted) {
            memset(out, 0, cap);
            memcpy(out, evt, len < cap ? len : cap);
            return true;
        }
        g_drv.btStack.OnHciEvent(evt, len);     // no era para el cargador: no se pierde
    }
    return false;
}

static void ChipsetBridgeDelay(void* /*user*/, u32 ms) {
    Health_Beat(HT_BT, "firmware del adaptador");
    if (ms > 0u) Sleep(ms);
}

static void ChipsetBridgeDelayUs(void* /*user*/, u32 us) { WifiPort_DelayUs(us); }

// Datos comunes a todos los modulos: identidad, carpeta, dongle.ini y puentes. ctx
// guarda punteros a dp.
static bool FillChipsetContext(BtChipsetContext& ctx, DongleIniProfile& dp) {
    memset(&ctx, 0, sizeof(ctx));
    ctx.vendorId       = g_drv.adapterInfo.vendorId;
    ctx.productId      = g_drv.adapterInfo.productId;
    ctx.quirks         = g_drv.adapterInfo.profile.quirks;
    ctx.appsDir        = g_drv.appsDir;
    ctx.sendHciCmdWait = ChipsetBridgeSendWait;
    ctx.sendHciBulkOut = ChipsetBridgeSendBulkOut;
    ctx.vendorControl  = ChipsetBridgeVendorControl;
    ctx.popVendorEvent = ChipsetBridgePopVendorEvent;
    ctx.delayMs        = ChipsetBridgeDelay;
    ctx.delayUs        = ChipsetBridgeDelayUs;
    if (!DongleIni_FindCached(ctx.vendorId, ctx.productId, &dp)) return false;
    ctx.quirks |= dp.quirks;
    ctx.fwOverride = dp.firmware[0] ? dp.firmware : NULL;
    ctx.cfgOverride = dp.config[0] ? dp.config : NULL;
    ctx.initDelayMs = dp.initDelayMs;
    ctx.aclMtuOverride = dp.aclMtuOverride;
    return true;
}

static void PublishFirmwareState(const BtChipsetContext& ctx) {
    EnterCriticalSection(&g_drv.lock);
    g_drv.adapterInfo.firmwareState = ctx.firmwareState;
    _snprintf(g_drv.adapterInfo.firmwareFile, sizeof(g_drv.adapterInfo.firmwareFile) - 1u,
              "%s", ctx.firmwareFile);
    g_drv.adapterInfo.firmwareFile[sizeof(g_drv.adapterInfo.firmwareFile) - 1u] = '\0';
    _snprintf(g_drv.adapterInfo.firmwareConfigFile, sizeof(g_drv.adapterInfo.firmwareConfigFile) - 1u,
              "%s", ctx.firmwareConfigFile);
    g_drv.adapterInfo.firmwareConfigFile[sizeof(g_drv.adapterInfo.firmwareConfigFile) - 1u] = '\0';
    _snprintf(g_drv.adapterInfo.reasonText, sizeof(g_drv.adapterInfo.reasonText) - 1u,
              "%s", ctx.reason);
    g_drv.adapterInfo.reasonText[sizeof(g_drv.adapterInfo.reasonText) - 1u] = '\0';
    LeaveCriticalSection(&g_drv.lock);
}

static void ReportFirmwareFailure(const BtChipsetContext& ctx) {
    char stText[96];
    const bool missing = (ctx.firmwareState == BTC_FW_MISSING);
    _snprintf(stText, sizeof(stText) - 1u, "%s: %s",
              missing ? "FIRMWARE MISSING" : "FIRMWARE FAILED",
              ctx.firmwareFile[0] ? ctx.firmwareFile : "(desconocido)");
    stText[sizeof(stText) - 1u] = '\0';
    SetAdapterDiagStatus(stText, ctx.reason[0] ? ctx.reason : "Firmware load failed");
    EnterCriticalSection(&g_drv.lock);
    g_drv.adapterInfo.hciReady = false;
    LeaveCriticalSection(&g_drv.lock);
    InterlockedExchange(&g_drv.adapterChangedForUi, 1);
    if (missing) ShowConsoleNotification(LT(LT_BT_FIRMWARE_MISSING));
    LogError("[BT-FW] %s (%s)", stText, ctx.reason);
    if (missing) {
        LogError("[BT-FW] Para arreglarlo: instala el firmware desde el Manager, o copia %s del paquete de AnyLink a "
                 "la carpeta firmware, y vuelve a enchufar el adaptador.", ctx.firmwareFile);
    }
}

static bool RunHciInitializationSequenceInner() {
    InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
    // Los clones CSR 4.0 Mini (0A12:0001) suelen tardar más en responder tras el
    // attach USB; darles margen extra evita el "BT adapter not ready" (issue #31).
    // Ademas se agrega un asentamiento extra post-AddDevice antes del primer
    // HCI_Reset para no competir con la instalacion de hooks de voz de AmpJack.
    const bool isCsrClone = (g_drv.adapterInfo.profile.quirks & BT_QUIRK_CSR_FAKE_CLONE) != 0;
    const bool isRealtekAdapter =
        (g_drv.adapterInfo.profile.family == CHIPSET_REALTEK) ||
        (g_drv.adapterInfo.manufacturerId == 0x005Du) ||
        (g_drv.adapterInfo.vendorId == 0x0BDAu);
    const uint32_t curRecoverCycles =
        static_cast<uint32_t>(InterlockedCompareExchange(&g_btRecoverCycles, 0, 0));
    const uint32_t extraSettleMs = BtRecover_PostAddExtraSettleMs(curRecoverCycles);
    Sleep(ResolveInitDelayMs(g_drv.adapterInfo.vendorId, g_drv.adapterInfo.productId));
    Sleep(extraSettleMs);
    if (InterlockedCompareExchange(&g_drv.hciInitRetries, 0, 0) == 0) {
        LogInfo("[BT] Asentamiento post-AddDevice extra (%u ms, ciclos=%u) aplicado antes del primer HCI_Reset.",
                static_cast<unsigned>(extraSettleMs), static_cast<unsigned>(curRecoverCycles));
    }
    FlushHciEvents();

    BtChipsetContext ctx;
    DongleIniProfile dp;
    const bool hasDp = FillChipsetContext(ctx, dp);
    const char* famOverride = (hasDp && dp.family[0]) ? dp.family : NULL;

    // MediaTek: su ROM puede no contestar a HCI hasta tener el firmware.
    bool loadedBeforeReset = false;
    if (g_drv.adapterInfo.firmwareState != BT_FW_LOADED &&
        BtChipset_LoadsBeforeReset(ctx.vendorId, ctx.productId, famOverride)) {
        SetAdapterDiagStatus("INIT: MediaTek firmware", "");
        kBtChipsetMediatek.apply_quirks(&ctx);
        if (!kBtChipsetMediatek.load_firmware(&ctx)) {
            if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) return false;
            PublishFirmwareState(ctx);
            ReportFirmwareFailure(ctx);
            return false;
        }
        loadedBeforeReset = ctx.firmwareState == BTC_FW_LOADED;
        FlushHciEvents();
    }

    u8 evt[kHciEvtMaxBytes];
    u16 evtLen = 0;

    // a) HCI_Reset (0x0C03) con espera Realtek, diagnostico y recuperacion.
    //    - CLEAR_FEATURE(HALT) + UsbdResetEndpoint@892 + SET_CONFIGURATION(0)->(1): 1 intento.
    //    - En Realtek tras warm reboot: 1 intento LE_Set_Scan_Enable(0) + drop_fw (0xFC66).
    //    - Si tras ello HCI_Reset sigue devolviendo 0xC0000120 o 0xC0051005:
    //      UsbdResetDevice quirurgico sobre el nodo BT verificado + asentamiento
    //      + reintento, hasta 3 ciclos automaticos.
    bool resetOk = false;
    bool lastEp0Ok = false;
    bool kickRecoveryUsed = false;
    bool rtlDropFwUsed = false;
    int attemptsThisPass = 0;
    const int maxResetAttempts = isCsrClone ? 7 : 5;
    const LONG kStCancelled  = static_cast<LONG>(0xC0000120L);
    const LONG kStStallPid   = static_cast<LONG>(0xC0051004L);
    const LONG kStDevNotResp = static_cast<LONG>(0xC0051005L);
    const LONG kStUsbError   = static_cast<LONG>(0xC0051011L);
    while (!resetOk) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
            g_drv.device == NULL) {
            LogError("[BT] HCI_Reset abortado: adaptador retirado, apagado o ausente.");
            break;
        }
        ++attemptsThisPass;
        lastEp0Ok = SubmitHciCommandByPolicy(HCI_OP_RESET_CTRL, NULL, 0, 2000);
        if (lastEp0Ok && WaitHciCommandEvent(HCI_OP_RESET_CTRL, evt, evtLen, false, 1200)) {
            if (evtLen >= 6 && evt[5] == 0x00u) {
                resetOk = true;
                break;
            }
        }
        const LONG ctrlSt = InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0);
        const bool ep0Stuck = !lastEp0Ok &&
            (ctrlSt == kStCancelled || ctrlSt == kStStallPid ||
             ctrlSt == kStDevNotResp || ctrlSt == kStUsbError);

        if (attemptsThisPass == 1) {
            LogInfo("[BT] HCI_Reset intento 1 sin respuesta (ep0=%d ctrlSt=0x%08X intrArmed=%ld evt=%ld/%ld); "
                    "aplicando CLEAR_FEATURE(HALT)+ResetEndpoint en EP 0x%02X...",
                    lastEp0Ok ? 1 : 0,
                    static_cast<unsigned>(ctrlSt),
                    InterlockedCompareExchange(&g_drv.intrArmed, 0, 0),
                    LfLoad(&g_btRx->evtCons),
                    LfLoad(&g_btRx->evtProd),
                    static_cast<unsigned>(g_drv.adapterInfo.intrInAddr));
            SubmitClearEndpointHalt(g_drv.adapterInfo.intrInAddr);
            ResetEndpointSerialized(g_drv.device, g_drv.intrTrb.endpoint);
            if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
                RequestArmInterruptInFromWorker();
            }
        } else if (attemptsThisPass == 3 && !ep0Stuck) {
            if (SendHciCommandAndWaitComplete(HCI_OP_READ_LOCAL_VER, NULL, 0, evt, evtLen, 1000) &&
                evtLen >= 14 && evt[5] == 0x00u) {
                LogInfo("[BT] Controlador respondio a Read_Local_Version tras HCI_Reset silencioso; continuando.");
                resetOk = true;
                break;
            }
        }

        if (ep0Stuck && !kickRecoveryUsed && ctrlSt != kStDevNotResp && ctrlSt != kStUsbError) {
            // Intento UNICO (no 5): CLEAR_FEATURE(HALT) + SET_CONFIGURATION(0)->(1) + ResetEndpoint.
            // Para 0xC0000120 (cancelado) y 0xC0051004 (STALL_PID en CSR8510 #43).
            // Con 0xC0051005/0xC0051011 el kick tambien falla; se pasa directo al reset quirurgico.
            kickRecoveryUsed = true;
            LogInfo("[BT] EP0 devolvio 0x%08X tras HCI_Reset; intento unico CLEAR_FEATURE(HALT)+SET_CONFIGURATION(0->1)...",
                    static_cast<unsigned>(ctrlSt));
            SubmitClearEndpointHalt(g_drv.adapterInfo.intrInAddr);
            ResetEndpointSerialized(g_drv.device, g_drv.intrTrb.endpoint);
            if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
                RequestArmInterruptInFromWorker();
            }
            if (ReissueSetConfigurationEp0()) {
                LogInfo("[BT] SET_CONFIGURATION(0->1) de recuperacion OK; reintentando HCI_Reset.");
                if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
                    RequestArmInterruptInFromWorker();
                }
            } else {
                LogError("[BT] SET_CONFIGURATION(0->1) de recuperacion fallo (ctrlSt=0x%08X).",
                         static_cast<unsigned>(InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0)));
            }
            attemptsThisPass = 0; // nueva pasada tras el kick unico
            Sleep(150u);
            continue;
        }

        if (ep0Stuck && ctrlSt != kStDevNotResp && ctrlSt != kStUsbError &&
            BtRecover_ShouldTryRealtekDropFw(isRealtekAdapter, kickRecoveryUsed, rtlDropFwUsed)) {
            rtlDropFwUsed = true;
            LogInfo("[BT-RECOVER] Realtek EP0 atascado tras warm reboot (ctrlSt=0x%08X); "
                    "enviando drop_fw 0xFC66...",
                    static_cast<unsigned>(ctrlSt));
            if ((ctx.quirks & BT_QUIRK_DISABLE_BLE) == 0u) {
                static const u8 kDisableLeScan[2] = { 0x00u, 0x00u };
                SubmitHciCommandEp0(0x200Cu, kDisableLeScan, 2u, 600u);
                Sleep(50u);
            }
            const bool dropOk = SubmitHciCommandEp0(0xFC66u, NULL, 0u, 600u);
            LogInfo("[BT-RECOVER] Realtek drop_fw (0xFC66) ep0=%d; esperando 250 ms para retorno a ROM...",
                    dropOk ? 1 : 0);
            Sleep(250u);
            FlushHciEvents();
            ResetEndpointSerialized(g_drv.device, g_drv.intrTrb.endpoint);
            if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
                RequestArmInterruptInFromWorker();
            }
            attemptsThisPass = 0;
            continue;
        }

        if (ep0Stuck && (kickRecoveryUsed || ctrlSt == kStDevNotResp || ctrlSt == kStUsbError)) {
            if (ctrlSt == kStDevNotResp || ctrlSt == kStUsbError) {
                LogInfo("[BT-RECOVER] Primer HCI_Reset fallo con 0x%08X: reset quirurgico inmediato "
                        "(se omite CLEAR_FEATURE/SET_CONFIGURATION).",
                        static_cast<unsigned>(ctrlSt));
            }
            // Serializacion universal BT <-> ENET con el unico propietario
            // atomico NONE/BT/ENET: se adquiere antes de resetear y se libera
            // al terminar (pausa 1.5 s solo si este reset se emitio de verdad).
            UsbColdOwnerHold coldHold(USB_COLD_OWNER_BT);
            if (!coldHold.AcquireWait(3000u)) {
                coldHold.Release();
                LogInfo("[BT-RECOVER] Turno USB ocupado por ENET-COLD; reset BT diferido sin consumir ciclo.");
                return false;
            }
            if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
                BtGetActiveDevice() == NULL) {
                coldHold.Release();
                return false;
            }
            uint32_t globalCycle = 0u;
            if (!BtTryConsumeRecoverCycle(globalCycle)) {
                LogError("[BT-RECOVER] Tope 3/3 de ciclos agotado: UsbdResetDevice detenido por completo.");
                coldHold.Release();
                break;
            }
            void* activeNode = BtGetActiveDevice();
            void* resetNode = activeNode;
            if (BtRecoverResetPolicy::ShouldRelocateBeforeReset(globalCycle)) {
                // Ciclos 2/3 y 3/3: re-localizar pasivamente el PortNode vigente
                // (RootHub -> PortNode) antes del reset; nunca reutilizar a ciegas
                // un puntero que pudo quedar obsoleto tras el ciclo anterior.
                void* located = FindCurrentVerifiedBtResetNode();
                if (located != NULL) {
                    resetNode = located;
                    LogInfo("[BT-RECOVER] Ciclo %u/3: PortNode re-localizado pasivamente "
                            "RootHub->PortNode: activo=%p vigente=%p gen=%u.",
                            static_cast<unsigned>(globalCycle), activeNode, resetNode,
                            static_cast<unsigned>(BtCurrentAttachGen()));
                } else {
                    LogInfo("[BT-RECOVER] Ciclo %u/3: sin PortNode nuevo verificable; "
                            "se mantiene el nodo activo %p (gen=%u).",
                            static_cast<unsigned>(globalCycle), activeNode,
                            static_cast<unsigned>(BtCurrentAttachGen()));
                }
            }
            if (!g_drv.p_ResetDevice || !IsVerifiedBtResetNode(resetNode)) {
                LogError("[BT-RECOVER] Nodo no verificado como dongle BT (nodo=%p); se cancela reset quirurgico.",
                         resetNode);
                coldHold.Release();
                break;
            }
            LogInfo("[BT-RECOVER] Ciclo %u/3: UsbdResetDevice quirurgico sobre nodo BT verificado "
                    "VID=%04X:%04X nodo=%p (ctrlSt=0x%08X)...",
                    static_cast<unsigned>(globalCycle),
                    static_cast<unsigned>(g_drv.adapterInfo.vendorId),
                    static_cast<unsigned>(g_drv.adapterInfo.productId),
                    resetNode,
                    static_cast<unsigned>(ctrlSt));
            HoldComboWifi(g_drv.adapterInfo.vendorId, g_drv.adapterInfo.productId);
            const uint32_t genBeforeReset = static_cast<uint32_t>(BtCurrentAttachGen());
            const bool resetExecuted = ResetDeviceSerialized(resetNode);
            if (resetExecuted) coldHold.MarkReset();
            const uint32_t waitLimit = BtRecoverResetPolicy::ReenumWaitLimit(resetExecuted);
            LogInfo("[BT-RECOVER] UsbdResetDevice ciclo %u/3 ejecutado=%d; esperando AddDevice "
                    "hasta %u ms (poll %u ms, gen=%u)...",
                    static_cast<unsigned>(globalCycle), resetExecuted ? 1 : 0,
                    static_cast<unsigned>(waitLimit),
                    static_cast<unsigned>(BT_RECOVER_REENUM_POLL_MS),
                    static_cast<unsigned>(genBeforeReset));
            uint32_t waited = 0u;
            bool reenum = false;
            while (waited < waitLimit) {
                if (InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) break;
                // Atender AddDevice rechazados/pendientes sin bloquear el worker.
                DrainDeferredAddRejects();
                if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) {
                    ServicePendingBtAddDevice();
                }
                const uint32_t genNow = static_cast<uint32_t>(BtCurrentAttachGen());
                if (BtRecover_ReenumDetected(genBeforeReset, genNow) && BtGetActiveDevice() != NULL) {
                    reenum = true;
                    break;
                }
                if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) {
                    InterlockedExchange(&g_drv.hciInitRetries, 0);
                    LogInfo("[BT-RECOVER] AddDevice nuevo pendiente durante la espera de re-enumeracion; "
                            "saliendo a transicion limpia sin FAST_PROBE.");
                    coldHold.Release();
                    return false;
                }
                if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0) {
                    // RemoveDevice del nodo anterior ya llego: no esperar mas.
                    break;
                }
                Sleep(BT_RECOVER_REENUM_POLL_MS);
                waited += BT_RECOVER_REENUM_POLL_MS;
                DrainDeferredAddRejects();
                if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) {
                    ServicePendingBtAddDevice();
                    const uint32_t genAfter = static_cast<uint32_t>(BtCurrentAttachGen());
                    if (BtRecover_ReenumDetected(genBeforeReset, genAfter) &&
                        BtGetActiveDevice() != NULL) {
                        reenum = true;
                        break;
                    }
                }
            }
            if (reenum) {
                InterlockedExchange(&g_drv.resetReenumPending, 0);
                InterlockedExchange(&g_drv.hciInitRetries, 0);
                LogInfo("[BT-RECOVER] Nuevo nodo re-enumerado durante la espera (gen %u -> %u); "
                        "continuando init HCI directo sin FAST_PROBE.",
                        static_cast<unsigned>(genBeforeReset),
                        static_cast<unsigned>(BtCurrentAttachGen()));
                coldHold.Release();
                return false;
            }
            InterlockedExchange(&g_drv.resetReenumPending, 0);
            if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
                LogInfo("[BT-RECOVER] Nodo anterior retirandose tras reset; init HCI continuara en el "
                        "nodo nuevo sin FAST_PROBE.");
                coldHold.Release();
                return false;
            }
            const void* activeAfterWait = BtGetActiveDevice();
            const bool activeChanged = (activeAfterWait != resetNode);
            if (activeAfterWait == NULL) {
                // Si no se confirmo el reset, re-sondear por Direct attach.
                if (!resetExecuted) {
                    InterlockedExchange(&g_drv.coldDirectAttachPending, 1);
                    InterlockedExchange(&g_drv.nextColdProbeMs, static_cast<LONG>(AnyLink_NowMs()));
                }
                LogError("[BT-RECOVER] Adaptador ausente tras margen de re-enumeracion (%u ms); "
                         "la secuencia se reanudara al reconectar.",
                         static_cast<unsigned>(waitLimit));
                coldHold.Release();
                return false;
            }
            if (activeChanged) {
                LogInfo("[BT-RECOVER] Nuevo nodo BT re-enumerado tras reset USB; se reanuda la "
                        "inicializacion sin FAST_PROBE.");
                coldHold.Release();
                return false;
            }
            if (BtRecoverResetPolicy::ShouldForceDetachAfterWait(
                    false, activeChanged, waited, resetExecuted)) {
                // Sin re-enumeracion durante la ventana:
                // cerrar limpiamente el nodo obsoleto y ejecutar Direct attach
                // validado (nuevo attachGen + endpoints Bulk/Interrupt), sin
                // agotar el tope estricto 3/3 ni bloquear al worker.
                void* dropNode = BtGetActiveDevice();
                g_drv.forceDetachDevice = dropNode;
                g_drv.forceDetachAtMs = AnyLink_NowMs();
                InterlockedExchange(&g_drv.coldDirectAttachPending, 1);
                InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
                InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_SURGICAL_RESET));
                InterlockedExchange(&g_drv.hciInitRetries, 0);
                InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
                InterlockedExchange(&g_drv.recoverRequested, 0);
                LogInfo("[BT-RECOVER] Ciclo %u/3: reset ejecutado=%d sin AddDevice en %u ms; "
                        "cierre limpio del nodo obsoleto %p y Direct attach validado.",
                         static_cast<unsigned>(globalCycle), resetExecuted ? 1 : 0,
                        static_cast<unsigned>(waited), dropNode);
                coldHold.Release();
                return false;
            }
            FlushHciEvents();
            if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
                RequestArmInterruptInFromWorker();
            }
            attemptsThisPass = 0;
            Sleep(200u);
            coldHold.Release();
            continue;
        }

        if (attemptsThisPass >= maxResetAttempts) break;
        Sleep(200u);
    }
    if (!resetOk) {
        SetAdapterDiagStatus("INIT: HCI_Reset failed", "Controller did not answer HCI_Reset (0x0C03)");
        LogError("[BT] HCI_Reset (0x0C03) sin respuesta (ep0=%d ctrlSt=0x%08X intrArmed=%ld).",
                 lastEp0Ok ? 1 : 0,
                 static_cast<unsigned>(InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0)),
                 InterlockedCompareExchange(&g_drv.intrArmed, 0, 0));
        return false;
    }
    LogInfo("[BT] HCI_Reset (0x0C03) OK.");

    // b) HCI_Read_Local_Version_Information (0x1001) antes de cargar firmware para
    // detectar fabricante/subversion (ej. Realtek no listado por VID/PID).
    u8 hciVer = 0u;
    u16 hciRev = 0u, mfgId = 0u, lmpSub = 0u;
    bool gotVer = false;
    if (SendHciCommandAndWaitComplete(HCI_OP_READ_LOCAL_VER, NULL, 0, evt, evtLen, 1200) &&
        evtLen >= 14 && evt[5] == 0x00u) {
        hciVer         = evt[6];
        hciRev         = BT_READ_LE16(&evt[7]);
        u8 lmpVer      = evt[9];
        mfgId          = BT_READ_LE16(&evt[10]);
        lmpSub         = BT_READ_LE16(&evt[12]);
        gotVer         = true;

        EnterCriticalSection(&g_drv.lock);
        g_drv.adapterInfo.hciVersion     = hciVer;
        g_drv.adapterInfo.hciRevision    = hciRev;
        g_drv.adapterInfo.lmpVersion     = lmpVer;
        g_drv.adapterInfo.manufacturerId = mfgId;
        g_drv.adapterInfo.lmpSubversion  = lmpSub;
        _snprintf(g_drv.adapterInfo.hciVersionStr, sizeof(g_drv.adapterInfo.hciVersionStr),
                  "%s", HciVersionToString(hciVer));
        g_drv.adapterInfo.hciVersionStr[sizeof(g_drv.adapterInfo.hciVersionStr) - 1] = '\0';
        g_drv.adapterInfo.preHciVersion      = hciVer;
        g_drv.adapterInfo.preLmpVersion      = lmpVer;
        g_drv.adapterInfo.preHciRevision     = hciRev;
        g_drv.adapterInfo.preManufacturerId  = mfgId;
        g_drv.adapterInfo.preLmpSubversion   = lmpSub;
        const char* famTxt = "Generic";
        if (mfgId == 0x005Du || g_drv.adapterInfo.profile.family == CHIPSET_REALTEK) famTxt = "Realtek";
        else if (g_drv.adapterInfo.profile.family == CHIPSET_BROADCOM) famTxt = "Broadcom";
        else if (g_drv.adapterInfo.profile.family == CHIPSET_INTEL) famTxt = "Intel";
        else if (g_drv.adapterInfo.profile.family == CHIPSET_BARROT) famTxt = "Barrot";
        else if (g_drv.adapterInfo.profile.family == CHIPSET_CSR) famTxt = "CSR";
        _snprintf(g_drv.adapterInfo.chipsetFamily, sizeof(g_drv.adapterInfo.chipsetFamily) - 1, "%s", famTxt);
        g_drv.adapterInfo.chipsetFamily[sizeof(g_drv.adapterInfo.chipsetFamily) - 1] = '\0';
        LeaveCriticalSection(&g_drv.lock);

        LogInfo("[BT] HCI Version: %s (0x%02X rev 0x%04X) | Manufacturer: 0x%04X lmpSub=0x%04X",
                HciVersionToString(hciVer),
                static_cast<unsigned>(hciVer),
                static_cast<unsigned>(hciRev),
                static_cast<unsigned>(mfgId),
                static_cast<unsigned>(lmpSub));
    } else {
        LogError("[BT] HCI_Read_Local_Version_Information (0x1001) fallo.");
        SetAdapterDiagStatus("INIT: Read_Local_Version failed", "Controller answered HCI_Reset but not 0x1001");
    }

    // Fase 3: seleccion de modulo BtChipsetOps (btrtl/btbcm/btintel/btmtk/
    // generic_quirks) y carga de firmware por streaming dentro del modulo.
    ctx.hciVersion     = hciVer;
    ctx.lmpVersion     = g_drv.adapterInfo.lmpVersion;
    ctx.hciRevision    = hciRev;
    ctx.manufacturerId = mfgId;
    ctx.lmpSubversion  = lmpSub;
    const BtChipsetOps* chipOps = loadedBeforeReset ? &kBtChipsetMediatek : BtChipset_Select(&ctx, famOverride);
    if (!chipOps) chipOps = &kBtChipsetGenericQuirks;
    chipOps->apply_quirks(&ctx);
    if (gotVer && ctx.familyId == BTCHIP_CSR && ctx.vendorId == 0x0A12u && ctx.productId == 0x0001u &&
        BtChipset_IsCsrFake(mfgId, hciVer, hciRev, lmpSub, g_drv.adapterInfo.bcdDevice)) {
        ctx.quirks |= BT_QUIRK_NO_FILTER_CLEAR;
        LogInfo("[BT] 0A12:0001 no es un CSR original (bcdDevice=%04X): se omite Set_Event_Filter.",
                static_cast<unsigned>(g_drv.adapterInfo.bcdDevice));
    }

    EnterCriticalSection(&g_drv.lock);
    g_drv.adapterInfo.profile.quirks = ctx.quirks;
    g_drv.adapterInfo.quirks = ctx.quirks;
    if (ctx.familyName[0]) {
        _snprintf(g_drv.adapterInfo.chipsetFamily, sizeof(g_drv.adapterInfo.chipsetFamily) - 1u,
                  "%s", ctx.familyName);
        g_drv.adapterInfo.chipsetFamily[sizeof(g_drv.adapterInfo.chipsetFamily) - 1u] = '\0';
    }
    LeaveCriticalSection(&g_drv.lock);

    const u16 aclMtuOverride = ctx.aclMtuOverride;
    LogInfo("[BT] Modulo chipset=%s (%s) VID=%04X:%04X mfg=0x%04X lmpSub=0x%04X quirks=0x%08X dongle.ini=%d",
            chipOps->name, ctx.familyName, static_cast<unsigned>(ctx.vendorId),
            static_cast<unsigned>(ctx.productId), static_cast<unsigned>(ctx.manufacturerId),
            static_cast<unsigned>(ctx.lmpSubversion), static_cast<unsigned>(ctx.quirks),
            hasDp ? 1 : 0);

    // Tras un HCI_Reset/recovery, los controladores con firmware descargado
    // (p.ej. Realtek RTL8761BU -> lmpSub=0xD922 hciRev=0xDFC6) siguen
    // reportando la version post-FW. Reutilizar ese estado valido evita marcar
    // "sin mapeo de firmware", recargar firmware o perder el enlace activo.
    bool postFwReuse =
        (g_drv.adapterInfo.firmwareState == BT_FW_LOADED) &&
        (g_drv.adapterInfo.postLmpSubversion != 0u || g_drv.adapterInfo.postHciRevision != 0u) &&
        g_drv.adapterInfo.postLmpSubversion == lmpSub &&
        g_drv.adapterInfo.postHciRevision == hciRev &&
        g_drv.adapterInfo.postManufacturerId == mfgId;
    bool knownPostFwAlreadyActive = false;
    // Firma post-FW conocida del RTL8761BU: si el dongle ya viene con el
    // firmware activo (arranque tibio o recovery), no intentar subirlo otra vez.
    if (!postFwReuse && chipOps == &kBtChipsetRealtek &&
        mfgId == 0x005Du && lmpSub == 0xD922u && hciRev == 0xDFC6u) {
        knownPostFwAlreadyActive = true;
        postFwReuse = true;
    }
    bool fwOk = true;
    if (postFwReuse) {
        ctx.firmwareState = BTC_FW_LOADED;
        ctx.postHciVersion = hciVer;
        ctx.postLmpVersion = g_drv.adapterInfo.lmpVersion;
        ctx.postHciRevision = hciRev;
        ctx.postManufacturerId = mfgId;
        ctx.postLmpSubversion = lmpSub;
        if (knownPostFwAlreadyActive) {
            _snprintf(ctx.firmwareFile, sizeof(ctx.firmwareFile) - 1u, "%s",
                      "rtl8761bu_fw.bin");
        } else {
            _snprintf(ctx.firmwareFile, sizeof(ctx.firmwareFile) - 1u, "%s",
                      g_drv.adapterInfo.firmwareFile);
        }
        ctx.firmwareFile[sizeof(ctx.firmwareFile) - 1u] = '\0';
        _snprintf(ctx.reason, sizeof(ctx.reason) - 1u,
                  "Post-FW ya activo (reutilizado sin recargar)");
        ctx.reason[sizeof(ctx.reason) - 1u] = '\0';
        LogInfo("[BT-RECOVER] Estado post-FW reutilizado [%s]: hci=0x%02X rev=0x%04X lmpSub=0x%04X (sin recargar firmware).",
                chipOps->name, static_cast<unsigned>(hciVer),
                static_cast<unsigned>(hciRev), static_cast<unsigned>(lmpSub));
    } else if (!loadedBeforeReset) {
        fwOk = chipOps->load_firmware(&ctx);
    }
    PublishFirmwareState(ctx);
    if (!fwOk) {
        ReportFirmwareFailure(ctx);
        return false;
    }

    if (ctx.firmwareState == BTC_FW_LOADED) {
        if (!postFwReuse && !chipOps->post_reset(&ctx)) {
            EnterCriticalSection(&g_drv.lock);
            g_drv.adapterInfo.hciReady = false;
            g_drv.adapterInfo.firmwareState = BT_FW_FAILED;
            g_drv.adapterInfo.postHciVersion = ctx.postHciVersion;
            g_drv.adapterInfo.postLmpVersion = ctx.postLmpVersion;
            g_drv.adapterInfo.postHciRevision = ctx.postHciRevision;
            g_drv.adapterInfo.postManufacturerId = ctx.postManufacturerId;
            g_drv.adapterInfo.postLmpSubversion = ctx.postLmpSubversion;
            _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1u,
                      "FIRMWARE FAILED: %s", ctx.firmwareFile[0] ? ctx.firmwareFile : "(desconocido)");
            g_drv.adapterInfo.statusText[sizeof(g_drv.adapterInfo.statusText) - 1u] = '\0';
            _snprintf(g_drv.adapterInfo.reasonText, sizeof(g_drv.adapterInfo.reasonText) - 1u,
                      "%s", ctx.reason);
            g_drv.adapterInfo.reasonText[sizeof(g_drv.adapterInfo.reasonText) - 1u] = '\0';
            LeaveCriticalSection(&g_drv.lock);
            InterlockedExchange(&g_drv.adapterChangedForUi, 1);
            LogError("[BT-FW] Post-reset fallo tras %s: %s", ctx.firmwareFile, ctx.reason);
            return false;
        }
        hciVer = ctx.postHciVersion;
        hciRev = ctx.postHciRevision;
        mfgId  = ctx.postManufacturerId;
        lmpSub = ctx.postLmpSubversion;
        const u16 preRev = g_drv.adapterInfo.preHciRevision;
        const u16 preSub = g_drv.adapterInfo.preLmpSubversion;
        const bool verChanged = (hciRev != preRev) || (lmpSub != preSub) ||
                                (hciVer != g_drv.adapterInfo.preHciVersion);
        EnterCriticalSection(&g_drv.lock);
        g_drv.adapterInfo.hciVersion     = hciVer;
        g_drv.adapterInfo.hciRevision    = hciRev;
        g_drv.adapterInfo.lmpVersion     = ctx.postLmpVersion;
        g_drv.adapterInfo.manufacturerId = mfgId;
        g_drv.adapterInfo.lmpSubversion  = lmpSub;
        g_drv.adapterInfo.postHciVersion = ctx.postHciVersion;
        g_drv.adapterInfo.postLmpVersion = ctx.postLmpVersion;
        g_drv.adapterInfo.postHciRevision = ctx.postHciRevision;
        g_drv.adapterInfo.postManufacturerId = ctx.postManufacturerId;
        g_drv.adapterInfo.postLmpSubversion = ctx.postLmpSubversion;
        g_drv.adapterInfo.firmwareState  = BT_FW_LOADED;
        _snprintf(g_drv.adapterInfo.hciVersionStr, sizeof(g_drv.adapterInfo.hciVersionStr) - 1u,
                  "%s", HciVersionToString(hciVer));
        g_drv.adapterInfo.hciVersionStr[sizeof(g_drv.adapterInfo.hciVersionStr) - 1u] = '\0';
        _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1u,
                  "INIT: firmware loaded, configuring HCI");
        _snprintf(g_drv.adapterInfo.reasonText, sizeof(g_drv.adapterInfo.reasonText) - 1u,
                  verChanged ? "FW version changed" : "FW version unchanged (already active?)");
        LeaveCriticalSection(&g_drv.lock);
        LogInfo("[BT] Post-FW [%s]: hci=0x%02X rev=0x%04X lmpSub=0x%04X changed=%d",
                chipOps->name, static_cast<unsigned>(hciVer),
                static_cast<unsigned>(hciRev), static_cast<unsigned>(lmpSub),
                verChanged ? 1 : 0);
    } else {
        EnterCriticalSection(&g_drv.lock);
        g_drv.adapterInfo.firmwareState = BT_FW_NOT_NEEDED;
        _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1u,
                  "INIT: no firmware required");
        _snprintf(g_drv.adapterInfo.reasonText, sizeof(g_drv.adapterInfo.reasonText) - 1u,
                  "%s", ctx.reason);
        g_drv.adapterInfo.reasonText[sizeof(g_drv.adapterInfo.reasonText) - 1u] = '\0';
        LeaveCriticalSection(&g_drv.lock);
    }

    // c) HCI_Read_BD_ADDR (0x1009)
    if (SendHciCommandAndWaitComplete(HCI_OP_READ_BD_ADDR_CTRL, NULL, 0, evt, evtLen, 1200) &&
        evtLen >= 12 && evt[5] == 0x00u) {
        char macStr[18];
        FormatBtMac(&evt[6], macStr);

        EnterCriticalSection(&g_drv.lock);
        memcpy(g_drv.adapterInfo.bdAddr, &evt[6], 6);
        g_drv.btStack.SetLocalBdAddr(g_drv.adapterInfo.bdAddr);
        _snprintf(g_drv.adapterInfo.macStr, sizeof(g_drv.adapterInfo.macStr), "%s", macStr);
        g_drv.adapterInfo.macStr[17] = '\0';
        LeaveCriticalSection(&g_drv.lock);

        LogInfo("[BT] MAC del adaptador: %s", macStr);
    } else {
        LogError("[BT] HCI_Read_BD_ADDR (0x1009) fallo.");
    }

    // d1) HCI_Set_Event_Mask (0x0C01) - 8 bytes explícitos solicitados para CSR8510
    static const u8 kFullEventMask[8]  = { 0xFFu, 0xFFu, 0xFBu, 0xFFu, 0x07u, 0xF8u, 0xBFu, 0x3Du };
    static const u8 kBasicEventMask[8] = { 0xFFu, 0xFFu, 0xFBu, 0xFFu, 0x07u, 0xF8u, 0x00u, 0x00u };
    const bool leMetaEnabled = SendHciCommandAndWaitComplete(HCI_OP_SET_EVENT_MASK, kFullEventMask, 8, evt, evtLen, 1200) &&
                               evtLen >= 6 && evt[5] == 0x00u;
    const bool maskOk = leMetaEnabled ||
        (SendHciCommandAndWaitComplete(HCI_OP_SET_EVENT_MASK, kBasicEventMask, 8, evt, evtLen, 1200) &&
         evtLen >= 6 && evt[5] == 0x00u);
    LogInfo("[BT] HCI_Set_Event_Mask (0x0C01): %s.", maskOk ? "OK" : "fallback por defecto");

    // d2) HCI_Set_Event_Filter (0x0C05) = { 0x00 } (limpiar todos los filtros)
    // Tras HCI_Reset no hay ningun filtro: en los clones CSR que se cuelgan con
    // esta orden no hace falta enviarla.
    u8 filterClear = 0x00u;
    bool filterOk = false;
    if ((g_drv.adapterInfo.profile.quirks & BT_QUIRK_NO_FILTER_CLEAR) == 0u &&
        SendHciCommandAndWaitComplete(HCI_OP_SET_EVENT_FILTER, &filterClear, 1, evt, evtLen, 1200) &&
        evtLen >= 6 && evt[5] == 0x00u) {
        filterOk = true;
    }
    LogInfo("[BT] HCI_Set_Event_Filter (0x0C05, 0x00): %s.", filterOk ? "OK" : "omitido");

    // d3) HCI_Write_Inquiry_Mode (0x0C45) = 0x00 (modo estándar compatible con CSR8510 A10 rev 0x3120)
    u8 inqMode = 0x00u;
    bool inqModeOk = false;
    const bool standardInquiryQuirk =
        ((g_drv.adapterInfo.quirks & (BT_QUIRK_CSR_FAKE_CLONE | BT_QUIRK_STANDARD_INQUIRY)) != 0u);
    if (standardInquiryQuirk) {
        LogInfo("[BT] HCI_Write_Inquiry_Mode omitido (quirk CSR/Standard Inquiry: modo 0x00 por defecto).");
    } else if (SendHciCommandAndWaitComplete(HCI_OP_WRITE_INQUIRY_MODE, &inqMode, 1, evt, evtLen, 1200) &&
        evtLen >= 6 && evt[5] == 0x00u) {
        inqModeOk = true;
    }
    if (!standardInquiryQuirk) {
        LogInfo("[BT] HCI_Write_Inquiry_Mode (0x0C45, modo=0x%02X): %s.",
                static_cast<unsigned>(inqMode),
                inqModeOk ? "OK" : "omitido (estandar por defecto)");
    }

    // d4) HCI_Write_Simple_Pairing_Mode (0x0C56) = 0x01 (base Fase 2.3 Just-Works)
    u8 sspMode = 0x01u;
    bool sspOk = (SendHciCommandAndWaitComplete(HCI_OP_WRITE_SSP_MODE, &sspMode, 1, evt, evtLen, 1000) &&
                  evtLen >= 6 && evt[5] == 0x00u);
    LogInfo("[BT] HCI_Write_Simple_Pairing_Mode (0x0C56): %s.", sspOk ? "OK" : "PIN legacy");

    // d5) HCI_Read_Buffer_Size (0x1005) -> MTU ACL y créditos del controlador USB
    HciAclBufferSize reportedAcl = { 0u, 0u };
    u16 ctrlAclLen = 256u;
    u16 ctrlAclNum = 6u;
    evtLen = 0u;
    if (SendHciCommandAndWaitComplete(HCI_OP_READ_BUFFER_SIZE, NULL, 0, evt, evtLen, 1000) &&
        evtLen >= 13 && evt[5] == 0x00u) {
        reportedAcl.len = BT_READ_LE16(&evt[6]);
        reportedAcl.count = BT_READ_LE16(&evt[9]);
        if (reportedAcl.len >= 64u) ctrlAclLen = reportedAcl.len;
        if (reportedAcl.count >= 2u) ctrlAclNum = reportedAcl.count;
        LogInfo("[BT] HCI_Read_Buffer_Size: ACL=%uB x %u pkts (reportado).",
                static_cast<unsigned>(reportedAcl.len), static_cast<unsigned>(reportedAcl.count));
    } else {
        LogInfo("[BT] HCI_Read_Buffer_Size fallido o incompleto (status=0x%02X); limites de reserva para BR/EDR.",
                static_cast<unsigned>(evtLen >= 6u ? evt[5] : 0xFFu));
    }
    // Soporte para clones CSR 4.0 / Barrot (issue #31). El "adapter not ready" de
    // esos clones se debia al HCI_Reset sin respuesta (se corrige con el warmup
    // de 900 ms), NO al tamano de los paquetes ACL. Limitar el ACL a 320 B hacia
    // que el A2DP usara FPP=3 (paquetes cada 8 ms) que en la 360 no se sostiene
    // con la granularidad de Sleep (~14-17 ms): el audio se entrecortaba y sonaba
    // mal en el CSR generico, mientras que el UB500 (640 B, FPP=7) iba perfecto.
    // Se respeta el tamano ACL que anuncia el controlador (640 B) y solo se
    // acota un numero absurdo de buffers.
    if (aclMtuOverride >= 64u && aclMtuOverride < ctrlAclLen) {
        ctrlAclLen = aclMtuOverride;
        LogInfo("[BT] acl_mtu_override de dongle.ini: ACL=%u B.", static_cast<unsigned>(ctrlAclLen));
    }
    if ((g_drv.adapterInfo.profile.quirks & BT_QUIRK_FIXUP_BUFFER_SIZE) != 0) {
        if (ctrlAclLen > 640u) ctrlAclLen = 640u;
        if (ctrlAclNum > 8u)   ctrlAclNum = 8u;
        LogInfo("[BT] BT_QUIRK_FIXUP_BUFFER_SIZE: ACL acotado a %uB x %u pkts (clone CSR/Barrot; se conserva el tamano util).",
                static_cast<unsigned>(ctrlAclLen), static_cast<unsigned>(ctrlAclNum));
    }

    // d6) Nombre local, Class of Device (Audio Source), Link Policy (solo Role Switch, sin Sniff/Hold/Park) y Page Scan
    u8 localName[248];
    memset(localName, 0, sizeof(localName));
    memcpy(localName, "AnyLink 360", 11);
    SendHciCommandAndWaitComplete(HCI_OP_WRITE_LOCAL_NAME, localName, 248, evt, evtLen, 1000);

    static const u8 kAudioSrcCod[3] = { 0x04u, 0x01u, 0x08u };
    SendHciCommandAndWaitComplete(HCI_OP_WRITE_CLASS_OF_DEVICE, kAudioSrcCod, 3, evt, evtLen, 800);

    static const u8 kLinkPolicy[2] = { 0x01u, 0x00u };
    SendHciCommandAndWaitComplete(HCI_OP_WRITE_DEFAULT_LINK_POLICY, kLinkPolicy, 2, evt, evtLen, 800);

    // Page Timeout 5.12 s (0x2000 * 0.625 ms), igual que BT360. Con el valor
    // corto por defecto, el 3er/4o dispositivo fallaba con Page Timeout 0x04.
    static const u8 kPageTimeout[2] = { 0x00u, 0x20u };
    SendHciCommandAndWaitComplete(0x0C18u, kPageTimeout, 2, evt, evtLen, 800);

    u8 scanEn = 0x02u; // Page Scan habilitado
    SendHciCommandAndWaitComplete(HCI_OP_WRITE_SCAN_ENABLE, &scanEn, 1, evt, evtLen, 800);

    BtStackTransport transport;
    transport.sendHciCmd  = StackSendHciCmdBridge;
    transport.sendAclData = StackSendAclDataBridge;
    transport.sendHciCmdWait = BleStackSendHciCmdWait;
    g_drv.btStack.OnControllerReset(); // el HCI_Reset de arriba vacio sus buffers
    BleLink_OnControllerReset();
    BleHogp_Reset();
    g_drv.btStack.SetBleEnabled(false);
    g_drv.btStack.Reset();
    g_drv.btStack.ResetHidState();
    ResetBtPads();
    // Consultar la capacidad despues de Reset/firmware, antes de permitir el escaneo.
    HciLeAclProbe le = HciUsb_ProbeLeAclBuffers(g_drv.adapterInfo.hciVersion,
        g_drv.adapterInfo.profile.quirks, reportedAcl, BleStackSendHciCmdWait);
    if (le.read) {
        LogInfo("[BLE] LE_Read_Buffer_Size: ACL=%uB x %u pkts (reportado).",
                static_cast<unsigned>(le.reported.len), static_cast<unsigned>(le.reported.count));
    }
    if (le.mode == HCI_LE_ACL_SHARED) {
        // Conservar los topes del quirk/INI y tambien los valores validos de 27 B o 1 paquete.
        if (reportedAcl.len < ctrlAclLen) ctrlAclLen = reportedAcl.len;
        if (reportedAcl.count < ctrlAclNum) ctrlAclNum = reportedAcl.count;
    }

    g_drv.btStack.SetControllerBufferLimits(ctrlAclLen, ctrlAclNum, le.mode,
                                             le.reported.len, le.reported.count);
    LogInfo("[BT] ACL efectivo: %uB x %u pkts.", static_cast<unsigned>(g_drv.btStack.GetMaxAclDataLen()),
            static_cast<unsigned>(g_drv.btStack.GetAclCreditsMax()));
    if (le.mode != HCI_LE_ACL_UNAVAILABLE) {
        LogInfo("[BLE] Modo ACL: %s.", le.mode == HCI_LE_ACL_SHARED ? "shared" : "dedicated");
        if (!leMetaEnabled) {
            u8 leMetaMask[sizeof(kBasicEventMask)];
            memcpy(leMetaMask, kBasicEventMask, sizeof(leMetaMask));
            leMetaMask[7] |= 0x20u;
            if (!SendHciCommandAndWaitComplete(HCI_OP_SET_EVENT_MASK, leMetaMask, sizeof(leMetaMask),
                                               evt, evtLen, 1200) ||
                evtLen < 6u || evt[5] != 0u) {
                le.error = "HCI_Set_Event_Mask no habilito LE Meta";
            }
        }
    }
    if (!le.error) {
        // Mascara LE por defecto (bits 0-4) mas el bit 5 (subevento 0x06, Remote
        // Connection Parameter Request). El bit 9 no: quitaria el 0x01 normal.
        static const u8 kLeEventMask[8] = { 0x3Fu, 0, 0, 0, 0, 0, 0, 0 };
        if (!SendHciCommandAndWaitComplete(0x2001u, kLeEventMask, sizeof(kLeEventMask),
                                           evt, evtLen, 1000) ||
            evtLen < 6u || evt[5] != 0x00u) {
            LogInfo("[BLE] LE_Set_Event_Mask no aceptado; se sigue con la mascara por defecto.");
        }
    }
    if (le.error) {
        if (le.status >= 0) {
            LogInfo("[BLE] Deshabilitado: %s (status=0x%02X).", le.error, static_cast<unsigned>(le.status));
        } else {
            LogInfo("[BLE] Deshabilitado: %s.", le.error);
        }
    }
    g_drv.bleHciReady = le.error == NULL;
    g_drv.btStack.BindTransport(transport);
    if (g_drv.bleHciReady && LfLoad(&g_bleEnabledRequested) != 0) {
        g_drv.btStack.SetBleEnabled(true);
    }

    if (g_drv.bulkInHandle != 0) {
        RequestArmBulkInFromWorker();
    }

    EnterCriticalSection(&g_drv.lock);
    g_drv.adapterInfo.hciReady = true;
    g_drv.adapterInfo.quirks = g_drv.adapterInfo.profile.quirks;
    _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1, "READY");
    g_drv.adapterInfo.statusText[sizeof(g_drv.adapterInfo.statusText) - 1] = '\0';
    g_drv.adapterInfo.reasonText[0] = '\0';
    LeaveCriticalSection(&g_drv.lock);
    InterlockedExchange(&g_drv.hciInitRetries, 0);
    InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
    // NO reiniciar hciRecoverAttempts aqui: si cada inicializacion exitosa
    // pusiera el contador a 0, un fallo periodico mostraria siempre "Intento
    // 1/3" y reiniciaria el controlador en bucle. Se reinicia solo tras
    // 120 s de estabilidad comprobada (o al agotar el cooldown).
    if (InterlockedCompareExchange(&g_drv.hciRecoverAttempts, 0, 0) != 0) {
        g_drv.hciRecoverLastMs = AnyLink_NowMs();
        LogInfo("[BT-RECOVER] HCI re-inicializado; %ld recuperacion(es) en ventana actual (se reinicia tras 120 s estables).",
                static_cast<long>(InterlockedCompareExchange(&g_drv.hciRecoverAttempts, 0, 0)));
    }
    InterlockedExchange(&g_drv.hciRecoverCooldownUntilMs, 0);
    InterlockedExchange(&g_drv.coldCooldownUntilMs, 0);
    InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
    InterlockedExchange(&g_drv.runtimeStallRecoveryPending, 0);
    InterlockedExchange(&g_drv.bootStallDetected, 0);
    InterlockedExchange(&g_drv.coldProbeAttempts, 0);
    InterlockedExchange(&g_drv.coldResetCount, 0);
    InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
    InterlockedExchange(&g_drv.stage, USB_STAGE_READY);
    InterlockedExchange(&g_drv.hciReadyStableSinceMs, static_cast<LONG>(AnyLink_NowMs()));
    InterlockedExchange(&g_drv.adapterChangedForUi, 1);
    if (InterlockedCompareExchange(&g_btRecoverCycles, 0, 0) > 0) {
        LogInfo("[BT-RECOVER] HCI_Reset + inicializacion completos; %ld/3 ciclos persistiran hasta 30 s estables.",
                static_cast<long>(InterlockedCompareExchange(&g_btRecoverCycles, 0, 0)));
    }

    UsbComboHold_End(g_usbComboHold);
    LogInfo("[BT] Adaptador listo para escaneo y enlace Bluetooth.");
    BtNotifyRearmReady();
    ShowConsoleNotification(LT(LT_BT_ADAPTER_READY));
    return true;
}

static bool RunHciInitializationSequence() {
    BtColdRecoverScope coldRecoverScope;
    Health_Beat(HT_BT, "inicio del adaptador");
    const bool ok = RunHciInitializationSequenceInner();
    if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) return ok;
    NewDevBt bt;
    char chip[24], fw[64];
    EnterCriticalSection(&g_drv.lock);
    _snprintf(chip, sizeof(chip) - 1u, "%s", g_drv.adapterInfo.chipsetFamily);
    _snprintf(fw, sizeof(fw) - 1u, "%s", g_drv.adapterInfo.firmwareFile);
    const u16 vid = g_drv.adapterInfo.vendorId, pid = g_drv.adapterInfo.productId;
    bt.firmwareState = static_cast<u8>(g_drv.adapterInfo.firmwareState);
    bt.hciVersion = g_drv.adapterInfo.hciVersion;
    bt.manufacturer = g_drv.adapterInfo.manufacturerId;
    bt.lmpSubversion = g_drv.adapterInfo.lmpSubversion;
    LeaveCriticalSection(&g_drv.lock);
    chip[sizeof(chip) - 1u] = '\0';
    fw[sizeof(fw) - 1u] = '\0';
    bt.chip = chip;
    bt.firmware = fw;
    bt.ready = ok;
    NewDev_NoteBtResult(vid, pid, bt);
    return ok;
}

#pragma optimize("s", on)   // frio: importa el tamano
static void AddLinkShown(BtLinkShown* list, u32& n, const u8 addr[6]) {
    for (u32 i = 0u; i < n; ++i) {
        if (memcmp(list[i].addr, addr, 6) == 0) return;
    }
    if (n >= 24u) return;
    const BtLinkCtl& ctl = g_drv.btStack.LinkCtl();
    const int level = g_drv.btStack.LinkLevel(addr);
    u8 v = (level == 2) ? BT_LINK_CONNECTED : ((level == 1) ? BT_LINK_CONNECTING : 0u);
    if (ctl.IsClosing(addr)) v = BT_LINK_CLOSING;
    else if (v == 0u && ctl.ResultOf(addr) == BtLinkCtl::kFailed) v = BT_LINK_FAILED;
    if (ctl.IsHeld(addr)) v |= BT_LINK_HELD;
    memcpy(list[n].addr, addr, 6);
    list[n++].view = v;
}

static void PublishLinks() {
    static DWORD s_nextMs = 0u;
    const DWORD now = AnyLink_NowMs();
    if (static_cast<LONG>(now - s_nextMs) < 0) return;
    s_nextMs = now + 100u;
    BtLinkShown list[24];
    u32 n = 0u;
    u8 addr[6];
    const BtLinkCtl& ctl = g_drv.btStack.LinkCtl();
    for (int i = 0; i < BtLinkCtl::kMaxCloses; ++i) {
        if (ctl.close[i].used) AddLinkShown(list, n, ctl.close[i].addr);
    }
    for (u32 i = 0u; i < static_cast<u32>(BT_HID_MAX_SLOTS); ++i) {
        if (BtHid_GetSlotAddr(i, addr)) AddLinkShown(list, n, addr);
    }
    if (g_drv.btStack.GetAudioPeer(addr)) AddLinkShown(list, n, addr);
    if (BleHogp_GetPeerAddr(addr)) AddLinkShown(list, n, addr);
    for (int i = 0; i < BtLinkCtl::kMaxDevs; ++i) {
        if (ctl.dev[i].used) AddLinkShown(list, n, ctl.dev[i].addr);
    }
    EnterCriticalSection(&g_drv.lock);
    memcpy(g_drv.linkShown, list, n * sizeof(list[0]));
    g_drv.linkShownCount = n;
    LeaveCriticalSection(&g_drv.lock);
}

// Lo que el usuario pide desconectar. Tambien dentro de la busqueda de dispositivos: antes
// la peticion esperaba a que terminara (hasta 30 s) y parecia que no hacia nada.
static void ServiceUserDisconnects() {
    if (!g_drv.lockInit) return;
    if (InterlockedCompareExchange(&g_drv.disconnectQueued, 0, 0) != 0) {
        u8 q[8][6];
        EnterCriticalSection(&g_drv.lock);
        const LONG n = g_drv.disconnectQueued;
        memcpy(q, g_drv.disconnectQueue, sizeof(q));
        InterlockedExchange(&g_drv.disconnectQueued, 0);
        LeaveCriticalSection(&g_drv.lock);
        for (LONG i = 0; i < n; ++i) g_drv.btStack.UserDisconnect(q[i]);
    }
    if (InterlockedExchange(&g_drv.disconnectRequested, 0) != 0) {
        g_drv.btStack.UserDisconnectAudio();
    }
    if (InterlockedExchange(&g_drv.disconnectPadsRequested, 0) != 0) {
        const u32 n = g_drv.btStack.UserDisconnectPads();
        LogInfo("[BT-CTL] Desconectar todos los mandos: %u.", static_cast<unsigned>(n));
    }
    PublishLinks();
}

// ---------------------------------------------------------------------------
// Reiniciar dispositivos y cierre antes de reiniciar la consola (dev_restart.h).
// ---------------------------------------------------------------------------
static volatile LONG g_devAsk = 0;          // tipos pedidos; 0 = nada
static volatile LONG g_devAskMs = 0;
static volatile LONG g_devState = 0;        // DevRestart::Pack, y bit 30 mientras dura
static volatile LONG g_devClose = 0;        // 1 pedido, 2 cerrado
static volatile LONG g_devCloseUntil = 0;
// Fuera de linea: en linea son 40 bytes cada vez.
static __declspec(noinline) LONG DevGet(volatile LONG* p) { return InterlockedCompareExchange(p, 0, 0); }
static __declspec(noinline) void DevSet(volatile LONG* p, LONG v) { InterlockedExchange(p, v); }

static const LONG kDevRunning = 0x40000000L;
static const LONG kDevCancel = 0x100;

static u8 DevKindsOf(void* node) {
    u32 k = 0u;
    if (node == BtGetActiveDevice()) k |= 1u << DK_BT;
    if (HidUsb_IsDevice(node)) k |= 1u << DK_HID;
    if (UsbAudio_IsDevice(node)) k |= 1u << DK_AUDIO;
    if (UsbEnet_IsDevice(node)) k |= 1u << DK_ETH;
    if (WifiPort_IsDevice(node)) k |= 1u << DK_WIFI;
#if ANYLINK_WIFI_AIC
    if (AicWifiUsb_IsDevice(node)) k |= 1u << DK_WIFI;
#endif
    return static_cast<u8>(k);
}

// Nodo de un puerto, o la raiz de un controlador (hub NULL).
static void* DevNodeAt(void* hub, u32 port) {
    void* node = NULL;
    __try { node = hub ? g_drv.p_GetPortDeviceNode(hub, port) : g_drv.p_GetRootHubDeviceNode(port); }
    __except (EXCEPTION_EXECUTE_HANDLER) { node = NULL; }
    return node && IsMemoryAddressValid(node) ? node : NULL;
}

static bool DevNodeIsHub(void* node, u8* outClass) {
    const UsbDeviceDescriptor* dd = NULL;
    __try {
        dd = g_drv.p_GetDeviceDescriptor(node);
        *outClass = (dd && IsMemoryAddressValid(dd) && dd->bDescriptorType == 1u) ? dd->bDeviceClass : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { *outClass = 0u; }
    return *outClass == 0x09u || BtColdNodeIsListedHub(node);
}

// Quien tiene cada parte de lo que hay en un puerto. Solo lee el arbol del kernel.
static void DevLookPort(DevPort& p) {
    p.kinds = 0u;
    p.shared = false;
    p.node = DevNodeAt(p.hub, p.port);
    if (!p.node) return;
    const BtUsbdDeviceNode17559* part[16];
    bool parentNull = false, composite = false, foreign = false;
    u32 parts = 0u, claimed = 0u;
    const bool ok = BtColdInspectNodeOwnership(p.hub, p.node, parentNull, composite, parts, claimed, part);
    u32 kinds = DevKindsOf(p.node);
    for (u32 i = 0u; ok && composite && i < parts; ++i) {
        kinds |= DevKindsOf(const_cast<BtUsbdDeviceNode17559*>(part[i]));
        const void* drv = part[i]->driverObject;
        if (drv != NULL && drv != &g_drv.driverObj) foreign = true;     // una memoria montada, por ejemplo
    }
    if (claimed > parts) foreign = true;    // el arbol no cuadra: no se arriesga
    u8 cls = 0u;
    const bool hub = DevNodeIsHub(p.node, &cls);
    p.kinds = static_cast<u8>(kinds);
    p.shared = kinds != 0u && !DevPort_MayReset(cls, hub, ok, foreign, p.kinds);
}

static int DevScanHub(void* hub, int depth, DevPort* out, int cap, int n) {
    for (u32 port = 0u; port < 8u && n < cap; ++port) {
        DevPort p;
        p.hub = hub;
        p.port = port;
        DevLookPort(p);
        if (!p.node) continue;
        u8 cls = 0u;
        if (p.kinds != 0u) out[n++] = p;
        else if (depth < 3 && DevNodeIsHub(p.node, &cls)) n = DevScanHub(p.node, depth + 1, out, cap, n);
    }
    return n;
}

// Suelta los enlaces y deja el controlador con HCI_Reset, como hace Linux con los Realtek al
// cerrar. Sin esto, tras un reinicio el adaptador conserva la corriente y sigue a medias.
static void BtCloseLinks(const char* why) {
    if (BtRemoval_Stage() != USB_STAGE_READY || BtGetActiveDevice() == NULL) return;
    static const u8 kZero[2] = { 0u, 0u };
    const u32 t0 = AnyLink_NowMs();
    DevSet(&g_drv.connectRequested, 0);
    SubmitHciCommandEp0(0x0C1Au, kZero, 1u, 200u);      // Write_Scan_Enable 0: nadie vuelve a llamar
    const u32 n = g_drv.btStack.CloseAll();
    u8 evt[kHciEvtMaxBytes];
    u16 len = 0u;
    while (g_drv.btStack.IsClosingAny() && AnyLink_NowMs() - t0 < DEV_CLOSE_LINKS_MS) {
        for (int i = 0; i < 64 && PopHciEvent(evt, len, sizeof(evt)); ++i) g_drv.btStack.OnHciEvent(evt, len);
        Sleep(5);
    }
    const bool left = g_drv.btStack.IsClosingAny();
    if ((g_drv.adapterInfo.profile.quirks & BT_QUIRK_DISABLE_BLE) == 0u) {
        SubmitHciCommandEp0(0x200Cu, kZero, 2u, 200u);  // LE_Set_Scan_Enable 0
    }
    const bool ok = SubmitHciCommandEp0(HCI_OP_RESET_CTRL, NULL, 0u, 250u);
    LogInfo("[DEV-RESET] Bluetooth cerrado (%s): enlaces=%u%s hci_reset=%d, %u ms.", why,
            static_cast<unsigned>(n), left ? " (alguno sin contestar)" : "", ok ? 1 : 0,
            static_cast<unsigned>(AnyLink_NowMs() - t0));
}

class UsbDevHost : public DevHost {
public:
    virtual int Scan(DevPort* out, int cap) {
        void* seen[4] = { NULL, NULL, NULL, NULL };
        int n = 0;
        for (u32 c = 0u; c < 4u; ++c) {
            void* root = DevNodeAt(NULL, c);
            if (!root || root == seen[0] || root == seen[1] || root == seen[2]) continue;
            seen[c] = root;
            n = DevScanHub(root, 0, out, cap, n);
        }
        return n;
    }
    virtual void Look(DevPort& p) { DevLookPort(p); }
    virtual bool ResetPort(const DevPort& p) { return !ColdVoiceHooksDeferPending() && Kick(p, true); }
    virtual bool Reoffer(const DevPort& p) { return BtColdPortIsUnrecognized(p.hub, p.port) && Kick(p, false); }
    // false: el turno del USB es de otro, o el reset no salio.
    static bool Kick(const DevPort& p, bool reset) {
        UsbColdOwnerHold hold(USB_COLD_OWNER_BT);
        if (!hold.AcquireWait(0u)) return false;
        const bool ok = reset ? ResetForeignNodeSerialized(p.node) : ReportDeviceConnectSerialized(p.hub, p.port);
        if (ok && reset) hold.MarkReset();
        hold.Release();
        LogInfo("[DEV-RESET] Puerto %u (0x%02X) %s: ok=%d.", static_cast<unsigned>(p.port),
                static_cast<unsigned>(p.kinds), reset ? "reset" : "ofrecido", ok ? 1 : 0);
        return ok || !reset;
    }
    virtual int BtStart() {
        void* node = BtGetActiveDevice();
        if (DevGet(&g_drv.removing) != 0 ||
            DevGet(&g_drv.resetReenumPending) != 0 || ColdVoiceHooksDeferPending()) return 0;
        // Empezar de cero: los tres ciclos y las esperas de antes ya no cuentan.
        DevSet(&g_btRecoverCycles, 0);
        DevSet(&g_btRecoverExhaustedNotified, 0);
        DevSet(&g_btRecoverStoppedLogged, 0);
        if (node == NULL) {
            const bool there = FindCurrentVerifiedBtResetNode() != NULL;
            ColdState_ResetOnHotplug();     // el sondeo en frio, desde el principio
            return there ? 1 : -1;
        }
        UsbColdOwnerHold hold(USB_COLD_OWNER_BT);
        if (!hold.AcquireWait(0u)) return 0;
        BtCloseLinks("reiniciar dispositivos");
        ColdState_ResetOnHotplug();
        DevSet(&g_drv.hciResetRecoveryDone, 0);
        ResetBtNodeAndWait(node, hold);
        hold.Release();
        LogInfo("[DEV-RESET] Bluetooth reset: ok=%d.", hold.didReset ? 1 : 0);
        return 1;
    }
    virtual bool BtReady() { return BtRemoval_Stage() == USB_STAGE_READY && BtGetActiveDevice() != NULL; }
};

static DevRestart g_dev;    // solo el hilo del adaptador

// true: el adaptador ya se cerro porque la consola se va a reiniciar; no tocarlo.
static bool ServiceDevRestart() {
    if (DevGet(&g_devClose) == 1) {
        g_dev.Clear();
        BtCloseLinks("se reinicia la consola");
        DevSet(&g_devCloseUntil, static_cast<LONG>(AnyLink_NowMs() + DEV_CLOSE_HOLD_MS));
        DevSet(&g_devClose, 2);
    }
    if (DevGet(&g_devClose) == 2) {
        if (static_cast<LONG>(AnyLink_NowMs() - static_cast<u32>(g_devCloseUntil)) < 0) return true;
        DevSet(&g_devClose, 0);
        DevSet(&g_drv.hciRecoverAttempts, 0);
        DevSet(&g_drv.hciRecoverCooldownUntilMs, 0);
        g_drv.lastRecoverTick = 0u;
        DevSet(&g_drv.recoverRequested, 1);
        LogInfo("[DEV-RESET] Sin reinicio: vuelve el Bluetooth.");
    }
    const LONG ask = InterlockedExchange(&g_devAsk, 0);
    if (ask == kDevCancel) {
        g_dev.Clear();
        DevSet(&g_devState, 0);
    } else if (ask != 0 && !g_dev.Running()) {
        g_dev.Begin(static_cast<u32>(ask));
        LogInfo("[DEV-RESET] Pedido: 0x%02X (1 ETH, 2 WIFI, 4 AUDIO, 8 HID, 16 BT).",
                static_cast<unsigned>(ask));
    }
    if (!g_dev.Running()) return false;
    UsbDevHost host;
    g_dev.Tick(host, AnyLink_NowMs());
    const bool on = g_dev.Running();
    DevSet(&g_devState, static_cast<LONG>(g_dev.Pack()) | (on ? kDevRunning : 0));
    if (!on) {
        LogInfo("[DEV-RESET] Fin: ETH=%u WIFI=%u AUDIO=%u HID=%u BT=%u (3 = listo).",
                static_cast<unsigned>(g_dev.out[DK_ETH]), static_cast<unsigned>(g_dev.out[DK_WIFI]),
                static_cast<unsigned>(g_dev.out[DK_AUDIO]), static_cast<unsigned>(g_dev.out[DK_HID]),
                static_cast<unsigned>(g_dev.out[DK_BT]));
    }
    return false;
}

#pragma optimize("", on)

static void ParseInquiryEvent(const u8* evt, u16 len, BtDiscoveredDevice* list, int& count) {
    if (!evt || len < 3) return;
    if (evt[0] == HCI_EVT_INQUIRY_RESULT) {
        const u8 num = evt[2];
        const u16 needed = static_cast<u16>(3u + static_cast<u16>(num) * 14u);
        if (needed <= len) {
            for (u8 i = 0; i < num; ++i) {
                // Inquiry Result: registros INTERCALADOS de 14 bytes:
                // BD_ADDR(6), PSRM(1), period_mode(1), pscan_mode(1),
                // Class_of_Device(3), Clock_Offset(2).
                // Antes se leian como si fueran matrices separadas
                // (todos los BD_ADDR, luego todos los PSRM...), con lo que
                // la direccion y los parametros salian basura para los
                // dispositivos que no mandan EIR (PS3, Switch Pro, etc.).
                const u16 base = static_cast<u16>(3u + static_cast<u16>(i) * 14u);
                const u16 codOff = static_cast<u16>(base + 9u);
                const u16 clkOff = static_cast<u16>(base + 12u);
                int idx = FindOrAddDiscovered(list, count, kMaxBtScanDevices, &evt[base]);
                if (idx >= 0) {
                    list[idx].pageScanRepMode = evt[base + 6u];
                    list[idx].classOfDevice   = BT_READ_LE24(&evt[codOff]);
                    list[idx].clockOffset     = BT_READ_LE16(&evt[clkOff]);
                    list[idx].isAudioDevice   = IsAudioClassOfDevice(list[idx].classOfDevice);
                }
            }
        }
    } else if (evt[0] == HCI_EVT_INQUIRY_RESULT_RSSI) {
        const u8 num = evt[2];
        const u16 payloadLen = static_cast<u16>(len - 3u);
        const u16 entry = (num > 0u) ? static_cast<u16>(payloadLen / num) : 0u;
        // Formato normal: 14 bytes/entrada. Variante antigua Silicon Wave:
        // 15 bytes con un pscan_mode extra despues de period_mode.
        if (num > 0u && (entry == 14u || entry == 15u) &&
            static_cast<u32>(entry) * num <= payloadLen) {
            for (u8 i = 0; i < num; ++i) {
                const u16 base = static_cast<u16>(3u + static_cast<u16>(i) * entry);
                const u16 codOff = static_cast<u16>(base + ((entry == 15u) ? 9u : 8u));
                const u16 clkOff = static_cast<u16>(base + ((entry == 15u) ? 12u : 11u));
                const u16 rssiOff = static_cast<u16>(base + entry - 1u);
                int idx = FindOrAddDiscovered(list, count, kMaxBtScanDevices, &evt[base]);
                if (idx >= 0) {
                    list[idx].pageScanRepMode = evt[base + 6u];
                    list[idx].classOfDevice   = BT_READ_LE24(&evt[codOff]);
                    list[idx].clockOffset     = BT_READ_LE16(&evt[clkOff]);
                    list[idx].rssi            = static_cast<signed char>(evt[rssiOff]);
                    list[idx].hasRssi         = true;
                    list[idx].isAudioDevice   = IsAudioClassOfDevice(list[idx].classOfDevice);
                }
            }
        }
    } else if (evt[0] == HCI_EVT_EXT_INQUIRY_RESULT && len >= 17u) {
        int idx = FindOrAddDiscovered(list, count, kMaxBtScanDevices, &evt[3]);
        if (idx >= 0) {
            list[idx].pageScanRepMode = evt[9];
            list[idx].classOfDevice   = BT_READ_LE24(&evt[11]);
            list[idx].clockOffset     = BT_READ_LE16(&evt[14]);
            list[idx].rssi            = static_cast<signed char>(evt[16]);
            list[idx].hasRssi         = true;
            list[idx].isAudioDevice   = IsAudioClassOfDevice(list[idx].classOfDevice);

            bool gotName = false;
            char eirName[64];
            if (len > 17u) {
                TryExtractEirName(&evt[17], static_cast<int>(len - 17u), eirName, sizeof(eirName), gotName);
            }
            if (gotName) {
                _snprintf(list[idx].name, sizeof(list[idx].name), "%s", eirName);
                list[idx].name[sizeof(list[idx].name) - 1] = '\0';
                list[idx].nameResolved = true;
            }
        }
    }
}

static bool ResolveRemoteDeviceName(BtDiscoveredDevice& dev) {
    u8 params[10];
    memcpy(&params[0], dev.bdAddr, 6);
    params[6] = dev.pageScanRepMode;
    params[7] = 0x00u;
    params[8] = 0x00u;
    params[9] = 0x00u;

    u8 cmdStatus = 0xFFu;
    if (!SendHciCommandAndWaitStatus(HCI_OP_REMOTE_NAME_REQ, params, sizeof(params), &cmdStatus, 1200) ||
        cmdStatus != 0x00u) {
        return false;
    }

    DWORD elapsed = 0;
    while (elapsed < 1500) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) != 0) {
            SubmitHciCommandByPolicy(HCI_OP_REMOTE_NAME_CANCEL, dev.bdAddr, 6, 500);
            return false;
        }
        u8 evt[kHciEvtMaxBytes];
        u16 len = 0;
        int evBudget = 32;
        while (evBudget-- > 0 && PopHciEvent(evt, len, sizeof(evt))) {
            if (evt[0] == HCI_EVT_REMOTE_NAME_COMPLETE && len >= 9) {
                if (memcmp(&evt[3], dev.bdAddr, 6) == 0) {
                    if (evt[2] == 0x00u && len > 9) {
                        char clean[64];
                        SanitizeAsciiName(&evt[9], static_cast<int>(len - 9), clean, sizeof(clean));
                        if (clean[0] != '\0') {
                            _snprintf(dev.name, sizeof(dev.name), "%s", clean);
                            dev.name[sizeof(dev.name) - 1] = '\0';
                            dev.nameResolved = true;
                            return true;
                        }
                    }
                    return false;
                }
            } else {
                g_drv.btStack.OnHciEvent(evt, len);
            }
        }
        {
            u8 acl[kAclMaxBytes];
            u16 aclLen = 0;
            for (int budget = 0; budget < 32 && PopAclPacket(acl, aclLen, sizeof(acl)); ++budget) {
                g_drv.btStack.OnAclPacket(acl, aclLen);
            }
        }
        ServiceUserDisconnects();
        g_drv.btStack.Tick(BtWorkerTickMs(20u));
        Sleep(20);
        elapsed += 20;
    }

    SubmitHciCommandByPolicy(HCI_OP_REMOTE_NAME_CANCEL, dev.bdAddr, 6, 500);
    Sleep(50);
    return false;
}

static void RunBluetoothDiscoveryScan() {
    // Consumir flags al arrancar: un scan solo nace de una peticion explicita
    // (StartBluetoothScan) y no deja residuos que relancen HCI_Inquiry.
    InterlockedExchange(&g_drv.scanRequested, 0);
    InterlockedExchange(&g_drv.scanDeferred, 0);
    InterlockedExchange(&g_drv.scanCancelRequested, 0);

    // Asegurar pipes Interrupt IN (EP 0x83) y Bulk IN activos antes de iniciar Inquiry
    if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
        InterlockedExchange(&g_drv.consecutiveIntrErrors, 0);
        RequestArmInterruptInFromWorker();
        Sleep(100); // Dejar asentar el pipe Interrupt IN antes del primer Inquiry
    }
    if (g_drv.bulkInHandle != 0 && InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) == 0) {
        InterlockedExchange(&g_drv.consecutiveBulkInErrors, 0);
        RequestArmBulkInFromWorker();
    }

    // Serializacion estricta: detener escaneo BLE y marcar Inquiry BR/EDR
    // activo para que BtStack::Tick no reactive BLE mientras dura el scan.
    g_drv.btStack.SetInquiryActive(true);
    if (BleLink_IsScanning()) {
        BleLink_StopScan();
    }

    // Si un escaneo previo expiró sin Inquiry Complete (0x01), cancelar limpiamente antes de relanzar
    if (InterlockedExchange(&g_drv.lastInquiryTimedOut, 0) != 0) {
        u8 cancelEvt[kHciEvtMaxBytes];
        u16 cancelLen = 0;
        SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, cancelEvt, cancelLen, 900);
        Sleep(50);
    }

    FlushHciEvents();

    EnterCriticalSection(&g_drv.lock);
    InterlockedExchange(&g_drv.discoveredCount, 0);
    memset(g_drv.discovered, 0, sizeof(g_drv.discovered));
    LeaveCriticalSection(&g_drv.lock);

    LogInfo("[BT] Iniciando escaneo Bluetooth (HCI_Inquiry ~7.68s, modo 0x00, max %d disp)...", kMaxBtScanDevices);

    // HCI_Inquiry (0x0401): GIAC LAP 0x9E8B33 en LE {0x33,0x8B,0x9E}, duracion 0x06 (~7.68s), respuestas ilimitadas 0x00
    static const u8 kInquiryParams[5] = { 0x33u, 0x8Bu, 0x9Eu, 0x06u, 0x00u };
    u8 cmdStatus = 0xFFu;
    if (!SendHciCommandAndWaitStatus(HCI_OP_INQUIRY_REQ, kInquiryParams, sizeof(kInquiryParams), &cmdStatus, 1800) ||
        cmdStatus != 0x00u) {
        u8 retryCancelEvt[kHciEvtMaxBytes];
        u16 retryCancelLen = 0;
        SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, retryCancelEvt, retryCancelLen, 700);
        FlushHciEvents();
        cmdStatus = 0xFFu;
        if (!SendHciCommandAndWaitStatus(HCI_OP_INQUIRY_REQ, kInquiryParams, sizeof(kInquiryParams), &cmdStatus, 1800) ||
            cmdStatus != 0x00u) {
            // Limpieza limpia con HCI_Inquiry_Cancel + rearme de pipes; no se
            // reinicia el controlador (evita BT-RECOVER/cortes de mandos).
            u8 cancelEvt2[kHciEvtMaxBytes];
            u16 cancelLen2 = 0;
            const bool cancelOk = SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0,
                                                                cancelEvt2, cancelLen2, 800);
            FlushHciEvents();
            if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
                InterlockedExchange(&g_drv.consecutiveIntrErrors, 0);
                RequestArmInterruptInFromWorker();
            }
            if (g_drv.bulkInHandle != 0 && InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) == 0) {
                InterlockedExchange(&g_drv.consecutiveBulkInErrors, 0);
                RequestArmBulkInFromWorker();
            }
            g_drv.btStack.SetInquiryActive(false);
            const LONG rejects = InterlockedIncrement(&g_drv.scanRejectCount);
            LogError("[BT] HCI_Inquiry rechazo inicio (status=0x%02X) [rechazos=%ld]; "
                     "HCI_Inquiry_Cancel=%s, pipes rearmados sin reiniciar HCI.",
                     static_cast<unsigned>(cmdStatus), static_cast<long>(rejects),
                     cancelOk ? "OK" : "sin respuesta");
            if (rejects <= 1) ShowConsoleNotification(LT(LT_BT_SCAN_ERROR));
            InterlockedExchange(&g_drv.scanBackoffUntilMs,
                                static_cast<LONG>(AnyLink_NowMs() + 5000u));
            InterlockedExchange(&g_drv.scanRequested, 0);
            InterlockedExchange(&g_drv.scanDeferred, 0);
            InterlockedExchange(&g_drv.scanning, 0);
            return;
        }
        else {
            InterlockedExchange(&g_drv.scanRejectCount, 0);
        }
    }

    BtDiscoveredDevice found[kMaxBtScanDevices];
    int foundCount = 0;
    memset(found, 0, sizeof(found));

    bool inquiryComplete = false;
    bool abortedForAudio = false;
    DWORD elapsed = 0;
    while (!inquiryComplete && elapsed < 13000) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0) {
            break;
        }
        if (g_drv.btStack.IsStreamActive()) {
            u8 dummyEvt[kHciEvtMaxBytes];
            u16 dummyLen = 0;
            SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, dummyEvt, dummyLen, 800);
            LogInfo("[BT-SCAN] A2DP/AVDTP activo durante Inquiry: cancelado para priorizar audio.");
            inquiryComplete = true;
            abortedForAudio = true;
            break;
        }
        if (InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) != 0) {
            u8 dummyEvt[kHciEvtMaxBytes];
            u16 dummyLen = 0;
            SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, dummyEvt, dummyLen, 800);
            inquiryComplete = true;
            break;
        }

        u8 evt[kHciEvtMaxBytes];
        u16 len = 0;
        int evBudget = 32;
        while (evBudget-- > 0 && PopHciEvent(evt, len, sizeof(evt))) {
            if (evt[0] == HCI_EVT_INQUIRY_RESULT ||
                evt[0] == HCI_EVT_INQUIRY_RESULT_RSSI ||
                evt[0] == HCI_EVT_EXT_INQUIRY_RESULT) {
                ParseInquiryEvent(evt, len, found, foundCount);
            } else if (evt[0] == HCI_EVT_INQUIRY_COMPLETE) {
                inquiryComplete = true;
                break;
            } else {
                g_drv.btStack.OnHciEvent(evt, len);
            }
        }
        {
            u8 acl[kAclMaxBytes];
            u16 aclLen = 0;
            for (int budget = 0; budget < 32 && PopAclPacket(acl, aclLen, sizeof(acl)); ++budget) {
                g_drv.btStack.OnAclPacket(acl, aclLen);
            }
        }
        ServiceUserDisconnects();
        g_drv.btStack.Tick(BtWorkerTickMs(25u));
        if (!inquiryComplete) {
            Sleep(25);
            elapsed += 25;
        }
    }

    if (!inquiryComplete && !abortedForAudio &&
        InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
        LogError("[BT] Timeout en HCI_Inquiry; enviando HCI_Inquiry_Cancel.");
        ShowConsoleNotification(LT(LT_BT_SCAN_TIMEOUT));
        InterlockedExchange(&g_drv.lastInquiryTimedOut, 1);
        u8 dummyEvt[kHciEvtMaxBytes];
        u16 dummyLen = 0;
        if (SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, dummyEvt, dummyLen, 800) &&
            dummyLen >= 6 && dummyEvt[5] == 0x00u) {
            InterlockedExchange(&g_drv.lastInquiryTimedOut, 0);
        } else {
            // Cancel no confirmado: dejar estado limpio y rearmar pipes antes
            // de cualquier reintento, sin matar el hilo lector ni reiniciar HCI.
            FlushHciEvents();
            LogError("[BT-SCAN] HCI_Inquiry_Cancel no confirmado tras timeout (ctrlSt=0x%08X); estado limpiado.",
                     static_cast<unsigned>(InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0)));
        }
        if (InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0) {
            InterlockedExchange(&g_drv.consecutiveIntrErrors, 0);
            RequestArmInterruptInFromWorker();
        }
        if (g_drv.bulkInHandle != 0 && InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) == 0) {
            InterlockedExchange(&g_drv.consecutiveBulkInErrors, 0);
            RequestArmBulkInFromWorker();
        }
    } else {
        InterlockedExchange(&g_drv.lastInquiryTimedOut, 0);
    }

    // Second pass: si el primer Inquiry no encontro nada, reintentar una vez con
    // una ventana mas larga. Esto evita el clasico "el primer escaneo no ve nada".
    if (foundCount == 0 &&
        InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) == 0 &&
        !abortedForAudio && !g_drv.btStack.IsStreamActive()) {
        LogInfo("[BT] Primer Inquiry sin resultados; segundo intento de escaneo (10.24 s)...");
        FlushHciEvents();
        Sleep(200);
        static const u8 kRetryParams[5] = { 0x33u, 0x8Bu, 0x9Eu, 0x08u, 0x00u };
        u8 retryStatus = 0xFFu;
        if (SendHciCommandAndWaitStatus(HCI_OP_INQUIRY_REQ, kRetryParams, sizeof(kRetryParams), &retryStatus, 1800) &&
            retryStatus == 0x00u) {
            bool retryComplete = false;
            DWORD retryElapsed = 0;
            while (!retryComplete && retryElapsed < 16000) {
                if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                    InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
                    InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) != 0 ||
                    g_drv.btStack.IsStreamActive()) {
                    if (g_drv.btStack.IsStreamActive()) {
                        LogInfo("[BT-SCAN] A2DP/AVDTP activo durante Inquiry (2o pasada): cancelado para priorizar audio.");
                    }
                    u8 cancelEvt[kHciEvtMaxBytes];
                    u16 cancelLen = 0;
                    SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, cancelEvt, cancelLen, 800);
                    break;
                }
                u8 evt[kHciEvtMaxBytes];
                u16 len = 0;
                int evBudget = 32;
                while (evBudget-- > 0 && PopHciEvent(evt, len, sizeof(evt))) {
                    if (evt[0] == HCI_EVT_INQUIRY_RESULT ||
                        evt[0] == HCI_EVT_INQUIRY_RESULT_RSSI ||
                        evt[0] == HCI_EVT_EXT_INQUIRY_RESULT) {
                        ParseInquiryEvent(evt, len, found, foundCount);
                    } else if (evt[0] == HCI_EVT_INQUIRY_COMPLETE) {
                        retryComplete = true;
                        break;
                    } else {
                        g_drv.btStack.OnHciEvent(evt, len);
                    }
                }
                {
                    u8 acl[kAclMaxBytes];
                    u16 aclLen = 0;
                    for (int budget = 0; budget < 32 && PopAclPacket(acl, aclLen, sizeof(acl)); ++budget) {
                        g_drv.btStack.OnAclPacket(acl, aclLen);
                    }
                }
                ServiceUserDisconnects();
                g_drv.btStack.Tick(BtWorkerTickMs(25u));
                if (!retryComplete) {
                    Sleep(25);
                    retryElapsed += 25;
                }
            }
            if (!retryComplete) {
                u8 cancelEvt[kHciEvtMaxBytes];
                u16 cancelLen = 0;
                SendHciCommandAndWaitComplete(HCI_OP_INQUIRY_CANCEL_REQ, NULL, 0, cancelEvt, cancelLen, 800);
            }
            InterlockedExchange(&g_drv.lastInquiryTimedOut, 0);
        }
    }

    // Obtener nombre legible vía HCI_Remote_Name_Request (0x0419) para los que no vinieron con EIR
    int resolvedAttempts = 0;
    for (int i = 0; i < foundCount; ++i) {
        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) != 0) {
            break;
        }
        if (!found[i].nameResolved && resolvedAttempts < 6) {
            ++resolvedAttempts;
            ResolveRemoteDeviceName(found[i]);
        }
        LogInfo("[BT] Encontrado: %s [%s] CoD=0x%06X",
                found[i].name,
                found[i].macStr,
                static_cast<unsigned>(found[i].classOfDevice));
    }

    // Publicar resultados BR/EDR de inmediato para que la ventana BLE de 2.5 s
    // nunca retrase la aparicion ni la conexion de dispositivos BR/EDR.
    if (foundCount > 0) {
        EnterCriticalSection(&g_drv.lock);
        memcpy(g_drv.discovered, found, static_cast<size_t>(foundCount) * sizeof(BtDiscoveredDevice));
        InterlockedExchange(&g_drv.discoveredCount, static_cast<LONG>(foundCount));
        LeaveCriticalSection(&g_drv.lock);
    }

    // Si BLE esta activo, ejecutar una ventana breve (~2.5 s) de escaneo LE
    // tras finalizar Inquiry BR/EDR para descubrir mandos BLE-only (Xbox Series
    // X|S, Steam, Flydigi) y mostrarlos en el Manager (#46/#52). Si el usuario
    // pide conectar un dispositivo BR/EDR, la ventana BLE se corta de inmediato.
    if (g_drv.btStack.IsBleEnabled() &&
        !abortedForAudio &&
        !g_drv.btStack.IsStreamActive() &&
        !BleHogp_IsConnecting() && !BleHogp_IsConnected() &&
        InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) == 0 &&
        InterlockedCompareExchange(&g_drv.connectRequested, 0, 0) == 0) {
        BleLink_StartScan();
        DWORD bleElapsed = 0u;
        while (bleElapsed < 2500u &&
               InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
               InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0 &&
               InterlockedCompareExchange(&g_drv.scanCancelRequested, 0, 0) == 0 &&
               InterlockedCompareExchange(&g_drv.connectRequested, 0, 0) == 0 &&
               !g_drv.btStack.IsStreamActive()) {
            u8 evt[kHciEvtMaxBytes];
            u16 len = 0;
            int evBudget = 32;
            while (evBudget-- > 0 && PopHciEvent(evt, len, sizeof(evt))) {
                if (evt[0] == 0x3Eu) {
                    BleLink_OnHciEvent(evt, len);
                } else {
                    g_drv.btStack.OnHciEvent(evt, len);
                }
            }
            Sleep(25);
            bleElapsed += 25u;
        }
        BleLink_StopScan();

        const int bleFound = BleLink_GetFoundCount();
        for (int bi = 0; bi < bleFound && foundCount < kMaxBtScanDevices; ++bi) {
            const BleAdvInfo* a = BleLink_GetFound(bi);
            if (!a) continue;
            const bool interesting = a->hasHidService ||
                (a->hasName && (strstr(a->name, "Xbox") != NULL || strstr(a->name, "xbox") != NULL ||
                                strstr(a->name, "Vader") != NULL || strstr(a->name, "Flydigi") != NULL ||
                                strstr(a->name, "Direwolf") != NULL || strstr(a->name, "EasySMX") != NULL ||
                                strstr(a->name, "X05") != NULL ||
                                strstr(a->name, "Apex") != NULL || strstr(a->name, "Steam") != NULL ||
                                strstr(a->name, "Controller") != NULL || strstr(a->name, "Gamepad") != NULL));
            if (!interesting) continue;

            bool dup = false;
            for (int fi = 0; fi < foundCount; ++fi) {
                if (memcmp(found[fi].bdAddr, a->addr, 6) == 0) {
                    found[fi].isBle = true;
                    found[fi].bleAddrType = a->addrType;
                    if (a->hasName && a->name[0] != '\0' && !found[fi].nameResolved) {
                        _snprintf(found[fi].name, sizeof(found[fi].name) - 1, "%s", a->name);
                        found[fi].name[sizeof(found[fi].name) - 1] = '\0';
                        found[fi].nameResolved = true;
                    }
                    dup = true;
                    break;
                }
            }
            if (dup) continue;

            BtDiscoveredDevice& d = found[foundCount++];
            memset(&d, 0, sizeof(d));
            memcpy(d.bdAddr, a->addr, 6);
            FormatBtMac(a->addr, d.macStr);
            if (a->hasName && a->name[0] != '\0') {
                _snprintf(d.name, sizeof(d.name) - 1, "%s", a->name);
                d.nameResolved = true;
            } else {
                _snprintf(d.name, sizeof(d.name) - 1, "BLE Gamepad [%s]", d.macStr);
                d.nameResolved = false;
            }
            d.name[sizeof(d.name) - 1] = '\0';
            d.classOfDevice = 0x002508u; // Gamepad
            d.rssi = a->rssi;
            d.hasRssi = true;
            d.isAudioDevice = false;
            d.isBle = true;
            d.bleAddrType = a->addrType;
            LogInfo("[BT] Encontrado (BLE): %s [%s] addrType=%u rssi=%d",
                    d.name, d.macStr, static_cast<unsigned>(d.bleAddrType), static_cast<int>(d.rssi));
        }
    }

    EnterCriticalSection(&g_drv.lock);
    if (foundCount > 0) {
        memcpy(g_drv.discovered, found, static_cast<size_t>(foundCount) * sizeof(BtDiscoveredDevice));
    }
    InterlockedExchange(&g_drv.discoveredCount, static_cast<LONG>(foundCount));
    LeaveCriticalSection(&g_drv.lock);

    g_drv.btStack.SetInquiryActive(false);
    InterlockedExchange(&g_drv.scanRequested, 0);
    InterlockedExchange(&g_drv.scanDeferred, 0);
    InterlockedExchange(&g_drv.scanning, 0);
    LogInfo("[BT] Escaneo Bluetooth completado. Total dispositivos: %d.", foundCount);

    wchar_t toast[96];
    _snwprintf(toast, 95, LT(LT_BT_SCAN_DONE), foundCount);
    toast[95] = L'\0';
    ShowConsoleNotification(toast);
}

static DWORD WINAPI HciWorkerThreadProc(LPVOID lpParam) {
    UsbBtDriver* self = reinterpret_cast<UsbBtDriver*>(lpParam);
    if (self) {
        self->WorkerThreadLoop();
    }
    Health_Stop(HT_BT);
    return 0;
}

} // namespace

#pragma optimize("s", on)
u32 UsbBt_DevRestartState() {
    const LONG s = DevGet(&g_devState);
    if ((s & kDevRunning) == 0) return static_cast<u32>(s);
    // El hilo no llega a mirarlo (el adaptador lo tiene parado): no dejar la pantalla esperando.
    if (DevGet(&g_devAsk) != 0 &&
        AnyLink_NowMs() - static_cast<u32>(g_devAskMs) > 40000u) {
        DevSet(&g_devAsk, 0);
        DevSet(&g_devState, 0);
        return 0u;
    }
    return static_cast<u32>(s);
}

bool UsbBt_DevRestartAsk(u32 kinds) {
    kinds &= DK_ALL;
    if (kinds == 0u) {      // cancelar
        if (DevGet(&g_devState) & kDevRunning) DevSet(&g_devAsk, kDevCancel);
        return true;
    }
    if (DevGet(&g_drv.workerRunning) == 0 ||
        DevGet(&g_devClose) != 0 || !g_drv.p_GetRootHubDeviceNode ||
        !g_drv.p_GetPortDeviceNode || !g_drv.p_GetDeviceDescriptor) return false;
    const LONG was = DevGet(&g_devState);
    if ((was & kDevRunning) != 0) return false;
    DevRestart first;
    first.Begin(kinds);
    if (InterlockedCompareExchange(&g_devState, static_cast<LONG>(first.Pack()) | kDevRunning, was) != was) return false;
    DevSet(&g_devAskMs, static_cast<LONG>(AnyLink_NowMs()));
    DevSet(&g_devAsk, static_cast<LONG>(kinds));
    if (DevGet(&g_drv.scanning) != 0) DevSet(&g_drv.scanCancelRequested, 1);
    return true;
}

bool UsbBt_CloseForReboot(bool ask) {
    if (DevGet(&g_drv.workerRunning) == 0) return true;
    if (ask) {
        if (DevGet(&g_drv.scanning) != 0) DevSet(&g_drv.scanCancelRequested, 1);
        InterlockedCompareExchange(&g_devClose, 1, 0);
    }
    return DevGet(&g_devClose) == 2;
}
#pragma optimize("", on)

// Ejecuta fn(arg) en el DPC del serializador USBD (mismo procesador/IRQL que
// USBD). Wrapper global para el puente USB Ethernet (declarado en bt_boot_guard.h).

// Diagnostico para bt_stack.cpp (registro exacto de cortes AVDTP/ACL).
u32 BtDriver_GetAclBadCount() {
    if (!g_btRx) return 0u;
    return static_cast<u32>(InterlockedCompareExchange(&g_btRx->aclDropped, 0, 0)) +
           g_btRx->aclReasm.droppedOversize + g_btRx->aclReasm.droppedBad;
}

int BtDriver_IsScanActive() {
    return (InterlockedCompareExchange(&g_drv.scanning, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.scanRequested, 0, 0) != 0 ||
            InterlockedCompareExchange(&g_drv.scanDeferred, 0, 0) != 0) ? 1 : 0;
}

#endif // _XBOX

// Pausa global leida por el hilo trabajador (que es estatico y no tiene `this`).
static volatile LONG g_btTitlePauseUntil = 0;
// cloud_exit_fix_bt_quiesce: pausa incondicional (aunque el enlace este activo).
static volatile LONG g_btCloudPauseUntil = 0;
static const LONG    kMaxLateFwRetries  = 2;

void UsbBtDriver::SetAppsDir(const char* appsDir) {
    char previous[260];
    char updated[260];
    previous[0] = '\0';
    updated[0] = '\0';
    if (appsDir) {
        _snprintf(updated, sizeof(updated) - 1, "%s", appsDir);
        updated[sizeof(updated) - 1] = '\0';
    }
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        _snprintf(previous, sizeof(previous) - 1, "%s", g_drv.appsDir);
        previous[sizeof(previous) - 1] = '\0';
        _snprintf(g_drv.appsDir, sizeof(g_drv.appsDir) - 1, "%s", updated);
        g_drv.appsDir[sizeof(g_drv.appsDir) - 1] = '\0';
        LeaveCriticalSection(&g_drv.lock);
    } else {
        _snprintf(previous, sizeof(previous) - 1, "%s", g_drv.appsDir);
        previous[sizeof(previous) - 1] = '\0';
        _snprintf(g_drv.appsDir, sizeof(g_drv.appsDir) - 1, "%s", updated);
        g_drv.appsDir[sizeof(g_drv.appsDir) - 1] = '\0';
    }
    // Si la ruta llega tarde (p. ej. tras montar el disco) y el adaptador aun
    // no esta listo, permitir un reintento acotado (max kMaxLateFwRetries) para
    // evitar bucles infinitos si el firmware sigue ausente.
    if (strcmp(previous, updated) != 0) {
        InterlockedExchange(&g_drv.dongleIniReloadRequested, 1);
        InterlockedExchange(&g_drv.coldState, COLD_IDLE);
    }
    if (strcmp(previous, updated) != 0 &&
        g_drv.device != NULL &&
        !g_drv.adapterInfo.hciReady) {
        const LONG curStage = InterlockedCompareExchange(&g_drv.stage, 0, 0);
        u8 fwState = BT_FW_NOT_ATTEMPTED;
        if (g_drv.lockInit) {
            EnterCriticalSection(&g_drv.lock);
            fwState = g_drv.adapterInfo.firmwareState;
            LeaveCriticalSection(&g_drv.lock);
        }
        if (curStage == USB_STAGE_HCI_INIT ||
            (curStage == USB_STAGE_ERROR &&
             (fwState == BT_FW_MISSING || fwState == BT_FW_NOT_ATTEMPTED))) {
            const LONG retryNo = InterlockedIncrement(&g_drv.lateFwRetryCount);
            if (retryNo <= kMaxLateFwRetries) {
                InterlockedExchange(&g_drv.hciInitRetries, 0);
                InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
                InterlockedExchange(&g_drv.coldCooldownUntilMs, 0);
                InterlockedExchange(&g_drv.hciRecoverCooldownUntilMs, 0);
                InterlockedCompareExchange(&g_drv.stage, USB_STAGE_HCI_INIT, curStage);
                InterlockedExchange(&g_drv.adapterChangedForUi, 1);
                LogInfo("[BT-FW] Ruta de datos actualizada (%s); reintento acotado %ld/%ld de firmware (stage=%ld fw=%u).",
                        updated, static_cast<long>(retryNo), static_cast<long>(kMaxLateFwRetries),
                        static_cast<long>(curStage), static_cast<unsigned>(fwState));
            } else {
                LogInfo("[BT-FW] Ruta actualizada (%s) pero limite de reintentos alcanzado (%ld/%ld); sin bucle.",
                        updated, static_cast<long>(retryNo), static_cast<long>(kMaxLateFwRetries));
            }
        }
    }
}

bool UsbBtDriver::ReloadFirmware(const char* hintAppsDir, char* outFoundPath, size_t outCap) {
    if (outFoundPath && outCap > 0u) outFoundPath[0] = '\0';

    char localAppsDir[260];
    char expectedFile[64];
    localAppsDir[0] = '\0';
    expectedFile[0] = '\0';

    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        if (hintAppsDir && hintAppsDir[0] != '\0') {
            _snprintf(g_drv.appsDir, sizeof(g_drv.appsDir) - 1, "%s", hintAppsDir);
            g_drv.appsDir[sizeof(g_drv.appsDir) - 1] = '\0';
            InterlockedExchange(&g_drv.dongleIniReloadRequested, 1);
        }
        _snprintf(localAppsDir, sizeof(localAppsDir) - 1, "%s", g_drv.appsDir);
        localAppsDir[sizeof(localAppsDir) - 1] = '\0';
        if (g_drv.adapterInfo.firmwareFile[0] != '\0') {
            _snprintf(expectedFile, sizeof(expectedFile) - 1, "%s", g_drv.adapterInfo.firmwareFile);
            expectedFile[sizeof(expectedFile) - 1] = '\0';
        }
        LeaveCriticalSection(&g_drv.lock);
    } else {
        if (hintAppsDir && hintAppsDir[0] != '\0') {
            _snprintf(localAppsDir, sizeof(localAppsDir) - 1, "%s", hintAppsDir);
        } else {
            _snprintf(localAppsDir, sizeof(localAppsDir) - 1, "%s", g_drv.appsDir);
        }
        localAppsDir[sizeof(localAppsDir) - 1] = '\0';
    }

    // Accion explicita del Manager: restablecer contador de reintentos acotados.
    InterlockedExchange(&g_drv.lateFwRetryCount, 0);

    const bool adapterAttached = (BtGetActiveDevice() != NULL);
#if ANYLINK_WIFI_AIC
    AicBootStatus aicSt;
    AicBoot_GetStatus(&aicSt);
    if (!adapterAttached && aicSt.state != AIC_BOOT_IDLE) {
        AicFolder folder;
        const bool complete = AicFw_PickFolder(kAicFwDirs, kAicFwDirCount, AicBoot_ChipWord(), &folder) == AIC_FOLDER_COMPLETE;
        AicBoot_RequestRetry();
        LogInfo("[BT-AIC] Verificacion Manager: archivos del AIC8800D80 %s%s.",
                complete ? "completos en " : "incompletos", complete ? folder.dir : "");
        if (outFoundPath && outCap > 0u) {
            _snprintf(outFoundPath, outCap - 1u, "%s", complete ? folder.dir : "sin adaptador");
            outFoundPath[outCap - 1u] = '\0';
        }
        return complete;
    }
#endif
    char foundPath[320];
    foundPath[0] = '\0';

    if (!adapterAttached) {
        // Sin adaptador acoplado: probar nombres canonicos representativos de
        // todas las familias soportadas (Realtek, Broadcom, Intel, MediaTek).
        static const char* const kCanonicalProbes[] = {
            "rtl8761bu_fw.bin",
            "rtl8761b_fw.bin",
            "rtl8761a_fw.bin",
            "rtl8761cu_fw.bin",
            "rtl8821c_fw.bin",
            "rtl8822cu_fw.bin",
            "rtl8851bu_fw.bin",
            "rtl8852bu_fw.bin",
            "BCM20702A1-0a5c-21e8.hcd",
            "BCM20702A1-0a5c-21e6.hcd",
            "BCM43142A0-0a5c-21d7.hcd",
            "ibt-20-1-4.sfi",
            "ibt-18-16-1.sfi",
            "BT_RAM_CODE_MT7922_1_1_hdr.bin",
            "mt7668pr2h.bin"
        };
        const char* matchedName = NULL;
        const bool packOk = FwStore_FindAnyFirmware(
            localAppsDir, kCanonicalProbes,
            static_cast<int>(sizeof(kCanonicalProbes) / sizeof(kCanonicalProbes[0])),
            &matchedName, foundPath, sizeof(foundPath), NULL, 0u);
        if (packOk) {
            if (outFoundPath && outCap > 0u) {
                _snprintf(outFoundPath, outCap - 1u, "%s", foundPath);
                outFoundPath[outCap - 1u] = '\0';
            }
            LogInfo("[BT-FW] Verificacion Manager (sin adaptador acoplado, pack canonico '%s'): DETECTADO -> %s",
                    matchedName ? matchedName : "?", foundPath);
            return true;
        }
        if (outFoundPath && outCap > 0u) {
            _snprintf(outFoundPath, outCap - 1u, "sin adaptador");
            outFoundPath[outCap - 1u] = '\0';
        }
        LogInfo("[BT-FW] Verificacion Manager: sin adaptador acoplado (carpeta='%s').", localAppsDir);
        return false;
    }

    const char* probeName = expectedFile[0] ? expectedFile : "rtl8761bu_fw.bin";
    const bool detected = FwStore_FindFirmware(localAppsDir, probeName, foundPath, sizeof(foundPath), NULL, 0u);
    if (detected && outFoundPath && outCap > 0u) {
        _snprintf(outFoundPath, outCap - 1u, "%s", foundPath);
        outFoundPath[outCap - 1u] = '\0';
    }
    LogInfo("[BT-FW] Verificacion Manager (dir='%s', archivo='%s'): %s%s%s",
            localAppsDir, probeName,
            detected ? "DETECTADO" : "NO_DETECTADO",
            detected ? " -> " : "",
            detected ? foundPath : "");

    // Si hay dongle acoplado esperando firmware, relanzar inicializacion ahora.
    if (detected && g_drv.device != NULL && !g_drv.adapterInfo.hciReady) {
        const LONG curStage = InterlockedCompareExchange(&g_drv.stage, 0, 0);
        if (curStage == USB_STAGE_ERROR || curStage == USB_STAGE_HCI_INIT) {
            InterlockedExchange(&g_drv.hciInitRetries, 0);
            InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
            InterlockedExchange(&g_drv.coldCooldownUntilMs, 0);
            InterlockedExchange(&g_drv.hciRecoverCooldownUntilMs, 0);
            InterlockedCompareExchange(&g_drv.stage, USB_STAGE_HCI_INIT, curStage);
            InterlockedExchange(&g_drv.adapterChangedForUi, 1);
            LogInfo("[BT-FW] Relanzando carga de firmware tras verificacion positiva desde Manager.");
        }
    }
    return detected;
}

UsbBtDriver::UsbBtDriver()
    : m_initialized(0),
      m_shuttingDown(0),
      m_titlePauseUntil(0),
      m_audioCapture(NULL),
      m_bootGuardEnabled(true),
      m_bootGuardSeconds(20) {
}

void UsbBtDriver::PauseForTitleChange(unsigned int ms) {
    if (ms == 0u) ms = 1u;
    const LONG until = static_cast<LONG>(AnyLink_NowMs() + ms);
    InterlockedExchange(&m_titlePauseUntil, until);
    InterlockedExchange(&g_btTitlePauseUntil, until);
}

void UsbBtDriver::PauseForCloudExit(unsigned int ms) {
    InterlockedExchange(&g_btCloudPauseUntil,
                        static_cast<LONG>(AnyLink_NowMs() + (ms != 0u ? ms : 1u)));
}

void UsbBtDriver::BindAudioCapture(AudioCapture* capture) {
    m_audioCapture = capture;
#ifdef _XBOX
    g_drv.audioCapture = capture;
#endif
}

void UsbBtDriver::StopAudioForExit() {
#ifdef _XBOX
    __try {
        g_drv.btStack.StopStreamOnError("salida Manager");
        // Desconectar el ACL de audio para liberar el dongle antes de Aurora.
        // Los slots HID son independientes y siguen enlazados.
        g_drv.btStack.CancelOrDisconnect();
        LogInfo("[BT-AUDIO] Stream y ACL de audio detenidos antes de lanzar Aurora.");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
#endif
}

void UsbBtDriver::PauseAudioForTitleExit(unsigned int pauseMs) {
#ifdef _XBOX
    __try {
        const unsigned int ms = pauseMs ? pauseMs : 7000u;
        const DWORD until = AnyLink_NowMs() + static_cast<DWORD>(ms);
        InterlockedExchange(&g_drv.audioExitPauseUntilMs, static_cast<LONG>(until ? until : 1u));
        LogInfo("[BT-AUDIO] A2DP mantiene stream/AVDTP %u ms con silencio SBC valido por transicion de titulo.",
                static_cast<unsigned>(ms));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
#else
    (void)pauseMs;
#endif
}

void UsbBtDriver::SetOhciRescanEnabled(bool enabled) {
#ifdef _XBOX
    (void)enabled;
    // Nunca tocar registros OHCI: en ABadAvatar/XeUnshackle un SetPortReset
    // sobre un puerto equivocado deja la consola sin Wi-Fi y desconecta la
    // unidad USB. Se mantiene el ajuste por compatibilidad, pero sin efecto.
    LogInfo("[BT-COLD] Rescan OHCI IGNORADO: deshabilitado por seguridad "
            "(Wi-Fi y unidades USB intactos).");
#else
    (void)enabled;
#endif
}

void UsbBtDriver::SetBleEnabled(bool enabled) {
#ifdef _XBOX
    // El worker aplica la preferencia y es el unico que consume eventos HCI.
    InterlockedExchange(&g_bleEnabledRequested, enabled ? 1 : 0);
    BtWorkerSignalFromDpc();
#else
    (void)enabled;
#endif
}

void UsbBtDriver::SetAudioQuality(u8 quality) {
#ifdef _XBOX
    g_preInitAudioQuality = (quality != 0u) ? 1u : 0u;
    g_drv.btStack.SetAudioQuality(quality);
    LogInfo("[BT-AUDIO] Calidad %s (0=validada bp38, 1=HQ).",
            (quality != 0u) ? "HQ" : "validada");
#else
    (void)quality;
#endif
}

void UsbBtDriver::SetAudioLowLatency(bool enabled) {
#ifdef _XBOX
    InterlockedExchange(&g_audioLowLatency, enabled ? 1 : 0);
    LogInfo("[BT-AUDIO] Modo %s (buffers %s).",
            enabled ? "baja latencia" : "prioridad calidad",
            enabled ? "~21 ms" : "~32-43 ms");
#else
    (void)enabled;
#endif
}

void UsbBtDriver::SetHciCommandTimeoutMs(unsigned int ms) {
#ifdef _XBOX
    if (ms != 0u && ms < 100u) ms = 100u;
    if (ms > 10000u) ms = 10000u;
    g_preInitHciCmdTimeoutMs = ms;
    g_drv.hciCmdTimeoutOverrideMs = ms;
    LogInfo("[BT] Timeout de comandos HCI: %s.", ms ? "personalizado" : "automatico");
#else
    (void)ms;
#endif
}

void UsbBtDriver::SetBootGuard(bool enabled, unsigned int seconds) {
    m_bootGuardEnabled = enabled;
    if (seconds < 8u)  seconds = 8u;
    if (seconds > 60u) seconds = 60u;
    m_bootGuardSeconds = seconds;
#ifdef _XBOX
    LogInfo("[BT-BOOT] Guard de arranque %s (%u s).",
            enabled ? "ACTIVADO" : "desactivado", seconds);
#endif
}

bool UsbBtDriver::IsBootGuardReady() const {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_drv.bootGuardEnabled, 0, 0) == 0) return true;
    return InterlockedCompareExchange(&g_drv.bootGuardReady, 0, 0) != 0;
#else
    return true;
#endif
}

void UsbBtDriver::SetColdPort(unsigned char ctrl, unsigned char port) {
#ifdef _XBOX
    g_preInitColdCtrl = ctrl;
    g_preInitColdPort = port;
    g_drv.coldCtrl = ctrl;
    g_drv.coldPort = port;
    InterlockedExchange(&g_drv.coldPortValid,
                        (ctrl != 0xFFu && port != 0xFFu) ? 1 : 0);
    InterlockedExchange(&g_drv.coldPortResetDone, 0);
    if (ctrl != 0xFFu && port != 0xFFu) {
        LogInfo("[BT-COLD] Puerto recordado del dongle: c=%u p=%u.",
                static_cast<unsigned>(ctrl), static_cast<unsigned>(port));
    }
#else
    (void)ctrl; (void)port;
#endif
}

bool UsbBtDriver::GetLearnedPort(unsigned char& ctrl, unsigned char& port) {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_drv.learnedPortValid, 0, 0) == 0) {
        return false;
    }
    ctrl = g_drv.learnedCtrl;
    port = g_drv.learnedPort;
    InterlockedExchange(&g_drv.learnedPortValid, 0);
    return (ctrl != 0xFFu && port != 0xFFu);
#else
    (void)ctrl; (void)port;
    return false;
#endif
}

static bool BootGuardReadyNow() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_drv.bootGuardEnabled, 0, 0) == 0) return true;
    if (InterlockedCompareExchange(&g_drv.bootGuardReady, 0, 0) != 0) return true;
    const DWORD now = AnyLink_NowMs();
    if (static_cast<LONG>(now - g_drv.bootGuardUntilMs) < 0) return false;
    InterlockedExchange(&g_drv.bootGuardReady, 1);
    if (InterlockedExchange(&g_drv.bootGuardLogged, 1) == 0) {
        LogInfo("[BT-BOOT] Guard liberado a t=%u ms (hack=%s): logo superado; iniciando HCI y reconexion BT.",
                static_cast<unsigned>(now), ANYLINK_HACK_TAG);
    }
    return true;
#else
    return true;
#endif
}

// --- Acceso compartido al boot guard (USB Ethernet / modulos pasivos) ---
// En arranque en frio el guard retiene todo trabajo USB/HCI hasta superar el
// logo de Xbox. USB Ethernet usa estas funciones para aplicar el mismo gate.
bool UsbBt_BootGuardConfigured() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_bootGuardConfigured, 0, 0) != 0;
#else
    return true;
#endif
}

bool UsbBt_BootGuardReadyForEnet() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_bootGuardConfigured, 0, 0) == 0) return false;
    return BootGuardReadyNow();
#else
    return true;
#endif
}

bool UsbBt_BootGuardColdBoot() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_bootGuardColdBoot, 0, 0) != 0;
#else
    return false;
#endif
}

unsigned int UsbBt_BootGuardRemainingMs() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_bootGuardConfigured, 0, 0) == 0) return 0u;
    if (InterlockedCompareExchange(&g_drv.bootGuardEnabled, 0, 0) == 0) return 0u;
    if (InterlockedCompareExchange(&g_drv.bootGuardReady, 0, 0) != 0) return 0u;
    const DWORD now = AnyLink_NowMs();
    if (static_cast<LONG>(now - g_drv.bootGuardUntilMs) >= 0) return 0u;
    return static_cast<unsigned int>(g_drv.bootGuardUntilMs - now);
#else
    return 0u;
#endif
}

// BT-COLD / BT-RECOVER en curso (usado por AmpJack xw para no coincidir nunca
// con resets/sondeos USB ni inicializacion HCI de BT).
bool UsbBt_IsColdOrRecoverActive() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_drv.btActivityDepth, 0, 0) > 0) return true;
    if (InterlockedCompareExchange(&g_drv.coldBootProbeActive, 0, 0) != 0) return true;
    if (g_drv.forceDetachDevice != NULL) return true;
    if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) return true;
    return false;
#else
    return false;
#endif
}

// Fase corta de enumeracion/reset USB de BT (excluye la subida de firmware HCI
// de ~4-10 s sobre EP0 para que ENET-COLD en otro controlador raiz no tenga que
// esperar 12-48 s tras el boot guard).
bool UsbBt_IsColdUsbReenumBusy() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_drv.coldBootProbeActive, 0, 0) != 0) return true;
    if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) return true;
    if (InterlockedCompareExchange(&g_drv.resetReenumPending, 0, 0) != 0) return true;
    if (g_drv.forceDetachDevice != NULL) return true;
    if (UsbCold_IsBlocked(USB_COLD_OWNER_ENET)) return true;
    return false;
#else
    return false;
#endif
}

unsigned int UsbBt_GetColdActivityEndMs() {
#ifdef _XBOX
    return static_cast<unsigned int>(InterlockedCompareExchange(&g_btActivityEndMs, 0, 0));
#else
    return 0u;
#endif
}

void UsbBt_SkipColdPorts() {
#ifdef _XBOX
    InterlockedExchange(&g_coldParkedDone, 1);
#endif
}

// xw: bloquear re-oferta USBD si BT esta en frio/recovery o si hay un
// dispositivo BT gestionado o en transicion de acople/desmontaje.
bool UsbBt_BlocksUsbdRescan() {
#ifdef _XBOX
    if (UsbBt_IsColdOrRecoverActive()) return true;
    if (BtGetActiveDevice() != NULL) return true;
    if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0) return true;
    if (InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) return true;
    const LONG st = InterlockedCompareExchange(&g_drv.stage, 0, 0);
    if (st == USB_STAGE_SET_CONFIG || st == USB_STAGE_READ_CONFIG ||
        st == USB_STAGE_SET_INTERFACE || st == USB_STAGE_HCI_INIT ||
        st == USB_STAGE_REMOVING) return true;
    if (InterlockedCompareExchange(&g_coldUsbOwner, 0, 0) != USB_COLD_OWNER_NONE) return true;
    return false;
#else
    return false;
#endif
}

// --- Propietario atomico unico BT <-> ENET (sin locks bloqueantes) ---------
bool UsbCold_IsBlocked(int owner) {
#ifdef _XBOX
    (void)owner;
    const LONG cur = InterlockedCompareExchange(&g_coldUsbOwner, 0, 0);
    if (cur != USB_COLD_OWNER_NONE) return true;
    const uint32_t now = static_cast<uint32_t>(AnyLink_NowMs());
    const LONG pause = InterlockedCompareExchange(&g_coldUsbPauseUntilMs, 0, 0);
    if (pause != 0 && static_cast<int32_t>(now - static_cast<uint32_t>(pause)) < 0) return true;
    return false;
#else
    (void)owner;
    return false;
#endif
}

bool UsbCold_Acquire(int owner) {
#ifdef _XBOX
    if (!UsbColdOwnerPolicy::IsValidOwner(owner)) return false;
    const uint32_t now = static_cast<uint32_t>(AnyLink_NowMs());
    const LONG pause = InterlockedCompareExchange(&g_coldUsbPauseUntilMs, 0, 0);
    if (pause != 0 &&
        !UsbColdOwnerPolicy::CanAcquire(owner, USB_COLD_OWNER_NONE, now, true,
                                        static_cast<uint32_t>(pause))) {
        return false;
    }
    if (InterlockedCompareExchange(&g_coldUsbOwner, owner, USB_COLD_OWNER_NONE) != USB_COLD_OWNER_NONE) {
        return false;
    }
    // Un propietario pudo haber publicado una pausa justo antes del CAS.
    const LONG releasedPause = InterlockedCompareExchange(&g_coldUsbPauseUntilMs, 0, 0);
    if (releasedPause != 0 &&
        !UsbColdOwnerPolicy::CanAcquire(owner, USB_COLD_OWNER_NONE, AnyLink_NowMs(), true,
                                       static_cast<uint32_t>(releasedPause))) {
        InterlockedCompareExchange(&g_coldUsbOwner, USB_COLD_OWNER_NONE, owner);
        return false;
    }
    return true;
#else
    (void)owner;
    return true;
#endif
}

void UsbCold_Release(int owner, bool didUsbReset) {
#ifdef _XBOX
    if (!UsbColdOwnerPolicy::IsValidOwner(owner) ||
        InterlockedCompareExchange(&g_coldUsbOwner, 0, 0) != owner) return;
    const uint32_t now = static_cast<uint32_t>(AnyLink_NowMs());
    const uint32_t pauseUntil = UsbColdOwnerPolicy::PauseUntilForRelease(didUsbReset, now, 1500u);
    InterlockedExchange(&g_coldUsbPauseUntilMs, static_cast<LONG>(pauseUntil));
    InterlockedCompareExchange(&g_coldUsbOwner, USB_COLD_OWNER_NONE, owner);
    __lwsync();
#else
    (void)owner; (void)didUsbReset;
#endif
}


// Hay ciclos automaticos de recuperacion en curso (boot guard, HCI init,
// cold-probe o recovery runtime): los avisos de error al usuario se omiten
// mientras cualquier reintento automatico siga vivo.
static bool AutoRecoveryActive() {
#ifdef _XBOX
    if (!UsbBt_BootGuardReadyForEnet()) return true;
    const LONG stage = InterlockedCompareExchange(&g_drv.stage, 0, 0);
    if (stage == USB_STAGE_HCI_INIT || stage == USB_STAGE_REMOVING) return true;
    if (InterlockedCompareExchange(&g_drv.runtimeStallRecoveryPending, 0, 0) != 0) return true;
    if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0) return true;
    if (g_drv.forceDetachDevice != NULL) return true;
    if (stage != USB_STAGE_READY) {
        const LONG cold = InterlockedCompareExchange(&g_drv.coldState, 0, 0);
        if (cold != static_cast<LONG>(COLD_ATTACHED)) return true;
    }
    return false;
#else
    return false;
#endif
}

static bool ColdVoiceHooksDeferPending() {
#ifdef _XBOX
    if (AmpJack_IsVoiceHooksBusy()) return true;
    const DWORD done = AmpJack_GetVoiceHooksDoneAtMs();
    if (done == 0u) return false;
    return (AnyLink_NowMs() - done) < 2500u;
#else
    return false;
#endif
}

void UsbBtDriver::WorkerThreadLoop() {
#ifdef _XBOX
    __try {
        g_drv.workerStartTicks = AnyLink_NowMs();
        while (InterlockedCompareExchange(&g_drv.workerRunning, 0, 0) != 0 &&
               InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0) {
            BtWorkerNoteLoop();
            Health_Beat(HT_BT, "bucle");
            if (InterlockedExchange(&g_drv.dongleIniReloadRequested, 0) != 0) {
                DongleIni_Reload(g_drv.appsDir);
                InterlockedExchange(&g_drv.dongleIniLoadDone, 1);
                InterlockedExchange(&g_drv.adapterChangedForUi, 1);
            }

            // Diagnostico diferido de callbacks obsoletos (nunca se loguea en DPC).
            if (InterlockedExchange(&g_drv.staleRemoveLogPending, 0) != 0) {
                LogInfo("[BT] RemoveDevice obsoleto ignorado (node=%p, activo=%p, gen=%ld).",
                        reinterpret_cast<void*>(static_cast<size_t>(
                            InterlockedCompareExchange(&g_drv.staleRemoveLogNode, 0, 0))),
                        reinterpret_cast<void*>(static_cast<size_t>(
                            InterlockedCompareExchange(&g_drv.staleRemoveLogActive, 0, 0))),
                        static_cast<long>(InterlockedCompareExchange(&g_drv.staleRemoveLogGen, 0, 0)));
            }
            if (InterlockedExchange(&g_drv.transitionLogPending, 0) != 0) {
                LogInfo("[BT] Nodo anterior cerrado limpiamente; transicion al AddDevice pendiente sin FAST_PROBE.");
            }
            {
                static LONG s_callsDroppedLogged = 0;
                const LONG lost = LfLoad(&g_btUsbdCalls.dropped);
                if (lost != s_callsDroppedLogged) {
                    s_callsDroppedLogged = lost;
                    LogError("[BT] Cola de llamadas USBD llena: %ld perdidas en total (maximo en cola=%ld de %u).",
                             static_cast<long>(lost), static_cast<long>(LfLoad(&g_btUsbdCalls.highWater)),
                             static_cast<unsigned>(kBtUsbdCallRingCap));
                }
            }
            if (InterlockedExchange(&g_drv.staleCompletionIgnored, 0) != 0) {
                LogInfo("[BT] Completado(s) de generacion obsoleta ignorados por attachGen.");
            }

            // AddDevice BT diferido: rechazos, cierre diferido y acople solo
            // en el worker pasivo (el callback DPC solo toca atomos O(1)).
            {
                const LONG deferredRem = InterlockedExchange(&g_btDeferredRemoveComplete, 0);
                if (deferredRem != 0) {
                    PostBtUsbdCall(BT_USBD_OP_REMOVE_COMPLETE_RAW,
                                   reinterpret_cast<void*>(static_cast<size_t>(deferredRem)),
                                   NULL, BT_USBD_TAG_NONE);
                }
                DrainDeferredAddRejects();
                const bool waitPend = ServicePendingBtAddDevice();
                if (waitPend) {
                    Sleep(10);
                    continue;
                }
            }

            // Fase 4: maquina de estados de arranque en frio / cooldown.
            {
                const DWORD nowCold = AnyLink_NowMs();
                const bool bgReady = BootGuardReadyNow();
                LONG cst = InterlockedCompareExchange(&g_drv.coldState, 0, 0);
                const LONG stageTop = InterlockedCompareExchange(&g_drv.stage, 0, 0);
                const bool removingTop =
                    (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                     stageTop == USB_STAGE_REMOVING);
                if (g_drv.device != NULL && !removingTop &&
                    cst != static_cast<LONG>(COLD_ATTACHED) &&
                    cst != static_cast<LONG>(COLD_FAULT_COOLDOWN)) {
                    cst = static_cast<LONG>(COLD_ATTACHED);
                    InterlockedExchange(&g_drv.coldState, cst);
                } else if (g_drv.device == NULL &&
                           (cst == static_cast<LONG>(COLD_ATTACHED) ||
                            cst == static_cast<LONG>(COLD_SURGICAL_RESET))) {
                    // El adaptador desaparecio (desconexion inesperada o cierre
                    // tras reset): volver a IDLE para reanudar el sondeo. Antes
                    // COLD_ATTACHED quedaba pegado y nunca se recuperaba.
                    cst = static_cast<LONG>(COLD_IDLE);
                    InterlockedExchange(&g_drv.coldState, cst);
                }
                if (cst == static_cast<LONG>(COLD_IDLE)) {
                    if (g_drv.device != NULL) {
                        cst = static_cast<LONG>(COLD_ATTACHED);
                    } else if (!bgReady) {
                        cst = static_cast<LONG>(COLD_WAIT_BOOT_GUARD);
                        LogInfo("[BT-COLD] Estado WAIT_BOOT_GUARD; el logo de Xbox debe terminar antes de sondear.");
                    } else if (InterlockedExchange(&g_drv.runtimeStallRecoveryPending, 0) != 0) {
                        // 0xC0051005 en runtime: FAST_PROBE automatico con cooldown
                        // para no martillar el puerto si el dongle sigue inestable.
                        const DWORD lastRec = g_drv.runtimeRecoveryLastMs;
                        LONG recCount = InterlockedCompareExchange(&g_drv.runtimeRecoveryCount, 0, 0);
                        if (lastRec == 0u || (nowCold - lastRec) >= 120000u) {
                            recCount = 0;
                        } else {
                            recCount = InterlockedIncrement(&g_drv.runtimeRecoveryCount);
                        }
                        if (recCount == 0) InterlockedExchange(&g_drv.runtimeRecoveryCount, 0);
                        g_drv.runtimeRecoveryLastMs = nowCold;
                        DWORD waitMs = 500u;
                        if (recCount == 1) waitMs = 3000u;
                        else if (recCount >= 2) waitMs = 10000u;
                        cst = static_cast<LONG>(COLD_FAST_PROBE);
                        InterlockedExchange(&g_drv.coldProbeAttempts, 0);
                        InterlockedExchange(&g_drv.coldResetCount, 0);
                        InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
                        InterlockedExchange(&g_drv.coldPortKey, 0);
                        InterlockedExchange(&g_drv.nextColdProbeMs,
                                            static_cast<LONG>(nowCold + waitMs));
                        LogInfo("[BT-COLD] FAST_PROBE automatico tras desconexion inesperada 0xC0051005 "
                                "(recuperacion runtime=%ld, espera=%u ms; cooldown activo).",
                                static_cast<long>(recCount), static_cast<unsigned>(waitMs));
                    } else {
                        cst = static_cast<LONG>(COLD_FAST_PROBE);
                        InterlockedExchange(&g_drv.coldProbeAttempts, 0);
                        const DWORD probeDelay = (InterlockedCompareExchange(
                            &g_drv.coldDirectAttachPending, 0, 0) != 0) ? 0u : 1000u;
                        InterlockedExchange(&g_drv.nextColdProbeMs,
                                            static_cast<LONG>(nowCold + probeDelay));
                        LogInfo("[BT-COLD] Estado FAST_PROBE (sondas rapidas iniciales%s).",
                                probeDelay == 0u ? ", Direct attach inmediato" : "");
                    }
                    InterlockedExchange(&g_drv.coldState, cst);
                }
                if (cst == static_cast<LONG>(COLD_WAIT_BOOT_GUARD) && bgReady) {
                    cst = static_cast<LONG>(COLD_FAST_PROBE);
                    InterlockedExchange(&g_drv.coldProbeAttempts, 0);
                    InterlockedExchange(&g_drv.coldResetCount, 0);
                    InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
                    InterlockedExchange(&g_drv.nextColdProbeMs, static_cast<LONG>(nowCold + 500u));
                    InterlockedExchange(&g_drv.coldState, cst);
                    LogInfo("[BT-COLD] Guard liberado -> FAST_PROBE.");
                }
                if (cst == static_cast<LONG>(COLD_FAULT_COOLDOWN)) {
                    const DWORD until = static_cast<DWORD>(InterlockedCompareExchange(&g_drv.coldCooldownUntilMs, 0, 0));
                    if (static_cast<LONG>(nowCold - until) >= 0) {
                        InterlockedExchange(&g_drv.hciRecoverAttempts, 0);
                        InterlockedExchange(&g_drv.hciInitRetries, 0);
                        InterlockedExchange(&g_drv.coldProbeAttempts, 0);
                        InterlockedExchange(&g_drv.coldResetCount, 0);
                        InterlockedExchange(&g_drv.coldDirectAttachCount, 0);
                        InterlockedExchange(&g_drv.coldCooldownUntilMs, 0);
                        InterlockedExchange(&g_drv.hciRecoverCooldownUntilMs, 0);
                        if (g_drv.device != NULL) {
                            InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
                            InterlockedExchange(&g_drv.stage, USB_STAGE_HCI_INIT);
                            cst = static_cast<LONG>(COLD_ATTACHED);
                            LogInfo("[BT-COLD] Cooldown terminado: reiniciando HCI/firmware sobre el dongle presente.");
                        } else {
                            InterlockedExchange(&g_drv.stage, USB_STAGE_NONE);
                            InterlockedExchange(&g_drv.nextColdProbeMs, static_cast<LONG>(nowCold));
                            cst = static_cast<LONG>(COLD_FAST_PROBE);
                            LogInfo("[BT-COLD] Cooldown terminado: reanudando sondeo en frio.");
                        }
                        InterlockedExchange(&g_drv.coldState, cst);
                    }
                }
            }

            // Desconexion solicitada desde el Manager: se procesa SIEMPRE,
            // aunque el worker este en pausa de titulo o el adaptador no este
            // READY (antes solo se miraba en READY y el boton era "adorno").
            ServiceUserDisconnects();

            // Pausa de salida de Cloud (solo si se armo el arreglo).
            {
                const DWORD cloudUntil = static_cast<DWORD>(
                    InterlockedCompareExchange(&g_btCloudPauseUntil, 0, 0));
                if (cloudUntil != 0u) {
                    if (static_cast<LONG>(AnyLink_NowMs() - cloudUntil) < 0) {
                        Sleep(50);
                        continue;
                    }
                    InterlockedExchange(&g_btCloudPauseUntil, 0);
                    LogInfo("[CLOUD-BC] BT: pausa de salida de Cloud terminada.");
                }
            }

            if (ServiceDevRestart()) {
                Sleep(20);
                continue;
            }

            // Pausa por cambio de titulo: no tocar el dongle mientras Aurora
            // esta arrancando. Evita HCI_Reset sin respuesta + cuelgue.
            {
                static bool pauseLogged = false;
                const DWORD pauseUntil = static_cast<DWORD>(
                    InterlockedCompareExchange(&g_btTitlePauseUntil, 0, 0));
                const LONG stageNow = BtRemoval_Stage();
                // La pausa SOLO aplica si el adaptador se esta (re)iniciando.
                // Si ya esta READY (audio/HID activos), NO se pausa: pausar el
                // worker mataba el streaming A2DP al cambiar de titulo.
                const bool reinitStage =
                    (stageNow == USB_STAGE_NONE || stageNow == USB_STAGE_HCI_INIT ||
                     stageNow == USB_STAGE_ERROR);
                if (pauseUntil != 0u && reinitStage) {
                    if (static_cast<LONG>(AnyLink_NowMs() - pauseUntil) < 0) {
                        if (!pauseLogged) {
                            pauseLogged = true;
                            LogInfo("[BT] Pausa por cambio de titulo activa; no se toca el dongle (hasta t=%u).",
                                    static_cast<unsigned>(pauseUntil));
                        }
                        Sleep(50);
                        continue;
                    }
                    InterlockedExchange(&g_btTitlePauseUntil, 0);
                    if (pauseLogged) {
                        pauseLogged = false;
                        LogInfo("[BT] Pausa por titulo terminada; reanudando USB/BT.");
                    }
                    if (InterlockedCompareExchange(&g_drv.stage, 0, 0) == USB_STAGE_ERROR) {
                        InterlockedExchange(&g_drv.stage, USB_STAGE_NONE);
                    }
                } else if (pauseUntil != 0u) {
                    // Enlace ya activo: se ignora la pausa para no cortar audio.
                    InterlockedExchange(&g_btTitlePauseUntil, 0);
                    if (pauseLogged) {
                        pauseLogged = false;
                        LogInfo("[BT] Pausa de titulo omitida: enlace ya activo.");
                    }
                }
            }

            const bool bootReady = BootGuardReadyNow();
            if (bootReady) ServiceDeviceReportScan();
            if (bootReady && InterlockedCompareExchange(&g_cold24GhzProbeDone, 0, 0) == 0) {
                ProbeAndResetColdBoot24GHzDonglesOnce();
            }
            if (bootReady) {
                ServiceModeSwitchGiveBack();
#if ANYLINK_WIFI_AIC
                ServiceAicBootStatus();
#endif
                ProbeColdModeSwitchOnce();
                ReofferColdPortsOnce();
            }
            if (bootReady && InterlockedExchange(&g_drv.bootStallDetected, 0) != 0) {
                LogInfo("[BT-RECOVER] 0xC0051005 detectado durante boot guard: recuperacion quirurgica "
                        "inmediata en el primer HCI_Reset tras liberar el guard.");
            }
            if (bootReady &&
                g_drv.forceDetachDevice != NULL &&
                InterlockedCompareExchange(&g_drv.stage, 0, 0) == USB_STAGE_ERROR &&
                g_drv.device == g_drv.forceDetachDevice &&
                static_cast<LONG>(AnyLink_NowMs() - g_drv.forceDetachAtMs) >= 0) {
                void* devToDrop = g_drv.forceDetachDevice;
                g_drv.forceDetachDevice = NULL;
                InterlockedExchange(&g_drv.hciResetRecoveryDone, 0);
                InterlockedExchange(&g_drv.hciInitRetries, 0);
                LogInfo("[BT] El reset USB no re-enumero el dongle; cerrando el nodo y reintentando cold-probe.");
                UsbdRemoveDeviceCb(devToDrop);
            }

            if (InterlockedExchange(&g_drv.attachLogPending, 0) != 0) {
                BtAdapterInfo snap;
                GetAdapterInfo(snap);
                LogInfo("[BT] Adaptador USB-HCI acoplado: VID=0x%04X PID=0x%04X (%s) | EP Intr=0x%02X (%uB) | BulkIn=0x%02X(h=0x%08X) BulkOut=0x%02X(h=0x%08X)",
                        static_cast<unsigned>(snap.vendorId),
                        static_cast<unsigned>(snap.productId),
                        snap.profile.name ? snap.profile.name : "Generico",
                        static_cast<unsigned>(snap.intrInAddr),
                        static_cast<unsigned>(snap.intrInMaxPkt),
                        static_cast<unsigned>(snap.bulkInAddr),
                        static_cast<unsigned>(g_drv.bulkInHandle),
                        static_cast<unsigned>(snap.bulkOutAddr),
                        static_cast<unsigned>(g_drv.bulkOutHandle));
            }

            if (InterlockedExchange(&g_drv.xinObsPending, 0) != 0) {
                LogInfo("[XBOX-OBS] VID=0x%04X PID=0x%04X devClass=0x%02X/0x%02X/0x%02X (nativo, no reclamado)",
                        static_cast<unsigned>(g_drv.xinObsVid),
                        static_cast<unsigned>(g_drv.xinObsPid),
                        static_cast<unsigned>(g_drv.xinObsDevClass),
                        static_cast<unsigned>(g_drv.xinObsDevSub),
                        static_cast<unsigned>(g_drv.xinObsDevProto));
                if (g_drv.xinObsVid == 0x045Eu && g_drv.xinObsPid == 0x028Eu) {
                    u32 cycleMs = 0u;
                    u32 prevRep = 0u;
                    if (HidUsb_CheckRecentFlydigi2412Cycle(&cycleMs, &prevRep) && Config_GetDiagVerbose()) {
                        LogInfo("[FLYDIGI-DIAG] Ciclo Direwolf 4 detectado: 04B4:2412 -> 045E:028E (+%u ms; reportes previos=%u; 045E:028E no reclamado globalmente).",
                                static_cast<unsigned>(cycleMs), static_cast<unsigned>(prevRep));
                    }
                }
            }

            if (InterlockedExchange(&g_drv.aicSemiObsPending, 0) != 0) {
                LogInfo("[BT-DIAG] AICSemi detectado en modo almacenamiento USB (VID=0x%04X PID=0x%04X cls=0x%02X) y sin cambio de modo (usb_modeswitch=%d, maximo %d intentos por arranque).",
                        static_cast<unsigned>(g_drv.aicSemiObsVid),
                        static_cast<unsigned>(g_drv.aicSemiObsPid),
                        static_cast<unsigned>(g_drv.aicSemiObsDevClass),
                        UsbModeSwitch_GetMode(), MSW_MAX_ATTEMPTS);
                if (BtGetActiveDevice() == NULL) {
                    if (g_drv.lockInit) {
                        EnterCriticalSection(&g_drv.lock);
                        g_drv.adapterInfo.vendorId = g_drv.aicSemiObsVid;
                        g_drv.adapterInfo.productId = g_drv.aicSemiObsPid;
                        g_drv.adapterInfo.devClass = g_drv.aicSemiObsDevClass;
                        _snprintf(g_drv.adapterInfo.chipsetFamily, sizeof(g_drv.adapterInfo.chipsetFamily) - 1, "AICSemi Storage");
                        g_drv.adapterInfo.chipsetFamily[sizeof(g_drv.adapterInfo.chipsetFamily) - 1] = '\0';
                        LeaveCriticalSection(&g_drv.lock);
                    }
                    SetAdapterDiagStatus("AICSemi modo almacenamiento (no soportado)",
                                         "AICSemi 368B:8D81/A69C en modo CD/storage; cambio de modo apagado o agotado");
                    InterlockedExchange(&g_drv.adapterChangedForUi, 1);
                }
            }

            if (InterlockedExchange(&g_drv.hidObsPending, 0) != 0) {
                LogInfo("[HID-OBS] VID=0x%04X PID=0x%04X class=0x03/%02X/%02X (no reclamado; driver nativo intacto)",
                        static_cast<unsigned>(g_drv.hidObsVid),
                        static_cast<unsigned>(g_drv.hidObsPid),
                        static_cast<unsigned>(g_drv.hidObsSub),
                        static_cast<unsigned>(g_drv.hidObsProto));
            }

            if (InterlockedExchange(&g_drv.detachLogPending, 0) != 0) {
                LogInfo("[BT] Adaptador USB Bluetooth desconectado de forma segura.");
                if (AutoRecoveryActive() || g_dev.Running()) {
                    LogInfo("[BT-RECOVER] Aviso de desconexion al usuario omitido: recuperacion automatica en curso.");
                } else {
                    BtNotifyReconnect("adapter-disconnected");
                }
            }

            if (InterlockedExchange(&g_drv.errorLogPending, 0) != 0) {
                LONG err = InterlockedCompareExchange(&g_drv.lastUsbError, 0, 0);
                if (err != 0) {
                    InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
                    SetDriverLastError(static_cast<u32>(err), "Error USB-HCI: 0x%08X", static_cast<unsigned>(err));
                    LogError("[BT] Error USB-HCI reportado: 0x%08X", static_cast<unsigned>(err));
                    const bool stalled = (err == static_cast<LONG>(0xC0051005L));
                    if (stalled) {
                        const LONG st = InterlockedCompareExchange(&g_drv.stage, 0, 0);
                        if (st == USB_STAGE_HCI_INIT && !bootReady) {
                            if (InterlockedExchange(&g_drv.bootStallDetected, 1) == 0) {
                                LogInfo("[BT-RECOVER] 0xC0051005 durante boot guard: el primer HCI_Reset tras "
                                        "el guard ejecutara reset quirurgico inmediato.");
                            }
                        } else if (st == USB_STAGE_READY && g_drv.device != NULL) {
                            if (InterlockedExchange(&g_drv.runtimeStallRecoveryPending, 1) == 0) {
                                InterlockedExchange(&g_drv.recoverRequested, 1);
                                LogInfo("[BT-RECOVER] 0xC0051005 en runtime (READY): recuperacion automatica "
                                        "iniciada; FAST_PROBE activo si el dongle se desconecta.");
                            }
                        }
                    }
                    if (stalled || AutoRecoveryActive()) {
                        LogInfo("[BT-RECOVER] Aviso de error USB-HCI omitido al usuario: recuperacion automatica en curso.");
                    } else {
                        const LONG stageNowErr = InterlockedCompareExchange(&g_drv.stage, 0, 0);
                        if (stageNowErr != USB_STAGE_READY || BtGetActiveDevice() == NULL) {
                            BtNotifyReconnect("usb-hci-error");
                        } else {
                            // Error transitorio con el adaptador todavia operativo:
                            // se conserva el aviso generico existente.
                            ShowConsoleNotification(LT(LT_BT_ERROR));
                        }
                    }
                }
            }

            if (InterlockedExchange(&g_drv.bulkErrorPending, 0) != 0) {
                LONG bErr = InterlockedCompareExchange(&g_drv.lastBulkError, 0, 0);
                InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
                LogError("[BT-ACL-RX] Error Bulk IN transitorio: 0x%08X", static_cast<unsigned>(bErr));
                if (bErr == static_cast<LONG>(0xC0051005L) &&
                    InterlockedCompareExchange(&g_drv.stage, 0, 0) == USB_STAGE_READY &&
                    g_drv.device != NULL) {
                    if (InterlockedExchange(&g_drv.runtimeStallRecoveryPending, 1) == 0) {
                        InterlockedExchange(&g_drv.recoverRequested, 1);
                        LogInfo("[BT-RECOVER] 0xC0051005 Bulk IN en runtime: recuperacion automatica y "
                                "FAST_PROBE tras desconexion habilitados.");
                    }
                }
            }
            {
                static DWORD s_lastDropLogMs = 0u;
                static u32 s_loggedEv = 0u;
                static u32 s_loggedAcl = 0u;
                static u32 s_seenEv = 0u;
                const u32 evDrop = static_cast<u32>(InterlockedCompareExchange(&g_btRx->evtDropped, 0, 0));
                const u32 aclDrop = static_cast<u32>(InterlockedCompareExchange(&g_btRx->aclDropped, 0, 0)) +
                                    g_btRx->aclReasm.droppedOversize + g_btRx->aclReasm.droppedBad;
                const u32 nowMs = AnyLink_NowMs();
                if (evDrop != s_seenEv) {
                    s_seenEv = evDrop;
                    if (evDrop != 0u) g_drv.btStack.OnHciEventsLost();
                }
                // Solo cuando cambian: antes se repetia cada 3 s el resto de la sesion.
                if ((evDrop != s_loggedEv || aclDrop != s_loggedAcl) && (nowMs - s_lastDropLogMs) >= 3000u) {
                    s_lastDropLogMs = nowMs;
                    s_loggedEv = evDrop;
                    s_loggedAcl = aclDrop;
                    LogInfo("[BT-RX] Descartes acumulados: eventos=%u acl=%u (oversize=%u bad=%u evBad=%u).",
                            static_cast<unsigned>(evDrop), static_cast<unsigned>(aclDrop),
                            static_cast<unsigned>(g_btRx->aclReasm.droppedOversize),
                            static_cast<unsigned>(g_btRx->aclReasm.droppedBad),
                            static_cast<unsigned>(g_btRx->evtReasm.droppedBad));
                }
            }

            LONG curStage = BtRemoval_Stage();
            const bool reconfigBusy = (InterlockedCompareExchange(&g_drv.reconfiguringEp0, 0, 0) != 0);
            if (!reconfigBusy &&
                (curStage == USB_STAGE_HCI_INIT || curStage == USB_STAGE_READY) &&
                InterlockedCompareExchange(&g_drv.intrArmed, 0, 0) == 0 &&
                InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                g_drv.device != NULL && g_drv.intrTrb.endpoint != 0) {
                InterlockedExchange(&g_drv.consecutiveIntrErrors, 0);
                RequestArmInterruptInFromWorker();
            }
            if (!reconfigBusy &&
                (curStage == USB_STAGE_READY) &&
                g_drv.bulkInHandle != 0 &&
                InterlockedCompareExchange(&g_drv.bulkInArmed, 0, 0) == 0 &&
                InterlockedCompareExchange(&g_btRx->aclBackpressure, 0, 0) == 0 &&
                InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
                g_drv.device != NULL) {
                InterlockedExchange(&g_drv.consecutiveBulkInErrors, 0);
                RequestArmBulkInFromWorker();
            }

            if (curStage == USB_STAGE_HCI_INIT) {
                if (!bootReady) {
                    if (InterlockedExchange(&g_drv.bootWaitLogged, 1) == 0) {
                        LogInfo("[BT-BOOT] Adaptador retenido: esperando a que pase el logo de Xbox "
                                "antes de inicializar HCI.");
                    }
                } else {
                    const void* devBeforeInit = BtGetActiveDevice();
                    const LONG genBeforeInit = BtCurrentAttachGen();
                    const bool initOk = RunHciInitializationSequence();
                    if (!initOk) {
                        if (InterlockedCompareExchange(&g_drv.removing, 0, 0) != 0 ||
                            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) != 0 ||
                            BtGetActiveDevice() == NULL ||
                            InterlockedCompareExchange(&g_drv.stage, 0, 0) != USB_STAGE_HCI_INIT ||
                            BtGetActiveDevice() != devBeforeInit ||
                            BtCurrentAttachGen() != genBeforeInit ||
                            InterlockedCompareExchange(&g_drv.pendingAttachFlag, 0, 0) != 0) {
                            // El reset/re-enumeracion provoco nodo nuevo o transicion
                            // pendiente: el worker continua con el nodo nuevo sin error.
                            continue;
                        }
                        const LONG retry = InterlockedIncrement(&g_drv.hciInitRetries);
                        bool fwFailure = false;
                        if (g_drv.lockInit) {
                            EnterCriticalSection(&g_drv.lock);
                            fwFailure = (g_drv.adapterInfo.firmwareState == BT_FW_MISSING ||
                                         g_drv.adapterInfo.firmwareState == BT_FW_FAILED);
                            LeaveCriticalSection(&g_drv.lock);
                        }
                        if (!fwFailure && BtRecoverCyclesExhausted()) {
                            // Tope duro 3/3: no mas resets USB ni reintentos agresivos.
                            BtNotifyRecoverExhaustedOnce();
                            SetAdapterDiagStatus("ERROR: BT dongle no respondio (3/3)",
                                                 "3/3 ciclos de recuperacion agotados; resets USB detenidos");
                            InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                            InterlockedExchange(&g_drv.adapterChangedForUi, 1);
                            continue;
                        }
                        if (!fwFailure && retry == 1) {
                            LogInfo("[BT] Reintentando inicializacion HCI en 800 ms (1/2)...");
                            Sleep(800);
                        } else if (!fwFailure && BtGetActiveDevice() != NULL && g_drv.p_ResetDevice != NULL) {
                            UsbColdOwnerHold coldHold(USB_COLD_OWNER_BT);
                            if (!coldHold.AcquireWait(3000u)) {
                                coldHold.Release();
                                Sleep(20);
                                continue;
                            }
                            uint32_t cycleNum = 0u;
                            if (BtTryConsumeRecoverCycle(cycleNum)) {
                                void* devToReset = BtGetActiveDevice();
                                if (BtRecoverResetPolicy::ShouldRelocateBeforeReset(cycleNum)) {
                                    void* located = FindCurrentVerifiedBtResetNode();
                                    if (located != NULL) {
                                        if (located != devToReset) {
                                            LogInfo("[BT-RECOVER] Ciclo %u/3: PortNode re-localizado "
                                                    "pasivamente RootHub->PortNode: activo=%p vigente=%p.",
                                                    static_cast<unsigned>(cycleNum), devToReset, located);
                                        }
                                        devToReset = located;
                                    }
                                }
                                LogInfo("[BT-RECOVER] Ciclo %u/3: reset USB quirurgico de recuperacion tras reintento "
                                        "sobre nodo=%p (gen=%u)...",
                                        static_cast<unsigned>(cycleNum), devToReset,
                                        static_cast<unsigned>(BtCurrentAttachGen()));
                                const DWORD detachDelay = ResetBtNodeAndWait(devToReset, coldHold);
                                const bool resetExecuted = coldHold.didReset;
                                LogInfo("[BT-RECOVER] Ciclo %u/3: UsbdResetDevice ejecutado=%d "
                                        "(forceDetach=%u ms%s).",
                                        static_cast<unsigned>(cycleNum),
                                        resetExecuted ? 1 : 0, static_cast<unsigned>(detachDelay),
                                        resetExecuted ? ", esperando AddDevice" : ", Direct attach pendiente");
                            } else {
                                SetAdapterDiagStatus("ERROR: BT dongle no respondio (3/3)",
                                                     "3/3 ciclos de recuperacion agotados; resets USB detenidos");
                                InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                                InterlockedExchange(&g_drv.adapterChangedForUi, 1);
                                coldHold.Release();
                                continue;
                            }
                            coldHold.Release();
                        } else {
                            LogError("[BT] Error definitivo inicializando HCI (ep0St=0x%08X intrArmed=%ld lastErr=0x%08X fw=%d).",
                                     static_cast<unsigned>(InterlockedCompareExchange(&g_drv.ctrlStatus, 0, 0)),
                                     InterlockedCompareExchange(&g_drv.intrArmed, 0, 0),
                                     static_cast<unsigned>(InterlockedCompareExchange(&g_drv.lastUsbError, 0, 0)),
                                     fwFailure ? 1 : 0);
                            if (!fwFailure) {
                                SetAdapterDiagStatus("ERROR: HCI init failed",
                                                     "HCI_Reset/recovery failed; cooldown 30 s");
                                const bool notified = BtNotifyReconnect("hci-init-failed");
                                LogInfo("[BT-RECOVER] HCI init fallido definitivamente; cooldown 30 s (%s).",
                                        notified ? "aviso de reconexion mostrado" : "aviso ya mostrado en este episodio");
                            } else {
                                // Conservar FIRMWARE MISSING/FAILED y su motivo exacto.
                                if (g_drv.lockInit) {
                                    EnterCriticalSection(&g_drv.lock);
                                    g_drv.adapterInfo.hciReady = false;
                                    LeaveCriticalSection(&g_drv.lock);
                                }
                            }
                            InterlockedExchange(&g_drv.stage, USB_STAGE_ERROR);
                            EnterColdFaultCooldown(30000u);
                            InterlockedExchange(&g_drv.adapterChangedForUi, 1);
                        }
                    }
                }
            } else if (curStage == USB_STAGE_READY) {
                // g_btRecoverCycles es persistente entre re-enumeraciones; solo
                // se reinicia tras HCI completo + 30 s estables en READY.
                if (InterlockedCompareExchange(&g_btRecoverCycles, 0, 0) > 0) {
                    const DWORD readySince = static_cast<DWORD>(
                        InterlockedCompareExchange(&g_drv.hciReadyStableSinceMs, 0, 0));
                    const DWORD nowStableCycles = AnyLink_NowMs();
                    if (readySince == 0u) {
                        InterlockedExchange(&g_drv.hciReadyStableSinceMs, static_cast<LONG>(nowStableCycles));
                    } else if ((nowStableCycles - readySince) >= BT_RECOVER_STABLE_RESET_MS) {
                        const uint32_t curCycles = static_cast<uint32_t>(
                            InterlockedCompareExchange(&g_btRecoverCycles, 0, 0));
                        const uint32_t before = curCycles;
                        uint32_t after = curCycles;
                        if (BtRecoverCyclePolicy::TryResetOnStable(after, true, nowStableCycles - readySince)) {
                            if (InterlockedCompareExchange(&g_btRecoverCycles, static_cast<LONG>(after),
                                                           static_cast<LONG>(before)) == static_cast<LONG>(before)) {
                                InterlockedExchange(&g_btRecoverExhaustedNotified, 0);
                                InterlockedExchange(&g_btRecoverStoppedLogged, 0);
                                InterlockedExchange(&g_drv.hciReadyStableSinceMs, 0);
                                LogInfo("[BT-RECOVER] 30 s estables con HCI completo: g_btRecoverCycles reiniciado a 0.");
                            }
                        }
                    }
                }
                if (InterlockedCompareExchange(&g_drv.hciRecoverAttempts, 0, 0) > 0) {
                    const DWORD recLast = g_drv.hciRecoverLastMs;
                    const DWORD nowStable = AnyLink_NowMs();
                    if (recLast != 0u && (nowStable - recLast) >= 120000u) {
                        InterlockedExchange(&g_drv.hciRecoverAttempts, 0);
                        g_drv.hciRecoverLastMs = 0u;
                        LogInfo("[BT-RECOVER] 120 s estables: contador de recuperaciones HCI reiniciado.");
                    }
                }
                if (InterlockedExchange(&g_drv.recoverRequested, 0) != 0 || g_drv.btStack.NeedsAclReset()) {
                    RecoverHciOnce();
                    if (InterlockedCompareExchange(&g_drv.stage, 0, 0) != USB_STAGE_READY) {
                        continue;
                    }
                }
                const bool bleEnabled = g_drv.bleHciReady && LfLoad(&g_bleEnabledRequested) != 0;
                if (bleEnabled != g_drv.btStack.IsBleEnabled()) {
                    g_drv.btStack.SetBleEnabled(bleEnabled);
                    LogInfo("[BLE] %s por configuracion.", bleEnabled ? "Activado" : "Desactivado");
                }
                if (InterlockedExchange(&g_drv.profileModeRequested, 0) != 0) {
                    LONG modeVal = InterlockedCompareExchange(&g_drv.pendingProfileMode, 0, 0);
                    g_drv.btStack.SetAudioProfileMode(static_cast<int>(modeVal));
                }

                // Serializacion de escaneos: HCI_Inquiry SOLO a partir de una
                // peticion explicita (usuario/Manager/IPC) o de promover UNA vez
                // un diferido de esa misma peticion. En IDLE nunca se re-encola
                // (el bug anterior con InterlockedExchange dentro del else-if
                // reactivaba HCI_Inquiry en bucle cada vuelta del worker).
                {
                    const bool wasReq = InterlockedExchange(&g_drv.scanRequested, 0) != 0;
                    const bool wasDef = InterlockedCompareExchange(&g_drv.scanDeferred, 0, 0) != 0;
                    const bool scanningNow = InterlockedCompareExchange(&g_drv.scanning, 0, 0) != 0;
                    bool reqFlag = wasReq;
                    bool defFlag = wasDef;
                    const DWORD nowScan = AnyLink_NowMs();
                    const DWORD backoffUntil = static_cast<DWORD>(
                        InterlockedCompareExchange(&g_drv.scanBackoffUntilMs, 0, 0));
                    const long backoffRemaining = static_cast<long>(nowScan - backoffUntil);
                    const bool streamAct = g_drv.btStack.IsStreamActive();
                    const bool audioBusy = g_drv.btStack.IsAudioBusy();
                    const int scanAct = BtScanPolicy::WorkerConsume(
                        reqFlag, defFlag, scanningNow, streamAct, audioBusy, backoffRemaining);
                    if (reqFlag != wasReq && reqFlag) {
                        InterlockedExchange(&g_drv.scanRequested, 1);
                    }
                    if (defFlag != wasDef) {
                        InterlockedExchange(&g_drv.scanDeferred, defFlag ? 1 : 0);
                    }
                    if (scanAct == BT_SCAN_ACTION_DEFER) {
                        if (BtScanPolicy::ShouldDeferInquiry(streamAct, audioBusy)) {
                            LogInfo("[BT-SCAN] Escaneo BR/EDR diferido: audio A2DP/AVDTP activo (peticion explicita).");
                        } else {
                            LogInfo("[BT-SCAN] Escaneo BR/EDR diferido por backoff (%ld ms restantes).",
                                    static_cast<long>(backoffUntil - nowScan));
                        }
                    } else if (scanAct == BT_SCAN_ACTION_REQUEUE) {
                        LogInfo("[BT-SCAN] Peticion explicita diferida reanudada tras despejarse la radio.");
                    } else if (scanAct == BT_SCAN_ACTION_RUN) {
                        if (InterlockedCompareExchange(&g_drv.scanning, 1, 0) == 0) {
                            InterlockedExchange(&g_drv.scanDeferred, 0);
                            InterlockedExchange(&g_drv.scanRequested, 0);
                            RunBluetoothDiscoveryScan();
                        }
                    }
                }

                // Conectar justo despues de desconectar: espera a que el cierre termine.
                if (InterlockedCompareExchange(&g_drv.connectRequested, 0, 0) != 0 &&
                    g_drv.btStack.CanConnect(g_drv.pendingConnectTarget.bdAddr) &&
                    InterlockedExchange(&g_drv.connectRequested, 0) != 0) {
                    BtDiscoveredDevice target;
                    bool manualConnect = false;
                    EnterCriticalSection(&g_drv.lock);
                    target = g_drv.pendingConnectTarget;
                    manualConnect = (InterlockedCompareExchange(&g_drv.pendingConnectManual, 0, 0) != 0);
                    LeaveCriticalSection(&g_drv.lock);
                    if (g_drv.bulkInHandle != 0) {
                        RequestArmBulkInFromWorker();
                    }
                    g_drv.btStack.BeginConnection(target, manualConnect);
                }

                // Despachar eventos HCI y paquetes ACL L2CAP hacia la pila Fase 2.3
                // (presupuesto por vuelta: si el dongle inunda, el resto se
                // procesa en la siguiente pasada en vez de atrapar este hilo)
                u8 evt[kHciEvtMaxBytes];
                u16 evtLen = 0;
                for (int budget = 0; budget < 64 && PopHciEvent(evt, evtLen, sizeof(evt)); ++budget) {
                    BtWorkerNotePacket();
                    g_drv.btStack.OnHciEvent(evt, evtLen);
                }

                u8 acl[kAclMaxBytes];
                u16 aclLen = 0;
                for (int budget = 0; budget < 64 && PopAclPacket(acl, aclLen, sizeof(acl)); ++budget) {
                    BtWorkerNotePacket();
                    g_drv.btStack.OnAclPacket(acl, aclLen);
                }
                // Liberar backpressure Bulk IN cuando el anillo baja del 50 %.
                if (InterlockedCompareExchange(&g_btRx->aclBackpressure, 0, 0) != 0) {
                    if (BtRx_AclCount(*g_btRx) <= (kAclRxRingCap / 2)) {
                        InterlockedExchange(&g_btRx->aclBackpressure, 0);
                        if (curStage == USB_STAGE_READY && g_drv.bulkInHandle != 0) {
                            RequestArmBulkInFromWorker();
                        }
                    }
                }

                if (g_drv.pExecModule && IsMemoryAddressValid(g_drv.pExecModule)) {
                    const HANDLE curExec = *g_drv.pExecModule;
                    if (curExec != g_drv.lastExecModule) {
                        if (A2dpTitleTransitionPolicy::ShouldStartPause(
                                g_drv.btStack.IsStreamActive(),
                                InterlockedCompareExchange(&g_drv.audioExitPauseUntilMs, 0, 0) != 0,
                                static_cast<uint32_t>(reinterpret_cast<size_t>(g_drv.lastExecModule)),
                                static_cast<uint32_t>(reinterpret_cast<size_t>(curExec)))) {
                            LogInfo("[BT-AUDIO] Transicion de titulo detectada (0x%08X -> 0x%08X); "
                                    "manteniendo A2DP con silencio SBC valido %u ms.",
                                    reinterpret_cast<unsigned>(g_drv.lastExecModule),
                                    reinterpret_cast<unsigned>(curExec),
                                    static_cast<unsigned>(A2DP_TITLE_SILENCE_PAUSE_MS));
                            PauseAudioForTitleExit(A2DP_TITLE_SILENCE_PAUSE_MS);
                            // IMPORTANTE: aqui NO se libera el cliente MEC. Hacerlo en
                            // ABadAvatar/XeUnshackle en CADA cambio de titulo hacia que la
                            // captura se desregistrara y volviera a registrar mientras el
                            // A2DP seguia activo: el audio se entrecortaba y fallaba de forma
                            // constante en esa consola. El MEC solo se suelta en
                            // AnyLink360_PrepareExit() (salida real del Manager a Aurora),
                            // que es donde hace falta para no dejar pantalla negra.
                        }
                        g_drv.lastExecModule = curExec;
                    }
                }

                if (g_drv.btStack.IsStreamActive()) {
                    DWORD nowMs = AnyLink_NowMs();
                    const DWORD exitPauseUntil = static_cast<DWORD>(
                        InterlockedCompareExchange(&g_drv.audioExitPauseUntilMs, 0, 0)
                    );
                    const bool execLoaded =
                        (!g_drv.pExecModule || !IsMemoryAddressValid(g_drv.pExecModule) ||
                         (*g_drv.pExecModule != NULL));
                    const bool inTitlePause = A2dpTitleTransitionPolicy::IsPauseActive(
                        static_cast<uint32_t>(nowMs), static_cast<uint32_t>(exitPauseUntil), execLoaded);

                    if (!g_drv.sbcConfiguredForStream) {
                        RunSbcSelfTestOnce();
                        const int cfgRate = g_drv.btStack.GetNegotiatedSampleRate();
                        const u8  cfgBp   = g_drv.btStack.GetNegotiatedBitpool();
                        const bool cfgJoint = g_drv.btStack.IsJointStereo();
                        g_drv.sbcEncoder.Configure(cfgRate, cfgBp, cfgJoint);
                        g_drv.sbcEncoder.Reset();
                        // Silencio SBC valido pre-codificado (encoder auxiliar
                        // identico) para mantener AVDTP/RTP durante transiciones.
                        g_drv.a2dpSilenceReady = false;
                        g_drv.a2dpSilenceFrameBytes = g_drv.sbcEncoder.GetFrameBytes();
                        g_drv.a2dpSilenceReady = BuildA2dpSilenceSbc(
                            cfgRate, cfgBp, cfgJoint, g_drv.a2dpSilence,
                            static_cast<u16>(sizeof(g_drv.a2dpSilence)),
                            g_drv.a2dpSilenceFrameBytes);
                        g_drv.pcmStageShorts     = 0;
                        g_drv.a2dpPktsSent       = 0;
                        g_drv.a2dpPktsFailed     = 0;
                        g_drv.pcmCheckLogged     = false;
                        g_drv.a2dpPerfFreq       = GetPerfFreq();
                        g_drv.a2dpStreamStartQpc = GetPerfNow();
                        g_drv.a2dpNextSendQpc    = g_drv.a2dpStreamStartQpc;
                        g_drv.a2dpEncQpcTotal    = 0;
                        g_drv.a2dpUsbQpcTotal    = 0;
                        g_drv.a2dpCredStalls     = 0;
                        g_drv.a2dpPcmStalls      = 0;
                        g_drv.a2dpLatencyTrims   = 0;
                        g_drv.a2dpDriftDrops     = 0;
                        g_drv.a2dpYieldStreak    = 0;
                        g_drv.a2dpBitpool.Start(nowMs, cfgBp, g_drv.btStack.GetMinimumBitpool());
                        memset(&g_drv.a2dpDiagLast, 0, sizeof(g_drv.a2dpDiagLast));
                        g_drv.a2dpDiagMs         = nowMs;
                        g_drv.a2dpStreamStartMs  = AnyLink_NowMs();
                        g_drv.a2dpPeakPcm        = 0;
                        g_drv.a2dpLastTelemetryMs = 0;
                        g_drv.a2dpInTitlePause   = false;
                        g_drv.a2dpPrebufPending  = true;
                        g_drv.a2dpPrebufStartMs  = g_drv.a2dpStreamStartMs;
                        g_drv.resamplePhase      = AUDIO_DRIFT_Q16_ONE;
                        g_drv.resamplePrevL      = 0;
                        g_drv.resamplePrevR      = 0;
                        g_drv.lastA2dpTickMs     = g_drv.a2dpStreamStartMs;
                        if (g_drv.audioCapture != NULL) {
                            // Re-registrar el MEC si se solto al salir a Aurora y
                            // descartar solo el cursor A2DP (los demas lectores
                            // conservan su propio curso independiente).
                            g_drv.audioCapture->Initialize();
                            g_drv.audioCapture->ResetReader(AUDIO_READER_A2DP);
                        }
                        g_drv.sbcConfiguredForStream = true;
                        g_drv.a2dpTxFailStreak       = 0;
                        g_drv.a2dpTxErrorNotified    = false;
                    }

                    // El minimo y el negociado los acordo el receptor: cada trama lleva el suyo.
                    if (Config_GetA2dpAdaptiveBitpool() && g_drv.a2dpBitpool.Step(nowMs, g_drv.a2dpCredStalls)) {
                        const int rate = g_drv.btStack.GetNegotiatedSampleRate();
                        const bool joint = g_drv.btStack.IsJointStereo();
                        g_drv.sbcEncoder.Configure(rate, g_drv.a2dpBitpool.current, joint);
                        g_drv.a2dpSilenceFrameBytes = g_drv.sbcEncoder.GetFrameBytes();
                        g_drv.a2dpSilenceReady = BuildA2dpSilenceSbc(
                            rate, g_drv.a2dpBitpool.current, joint, g_drv.a2dpSilence,
                            static_cast<u16>(sizeof(g_drv.a2dpSilence)), g_drv.a2dpSilenceFrameBytes);
                        LogInfo("[BT-A2DP] El adaptador no da abasto: bitpool %u (a2dp_adaptive_bitpool=1).",
                                static_cast<unsigned>(g_drv.a2dpBitpool.current));
                    }

                    if (inTitlePause) {
                        if (!g_drv.a2dpInTitlePause) {
                            g_drv.a2dpInTitlePause = true;
                            g_drv.pcmStageShorts = 0;
                            if (g_drv.audioCapture != NULL) {
                                g_drv.audioCapture->ResetReader(AUDIO_READER_A2DP);
                            }
                            LogInfo("[BT-AUDIO] Transicion de titulo: stream A2DP mantenido con silencio "
                                    "SBC valido (AVDTP/RTP y timestamp continuos, sin pausa muerta).");
                        }
                    } else if (g_drv.a2dpInTitlePause) {
                        g_drv.a2dpInTitlePause = false;
                        InterlockedExchange(&g_drv.audioExitPauseUntilMs, 0);
                        g_drv.pcmStageShorts = 0;
                        g_drv.resamplePhase = AUDIO_DRIFT_Q16_ONE;
                        g_drv.resamplePrevL = 0;
                        g_drv.resamplePrevR = 0;
                        if (g_drv.audioCapture != NULL) {
                            // Descartar solo el audio viejo del titulo anterior
                            // para A2DP; AmpJack/DS4 no se tocan.
                            g_drv.audioCapture->ResetReader(AUDIO_READER_A2DP);
                        }
                        g_drv.a2dpNextSendQpc = GetPerfNow();
                        g_drv.a2dpPrebufPending = true;
                        g_drv.a2dpPrebufStartMs = nowMs;
                        LogInfo("[BT-AUDIO] Transicion de titulo completada -> audio A2DP real "
                                "reanudado (RTP/timestamp continuos).");
                    }

                    u32 dtMs = static_cast<u32>(nowMs - g_drv.lastA2dpTickMs);
                    if (dtMs > 100u) dtMs = 100u;
                    g_drv.lastA2dpTickMs = nowMs;
                    // dtMs ya es tiempo real limitado a 100 ms en ambos modos.
                    BtWorkerTickMs(dtMs);
                    g_drv.btStack.Tick(dtMs);

                    const bool toneMode =
                        (InterlockedCompareExchange(&g_drv.testToneContinuous, 0, 0) != 0) ||
                        (InterlockedCompareExchange(&g_drv.testToneRemainingSamples, 0, 0) > 0);
                    bool prebufSilence = false;
                    if (!inTitlePause && !toneMode && g_drv.a2dpPrebufPending) {
                        const u32 curBuf = g_drv.audioCapture
                            ? g_drv.audioCapture->GetBufferedFrames(AUDIO_READER_A2DP) : 0u;
                        const u32 elapsedPrebuf = static_cast<u32>(nowMs - g_drv.a2dpPrebufStartMs);
                        if (AudioDriftPolicy::ShouldPrebuffer(curBuf, AUDIO_PREBUF_TARGET_FRAMES,
                                                              elapsedPrebuf, AUDIO_PREBUF_MAX_WAIT_MS)) {
                            prebufSilence = true;
                        } else {
                            g_drv.a2dpPrebufPending = false;
                        }
                    }
                    const bool useSilence = A2dpTitleTransitionPolicy::UseSilenceSbc(inTitlePause) || prebufSilence;

                    const int negRate    = g_drv.btStack.GetNegotiatedSampleRate();
                    const u16 maxAcl     = g_drv.btStack.GetMaxAclDataLen();
                    const u16 mediaMtu   = g_drv.btStack.GetRemoteMediaMtu();
                    const u16 frameBytes = g_drv.sbcEncoder.GetFrameBytes();
                    const u16 aclLimit   = (maxAcl > 17u) ? static_cast<u16>(maxAcl - 17u) : 228u;
                    const u16 mtuLimit   = (mediaMtu > 13u) ? static_cast<u16>(mediaMtu - 13u) : 228u;
                    const u16 maxPayload = (aclLimit < mtuLimit) ? aclLimit : mtuLimit;
                    // fpp dinamico: 7 tramas x 89 B (joint bp38) = 623 B SBC ->
                    // 640 B ACL con cabeceras; ~18.7 ms por paquete, sostiene
                    // tiempo real pese al Sleep(1) ~14 ms de la 360.
                    int fpp = (frameBytes > 0u) ? static_cast<int>(maxPayload / frameBytes) : 5;
                    if (fpp < 1) fpp = 1;
                    if (fpp > 8) fpp = 8;
                    const int shortsNeeded = fpp * 256;
                    g_drv.btStack.SetMediaPacketUs(static_cast<u32>(fpp) * 128000000u / static_cast<u32>(negRate));

                    const LONGLONG perfFreq = (g_drv.a2dpPerfFreq > 0) ? g_drv.a2dpPerfFreq : GetPerfFreq();
                    const LONGLONG pktIntervalQpc =
                        (perfFreq * static_cast<LONGLONG>(fpp * 128)) / static_cast<LONGLONG>(negRate);
                    const LONGLONG maxDriftQpc = (perfFreq * 55LL) / 1000LL;

                    LONGLONG qpcNow = GetPerfNow();
                    if (qpcNow - g_drv.a2dpNextSendQpc > maxDriftQpc) {
                        g_drv.a2dpNextSendQpc = qpcNow;
                    }

                    // Telemetria periodica solo con diag_verbose=1 para evitar
                    // escrituras sincronas a disco desde el hilo de audio A2DP
                    // cada 5 s (causa de microcortes cuando el HDD esta ocupado).
                    if (Config_GetDiagVerbose() &&
                        A2dpTelemetryPolicy::IsDue(static_cast<uint32_t>(nowMs),
                                                   static_cast<uint32_t>(g_drv.a2dpLastTelemetryMs))) {
                        g_drv.a2dpLastTelemetryMs = nowMs;
                        LogInfo("[BT-A2DP] vivo: pkts=%u fail=%u credW=%u credDone=%u pcmW=%u latTrim=%u "
                                "ring=%u state=%d pause=%d cred=%u/%u seq=%u ts=%u peakPcm=%u drift=%u",
                                static_cast<unsigned>(g_drv.a2dpPktsSent),
                                static_cast<unsigned>(g_drv.a2dpPktsFailed),
                                static_cast<unsigned>(g_drv.a2dpCredStalls),
                                static_cast<unsigned>(g_drv.btStack.GetAclCompletedCount()),
                                static_cast<unsigned>(g_drv.a2dpPcmStalls),
                                static_cast<unsigned>(g_drv.a2dpLatencyTrims),
                                static_cast<unsigned>(g_drv.audioCapture
                                    ? g_drv.audioCapture->GetBufferedFrames(AUDIO_READER_A2DP) : 0u),
                                static_cast<int>(g_drv.btStack.GetState()),
                                useSilence ? 1 : 0,
                                static_cast<unsigned>(g_drv.btStack.GetAclCreditsAvailable()),
                                static_cast<unsigned>(g_drv.btStack.GetAclCreditsMax()),
                                static_cast<unsigned>(g_drv.btStack.GetRtpSeqNum()),
                                static_cast<unsigned>(g_drv.btStack.GetRtpTimestamp()),
                                static_cast<unsigned>(g_drv.a2dpPeakPcm),
                                static_cast<unsigned>(g_drv.a2dpDriftDrops));
                    }

                    if (Config_GetDiagVerbose() && nowMs - g_drv.a2dpDiagMs >= A2DP_DIAG_INTERVAL_MS) {
                        g_drv.a2dpDiagMs = nowMs;
                        A2dpDiag d;
                        d.bitpool = g_drv.a2dpBitpool.current;
                        d.negotiated = g_drv.btStack.GetNegotiatedBitpool();
                        d.minimum = g_drv.btStack.GetMinimumBitpool();
                        d.mtu = mediaMtu;
                        d.maxAcl = maxAcl;
                        d.framesPerPacket = static_cast<u32>(fpp);
                        d.creditsFree = g_drv.btStack.GetAclCreditsAvailable();
                        d.creditsMax = g_drv.btStack.GetAclCreditsMax();
                        d.credStalls = g_drv.a2dpCredStalls;
                        d.pcmStalls = g_drv.a2dpPcmStalls;
                        d.latencyTrims = g_drv.a2dpLatencyTrims;
                        d.driftDrops = g_drv.a2dpDriftDrops;
                        d.failed = g_drv.a2dpPktsFailed;
                        d.captureFrames = g_drv.audioCapture
                            ? g_drv.audioCapture->GetBufferedFrames(AUDIO_READER_A2DP) : 0u;
                        d.stageShorts = static_cast<u32>(g_drv.pcmStageShorts);
                        d.rate = static_cast<u32>(negRate);
                        char line[320];
                        A2dpDiag_Format(d, g_drv.a2dpDiagLast, line, sizeof(line));
                        g_drv.a2dpDiagLast = d;
                        LogInfo("%s", line);
                    }

                    // Watchdog: if MEC capture stalls across a title switch (e.g. Manager -> Aurora -> Game),
                    // transparently re-register MEC while keeping the A2DP stream alive.
                    static u32 s_lastMecFrames = 0u;
                    static DWORD s_lastMecTick = 0u;
                    const bool execPresent = execLoaded;
                    if (!toneMode && !inTitlePause && g_drv.audioCapture != NULL && execPresent) {
                        AudioCaptureStats mSt;
                        g_drv.audioCapture->GetStats(mSt);
                        if (!mSt.hookInstalled) {
                            g_drv.audioCapture->Initialize();
                            s_lastMecFrames = 0u;
                            s_lastMecTick = nowMs;
                        } else if (mSt.capturedFrames != s_lastMecFrames) {
                            s_lastMecFrames = mSt.capturedFrames;
                            s_lastMecTick = nowMs;
                        } else if (s_lastMecTick != 0u && (nowMs - s_lastMecTick) >= 5000u) {
                            LogInfo("[BT-A2DP] MEC stalled across title transition; re-registering capture client.");
                            g_drv.audioCapture->Shutdown();
                            g_drv.audioCapture->Initialize();
                            s_lastMecFrames = 0u;
                            s_lastMecTick = nowMs;
                        }
                    }

                    // Tolerancia de "enviar ya" = medio intervalo del paquete.
                    // Con FPP grande (UB500, 18.7 ms) equivale a ~9 ms; es solo el
                    // margen para emitir un poco antes de tiempo.
                    // Con FPP chico (CSR 4.0, ACL 320B -> FPP 3, 8 ms) el Sleep(2)
                    // de la 360 dura ~14-17 ms: si solo se envia un paquete por
                    // vuelta, el ritmo se queda en ~17 ms por paquete (la mitad de
                    // lo necesario) y el audio se entrecorta. Con esta tolerancia,
                    // cuando la vuelta llega tarde se emiten 2 paquetes de golpe
                    // (hasta el limite de burst) para recuperar el tiempo perdido.
                    LONGLONG qpcEarlyTol = pktIntervalQpc / 2LL;
                    if (qpcEarlyTol > (perfFreq * 10LL) / 1000LL) {
                        qpcEarlyTol = (perfFreq * 10LL) / 1000LL;
                    }
                    bool sentAnyInBurst = false;
                    for (int burst = 0; burst < 3; ++burst) {
                        for (int budget = 0; budget < 64 && PopHciEvent(evt, evtLen, sizeof(evt)); ++budget) {
                            BtWorkerNotePacket();
                            g_drv.btStack.OnHciEvent(evt, evtLen);
                        }
                        for (int budget = 0; budget < 64 && PopAclPacket(acl, aclLen, sizeof(acl)); ++budget) {
                            BtWorkerNotePacket();
                            g_drv.btStack.OnAclPacket(acl, aclLen);
                        }
                        PumpAclTx();
                        if (!g_drv.btStack.IsStreamActive()) {
                            break;
                        }

                        // Real-time QPC pacing: prevents busy-spin starvation and keeps
                        // exact A2DP cadence without Sleep jitter.
                        const LONGLONG qpcLoop = GetPerfNow();
                        if (qpcLoop + qpcEarlyTol < g_drv.a2dpNextSendQpc) {
                            break;
                        }

                        if (!g_drv.btStack.CanSendMediaPacket()) {
                            ++g_drv.a2dpCredStalls;
                            break;
                        }

                        u8 sbcOut[752];
                        const u8* txPayload = NULL;
                        u16 txBytes = 0;
                        int encodedFrames = 0;

                        if (useSilence && g_drv.a2dpSilenceReady &&
                            static_cast<u32>(fpp) <= A2DP_MAX_SILENCE_FRAMES) {
                            // Silencio SBC valido pre-codificado: mantiene el
                            // stream AVDTP/RTP con timestamp continuo sin CPU.
                            txPayload = g_drv.a2dpSilence;
                            txBytes = static_cast<u16>(fpp * g_drv.a2dpSilenceFrameBytes);
                            encodedFrames = fpp;
                        } else {
                            if (useSilence) {
                                // Fallback: generar silencio por el encoder principal.
                                g_drv.pcmStageShorts = 0;
                                memset(g_drv.pcmStage, 0,
                                       static_cast<size_t>(shortsNeeded) * sizeof(short));
                                g_drv.pcmStageShorts = shortsNeeded;
                            } else if (toneMode) {
                                FillTestToneToStage(negRate, (burst == 0) ? dtMs : 8u);
                            } else {
                                TrimCaptureBacklog();
                                if (g_drv.pcmStageShorts < shortsNeeded) {
                                    AppendAudioToStage(negRate, shortsNeeded - g_drv.pcmStageShorts);
                                }
                                TrimPcmStage();
                            }

                            if (g_drv.pcmStageShorts < shortsNeeded) {
                                ++g_drv.a2dpPcmStalls;
                                break;
                            }

                            bool anyNonZeroStage = false;
                            if (!useSilence) {
                                for (int s = 0; s < shortsNeeded; ++s) {
                                    int v = static_cast<int>(g_drv.pcmStage[s]);
                                    if (v != 0) anyNonZeroStage = true;
                                    u16 mag = static_cast<u16>((v < 0) ? -v : v);
                                    if (mag > g_drv.a2dpPeakPcm) g_drv.a2dpPeakPcm = mag;
                                }

                                if (!toneMode && !g_drv.pcmCheckLogged && anyNonZeroStage) {
                                    g_drv.pcmCheckLogged = true;
                                    LogInfo("[AUDIO-PCM-CHECK] s0..7=%d,%d,%d,%d,%d,%d,%d,%d hex=%04X %04X %04X %04X %04X %04X %04X %04X",
                                            static_cast<int>(g_drv.pcmStage[0]),
                                            static_cast<int>(g_drv.pcmStage[1]),
                                            static_cast<int>(g_drv.pcmStage[2]),
                                            static_cast<int>(g_drv.pcmStage[3]),
                                            static_cast<int>(g_drv.pcmStage[4]),
                                            static_cast<int>(g_drv.pcmStage[5]),
                                            static_cast<int>(g_drv.pcmStage[6]),
                                            static_cast<int>(g_drv.pcmStage[7]),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[0])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[1])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[2])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[3])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[4])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[5])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[6])),
                                            static_cast<unsigned>(static_cast<u16>(g_drv.pcmStage[7])));
                                }
                            }

                            const LONGLONG tEnc0 = GetPerfNow();
                            for (int f = 0; f < fpp; ++f) {
                                u16 fb = g_drv.sbcEncoder.EncodeFrameFromPcm16(
                                    g_drv.pcmStage + (f * 256),
                                    sbcOut + txBytes,
                                    static_cast<u16>(sizeof(sbcOut) - txBytes)
                                );
                                if (fb == 0) break;
                                txBytes = static_cast<u16>(txBytes + fb);
                                ++encodedFrames;
                            }
                            g_drv.a2dpEncQpcTotal += (GetPerfNow() - tEnc0);

                            int remShorts = g_drv.pcmStageShorts - shortsNeeded;
                            if (remShorts < 0) remShorts = 0;
                            if (remShorts > 0) {
                                memmove(g_drv.pcmStage, g_drv.pcmStage + shortsNeeded,
                                        static_cast<size_t>(remShorts) * sizeof(short));
                            }
                            g_drv.pcmStageShorts = remShorts;
                            if (txBytes > 0 && encodedFrames > 0) {
                                txPayload = sbcOut;
                            }
                        }

                        if (txPayload != NULL && txBytes > 0 && encodedFrames > 0) {
                            u32 pcmSamples = A2dpTitleTransitionPolicy::PacketTimestampDelta(
                                static_cast<uint32_t>(encodedFrames));
                            const LONGLONG tUsb0 = GetPerfNow();
                            bool txOk = g_drv.btStack.SendA2dpMediaPacket(
                                txPayload, txBytes, static_cast<u8>(encodedFrames), pcmSamples
                            );
                            g_drv.a2dpUsbQpcTotal += (GetPerfNow() - tUsb0);
                            if (txOk) {
                                sentAnyInBurst = true;
                                g_drv.a2dpTxFailStreak = 0;
                                g_drv.a2dpYieldStreak  = 0;
                                g_drv.a2dpNextSendQpc += pktIntervalQpc;
                                ++g_drv.a2dpPktsSent;
                                if (g_drv.a2dpPktsSent == 50u) {
                                    LONGLONG qpcElapsed = GetPerfNow() - g_drv.a2dpStreamStartQpc;
                                    u32 dtTotal = static_cast<u32>((qpcElapsed * 1000LL) / perfFreq);
                                    u32 encAvgUs = static_cast<u32>((g_drv.a2dpEncQpcTotal * 1000000LL) / (perfFreq * 50LL));
                                    u32 usbAvgUs = static_cast<u32>((g_drv.a2dpUsbQpcTotal * 1000000LL) / (perfFreq * 50LL));
                                    LogInfo("[BT-A2DP] Streaming OK: pkts=50 dt=%ums encUs=%u usbUs=%u credW=%u credDone=%u pcmW=%u latTrim=%u rate=%dHz %s bp=%u fpp=%d frameB=%u maxAcl=%u mediaMtu=%u peakPcm=%u ring=%u sbc=%02X %02X %02X %02X %02X %02X",
                                            static_cast<unsigned>(dtTotal),
                                            static_cast<unsigned>(encAvgUs),
                                            static_cast<unsigned>(usbAvgUs),
                                            static_cast<unsigned>(g_drv.a2dpCredStalls),
                                            static_cast<unsigned>(g_drv.btStack.GetAclCompletedCount()),
                                            static_cast<unsigned>(g_drv.a2dpPcmStalls),
                                            static_cast<unsigned>(g_drv.a2dpLatencyTrims),
                                            negRate,
                                            g_drv.btStack.IsJointStereo() ? "JointStereo" : "Stereo",
                                            static_cast<unsigned>(g_drv.btStack.GetNegotiatedBitpool()),
                                            fpp,
                                            static_cast<unsigned>(frameBytes),
                                            static_cast<unsigned>(maxAcl),
                                            static_cast<unsigned>(mediaMtu),
                                            static_cast<unsigned>(g_drv.a2dpPeakPcm),
                                            static_cast<unsigned>(g_drv.audioCapture
                                                ? g_drv.audioCapture->GetBufferedFrames(AUDIO_READER_A2DP) : 0u),
                                            static_cast<unsigned>(txBytes > 0 ? txPayload[0] : 0),
                                            static_cast<unsigned>(txBytes > 1 ? txPayload[1] : 0),
                                            static_cast<unsigned>(txBytes > 2 ? txPayload[2] : 0),
                                            static_cast<unsigned>(txBytes > 3 ? txPayload[3] : 0),
                                            static_cast<unsigned>(txBytes > 4 ? txPayload[4] : 0),
                                            static_cast<unsigned>(txBytes > 5 ? txPayload[5] : 0));
                                }
                            } else {
                                ++g_drv.a2dpPktsFailed;
                                ++g_drv.a2dpTxFailStreak;
                                if (g_drv.a2dpTxFailStreak >= 20u && !g_drv.a2dpTxErrorNotified) {
                                    g_drv.a2dpTxErrorNotified = true;
                                    u32 usbdSt = static_cast<u32>(
                                        InterlockedCompareExchange(&g_drv.lastBulkOutUsbdStatus, 0, 0)
                                    );
                                    SetDriverLastError(
                                        usbdSt,
                                        "Stream detenido tras 20 fallos Bulk OUT (USBD_STATUS=0x%08X)",
                                        static_cast<unsigned>(usbdSt)
                                    );
                                    g_drv.btStack.StopStreamOnError("20 errores consecutivos en Bulk OUT");
                                    ShowConsoleNotification(LT(LT_BT_AUDIO_CLOSED));
                                } else {
                                    Sleep(2);
                                }
                                break;
                            }
                            // Bombear la cola ACL DENTRO del bucle de streaming.
                            // Sin esto, los paquetes A2DP se acumulaban y la cola
                            // se llenaba (20 fallos -> stream detenido).
                            PumpAclTx();
                        }
                    }

                    // Smart pacing sleep: yield cleanly without starving game/loader threads on CPU 5.
                    PumpAclTx();
                    const LONGLONG remQpc = g_drv.a2dpNextSendQpc - GetPerfNow();
                    if (!sentAnyInBurst && (remQpc > (perfFreq * 4LL) / 1000LL || ++g_drv.a2dpYieldStreak >= 12u)) {
                        g_drv.a2dpYieldStreak = 0u;
                        BtWorkerWait(2);
                    } else {
                        BtWorkerWait(1);
                    }
                    continue;
                } else {
                    g_drv.btStack.Tick(BtWorkerTickMs(25u));
                    g_drv.sbcConfiguredForStream = false;
                    g_drv.a2dpInTitlePause = false;
                    InterlockedExchange(&g_drv.audioExitPauseUntilMs, 0);
                }
            } else if (curStage == USB_STAGE_REMOVING) {
                BtRemoval_Service();
                g_drv.sbcConfiguredForStream = false;
                Sleep(10);
                continue;
            } else {
                // Reset OHCI dirigido DESACTIVADO: en esta consola el puerto
                // recordado resulto ser la unidad USB y tumbaba Manager/BT.
                // Fase 4: sondeo en frio controlado por maquina de estados con
                // backoff (2 s rapidos -> 10 -> 20 -> 30 s), sin morir nunca.
                {
                    const LONG cst = InterlockedCompareExchange(&g_drv.coldState, 0, 0);
                    if ((cst == static_cast<LONG>(COLD_FAST_PROBE) ||
                         cst == static_cast<LONG>(COLD_BACKOFF_PROBE)) &&
                        curStage == USB_STAGE_NONE &&
                        g_drv.device == NULL &&
                        bootReady &&
                        InterlockedCompareExchange(&g_drv.coldBootProbeActive, 0, 0) == 0) {
                        const bool voiceDefer = ColdVoiceHooksDeferPending();
                        const bool ownerBusy = UsbCold_IsBlocked(USB_COLD_OWNER_BT);
                        if (voiceDefer || ownerBusy) {
                            if (InterlockedExchange(&g_drv.coldVoiceDeferLogged, 1) == 0) {
                                if (voiceDefer) {
                                    LogInfo("[BT-COLD] Sondeo/reset diferido: esperando a que cierre la ventana de hooks de voz de AmpJack (+2.5 s).");
                                } else {
                                    LogInfo("[BT-COLD] Sondeo/reset diferido: turno USB ocupado por ENET-COLD o pausa de 1.5 s.");
                                }
                            }
                            InterlockedExchange(&g_drv.nextColdProbeMs, static_cast<LONG>(AnyLink_NowMs() + 250u));
                        } else {
                            const DWORD nowMs = AnyLink_NowMs();
                            const DWORD nextMs = static_cast<DWORD>(InterlockedCompareExchange(&g_drv.nextColdProbeMs, 0, 0));
                            if (static_cast<LONG>(nowMs - nextMs) >= 0) {
                                InterlockedExchange(&g_drv.coldVoiceDeferLogged, 0);
                                const LONG attempt = InterlockedIncrement(&g_drv.coldProbeAttempts);
                                if (attempt == 1 || (attempt % 6) == 0) {
                                    LogInfo("[BT-COLD] Intento %ld (estado=%ld, resets=%ld); sondeando USB...",
                                            static_cast<long>(attempt), static_cast<long>(cst),
                                            static_cast<long>(InterlockedCompareExchange(&g_drv.coldResetCount, 0, 0)));
                                }
                                const bool attached = ProbeAndAttachColdBootDongle();
                                if (attached) {
                                    InterlockedExchange(&g_drv.coldState, static_cast<LONG>(COLD_ATTACHED));
                                } else {
                                    if (attempt == 6) {
                                        const bool notified = BtNotifyReconnect("cold-no-adapter");
                                        LogInfo("[BT-COLD] Sin adaptador BT tras 6 intentos: recuperacion automatica "
                                                "continua en backoff (%s).",
                                                notified ? "aviso de reconexion mostrado" : "aviso ya mostrado en este episodio");
                                    }
                                    DWORD delay;
                                    LONG nextState;
                                    if (attempt < 4) {
                                        nextState = static_cast<LONG>(COLD_FAST_PROBE);
                                        delay = 2000u;
                                    } else {
                                        nextState = static_cast<LONG>(COLD_BACKOFF_PROBE);
                                        delay = (attempt < 8) ? 10000u : ((attempt < 14) ? 20000u : 30000u);
                                    }
                                    InterlockedExchange(&g_drv.coldState, nextState);
                                    InterlockedExchange(&g_drv.nextColdProbeMs, static_cast<LONG>(nowMs + delay));
                                    if (attempt == 1 || (attempt % 6) == 0) {
                                        LogInfo("[BT-COLD] Sin dongle BT; proximo sondeo en %u ms (modo %s).",
                                                static_cast<unsigned>(delay),
                                                nextState == static_cast<LONG>(COLD_FAST_PROBE) ? "FAST" : "BACKOFF");
                                    }
                                }
                            }
                        }
                    }
                }
                g_drv.sbcConfiguredForStream = false;
                if (InterlockedExchange(&g_drv.scanRequested, 0) != 0) {
                    InterlockedExchange(&g_drv.scanning, 0);
                }
                InterlockedExchange(&g_drv.connectRequested, 0);
                InterlockedExchange(&g_drv.disconnectRequested, 0);
            }

            const bool aclBusy =
                (InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0) ||
                (g_hidTxHead != g_hidTxTail) || (g_audioTxHead != g_audioTxTail);
            const bool hidActive = (BtHid_GetDeviceCount() > 0u) || BleHogp_IsPadReady();
            PumpAclTx();
            BtWorkerWait(BtWorker_WaitMs(g_drv.btStack.IsStreamActive(), aclBusy, hidActive));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[BT] Excepcion controlada en HciWorkerThreadProc: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        InterlockedExchange(&g_drv.scanning, 0);
        ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
    }
#endif
}

bool UsbBtDriver::Initialize() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&m_initialized, 1, 0) != 0) {
        return true;
    }

    __try {
        // SetAppsDir() se llama antes de Initialize(); memset borraria la ruta
        // y el firmware se buscaria en Hdd1:/Hdd: aunque el plugin viva en otra
        // unidad. Conservarla explicitamente.
        char preservedAppsDir[260];
        _snprintf(preservedAppsDir, sizeof(preservedAppsDir), "%s", g_drv.appsDir);
        preservedAppsDir[sizeof(preservedAppsDir) - 1] = '\0';
        memset(&g_drv, 0, sizeof(g_drv));
        InterlockedExchange(&g_btRecoverCycles, 0);
        InterlockedExchange(&g_btRecoverExhaustedNotified, 0);
        InterlockedExchange(&g_btRecoverStoppedLogged, 0);
        g_btNotifyPolicy.Reset();
        InterlockedExchange(&g_cold24GhzProbeDone, 0);
        InterlockedExchange(&g_btActivityEndMs, 0);
        InterlockedExchange(&g_btUsbResetCount, 0);
        InterlockedExchange(&g_btColdReenumCount, 0);
        g_pBtReportDeviceConnect = NULL;
        g_btReportConnectChecked = false;
        g_btColdUnrecLogged = false;
        InterlockedExchange(&g_coldUsbOwner, USB_COLD_OWNER_NONE);
        InterlockedExchange(&g_coldUsbPauseUntilMs, 0);
        InterlockedExchange(&g_btAddRejectProd, 0);
        InterlockedExchange(&g_btAddRejectCons, 0);
        InterlockedExchange(&g_btAddRejectDropped, 0);
        InterlockedExchange(&g_btDeferredRemoveComplete, 0);
        memset((void*)g_btAddRejectRing, 0, sizeof(g_btAddRejectRing));
        g_drv.pendingAttachDevice = NULL;
        ResetAclTxQueues();
        _snprintf(g_drv.appsDir, sizeof(g_drv.appsDir), "%s", preservedAppsDir);
        g_drv.appsDir[sizeof(g_drv.appsDir) - 1] = '\0';
        g_drv.btStack.Reset();
        g_drv.sbcEncoder.Reset();
        g_drv.btStack.SetAudioQuality(g_preInitAudioQuality);
        g_drv.coldCtrl = g_preInitColdCtrl;
        g_drv.coldPort = g_preInitColdPort;
        g_drv.hciCmdTimeoutOverrideMs = g_preInitHciCmdTimeoutMs;
        InterlockedExchange(&g_drv.dongleIniReloadRequested, 1);
        InterlockedExchange(&g_drv.coldPortValid,
                            (g_preInitColdCtrl != 0xFFu && g_preInitColdPort != 0xFFu) ? 1 : 0);
        g_drv.audioCapture = m_audioCapture;
        InitializeCriticalSection(&g_drv.lock);
        g_drv.lockInit = true;
        InitializeCriticalSection(&g_drv.aclTxLock);
        g_drv.aclTxLockInit = true;

        // Guard de arranque: si el plugin se carga al encender (tick bajo),
        // retener HCI y cualquier reset USB hasta que el logo de Xbox termine.
        // Una carga manual posterior desde el dashboard no espera.
        const DWORD bootTick = AnyLink_NowMs();
        const bool coldBoot = (bootTick < static_cast<DWORD>(ANYLINK_COLD_BOOT_WINDOW_MS));
        const bool bootGuardOn = (m_bootGuardEnabled && coldBoot);
        InterlockedExchange(&g_bootGuardColdBoot, coldBoot ? 1 : 0);
        InterlockedExchange(&g_drv.bootGuardEnabled, bootGuardOn ? 1 : 0);
        if (bootGuardOn) {
            DWORD delayMs = static_cast<DWORD>(m_bootGuardSeconds) * 1000u;
            if (delayMs < 8000u)  delayMs = 8000u;
            if (delayMs > 60000u) delayMs = 60000u;
            g_drv.bootGuardUntilMs = bootTick + delayMs;
            LogInfo("[BT-BOOT] Arranque en frio (t=%u ms, hack=%s): Bluetooth retenido %u s "
                    "hasta superar el logo de Xbox.",
                    static_cast<unsigned>(bootTick), ANYLINK_HACK_TAG,
                    static_cast<unsigned>(delayMs / 1000u));
        } else {
            InterlockedExchange(&g_drv.bootGuardReady, 1);
            if (m_bootGuardEnabled) {
                LogInfo("[BT-BOOT] Carga tardia (t=%u ms, hack=%s): guard de arranque omitido.",
                        static_cast<unsigned>(bootTick), ANYLINK_HACK_TAG);
            }
        }
        // Publicar la configuracion SOLO despues de fijar enabled/ready/untilMs
        // para que USB Ethernet nunca observe un estado a medias.
        __lwsync();
        InterlockedExchange(&g_bootGuardConfigured, 1);
        _snprintf(g_drv.adapterInfo.macStr, sizeof(g_drv.adapterInfo.macStr), "00:00:00:00:00:00");
        _snprintf(g_drv.adapterInfo.hciVersionStr, sizeof(g_drv.adapterInfo.hciVersionStr), "N/A");
        g_drv.adapterInfo.matchedInterface = 0xFFu;
        g_drv.adapterInfo.firmwareState = BT_FW_NOT_ATTEMPTED;
        _snprintf(g_drv.adapterInfo.statusText, sizeof(g_drv.adapterInfo.statusText) - 1, "NO ADAPTER");
        g_drv.adapterInfo.statusText[sizeof(g_drv.adapterInfo.statusText) - 1] = '\0';
        g_drv.adapterInfo.reasonText[0] = '\0';
        g_drv.matchedInterface = 0xFFu;
        g_drv.matchedAltSetting = 0u;
        g_drv.matchedBy = BT_DETECT_NONE;

        // Validar version de kernel antes de registrar el objeto USBD.
        // ABI estable en los kernels retail conocidos; en builds desconocidos
        // se falla cerrado (no se registra nada) para evitar E71.
        const WORD build = (IsMemoryAddressValid(XboxKrnlVersion) ? XboxKrnlVersion->Build : 0);
        if (!g_btRx) {
            g_btRx = static_cast<BtRxPath*>(SysMem_Alloc(sizeof(BtRxPath)));
            if (!g_btRx) {
                LogError("[BT] Sin memoria para la recepcion Bluetooth (%u bytes); registro USBD omitido.",
                         static_cast<unsigned>(sizeof(BtRxPath)));
                return false;
            }
            memset(g_btRx, 0, sizeof(BtRxPath));
        }
        if (!IsSupportedKernelBuild(build)) {
            LogError("[BT] Kernel build %u no verificado; registro USBD omitido por seguridad.",
                     static_cast<unsigned>(build));
            return false;
        }
        if (build != 17559u) {
            LogInfo("[BT] Kernel %u soportado en modo compatible (ABI USBD estable).",
                    static_cast<unsigned>(build));
        }

        g_drv.p_AddDeviceComplete      = reinterpret_cast<UsbdAddDeviceComplete_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_ADD_DEVICE_COMPLETE));
        g_drv.p_CancelAsyncTransfer    = reinterpret_cast<UsbdCancelAsyncTransfer_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_CANCEL_ASYNC_TRANSFER));
        g_drv.p_GetDeviceSpeed         = reinterpret_cast<UsbdGetDeviceSpeed_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_DEVICE_SPEED));
        g_drv.p_GetEndpointDescriptor  = reinterpret_cast<UsbdGetEndpointDescriptor_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_ENDPOINT_DESCRIPTOR));
        g_drv.p_OpenDefaultEndpoint    = reinterpret_cast<UsbdOpenDefaultEndpoint_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_OPEN_DEFAULT_ENDPOINT));
        g_drv.p_OpenEndpoint           = reinterpret_cast<UsbdOpenEndpoint_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_OPEN_ENDPOINT));
        g_drv.p_QueueAsyncTransfer     = reinterpret_cast<UsbdQueueAsyncTransfer_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_ASYNC_TRANSFER));
        g_drv.p_CloseDefaultEndpoint   = reinterpret_cast<UsbdQueueCloseDefaultEp_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_CLOSE_DEFAULT_EP));
        g_drv.p_CloseEndpoint          = reinterpret_cast<UsbdQueueCloseEndpoint_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_QUEUE_CLOSE_ENDPOINT));
        g_drv.p_RemoveDeviceComplete   = reinterpret_cast<UsbdRemoveDeviceComplete_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REMOVE_DEVICE_COMPLETE));
        g_drv.p_RegisterDriverObject   = reinterpret_cast<UsbdRegisterDriverObject_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_REGISTER_DRIVER_OBJECT));
        g_drv.p_UnregisterDriverObject = reinterpret_cast<UsbdUnregisterDriverObject_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_UNREGISTER_DRIVER_OBJECT));
        g_drv.p_GetDeviceDescriptor    = reinterpret_cast<UsbdGetDeviceDescriptor_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_DEVICE_DESCRIPTOR));
        g_drv.p_ResetDevice            = reinterpret_cast<UsbdResetDevice_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_RESET_DEVICE));
        g_drv.p_GetRootHubDeviceNode   = reinterpret_cast<UsbdGetRootHubDeviceNode_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_ROOT_HUB_DEVICE_NODE));
        g_drv.p_GetPortDeviceNode      = reinterpret_cast<UsbdGetPortDeviceNode_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_GET_PORT_DEVICE_NODE));
        g_drv.p_ResetEndpoint          = reinterpret_cast<UsbdResetEndpoint_fn>(ResolveModuleExport("xboxkrnl.exe", ORD_USBD_RESET_ENDPOINT));

        if (g_drv.p_ResetDevice && IsMemoryAddressValid(reinterpret_cast<void*>(g_drv.p_ResetDevice))) {
            const u32* rstOp = reinterpret_cast<const u32*>(g_drv.p_ResetDevice);
            LogInfo("[BT-COLD] UsbdResetDevice@758=0x%08X op=%08X %08X %08X %08X | RootHub=0x%08X PortNode=0x%08X ResetEp@892=0x%08X",
                    reinterpret_cast<unsigned>(g_drv.p_ResetDevice),
                    static_cast<unsigned>(rstOp[0]),
                    static_cast<unsigned>(rstOp[1]),
                    static_cast<unsigned>(rstOp[2]),
                    static_cast<unsigned>(rstOp[3]),
                    reinterpret_cast<unsigned>(g_drv.p_GetRootHubDeviceNode),
                    reinterpret_cast<unsigned>(g_drv.p_GetPortDeviceNode),
                    reinterpret_cast<unsigned>(g_drv.p_ResetEndpoint));
        }

        if (!g_drv.p_AddDeviceComplete || !g_drv.p_GetEndpointDescriptor ||
            !g_drv.p_OpenDefaultEndpoint || !g_drv.p_OpenEndpoint ||
            !g_drv.p_QueueAsyncTransfer || !g_drv.p_CloseDefaultEndpoint ||
            !g_drv.p_CloseEndpoint || !g_drv.p_RemoveDeviceComplete ||
            !g_drv.p_RegisterDriverObject || !g_drv.p_UnregisterDriverObject ||
            !g_drv.p_GetDeviceDescriptor) {
            LogError("[BT] No se pudieron resolver todos los exports USBD de xboxkrnl.exe.");
            ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
            return false;
        }

        // Configurar objeto de driver USBD en almacenamiento estático
        memset(&g_drv.driverObj, 0, sizeof(g_drv.driverObj));
        // MatchLevel = 2 (Flags 0x00020000): USBD ofrece todas las interfaces,
        // necesario para ver AudioStreaming (01/02) además de la HCI.
        g_drv.driverObj.reserved      = 0x00020000u;
        g_drv.driverObj.AddDevice     = UsbdAddDeviceCb;
        g_drv.driverObj.RemoveDevice  = UsbdRemoveDeviceCb;
        g_drv.driverObj.MatchDevice   = UsbdMatchDeviceCb;
        g_drv.driverObj.optionalEvent = NULL;

        g_drv.pExecModule    = reinterpret_cast<HANDLE*>(ResolveModuleExport("xboxkrnl.exe", 403u));
        g_drv.lastExecModule = (g_drv.pExecModule && IsMemoryAddressValid(g_drv.pExecModule)) ? *g_drv.pExecModule : NULL;

        // Inicializar serializador DPC USBD ANTES de arrancar hilos y sub-modulos
        // (BT worker, HidUsb y UsbAudio comparten este serializador en kernel 17559).
        InitBtUsbdDpcSerializer();
        BtWorkerInitEventOnce();
        g_btHaveLastTick = false;
        g_btWorkerStats.active = false;

        InterlockedExchange(&g_drv.workerRunning, 1);
        DWORD tid = 0;
        ExCreateThread(
            &g_drv.workerThread,
            0x10000,
            &tid,
            (PVOID)XapiThreadStartup,
            HciWorkerThreadProc,
            this,
            0x02
        );
        if (g_drv.workerThread) {
            XSetThreadProcessor(g_drv.workerThread, 5);
            // El worker alimenta a la vez el A2DP (codificacion SBC + TX coincidente
            // en tiempo real) y el HID. Con prioridad NORMAL, en ABadAvatar/XeUnshackle
            // (mas carga de CPU del hack) se le adelantaban otros hilos y el A2DP se
            // entrecortaba. ABOVE_NORMAL no compite con el kernel pero le da margen.
            SetThreadPriority(g_drv.workerThread, THREAD_PRIORITY_ABOVE_NORMAL);
            ResumeThread(g_drv.workerThread);
        } else {
            InterlockedExchange(&g_drv.workerRunning, 0);
            LogError("[BT] No se pudo crear el hilo trabajador HCI.");
            return false;
        }

        // Resolver punteros del modulo de audio USB (integrado en este driver,
        // sin registrar un segundo USB_DRIVER_OBJECT).
        UsbModeSwitch_Initialize();
        WifiPort_Initialize();
        UsbTether_Initialize();
#if ANYLINK_WIFI_AIC
        AicBoot_Initialize();
        AicWifiUsb_Initialize();
#endif
        UsbAudio_Initialize();
        // HID USB en el mismo driver (mando/teclado/raton). Si falla, se ignora:
        // nunca debe impedir que arranque el audio/BT.
        HidUsb_Initialize();

        // Esperar brevemente a que el worker cargue dongle.ini (I/O solo en worker)
        // antes de registrar USBD, para que MatchDevice pueda ver perfiles externos.
        for (int dw = 0; dw < 60 && InterlockedCompareExchange(&g_drv.dongleIniLoadDone, 0, 0) == 0; ++dw) {
            Sleep(5);
        }
        g_drv.p_RegisterDriverObject(&g_drv.driverObj);
        PromoteDriverToListHead(&g_drv.driverObj);
        UsbEnet_SetSharedDriverObject(&g_drv.driverObj);
        InterlockedExchange(&g_drv.driverRegistered, 1);
        EnterCriticalSection(&g_drv.lock);
        g_drv.adapterInfo.driverRegistered = true;
        LeaveCriticalSection(&g_drv.lock);

        LogInfo("[BT] Driver USBD Bluetooth registrado (filtro estricto 0xE0/0x01/0x01, excluye 0x045E y 0x08).");

        // Detección quirúrgica en arranque en frío tras breve asentamiento (500ms).
        // Con guard activo NO se toca el bus: el worker lo hará al liberar el guard.
        if (bootGuardOn) {
            LogInfo("[BT-BOOT] Sondeo/reset USB en frio diferido hasta liberar el guard.");
        } else {
            for (int w = 0; w < 5 && !IsAdapterConnected(); ++w) {
                Sleep(100);
            }
            if (!IsAdapterConnected()) {
                ProbeAndAttachColdBootDongle();
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[BT] Excepcion al inicializar UsbBtDriver: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
        ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
        return false;
    }
#else
    return true;
#endif
}

void UsbBtDriver::Shutdown() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&m_initialized, 0, 0) == 0) {
        return;
    }
    if (InterlockedCompareExchange(&m_shuttingDown, 1, 0) != 0) {
        return;
    }

    __try {
        const bool wasReady = (g_drv.device != NULL && g_drv.adapterInfo.hciReady &&
                               g_drv.ctrlTrb.trb.endpoint != 0u);
        if (!wasReady) {
            InterlockedExchange(&g_drv.shuttingDown, 1);
        }
        InterlockedExchange(&g_drv.scanCancelRequested, 1);
        InterlockedExchange(&g_drv.scanning, 0);
        InterlockedExchange(&g_drv.workerRunning, 0);

        DWORD waitRes = WAIT_OBJECT_0;
        if (g_drv.workerThread) {
            waitRes = WaitForSingleObject(g_drv.workerThread, 1500);
            CloseHandle(g_drv.workerThread);
            g_drv.workerThread = NULL;
        }

        // Igual que btrtl_shutdown_realtek en Linux: detener escaneo LE y emitir
        // HCI_Reset acotado antes de cerrar el driver para evitar bloqueos de
        // firmware RAM en Realtek tras un reinicio en caliente (5V mantenidos).
        if (wasReady && waitRes == WAIT_OBJECT_0 &&
            InterlockedCompareExchange(&g_drv.shuttingDown, 0, 0) == 0 &&
            InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
            g_drv.device != NULL && g_drv.ctrlTrb.trb.endpoint != 0u) {
            if ((g_drv.adapterInfo.profile.quirks & BT_QUIRK_DISABLE_BLE) == 0u) {
                static const u8 kDisableLeScan[2] = { 0x00u, 0x00u };
                SubmitHciCommandEp0(0x200Cu, kDisableLeScan, 2u, 200u);
            }
            SubmitHciCommandEp0(HCI_OP_RESET_CTRL, NULL, 0u, 250u);
        }
        InterlockedExchange(&g_drv.shuttingDown, 1);

        g_drv.btStack.SetBleEnabled(false);
        g_drv.btStack.Reset();
        g_drv.btStack.ResetHidState();
        ResetBtPads();
        ResetAclTxQueues();

        if (g_drv.device != NULL && g_drv.p_CancelAsyncTransfer != NULL) {
            if (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.ctrlTrb.trb, BT_USBD_TAG_NONE);
            }
            if (g_drv.intrTrb.endpoint != 0) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.intrTrb, BT_USBD_TAG_NONE);
            }
            if (g_drv.bulkInHandle != 0) {
                PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, &g_drv.bulkInTrb, BT_USBD_TAG_NONE);
            }
            if (g_drv.bulkOutHandle != 0) {
                if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0) != 0) {
                    PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, GetBulkOutTrb(0), BT_USBD_TAG_NONE);
                }
                if (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0) != 0) {
                    PostBtUsbdCall(BT_USBD_OP_CANCEL_BT, g_drv.device, GetBulkOutTrb(1), BT_USBD_TAG_NONE);
                }
            }
            for (DWORD sw = 0; sw < 300u &&
                 (InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0 ||
                  InterlockedCompareExchange(&g_drv.bulkOutPending, 0, 0) != 0); sw += 10u) {
                Sleep(10);
            }
        }

        UsbModeSwitch_Shutdown();
        WifiPort_Shutdown();
        UsbTether_Shutdown();
#if ANYLINK_WIFI_AIC
        AicWifiUsb_Shutdown();
        AicBoot_Shutdown();
#endif
        UsbAudio_Shutdown();
        HidUsb_Shutdown();

        if (InterlockedExchange(&g_drv.driverRegistered, 0) != 0 && g_drv.p_UnregisterDriverObject != NULL) {
            g_drv.p_UnregisterDriverObject(&g_drv.driverObj);
            LogInfo("[BT] Driver USBD desregistrado limpiamente.");
        }

        if (waitRes == WAIT_OBJECT_0) {
            if (g_drv.lockInit) {
                DeleteCriticalSection(&g_drv.lock);
                g_drv.lockInit = false;
            }
            if (g_drv.aclTxLockInit) {
                DeleteCriticalSection(&g_drv.aclTxLock);
                g_drv.aclTxLockInit = false;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar excepción durante SafeShutdown()
    }
#endif
}

bool UsbBtDriver::StartBluetoothScan() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_drv.scanning, 0, 0) != 0) {
        return false; // Escaneo ya en progreso
    }
    // Si el adaptador aun no esta listo, dejamos la solicitud encolada:
    // el hilo trabajador la ejecutara en cuanto entre en USB_STAGE_READY.
    InterlockedExchange(&g_drv.scanCancelRequested, 0);
    InterlockedExchange(&g_drv.scanRequested, 1);
    return true;
#else
    return false;
#endif
}

void UsbBtDriver::StopBluetoothScan() {
#ifdef _XBOX
    InterlockedExchange(&g_drv.scanCancelRequested, 1);
#endif
}

bool UsbBtDriver::StartConnectDevice(const BtDiscoveredDevice& dev, bool manual) {
#ifdef _XBOX
    if (!IsAdapterReady()) {
        return false;
    }
    EnterCriticalSection(&g_drv.lock);
    g_drv.pendingConnectTarget = dev;
    LeaveCriticalSection(&g_drv.lock);
    InterlockedExchange(&g_drv.pendingConnectManual, manual ? 1 : 0);
    // La busqueda puede durar 30 s y tapaba la peticion: se corta y se conecta ya.
    if (manual && InterlockedCompareExchange(&g_drv.scanning, 0, 0) != 0) {
        InterlockedExchange(&g_drv.scanCancelRequested, 1);
    }
    InterlockedExchange(&g_drv.connectRequested, 1);
    return true;
#else
    (void)dev;
    (void)manual;
    return false;
#endif
}

void UsbBtDriver::DisconnectActiveDevice() {
#ifdef _XBOX
    InterlockedExchange(&g_drv.disconnectRequested, 1);
#endif
}

void UsbBtDriver::DisconnectAllControllers() {
#ifdef _XBOX
    InterlockedExchange(&g_drv.disconnectPadsRequested, 1);
#endif
}

#pragma optimize("s", on)   // frio: importa el tamano
bool UsbBtDriver::DisconnectByMac(const char* macStr) {
#ifdef _XBOX
    u8 addr[6];
    if (!g_drv.lockInit || !ParseBtMacString(macStr, addr)) return false;
    EnterCriticalSection(&g_drv.lock);
    // Un Conectar que aun no habia empezado queda anulado.
    if (memcmp(g_drv.pendingConnectTarget.bdAddr, addr, 6) == 0) {
        InterlockedExchange(&g_drv.connectRequested, 0);
    }
    const LONG n = g_drv.disconnectQueued;
    LONG at = 0;
    while (at < n && memcmp(g_drv.disconnectQueue[at], addr, 6) != 0) ++at;
    const bool ok = at < 8;
    if (ok && at == n) {
        memcpy(g_drv.disconnectQueue[at], addr, 6);
        InterlockedExchange(&g_drv.disconnectQueued, n + 1);
    }
    LeaveCriticalSection(&g_drv.lock);
    return ok;
#else
    (void)macStr;
    return false;
#endif
}

u8 UsbBtDriver::GetLinkView(const char* macStr) const {
    u8 view = 0u;
#ifdef _XBOX
    u8 addr[6];
    if (!g_drv.lockInit || !ParseBtMacString(macStr, addr)) return 0u;
    EnterCriticalSection(&g_drv.lock);
    for (u32 i = 0u; i < g_drv.linkShownCount; ++i) {
        if (memcmp(g_drv.linkShown[i].addr, addr, 6) == 0) view = g_drv.linkShown[i].view;
    }
    // Lo pedido que el hilo del adaptador aun no ha recogido.
    for (LONG i = 0; i < g_drv.disconnectQueued; ++i) {
        if (memcmp(g_drv.disconnectQueue[i], addr, 6) == 0) view = BT_LINK_CLOSING | BT_LINK_HELD;
    }
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&g_drv.connectRequested), 0, 0) != 0 &&
        memcmp(g_drv.pendingConnectTarget.bdAddr, addr, 6) == 0 && (view & BT_LINK_CLOSING) == 0u) {
        view = BT_LINK_CONNECTING;
    }
    LeaveCriticalSection(&g_drv.lock);
#else
    (void)macStr;
#endif
    return view;
}

u32 UsbBtDriver::GetConnectedAddrs(u8 (*out)[6], u32 cap) const {
    u32 n = 0u;
#ifdef _XBOX
    if (!g_drv.lockInit) return 0u;
    EnterCriticalSection(&g_drv.lock);
    for (u32 i = 0u; i < g_drv.linkShownCount && n < cap; ++i) {
        if ((g_drv.linkShown[i].view & BT_LINK_CONNECTED) != 0u) memcpy(out[n++], g_drv.linkShown[i].addr, 6);
    }
    LeaveCriticalSection(&g_drv.lock);
#else
    (void)out; (void)cap;
#endif
    return n;
}

bool UsbBtDriver::IsUserHeld(const char* macStr) const {
    return (GetLinkView(macStr) & BT_LINK_HELD) != 0u;
}

#pragma optimize("", on)

void UsbBtDriver::StartTestTone(u32 durationMs) {
#ifdef _XBOX
    if (durationMs > 10000u) durationMs = 10000u;
    g_drv.testTonePhase = 0u;
    u32 rate = static_cast<u32>(g_drv.btStack.GetNegotiatedSampleRate());
    if (rate != 44100u && rate != 48000u) rate = 48000u;
    LONG samples = static_cast<LONG>((durationMs * rate) / 1000u);
    InterlockedExchange(&g_drv.testToneRemainingSamples, samples);
    LogInfo("[BT-A2DP] Tono de prueba 440Hz activado (%u ms, %ld muestras @ %u Hz).",
            static_cast<unsigned>(durationMs), static_cast<long>(samples), static_cast<unsigned>(rate));
#else
    (void)durationMs;
#endif
}

void UsbBtDriver::SetStoredLinkKey(const u8 bdAddr[6], const u8 linkKey[16]) {
#ifdef _XBOX
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        g_drv.btStack.SetStoredLinkKey(bdAddr, linkKey);
        LeaveCriticalSection(&g_drv.lock);
    } else {
        g_drv.btStack.SetStoredLinkKey(bdAddr, linkKey);
    }
#else
    (void)bdAddr;
    (void)linkKey;
#endif
}

void UsbBtDriver::ClearStoredLinkKey() {
#ifdef _XBOX
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        g_drv.btStack.ClearStoredLinkKey();
        g_drv.btStack.ClearAllSavedDeviceMeta();
        LeaveCriticalSection(&g_drv.lock);
    } else {
        g_drv.btStack.ClearStoredLinkKey();
        g_drv.btStack.ClearAllSavedDeviceMeta();
    }
#endif
}

void UsbBtDriver::ClearStoredLinkKeyFor(const u8 bdAddr[6]) {
#ifdef _XBOX
    if (!bdAddr) return;
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        g_drv.btStack.ClearStoredLinkKeyFor(bdAddr);
        LeaveCriticalSection(&g_drv.lock);
    } else {
        g_drv.btStack.ClearStoredLinkKeyFor(bdAddr);
    }
#else
    (void)bdAddr;
#endif
}

void UsbBtDriver::SetSavedDeviceMeta(const u8 bdAddr[6], const char* name, u32 cod, u8 kind) {
#ifdef _XBOX
    if (!bdAddr) return;
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        g_drv.btStack.SetSavedDeviceMeta(bdAddr, name, cod, kind);
        LeaveCriticalSection(&g_drv.lock);
    } else {
        g_drv.btStack.SetSavedDeviceMeta(bdAddr, name, cod, kind);
    }
#else
    (void)bdAddr; (void)name; (void)cod; (void)kind;
#endif
}

void UsbBtDriver::ClearSavedDeviceMeta(const u8 bdAddr[6]) {
#ifdef _XBOX
    if (!bdAddr) return;
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        g_drv.btStack.ClearSavedDeviceMeta(bdAddr);
        LeaveCriticalSection(&g_drv.lock);
    } else {
        g_drv.btStack.ClearSavedDeviceMeta(bdAddr);
    }
#else
    (void)bdAddr;
#endif
}

void UsbBtDriver::SetAudioProfileMode(int mode) {
#ifdef _XBOX
    LONG m = (mode == 1) ? 1 : 0;
    InterlockedExchange(&g_drv.pendingProfileMode, m);
    if (IsAdapterReady()) {
        InterlockedExchange(&g_drv.profileModeRequested, 1);
    } else {
        g_drv.btStack.SetAudioProfileMode(static_cast<int>(m));
    }
#else
    (void)mode;
#endif
}

int UsbBtDriver::GetAudioProfileMode() const {
#ifdef _XBOX
    return g_drv.btStack.GetAudioProfileMode();
#else
    return 0;
#endif
}

bool UsbBtDriver::IsHfpActive() const {
#ifdef _XBOX
    return g_drv.btStack.IsHfpActive();
#else
    return false;
#endif
}

bool UsbBtDriver::IsScoConnected() const {
#ifdef _XBOX
    return g_drv.btStack.IsScoConnected();
#else
    return false;
#endif
}

u16 UsbBtDriver::GetMicLevel() const {
#ifdef _XBOX
    return g_drv.btStack.GetMicLevel();
#else
    return 0u;
#endif
}

size_t UsbBtDriver::ReadMicPcm16(short* dst, size_t maxSamples) {
#ifdef _XBOX
    return g_drv.btStack.ReadMicPcm16(dst, maxSamples);
#else
    (void)dst;
    (void)maxSamples;
    return 0u;
#endif
}

bool UsbBtDriver::ConsumeNewLinkKey(u8 outBdAddr[6], u8 outLinkKey[16]) {
#ifdef _XBOX
    bool res = false;
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        res = g_drv.btStack.ConsumeNewLinkKey(outBdAddr, outLinkKey);
        LeaveCriticalSection(&g_drv.lock);
    } else {
        res = g_drv.btStack.ConsumeNewLinkKey(outBdAddr, outLinkKey);
    }
    return res;
#else
    (void)outBdAddr;
    (void)outLinkKey;
    return false;
#endif
}

int UsbBtDriver::GetConnectionState() const {
#ifdef _XBOX
    return static_cast<int>(g_drv.btStack.GetState());
#else
    return 0;
#endif
}

void UsbBtDriver::GetConnectedTargetMac(char* outMac, int outCap) const {
    if (!outMac || outCap <= 0) return;
    outMac[0] = '\0';
#ifdef _XBOX
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        _snprintf(outMac, outCap, "%s", g_drv.btStack.GetTargetMac());
        outMac[outCap - 1] = '\0';
        LeaveCriticalSection(&g_drv.lock);
    }
#endif
}

void UsbBtDriver::SetTestToneEnabled(bool enable) {
#ifdef _XBOX
    if (enable) {
        g_drv.testTonePhase = 0u;
        InterlockedExchange(&g_drv.testToneContinuous, 1);
        InterlockedExchange(&g_drv.testToneRemainingSamples, 0);
        LogInfo("[BT-A2DP] Tono continuo 440Hz activado via IPC.");
    } else {
        InterlockedExchange(&g_drv.testToneContinuous, 0);
        InterlockedExchange(&g_drv.testToneRemainingSamples, 0);
        LogInfo("[BT-A2DP] Tono continuo 440Hz desactivado via IPC.");
    }
#else
    (void)enable;
#endif
}

bool UsbBtDriver::IsTestToneActive() const {
#ifdef _XBOX
    return (InterlockedCompareExchange(&g_drv.testToneContinuous, 0, 0) != 0) ||
           (InterlockedCompareExchange(&g_drv.testToneRemainingSamples, 0, 0) > 0);
#else
    return false;
#endif
}

bool UsbBtDriver::IsStreamActive() const {
#ifdef _XBOX
    return g_drv.btStack.IsStreamActive();
#else
    return false;
#endif
}

void UsbBtDriver::GetConnectedTargetName(char* outName, int outCap) const {
    if (!outName || outCap <= 0) return;
    outName[0] = '\0';
#ifdef _XBOX
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        _snprintf(outName, outCap, "%s", g_drv.btStack.GetTargetName());
        outName[outCap - 1] = '\0';
        LeaveCriticalSection(&g_drv.lock);
    }
#endif
}

void UsbBtDriver::GetStreamTelemetry(
    u32& outSent,
    u32& outFailed,
    u32& outSampleRate,
    u32& outBitpool,
    u32& outCredAvail,
    u32& outCredMax
) const {
#ifdef _XBOX
    outSent       = g_drv.a2dpPktsSent;
    outFailed     = g_drv.a2dpPktsFailed;
    outSampleRate = static_cast<u32>(g_drv.btStack.GetNegotiatedSampleRate());
    outBitpool    = static_cast<u32>(g_drv.btStack.GetNegotiatedBitpool());
    outCredAvail  = static_cast<u32>(g_drv.btStack.GetAclCreditsAvailable());
    outCredMax    = static_cast<u32>(g_drv.btStack.GetAclCreditsMax());
#else
    outSent = 0; outFailed = 0; outSampleRate = 0; outBitpool = 0; outCredAvail = 0; outCredMax = 0;
#endif
}

void UsbBtDriver::GetLastError(u32& outUsbdStatus, char* outText, int outCap) const {
    if (outText && outCap > 0) {
        outText[0] = '\0';
    }
#ifdef _XBOX
    outUsbdStatus = static_cast<u32>(InterlockedCompareExchange(&g_drv.lastBulkOutUsbdStatus, 0, 0));
    if (outUsbdStatus == 0u) {
        outUsbdStatus = static_cast<u32>(InterlockedCompareExchange(&g_drv.lastUsbError, 0, 0));
    }
    if (outText && outCap > 0 && g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        _snprintf(outText, outCap, "%s", g_drv.lastErrorText);
        outText[outCap - 1] = '\0';
        LeaveCriticalSection(&g_drv.lock);
    }
#else
    outUsbdStatus = 0;
#endif
}

bool UsbBtDriver::IsDriverRegistered() const {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_drv.driverRegistered, 0, 0) != 0;
#else
    return false;
#endif
}

bool UsbBtDriver::IsAdapterConnected() const {
#ifdef _XBOX
    return g_drv.device != NULL &&
           InterlockedCompareExchange(&g_drv.removing, 0, 0) == 0 &&
           g_drv.adapterInfo.usbAttached;
#else
    return false;
#endif
}

bool UsbBtDriver::IsAdapterReady() const {
#ifdef _XBOX
    return IsAdapterConnected() &&
           InterlockedCompareExchange(&g_drv.stage, 0, 0) == USB_STAGE_READY &&
           g_drv.adapterInfo.hciReady;
#else
    return false;
#endif
}

bool UsbBtDriver::IsScanning() const {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_drv.scanning, 0, 0) != 0;
#else
    return false;
#endif
}

void UsbBtDriver::GetAdapterInfo(BtAdapterInfo& outInfo) const {
    memset(&outInfo, 0, sizeof(outInfo));
#ifdef _XBOX
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        outInfo = g_drv.adapterInfo;
        LeaveCriticalSection(&g_drv.lock);
    } else {
        outInfo = g_drv.adapterInfo;
    }
    outInfo.dropEvents = g_btRx ? static_cast<u32>(LfLoad(&g_btRx->evtDropped)) : 0u;
    outInfo.dropAcl    = BtDriver_GetAclBadCount();
    outInfo.usbErrors  = static_cast<u32>(InterlockedCompareExchange(&g_drv.lastUsbError, 0, 0));
#endif
}

bool BtDriver_GetLocalBdAddr(u8 outAddr[6]) {
    if (!outAddr) return false;
    u8 tmp[6];
    memset(tmp, 0, sizeof(tmp));
#ifdef _XBOX
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        memcpy(tmp, g_drv.adapterInfo.bdAddr, 6);
        LeaveCriticalSection(&g_drv.lock);
    } else {
        memcpy(tmp, g_drv.adapterInfo.bdAddr, 6);
    }
#endif
    bool nonzero = false;
    for (int i = 0; i < 6; ++i) {
        if (tmp[i] != 0u) { nonzero = true; break; }
    }
    if (nonzero) memcpy(outAddr, tmp, 6);
    return nonzero;
}

void UsbBt_GetBandwidthLoad(UsbBwLoad* out) {
    memset(out, 0, sizeof(*out));
    out->highSpeed = true;
#ifdef _XBOX
    // Un solo ACL en curso es lo normal con audio; con los dos ocupados hay cola.
    out->hciTxPending = InterlockedCompareExchange(&g_drv.ctrlPending, 0, 0) != 0 ||
                        (InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[0], 0, 0) != 0 &&
                         InterlockedCompareExchange(&g_drv.bulkOutSlotBusy[1], 0, 0) != 0);
    out->btAudioActive = g_drv.btStack.IsStreamActive();
    const u32 inputs = BtHid_GetDeviceCount() + HidUsb_GetDeviceCount();
    out->inputDevices = static_cast<u8>(inputs < 16u ? inputs : 16u);
#endif
}

int UsbBtDriver::GetDiscoveredDevices(BtDiscoveredDevice* outList, int maxCount) const {
    if (!outList || maxCount <= 0) return 0;
#ifdef _XBOX
    int copied = 0;
    if (g_drv.lockInit) {
        EnterCriticalSection(&g_drv.lock);
        int avail = static_cast<int>(InterlockedCompareExchange(&g_drv.discoveredCount, 0, 0));
        copied = (avail < maxCount) ? avail : maxCount;
        if (copied > 0) {
            memcpy(outList, g_drv.discovered, static_cast<size_t>(copied) * sizeof(BtDiscoveredDevice));
        }
        LeaveCriticalSection(&g_drv.lock);
    }
    if (g_drv.btStack.IsBleEnabled() && copied < maxCount) {
        const int bleFound = BleLink_GetFoundCount();
        for (int bi = 0; bi < bleFound && copied < maxCount; ++bi) {
            const BleAdvInfo* a = BleLink_GetFound(bi);
            if (!a) continue;
            const bool interesting = a->hasHidService ||
                (a->hasName && (strstr(a->name, "Xbox") != NULL || strstr(a->name, "xbox") != NULL ||
                                strstr(a->name, "Vader") != NULL || strstr(a->name, "Flydigi") != NULL ||
                                strstr(a->name, "Direwolf") != NULL || strstr(a->name, "EasySMX") != NULL ||
                                strstr(a->name, "X05") != NULL ||
                                strstr(a->name, "Apex") != NULL || strstr(a->name, "Steam") != NULL ||
                                strstr(a->name, "Controller") != NULL || strstr(a->name, "Gamepad") != NULL));
            if (!interesting) continue;
            bool dup = false;
            for (int i = 0; i < copied; ++i) {
                if (memcmp(outList[i].bdAddr, a->addr, 6) == 0) { dup = true; break; }
            }
            if (dup) continue;
            BtDiscoveredDevice& d = outList[copied++];
            memset(&d, 0, sizeof(d));
            memcpy(d.bdAddr, a->addr, 6);
            FormatBtMac(a->addr, d.macStr);
            if (a->hasName && a->name[0] != '\0') {
                _snprintf(d.name, sizeof(d.name) - 1, "%s", a->name);
                d.nameResolved = true;
            } else {
                _snprintf(d.name, sizeof(d.name) - 1, "BLE Gamepad [%s]", d.macStr);
            }
            d.name[sizeof(d.name) - 1] = '\0';
            d.classOfDevice = 0x002508u;
            d.rssi = a->rssi;
            d.hasRssi = true;
            d.isAudioDevice = false;
            d.isBle = true;
            d.bleAddrType = a->addrType;
        }
    }
    return copied;
#else
    return 0;
#endif
}

int UsbBtDriver::GetDiscoveredCount() const {
#ifdef _XBOX
    return static_cast<int>(InterlockedCompareExchange(&g_drv.discoveredCount, 0, 0));
#else
    return 0;
#endif
}

bool UsbBtDriver::ConsumeAdapterStateChanged(DetectedBtDevice& outDev) {
#ifdef _XBOX
    if (InterlockedExchange(&g_drv.adapterChangedForUi, 0) == 0) {
        return false;
    }
    BtAdapterInfo info;
    GetAdapterInfo(info);
    memset(&outDev, 0, sizeof(outDev));
    outDev.connected = info.usbAttached;
    outDev.vendorId  = info.vendorId;
    outDev.productId = info.productId;
    outDev.usbPort   = 0;
    outDev.profile   = info.profile;
    return true;
#else
    memset(&outDev, 0, sizeof(outDev));
    return false;
#endif
}

bool UsbdDpc_QueueAsync(void* dev, void* trb) {
#ifdef _XBOX
    if (!dev || !trb) return false;
    return PostBtUsbdCall(BT_USBD_OP_QUEUE_RAW, dev, trb, BT_USBD_TAG_NONE);
#else
    (void)dev; (void)trb;
    return false;
#endif
}

void UsbBt_Ep0Lock() {
#ifdef _XBOX
    EnsureHciCmdCs();
    EnterCriticalSection(&g_hciCmdCs);
#endif
}

void UsbBt_Ep0Unlock() {
#ifdef _XBOX
    LeaveCriticalSection(&g_hciCmdCs);
#endif
}

void UsbdDpc_CancelAsync(void* trb) {
#ifdef _XBOX
    if (!trb) return;
    PostBtUsbdCall(BT_USBD_OP_CANCEL_RAW, NULL, trb, BT_USBD_TAG_NONE);
#else
    (void)trb;
#endif
}

void UsbdDpc_CloseEndpoint(void* dev, void* trb, bool isDefault) {
#ifdef _XBOX
    if (!dev || !trb) return;
    PostBtUsbdCall(isDefault ? BT_USBD_OP_CLOSE_DEFAULT_RAW : BT_USBD_OP_CLOSE_EP_RAW,
                   dev, trb, BT_USBD_TAG_NONE);
#else
    (void)dev; (void)trb; (void)isDefault;
#endif
}

void UsbdDpc_RemoveComplete(void* dev) {
#ifdef _XBOX
    if (!dev) return;
    PostBtUsbdCall(BT_USBD_OP_REMOVE_COMPLETE_RAW, dev, NULL, BT_USBD_TAG_NONE);
#else
    (void)dev;
#endif
}

long UsbdDpc_OpenDefaultEndpoint(void* dev, u32* outEp, u32 pollMs) {
    if (outEp) *outEp = 0u;
#ifdef _XBOX
    if (!dev || !outEp) return static_cast<long>(STATUS_UNSUCCESSFUL);
    BtUsbdRequest* request = NULL;
    for (u32 i = 0; i < ARRAYSIZE(g_btUsbdRequests); ++i) {
        if (InterlockedCompareExchange(&g_btUsbdRequests[i].refs, 2, 0) == 0) {
            request = &g_btUsbdRequests[i];
            break;
        }
    }
    if (!request) return static_cast<long>(STATUS_UNSUCCESSFUL);
    request->epHandleOut = 0u;
    request->result = STATUS_UNSUCCESSFUL;
    InterlockedExchange(&request->state, BT_USBD_REQUEST_QUEUED);
    if (!PostBtUsbdCall(BT_USBD_OP_OPEN_DEFAULT_RAW, dev, NULL, BT_USBD_TAG_NONE, request)) {
        InterlockedExchange(&request->refs, 0);
        return static_cast<long>(STATUS_UNSUCCESSFUL);
    }
    const DWORD start = AnyLink_NowMs();
    LONG state;
    while ((state = InterlockedCompareExchange(&request->state, 0, 0)) != BT_USBD_REQUEST_DONE) {
        if (AnyLink_NowMs() - start >= 1000u) {
            state = InterlockedCompareExchange(&request->state, BT_USBD_REQUEST_DISCARDED,
                                               BT_USBD_REQUEST_QUEUED);
            if (state != BT_USBD_REQUEST_RUNNING) break;
        }
        Sleep(pollMs);
    }
    NTSTATUS res = STATUS_UNSUCCESSFUL;
    if (state == BT_USBD_REQUEST_DONE) {
        __lwsync();
        res = request->result;
        *outEp = request->epHandleOut;
    }
    InterlockedDecrement(&request->refs);
    return static_cast<long>(res);
#else
    (void)dev; (void)pollMs;
    return -1;
#endif
}

long UsbdDpc_OpenEndpoint(void* dev, u8 epType, u8 epAddr, u16 maxPkt, u8 interval, u32* outEp,
                          u32 pollMs) {
    if (outEp) *outEp = 0u;
#ifdef _XBOX
    if (!dev || !outEp) return static_cast<long>(STATUS_UNSUCCESSFUL);
    BtUsbdRequest* request = NULL;
    for (u32 i = 0; i < ARRAYSIZE(g_btUsbdRequests); ++i) {
        if (InterlockedCompareExchange(&g_btUsbdRequests[i].refs, 2, 0) == 0) {
            request = &g_btUsbdRequests[i];
            break;
        }
    }
    if (!request) return static_cast<long>(STATUS_UNSUCCESSFUL);
    request->epHandleOut = 0u;
    request->epType      = epType;
    request->epAddr      = epAddr;
    request->epMaxPkt    = maxPkt;
    request->epInterval  = interval;
    request->result      = STATUS_UNSUCCESSFUL;
    InterlockedExchange(&request->state, BT_USBD_REQUEST_QUEUED);
    if (!PostBtUsbdCall(BT_USBD_OP_OPEN_EP_RAW, dev, NULL, BT_USBD_TAG_NONE, request)) {
        InterlockedExchange(&request->refs, 0);
        return static_cast<long>(STATUS_UNSUCCESSFUL);
    }
    const DWORD start = AnyLink_NowMs();
    LONG state;
    while ((state = InterlockedCompareExchange(&request->state, 0, 0)) != BT_USBD_REQUEST_DONE) {
        if (AnyLink_NowMs() - start >= 1000u) {
            state = InterlockedCompareExchange(&request->state, BT_USBD_REQUEST_DISCARDED,
                                               BT_USBD_REQUEST_QUEUED);
            if (state != BT_USBD_REQUEST_RUNNING) break;
        }
        Sleep(pollMs);
    }
    NTSTATUS res = STATUS_UNSUCCESSFUL;
    if (state == BT_USBD_REQUEST_DONE) {
        __lwsync();
        res = request->result;
        *outEp = request->epHandleOut;
    }
    InterlockedDecrement(&request->refs);
    return static_cast<long>(res);
#else
    (void)dev; (void)pollMs; (void)epType; (void)epAddr; (void)maxPkt; (void)interval;
    return -1;
#endif
}

u16 UsbBt_KernelBuild() {
#ifdef _XBOX
    return (XboxKrnlVersion && IsMemoryAddressValid(XboxKrnlVersion)) ? XboxKrnlVersion->Build : 0u;
#else
    return 0u;
#endif
}

bool UsbdDpc_IsSerialized() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_btUsbdDpcReady, 0, 0) != 0 &&
           InterlockedCompareExchange(&g_btUsbdSignature, 0, 0) != 0;
#else
    return false;
#endif
}

bool UsbdDpc_IsQueued() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_btUsbdDpcReady, 0, 0) != 0;
#else
    return false;
#endif
}

unsigned char UsbdDpc_TargetProcessor() {
#ifdef _XBOX
    return UsbdDpc_IsQueued() ? g_btUsbdDpc.target_processor : 0u;
#else
    return 0u;
#endif
}

void UsbdDpc_DrainFromDpc() {
#ifdef _XBOX
    DrainBtUsbdCallsFromDpc();
#endif
}
