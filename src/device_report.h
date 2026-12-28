// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Informe de dispositivo (6.0 fase 3): el Manager elige un dispositivo y el
// plugin escribe <carpeta de config>\device_report_VVVV_PPPP.txt.
// Hilos: las funciones "DPC" solo copian a memoria; la E/S USB la hacen los
// hilos de HID y de Bluetooth; el archivo se escribe desde el hilo principal.

#include "bt_chipset_db.h"
#include "device_report_format.h"

struct AnyLinkDevReportInfo;

enum DevReportSource {
    DEVREP_SRC_USB = 1,   // slot HID USB reclamado
    DEVREP_SRC_BT = 2,    // slot HID Bluetooth clasico
    DEVREP_SRC_BLE = 3,
    DEVREP_SRC_PORT = 4   // dispositivo USB visto pero sin slot HID
};

enum DevReportOwner {
    DEVREP_OWNER_EMPTY = 0,
    DEVREP_OWNER_HID = 1,
    DEVREP_OWNER_BT = 2,
    DEVREP_OWNER_AUDIO = 3,
    DEVREP_OWNER_ETH = 4,
    DEVREP_OWNER_AMPJACK = 5,
    DEVREP_OWNER_FOREIGN = 6,  // driver ajeno o gestionado: EP0 no se toca
    DEVREP_OWNER_NONE = 7,     // sin reclamar
    DEVREP_OWNER_HUB = 8
};

struct DevReportPort {
    u8  ctrl;
    u8  port;
    u8  depth;
    u8  owner;     // DevReportOwner
    u8  devClass;
    u8  fromCache; // VID:PID del descriptor cacheado por USBD
    u16 vid;
    u16 pid;
};

static const int kDevReportMaxPorts = 48;
static const int kDevReportMaxConfig = 1024;
static const int kDevReportMaxHidIf = 4;
static const int kDevReportMaxHidDesc = 1024;

struct DevReportUsbDesc {
    u8   dev[18];
    u8   devValid;
    u8   hasSerial;
    u16  configLen;
    u8   config[kDevReportMaxConfig];
    int  hidCount;
    u8   hidIf[kDevReportMaxHidIf];
    u16  hidLen[kDevReportMaxHidIf];
    u8   hid[kDevReportMaxHidIf][kDevReportMaxHidDesc];
    char manufacturer[128];
    char product[128];
};

// Transferencia de control de solo lectura. got recibe los bytes leidos.
typedef bool (*DevReportReadFn)(void* ctx, u8 bmRequestType, u16 wValue, u16 wIndex,
                                u8* dmaBuf, u16 len, u16* got);
// Lee dispositivo, configuracion, cadenas y descriptores HID. Hilo pasivo.
void DevReport_ReadUsbDescriptors(DevReportReadFn read, void* ctx);
// Fin de la lectura pedida (haya salido bien o no).
void DevReport_DescriptorsDone();

// DPC: apunta los descriptores de cada interfaz que USBD ofrece a MatchDevice.
void DevReport_NoteMatch(const u8* ifDesc, const u8* devDesc);
// DPC o hilo BT: copia el reporte si el dispositivo es el elegido.
void DevReport_CaptureInput(int source, int slot, const u8* data, u16 len);

// Hilo BT: peticion de barrido de puertos (y, si vid/pid != 0, de lectura).
bool DevReport_WantsPortScan(u16& outProbeVid, u16& outProbePid);
void DevReport_PortScanDone(const DevReportPort* ports, int count);

void DevReport_SetDir(const char* appsDir);
// Hilo principal, antes de registrar el driver USBD.
bool DevReport_Prepare();
// Al descargar: retira los bloques y los deja en out (tres huecos) para devolverlos luego.
int  DevReport_TakeMemory(void** out);
void DevReport_Tick();          // hilo principal
unsigned long DevReport_Ipc(unsigned long op, unsigned long arg, AnyLinkDevReportInfo* out);
