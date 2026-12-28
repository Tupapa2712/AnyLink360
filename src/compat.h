// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ---------------------------------------------------------------------------
// Deteccion de compatibilidad con la cadena BadUpdate/XeUnshackle y con
// drivers HID ajenos (hiddriver360). Solo lectura + notificacion: NUNCA
// descarga, parchea ni desactiva modulos de otros.
//
// Importante: XeUnshackle lleva UsbdSecPatch integrado (parche de kernel que
// marca los dispositivos USB como autenticados). NO es un driver: no registra
// dispositivos ni compite con AnyLink. Por eso es compatible y no debe avisar
// como conflicto. Un conflicto real solo existe si hay un driver HID ajeno
// (p. ej. hiddriver360.xex) reclamando las mismas interfaces.
// ---------------------------------------------------------------------------

// self: HANDLE del propio plugin, para no confundirlo con otro si le cambiaron el nombre.
bool Compat_Scan(void* self);       // PASSIVE_LEVEL, una vez tras arrancar
void Compat_ScanModules(void* self); // PASSIVE_LEVEL, con los demas plugins ya cargados
// Linea [DASH]: dashboard configurado y de quien son la Guia y los mandos. Avisa en pantalla
// solo si AnyLink se quedo sin una de las dos cosas por otro plugin. Tras Compat_ScanModules.
void Compat_LogSharing(void* self, unsigned int bootTitleId);
unsigned int Compat_CloudModules();  // PASSIVE_LEVEL; bits de kCloudModules (cloud_compat_policy.h)
void Compat_SetActiveDir(const char* appsDir); // unidad activa (dir del plugin/config)
bool Compat_HasConflict();          // solo drivers HID ajenos reales
bool Compat_HasForeignHidDriver();  // hiddriver360 / equivalente cargado
bool Compat_IsModuleLoaded(const char* moduleName); // p. ej. hidmouse.xex / t240.xex
bool Compat_IsUsbdSecPatchActive(); // DPC-safe (cacheado en Compat_Scan)
void Compat_SetUsbdSecPatchActive(bool active);
const char* Compat_GetText();       // estado/conflicto detectado
void Compat_NotifyOnce();
