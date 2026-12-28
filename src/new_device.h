// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Linea [DIAG-NEWDEV]: un dispositivo que no esta en las tablas de AnyLink, con lo que
// hace falta para darle soporte. Una vez por VID:PID y arranque. Sin nombre, sin numero
// de serie y sin direcciones: un movil puede llevar el nombre de su dueno.

#include "bt_chipset_db.h"

enum NewDevKind {
    NEWDEV_WIRELESS = 0,    // inalambrico o de fabricante, y nadie lo reclama
    NEWDEV_HID,             // HID que no es teclado ni raton, y nadie lo reclama
    NEWDEV_BLUETOOTH        // lo abre el driver Bluetooth por su clase, o esta sin probar
};
static const int NEWDEV_MAX  = 8;       // distintos por arranque
static const int NEWDEV_TEXT = 220;

struct NewDevBt {
    const char* chip;
    const char* firmware;   // "" si no pidio ninguno
    u8   firmwareState;     // BtFirmwareState
    u8   hciVersion;
    u16  manufacturer;
    u16  lmpSubversion;
    bool ready;
};

// HID de un fabricante sin tabla. Los teclados y ratones no cuentan.
bool NewDev_IsUnknownHid(u16 vid, u16 pid, u8 cls, u8 proto);
// Bluetooth sin tabla, o en ella pero sin que nadie lo haya probado.
bool NewDev_IsUnknownBt(u16 vid, u16 pid);
// Texto sin la etiqueta. cfg puede faltar.
void NewDev_FormatDevice(NewDevKind kind, const u8* dev, const u8* cfg, u32 len, char* out, size_t cap);
void NewDev_FormatBt(u16 vid, u16 pid, const NewDevBt& bt, char* out, size_t cap);

// Registro de lo visto en este arranque. Logica pura; un solo hilo.
struct NewDevList {
    int  count;
    u32  key[NEWDEV_MAX];
    char text[NEWDEV_MAX][NEWDEV_TEXT];
};
// false: ya estaba o no caben mas. Un resultado Bluetooth sustituye a su texto anterior.
bool NewDevList_Add(NewDevList& l, u32 key, const char* text, bool replace);

// --- Modulo de consola ----------------------------------------------------------
// USBD, en DISPATCH_LEVEL: copia y nada mas.
void NewDev_NoteMatch(NewDevKind kind, const u8* ifDesc, const u8* devDesc);
void NewDev_TickPassive();                              // bucle principal: escribe
void NewDev_NoteBtResult(u16 vid, u16 pid, const NewDevBt& bt);     // hilo del Bluetooth
int  NewDev_Get(int index, char* out, size_t cap);      // para el Manager; devuelve cuantos hay
