#pragma once

#include "ble_gatt.h"

// Escaneo BLE experimental (opt-in). No conecta ni empareja todavía; sirve
// para verificar que el adaptador y el firmware soportan LE y detectar mandos
// BLE (Xbox Series X, Stadia, etc.) antes de añadir SMP/GATT.
void BleLink_SetTransport(bool (*sendHciCmd)(u16 opcode, const u8* params, u8 paramLen));
void BleLink_StartScan();
void BleLink_StopScan();
bool BleLink_OnHciEvent(const u8* evt, u16 len); // true si era un evento LE
bool BleLink_IsScanning();
int  BleLink_GetFoundCount();
const BleAdvInfo* BleLink_GetFound(int index);
void BleLink_Reset();
