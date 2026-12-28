#pragma once
#include "../usb_enet_logic.h"
#include "stdafx.h"

class CUsbEnetChipset;

VOID		__fastcall UsbEnetNicAddInternalStats(PNIC_STATS Stats);
NTSTATUS	__fastcall UsbEnetNicUpdateMcastMembership(CEnetAddr* Address, DWORD Membership);
DWORD		__fastcall UsbEnetNicGetLinkState();
VOID		__fastcall UsbEnetNicFlushXmitQueue(CNicUser* User);
VOID		__fastcall UsbEnetNicXmit(CNicUser* User, DWORD Queue, PBYTE Buffer, DWORD Length, PVOID Context);
VOID				   UsbEnetDriverEntry();
VOID		__fastcall UsbEnetNicAttachUser(CNicUser* User);
BOOL		__fastcall UsbEnetNicDetachUser(CNicUser* User);
NTSTATUS	__fastcall UsbEnetNicDoSetOpt(CNicUser* User, DWORD Option, const PBYTE OptionValue, DWORD OptionLength, PDWORD Result);
NTSTATUS	__fastcall UsbEnetNicDoGetOpt(CNicUser* User, DWORD Option, PBYTE OptionValue, PDWORD OptionLength, PDWORD Result);
VOID		__fastcall UsbEnetNicSetUnicastAddress(CEnetAddr* Address, DWORD AddressSlot);
VOID		__fastcall UsbEnetBeginPowerDownAndClose();
BOOL		__fastcall UsbEnetIsPowerDownComplete();
DWORD		__fastcall UsbEnetGetReceiveInFlightCount();
VOID		__fastcall UsbEnetFlushXmitCompletions();
typedef BOOLEAN (__cdecl *USBENET_BEFORE_INIT_FN)(PUSBD_DEVICE_NODE DeviceNode, PVOID Context);

typedef struct _USBENET_CUSTOM_ENDPOINTS {
    USB_ENDPOINT_DESCRIPTOR Interrupt;
    USB_ENDPOINT_DESCRIPTOR Receive;
    USB_ENDPOINT_DESCRIPTOR Transmit;
    BOOLEAN                 HasInterrupt;
    USBENET_BEFORE_INIT_FN  BeforeInit;
    PVOID                   BeforeInitContext;
} USBENET_CUSTOM_ENDPOINTS;

NTSTATUS	UsbEnetAddDevice(PUSBD_DEVICE_NODE DeviceNode, CUsbEnetChipset* Chipset,
                            NTSTATUS RejectStatus, volatile LONG* RemoveRequest,
                            const USBENET_CUSTOM_ENDPOINTS* CustomEndpoints = NULL);
VOID		__fastcall UsbEnetRemoveDevice(PUSBD_DEVICE_NODE DeviceNode);
VOID		UsbEnetReleaseRetiredBuffer();

typedef struct _USBENET_DIAG_COUNTERS {
    DWORD RxErrors;
    DWORD RxOverruns;
    DWORD RxParserFailures;
    DWORD RxInvalidFrames;
    DWORD RxNoDeliveryFrames;
    DWORD RxInFlight;
    DWORD TxErrors;
    DWORD TxPacketDrops;
    DWORD TxBufferDrops;
    DWORD TxCompletionOverflows;
    DWORD PipeResets;
    NTSTATUS RxLastStatus;
    NTSTATUS TxLastStatus;
    DWORD RxParked;
    DWORD InterruptParked;
    DWORD TxPending;
    DWORD TxCompletes;
    DWORD DetachTimeouts;
} USBENET_DIAG_COUNTERS;

VOID		UsbEnetGetDiagCounters(USBENET_DIAG_COUNTERS* Out);
// PASSIVE: vuelca al log las primeras transferencias tras el enlace (diag_verbose=1).
BOOL		UsbEnetPopTransferEvent(UsbEnetTransferTrace::Event* Out);
VOID		UsbEnetNotePipeReset();
