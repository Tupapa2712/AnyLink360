// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Fase 6: estado de los perifericos conectados (clase y ejes crudos) y sus
// perfiles (<Apps>\periph.ini). Sin XDK salvo el candado: se prueba en host.

#include "anylink_ipc.h"
#include "hid_parse.h"

static const int PERIPH_SOURCES = 2;   // 1 = USB, 2 = Bluetooth (XV_SRC_*)
static const int PERIPH_SLOTS = 8;

// Carga periph.ini. Se puede repetir cuando aparece el almacenamiento.
void Periph_Init(const char* appsDir);
void Periph_Reset();                   // borra los perfiles (ajustes de fabrica)
void Periph_SetTitle(u32 titleId);

void Periph_Attach(u8 source, u32 slot, const HidDeviceInfo& info);
// Se llama con cada reporte ya decodificado, antes del remapeo del usuario.
void Periph_Apply(u8 source, u32 slot, const HidDeviceInfo& info, const u8* report, u16 len,
                  HidPadState& pad);
// HidDevClass efectiva; GAMEPAD para origenes sin clasificar.
u8 Periph_GetClass(u8 source, u32 slot);

// aliveMask: bit (source-1)*PERIPH_SLOTS+slot = dispositivo listo ahora.
u32 Periph_Ipc(u32 op, u32 arg, u32 aliveMask, AnyLinkPeriphInfo* io);

// Escritura diferida desde el hilo principal.
bool Periph_ConsumeDirty();
bool Periph_Save();
