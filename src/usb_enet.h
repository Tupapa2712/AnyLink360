#pragma once

// AnyLink 360 Fase E2 - integracion USB Ethernet dentro del plugin.
// Motor portado de CUsbEnet (proferabg) / NetUsb360 (marcusisdahl), GPL-2.0.

#include "bt_chipset_db.h"

struct UsbEnetRuntimeStatus {
    unsigned int  state;           // AnyLinkUsbEnetState
    unsigned char enabled;         // activo en este arranque (usb_eth_enabled=1)
    unsigned char configured;      // valor actual en config.ini
    unsigned char restartRequired; // configurado != activo en este arranque
    unsigned char attached;
    unsigned char linkUp;
    unsigned char speedMbps;       // 0, 10, 100, 255 (1G)
    unsigned char fullDuplex;
    unsigned short vendorId;
    unsigned short productId;
    unsigned int  linkState;
    unsigned int  rxBytes;
    unsigned int  txBytes;
    unsigned int  rxPackets;
    unsigned int  txPackets;
    unsigned int  errors;
    int           lastError;
    unsigned char mac[6];
    unsigned char reserved[2];
    char          chipset[32];
    char          conflictFunction[32];
    char          stateText[80];
};

bool IsMemoryAddressValid(const void* address);
void* ResolveModuleExport(const char* moduleName, u32 ordinal);

// Main lifecycle (init antes de registrar el driver USBD; tick en bucle pasivo).
void UsbEnet_Initialize(bool enabled);
void UsbEnet_SetSharedDriverObject(const void* driver);
void UsbEnet_NotifyUsbdRegistered();
void UsbEnet_TickPassive();
void UsbEnet_Shutdown();

// Despachador USBD existente de AnyLink (usb_bt_driver.cpp).
bool UsbEnet_IsReadyForUsb();
// Adaptador de la tabla, lo este usando AnyLink o no. Solo lee los descriptores (DPC).
bool UsbEnet_IsSupported(const unsigned char* ifDesc, const unsigned char* devDesc);
bool UsbEnet_MatchDevice(const unsigned char* ifDesc, const unsigned char* devDesc);
bool UsbEnet_TryQueueAddDevice(void* deviceNode, const void* driver, u16 vid, u16 pid, u16 bcd);
void UsbEnet_RemoveDevice(void* deviceNode);
bool UsbEnet_IsDevice(void* deviceNode);
bool UsbEnet_IsRemoving();

// Sincronizacion pasiva con BT-COLD/BT-RECOVER y AmpJack xw.
bool UsbEnet_IsColdProbeActive();
unsigned int UsbEnet_GetLastColdProbeEndMs();
bool UsbEnet_BlocksUsbdRescan();

// Diagnostico para IPC/Manager.
void UsbEnet_SetConfigured(bool configured);
bool UsbEnet_GetRuntimeStatus(UsbEnetRuntimeStatus& out);
