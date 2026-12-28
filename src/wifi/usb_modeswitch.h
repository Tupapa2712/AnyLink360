// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "../bt_chipset_db.h"

// ---------------------------------------------------------------------------
// Cambio de modo de adaptadores Wi-Fi que arrancan como unidad USB (Wi-Fi W1).
//
// Solo toca un VID:PID que figure en wifi_device_db.h con WIFI_F_STORAGE y
// que ofrezca una interfaz de almacenamiento Bulk-Only. Cualquier otra unidad
// USB queda para el driver de la consola, como siempre.
//
// La primera parte es pura (la usan las pruebas host). La segunda es el modulo
// de consola, enganchado al USB_DRIVER_OBJECT unico de usb_bt_driver.cpp.
// ---------------------------------------------------------------------------

// usb_modeswitch en config.ini. No depende de wifi=.
enum UsbModeSwitchSetting {
    USB_MSW_UNSET = -1,     // config.ini aun sin leer: no se reclama nada
    USB_MSW_OFF = 0,
    USB_MSW_TABLE = 1,      // por defecto: adaptadores inequivocos de la tabla
    USB_MSW_AMBIGUOUS = 2   // ademas 1111:1111, solo si su producto es "88M80..."
};

static const u32 MSW_CBW_BYTES = 31u;
static const u32 MSW_CSW_BYTES = 13u;
static const int MSW_MAX_ATTEMPTS = 3;          // por VID:PID y arranque
static const u32 MSW_CBW_TIMEOUT_MS = 1000u;
static const u32 MSW_CSW_TIMEOUT_MS = 1500u;
static const u32 MSW_REENUM_WAIT_MS = 3000u;
static const u32 MSW_TOTAL_LIMIT_MS = 20000u;   // tope de una secuencia entera

enum MswCommand {
    MSW_CMD_NONE = 0,
    MSW_CMD_START_STOP,     // SCSI 1Bh, LoEj=1 Start=0: expulsar
    MSW_CMD_ALLOW_REMOVAL,  // SCSI 1Eh, Prevent=0: permitir la extraccion
    MSW_CMD_AIC_88M80       // CDB del clon 1111:1111; ver usb_modeswitch.cpp
};

enum MswVerdict {
    MSW_IGNORE = 0,
    MSW_CLAIM,
    MSW_CLAIM_CHECK_PRODUCT // reclamar para leer el producto; sin comando si no coincide
};

MswVerdict Msw_Decide(int setting, u16 vid, u16 pid, u8 ifClass, u8 ifSub, u8 ifProto,
                      u8 altSetting, u8 numEndpoints);
// Se cambia solo con wifi=1; con wifi=0 queda para la consola, como siempre.
bool Msw_NeedsWifi(u16 vid, u16 pid);
bool Msw_IsKnown88M80(const char* product);

// CBW de 31 bytes, sin fase de datos.
bool Msw_BuildCbw(u8 command, u32 tag, u8 lun, u8 out[31]);

enum MswResult {
    MSW_RES_START = 0,      // pedir el primer paso
    MSW_RES_OK,             // CSW valido, estado 0
    MSW_RES_FAILED,         // CSW valido, estado distinto de 0
    MSW_RES_NO_ANSWER,      // transferencia fallida, sin CSW o CSW no valido
    MSW_RES_WAIT_OVER       // paso el plazo de reenumeracion
};
u8 Msw_CheckCsw(const u8* csw, u32 len, u32 tag);

enum MswAction { MSW_ACT_SEND = 0, MSW_ACT_WAIT, MSW_ACT_GIVE_UP };
struct MswStep {
    u8  action;             // MswAction
    u8  command;            // MswCommand, con MSW_ACT_SEND
    u32 waitMs;             // con MSW_ACT_WAIT
};
struct MswSequence {
    u8 phase;
    u8 vendor;
    u8 sent;
};
void Msw_SequenceInit(MswSequence* s, bool vendorCommand);
MswStep Msw_Next(MswSequence* s, u8 result);

// Intentos gastados por VID:PID desde el arranque.
static const int MSW_ATTEMPT_SLOTS = 8;
struct MswAttempts {
    volatile u32 key[MSW_ATTEMPT_SLOTS];
    volatile u32 used[MSW_ATTEMPT_SLOTS];
};
void Msw_AttemptsInit(MswAttempts* a);
bool Msw_AttemptsLeft(const MswAttempts* a, u16 vid, u16 pid);
bool Msw_TakeAttempt(MswAttempts* a, u16 vid, u16 pid);
void Msw_BlockForBoot(MswAttempts* a, u16 vid, u16 pid);

struct MswBulkEndpoints {
    u8  configValue;
    u8  inAddr;
    u8  outAddr;
    u16 inMaxPkt;
    u16 outMaxPkt;
};
bool Msw_FindBulkEndpoints(const u8* cfg, u32 len, u8 ifNum, MswBulkEndpoints* out);

// Arranque en frio. USBD guarda un solo descriptor de dispositivo por
// controlador: el del ultimo que enumero. Las direcciones USB se dan en orden, asi
// que es el de la direccion mas alta, este en la raiz o detras de un hub.
static const u32 MSW_POOL_NODES = 96u;
struct MswColdView {
    u8   node;              // indice en la reserva de nodos de USBD
    bool sure;              // una sola direccion mas alta y un arbol que cuadra
    u32  parts;             // interfaces repartidas; 0: el nodo entero es de un driver
    u32  owned;             // partes (o el nodo) con driver
    u32  driver;            // el del unico dueno
};
// pool: nodos de 16 bytes tal como los guarda el kernel 17559; root: el del controlador.
bool Msw_LastDevice(const u8* pool, u8 root, MswColdView* out);
// Clase que atiende un driver del kernel, por la palabra +08h de su objeto.
static const u32 MSW_DRIVER_HUB = 0x00010900u;
static const u32 MSW_DRIVER_STORAGE = 0x00020800u;
// driverClass: la palabra +08h de view.driver, 0 si no se pudo leer.
bool Msw_CanColdReset(int setting, u16 vid, u16 pid, const MswColdView& view, u32 driverClass);

// --- Modulo de consola ------------------------------------------------------
void UsbModeSwitch_SetMode(int setting);
int  UsbModeSwitch_GetMode();
bool UsbModeSwitch_Initialize();
void UsbModeSwitch_Shutdown();
// MatchDevice / AddDevice / RemoveDevice de USBD (DISPATCH_LEVEL).
bool UsbModeSwitch_MatchInterface(const u8* ifDesc, u16 vid, u16 pid);
bool UsbModeSwitch_TryAddDevice(void* device, u16 vid, u16 pid);
bool UsbModeSwitch_IsDevice(void* device);
void UsbModeSwitch_RemoveDevice(void* device);
// Bucle principal; no espera por transferencias.
void UsbModeSwitch_TickPassive();
// Nodo que no es un adaptador y hay que devolver al driver de la consola con un
// reset USB (lo hace el hilo BT). NULL si no hay ninguno.
void* UsbModeSwitch_TakeGiveBack();
