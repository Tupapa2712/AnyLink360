// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ble_gatt.h"

// Escaneo BLE experimental (opt-in). No conecta ni empareja todavía; sirve
// para verificar que el adaptador y el firmware soportan LE y detectar mandos
// BLE (Xbox Series X, Stadia, etc.) antes de añadir SMP/GATT.
typedef bool (*BleLinkSendWaitFn)(u16 opcode, const u8* params, u8 paramLen,
                                  u8* outEvt, u16 outCap, u16* outLen,
                                  unsigned int timeoutMs);
void BleLink_SetTransport(bool (*sendHciCmd)(u16 opcode, const u8* params, u8 paramLen),
                          BleLinkSendWaitFn sendHciWait = 0);
void BleLink_StartScan();
void BleLink_StopScan();
bool BleLink_OnHciEvent(const u8* evt, u16 len); // true si era un evento LE
bool BleLink_IsScanning();
int  BleLink_GetFoundCount();
const BleAdvInfo* BleLink_GetFound(int index);
bool BleLink_TakeHeard(int index);   // true una vez por anuncio nuevo de esa entrada
void BleLink_Reset();
void BleLink_OnControllerReset();
