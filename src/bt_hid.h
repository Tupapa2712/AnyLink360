// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include "hid_parse.h"
#include "usb_hid.h"

class AudioCapture;

// ---------------------------------------------------------------------------
// Fase 2: Bluetooth HID (SDP UUID 0x1124 + L2CAP PSM 0x0011/0x0013 + HIDP).
// Estado 100% estatico (sin malloc), totalmente independiente de A2DP/AVDTP
// para que un mando BT pueda convivir con auriculares BT sin cortar el audio.
// ---------------------------------------------------------------------------

static const int BT_HID_MAX_SLOTS    = 4;
static const u16 L2CAP_PSM_HID_CTRL  = 0x0011u;
static const u16 L2CAP_PSM_HID_INTR  = 0x0013u;

static inline u16 BT_HID_SCID_SDP(int idx)  { return static_cast<u16>(0x0060u + idx * 4); }
static inline u16 BT_HID_SCID_CTRL(int idx) { return static_cast<u16>(0x0061u + idx * 4); }
static inline u16 BT_HID_SCID_INTR(int idx) { return static_cast<u16>(0x0062u + idx * 4); }

struct BtHidTransport {
    bool (*sendL2capData)(u16 aclHandle, u16 remoteCid, const u8* payload, u16 len);
    bool (*sendL2capConnReq)(u16 aclHandle, u16 psm, u16 scid);
    bool (*sendL2capConnRsp)(u16 aclHandle, u8 sigId, u16 dcid, u16 scid, u16 result, u16 status);
    bool (*sendL2capConfigReq)(u16 aclHandle, u16 dcid, bool includeMtu);
    bool (*sendL2capConfigRsp)(u16 aclHandle, u8 sigId, u16 remoteCid);
    bool (*disconnectAcl)(u16 aclHandle);
    bool (*requestAuth)(u16 aclHandle);
    // Hay sitio para un paquete aplazable sin quitarselo al audio (NULL = si).
    bool (*hasSpareCredit)();
};

void BtHid_Reset();
void BtHid_BindTransport(const BtHidTransport& tr);

bool BtHid_HasFreeSlot();
bool BtHid_IsHandle(u16 aclHandle);
bool BtHid_GetAddrByHandle(u16 aclHandle, u8 outBdAddr[6]);
bool BtHid_IsMacConnected(const char* macStr);
bool BtHid_WantsEncryption(u16 aclHandle);

int  BtHid_OnAclConnected(u16 aclHandle, const u8 bdAddr[6], const char* macStr,
                          const char* name, u32 cod, bool initiator);
void BtHid_OnAclDisconnected(u16 aclHandle);
void BtHid_OnSimplePairingComplete(const u8 bdAddr[6], u8 status);
void BtHid_OnAuthComplete(u16 aclHandle, u8 status);
void BtHid_OnSecurityReady(u16 aclHandle, bool encrypted);

void BtHid_OnL2capSignaling(u16 aclHandle, const u8* sigData, u16 sigLen);
void BtHid_OnL2capData(u16 aclHandle, u16 localCid, const u8* payload, u16 len);
void BtHid_OnRemoteName(const u8 bdAddr[6], const char* name);
void BtHid_Tick(u32 elapsedMs);

bool BtHid_GetSlotMetaByAddr(const u8 bdAddr[6], char* outName, int nameCap, u32& outCod);
bool BtHid_ConsumePairedDevice(u8 outBdAddr[6], char outMac[18], char outName[64], u32& outCod);

// Consulta segura para XInput virtual y Manager IPC.
bool BtHid_GetGamepadState(HidPadState& out);
bool BtHid_GetSlotGamepadState(u32 index, HidPadState& out);
bool BtHid_GetSlotStatus(u32 index, HidUsbStatus& out);
bool BtHid_IsSlotReadyWithData(u32 index);
u32  BtHid_GetDeviceCount();
u32  BtHid_GetGeneration();
bool BtHid_ConsumeGuidePressed();
bool BtHid_ConsumeSlotGuidePressed(u32 index);
void BtHid_SetSlotRumble(u32 index, u16 left, u16 right, u8 playerIdx);
// Audio por jack DS4 por Bluetooth (experimental): SBC 32 kHz en el informe 0x11.
void BtHid_SetAudioCapture(AudioCapture* capture);
// Carpeta de wii_calib.bin (#63).
void BtHid_SetCalibDir(const char* appsDir);
// Direccion del slot (para el informe de dispositivo; se publica enmascarada).
bool BtHid_GetSlotMac(u32 index, char outMac[18]);
// Diagnostico: conexiones acumuladas y lecturas de estado fallidas del slot.
void BtHid_GetDiagCounters(u32 index, u32& outConnects, u32& outSnapshotFails);
void BtHid_SetDs4AudioEnabled(bool enabled);
int  BtHid_LinkLevel(const u8 bdAddr[6]);        // 0 = sin enlace, 1 = abriendose, 2 = listo
bool BtHid_GetHandleByAddr(const u8 bdAddr[6], u16& outHandle);
bool BtHid_GetSlotAddr(u32 index, u8 outAddr[6]);
