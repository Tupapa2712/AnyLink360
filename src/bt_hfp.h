// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include <stddef.h>

// Constantes RFCOMM y HCI SCO para HFP 1.5/1.6 (Fase 2.4)
static const u16 L2CAP_PSM_RFCOMM               = 0x0003u;
static const u16 L2CAP_SCID_RFCOMM              = 0x0054u;

static const u16 HCI_OP_SETUP_SYNC_CONN         = 0x0428u;
static const u16 HCI_OP_ACCEPT_SYNC_CONN_REQ    = 0x0429u;
static const u8  HCI_EVT_SYNC_CONN_COMPLETE     = 0x2Cu;

static const u32 kMicRingShorts                 = 8192u; // 16 KB (8 kHz mono 16-bit PCM = ~1s)

enum BtHfpState {
    HFP_IDLE = 0,
    HFP_WAIT_L2CAP,
    HFP_WAIT_MUX_UA,
    HFP_WAIT_PN_RSP,
    HFP_WAIT_CH_UA,
    HFP_AT_NEGOTIATING,
    HFP_SLC_READY,
    HFP_SCO_CONNECTING,
    HFP_SCO_ACTIVE,
    HFP_FAILED
};

struct BtHfpCallbacks {
    bool (*sendHciCmd)(u16 opcode, const u8* params, u8 paramLen);
    bool (*sendRfcommL2cap)(const u8* payload, u16 len);
};

// Sesión HFP Audio Gateway (AG) sobre RFCOMM + enlace síncrono SCO/eSCO (CVSD 8 kHz mono 16-bit PCM).
class BtHfpSession {
public:
    BtHfpSession();

    void Reset();
    void BindCallbacks(const BtHfpCallbacks& cb);

    bool Begin(u16 aclHandle, const u8 bdAddr[6]);
    void DisconnectSco();

    // Llamado cuando el canal L2CAP PSM 0x0003 completa su configuración
    void OnL2capReady();
    void OnRfcommPacket(const u8* data, u16 len);

    void OnSyncConnComplete(const u8* evt, u16 len);
    void OnConnRequestSco(const u8* evt, u16 len);
    void OnDisconnectHandle(u16 handle);
    void OnScoRxPcm8k(const u8* data, u16 len);

    void Tick(u32 elapsedMs);

    // Ring buffer SPSC para micrófono del auricular (8 kHz mono 16-bit PCM nativo PowerPC)
    void   PushMicPcm16(const short* samples, size_t count);
    size_t ReadMicPcm16(short* dst, size_t maxSamples);

    bool ConsumeFallbackNeeded();

    BtHfpState GetState() const { return m_state; }
    bool       IsHfpActive() const {
        return (m_state >= HFP_AT_NEGOTIATING && m_state <= HFP_SCO_ACTIVE);
    }
    bool       IsScoConnected() const { return m_scoConnected; }
    u16        GetScoHandle() const { return m_scoHandle; }
    u16        GetMicLevel() const { return m_micPeakLevel; }

private:
    bool SendRfcommFrame(u8 dlci, u8 ctrl, const u8* info, u16 infoLen);
    bool SendMuxCommand(u8 muxType, const u8* val, u8 valLen, bool isCommand);
    bool SendAtResponse(const char* atResp);
    void ProcessAtLine(const char* line);
    void RequestScoConnection();

    BtHfpCallbacks m_cb;
    BtHfpState     m_state;
    u16            m_aclHandle;
    u8             m_bdAddr[6];
    u16            m_scoHandle;
    bool           m_scoConnected;
    bool           m_fallbackNeeded;
    u8             m_hfpChannel;
    u8             m_retriedAltChannel;
    u8             m_vgsGain;
    u8             m_vgmGain;
    u32            m_elapsedMs;

    char           m_atAccum[256];
    u16            m_atAccumLen;

    short          m_micRing[kMicRingShorts];
    volatile long  m_micWritePos;
    volatile long  m_micReadPos;
    u16            m_micPeakLevel;
    u32            m_micDecayMs;
};
