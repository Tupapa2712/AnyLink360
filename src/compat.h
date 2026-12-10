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

bool Compat_Scan();                 // PASSIVE_LEVEL, una vez tras arrancar
bool Compat_HasConflict();          // solo drivers HID ajenos reales
bool Compat_HasForeignHidDriver();  // hiddriver360 / equivalente cargado
bool Compat_IsUsbdSecPatchActive(); // DPC-safe (cacheado en Compat_Scan)
const char* Compat_GetText();       // estado/conflicto detectado
void Compat_NotifyOnce();
