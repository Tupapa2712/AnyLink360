#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"

// ---------------------------------------------------------------------------
// BLE HOGP (HID over GATT) para mandos Xbox One S / Series X|S.
//
// Flujo: scan LE (ble_link) -> LE_Create_Connection -> SMP Just Works ->
// GATT/HOGP (BleGattClient) -> notificaciones del Report -> pad virtual.
//
// El AES de SMP se hace en el propio controlador con HCI_LE_Encrypt, igual
// que btstack. No se usa CRT ni se toca el Bluetooth clasico ni el audio.
// ---------------------------------------------------------------------------

typedef bool (*BleHogpSendHciCmdFn)(u16 opcode, const u8* params, u8 paramLen);
typedef bool (*BleHogpSendL2capFn)(u16 aclHandle, u16 cid, const u8* data, u16 len);
typedef bool (*BleHogpSendHciWaitFn)(u16 opcode, const u8* params, u8 paramLen,
                                     u8* outEvt, u16 outCap, u16* outLen,
                                     unsigned int timeoutMs);

void BleHogp_SetTransport(BleHogpSendHciCmdFn sendCmd,
                          BleHogpSendL2capFn sendL2cap,
                          BleHogpSendHciWaitFn sendWait);

void BleHogp_Reset();
void BleHogp_SetLocalAddress(const u8 addr[6]);
bool BleHogp_StartConnect(const u8 addr[6], u8 addrType);
bool BleHogp_IsConnecting();
bool BleHogp_IsConnected();
bool BleHogp_IsHandle(u16 handle);
bool BleHogp_OnHciEvent(const u8* evt, u16 len); // true si el evento era de esta conexion LE
void BleHogp_OnAclPacket(u16 handle, u8 pbFlag, const u8* payload, u16 len);
void BleHogp_Tick(u32 elapsedMs);

bool BleHogp_GetPadState(HidPadState& out);
bool BleHogp_IsPadReady();
bool BleHogp_IsReconnectSuppressed();
bool BleHogp_ConsumeGuidePressed();
void BleHogp_SetRumble(u16 left, u16 right);
void BleHogp_RequestDisconnect();
