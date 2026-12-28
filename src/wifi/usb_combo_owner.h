// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../bt_chipset_db.h"
#include "wifi_device_db.h"

// ---------------------------------------------------------------------------
// Adaptadores con Bluetooth y Wi-Fi en el mismo dispositivo USB (Wi-Fi W1).
//
// En la consola todo pasa por un solo USB_DRIVER_OBJECT (usb_bt_driver.cpp).
// Este modulo decide de quien es cada interfaz y lo escribe en el log. La
// interfaz HCI la elige la misma funcion que usa el driver Bluetooth
// (HciUsb_ParseConfigDescriptor), asi que un dongle Bluetooth se trata igual
// que antes. La interfaz Wi-Fi la reclama su driver, solo con wifi=1 (el del
// AIC8800D80 o wifi_usb_port); sin driver queda identificada y sin reclamar.
// ---------------------------------------------------------------------------

enum UsbComboKind {
    USB_COMBO_OTHER = 0,
    USB_COMBO_BT_ONLY,
    USB_COMBO_WIFI_ONLY,
    USB_COMBO_BT_WIFI,
    USB_COMBO_STORAGE       // adaptador de la tabla todavia en modo almacenamiento
};

enum UsbComboRole {
    USB_ROLE_OTHER = 0,
    USB_ROLE_HCI,           // la que abre el driver Bluetooth
    USB_ROLE_HCI_AUX,       // resto de E0/01/01 (audio SCO)
    USB_ROLE_HCI_VENDOR,    // HCI probable en interfaz FF: solo se anota
    USB_ROLE_WIFI,
    USB_ROLE_STORAGE
};

enum UsbComboOwnerId {
    USB_IFOWNER_NONE = 0,
    USB_IFOWNER_BLUETOOTH,
    USB_IFOWNER_WIFI,
    USB_IFOWNER_MODESWITCH
};

static const int USB_COMBO_MAX_IFS = 8;

struct UsbComboInterface {
    u8 number;
    u8 altCount;
    u8 cls;
    u8 sub;
    u8 proto;
    u8 intrIn;              // numero de endpoints de cada tipo en la alt 0
    u8 bulkIn;
    u8 bulkOut;
    u8 role;                // UsbComboRole
    u8 owner;               // UsbComboOwnerId, tras UsbCombo_Assign
};

struct UsbComboInfo {
    u16 vid;
    u16 pid;
    u8  kind;               // UsbComboKind
    u8  ifCount;
    u8  hciIf;              // 0xFF: ninguna que el driver Bluetooth vaya a abrir
    u8  hciVendorIf;        // 0xFF: ninguna
    u8  wifiIf;             // 0xFF: ninguna
    bool truncated;         // el descriptor declara mas bytes de los que hay
    UsbComboInterface ifs[USB_COMBO_MAX_IFS];
};

bool UsbCombo_Classify(u16 vid, u16 pid, const u8* cfg, u32 len, UsbComboInfo* out);

// Reparto. Sin wifi o sin wifiReady, la interfaz Wi-Fi no es de nadie y el
// combo se comporta como un dongle Bluetooth.
void UsbCombo_Assign(UsbComboInfo* info, bool wifiEnabled, bool wifiReady);

const char* UsbCombo_KindName(u8 kind);
const char* UsbCombo_RoleName(u8 role);
const char* UsbCombo_OwnerName(u8 owner);

// Texto del volcado [WIFI-USB]: una llamada a emit por linea, sin el prefijo.
typedef void (*UsbComboLineFn)(void* ctx, const char* line);
int UsbCombo_FormatDescriptors(const u8* dev, const u8* cfg, u32 len, UsbComboLineFn emit, void* ctx);

// Lo mismo en breve, para un dispositivo que nadie reclama: identidad, clase,
// interfaces y endpoints. Sin cadenas ni numero de serie.
int UsbCombo_FormatBrief(const u8* dev, const u8* cfg, u32 len, UsbComboLineFn emit, void* ctx);

// Interfaz sin dueno que merece esas lineas: inalambrica o de fabricante, salvo las
// de los mandos de Xbox.
bool UsbCombo_WorthReporting(u16 vid, u8 cls, u8 sub);

#if ANYLINK_WIFI_AIC
// 368B:8D81 es a la vez una unidad USB (issue #38) y el AIC8800D80 ya en
// marcha en algunas marcas. true solo para las interfaces del segundo caso:
// Bluetooth estandar o de fabricante. La de almacenamiento sigue rechazada.
bool UsbCombo_IsRunningAic(u16 vid, u16 pid, u8 cls, u8 sub, u8 proto);
#endif

// VID:PID que interesan al volcado. Todo lo demas (memorias, mandos, dongles
// solo Bluetooth) no se copia ni se escribe.
bool UsbCombo_IsWifiRelated(u16 vid, u16 pid);

// Dentro de un buffer de configuracion, busca hacia atras la cabecera que
// precede a su primera interfaz (con o sin IAD). 0 si no esta.
u32 UsbCombo_HeaderDistance(const u8* ifDesc, bool (*readable)(const void*));

// --- Modulo de consola ------------------------------------------------------
// Configuracion que contiene la interfaz, si es la primera. NULL si no lo es.
const u8* UsbCombo_ConfigOf(const u8* ifDesc, u32* len);
// USBD ofrece una interfaz (DISPATCH_LEVEL): copia y nada mas.
void UsbCombo_NoteMatch(const u8* ifDesc, const u8* devDesc);
// Lo mismo, cuando ningun driver de AnyLink la quiere. Una vez por conexion.
void UsbCombo_NoteUnclaimed(const u8* ifDesc, const u8* devDesc);
// Configuracion ya leida por otro modulo, desde el hilo que sea.
void UsbCombo_NoteConfig(const u8* devDesc, const u8* cfg, u32 len);
// Bucle principal: escribe lo pendiente, una vez por VID:PID y arranque.
void UsbCombo_TickPassive(bool wifiEnabled);
