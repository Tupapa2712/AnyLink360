// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Transporte USB de los drivers Wi-Fi softMAC (W6): acople en USBD, endpoints,
// transferencias, hilo de servicio, reintentos y desconexion. Cada familia de
// chips aporta un WifiUsbClient; el del AIC8800 tiene el suyo aparte
// (aic8800/aic_wifi_usb.cpp).
//
// Un solo adaptador a la vez. Hilos: el de servicio abre el adaptador y arranca
// el chip; despues lo entrega a wifi_thread y solo vigila. Desde la entrega
// hasta WifiThread_Detach, cliente y transferencias son del hilo del Wi-Fi. Los
// callbacks USB solo marcan y despiertan.

#include "wifi_link.h"
#include "wifi_usb_share.h"

static const u32 WIFI_PORT_RX_BYTES = 20480u;
static const u32 WIFI_PORT_TX_BYTES = 4608u;
static const u32 WIFI_PORT_CMD_BYTES = 2048u;

struct WifiUsbDeviceInfo {
    u16 vid, pid;
    WifiUsbEndpoints eps;
    bool combo;                 // el adaptador trae mas interfaces (Bluetooth)
    u8   driver;                // WifiDriverId elegido (wifi_selector)
    const char* appsDir;
    const WifiRegDomain* reg;
};

struct WifiUsbClient {
    const char* name;
    bool (*match)(u16 vid, u16 pid);        // DISPATCH_LEVEL: solo mirar tablas. Conocidos
    // Hilo de servicio, con los endpoints abiertos. WIFI_UI_NONE: en marcha y con
    // mac puesta. WIFI_UI_FW_REPAIR: falta algo en el disco, no se reintenta.
    u8   (*open)(const WifiUsbDeviceInfo* dev, u8 mac[6]);
    void (*close)();                        // hilo de servicio; tambien si open fallo
    // Hilo del Wi-Fi.
    bool (*start)(const WifiCoreHost* host, const WifiLinkHost* link, u32 nowMs);
    void (*rx)(u8* data, u32 len, u32 nowMs);
    void (*tick)(u32 nowMs);
    bool (*send)(const u8* eth, u32 len, u32 nowMs);
    void (*stop)();
    bool (*failed)();
    void (*stats)();                        // una linea de log, cada minuto conectado
    u32  (*rate)();                         // Mb/s de envio; 0: no se sabe
    // Opcional; todo a cero: cuatro transferencias de WIFI_PORT_RX_BYTES. Para chips
    // que mandan una trama por transferencia, mas y menores (hasta 16). Entonces rx
    // puede llamar a WifiPort_PumpRx sin perder el buffer que esta leyendo.
    u8   rxCount;
    u32  rxBytes;                           // multiplo de 512
    bool cmdIn;                             // usa el segundo endpoint de entrada: WifiPort_ReadCmd
    // Bytes que pedira open con WifiPort_Alloc y WifiPort_LoadFile. Hilo de servicio.
    u32  (*memory)(const WifiUsbDeviceInfo* dev);
};

// --- Para el cliente, desde el hilo que lo tenga en ese momento --------------
bool WifiPort_Control(u8 type, u8 req, u16 value, u16 index, u8* buf, u16 len);
// head y data van seguidos, con pad bytes a cero detras. data es de red: pide
// permiso a la politica de ancho de banda y no espera. Lo demas espera un hueco
// un plazo corto. false: no se envio.
bool WifiPort_BulkOut(u8 ep, const u8* head, u32 headLen, const u8* data, u32 len, u32 pad, bool isData);
// Recorre lo recibido que aun no paso por rx, sin retirarlo. Durante open lo
// retira y vuelve a pedir: entonces nadie mas lo lee.
void WifiPort_PeekRx(void (*fn)(u8* data, u32 len));
bool WifiPort_Gone();
// Entrega a fn todo lo ya recibido y vuelve a pedir. Vale en cualquier momento.
void WifiPort_PumpRx(void (*fn)(u8* data, u32 len));
// Lo que llegue por el segundo endpoint de entrada, hasta ms de espera. -1: nada.
int  WifiPort_ReadCmd(u8* buf, u32 max, u32 ms);
bool WifiPort_BulkIdle(u32 ms);             // espera a que termine todo lo enviado
void WifiPort_DelayUs(u32 us);
void WifiPort_Log(bool error, const char* line);
void* WifiPort_Alloc(u32 bytes);            // memoria de sistema por paginas; NULL si no hay
void WifiPort_Free(void* p);
// Lee firmware\wifi\name o firmware\name. NULL y *ui si falta o no vale.
u8* WifiPort_LoadFile(const char* appsDir, const char* name, u32 maxBytes, u32* size, u8* ui);
u32 WifiPort_FileBytes(const char* appsDir, const char* name);     // 0 si falta
bool WifiPort_FallbackMac(u8 mac[6]);       // la del Bluetooth marcada como local, o al azar

// --- Para AnyLink ------------------------------------------------------------
bool WifiPort_Initialize();
void WifiPort_Shutdown();                   // despues de WifiThread_Shutdown
void WifiPort_SetAppsDir(const char* dir);
void WifiPort_SetCountry(const char* configured, u32 consoleCountry);

bool WifiPort_Handles(u16 vid, u16 pid);    // adaptador conocido y con driver
// USBD, en DISPATCH_LEVEL. TryAddDevice debe ver todos los AddDevice.
bool WifiPort_MatchInterface(const u8* ifDesc, u16 vid, u16 pid);
bool WifiPort_TryAddDevice(void* device, u16 vid, u16 pid);
bool WifiPort_IsDevice(void* device);
void WifiPort_RemoveDevice(void* device);
void WifiPort_TickPassive();                // bucle principal
