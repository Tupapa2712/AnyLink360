// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_hfp.h"
#include "config_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#endif

namespace {

static const u8 RFCOMM_FRAME_SABM = 0x2Fu;
static const u8 RFCOMM_FRAME_UA   = 0x63u;
static const u8 RFCOMM_FRAME_DM   = 0x0Fu;
static const u8 RFCOMM_FRAME_DISC = 0x43u;
static const u8 RFCOMM_FRAME_UIH  = 0xEFu;
static const u8 RFCOMM_PF_BIT     = 0x10u;

static const u8 RFCOMM_MUX_PN     = 0x80u;
static const u8 RFCOMM_MUX_MSC    = 0xE0u;

static const u32 kHfpConnectTimeoutMs = 8000u;

static inline u16 HfpLe16(u16 v) {
    return static_cast<u16>((v >> 8) | (v << 8));
}

static inline u32 HfpLe32(u32 v) {
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

static inline u16 HfpReadLe16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

// FCS estándar RFCOMM TS 07.10 (CRC-8 inverso polinomio 0xE0, init 0xFF)
static u8 ComputeRfcommFcs(const u8* data, int len) {
    static const u8 kCrcRevTable[256] = {
        0x00, 0x91, 0xE3, 0x72, 0x07, 0x96, 0xE4, 0x75, 0x0E, 0x9F, 0xED, 0x7C, 0x09, 0x98, 0xEA, 0x7B,
        0x1C, 0x8D, 0xFF, 0x6E, 0x1B, 0x8A, 0xF8, 0x69, 0x12, 0x83, 0xF1, 0x60, 0x15, 0x84, 0xF6, 0x67,
        0x38, 0xA9, 0xDB, 0x4A, 0x3F, 0xAE, 0xDC, 0x4D, 0x36, 0xA7, 0xD5, 0x44, 0x31, 0xA0, 0xD2, 0x43,
        0x24, 0xB5, 0xC7, 0x56, 0x23, 0xB2, 0xC0, 0x51, 0x2A, 0xBB, 0xC9, 0x58, 0x2D, 0xBC, 0xCE, 0x5F,
        0x70, 0xE1, 0x93, 0x02, 0x77, 0xE6, 0x94, 0x05, 0x7E, 0xEF, 0x9D, 0x0C, 0x79, 0xE8, 0x9A, 0x0B,
        0x6C, 0xFD, 0x8F, 0x1E, 0x6B, 0xFA, 0x88, 0x19, 0x62, 0xF3, 0x81, 0x10, 0x65, 0xF4, 0x86, 0x17,
        0x48, 0xD9, 0xAB, 0x3A, 0x4F, 0xDE, 0xAC, 0x3D, 0x46, 0xD7, 0xA5, 0x34, 0x41, 0xD0, 0xA2, 0x33,
        0x54, 0xC5, 0xB7, 0x26, 0x53, 0xC2, 0xB0, 0x21, 0x5A, 0xCB, 0xB9, 0x28, 0x5D, 0xCC, 0xBE, 0x2F,
        0xE0, 0x71, 0x03, 0x92, 0xE7, 0x76, 0x04, 0x95, 0xEE, 0x7F, 0x0D, 0x9C, 0xE9, 0x78, 0x0A, 0x9B,
        0xFC, 0x6D, 0x1F, 0x8E, 0xFB, 0x6A, 0x18, 0x89, 0xF2, 0x63, 0x11, 0x80, 0xF5, 0x64, 0x16, 0x87,
        0xD8, 0x49, 0x3B, 0xAA, 0xDF, 0x4E, 0x3C, 0xAD, 0xD6, 0x47, 0x35, 0xA4, 0xD1, 0x40, 0x32, 0xA3,
        0xC4, 0x55, 0x27, 0xB6, 0xC3, 0x52, 0x20, 0xB1, 0xCA, 0x5B, 0x29, 0xB8, 0xCD, 0x5C, 0x2E, 0xBF,
        0x90, 0x01, 0x73, 0xE2, 0x97, 0x06, 0x74, 0xE5, 0x9E, 0x0F, 0x7D, 0xEC, 0x99, 0x08, 0x7A, 0xEB,
        0x8C, 0x1D, 0x6F, 0xFE, 0x8B, 0x1A, 0x68, 0xF9, 0x82, 0x13, 0x61, 0xF0, 0x85, 0x14, 0x66, 0xF7,
        0xA8, 0x39, 0x4B, 0xDA, 0xAF, 0x3E, 0x4C, 0xDD, 0xA6, 0x37, 0x45, 0xD4, 0xA1, 0x30, 0x42, 0xD3,
        0xB4, 0x25, 0x57, 0xC6, 0xB3, 0x22, 0x50, 0xC1, 0xBA, 0x2B, 0x59, 0xC8, 0xBD, 0x2C, 0x5E, 0xCF
    };
    u8 crc = 0xFFu;
    for (int i = 0; i < len; ++i) {
        crc = kCrcRevTable[crc ^ data[i]];
    }
    return static_cast<u8>(0xFFu - crc);
}

static bool StartsWithCi(const char* str, const char* prefix) {
    while (*prefix) {
        char a = *str++;
        char b = *prefix++;
        if (a >= 'a' && a <= 'z') a = static_cast<char>(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = static_cast<char>(b - 'a' + 'A');
        if (a != b) return false;
    }
    return true;
}

} // namespace

BtHfpSession::BtHfpSession() {
    memset(&m_cb, 0, sizeof(m_cb));
    Reset();
}

void BtHfpSession::BindCallbacks(const BtHfpCallbacks& cb) {
    m_cb = cb;
}

void BtHfpSession::Reset() {
    m_state             = HFP_IDLE;
    m_aclHandle         = 0;
    memset(m_bdAddr, 0, sizeof(m_bdAddr));
    m_scoHandle         = 0;
    m_scoConnected      = false;
    m_fallbackNeeded    = false;
    m_hfpChannel        = 1u;
    m_retriedAltChannel = 0u;
    m_vgsGain           = 10u;
    m_vgmGain           = 10u;
    m_elapsedMs         = 0u;
    m_atAccumLen        = 0u;
    memset(m_atAccum, 0, sizeof(m_atAccum));
    m_micWritePos       = 0;
    m_micReadPos        = 0;
    m_micPeakLevel      = 0u;
    m_micDecayMs        = 0u;
}

bool BtHfpSession::Begin(u16 aclHandle, const u8 bdAddr[6]) {
    if (aclHandle == 0 || !bdAddr) {
        return false;
    }
    Reset();
    m_aclHandle  = aclHandle;
    memcpy(m_bdAddr, bdAddr, 6);
    m_state      = HFP_WAIT_L2CAP;
    m_hfpChannel = 1u;
    LogInfo("[BT-HFP] Iniciando perfil HFP/SCO bidireccional (handle ACL=0x%04X)...",
            static_cast<unsigned>(aclHandle));
    return true;
}

void BtHfpSession::DisconnectSco() {
    if (m_scoConnected && m_scoHandle != 0 && m_cb.sendHciCmd) {
        u8 params[3];
        u16 hLe = HfpLe16(m_scoHandle);
        memcpy(&params[0], &hLe, 2);
        params[2] = 0x13u; // Remote User Terminated Connection
        m_cb.sendHciCmd(0x0406u, params, sizeof(params));
        LogInfo("[BT-HFP] Cerrando enlace SCO handle=0x%04X.", static_cast<unsigned>(m_scoHandle));
    }
    m_scoHandle    = 0;
    m_scoConnected = false;
    if (m_state == HFP_SCO_CONNECTING || m_state == HFP_SCO_ACTIVE) {
        m_state = HFP_SLC_READY;
    }
}

bool BtHfpSession::SendRfcommFrame(u8 dlci, u8 ctrl, const u8* info, u16 infoLen) {
    if (!m_cb.sendRfcommL2cap || infoLen > 240u) {
        return false;
    }
    u8 frame[256];
    u16 pos = 0;

    // Address byte: EA=1 (bit 0) | C/R=1 para iniciador (bit 1) | DLCI (bits 2..7)
    const u8 crBit = 0x02u;
    frame[pos++] = static_cast<u8>(((dlci & 0x3Fu) << 2) | crBit | 0x01u);
    frame[pos++] = ctrl;

    const bool isUih = ((ctrl & ~RFCOMM_PF_BIT) == RFCOMM_FRAME_UIH);
    const int fcsInputLen = isUih ? 2 : 3;

    if (infoLen <= 127u) {
        frame[pos++] = static_cast<u8>((infoLen << 1) | 0x01u);
    } else {
        frame[pos++] = static_cast<u8>((infoLen & 0x7Fu) << 1);
        frame[pos++] = static_cast<u8>(infoLen >> 7);
    }

    if (infoLen > 0 && info != NULL) {
        memcpy(frame + pos, info, infoLen);
        pos = static_cast<u16>(pos + infoLen);
    }

    frame[pos++] = ComputeRfcommFcs(frame, isUih ? 2 : fcsInputLen);
    return m_cb.sendRfcommL2cap(frame, pos);
}

bool BtHfpSession::SendMuxCommand(u8 muxType, const u8* val, u8 valLen, bool isCommand) {
    u8 buf[32];
    if (2u + valLen > sizeof(buf)) {
        return false;
    }
    buf[0] = static_cast<u8>((muxType & 0xFCu) | (isCommand ? 0x02u : 0x00u) | 0x01u);
    buf[1] = static_cast<u8>((valLen << 1) | 0x01u);
    if (valLen > 0 && val != NULL) {
        memcpy(&buf[2], val, valLen);
    }
    return SendRfcommFrame(0x00u, RFCOMM_FRAME_UIH, buf, static_cast<u16>(2u + valLen));
}

bool BtHfpSession::SendAtResponse(const char* atResp) {
    if (!atResp || atResp[0] == '\0') {
        return false;
    }
    const u8 dlci = static_cast<u8>((m_hfpChannel << 1) | 1u);
    const size_t len = strlen(atResp);
    return SendRfcommFrame(dlci, RFCOMM_FRAME_UIH,
                           reinterpret_cast<const u8*>(atResp),
                           static_cast<u16>(len));
}

void BtHfpSession::OnL2capReady() {
    if (m_state != HFP_WAIT_L2CAP && m_state != HFP_IDLE) {
        return;
    }
    m_state     = HFP_WAIT_MUX_UA;
    m_elapsedMs = 0u;
    LogInfo("[BT-HFP] Canal L2CAP RFCOMM listo -> abriendo multiplexor DLCI 0 (SABM)...");
    SendRfcommFrame(0x00u, static_cast<u8>(RFCOMM_FRAME_SABM | RFCOMM_PF_BIT), NULL, 0u);
}

void BtHfpSession::RequestScoConnection() {
    if (!m_cb.sendHciCmd || m_aclHandle == 0 || m_scoConnected) {
        return;
    }
    m_state     = HFP_SCO_CONNECTING;
    m_elapsedMs = 0u;

    // HCI_Setup_Synchronous_Connection (0x0428): 17 bytes LE (CVSD 8 kHz 16-bit lineal)
    u8 params[17];
    u16 aclLe      = HfpLe16(m_aclHandle);
    u32 txBwLe     = HfpLe32(8000u);
    u32 rxBwLe     = HfpLe32(8000u);
    u16 maxLatLe   = HfpLe16(0x000Au); // 10 ms
    u16 voiceLe    = HfpLe16(0x0060u); // 16-bit linear input, CVSD over air
    u16 pktTypeLe  = HfpLe16(0x038Fu); // HV1|HV2|HV3|EV3|2-EV3|3-EV3 compatibilidad amplia CSR8510

    memcpy(&params[0],  &aclLe,    2);
    memcpy(&params[2],  &txBwLe,   4);
    memcpy(&params[6],  &rxBwLe,   4);
    memcpy(&params[10], &maxLatLe, 2);
    memcpy(&params[12], &voiceLe,  2);
    params[14] = 0x01u; // Retransmission effort: optimize for power
    memcpy(&params[15], &pktTypeLe, 2);

    LogInfo("[BT-HFP] Solicitando canal SCO/eSCO (0x0428, CVSD 8kHz mono)...");
    if (!m_cb.sendHciCmd(HCI_OP_SETUP_SYNC_CONN, params, sizeof(params))) {
        LogError("[BT-HFP] Fallo enviando HCI_Setup_Synchronous_Connection -> degradando a A2DP.");
        m_state          = HFP_FAILED;
        m_fallbackNeeded = true;
    }
}

void BtHfpSession::ProcessAtLine(const char* line) {
    if (!line || line[0] == '\0') {
        return;
    }
    LogInfo("[BT-HFP-AT] RX: %s", line);

    if (StartsWithCi(line, "AT+BRSF=")) {
        SendAtResponse("\r\n+BRSF: 0\r\n\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+BAC=")) {
        SendAtResponse("\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+CIND=?")) {
        SendAtResponse("\r\n+CIND: (\"service\",(0,1)),(\"call\",(0,1)),(\"callsetup\",(0-3))\r\n\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+CIND?")) {
        SendAtResponse("\r\n+CIND: 1,1,0\r\n\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+CMER=")) {
        SendAtResponse("\r\nOK\r\n");
        if (m_state < HFP_SLC_READY) {
            m_state = HFP_SLC_READY;
            LogInfo("[BT-HFP] Service Level Connection (SLC) HFP lista.");
            RequestScoConnection();
        }
    } else if (StartsWithCi(line, "AT+CHLD=?")) {
        SendAtResponse("\r\n+CHLD: (0,1,2)\r\n\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+VGS=")) {
        int v = 10;
        if (sscanf(line + 7, "%d", &v) == 1 && v >= 0 && v <= 15) {
            m_vgsGain = static_cast<u8>(v);
        }
        SendAtResponse("\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+VGM=")) {
        int v = 10;
        if (sscanf(line + 7, "%d", &v) == 1 && v >= 0 && v <= 15) {
            m_vgmGain = static_cast<u8>(v);
        }
        SendAtResponse("\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+BCC")) {
        SendAtResponse("\r\n+BCS: 1\r\n\r\nOK\r\n");
    } else if (StartsWithCi(line, "AT+BCS=")) {
        SendAtResponse("\r\nOK\r\n");
        if (!m_scoConnected && m_state != HFP_SCO_CONNECTING) {
            RequestScoConnection();
        }
    } else {
        SendAtResponse("\r\nOK\r\n");
    }
}

void BtHfpSession::OnRfcommPacket(const u8* data, u16 len) {
    if (!data || len < 4u) {
        return;
    }

    const u8 addr = data[0];
    const u8 ctrl = static_cast<u8>(data[1] & ~RFCOMM_PF_BIT);
    const u8 dlci = static_cast<u8>((addr >> 2) & 0x3Fu);

    u16 pos = 2u;
    u16 infoLen = 0u;
    if ((data[pos] & 0x01u) != 0u) {
        infoLen = static_cast<u16>(data[pos] >> 1);
        pos = static_cast<u16>(pos + 1u);
    } else if (pos + 1u < len) {
        infoLen = static_cast<u16>((static_cast<u16>(data[pos]) >> 1) |
                                   (static_cast<u16>(data[pos + 1u]) << 7));
        pos = static_cast<u16>(pos + 2u);
    }
    if (pos + infoLen >= len) {
        return;
    }
    const u8* info = data + pos;
    m_elapsedMs = 0u;

    if (ctrl == RFCOMM_FRAME_UA) {
        if (dlci == 0u && m_state == HFP_WAIT_MUX_UA) {
            const u8 dataDlci = static_cast<u8>((m_hfpChannel << 1) | 1u);
            u8 pn[8];
            pn[0] = static_cast<u8>(dataDlci & 0x3Fu);
            pn[1] = 0x00u; // UIH frames, no credit-based flow override
            pn[2] = 0x00u; // Priority
            pn[3] = 0x00u; // T1 default
            u16 mtuLe = HfpLe16(127u);
            memcpy(&pn[4], &mtuLe, 2);
            pn[6] = 0x00u; // N2
            pn[7] = 0x00u; // Initial credits
            m_state = HFP_WAIT_PN_RSP;
            SendMuxCommand(RFCOMM_MUX_PN, pn, sizeof(pn), true);
        } else if (dlci != 0u && m_state == HFP_WAIT_CH_UA) {
            m_state = HFP_AT_NEGOTIATING;
            u8 msc[2];
            msc[0] = static_cast<u8>((dlci << 2) | 0x03u);
            msc[1] = 0x8Du; // EA=1 | FC=0 | RTC=1 | RTR=1 | IC=0 | DV=1
            SendMuxCommand(RFCOMM_MUX_MSC, msc, sizeof(msc), true);
            LogInfo("[BT-HFP] Canal RFCOMM DLCI=%u abierto; esperando comandos AT...",
                    static_cast<unsigned>(dlci));
        }
    } else if (ctrl == RFCOMM_FRAME_DM) {
        if (dlci != 0u && m_retriedAltChannel == 0u) {
            m_retriedAltChannel = 1u;
            m_hfpChannel = 2u;
            const u8 nextDlci = static_cast<u8>((m_hfpChannel << 1) | 1u);
            m_state = HFP_WAIT_CH_UA;
            LogInfo("[BT-HFP] Canal 1 rechazo RFCOMM -> reintentando canal %u...",
                    static_cast<unsigned>(m_hfpChannel));
            SendRfcommFrame(nextDlci, static_cast<u8>(RFCOMM_FRAME_SABM | RFCOMM_PF_BIT), NULL, 0u);
        } else {
            LogError("[BT-HFP] Auricular rechazo canal HFP RFCOMM -> degradando a A2DP.");
            m_state          = HFP_FAILED;
            m_fallbackNeeded = true;
        }
    } else if (ctrl == RFCOMM_FRAME_SABM) {
        SendRfcommFrame(dlci, static_cast<u8>(RFCOMM_FRAME_UA | RFCOMM_PF_BIT), NULL, 0u);
    } else if (ctrl == RFCOMM_FRAME_DISC) {
        SendRfcommFrame(dlci, static_cast<u8>(RFCOMM_FRAME_UA | RFCOMM_PF_BIT), NULL, 0u);
        if (dlci == 0u) {
            m_fallbackNeeded = true;
            m_state = HFP_FAILED;
        }
    } else if (ctrl == RFCOMM_FRAME_UIH) {
        if (dlci == 0u && infoLen >= 2u) {
            const u8 muxType = static_cast<u8>(info[0] & 0xFCu);
            const bool isCmd = (info[0] & 0x02u) != 0u;
            const u8 mLen    = static_cast<u8>(info[1] >> 1);
            if (muxType == RFCOMM_MUX_PN && !isCmd && m_state == HFP_WAIT_PN_RSP) {
                const u8 dataDlci = static_cast<u8>((m_hfpChannel << 1) | 1u);
                m_state = HFP_WAIT_CH_UA;
                SendRfcommFrame(dataDlci, static_cast<u8>(RFCOMM_FRAME_SABM | RFCOMM_PF_BIT), NULL, 0u);
            } else if (muxType == RFCOMM_MUX_MSC && isCmd && mLen <= infoLen - 2u) {
                SendMuxCommand(RFCOMM_MUX_MSC, info + 2, mLen, false);
            }
        } else if (dlci != 0u && infoLen > 0u) {
            for (u16 i = 0; i < infoLen; ++i) {
                char c = static_cast<char>(info[i]);
                if (c == '\r' || c == '\n') {
                    if (m_atAccumLen > 0u) {
                        m_atAccum[m_atAccumLen] = '\0';
                        ProcessAtLine(m_atAccum);
                        m_atAccumLen = 0u;
                    }
                } else if (c >= 0x20 && c <= 0x7E) {
                    if (m_atAccumLen + 1u < sizeof(m_atAccum)) {
                        m_atAccum[m_atAccumLen++] = c;
                    }
                }
            }
        }
    }
}

void BtHfpSession::OnConnRequestSco(const u8* evt, u16 len) {
    if (!evt || len < 12u || !m_cb.sendHciCmd) {
        return;
    }
    const u8 linkType = evt[11];
    if (linkType != 0x00u && linkType != 0x02u) {
        return;
    }
    if (m_state == HFP_IDLE || m_state == HFP_FAILED) {
        return;
    }

    // HCI_Accept_Synchronous_Connection_Request (0x0429): 21 bytes
    u8 params[21];
    u32 txBwLe    = HfpLe32(8000u);
    u32 rxBwLe    = HfpLe32(8000u);
    u16 maxLatLe  = HfpLe16(0x000Au);
    u16 voiceLe   = HfpLe16(0x0060u);
    u16 pktTypeLe = HfpLe16(0x038Fu);

    memcpy(&params[0],  &evt[2],   6);
    memcpy(&params[6],  &txBwLe,   4);
    memcpy(&params[10], &rxBwLe,   4);
    memcpy(&params[14], &maxLatLe, 2);
    memcpy(&params[16], &voiceLe,  2);
    params[18] = 0x01u;
    memcpy(&params[19], &pktTypeLe, 2);

    LogInfo("[BT-HFP] Aceptando solicitud SCO/eSCO entrante...");
    m_cb.sendHciCmd(HCI_OP_ACCEPT_SYNC_CONN_REQ, params, sizeof(params));
}

void BtHfpSession::OnSyncConnComplete(const u8* evt, u16 len) {
    if (!evt || len < 19u) {
        return;
    }
    const u8  status = evt[2];
    const u16 handle = HfpReadLe16(&evt[3]) & 0x0FFFu;
    if (status == 0x00u) {
        m_scoHandle    = handle;
        m_scoConnected = true;
        m_state        = HFP_SCO_ACTIVE;
        m_elapsedMs    = 0u;
        LogInfo("[BT-HFP] Enlace SCO/eSCO activo handle=0x%04X (CVSD 8kHz mono).",
                static_cast<unsigned>(handle));
    } else {
        m_scoHandle      = 0u;
        m_scoConnected   = false;
        m_state          = HFP_FAILED;
        m_fallbackNeeded = true;
        LogError("[BT-HFP] SCO rechazado por auricular (status=0x%02X) -> degradando a A2DP.",
                 static_cast<unsigned>(status));
    }
}

void BtHfpSession::OnDisconnectHandle(u16 handle) {
    if (m_scoConnected && handle == m_scoHandle && handle != 0u) {
        m_scoHandle    = 0u;
        m_scoConnected = false;
        if (m_state == HFP_SCO_ACTIVE) {
            m_state = HFP_SLC_READY;
        }
        LogInfo("[BT-HFP] Enlace SCO desconectado (handle=0x%04X).", static_cast<unsigned>(handle));
    }
}

void BtHfpSession::OnScoRxPcm8k(const u8* data, u16 len) {
    if (!data || len < 5u) {
        return;
    }
    // HCI SCO Packet: [2B handle+flags][1B dataLen][LE 16-bit PCM samples...]
    u16 payloadBytes = static_cast<u16>(data[2]);
    if (payloadBytes > static_cast<u16>(len - 3u)) {
        payloadBytes = static_cast<u16>(len - 3u);
    }
    const u16 sampleCount = static_cast<u16>(payloadBytes / 2u);
    if (sampleCount == 0u || sampleCount > 256u) {
        return;
    }
    short nativePcm[256];
    const u8* src = data + 3;
    for (u16 i = 0; i < sampleCount; ++i) {
        const u16 u = static_cast<u16>(static_cast<u16>(src[i * 2]) |
                                       (static_cast<u16>(src[i * 2 + 1]) << 8));
        nativePcm[i] = static_cast<short>(u);
    }
    PushMicPcm16(nativePcm, sampleCount);
}

void BtHfpSession::PushMicPcm16(const short* samples, size_t count) {
    if (!samples || count == 0u) {
        return;
    }
    u16 peak = m_micPeakLevel;
    u32 w = static_cast<u32>(m_micWritePos);
    const u32 r = static_cast<u32>(m_micReadPos);
    for (size_t i = 0; i < count; ++i) {
        short s = samples[i];
        u16 mag = static_cast<u16>((s < 0) ? -static_cast<int>(s) : static_cast<int>(s));
        if (mag > 32767u) mag = 32767u;
        if (mag > peak) peak = mag;
        if ((w - r) < kMicRingShorts) {
            m_micRing[w & (kMicRingShorts - 1u)] = s;
            ++w;
        }
    }
    m_micWritePos  = static_cast<long>(w);
    m_micPeakLevel = peak;
    m_micDecayMs   = 0u;
}

size_t BtHfpSession::ReadMicPcm16(short* dst, size_t maxSamples) {
    if (!dst || maxSamples == 0u) {
        return 0u;
    }
    const u32 w = static_cast<u32>(m_micWritePos);
    const u32 r = static_cast<u32>(m_micReadPos);
    const u32 avail = w - r;
    const u32 toRead = (avail < static_cast<u32>(maxSamples)) ? avail : static_cast<u32>(maxSamples);
    const int micGain = static_cast<int>(Config_GetMicGainPercent());
    for (u32 i = 0; i < toRead; ++i) {
        const short s = m_micRing[(r + i) & (kMicRingShorts - 1u)];
        if (micGain <= 0) dst[i] = 0;
        else if (micGain >= 100) dst[i] = s;
        else dst[i] = static_cast<short>((static_cast<int>(s) * micGain) / 100);
    }
    if (toRead > 0u) {
        m_micReadPos = static_cast<long>(r + toRead);
    }
    return static_cast<size_t>(toRead);
}

bool BtHfpSession::ConsumeFallbackNeeded() {
    bool res = m_fallbackNeeded;
    m_fallbackNeeded = false;
    return res;
}

void BtHfpSession::Tick(u32 elapsedMs) {
    if (m_micPeakLevel > 0u) {
        m_micDecayMs += elapsedMs;
        if (m_micDecayMs >= 60u) {
            m_micDecayMs = 0u;
            m_micPeakLevel = static_cast<u16>((static_cast<u32>(m_micPeakLevel) * 7u) / 10u);
        }
    }

    if (m_state == HFP_WAIT_L2CAP ||
        m_state == HFP_WAIT_MUX_UA ||
        m_state == HFP_WAIT_PN_RSP ||
        m_state == HFP_WAIT_CH_UA ||
        m_state == HFP_AT_NEGOTIATING ||
        m_state == HFP_SCO_CONNECTING) {
        m_elapsedMs += elapsedMs;
        if (m_elapsedMs >= kHfpConnectTimeoutMs) {
            LogError("[BT-HFP] Timeout en estado HFP=%d -> degradando limpiamente a A2DP.",
                     static_cast<int>(m_state));
            m_state          = HFP_FAILED;
            m_fallbackNeeded = true;
        }
    }
}
