// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_stack.h"
#include "anylink_time.h"
#include "logger.h"
#include "lang.h"
#include "ble_link.h"
#include "ble_hogp.h"
#include "bt_scan_policy.h"
#include "bt_a2dp_policy.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#endif

// Validación estática de cabeceras wire Little-Endian (C++03)
typedef char assert_acl_hdr_size[(sizeof(HciAclHeader) == 4u) ? 1 : -1];
typedef char assert_l2cap_hdr_size[(sizeof(L2capHeader) == 4u) ? 1 : -1];
typedef char assert_l2cap_sig_size[(sizeof(L2capSigHeader) == 4u) ? 1 : -1];
typedef char assert_l2cap_creq_size[(sizeof(L2capConnReq) == 4u) ? 1 : -1];
typedef char assert_l2cap_crsp_size[(sizeof(L2capConnRsp) == 8u) ? 1 : -1];

#ifndef _XBOX
// En builds host (pruebas unitarias) no existe el driver USB-HCI.
u32 BtDriver_GetAclBadCount() { return 0u; }
int BtDriver_IsScanActive() { return 0; }
#else
extern u32 BtDriver_GetAclBadCount();
extern int BtDriver_IsScanActive();
#endif

namespace {
static const u32 kBtConnectTimeoutMs = 20000u;

static BtStack* g_activeStackForHfp = NULL;

static bool HfpSendRfcommBridge(const u8* payload, u16 len) {
    if (!g_activeStackForHfp) {
        return false;
    }
    return g_activeStackForHfp->SendRfcommL2capPayload(payload, len);
}

static bool HidSendL2capDataBridge(u16 aclHandle, u16 remoteCid, const u8* payload, u16 len) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->SendL2capDataOnHandle(aclHandle, remoteCid, payload, len)
        : false;
}

static bool SpareCreditBridge() {
    return !g_activeStackForHfp || g_activeStackForHfp->HasSpareAclCredit();
}

static bool BleSendL2capBridge(u16 aclHandle, u16 cid, const u8* payload, u16 len) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->SendL2capDataOnHandle(aclHandle, cid, payload, len)
        : false;
}

static bool NameContainsNoCase(const char* name, const char* needle) {
    if (!name || !needle) return false;
    for (const char* p = name; *p; ++p) {
        int i = 0;
        while (needle[i] && p[i]) {
            char c = p[i];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if (c != needle[i]) break;
            ++i;
        }
        if (!needle[i]) return true;
    }
    return false;
}

// OUIs de Nintendo mas habituales en Wii Remote (la direccion viene en orden
// HCI LSB-first: addr[5]:addr[4]:addr[3] es el OUI).
static bool IsNintendoOui(const u8 a[6]) {
    if (!a) return false;
    const u32 oui = (static_cast<u32>(a[5]) << 16) |
                    (static_cast<u32>(a[4]) << 8) |
                     static_cast<u32>(a[3]);
    switch (oui) {
        case 0x0009BFu: case 0x0017ABu: case 0x00191Du:
        case 0x001B7Au: case 0x001CBEu: case 0x001E35u:
        case 0x001F32u: case 0x0021BDu: case 0x00224Cu:
        case 0x0023CCu: case 0x002444u: case 0x0025A0u:
        case 0x002659u:
            return true;
        default:
            return false;
    }
}

static bool NameHasAsciiNoCase(const char* name, const char* needle) {
    if (!name || !needle || !needle[0]) return false;
    for (const char* p = name; *p; ++p) {
        int i = 0;
        while (needle[i] && p[i]) {
            char c = p[i];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if (c != needle[i]) break;
            ++i;
        }
        if (!needle[i]) return true;
    }
    return false;
}

// Mandos que usan HOGP/BLE. Los Xbox One S / Series X|S y los Flydigi
// Vader/Apex son los formatos que el decodificador HOGP entiende.
static bool NameHasBleController(const char* name) {
    return NameHasAsciiNoCase(name, "xbox") ||
           NameHasAsciiNoCase(name, "vader") ||
           NameHasAsciiNoCase(name, "flydigi") ||
           NameHasAsciiNoCase(name, "apex") ||
           NameHasAsciiNoCase(name, "steam");
}

static bool TryBleConnectXbox(bool radioBusy, const BtLinkCtl& ctl) {
    if (radioBusy || BleHogp_IsConnecting() || BleHogp_IsPadReady()) {
        return false;
    }
    const int count = BleLink_GetFoundCount();
    for (int i = 0; i < count; ++i) {
        const BleAdvInfo* a = BleLink_GetFound(i);
        if (!a || !a->hasName) continue;
        if (!NameHasBleController(a->name)) continue;
        if (ctl.IsHeld(a->addr)) continue;
        const bool isSteam = NameHasAsciiNoCase(a->name, "steam");
        BleLink_StopScan();
        return BleHogp_StartConnect(a->addr, a->addrType, isSteam, a->name);
    }
    return false;
}

static bool HidSendL2capConnReqBridge(u16 aclHandle, u16 psm, u16 scid) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->SendL2capConnReqOnHandle(aclHandle, psm, scid)
        : false;
}

static bool HidSendL2capConnRspBridge(u16 aclHandle, u8 sigId, u16 dcid, u16 scid, u16 result, u16 status) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->SendL2capConnRspOnHandle(aclHandle, sigId, dcid, scid, result, status)
        : false;
}

static bool HidSendL2capConfigReqBridge(u16 aclHandle, u16 dcid, bool includeMtu) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->SendL2capConfigReqOnHandle(aclHandle, dcid, includeMtu)
        : false;
}

static bool HidSendL2capConfigRspBridge(u16 aclHandle, u8 sigId, u16 remoteCid) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->SendL2capConfigRspOnHandle(aclHandle, sigId, remoteCid)
        : false;
}

static bool HidDisconnectAclBridge(u16 aclHandle) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->DisconnectAclHandle(aclHandle)
        : false;
}

static bool HidRequestAuthBridge(u16 aclHandle) {
    return g_activeStackForHfp
        ? g_activeStackForHfp->RequestAuthOnHandle(aclHandle)
        : false;
}

static void FormatBtMacStack(const u8 bdAddr[6], char outMac[18]) {
    _snprintf(outMac, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
              static_cast<unsigned>(bdAddr[5]),
              static_cast<unsigned>(bdAddr[4]),
              static_cast<unsigned>(bdAddr[3]),
              static_cast<unsigned>(bdAddr[2]),
              static_cast<unsigned>(bdAddr[1]),
              static_cast<unsigned>(bdAddr[0]));
    outMac[17] = '\0';
}

// Class of Device: Major Device Class 0x05 = Peripheral (mando/teclado/raton).
// Los dispositivos de audio tienen Major 0x04 (Audio/Video) y si deben abrir A2DP.
static bool IsPeripheralClassOfDevice(u32 cod) {
    if (cod == 0u) return false;
    const u32 major = (cod >> 8) & 0x1Fu;
    return major == 0x05u;
}

// Algunos mandos clasicos (PS3 / Switch Pro y clones) no anuncian CoD de
// periferico o lo hacen con un valor raro. Si el nombre resuelto delata un
// mando, tratarlo como HID aunque el CoD diga otra cosa (si no, se abriria
// AVDTP y el mando nunca llegaria a abrir los canales HID).
static bool IsControllerNameHint(const char* name) {
    if (!name || !name[0]) return false;
    static const char* const kHints[] = {
        "controller", "gamepad", "game pad", "joystick", "sixaxis",
        "playstation", "dualshock", "dual shock", "dualsense", "xbox", "mando",
        "8bitdo", "gamesir", "gulikit", "ipega", "pg-", "switch",
        "pro controller", "shanwan", "mocute"
    };
    for (unsigned int i = 0; i < sizeof(kHints) / sizeof(kHints[0]); ++i) {
        if (NameContainsNoCase(name, kHints[i])) return true;
    }
    return false;
}

// Registro SDP A2DP 1.3 Audio Source (UUID 0x110A, Handle 0x00010001) en Big-Endian (64 bytes)
static const u8 kA2dpSourceSdpAttrs[64] = {
    0x09u, 0x00u, 0x00u, 0x0Au, 0x00u, 0x01u, 0x00u, 0x01u, // 0x0000: ServiceRecordHandle = 0x00010001
    0x09u, 0x00u, 0x01u, 0x35u, 0x03u, 0x19u, 0x11u, 0x0Au, // 0x0001: ServiceClassIDList = { AudioSource 0x110A }
    0x09u, 0x00u, 0x04u, 0x35u, 0x10u,                      // 0x0004: ProtocolDescriptorList (16B)
        0x35u, 0x06u, 0x19u, 0x01u, 0x00u, 0x09u, 0x00u, 0x19u, //   L2CAP (PSM=0x0019)
        0x35u, 0x06u, 0x19u, 0x00u, 0x19u, 0x09u, 0x01u, 0x03u, //   AVDTP (v1.3 = 0x0103)
    0x09u, 0x00u, 0x05u, 0x35u, 0x03u, 0x19u, 0x10u, 0x02u, // 0x0005: BrowseGroupList = { PublicBrowseRoot 0x1002 }
    0x09u, 0x00u, 0x09u, 0x35u, 0x08u,                      // 0x0009: BluetoothProfileDescriptorList (8B)
        0x35u, 0x06u, 0x19u, 0x11u, 0x0Du, 0x09u, 0x01u, 0x03u, //   A2DP (0x110D v1.3)
    0x09u, 0x03u, 0x11u, 0x09u, 0x00u, 0x01u                // 0x0311: SupportedFeatures = 0x0001 (Player)
};

static bool SdpBufferContainsUuid16(const u8* buf, u16 len, u16 uuidBeHostOrder) {
    if (!buf || len < 2u) return false;
    const u8 hi = static_cast<u8>((uuidBeHostOrder >> 8) & 0xFFu);
    const u8 lo = static_cast<u8>(uuidBeHostOrder & 0xFFu);
    for (u16 i = 0; i + 1u < len; ++i) {
        if (buf[i] == hi && buf[i + 1u] == lo) {
            return true;
        }
    }
    return false;
}
}

BtStack::BtStack() {
    memset(&m_transport, 0, sizeof(m_transport));
    m_maxAclDataLen     = 256u;
    m_maxAclPackets     = 6u;
    m_leAclMode         = HCI_LE_ACL_UNAVAILABLE;
    m_maxLeAclDataLen   = 0u;
    m_maxLeAclPackets   = 0u;
    memset(m_linkKeys, 0, sizeof(m_linkKeys));
    memset(m_savedMeta, 0, sizeof(m_savedMeta));
    m_linkKeyCursor     = 0u;
    memset(m_newLinkKeyRing, 0, sizeof(m_newLinkKeyRing));
    m_newLinkKeyHead    = 0u;
    m_newLinkKeyTail    = 0u;
    m_audioProfileMode  = 0;
    m_bleEnabled        = false;
    m_bleRetryMs        = 0u;
    m_bleScanActiveMs   = 0u;
    m_brInquiryActive   = false;
    m_lastDiagBadAcl    = 0u;
    m_ctl.ResetAll();
    g_activeStackForHfp = this;
    ResetHidState();
    OnControllerReset();
    Reset();
}

void BtStack::ResetHidState() {
    memset(&m_hidPendingTarget, 0, sizeof(m_hidPendingTarget));
    m_hidPendingConnect = false;
    m_hidPendingMs      = 0u;
    memset(m_pendingInAddr, 0, sizeof(m_pendingInAddr));
    m_pendingInCod      = 0u;
    memset(m_hidReasm, 0, sizeof(m_hidReasm));
    m_ctl.ClearLinks();
}

// Solo el enlace de audio y el intento en curso. Los mandos (HID/LE), sus
// reensamblados y los paquetes en vuelo de otros enlaces no se tocan aqui.
void BtStack::Reset() {
    m_state                    = BT_CONN_IDLE;
    m_manualConnect            = false;
    m_avdtpStage               = AVDTP_STAGE_NONE;
    memset(&m_target, 0, sizeof(m_target));
    m_aclHandle                = 0;
    memset(m_aclPeerAddr, 0, sizeof(m_aclPeerAddr));
    memset(m_aclPeerMac, 0, sizeof(m_aclPeerMac));
    m_sdpDcid                  = 0;
    m_sdpInDcid                = 0;
    m_avdtpSigDcid             = 0;
    m_avdtpMediaDcid           = 0;
    m_rfcommDcid               = 0;
    m_sdpLocalConf             = false;
    m_sdpRemoteConf            = false;
    m_sdpOpen                  = false;
    m_sdpInLocalConf           = false;
    m_sdpInRemoteConf          = false;
    m_avdtpSigLocalConf        = false;
    m_avdtpSigRemoteConf       = false;
    m_avdtpSigOpen             = false;
    m_mediaLocalConf           = false;
    m_mediaRemoteConf          = false;
    m_mediaOpen                = false;
    m_rfcommLocalConf          = false;
    m_rfcommRemoteConf         = false;
    m_rfcommOpen               = false;
    m_rfcommRequested          = false;
    m_avdtpRequested           = false;
    m_authPendingForL2cap      = false;
    m_streamActive             = false;
    m_hidDetected              = false;
    m_hidNoticeLogged          = false;
    m_hfp.Reset();
    m_remoteMediaMtu           = 672u;
    m_l2capTxErrLogCount       = 0;
    m_localSeid                = 1u;
    m_remoteSeid               = 0u;
    m_sampleRate               = 48000;
    m_bitpool                  = 32u;
    m_minBitpool               = 2u;
    m_mediaPacketUs            = 0u;
    m_jointStereo              = false;
    m_rtpSeqNum                = 0;
    m_rtpTimestamp             = 0;
    m_nextSigId                = 1u;
    m_nextAvdtpTx              = 0u;
    m_elapsedMs                = 0;
    m_aclRxLogged              = 0;
    m_aclReasmLen              = 0;
    m_aclReasmHandle           = 0;
    m_aclExpectedLen           = 0;
    m_authRetriedAfterKeyClear = false;
    m_encryptionEnabled        = false;
    m_incomingWaitAvdtp        = false;
    m_incomingAvdtpWaitMs      = 0u;
    m_bleRetryMs               = 0u;
    m_bleScanActiveMs          = 0u;
}

void BtStack::SetControllerBufferLimits(u16 maxAclDataLen, u16 totalAclPackets,
                                        HciLeAclMode leMode, u16 leDataLen, u16 lePackets) {
    m_leAclMode = leMode;
    m_maxLeAclDataLen = leDataLen > 640u ? 640u : leDataLen;
    m_maxLeAclPackets = lePackets;
    if (leMode == HCI_LE_ACL_SHARED) {
        m_maxAclDataLen = maxAclDataLen > 640u ? 640u : maxAclDataLen;
        m_maxAclPackets = totalAclPackets > 64u ? 64u : totalAclPackets;
        return;
    }
    // CSR8510 A10 anuncia 640 B x 4; usarlo completo permite 7 tramas SBC por
    // paquete A2DP (~18.7 ms), imprescindible para sostener tiempo real en 360.
    m_maxAclDataLen = maxAclDataLen == 0u ? 256u : maxAclDataLen;
    if (m_maxAclDataLen < 64u) m_maxAclDataLen = 64u;
    if (m_maxAclDataLen > 640u) m_maxAclDataLen = 640u;
    if (totalAclPackets >= 2u && totalAclPackets <= 64u) {
        m_maxAclPackets = totalAclPackets;
    } else {
        m_maxAclPackets = totalAclPackets == 1u ? 2u : 6u;
    }
}

void BtStack::OnControllerReset() {
    m_credits.ResetAll();
    m_leCredits.ResetAll();
    m_leAclHandle = 0xFFFFu;
    m_aclResetNeeded = false;
    m_creditRecoveryLogs = 0u;
}

AclCredits& BtStack::CreditsForHandle(u16 handle) {
    return m_leAclMode == HCI_LE_ACL_DEDICATED && handle == m_leAclHandle
        ? m_leCredits : m_credits;
}

void BtStack::OnAclTxDropped(u16 aclHandle, bool deliveryUncertain) {
    if (deliveryUncertain && m_leAclMode != HCI_LE_ACL_UNAVAILABLE) return;
    const u16 handle = static_cast<u16>(aclHandle & 0x0FFFu);
    CreditsForHandle(handle).OnDropped(handle);
}

int BtStack::FindLinkKeySlot(const u8 bdAddr[6]) const {
    if (!bdAddr) return -1;
    for (int i = 0; i < kMaxLinkKeys; ++i) {
        if (m_linkKeys[i].valid && memcmp(m_linkKeys[i].bdAddr, bdAddr, 6) == 0) {
            return i;
        }
    }
    return -1;
}

void BtStack::ClearStoredLinkKeyFor(const u8 bdAddr[6]) {
    int slot = FindLinkKeySlot(bdAddr);
    if (slot >= 0) {
        m_linkKeys[slot].valid = false;
        memset(m_linkKeys[slot].linkKey, 0, 16);
    }
}

int BtStack::FindSavedMetaSlot(const u8 bdAddr[6]) const {
    if (!bdAddr) return -1;
    for (int i = 0; i < kMaxLinkKeys; ++i) {
        if (m_savedMeta[i].valid && memcmp(m_savedMeta[i].bdAddr, bdAddr, 6) == 0) {
            return i;
        }
    }
    return -1;
}

void BtStack::SetSavedDeviceMeta(const u8 bdAddr[6], const char* name, u32 cod, u8 kind) {
    if (!bdAddr) return;
    int slot = FindSavedMetaSlot(bdAddr);
    if (slot < 0) {
        for (int i = 0; i < kMaxLinkKeys; ++i) {
            if (!m_savedMeta[i].valid) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) slot = kMaxLinkKeys - 1;
    m_savedMeta[slot].valid = true;
    memcpy(m_savedMeta[slot].bdAddr, bdAddr, 6);
    if (name && name[0] != '\0') {
        _snprintf(m_savedMeta[slot].name, sizeof(m_savedMeta[slot].name) - 1, "%s", name);
        m_savedMeta[slot].name[sizeof(m_savedMeta[slot].name) - 1] = '\0';
    }
    if (cod != 0u) m_savedMeta[slot].cod = cod;
    if (kind != 0u) m_savedMeta[slot].kind = kind;
}

void BtStack::ClearSavedDeviceMeta(const u8 bdAddr[6]) {
    int slot = FindSavedMetaSlot(bdAddr);
    if (slot >= 0) {
        memset(&m_savedMeta[slot], 0, sizeof(m_savedMeta[slot]));
    }
}

void BtStack::ClearAllSavedDeviceMeta() {
    memset(m_savedMeta, 0, sizeof(m_savedMeta));
}

void BtStack::RequestRemoteName(const u8 bdAddr[6]) {
    if (!m_transport.sendHciCmd || !bdAddr) return;
    u8 params[10];
    memcpy(&params[0], bdAddr, 6);
    params[6] = 0x01u; // Page Scan Rep Mode R1
    params[7] = 0x00u; // Reserved
    params[8] = 0x00u; // Clock Offset low
    params[9] = 0x00u; // Clock Offset high
    m_transport.sendHciCmd(HCI_OP_REMOTE_NAME_REQUEST, params, sizeof(params));
}

int BtStack::FindHidReasmSlot(u16 aclHandle) const {
    if (aclHandle == 0u) return -1;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (m_hidReasm[i].aclHandle == aclHandle) return i;
    }
    return -1;
}

int BtStack::AllocHidReasmSlot(u16 aclHandle) {
    int existing = FindHidReasmSlot(aclHandle);
    if (existing >= 0) {
        m_hidReasm[existing].len = 0u;
        m_hidReasm[existing].expectedLen = 0u;
        return existing;
    }
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (m_hidReasm[i].aclHandle == 0u || !BtHid_IsHandle(m_hidReasm[i].aclHandle)) {
            m_hidReasm[i].aclHandle   = aclHandle;
            m_hidReasm[i].len         = 0u;
            m_hidReasm[i].expectedLen = 0u;
            return i;
        }
    }
    return -1;
}

void BtStack::FreeHidReasmSlot(u16 aclHandle) {
    int slot = FindHidReasmSlot(aclHandle);
    if (slot >= 0) {
        memset(&m_hidReasm[slot], 0, sizeof(m_hidReasm[slot]));
    }
}

void BtStack::SetLocalBdAddr(const u8 bdAddr[6]) {
    if (bdAddr) memcpy(m_localBdAddr, bdAddr, 6);
}

void BtStack::SetStoredLinkKey(const u8 bdAddr[6], const u8 linkKey[16]) {    if (!bdAddr || !linkKey) return;
    int slot = FindLinkKeySlot(bdAddr);
    if (slot < 0) {
        for (int i = 0; i < kMaxLinkKeys; ++i) {
            if (!m_linkKeys[i].valid) {
                slot = i;
                break;
            }
        }
    }
    if (slot < 0) {
        slot = static_cast<int>(m_linkKeyCursor % static_cast<u8>(kMaxLinkKeys));
        m_linkKeyCursor = static_cast<u8>((m_linkKeyCursor + 1u) % static_cast<u8>(kMaxLinkKeys));
    }
    m_linkKeys[slot].valid = true;
    memcpy(m_linkKeys[slot].bdAddr, bdAddr, 6);
    memcpy(m_linkKeys[slot].linkKey, linkKey, 16);
}

void BtStack::ClearStoredLinkKey() {
    memset(m_linkKeys, 0, sizeof(m_linkKeys));
}

bool BtStack::ConsumeNewLinkKey(u8 outBdAddr[6], u8 outLinkKey[16]) {
    if (m_newLinkKeyTail == m_newLinkKeyHead || !outBdAddr || !outLinkKey) {
        return false;
    }
    memcpy(outBdAddr, m_newLinkKeyRing[m_newLinkKeyTail].bdAddr, 6);
    memcpy(outLinkKey, m_newLinkKeyRing[m_newLinkKeyTail].linkKey, 16);
    m_newLinkKeyTail = static_cast<u8>((m_newLinkKeyTail + 1u) % static_cast<u8>(kNewLinkKeyCap));
    return true;
}

void BtStack::SetInquiryActive(bool active) {
    m_brInquiryActive = active;
    if (active && m_bleEnabled) {
        BleLink_StopScan();
    }
}

bool BtStack::CanSendMediaPacket() const {
    if (!m_streamActive) return false;
    if (m_maxAclPackets == 1u) return m_credits.total == 0u;
    // Con mandos BT activos en Multi-ACL, reservar 2 creditos ACL para
    // senalizacion L2CAP y vibracion/LED HID (evita inanicion o over-send).
    const u16 reserve = ((BtHid_GetDeviceCount() > 0u || m_hidPendingConnect) &&
                         m_maxAclPackets >= 4u) ? 2u : 1u;
    return (m_credits.total + reserve < m_maxAclPackets) &&
           m_credits.total < A2dpInFlightPolicy::MaxPackets(m_mediaPacketUs);
}

// Con musica en marcha, un paquete aplazable solo sale si despues sigue cabiendo uno
// de audio con su reserva.
bool BtStack::HasSpareAclCredit() const {
    return !m_streamActive || m_credits.total + 3u < m_maxAclPackets;
}

void BtStack::BindTransport(const BtStackTransport& transport) {
    m_transport = transport;
    g_activeStackForHfp = this;
    BtHfpCallbacks hfpCb;
    hfpCb.sendHciCmd      = transport.sendHciCmd;
    hfpCb.sendRfcommL2cap = HfpSendRfcommBridge;
    m_hfp.BindCallbacks(hfpCb);

    BtHidTransport hidTr;
    hidTr.sendL2capData      = HidSendL2capDataBridge;
    hidTr.sendL2capConnReq   = HidSendL2capConnReqBridge;
    hidTr.sendL2capConnRsp   = HidSendL2capConnRspBridge;
    hidTr.sendL2capConfigReq = HidSendL2capConfigReqBridge;
    hidTr.sendL2capConfigRsp = HidSendL2capConfigRspBridge;
    hidTr.disconnectAcl      = HidDisconnectAclBridge;
    hidTr.requestAuth        = HidRequestAuthBridge;
    hidTr.hasSpareCredit     = SpareCreditBridge;
    BtHid_BindTransport(hidTr);
    BleLink_SetTransport(transport.sendHciCmd, transport.sendHciCmdWait);
    BleHogp_SetTransport(transport.sendHciCmd, BleSendL2capBridge, transport.sendHciCmdWait);
    if (m_bleEnabled && !m_streamActive && !m_brInquiryActive && !IsAudioBusy()) {
        BleLink_StartScan();
    }
}

void BtStack::SetAudioQuality(u8 quality) {
    m_audioQuality = (quality != 0u) ? 1u : 0u;
}

void BtStack::SetBleEnabled(bool enabled) {
    m_bleEnabled = enabled;
    m_bleRetryMs = 0;
    if (!enabled) {
        BleLink_StopScan();
        if (BleHogp_IsConnected() || BleHogp_IsConnecting()) {
            BleHogp_RequestDisconnect();
        }
        m_ctl.Finish(m_ctl.FindCancel(0, true));
        return;
    }
    BleLink_SetTransport(m_transport.sendHciCmd, m_transport.sendHciCmdWait);
    BleHogp_SetTransport(m_transport.sendHciCmd, BleSendL2capBridge, m_transport.sendHciCmdWait);
    if (!m_streamActive && !m_brInquiryActive && !IsAudioBusy()) {
        BleLink_StartScan();
    }
}

bool BtStack::SendRfcommL2capPayload(const u8* payload, u16 len) {
    if (m_rfcommDcid == 0u || !payload || len == 0u) {
        return false;
    }
    return SendL2capData(m_rfcommDcid, payload, len);
}

void BtStack::SetAudioProfileMode(int mode) {
    int normalized = (mode == 1) ? 1 : 0;
    if (m_audioProfileMode == normalized) {
        return;
    }
    m_audioProfileMode = normalized;
    LogInfo("[BT-AUDIO] Modo de perfil cambiado a: %s",
            (m_audioProfileMode == 1) ? "HFP/SCO Voz + Mic (8 kHz)" : "A2DP Estereo (48 kHz)");

    if (m_aclHandle == 0u) {
        return;
    }

    if (m_audioProfileMode == 1) {
        // Suspender A2DP suavemente y abrir HFP/RFCOMM + SCO
        if (m_streamActive && m_remoteSeid != 0u && m_avdtpSigDcid != 0u) {
            u8 acpSeidParam = static_cast<u8>((m_remoteSeid & 0x3Fu) << 2);
            SendAvdtpCommand(AVDTP_SIG_SUSPEND, &acpSeidParam, 1u);
            m_streamActive = false;
            m_avdtpStage   = AVDTP_STAGE_SUSPENDED;
        }
        m_hfp.Begin(m_aclHandle, m_target.bdAddr);
        if (m_rfcommOpen && m_rfcommDcid != 0u) {
            m_hfp.OnL2capReady();
        } else if (!m_rfcommRequested) {
            m_rfcommRequested = true;
            SendL2capConnReq(L2CAP_PSM_RFCOMM, L2CAP_SCID_RFCOMM);
        }
    } else {
        // Cerrar SCO y reanudar A2DP
        m_hfp.DisconnectSco();
        m_hfp.Reset();
        if (m_avdtpMediaDcid != 0u && m_remoteSeid != 0u && !m_streamActive) {
            m_avdtpStage = AVDTP_STAGE_WAIT_START;
            u8 acpSeidParam = static_cast<u8>((m_remoteSeid & 0x3Fu) << 2);
            SendAvdtpCommand(AVDTP_SIG_START, &acpSeidParam, 1u);
        }
    }
}

bool BtStack::BeginConnection(const BtDiscoveredDevice& dev, bool manual) {
    if (!m_transport.sendHciCmd) {
        return false;
    }

#ifdef _XBOX
    __try {
#endif
        // Guard anti HCI_Create_Connection duplicado: si el MAC destino ya
        // tiene ACL/AVDTP activo (o HID conectado/pendiente) jamas se llama a
        // CancelOrDisconnect()/Reset(); el stream en curso sigue intacto.
        const bool sameActiveAcl =
            (m_aclHandle != 0u && memcmp(m_aclPeerAddr, dev.bdAddr, 6) == 0);
        const bool samePendingAcl =
            (m_state == BT_CONN_ACL_PENDING && memcmp(m_target.bdAddr, dev.bdAddr, 6) == 0);
        const bool samePendingHid =
            (m_hidPendingConnect && memcmp(m_hidPendingTarget.bdAddr, dev.bdAddr, 6) == 0);
        const bool hidConnected = BtHid_IsMacConnected(dev.macStr);
        if (A2dpDuplicateConnectPolicy::ShouldBlock(sameActiveAcl, samePendingAcl,
                                                    samePendingHid, hidConnected)) {
            LogInfo("[BT-ACL] MAC [%s] ya tiene enlace ACL/AVDTP/HID activo; "
                    "HCI_Create_Connection bloqueado sin tocar el stream.",
                    dev.macStr);
            return false;
        }
        // Lo que el usuario desconecto no vuelve solo; Conectar si lo levanta.
        if (manual) {
            m_ctl.NoteAttempt(dev.bdAddr);
        } else if (m_ctl.IsHeld(dev.bdAddr) || !m_ctl.CanConnect(dev.bdAddr)) {
            return false;
        }

        // Conexion BLE explicita desde Manager o dispositivo detectado por BLE (#46/#52):
        // no enviar HCI_Create_Connection BR/EDR a mandos BLE-only (Xbox Series X|S).
        if (m_bleEnabled && !dev.isAudioDevice) {
            bool useBle = dev.isBle;
            u8 bleAddrType = dev.bleAddrType;
            bool bleSteam = NameHasAsciiNoCase(dev.name, "steam");
            // Emparejado por BLE pero callado ahora: el adaptador espera su anuncio (el
            // boton del mando). Una llamada BR/EDR a un mando solo BLE nunca responde.
            if (!useBle && BleHogp_FindBondType(dev.bdAddr, bleAddrType)) useBle = true;
            const int bleCount = BleLink_GetFoundCount();
            for (int bi = 0; bi < bleCount; ++bi) {
                const BleAdvInfo* a = BleLink_GetFound(bi);
                if (a && memcmp(a->addr, dev.bdAddr, 6) == 0) {
                    useBle = true;
                    bleAddrType = a->addrType;
                    if (a->hasName && NameHasAsciiNoCase(a->name, "steam")) bleSteam = true;
                    break;
                }
            }
            if (useBle) {
                if (BleHogp_IsConnecting() || BleHogp_IsConnected()) {
                    LogInfo("[BLE-HOGP] Ya hay una conexion LE activa/en curso; se omite nuevo enlace.");
                    return false;
                }
                if (BleLink_IsScanning()) BleLink_StopScan();
                LogInfo("[BLE-HOGP] Conectando dispositivo BLE %s [%s] (addrType=%u)...",
                        dev.name, dev.macStr, static_cast<unsigned>(bleAddrType));
                return BleHogp_StartConnect(dev.bdAddr, bleAddrType, bleSteam, dev.name);
            }
        }

        // Detener escaneo BLE ANTES de cualquier HCI_Create_Connection BR/EDR
        // (HID o A2DP): en Realtek/Broadcom un scan LE activo colisiona con el
        // paging BR/EDR y provoca Command Disallowed o timeout de 20 s (#52).
        if (m_bleEnabled && BleLink_IsScanning()) {
            BleLink_StopScan();
        }

        if (IsPeripheralClassOfDevice(dev.classOfDevice) || IsControllerNameHint(dev.name)) {
            if (!BtHid_HasFreeSlot()) {
                LogError("[BT-HID] Limite de mandos Bluetooth alcanzado [%s].", dev.macStr);
                if (manual) {
                    ShowConsoleNotification(LT(LT_BT_LIMIT));
                }
                return false;
            }
            if (m_hidPendingConnect) {
                LogInfo("[BT-HID] Conexion HID saliente ya en curso; espera un momento.");
                return false;
            }

            m_hidPendingTarget  = dev;
            m_hidPendingConnect = true;
            m_hidPendingMs      = 0u;

            u8 params[13];
            memcpy(&params[0], dev.bdAddr, 6);
            u16 pktTypesLe = BT_LE16(0xCC18u);
            memcpy(&params[6], &pktTypesLe, 2);
            params[8] = (dev.pageScanRepMode <= 0x02u) ? dev.pageScanRepMode : 0x01u;
            params[9] = 0x00u;
            u16 clkLe = BT_LE16(dev.clockOffset & 0x7FFFu);
            memcpy(&params[10], &clkLe, 2);
            params[12] = 0x01u;

            LogInfo("[BT-HID] Iniciando conexion con mando %s [%s] (Multi-ACL, sin cortar audio)...",
                    dev.name, dev.macStr);

            // Reintentar el comando: bajo carga (audio + varios mandos) el EP0
            // puede agotar el timeout y se perdia la conexion del 3er/4o mando.
            bool sent = false;
            for (int attempt = 0; attempt < 3 && !sent; ++attempt) {
                sent = m_transport.sendHciCmd(HCI_OP_CREATE_CONNECTION, params, sizeof(params));
            }
            if (!sent) {
                m_hidPendingConnect = false;
                LogError("[BT-HID] Fallo enviando HCI_Create_Connection para [%s].", dev.macStr);
                if (manual) {
                    ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
                }
                return false;
            }
            return true;
        }

        if (m_hidPendingConnect) {
            LogInfo("[BT-ACL] Page HID en curso; posponiendo conexion con [%s] para evitar colision.", dev.macStr);
            return false;
        }
        // Tras un fallo puede quedar el ACL abierto: Reset() olvidaria su handle y el
        // enlace seguiria vivo en el adaptador sin que nadie lo cierre.
        if ((m_state != BT_CONN_IDLE && m_state != BT_CONN_FAILED) || m_aclHandle != 0u) {
            CancelOrDisconnect();
        }

        Reset();
        m_manualConnect = manual;
        m_target    = dev;
        m_state     = BT_CONN_ACL_PENDING;
        m_elapsedMs = 0;

        // HCI_Create_Connection (0x0405): 13 bytes en Little-Endian explícito
        u8 params[13];
        memcpy(&params[0], dev.bdAddr, 6);
        u16 pktTypesLe = BT_LE16(0xCC18u);
        memcpy(&params[6], &pktTypesLe, 2);
        params[8] = (dev.pageScanRepMode <= 0x02u) ? dev.pageScanRepMode : 0x01u;
        params[9] = 0x00u;
        u16 clkLe = BT_LE16(dev.clockOffset & 0x7FFFu);
        memcpy(&params[10], &clkLe, 2);
        params[12] = 0x01u;

        LogInfo("[BT-ACL] Iniciando conexion con %s [%s] (HCI_Create_Connection 0x0405)...",
                m_target.name, m_target.macStr);

        bool sent = false;
        for (int attempt = 0; attempt < 3 && !sent; ++attempt) {
            sent = m_transport.sendHciCmd(HCI_OP_CREATE_CONNECTION, params, sizeof(params));
        }
        if (!sent) {
            LogError("[BT-ACL] Fallo enviando HCI_Create_Connection para [%s].", m_target.macStr);
            m_state = BT_CONN_FAILED;
            if (m_manualConnect) {
                ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
            }
            return false;
        }
        return true;
#ifdef _XBOX
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_state = BT_CONN_FAILED;
        return false;
    }
#endif
}

void BtStack::CancelOrDisconnect() {
    if (!m_transport.sendHciCmd) {
        Reset();
        return;
    }
#ifdef _XBOX
    __try {
#endif
        if (m_aclHandle != 0) {
            CtlClose(m_aclHandle, m_aclPeerAddr, false);
        } else if (m_state == BT_CONN_ACL_PENDING) {
            // Sin cancelarlo, el auricular se conectaba despues de haberlo desconectado.
            CtlClose(0u, m_target.bdAddr, false);
        }
        Reset();
#ifdef _XBOX
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Reset();
    }
#endif
}

void BtStack::StopStreamOnError(const char* reason) {
    m_streamActive = false;
    m_avdtpStage   = AVDTP_STAGE_NONE;
    m_state        = BT_CONN_FAILED;
    // No reutilizar un ACL cuyo canal AVDTP/USB ya fallo. Cerrarlo permite que
    // la reconexion automatica cree una sesion limpia en lugar de quedar muda.
    if (m_aclHandle != 0u) {
        DisconnectAclHandle(m_aclHandle);
    }
    LogError("[BT-A2DP] Stream detenido por error: %s", reason ? reason : "error USB");
}

bool BtStack::DisconnectAclHandle(u16 aclHandle) {
    if (!m_transport.sendHciCmd || aclHandle == 0u) {
        return false;
    }
    u8 addr[6];
    memset(addr, 0, sizeof(addr));
    if (aclHandle == m_aclHandle) memcpy(addr, m_aclPeerAddr, 6);
    else BtHid_GetAddrByHandle(aclHandle, addr);
    CtlClose(aclHandle, addr, false);
    return true;
}

bool BtStack::RequestAuthOnHandle(u16 aclHandle) {
    if (!m_transport.sendHciCmd || aclHandle == 0u) {
        return false;
    }
    u8 params[2];
    u16 hLe = BT_LE16(aclHandle);
    memcpy(&params[0], &hLe, 2);
    return m_transport.sendHciCmd(HCI_OP_AUTH_REQUESTED, params, sizeof(params));
}

void BtStack::PromoteActiveAclToHid(u16 aclHandle, const u8* firstSigData, u16 firstSigLen) {
    if (aclHandle == 0u || !BtHid_HasFreeSlot()) return;
    u8 peerAddr[6];
    char peerMac[18];
    char peerName[64];
    memcpy(peerAddr, m_aclPeerAddr, 6);
    memcpy(peerMac, m_aclPeerMac, sizeof(peerMac));
    memcpy(peerName, m_target.name, sizeof(peerName));
    u32 peerCod = m_target.classOfDevice;

    const int mIdx = FindSavedMetaSlot(peerAddr);
    if (mIdx >= 0) {
        if (peerName[0] == '\0' && m_savedMeta[mIdx].name[0] != '\0') {
            _snprintf(peerName, sizeof(peerName) - 1, "%s", m_savedMeta[mIdx].name);
            peerName[sizeof(peerName) - 1] = '\0';
        }
        if (peerCod == 0u && m_savedMeta[mIdx].cod != 0u) {
            peerCod = m_savedMeta[mIdx].cod;
        }
    }

    LogInfo("[BT-HID] Promoviendo ACL entrante h=0x%04X [%s] a HIDP.",
            static_cast<unsigned>(aclHandle), peerMac);

    Reset();
    // Marca HID: el rechazo de A2DP posterior es esperado y NO debe marcar
    // la conexion como fallida ni abrir AVDTP tras el pairing.
    m_hidDetected = true;
    AllocHidReasmSlot(aclHandle);
    BtHid_OnAclConnected(aclHandle, peerAddr, peerMac, peerName,
                         peerCod ? peerCod : 0x002508u, false);
    if (peerName[0] == '\0') {
        RequestRemoteName(peerAddr);
    }
    if (firstSigData && firstSigLen > 0u) {
        BtHid_OnL2capSignaling(aclHandle, firstSigData, firstSigLen);
    }
}

bool BtStack::SendL2capDataOnHandle(u16 aclHandle, u16 remoteCid, const u8* payload, u16 payloadLen) {
    if (!m_transport.sendAclData || aclHandle == 0u || remoteCid == 0u ||
        sizeof(L2capHeader) + payloadLen > 768u) {
        return false;
    }
    const u16 handle = static_cast<u16>(aclHandle & 0x0FFFu);
    AclCredits& credits = CreditsForHandle(handle);
    const bool dedicated = &credits == &m_leCredits;
    const bool strict = dedicated || m_leAclMode == HCI_LE_ACL_SHARED;
    const u16 maxChunk = dedicated ? m_maxLeAclDataLen : m_maxAclDataLen;
    const u16 maxPackets = dedicated ? m_maxLeAclPackets : m_maxAclPackets;
    if (maxChunk == 0u || maxPackets == 0u) return false;

    // Comprobar todos los fragmentos del PDU antes de ocupar creditos del pool.
    const u16 pduLen = static_cast<u16>(sizeof(L2capHeader) + payloadLen);
    const u16 fragsNeeded = static_cast<u16>((pduLen + maxChunk - 1u) / maxChunk);
    const u16 reserve = strict ? 0u : 1u;
    if (credits.total + fragsNeeded + reserve > maxPackets) return false;
    if (strict && credits.Find(handle) < 0 && credits.FindFree() == AclCredits::kMaxLinks) {
        return false;
    }

    u8 pdu[768];
    L2capHeader* l2 = reinterpret_cast<L2capHeader*>(pdu);
    l2->lenLe = BT_LE16(payloadLen);
    l2->cidLe = BT_LE16(remoteCid);
    if (payloadLen > 0u && payload != NULL) {
        memcpy(pdu + sizeof(L2capHeader), payload, payloadLen);
    }

    u16 offset = 0;
    bool first = true;
    while (offset < pduLen) {
        u16 chunkLen = static_cast<u16>(pduLen - offset);
        if (chunkLen > maxChunk) {
            chunkLen = maxChunk;
        }

        u8 pkt[772];
        HciAclHeader* acl = reinterpret_cast<HciAclHeader*>(pkt);
        // PB = 0b10 (0x2000 First auto-flushable) o 0b01 (0x1000 Continuing fragment).
        // En canales LE fijos (ATT/LE signaling/SMP) el primer fragmento del
        // host debe usar 0b00; 0b10 no es valido en enlaces LE.
        const bool leChannel = handle == m_leAclHandle || (remoteCid >= 0x0004u && remoteCid <= 0x0006u);
        const u16 pbBits = first ? (leChannel ? 0x0000u : 0x2000u) : 0x1000u;
        acl->handleFlagsLe = BT_LE16(static_cast<u16>((aclHandle & 0x0FFFu) | pbBits));
        acl->dataLenLe     = BT_LE16(chunkLen);
        memcpy(pkt + sizeof(HciAclHeader), pdu + offset, chunkLen);

        const u16 totalBytes = static_cast<u16>(sizeof(HciAclHeader) + chunkLen);
        if (!m_transport.sendAclData(pkt, totalBytes)) {
            if (m_l2capTxErrLogCount < 5u) {
                ++m_l2capTxErrLogCount;
                LogError("[BT-L2CAP] Error enviando L2CAP cid=0x%04X off=%u len=%u en handle=0x%04X.",
                         static_cast<unsigned>(remoteCid),
                         static_cast<unsigned>(offset),
                         static_cast<unsigned>(totalBytes),
                         static_cast<unsigned>(aclHandle));
            }
            return false;
        }
        m_l2capTxErrLogCount = 0;
        credits.OnSent(handle);
        offset = static_cast<u16>(offset + chunkLen);
        first = false;
    }
    return true;
}

bool BtStack::SendL2capData(u16 remoteCid, const u8* payload, u16 payloadLen) {
    return SendL2capDataOnHandle(m_aclHandle, remoteCid, payload, payloadLen);
}

bool BtStack::SendL2capSignalOnHandle(u16 aclHandle, u8 code, u8 sigId, const u8* payload, u16 payloadLen) {
    if (payloadLen > 64u) {
        return false;
    }
    u8 sigBuf[72];
    L2capSigHeader* sig = reinterpret_cast<L2capSigHeader*>(sigBuf);
    sig->code  = code;
    sig->id    = sigId;
    sig->lenLe = BT_LE16(payloadLen);
    if (payloadLen > 0u && payload != NULL) {
        memcpy(sigBuf + sizeof(L2capSigHeader), payload, payloadLen);
    }
    return SendL2capDataOnHandle(aclHandle, L2CAP_CID_SIGNALING, sigBuf,
                                 static_cast<u16>(sizeof(L2capSigHeader) + payloadLen));
}

bool BtStack::SendL2capSignal(u8 code, u8 sigId, const u8* payload, u16 payloadLen) {
    return SendL2capSignalOnHandle(m_aclHandle, code, sigId, payload, payloadLen);
}

bool BtStack::SendL2capConnReqOnHandle(u16 aclHandle, u16 psm, u16 scid) {
    L2capConnReq req;
    req.psmLe  = BT_LE16(psm);
    req.scidLe = BT_LE16(scid);
    u8 sid = m_nextSigId++;
    if (m_nextSigId == 0u) m_nextSigId = 1u;
    LogInfo("[BT-L2CAP] Solicitando canal h=0x%04X PSM=0x%04X (SCID=0x%04X)...",
            static_cast<unsigned>(aclHandle), static_cast<unsigned>(psm), static_cast<unsigned>(scid));
    return SendL2capSignalOnHandle(aclHandle, L2CAP_SIG_CONN_REQ, sid,
                                   reinterpret_cast<const u8*>(&req), sizeof(req));
}

bool BtStack::SendL2capConnReq(u16 psm, u16 scid) {
    return SendL2capConnReqOnHandle(m_aclHandle, psm, scid);
}

bool BtStack::SendL2capConnRspOnHandle(u16 aclHandle, u8 sigId, u16 dcid, u16 scid, u16 result, u16 status) {
    L2capConnRsp rsp;
    rsp.dcidLe   = BT_LE16(dcid);
    rsp.scidLe   = BT_LE16(scid);
    rsp.resultLe = BT_LE16(result);
    rsp.statusLe = BT_LE16(status);
    return SendL2capSignalOnHandle(aclHandle, L2CAP_SIG_CONN_RSP, sigId,
                                   reinterpret_cast<const u8*>(&rsp), sizeof(rsp));
}

bool BtStack::SendL2capConnRsp(u8 sigId, u16 dcid, u16 scid, u16 result, u16 status) {
    return SendL2capConnRspOnHandle(m_aclHandle, sigId, dcid, scid, result, status);
}

bool BtStack::SendL2capConfigReqOnHandle(u16 aclHandle, u16 dcid, bool includeMtu) {
    u8 sid = m_nextSigId++;
    if (m_nextSigId == 0u) m_nextSigId = 1u;

    if (includeMtu) {
        u8 buf[8];
        L2capConfigReq* req = reinterpret_cast<L2capConfigReq*>(buf);
        req->dcidLe  = BT_LE16(dcid);
        req->flagsLe = BT_LE16(0u);
        buf[4] = 0x01u; // MTU Option
        buf[5] = 0x02u;
        buf[6] = 0xA0u; // 672 bytes LE
        buf[7] = 0x02u;
        return SendL2capSignalOnHandle(aclHandle, L2CAP_SIG_CONF_REQ, sid, buf, sizeof(buf));
    } else {
        L2capConfigReq req;
        req.dcidLe  = BT_LE16(dcid);
        req.flagsLe = BT_LE16(0u);
        return SendL2capSignalOnHandle(aclHandle, L2CAP_SIG_CONF_REQ, sid,
                                       reinterpret_cast<const u8*>(&req), sizeof(req));
    }
}

bool BtStack::SendL2capConfigReq(u16 dcid, bool includeMtu) {
    return SendL2capConfigReqOnHandle(m_aclHandle, dcid, includeMtu);
}

bool BtStack::SendL2capConfigRspOnHandle(u16 aclHandle, u8 sigId, u16 remoteCid) {
    L2capConfigRsp rsp;
    rsp.scidLe   = BT_LE16(remoteCid);
    rsp.flagsLe  = BT_LE16(0u);
    rsp.resultLe = BT_LE16(0u);
    return SendL2capSignalOnHandle(aclHandle, L2CAP_SIG_CONF_RSP, sigId,
                                   reinterpret_cast<const u8*>(&rsp), sizeof(rsp));
}

bool BtStack::SendL2capConfigRsp(u8 sigId, u16 remoteCid) {
    return SendL2capConfigRspOnHandle(m_aclHandle, sigId, remoteCid);
}

bool BtStack::SendAvdtpCommand(u8 sigId, const u8* params, u16 paramsLen) {
    if (m_avdtpSigDcid == 0 || paramsLen > 48u) {
        return false;
    }
    u8 pkt[52];
    u8 tx = static_cast<u8>(m_nextAvdtpTx++ & 0x0Fu);
    // Single packet (0b00 << 2), Command (0b00)
    pkt[0] = static_cast<u8>((tx << 4) | AVDTP_MSG_COMMAND);
    pkt[1] = static_cast<u8>(sigId & 0x3Fu);
    if (paramsLen > 0 && params != NULL) {
        memcpy(&pkt[2], params, paramsLen);
    }
    return SendL2capData(m_avdtpSigDcid, pkt, static_cast<u16>(2u + paramsLen));
}

bool BtStack::SendAvdtpResponse(u8 txLabel, u8 msgType, u8 sigId, const u8* params, u16 paramsLen) {
    if (m_avdtpSigDcid == 0 || paramsLen > 48u) {
        return false;
    }
    u8 pkt[52];
    pkt[0] = static_cast<u8>(((txLabel & 0x0Fu) << 4) | (msgType & 0x03u));
    pkt[1] = static_cast<u8>(sigId & 0x3Fu);
    if (paramsLen > 0 && params != NULL) {
        memcpy(&pkt[2], params, paramsLen);
    }
    return SendL2capData(m_avdtpSigDcid, pkt, static_cast<u16>(2u + paramsLen));
}

void BtStack::CheckChannelsReady() {
    if (m_sdpLocalConf && m_sdpRemoteConf && !m_sdpOpen) {
        m_sdpOpen = true;
        LogInfo("[BT-L2CAP] L2CAP SDP OK (PSM=0x0001 | dcid=0x%04X).",
                static_cast<unsigned>(m_sdpDcid));
        if (!m_avdtpRequested && !m_hidDetected) {
            m_avdtpRequested = true;
            m_state = BT_CONN_L2CAP_AVDTP_OPENING;
            SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
        }
    }

    if (m_avdtpSigLocalConf && m_avdtpSigRemoteConf && !m_avdtpSigOpen) {
        m_avdtpSigOpen = true;
        m_state        = BT_CONN_AVDTP_SIGNALING;
        m_avdtpStage   = AVDTP_STAGE_WAIT_DISCOVER;
        m_elapsedMs    = 0;
        LogInfo("[BT-L2CAP] L2CAP AVDTP OK (PSM=0x0019 | dcid=0x%04X) -> iniciando AVDTP Discover...",
                static_cast<unsigned>(m_avdtpSigDcid));
        SendAvdtpCommand(AVDTP_SIG_DISCOVER, NULL, 0);
    }

    if (m_mediaLocalConf && m_mediaRemoteConf && !m_mediaOpen) {
        m_mediaOpen  = true;
        m_avdtpStage = AVDTP_STAGE_WAIT_START;
        m_elapsedMs  = 0;
        LogInfo("[BT-AVDTP] Canal L2CAP Media OK (dcid=0x%04X) -> enviando AVDTP Start (0x07)...",
                static_cast<unsigned>(m_avdtpMediaDcid));
        u8 acpSeidParam = static_cast<u8>((m_remoteSeid & 0x3Fu) << 2);
        SendAvdtpCommand(AVDTP_SIG_START, &acpSeidParam, 1);
    }

    if (m_rfcommLocalConf && m_rfcommRemoteConf && !m_rfcommOpen) {
        m_rfcommOpen = true;
        LogInfo("[BT-L2CAP] L2CAP RFCOMM OK (PSM=0x0003 | dcid=0x%04X).",
                static_cast<unsigned>(m_rfcommDcid));
        m_hfp.OnL2capReady();
    }
}

// Cuenta de paquetes por enlace. Va antes que nadie consuma el evento: el modulo LE
// se queda con las desconexiones de sus enlaces.
void BtStack::AccountLinkEvent(const u8* evt, u16 len) {
    const u8 code = evt[0];
    if (code == HCI_EVT_DISCONN_COMPLETE && len >= 6u && evt[2] == 0x00u) {
        const u16 handle = static_cast<u16>(BT_READ_LE16(&evt[3]) & 0x0FFFu);
        CreditsForHandle(handle).LinkClosed(handle);
        if (handle == m_leAclHandle) m_leAclHandle = 0xFFFFu;
    } else if (code == HCI_EVT_CONN_COMPLETE && len >= 5u && evt[2] == 0x00u) {
        m_credits.LinkOpened(static_cast<u16>(BT_READ_LE16(&evt[3]) & 0x0FFFu));
    } else if (code == 0x3Eu && len >= 21u && evt[3] == 0x00u &&
               (evt[2] == 0x01u || (evt[2] == 0x0Au && len >= 33u))) {
        m_leAclHandle = static_cast<u16>(BT_READ_LE16(&evt[4]) & 0x0FFFu);
        CreditsForHandle(m_leAclHandle).LinkOpened(m_leAclHandle);
    } else if (code == HCI_EVT_NUM_COMPLETED_PACKETS && len >= 3u) {
        // En el cable van por pares: handle, cuenta, handle, cuenta... (igual que
        // hci_comp_pkts_info en Linux y btstack), no como dos arrays separados.
        const u8 numHandles = evt[2];
        for (u16 i = 0u; i < numHandles; ++i) {
            const u16 off = static_cast<u16>(3u + i * 4u);
            if (static_cast<u16>(off + 4u) > len) break;
            const u16 handle = static_cast<u16>(BT_READ_LE16(&evt[off]) & 0x0FFFu);
            CreditsForHandle(handle).OnCompleted(handle, BT_READ_LE16(&evt[off + 2u]));
        }
    }
}

void BtStack::OnHciEvent(const u8* evt, u16 len) {
    if (!evt || len < 2 || !m_transport.sendHciCmd) {
        return;
    }
    AccountLinkEvent(evt, len);

#ifdef _XBOX
    __try {
#endif
        const u8 code = evt[0];
        if (CtlOnEvent(evt, len)) return;

        // BLE HOGP: consumir primero los eventos de la conexion LE propia
        // (connection complete, encryption change, disconnection...).
        if (m_bleEnabled && BleHogp_OnHciEvent(evt, len)) {
            return;
        }

        // BLE experimental: los eventos LE Meta no se mezclan con BR/EDR.
        if (m_bleEnabled && code == 0x3Eu) {
            BleLink_OnHciEvent(evt, len);
            // Un mando que el usuario desconecto y sigue anunciandose no se toca hasta que
            // calle y vuelva. Sigue en la lista: se puede buscar y elegir a mano.
            for (int i = 0; i < BleLink_GetFoundCount(); ++i) {
                if (BleLink_TakeHeard(i)) m_ctl.AllowAdvert(BleLink_GetFound(i)->addr);
            }
            const bool radioBusy = m_brInquiryActive || m_streamActive ||
                                   m_hfp.IsScoConnected() || IsAudioBusy() || m_hidPendingConnect;
            TryBleConnectXbox(radioBusy, m_ctl);
            return;
        }

        // Command Status (0x0F): detectar rechazo inmediato de HCI_Create_Connection
        // (p. ej. 0x0B Already Exists / 0x0C Command Disallowed) sin quedar colgado
        // 20 s en BT_CONN_ACL_PENDING (#52).
        if (code == HCI_EVT_CMD_STATUS && len >= 6u) {
            const u8 status = evt[2];
            const u16 opcode = BT_READ_LE16(&evt[4]);
            if (opcode == HCI_OP_CREATE_CONNECTION && status != 0x00u) {
                if (m_hidPendingConnect) {
                    LogError("[BT-HID] HCI_Create_Connection rechazado status=0x%02X [%s].",
                             static_cast<unsigned>(status), m_hidPendingTarget.macStr);
                    m_hidPendingConnect = false;
                    m_hidPendingMs = 0u;
                } else if (m_state == BT_CONN_ACL_PENDING) {
                    LogError("[BT-ACL] HCI_Create_Connection rechazado status=0x%02X [%s].",
                             static_cast<unsigned>(status), m_target.macStr);
                    m_state = BT_CONN_FAILED;
                    if (m_manualConnect) {
                        ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
                    }
                }
            }
            return;
        }

        if (code == HCI_EVT_LINK_KEY_REQ && len >= 8) {
            m_elapsedMs = 0;
            const int lkSlot = FindLinkKeySlot(&evt[2]);
            if (lkSlot >= 0) {
                u8 reply[22];
                memcpy(&reply[0], &evt[2], 6);
                memcpy(&reply[6], m_linkKeys[lkSlot].linkKey, 16);
                LogInfo("[BT-SSP] Link_Key_Request -> enviando clave de sesion (slot=%d).", lkSlot);
                m_transport.sendHciCmd(HCI_OP_LINK_KEY_REQ_REPLY, reply, sizeof(reply));
            } else {
                LogInfo("[BT-SSP] Link_Key_Request -> Negative Reply (sin clave guardada; permite SSP entrante).");
                m_transport.sendHciCmd(HCI_OP_LINK_KEY_REQ_NEG_REPLY, &evt[2], 6);
            }
        } else if (code == HCI_EVT_PIN_CODE_REQ && len >= 8) {
            m_elapsedMs = 0;
            const u8* remote = &evt[2];
            bool wii = IsNintendoOui(remote);
            if (!wii) {
                if (m_hidPendingConnect &&
                    memcmp(remote, m_hidPendingTarget.bdAddr, 6) == 0) {
                    wii = NameContainsNoCase(m_hidPendingTarget.name, "RVL-CNT-01") ||
                          NameContainsNoCase(m_hidPendingTarget.name, "Wii Remote") ||
                          NameContainsNoCase(m_hidPendingTarget.name, "Wiimote");
                }
            }
            if (!wii) {
                wii = NameContainsNoCase(m_target.name, "RVL-CNT-01") ||
                      NameContainsNoCase(m_target.name, "Wii Remote") ||
                      NameContainsNoCase(m_target.name, "Wiimote");
            }
            const int sm = FindSavedMetaSlot(remote);
            if (!wii && sm >= 0) {
                wii = NameContainsNoCase(m_savedMeta[sm].name, "RVL-CNT-01") ||
                      NameContainsNoCase(m_savedMeta[sm].name, "Wii Remote") ||
                      NameContainsNoCase(m_savedMeta[sm].name, "Wiimote");
            }

            u8 reply[23];
            memset(reply, 0, sizeof(reply));
            memcpy(&reply[0], remote, 6);
            bool localZero = true;
            for (int i = 0; i < 6; ++i) {
                if (m_localBdAddr[i] != 0u) { localZero = false; break; }
            }
            if (wii && !localZero) {
                // El Wii Remote usa como PIN la direccion BD del adaptador
                // local (6 bytes), no "0000".
                reply[6] = 6u;
                memcpy(&reply[7], m_localBdAddr, 6);
                LogInfo("[BT-SSP] PIN_Code_Request Wii Remote -> PIN = BD_ADDR local.");
            } else {
                reply[6]  = 4u;
                reply[7]  = '0';
                reply[8]  = '0';
                reply[9]  = '0';
                reply[10] = '0';
                LogInfo("[BT-SSP] PIN_Code_Request -> respondiendo '0000'.");
            }
            m_transport.sendHciCmd(HCI_OP_PIN_CODE_REQ_REPLY, reply, sizeof(reply));
        } else if (code == HCI_EVT_IO_CAP_REQ && len >= 8) {
            m_elapsedMs = 0;
            u8 reply[9];
            memcpy(&reply[0], &evt[2], 6);
            reply[6] = 0x03u; // NoInputNoOutput (Just Works)
            reply[7] = 0x00u; // OOB not present
            reply[8] = 0x04u; // MITM Not Required - General Bonding (mantiene reconexion entrante)
            LogInfo("[BT-SSP] IO_Capability_Request -> NoInputNoOutput (General Bonding).");
            m_transport.sendHciCmd(HCI_OP_IO_CAP_REQ_REPLY, reply, sizeof(reply));
        } else if (code == HCI_EVT_USER_CONF_REQ && len >= 8) {
            m_elapsedMs = 0;
            LogInfo("[BT-SSP] User_Confirmation_Request -> aceptando.");
            m_transport.sendHciCmd(HCI_OP_USER_CONF_REQ_REPLY, &evt[2], 6);
        } else if (code == HCI_EVT_REMOTE_NAME_REQ_COMPLETE && len >= 10u) {
            if (evt[2] == 0x00u) {
                char safeName[64];
                u16 n = 0u;
                while (n < 63u && (9u + n) < len && evt[9u + n] != 0u) {
                    safeName[n] = static_cast<char>(evt[9u + n]);
                    ++n;
                }
                safeName[n] = '\0';
                if (safeName[0] != '\0') {
                    BtHid_OnRemoteName(&evt[3], safeName);
                }
            }
        } else if (code == HCI_EVT_SIMPLE_PAIRING_COMPLETE && len >= 9) {
            m_elapsedMs = 0;
            LogInfo("[BT-SSP] Simple Pairing Complete status=0x%02X.", static_cast<unsigned>(evt[2]));
            BtHid_OnSimplePairingComplete(&evt[3], evt[2]);
        } else if (code == HCI_EVT_LINK_KEY_NOTIFY && len >= 25) {
            SetStoredLinkKey(&evt[2], &evt[8]);
            const u8 next = static_cast<u8>((m_newLinkKeyHead + 1u) % static_cast<u8>(kNewLinkKeyCap));
            if (next == m_newLinkKeyTail) {
                m_newLinkKeyTail = static_cast<u8>((m_newLinkKeyTail + 1u) % static_cast<u8>(kNewLinkKeyCap));
            }
            memcpy(m_newLinkKeyRing[m_newLinkKeyHead].bdAddr, &evt[2], 6);
            memcpy(m_newLinkKeyRing[m_newLinkKeyHead].linkKey, &evt[8], 16);
            m_newLinkKeyHead = next;
            LogInfo("[BT-SSP] Link Key recibida y guardada (type=0x%02X).",
                    static_cast<unsigned>(evt[24]));
        } else if (code == HCI_EVT_AUTH_COMPLETE && len >= 5) {
            u8  status = evt[2];
            u16 handle = BT_READ_LE16(&evt[3]) & 0x0FFFu;
            LogInfo("[BT-SSP] Auth Complete status=0x%02X handle=0x%04X.",
                    static_cast<unsigned>(status), static_cast<unsigned>(handle));
            if (status == 0x00u && ((handle == m_aclHandle && m_aclHandle != 0) || BtHid_WantsEncryption(handle))) {
                u8 enc[3];
                u16 hLe = BT_LE16(handle);
                memcpy(&enc[0], &hLe, 2);
                enc[2] = 0x01u;
                m_transport.sendHciCmd(HCI_OP_SET_CONN_ENCRYPTION, enc, sizeof(enc));
            } else if ((status == 0x05u || status == 0x06u) &&
                       handle == m_aclHandle && m_aclHandle != 0 &&
                       FindLinkKeySlot(m_aclPeerAddr) >= 0 && !m_authRetriedAfterKeyClear) {
                ClearStoredLinkKeyFor(m_aclPeerAddr);
                m_authRetriedAfterKeyClear = true;
                LogInfo("[BT-SSP] Clave rechazada -> limpiando y reintentando emparejamiento Just Works.");
                u8 authParams[2];
                u16 hLe = BT_LE16(m_aclHandle);
                memcpy(authParams, &hLe, 2);
                m_transport.sendHciCmd(HCI_OP_AUTH_REQUESTED, authParams, sizeof(authParams));
            }
            if (BtHid_IsHandle(handle)) {
                if (status == 0x05u || status == 0x06u) {
                    u8 hidAddr[6];
                    if (BtHid_GetAddrByHandle(handle, hidAddr) && FindLinkKeySlot(hidAddr) >= 0) {
                        ClearStoredLinkKeyFor(hidAddr);
                        LogInfo("[BT-SSP] Clave HID rechazada (st=0x%02X) -> limpiando Link Key obsoleta para re-emparejar.",
                                static_cast<unsigned>(status));
                    }
                }
                BtHid_OnAuthComplete(handle, status);
            }
        } else if (code == HCI_EVT_ENCRYPTION_CHANGE && len >= 6) {
            u8  status = evt[2];
            u16 handle = BT_READ_LE16(&evt[3]) & 0x0FFFu;
            u8  encEn  = evt[5];
            LogInfo("[BT-SSP] Encryption Change status=0x%02X enc=%u handle=0x%04X.",
                    static_cast<unsigned>(status), static_cast<unsigned>(encEn), static_cast<unsigned>(handle));
            if (BtHid_IsHandle(handle)) {
                BtHid_OnSecurityReady(handle, (status == 0x00u && encEn != 0u));
            } else if (handle == m_aclHandle) {
                m_encryptionEnabled = (status == 0x00u && encEn != 0u);
                if (status == 0x00u && encEn != 0u && m_authPendingForL2cap) {
                    m_authPendingForL2cap = false;
                    m_elapsedMs = 0;
                    if (!m_hidDetected && !m_avdtpSigOpen && !m_avdtpRequested) {
                        m_avdtpRequested = true;
                        m_state = BT_CONN_L2CAP_AVDTP_OPENING;
                        SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
                    } else if (m_avdtpStage == AVDTP_STAGE_WAIT_MEDIA_L2CAP && !m_mediaOpen) {
                        SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_MEDIA);
                    } else if (!m_avdtpSigOpen && m_avdtpRequested && m_avdtpSigDcid == 0) {
                        SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
                    }
                }
            }
        } else if (code == HCI_EVT_MODE_CHANGE && len >= 8) {
            u16 h    = BT_READ_LE16(&evt[3]) & 0x0FFFu;
            u8  mode = evt[5];
            u16 ival = BT_READ_LE16(&evt[6]);
            LogInfo("[BT-ACL] Mode Change h=0x%04X mode=%u interval=%u.",
                    static_cast<unsigned>(h), static_cast<unsigned>(mode), static_cast<unsigned>(ival));
            if (mode == 0x02u) {
                // Sniff en CUALQUIER enlace (audio o mando) degrada la latencia
                // y puede cortar el A2DP. Salir siempre, no solo en el audio.
                u8 exitParams[2];
                u16 hLe = BT_LE16(h);
                memcpy(exitParams, &hLe, 2);
                m_transport.sendHciCmd(HCI_OP_EXIT_SNIFF_MODE, exitParams, sizeof(exitParams));
                LogInfo("[BT-ACL] Sniff en h=0x%04X -> Exit_Sniff_Mode.", static_cast<unsigned>(h));
            }
        } else if (code == HCI_EVT_ROLE_CHANGE || code == HCI_EVT_MAX_SLOTS_CHANGE) {
            // Eventos informativos de control ACL
        } else if (code == HCI_EVT_HARDWARE_ERROR && len >= 3) {
            LogError("[BT-HCI] Hardware Error code=0x%02X.", static_cast<unsigned>(evt[2]));
        } else if (code == HCI_EVT_CONN_REQ && len >= 12) {
            u8 linkType = evt[11];
            if (linkType == 0x01u && !m_ctl.AllowIncoming(&evt[2])) {
                u8 rejectParams[7];
                memcpy(&rejectParams[0], &evt[2], 6);
                rejectParams[6] = 0x0Du; // sin recursos: no borra el emparejamiento del mando
                m_transport.sendHciCmd(HCI_OP_REJECT_CONN_REQ, rejectParams, sizeof(rejectParams));
                LogInfo("[BT-CTL] Llamada de un dispositivo recien desconectado por el usuario: rechazada.");
            } else if (linkType == 0x01u) {
                m_ctl.DropCancel(&evt[2]);
                const u32 inCod = static_cast<u32>(evt[8]) |
                                  (static_cast<u32>(evt[9]) << 8) |
                                  (static_cast<u32>(evt[10]) << 16);
                const bool inPeripheral = IsPeripheralClassOfDevice(inCod);
                const bool canAccept = (m_aclHandle == 0u) ||
                                       ((inPeripheral || inCod == 0u) && BtHid_HasFreeSlot());
                if (canAccept) {
                    // Si el mismo dispositivo intenta reconectarse, debe poder
                    // entrar aunque haya un page saliente pendiente. Cancelar
                    // cualquier page en curso (aunque sea a otro equipo): la
                    // conexion que inicia el dispositivo tiene prioridad.
                    bool outgoingPage = false;
                    if (m_hidPendingConnect) {
                        m_transport.sendHciCmd(HCI_OP_CREATE_CONNECTION_CANCEL,
                                               m_hidPendingTarget.bdAddr, 6);
                        m_hidPendingConnect = false;
                        m_hidPendingMs = 0u;
                        outgoingPage = true;
                    }
                    if (m_state == BT_CONN_ACL_PENDING) {
                        m_transport.sendHciCmd(HCI_OP_CREATE_CONNECTION_CANCEL,
                                               m_target.bdAddr, 6);
                        m_state = BT_CONN_IDLE;
                        outgoingPage = true;
                    }
                    if (outgoingPage) {
                        LogInfo("[BT-ACL] Conexion entrante: page saliente cancelado; "
                                "se acepta la conexion iniciada por el dispositivo.");
                    }
                    memcpy(m_pendingInAddr, &evt[2], 6);
                    m_pendingInCod = inCod;
                    u8 acceptParams[7];
                    memcpy(&acceptParams[0], &evt[2], 6);
                    // El dongle debe quedar como Master/Central de la piconet
                    // para poder atender varios mandos simultaneos en el mismo
                    // ACL piconet. 0x00 = Become Master; 0x01 = Remain Slave.
                    acceptParams[6] = inPeripheral ? 0x00u : 0x01u;
                    LogInfo("[BT-ACL] Aceptando conexion entrante CoD=0x%06X role=%s...",
                            static_cast<unsigned>(inCod),
                            inPeripheral ? "MASTER" : "SLAVE");
                    m_transport.sendHciCmd(HCI_OP_ACCEPT_CONN_REQ, acceptParams, sizeof(acceptParams));
                }
            } else if (linkType == 0x00u || linkType == 0x02u) {
                m_hfp.OnConnRequestSco(evt, len);
            }
        } else if (code == HCI_EVT_SYNC_CONN_COMPLETE && len >= 19) {
            m_hfp.OnSyncConnComplete(evt, len);
            if (m_hfp.IsScoConnected()) {
                m_state = BT_CONN_HFP_ACTIVE;
            }
        } else if (code == HCI_EVT_CONN_COMPLETE && len >= 13) {
            u8  status   = evt[2];
            u16 handle   = BT_READ_LE16(&evt[3]) & 0x0FFFu;
            u8  linkType = evt[11];
            if (linkType == 0x01u) { // ACL
                if (m_hidPendingConnect && memcmp(&evt[5], m_hidPendingTarget.bdAddr, 6) == 0) {
                    m_hidPendingConnect = false;
                    m_hidPendingMs      = 0u;
                    if (status == 0x00u) {
                        u8 lstoParams[4];
                        u16 hLe = BT_LE16(handle);
                        memcpy(&lstoParams[0], &hLe, 2);
                        lstoParams[2] = 0x00u;
                        lstoParams[3] = 0x7Du;
                        m_transport.sendHciCmd(HCI_OP_WRITE_LINK_SUPERVISION_TO, lstoParams, sizeof(lstoParams));

                        // Desactivar Sniff/Hold/Park tambien en enlaces HID
                        // salientes (antes solo se hacia en los entrantes).
                        u8 lpParams[4];
                        memcpy(&lpParams[0], &hLe, 2);
                        lpParams[2] = 0x00u; // Sin Role Switch: dongle siempre Master/Central
                        lpParams[3] = 0x00u;
                        m_transport.sendHciCmd(HCI_OP_WRITE_LINK_POLICY, lpParams, sizeof(lpParams));

                        AllocHidReasmSlot(handle);
                        BtHid_OnAclConnected(handle, &evt[5], m_hidPendingTarget.macStr,
                                             m_hidPendingTarget.name, m_hidPendingTarget.classOfDevice, true);
                        // Mantener Page Scan activo para que un 2o/3er/4o mando pueda
                        // reconectar entrante sin reiniciar el dongle (#36).
                        if (!m_streamActive) {
                            u8 scanEn = 0x02u;
                            m_transport.sendHciCmd(HCI_OP_WRITE_SCAN_ENABLE, &scanEn, 1u);
                        }
                    } else {
                        if (BtHid_IsMacConnected(m_hidPendingTarget.macStr)) {
                            LogInfo("[BT-HID] Page tardio status=0x%02X ignorado: [%s] ya conectado.",
                                    static_cast<unsigned>(status), m_hidPendingTarget.macStr);
                        } else {
                            LogError("[BT-HID] Connection Complete fallo status=0x%02X [%s].",
                                     static_cast<unsigned>(status), m_hidPendingTarget.macStr);
                            // Page Timeout (0x04) es normal en reconexion silenciosa:
                            // no se muestra aviso para no interferir con el dashboard.
                            if (status != 0x04u) {
                                ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
                            }
                        }
                    }
                } else if (m_aclHandle != 0u) {
                    // Canal audio ocupado: aceptar periferico entrante en Multi-ACL sin cortar audio
                    if (status == 0x00u) {
                        char macStr[18];
                        FormatBtMacStack(&evt[5], macStr);
                        const int mIdx = FindSavedMetaSlot(&evt[5]);
                        u32 inCod = (memcmp(&evt[5], m_pendingInAddr, 6) == 0) ? m_pendingInCod : 0u;
                        if (inCod == 0u && mIdx >= 0) inCod = m_savedMeta[mIdx].cod;
                        const u32 inMajor = (inCod >> 8) & 0x1Fu;
                        if (inCod != 0u && inMajor == 0x04u) {
                            // Ya hay audio activo y entra OTRO dispositivo de audio:
                            // no debe registrarse como HID (eso corrompe el stack).
                            LogInfo("[BT-ACL] Segundo audio con audio activo; se rechaza h=0x%04X.",
                                    static_cast<unsigned>(handle));
                            DisconnectAclHandle(handle);
                            return;
                        }
                        const char* useName = (mIdx >= 0) ? m_savedMeta[mIdx].name : "";
                        if (BtHid_HasFreeSlot()) {
                            u8 lstoParams[4];
                            u16 hLe = BT_LE16(handle);
                            memcpy(&lstoParams[0], &hLe, 2);
                            lstoParams[2] = 0x00u;
                            lstoParams[3] = 0x7Du;
                            m_transport.sendHciCmd(HCI_OP_WRITE_LINK_SUPERVISION_TO, lstoParams, sizeof(lstoParams));

                            u8 lpParams[4];
                            memcpy(&lpParams[0], &hLe, 2);
                            lpParams[2] = 0x00u; // Sin Sniff/Hold/Park ni Role Switch: dongle Master/Central
                            lpParams[3] = 0x00u;
                            m_transport.sendHciCmd(HCI_OP_WRITE_LINK_POLICY, lpParams, sizeof(lpParams));

                            AllocHidReasmSlot(handle);
                            BtHid_OnAclConnected(handle, &evt[5], macStr, useName, inCod, false);
                            if (useName[0] == '\0') {
                                RequestRemoteName(&evt[5]);
                            }
                        } else {
                            LogError("[BT-HID] Rechazando entrante h=0x%04X [%s]: slots BT HID llenos.",
                                     static_cast<unsigned>(handle), macStr);
                            DisconnectAclHandle(handle);
                        }
                    }
                } else {
                    if (status == 0x00u) {
                        char macStr[18];
                        FormatBtMacStack(&evt[5], macStr);
                        const int mIdx = FindSavedMetaSlot(&evt[5]);
                        const bool matchIn = (m_state != BT_CONN_ACL_PENDING) &&
                                             (memcmp(&evt[5], m_pendingInAddr, 6) == 0);
                        u32 cod = (m_state == BT_CONN_ACL_PENDING)
                                    ? m_target.classOfDevice
                                    : (matchIn ? m_pendingInCod : 0u);
                        if (cod == 0u && mIdx >= 0) {
                            cod = m_savedMeta[mIdx].cod;
                        }
                        const char* useName = (m_state == BT_CONN_ACL_PENDING)
                                                ? m_target.name
                                                : ((mIdx >= 0) ? m_savedMeta[mIdx].name : "");
                        const bool savedIsHid = (mIdx >= 0) &&
                                                (m_savedMeta[mIdx].kind >= 2u && m_savedMeta[mIdx].kind <= 4u);
                        const bool savedIsAudio = (mIdx >= 0) && (m_savedMeta[mIdx].kind == 1u);
                        const bool peripheral = IsPeripheralClassOfDevice(cod) || savedIsHid ||
                                                IsControllerNameHint(useName);

                        // Link Supervision Timeout a 20s (0x7D00 slots * 0.625ms) y politica sin Sniff/Hold/Park
                        u8 lstoParams[4];
                        u16 hLe = BT_LE16(handle);
                        memcpy(&lstoParams[0], &hLe, 2);
                        lstoParams[2] = 0x00u;
                        lstoParams[3] = 0x7Du;
                        m_transport.sendHciCmd(HCI_OP_WRITE_LINK_SUPERVISION_TO, lstoParams, sizeof(lstoParams));

                        u8 lpParams[4];
                        memcpy(&lpParams[0], &hLe, 2);
                        lpParams[2] = 0x00u; // Sin Role Switch: dongle siempre Master/Central; desactiva Sniff/Hold/Park en este enlace
                        lpParams[3] = 0x00u;
                        m_transport.sendHciCmd(HCI_OP_WRITE_LINK_POLICY, lpParams, sizeof(lpParams));

                        if (peripheral) {
                            m_hidDetected = true;
                            // El periferico se sirve por HIDP: liberar cualquier
                            // estado de page/AVDTP pendiente para que el timeout
                            // de 20 s no desconecte el ACL HID.
                            m_state             = BT_CONN_IDLE;
                            m_hidPendingConnect = false;
                            m_hidPendingMs      = 0u;
                            m_incomingWaitAvdtp = false;
                            AllocHidReasmSlot(handle);
                            BtHid_OnAclConnected(handle, &evt[5], macStr, useName,
                                                 cod ? cod : 0x002508u, false);
                            if (useName[0] == '\0') {
                                RequestRemoteName(&evt[5]);
                            }
                            if (!m_streamActive) {
                                u8 scanEn = 0x02u;
                                m_transport.sendHciCmd(HCI_OP_WRITE_SCAN_ENABLE, &scanEn, 1u);
                            }
                        } else {
                            m_aclHandle          = handle;
                            memcpy(m_aclPeerAddr, &evt[5], 6);
                            memcpy(m_aclPeerMac, macStr, sizeof(m_aclPeerMac));
                            if (m_state != BT_CONN_ACL_PENDING) {
                                memcpy(m_target.bdAddr, &evt[5], 6);
                                memcpy(m_target.macStr, macStr, sizeof(m_target.macStr));
                                if (useName[0] != '\0') {
                                    _snprintf(m_target.name, sizeof(m_target.name) - 1, "%s", useName);
                                    m_target.name[sizeof(m_target.name) - 1] = '\0';
                                }
                                m_target.classOfDevice = cod;
                            }
                            m_elapsedMs          = 0;
                            m_hidDetected        = false;

                            if (m_state != BT_CONN_ACL_PENDING && cod == 0u && !savedIsAudio) {
                                m_incomingWaitAvdtp   = true;
                                m_incomingAvdtpWaitMs = 0u;
                                m_avdtpRequested      = false;
                                m_state               = BT_CONN_ACL_OPEN;
                                LogInfo("[BT-ACL] Entrante h=0x%04X [%s] sin CoD -> esperando HID o AVDTP.",
                                        static_cast<unsigned>(handle), m_aclPeerMac);
                            } else {
                                m_incomingWaitAvdtp   = false;
                                m_avdtpRequested      = true;
                                m_state               = BT_CONN_L2CAP_AVDTP_OPENING;

                                LogInfo("[BT-ACL] ACL OK handle=0x%04X [%s] CoD=0x%06X (audio/desconocido).",
                                        static_cast<unsigned>(handle), m_aclPeerMac,
                                        static_cast<unsigned>(cod));
                                if (m_manualConnect) {
                                    ShowConsoleNotification(LT(LT_BT_ACL_OK));
                                }
                                SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
                            }
                        }
                    } else {
                        char lateMac[18];
                        FormatBtMacStack(&evt[5], lateMac);
                        const bool already = BtHid_IsMacConnected(lateMac) ||
                            (m_aclHandle != 0u && memcmp(m_aclPeerAddr, &evt[5], 6) == 0);
                        if (already) {
                            LogInfo("[BT-ACL] Page tardio status=0x%02X ignorado: [%s] ya conectado.",
                                     static_cast<unsigned>(status), lateMac);
                        } else {
                            const bool pendingTarget = m_state == BT_CONN_ACL_PENDING &&
                                memcmp(&evt[5], m_target.bdAddr, 6) == 0;
                            if (pendingTarget && !m_manualConnect && status == 0x04u) {
                                LogInfo("[BT-ACL] %s [%s] no disponible para reconexion automatica "
                                        "(Page Timeout 0x04).", m_target.name, lateMac);
                            } else {
                                LogError("[BT-ACL] Connection Complete fallo status=0x%02X [%s] "
                                         "(objetivo pendiente=%d).",
                                         static_cast<unsigned>(status), lateMac, pendingTarget ? 1 : 0);
                            }
                            if (pendingTarget) {
                                m_state = BT_CONN_FAILED;
                                if (m_manualConnect) {
                                    ShowConsoleNotification(LT(status == 0x04u ? LT_BT_TIMEOUT
                                                                               : LT_BT_ERROR_GENERIC));
                                }
                            }
                        }
                    }
                }
            }
        } else if (code == HCI_EVT_DISCONN_COMPLETE && len >= 6) {
            u8  status = evt[2];
            u16 handle = BT_READ_LE16(&evt[3]) & 0x0FFFu;
            u8  reason = evt[5];
            {
                const u32 badNow = BtDriver_GetAclBadCount();
                const u32 badDelta = badNow - m_lastDiagBadAcl;
                const int scanActive = BtDriver_IsScanActive() ? 1 : 0;
                m_lastDiagBadAcl = badNow;
                LogInfo("[BT-ACL] Desconexion h=0x%04X st=0x%02X razon=0x%02X badAclDelta=%u scanActive=%d stream=%d.",
                        static_cast<unsigned>(handle),
                        static_cast<unsigned>(status),
                        static_cast<unsigned>(reason),
                        static_cast<unsigned>(badDelta), scanActive,
                        m_streamActive ? 1 : 0);
            }
            if (BtHid_IsHandle(handle)) {
                FreeHidReasmSlot(handle);
                BtHid_OnAclDisconnected(handle);
            } else if (handle == m_aclHandle && m_aclHandle != 0) {
                Reset();
                ShowConsoleNotification(LT(LT_BT_DEVICE_DISCONNECTED));
            } else {
                m_hfp.OnDisconnectHandle(handle);
                if (m_state == BT_CONN_HFP_ACTIVE && !m_hfp.IsScoConnected() && m_audioProfileMode == 1) {
                    SetAudioProfileMode(0);
                }
            }
        }
#ifdef _XBOX
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_state = BT_CONN_FAILED;
    }
#endif
}

void BtStack::HandleL2capSignaling(const u8* sigData, u16 sigLen) {
    u16 off = 0;
    while (off + sizeof(L2capSigHeader) <= sigLen) {
        const L2capSigHeader* sig = reinterpret_cast<const L2capSigHeader*>(sigData + off);
        u16 cmdLen = BT_LE16(sig->lenLe);
        if (off + sizeof(L2capSigHeader) + cmdLen > sigLen) {
            break;
        }
        const u8* body = sigData + off + sizeof(L2capSigHeader);
        m_elapsedMs = 0;

        if (!m_streamActive) {
            LogInfo("[BT-L2CAP-RX] sig=0x%02X id=%u len=%u",
                    static_cast<unsigned>(sig->code),
                    static_cast<unsigned>(sig->id),
                    static_cast<unsigned>(cmdLen));
        }

        if (sig->code == L2CAP_SIG_INFO_REQ && cmdLen >= 2u) {
            u16 infoType = BT_READ_LE16(body);
            if (infoType == 0x0002u) {
                u8 rsp[8];
                u16 typeLe = BT_LE16(0x0002u);
                u16 resLe  = BT_LE16(0x0000u);
                u32 maskLe = BT_LE32(0x00000080u);
                memcpy(&rsp[0], &typeLe, 2);
                memcpy(&rsp[2], &resLe, 2);
                memcpy(&rsp[4], &maskLe, 4);
                SendL2capSignal(L2CAP_SIG_INFO_RSP, sig->id, rsp, sizeof(rsp));
            } else if (infoType == 0x0003u) {
                u8 rsp[12];
                memset(rsp, 0, sizeof(rsp));
                u16 typeLe = BT_LE16(0x0003u);
                memcpy(&rsp[0], &typeLe, 2);
                rsp[4] = 0x02u;
                SendL2capSignal(L2CAP_SIG_INFO_RSP, sig->id, rsp, sizeof(rsp));
            } else {
                u8 rsp[4];
                u16 typeLe = BT_LE16(infoType);
                u16 resLe  = BT_LE16(0x0001u);
                memcpy(&rsp[0], &typeLe, 2);
                memcpy(&rsp[2], &resLe, 2);
                SendL2capSignal(L2CAP_SIG_INFO_RSP, sig->id, rsp, sizeof(rsp));
            }
        } else if (sig->code == L2CAP_SIG_ECHO_REQ) {
            SendL2capSignal(L2CAP_SIG_ECHO_RSP, sig->id, NULL, 0);
        } else if (sig->code == L2CAP_SIG_CONN_REQ && cmdLen >= sizeof(L2capConnReq)) {
            const L2capConnReq* creq = reinterpret_cast<const L2capConnReq*>(body);
            u16 psm        = BT_LE16(creq->psmLe);
            u16 remoteScid = BT_LE16(creq->scidLe);
            // Los headsets baratos (p. ej. GM-12) reintentan AVRCP (0x0017) cada
            // ~1 s aunque se les rechace. Cada reintento implica log sincrono a
            // disco + respuesta TX; con un mando BT ademas conectado esa tormenta
            // puede congelar la consola. Silenciar log y respuesta de reintentos
            // del MISMO PSM durante 5 s (se sigue rechazando el primero).
            static u16   s_lastRejectPsm = 0xFFFFu;
            static DWORD s_lastRejectMs  = 0u;
            const DWORD nowRejMs = AnyLink_NowMs();
            const bool repeatedUnknown =
                (psm != L2CAP_PSM_SDP && psm != L2CAP_PSM_AVDTP &&
                 psm != L2CAP_PSM_RFCOMM && psm != L2CAP_PSM_HID_CTRL &&
                 psm != L2CAP_PSM_HID_INTR &&
                 psm == s_lastRejectPsm && (nowRejMs - s_lastRejectMs) < 5000u);
            if (!repeatedUnknown) {
                LogInfo("[BT-L2CAP] ConnReq entrante PSM=0x%04X scid=0x%04X.",
                        static_cast<unsigned>(psm), static_cast<unsigned>(remoteScid));
            }
            if (psm == L2CAP_PSM_SDP) {
                m_sdpInDcid       = remoteScid;
                m_sdpInLocalConf  = false;
                m_sdpInRemoteConf = false;
                SendL2capConnRsp(sig->id, L2CAP_SCID_SDP_IN, remoteScid, 0x0000u, 0x0000u);
                SendL2capConfigReq(m_sdpInDcid, true);
            } else if (psm == L2CAP_PSM_AVDTP) {
                if (m_avdtpStage == AVDTP_STAGE_WAIT_MEDIA_L2CAP && m_avdtpMediaDcid == 0) {
                    m_avdtpMediaDcid = remoteScid;
                    m_mediaLocalConf  = false;
                    m_mediaRemoteConf = false;
                    SendL2capConnRsp(sig->id, L2CAP_SCID_AVDTP_MEDIA, remoteScid, 0x0000u, 0x0000u);
                    SendL2capConfigReq(m_avdtpMediaDcid, true);
                } else if (m_avdtpSigDcid == 0) {
                    m_avdtpSigDcid = remoteScid;
                    m_avdtpRequested = true;
                    m_avdtpSigLocalConf  = false;
                    m_avdtpSigRemoteConf = false;
                    SendL2capConnRsp(sig->id, L2CAP_SCID_AVDTP_SIG, remoteScid, 0x0000u, 0x0000u);
                    SendL2capConfigReq(m_avdtpSigDcid, true);
                } else {
                    SendL2capConnRsp(sig->id, 0x0000u, remoteScid, 0x0004u, 0x0000u);
                }
            } else if (psm == L2CAP_PSM_RFCOMM && m_rfcommDcid == 0) {
                m_rfcommDcid       = remoteScid;
                m_rfcommLocalConf  = false;
                m_rfcommRemoteConf = false;
                if (m_hfp.GetState() == HFP_IDLE) {
                    m_hfp.Begin(m_aclHandle, m_target.bdAddr);
                }
                SendL2capConnRsp(sig->id, L2CAP_SCID_RFCOMM, remoteScid, 0x0000u, 0x0000u);
                SendL2capConfigReq(m_rfcommDcid, true);
            } else if (psm == L2CAP_PSM_HID_CTRL || psm == L2CAP_PSM_HID_INTR) {
                if (!m_streamActive && m_aclHandle != 0u && BtHid_HasFreeSlot()) {
                    PromoteActiveAclToHid(m_aclHandle, sigData + off,
                                          static_cast<u16>(sigLen - off));
                    return;
                }
                SendL2capConnRsp(sig->id, 0x0000u, remoteScid, 0x0004u, 0x0000u);
            } else {
                if (repeatedUnknown) {
                    // reintento del mismo PSM no soportado: silenciar sin responder
                    // (el dispositivo espaciara los reintentos por el timeout L2CAP)
                } else {
                    s_lastRejectPsm = psm;
                    s_lastRejectMs  = nowRejMs;
                    SendL2capConnRsp(sig->id, 0x0000u, remoteScid, 0x0002u, 0x0000u);
                }
            }
        } else if (sig->code == L2CAP_SIG_CONN_RSP && cmdLen >= sizeof(L2capConnRsp)) {
            const L2capConnRsp* rsp = reinterpret_cast<const L2capConnRsp*>(body);
            u16 dcid   = BT_LE16(rsp->dcidLe);
            u16 scid   = BT_LE16(rsp->scidLe);
            u16 result = BT_LE16(rsp->resultLe);
            u16 status = BT_LE16(rsp->statusLe);
            if (result == 0x0001u) {
                LogInfo("[BT-L2CAP] ConnRsp Pendiente SCID=0x%04X status=0x%04X.",
                        static_cast<unsigned>(scid), static_cast<unsigned>(status));
            } else if (result == 0x0000u) {
                if (scid == L2CAP_SCID_SDP) {
                    m_sdpDcid = dcid;
                    LogInfo("[BT-L2CAP] SDP ConnRsp OK (dcid=0x%04X).", static_cast<unsigned>(dcid));
                    SendL2capConfigReq(dcid, true);
                    if (!m_avdtpRequested) {
                        m_avdtpRequested = true;
                        m_state = BT_CONN_L2CAP_AVDTP_OPENING;
                        SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
                    }
                } else if (scid == L2CAP_SCID_AVDTP_SIG) {
                    m_avdtpSigDcid = dcid;
                    LogInfo("[BT-L2CAP] AVDTP Sig ConnRsp OK (dcid=0x%04X).", static_cast<unsigned>(dcid));
                    SendL2capConfigReq(dcid, true);
                } else if (scid == L2CAP_SCID_AVDTP_MEDIA) {
                    m_avdtpMediaDcid = dcid;
                    LogInfo("[BT-L2CAP] AVDTP Media ConnRsp OK (dcid=0x%04X).", static_cast<unsigned>(dcid));
                    SendL2capConfigReq(dcid, true);
                } else if (scid == L2CAP_SCID_RFCOMM) {
                    m_rfcommDcid = dcid;
                    LogInfo("[BT-L2CAP] RFCOMM ConnRsp OK (dcid=0x%04X).", static_cast<unsigned>(dcid));
                    SendL2capConfigReq(dcid, true);
                }
            } else if (result == 0x0003u) {
                LogInfo("[BT-L2CAP] Security Block SCID=0x%04X -> Auth ACL...",
                        static_cast<unsigned>(scid));
                m_authPendingForL2cap = true;
                u8 authParams[2];
                u16 hLe = BT_LE16(m_aclHandle);
                memcpy(authParams, &hLe, 2);
                m_transport.sendHciCmd(HCI_OP_AUTH_REQUESTED, authParams, sizeof(authParams));
            } else {
                if (m_hidDetected) {
                    // Un mando/teclado/raton rechaza A2DP: es lo esperado, no
                    // un fallo de audio. No se marca la conexion como fallida.
                    LogInfo("[BT-HID] Rechazo A2DP esperado en periferico HID "
                            "(SCID=0x%04X res=0x%04X); no se toca audio.",
                            static_cast<unsigned>(scid), static_cast<unsigned>(result));
                    return;
                }
                LogError("[BT-L2CAP] ConnRsp rechazo SCID=0x%04X res=0x%04X status=0x%04X.",
                         static_cast<unsigned>(scid), static_cast<unsigned>(result), static_cast<unsigned>(status));
                if (scid == L2CAP_SCID_SDP && !m_avdtpRequested) {
                    m_avdtpRequested = true;
                    m_state = BT_CONN_L2CAP_AVDTP_OPENING;
                    SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
                } else if (scid == L2CAP_SCID_RFCOMM) {
                    LogInfo("[BT-HFP] Auricular rechazo L2CAP RFCOMM -> degradando limpiamente a A2DP.");
                    SetAudioProfileMode(0);
                } else {
                    m_state = BT_CONN_FAILED;
                    ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
                }
            }
        } else if (sig->code == L2CAP_SIG_CONF_REQ && cmdLen >= sizeof(L2capConfigReq)) {
            const L2capConfigReq* creq = reinterpret_cast<const L2capConfigReq*>(body);
            u16 localCid  = BT_LE16(creq->dcidLe);
            u16 flags     = BT_LE16(creq->flagsLe);
            u16 remoteCid = 0;
            if (localCid == L2CAP_SCID_SDP) remoteCid = m_sdpDcid;
            else if (localCid == L2CAP_SCID_SDP_IN) remoteCid = m_sdpInDcid;
            else if (localCid == L2CAP_SCID_AVDTP_SIG) remoteCid = m_avdtpSigDcid;
            else if (localCid == L2CAP_SCID_AVDTP_MEDIA) remoteCid = m_avdtpMediaDcid;
            else if (localCid == L2CAP_SCID_RFCOMM) remoteCid = m_rfcommDcid;

            if (cmdLen > sizeof(L2capConfigReq)) {
                u16 optOff = static_cast<u16>(sizeof(L2capConfigReq));
                while (optOff + 2u <= cmdLen) {
                    u8 optType = static_cast<u8>(body[optOff] & 0x7Fu);
                    u8 optLen  = body[optOff + 1u];
                    if (optOff + 2u + optLen > cmdLen) {
                        break;
                    }
                    if (optType == 0x01u && optLen == 0x02u && localCid == L2CAP_SCID_AVDTP_MEDIA) {
                        u16 mtu = BT_READ_LE16(body + optOff + 2u);
                        if (mtu >= 128u && mtu <= 1024u) {
                            m_remoteMediaMtu = mtu;
                        }
                        LogInfo("[BT-L2CAP] Media MTU remoto=%u (dcid=0x%04X).",
                                static_cast<unsigned>(mtu),
                                static_cast<unsigned>(remoteCid));
                    }
                    optOff = static_cast<u16>(optOff + 2u + optLen);
                }
            }

            if (remoteCid != 0) {
                SendL2capConfigRsp(sig->id, remoteCid);
                if ((flags & 0x0001u) == 0u) {
                    if (localCid == L2CAP_SCID_SDP) m_sdpRemoteConf = true;
                    else if (localCid == L2CAP_SCID_SDP_IN) m_sdpInRemoteConf = true;
                    else if (localCid == L2CAP_SCID_AVDTP_SIG) m_avdtpSigRemoteConf = true;
                    else if (localCid == L2CAP_SCID_AVDTP_MEDIA) m_mediaRemoteConf = true;
                    else if (localCid == L2CAP_SCID_RFCOMM) m_rfcommRemoteConf = true;
                    CheckChannelsReady();
                }
            }
        } else if (sig->code == L2CAP_SIG_CONF_RSP && cmdLen >= sizeof(L2capConfigRsp)) {
            const L2capConfigRsp* crsp = reinterpret_cast<const L2capConfigRsp*>(body);
            u16 scid   = BT_LE16(crsp->scidLe);
            u16 result = BT_LE16(crsp->resultLe);
            if (result == 0x0000u) {
                if (scid == L2CAP_SCID_SDP) m_sdpLocalConf = true;
                else if (scid == L2CAP_SCID_SDP_IN) m_sdpInLocalConf = true;
                else if (scid == L2CAP_SCID_AVDTP_SIG) m_avdtpSigLocalConf = true;
                else if (scid == L2CAP_SCID_AVDTP_MEDIA) m_mediaLocalConf = true;
                else if (scid == L2CAP_SCID_RFCOMM) m_rfcommLocalConf = true;
                CheckChannelsReady();
            } else if (result == 0x0001u) {
                u16 targetDcid = 0;
                if (scid == L2CAP_SCID_AVDTP_MEDIA) targetDcid = m_avdtpMediaDcid;
                else if (scid == L2CAP_SCID_AVDTP_SIG) targetDcid = m_avdtpSigDcid;
                else if (scid == L2CAP_SCID_SDP_IN) targetDcid = m_sdpInDcid;
                else if (scid == L2CAP_SCID_SDP) targetDcid = m_sdpDcid;
                else if (scid == L2CAP_SCID_RFCOMM) targetDcid = m_rfcommDcid;
                if (targetDcid != 0) {
                    SendL2capConfigReq(targetDcid, false);
                }
            }
        } else if (sig->code == L2CAP_SIG_DISCONN_REQ && cmdLen >= 4u) {
            u16 dcid = BT_READ_LE16(body);
            u16 scid = BT_READ_LE16(body + 2);
            u8 rsp[4];
            u16 dLe = BT_LE16(dcid);
            u16 sLe = BT_LE16(scid);
            memcpy(&rsp[0], &dLe, 2);
            memcpy(&rsp[2], &sLe, 2);
            SendL2capSignal(L2CAP_SIG_DISCONN_RSP, sig->id, rsp, sizeof(rsp));
            if (dcid == L2CAP_SCID_SDP_IN) {
                m_sdpInDcid       = 0;
                m_sdpInLocalConf  = false;
                m_sdpInRemoteConf = false;
            } else if (dcid == L2CAP_SCID_RFCOMM) {
                m_rfcommDcid       = 0;
                m_rfcommLocalConf  = false;
                m_rfcommRemoteConf = false;
                m_rfcommOpen       = false;
                m_rfcommRequested  = false;
                if (m_audioProfileMode == 1) {
                    LogInfo("[BT-HFP] Canal RFCOMM cerrado -> degradando limpiamente a A2DP.");
                    SetAudioProfileMode(0);
                }
            } else if (dcid == L2CAP_SCID_AVDTP_MEDIA || dcid == L2CAP_SCID_AVDTP_SIG) {
                m_streamActive = false;
                m_avdtpStage   = AVDTP_STAGE_NONE;
                // Limpiar el estado del canal cerrado de inmediato (no esperar al
                // HCI Disconnection Complete). Evita usar DCIDs/estado obsoletos en
                // la ventana entre el cierre L2CAP y la desconexion HCI, que es lo
                // que dejaba la reconexion en un estado inconsistente y podia crashear.
                if (dcid == L2CAP_SCID_AVDTP_SIG) {
                    m_avdtpSigDcid       = 0;
                    m_avdtpSigLocalConf  = false;
                    m_avdtpSigRemoteConf = false;
                    m_avdtpSigOpen       = false;
                } else {
                    m_avdtpMediaDcid     = 0;
                    m_mediaLocalConf     = false;
                    m_mediaRemoteConf    = false;
                    m_mediaOpen          = false;
                }
                {
                    const u32 badNow = BtDriver_GetAclBadCount();
                    const u32 badDelta = badNow - m_lastDiagBadAcl;
                    const int scanActive = BtDriver_IsScanActive() ? 1 : 0;
                    m_lastDiagBadAcl = badNow;
                    LogInfo("[BT-L2CAP] Canal AVDTP cerrado por dispositivo remoto (dcid=0x%04X): reason=0x06(l2cap_disconnect_req) status=0x0000 badAclDelta=%u scanActive=%d stream=1.",
                            static_cast<unsigned>(dcid),
                            static_cast<unsigned>(badDelta), scanActive);
                }
                if (dcid == L2CAP_SCID_AVDTP_SIG) {
                    // El canal de control cerro: la sesion AVDTP anterior ya no es
                    // reutilizable. Desconectar el ACL para permitir una reconexion limpia.
                    m_state = BT_CONN_FAILED;
                    if (m_aclHandle != 0u) {
                        DisconnectAclHandle(m_aclHandle);
                    }
                } else {
                    // Solo cerro media: dar una oportunidad acotada a que el remoto
                    // vuelva a abrirla; Tick() cerrara el ACL si expira el timeout.
                    m_state     = BT_CONN_AVDTP_SIGNALING;
                    m_elapsedMs = 0u;
                }
                ShowConsoleNotification(LT(LT_BT_AUDIO_CLOSED));
            }
        } else if (sig->code == L2CAP_SIG_CMD_REJECT && cmdLen >= 2u) {
            u16 reason = BT_READ_LE16(body);
            LogError("[BT-L2CAP] Command Reject id=%u reason=0x%04X.",
                     static_cast<unsigned>(sig->id), static_cast<unsigned>(reason));
        }

        off = static_cast<u16>(off + sizeof(L2capSigHeader) + cmdLen);
    }
}

void BtStack::HandleSdpRequest(const u8* data, u16 len) {
    if (!data || len < 5u || m_sdpInDcid == 0) {
        return;
    }

    const u8  pduId = data[0];
    const u8  txHi  = data[1];
    const u8  txLo  = data[2];
    const u16 paramLen = static_cast<u16>((static_cast<u16>(data[3]) << 8) | data[4]);
    const u8* params = data + 5;
    const u16 avail  = static_cast<u16>(len - 5u);
    const u16 inspectLen = (paramLen < avail) ? paramLen : avail;

    bool match = SdpBufferContainsUuid16(params, inspectLen, 0x110Au) || // AudioSource
                 SdpBufferContainsUuid16(params, inspectLen, 0x110Du) || // A2DP
                 SdpBufferContainsUuid16(params, inspectLen, 0x0019u) || // AVDTP
                 SdpBufferContainsUuid16(params, inspectLen, 0x0100u) || // L2CAP
                 SdpBufferContainsUuid16(params, inspectLen, 0x1002u);   // PublicBrowseRoot

    u8 rsp[96];
    u16 rspLen = 0;

    if (pduId == 0x06u) { // SDP_ServiceSearchAttributeRequest -> 0x07
        rsp[0] = 0x07u;
        rsp[1] = txHi;
        rsp[2] = txLo;
        if (match) {
            const u16 listByteCount = 68u;
            rsp[3] = static_cast<u8>((listByteCount + 3u) >> 8);
            rsp[4] = static_cast<u8>((listByteCount + 3u) & 0xFFu);
            rsp[5] = static_cast<u8>(listByteCount >> 8);
            rsp[6] = static_cast<u8>(listByteCount & 0xFFu);
            rsp[7] = 0x35u;
            rsp[8] = 66u;
            rsp[9] = 0x35u;
            rsp[10] = 64u;
            memcpy(&rsp[11], kA2dpSourceSdpAttrs, 64u);
            rsp[75] = 0x00u; // ContinuationState = 0
            rspLen = 76u;
        } else {
            rsp[3] = 0x00u;
            rsp[4] = 0x05u;
            rsp[5] = 0x00u;
            rsp[6] = 0x02u;
            rsp[7] = 0x35u;
            rsp[8] = 0x00u;
            rsp[9] = 0x00u;
            rspLen = 10u;
        }
    } else if (pduId == 0x02u) { // SDP_ServiceSearchRequest -> 0x03
        rsp[0] = 0x03u;
        rsp[1] = txHi;
        rsp[2] = txLo;
        if (match) {
            rsp[3] = 0x00u;
            rsp[4] = 0x09u;
            rsp[5] = 0x00u; rsp[6] = 0x01u;
            rsp[7] = 0x00u; rsp[8] = 0x01u;
            rsp[9]  = 0x00u; rsp[10] = 0x01u; rsp[11] = 0x00u; rsp[12] = 0x01u;
            rsp[13] = 0x00u;
            rspLen = 14u;
        } else {
            rsp[3] = 0x00u;
            rsp[4] = 0x05u;
            rsp[5] = 0x00u; rsp[6] = 0x00u;
            rsp[7] = 0x00u; rsp[8] = 0x00u;
            rsp[9] = 0x00u;
            rspLen = 10u;
        }
    } else if (pduId == 0x04u) { // SDP_ServiceAttributeRequest -> 0x05
        if (!match && inspectLen >= 4u &&
            params[0] == 0x00u && params[1] == 0x01u &&
            params[2] == 0x00u && params[3] == 0x01u) {
            match = true;
        }
        rsp[0] = 0x05u;
        rsp[1] = txHi;
        rsp[2] = txLo;
        if (match) {
            const u16 attrListBytes = 66u;
            rsp[3] = static_cast<u8>((attrListBytes + 3u) >> 8);
            rsp[4] = static_cast<u8>((attrListBytes + 3u) & 0xFFu);
            rsp[5] = static_cast<u8>(attrListBytes >> 8);
            rsp[6] = static_cast<u8>(attrListBytes & 0xFFu);
            rsp[7] = 0x35u;
            rsp[8] = 64u;
            memcpy(&rsp[9], kA2dpSourceSdpAttrs, 64u);
            rsp[73] = 0x00u;
            rspLen = 74u;
        } else {
            rsp[3] = 0x00u;
            rsp[4] = 0x05u;
            rsp[5] = 0x00u;
            rsp[6] = 0x02u;
            rsp[7] = 0x35u;
            rsp[8] = 0x00u;
            rsp[9] = 0x00u;
            rspLen = 10u;
        }
    }

    if (rspLen > 0) {
        LogInfo("[BT-SDP] Respuesta PDU=0x%02X match=%d len=%u.",
                static_cast<unsigned>(pduId), match ? 1 : 0, static_cast<unsigned>(rspLen));
        SendL2capData(m_sdpInDcid, rsp, rspLen);
    }
}

void BtStack::HandleAvdtpSignaling(const u8* data, u16 len) {
    if (!data || len < 2u) {
        return;
    }

    const u8 txLabel = static_cast<u8>((data[0] >> 4) & 0x0Fu);
    const u8 pktType = static_cast<u8>((data[0] >> 2) & 0x03u);
    const u8 msgType = static_cast<u8>(data[0] & 0x03u);
    const u8 sigId   = static_cast<u8>(data[1] & 0x3Fu);
    const u8* params = data + 2;
    const u16 pLen   = static_cast<u16>(len - 2u);
    m_elapsedMs = 0;

    LogInfo("[BT-AVDTP-RX] tx=%u msg=%u sig=0x%02X plen=%u",
            static_cast<unsigned>(txLabel),
            static_cast<unsigned>(msgType),
            static_cast<unsigned>(sigId),
            static_cast<unsigned>(pLen));

    if (pktType != 0x00u) {
        return; // Solo paquetes AVDTP simples en Fase 2.3
    }

    if (msgType == AVDTP_MSG_COMMAND) {
        if (sigId == AVDTP_SIG_DISCOVER) {
            u8 seps[2];
            seps[0] = static_cast<u8>((m_localSeid & 0x3Fu) << 2);
            seps[1] = 0x00u; // Audio (0) | SRC (0)
            SendAvdtpResponse(txLabel, AVDTP_MSG_RESPONSE_ACCEPT, sigId, seps, sizeof(seps));
        } else if (sigId == AVDTP_SIG_GET_CAPABILITIES || sigId == AVDTP_SIG_GET_ALL_CAPABILITIES) {
            // 10 bytes completos: MediaTransport (2B) + MediaCodec SBC (8B incl. min/max bitpool)
            u8 caps[10] = {
                0x01u, 0x00u,
                0x07u, 0x06u, 0x00u, 0x00u,
                0x33u, // 44.1/48kHz + Stereo/JointStereo
                0x15u, // 16 blocks + 8 subbands + Loudness
                0x02u, // min bitpool = 2
                0x35u  // max bitpool = 53
            };
            SendAvdtpResponse(txLabel, AVDTP_MSG_RESPONSE_ACCEPT, sigId, caps, sizeof(caps));
        } else if (sigId == AVDTP_SIG_SET_CONFIGURATION) {
            // Extraer parametros SBC si el sink envio SetConfiguration
            if (pLen >= 10u) {
                u16 pos = 2u;
                while (pos + 2u <= pLen) {
                    u8 cat = params[pos];
                    u8 lcat = params[pos + 1u];
                    if (pos + 2u + lcat > pLen) break;
                    if (cat == 0x07u && lcat >= 6u && params[pos + 2u] == 0x00u && params[pos + 3u] == 0x00u) {
                        u8 b0 = params[pos + 4u];
                        u8 maxBp = params[pos + 7u];
                        m_sampleRate  = ((b0 & 0x10u) != 0u) ? 48000 : 44100;
                        m_jointStereo = ((b0 & 0x02u) == 0u);
                        m_bitpool     = (maxBp >= 16u && maxBp <= 53u) ? maxBp : 32u;
                        m_minBitpool  = (params[pos + 6u] >= 2u && params[pos + 6u] <= m_bitpool) ? params[pos + 6u] : 2u;
                        break;
                    }
                    pos = static_cast<u16>(pos + 2u + lcat);
                }
            }
            SendAvdtpResponse(txLabel, AVDTP_MSG_RESPONSE_ACCEPT, sigId, NULL, 0);
        } else if (sigId == AVDTP_SIG_OPEN) {
            SendAvdtpResponse(txLabel, AVDTP_MSG_RESPONSE_ACCEPT, sigId, NULL, 0);
            m_avdtpStage = AVDTP_STAGE_WAIT_MEDIA_L2CAP;
            m_state      = BT_CONN_AVDTP_SIGNALING;
        } else if (sigId == AVDTP_SIG_START) {
            SendAvdtpResponse(txLabel, AVDTP_MSG_RESPONSE_ACCEPT, sigId, NULL, 0);
            if (m_avdtpMediaDcid != 0) {
                m_avdtpStage   = AVDTP_STAGE_STREAMING;
                m_state        = BT_CONN_A2DP_STREAMING;
                m_streamActive = true;
                m_rtpSeqNum    = 1u;
                m_rtpTimestamp = 0u;
                LogInfo("[BT-AVDTP] Start remoto aceptado -> Stream ACTIVO!");
                ShowConsoleNotification(LT(LT_BT_AUDIO_ACTIVE));
            }
        } else {
            SendAvdtpResponse(txLabel, AVDTP_MSG_RESPONSE_ACCEPT, sigId, NULL, 0);
            if (sigId == AVDTP_SIG_SUSPEND) {
                m_streamActive = false;
                m_avdtpStage   = AVDTP_STAGE_SUSPENDED;
                LogInfo("[BT-AVDTP] Suspend remoto; el stream puede reanudarse.");
            } else if (sigId == AVDTP_SIG_CLOSE || sigId == AVDTP_SIG_ABORT) {
                m_streamActive = false;
                m_avdtpStage   = AVDTP_STAGE_NONE;
                m_state        = BT_CONN_FAILED;
                if (m_aclHandle != 0u) {
                    DisconnectAclHandle(m_aclHandle);
                }
                LogInfo("[BT-AVDTP] Close/Abort remoto sig=0x%02X; ACL listo para reconexion limpia.",
                        static_cast<unsigned>(sigId));
            }
        }
        return;
    }

    if (msgType == AVDTP_MSG_RESPONSE_REJECT) {
        u8 errCode = (pLen > 0) ? params[0] : 0xFFu;
        LogError("[BT-AVDTP] Rechazo remoto en sig=0x%02X err=0x%02X.",
                 static_cast<unsigned>(sigId), static_cast<unsigned>(errCode));
        m_state        = BT_CONN_FAILED;
        m_streamActive = false;
        ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
        return;
    }

    if (msgType != AVDTP_MSG_RESPONSE_ACCEPT) {
        return;
    }

    if (sigId == AVDTP_SIG_DISCOVER && m_avdtpStage == AVDTP_STAGE_WAIT_DISCOVER) {
        u8 chosenSeid = 0;
        for (u16 i = 0; i + 1u < pLen; i += 2u) {
            u8 seid      = static_cast<u8>((params[i] >> 2) & 0x3Fu);
            u8 mediaType = static_cast<u8>((params[i + 1u] >> 4) & 0x0Fu);
            u8 tsep      = static_cast<u8>((params[i + 1u] >> 3) & 0x01u); // 1 = Sink
            if (mediaType == 0x00u && tsep == 0x01u && seid != 0u) {
                chosenSeid = seid;
                break;
            }
        }
        if (chosenSeid == 0u) {
            LogError("[BT-AVDTP] Discover sin endpoint Audio Sink valido.");
            m_state = BT_CONN_FAILED;
            ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
            return;
        }
        m_remoteSeid = chosenSeid;
        m_avdtpStage = AVDTP_STAGE_WAIT_CAPS;
        LogInfo("[BT-AVDTP] Discover OK -> Sink SEID=%u. Solicitando Get Capabilities...",
                static_cast<unsigned>(m_remoteSeid));
        u8 seidParam = static_cast<u8>((m_remoteSeid & 0x3Fu) << 2);
        SendAvdtpCommand(AVDTP_SIG_GET_CAPABILITIES, &seidParam, 1);
    } else if (sigId == AVDTP_SIG_GET_CAPABILITIES && m_avdtpStage == AVDTP_STAGE_WAIT_CAPS) {
        int chosenRate    = 48000;
        bool chosenJoint  = false;
        u8 chosenBitpool  = 32u;
        u8 cfgMinBp       = 2u;
        u8 allocBit       = 0x01u;
        bool foundSbc     = false;

        u16 pos = 0;
        while (pos + 2u <= pLen) {
            u8 cat = params[pos];
            u8 lenCat = params[pos + 1u];
            if (pos + 2u + lenCat > pLen) break;
            if (cat == 0x07u && lenCat >= 6u && params[pos + 2u] == 0x00u && params[pos + 3u] == 0x00u) {
                foundSbc = true;
                u8 b0    = params[pos + 4u]; // [freq 4b | chMode 4b]
                u8 b1    = params[pos + 5u]; // [blocks 4b | subbands 2b | alloc 2b]
                u8 minBp = params[pos + 6u];
                u8 maxBp = params[pos + 7u];
                LogInfo("[BT-AVDTP] Sink SBC caps: b0=0x%02X b1=0x%02X bp=%u..%u",
                        static_cast<unsigned>(b0),
                        static_cast<unsigned>(b1),
                        static_cast<unsigned>(minBp),
                        static_cast<unsigned>(maxBp));

                chosenRate = ((b0 & 0x10u) != 0u) ? 48000 : 44100;
                // BT360 (audio validado) usa Joint Stereo: misma tasa de bits util
                // con tramas de ~89 B y permite 7 tramas/paquete.
                if ((b0 & 0x01u) != 0u) {
                    chosenJoint = true;  // Joint Stereo preferido
                } else if ((b0 & 0x02u) != 0u) {
                    chosenJoint = false; // Stereo fallback
                }
                // Bitpool: la ruta validada usa joint stereo bp38 (tramas ~89 B,
                // 7 por paquete en ACL de 640 B). El modo HQ sube a 45/53 y es
                // opt-in porque el encoder SBC no esta validado a ese bitpool.
                if (m_audioQuality == 0u) {
                    chosenBitpool = 38u;
                } else {
                    chosenBitpool = (m_maxAclDataLen >= 600u) ? 53u : ((m_maxAclDataLen >= 480u) ? 45u : 38u);
                }
                if (maxBp >= 2u && chosenBitpool > maxBp) chosenBitpool = maxBp;
                if (minBp >= 2u && chosenBitpool < minBp) chosenBitpool = minBp;
                if (chosenBitpool > 53u) chosenBitpool = 53u;
                if (chosenBitpool < 2u) chosenBitpool = 2u;
                cfgMinBp = (minBp >= 2u && minBp <= chosenBitpool) ? minBp : 2u;
                allocBit = ((b1 & 0x01u) != 0u) ? 0x01u : 0x02u;
                break;
            }
            pos = static_cast<u16>(pos + 2u + lenCat);
        }

        if (!foundSbc) {
            LogError("[BT-AVDTP] El dispositivo no anuncio codec Audio SBC.");
            m_state = BT_CONN_FAILED;
            ShowConsoleNotification(LT(LT_BT_ERROR_GENERIC));
            return;
        }

        m_sampleRate  = chosenRate;
        m_bitpool     = chosenBitpool;
        m_minBitpool  = cfgMinBp;
        m_jointStereo = chosenJoint;
        m_avdtpStage  = AVDTP_STAGE_WAIT_SET_CONF;

        LogInfo("[BT-AVDTP] Get Capabilities OK -> SBC %dHz %s bp=%u (min=%u alloc=0x%02X). Enviando Set Configuration...",
                m_sampleRate,
                m_jointStereo ? "JointStereo" : "Stereo",
                static_cast<unsigned>(m_bitpool),
                static_cast<unsigned>(cfgMinBp),
                static_cast<unsigned>(allocBit));

        // AVDTP Set Configuration: [ACP SEID, INT SEID, Cat1(MediaTransport), Cat7(MediaCodec SBC 6B)]
        const u8 freqBit = (m_sampleRate == 44100) ? 0x20u : 0x10u;
        const u8 modeBit = m_jointStereo ? 0x01u : 0x02u;
        u8 cfg[12];
        cfg[0]  = static_cast<u8>((m_remoteSeid & 0x3Fu) << 2);
        cfg[1]  = static_cast<u8>((m_localSeid & 0x3Fu) << 2);
        cfg[2]  = 0x01u; // Media Transport
        cfg[3]  = 0x00u;
        cfg[4]  = 0x07u; // Media Codec
        cfg[5]  = 0x06u;
        cfg[6]  = 0x00u; // Audio
        cfg[7]  = 0x00u; // SBC
        cfg[8]  = static_cast<u8>(freqBit | modeBit);
        cfg[9]  = static_cast<u8>(0x14u | allocBit); // 16 blocks (0x10) | 8 subbands (0x04) | alloc
        cfg[10] = cfgMinBp;
        cfg[11] = m_bitpool;
        SendAvdtpCommand(AVDTP_SIG_SET_CONFIGURATION, cfg, sizeof(cfg));
    } else if (sigId == AVDTP_SIG_SET_CONFIGURATION && m_avdtpStage == AVDTP_STAGE_WAIT_SET_CONF) {
        m_avdtpStage = AVDTP_STAGE_WAIT_OPEN;
        LogInfo("[BT-AVDTP] Set Configuration OK -> enviando Open (0x06)...");
        u8 seidParam = static_cast<u8>((m_remoteSeid & 0x3Fu) << 2);
        SendAvdtpCommand(AVDTP_SIG_OPEN, &seidParam, 1);
    } else if (sigId == AVDTP_SIG_OPEN && m_avdtpStage == AVDTP_STAGE_WAIT_OPEN) {
        m_avdtpStage = AVDTP_STAGE_WAIT_MEDIA_L2CAP;
        LogInfo("[BT-AVDTP] Open OK -> abriendo canal L2CAP Media (PSM=0x0019, SCID=0x%04X)...",
                static_cast<unsigned>(L2CAP_SCID_AVDTP_MEDIA));
        SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_MEDIA);
    } else if (sigId == AVDTP_SIG_START && m_avdtpStage == AVDTP_STAGE_WAIT_START) {
        m_avdtpStage   = AVDTP_STAGE_STREAMING;
        m_state        = BT_CONN_A2DP_STREAMING;
        m_streamActive = true;
        m_rtpSeqNum    = 1u;
        m_rtpTimestamp = 0u;
        LogInfo("[BT-AVDTP] Stream AVDTP ACTIVO! Audio A2DP/SBC (%dHz %s bp=%u) hacia [%s].",
                m_sampleRate,
                m_jointStereo ? "JointStereo" : "Stereo",
                static_cast<unsigned>(m_bitpool),
                m_target.macStr);
        ShowConsoleNotification(LT(LT_BT_AUDIO_ACTIVE));
        if (m_audioProfileMode == 1 && !m_rfcommRequested) {
            // Si el usuario seleccionó modo HFP+Mic, conmutar ahora tras completar AVDTP
            m_audioProfileMode = 0;
            SetAudioProfileMode(1);
        }
    } else if (sigId == AVDTP_SIG_SUSPEND && m_avdtpStage == AVDTP_STAGE_SUSPENDED) {
        LogInfo("[BT-AVDTP] Stream A2DP suspendido para canal de voz HFP/SCO.");
    }
}

void BtStack::HandleL2capPdu(const u8* pdu, u16 pduLen) {
    if (!pdu || pduLen < sizeof(L2capHeader)) {
        return;
    }
    const L2capHeader* l2 = reinterpret_cast<const L2capHeader*>(pdu);
    u16 l2Len = BT_LE16(l2->lenLe);
    u16 cid   = BT_LE16(l2->cidLe);
    if (sizeof(L2capHeader) + l2Len > pduLen) {
        return;
    }
    if (cid == L2CAP_CID_SIGNALING) {
        HandleL2capSignaling(pdu + sizeof(L2capHeader), l2Len);
    } else if (cid == L2CAP_SCID_SDP_IN) {
        HandleSdpRequest(pdu + sizeof(L2capHeader), l2Len);
    } else if (cid == L2CAP_SCID_AVDTP_SIG) {
        HandleAvdtpSignaling(pdu + sizeof(L2capHeader), l2Len);
    } else if (cid == L2CAP_SCID_RFCOMM) {
        m_hfp.OnRfcommPacket(pdu + sizeof(L2capHeader), l2Len);
    }
}

void BtStack::HandleHidL2capPdu(u16 aclHandle, const u8* pdu, u16 pduLen) {
    if (!pdu || pduLen < sizeof(L2capHeader)) {
        return;
    }
    const L2capHeader* l2 = reinterpret_cast<const L2capHeader*>(pdu);
    u16 l2Len = BT_LE16(l2->lenLe);
    u16 cid   = BT_LE16(l2->cidLe);
    if (sizeof(L2capHeader) + l2Len > pduLen) {
        return;
    }
    if (cid == L2CAP_CID_SIGNALING) {
        BtHid_OnL2capSignaling(aclHandle, pdu + sizeof(L2capHeader), l2Len);
    } else {
        BtHid_OnL2capData(aclHandle, cid, pdu + sizeof(L2capHeader), l2Len);
    }
}

void BtStack::OnAclPacket(const u8* data, u16 len) {
    if (!data || len < sizeof(HciAclHeader)) {
        return;
    }

#ifdef _XBOX
    __try {
#endif
        const HciAclHeader* acl = reinterpret_cast<const HciAclHeader*>(data);
        u16 handleFlags = BT_LE16(acl->handleFlagsLe);
        u16 handle      = handleFlags & 0x0FFFu;
        u16 pbFlag      = (handleFlags >> 12) & 0x03u;
        u16 aclDataLen  = BT_LE16(acl->dataLenLe);

        u16 avail = static_cast<u16>(len - sizeof(HciAclHeader));
        if (aclDataLen < avail) {
            avail = aclDataLen;
        }
        if (avail == 0u) {
            return;
        }

        const u8* payload = data + sizeof(HciAclHeader);
        CreditsForHandle(handle).NoteRx(handle);

        if (m_bleEnabled && BleHogp_IsHandle(handle)) {
            BleHogp_OnAclPacket(handle, static_cast<u8>(pbFlag), payload, avail);
            return;
        }

        if (BtHid_IsHandle(handle)) {
            int slot = FindHidReasmSlot(handle);
            if (slot < 0) {
                slot = AllocHidReasmSlot(handle);
            }
            if (slot < 0) {
                return;
            }
            BtHidReasm& r = m_hidReasm[slot];
            if (pbFlag == 0x01u) {
                if (r.len == 0u || static_cast<size_t>(r.len) + avail > sizeof(r.buf)) {
                    r.len         = 0u;
                    r.expectedLen = 0u;
                    return;
                }
                memcpy(r.buf + r.len, payload, avail);
                r.len = static_cast<u16>(r.len + avail);
            } else {
                r.len         = 0u;
                r.expectedLen = 0u;
                if (avail > sizeof(r.buf)) {
                    return;
                }
                memcpy(r.buf, payload, avail);
                r.len = avail;
                if (r.len >= sizeof(L2capHeader)) {
                    u16 l2Len = BT_READ_LE16(r.buf);
                    r.expectedLen = static_cast<u16>(sizeof(L2capHeader) + l2Len);
                }
            }
            if (r.expectedLen >= sizeof(L2capHeader) &&
                r.expectedLen <= sizeof(r.buf) &&
                r.len >= r.expectedLen) {
                HandleHidL2capPdu(handle, r.buf, r.expectedLen);
                r.len         = 0u;
                r.expectedLen = 0u;
            }
            return;
        }

        if (m_aclHandle == 0 || handle != m_aclHandle) {
            return;
        }
        if (handle != m_aclReasmHandle) {
            m_aclReasmHandle = handle;
            m_aclReasmLen = 0;
            m_aclExpectedLen = 0;
        }
        if (!m_streamActive && m_aclRxLogged < 40u) {
            ++m_aclRxLogged;
            LogInfo("[BT-ACL-RX] h=0x%04X pb=%u len=%u p=%02X %02X %02X %02X %02X %02X",
                    static_cast<unsigned>(handle),
                    static_cast<unsigned>(pbFlag),
                    static_cast<unsigned>(avail),
                    static_cast<unsigned>(avail > 0 ? payload[0] : 0),
                    static_cast<unsigned>(avail > 1 ? payload[1] : 0),
                    static_cast<unsigned>(avail > 2 ? payload[2] : 0),
                    static_cast<unsigned>(avail > 3 ? payload[3] : 0),
                    static_cast<unsigned>(avail > 4 ? payload[4] : 0),
                    static_cast<unsigned>(avail > 5 ? payload[5] : 0));
        }

        if (pbFlag == 0x01u) {
            if (m_aclReasmLen == 0 ||
                static_cast<size_t>(m_aclReasmLen) + avail > sizeof(m_aclReasm)) {
                m_aclReasmLen    = 0;
                m_aclExpectedLen = 0;
                return;
            }
            memcpy(m_aclReasm + m_aclReasmLen, payload, avail);
            m_aclReasmLen = static_cast<u16>(m_aclReasmLen + avail);
        } else {
            m_aclReasmLen    = 0;
            m_aclExpectedLen = 0;
            if (avail > sizeof(m_aclReasm)) {
                return;
            }
            memcpy(m_aclReasm, payload, avail);
            m_aclReasmLen = avail;
            if (m_aclReasmLen >= sizeof(L2capHeader)) {
                u16 l2Len = BT_READ_LE16(m_aclReasm);
                m_aclExpectedLen = static_cast<u16>(sizeof(L2capHeader) + l2Len);
            }
        }

        if (m_aclExpectedLen >= sizeof(L2capHeader) &&
            m_aclExpectedLen <= sizeof(m_aclReasm) &&
            m_aclReasmLen >= m_aclExpectedLen) {
            HandleL2capPdu(m_aclReasm, m_aclExpectedLen);
            m_aclReasmLen    = 0;
            m_aclExpectedLen = 0;
        }
#ifdef _XBOX
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_aclReasmLen    = 0;
        m_aclExpectedLen = 0;
        m_state          = BT_CONN_FAILED;
    }
#endif
}

bool BtStack::SendA2dpMediaPacket(const u8* sbcFrames, u16 sbcBytes, u8 frameCount, u32 pcmSamples) {
    if (!m_streamActive || m_aclHandle == 0 || m_avdtpMediaDcid == 0 ||
        !sbcFrames || sbcBytes == 0 || frameCount == 0 ||
        (17u + sbcBytes) > 640u) {
        return false;
    }

    u8 rtpAndSbc[704];
    // Cabecera RTP de 12 bytes (Big-Endian según RFC 3550 / A2DP)
    rtpAndSbc[0] = 0x80u; // V=2, P=0, X=0, CC=0
    rtpAndSbc[1] = 0x60u; // M=0, PT=96 (Dynamic SBC)
    rtpAndSbc[2] = static_cast<u8>((m_rtpSeqNum >> 8) & 0xFFu);
    rtpAndSbc[3] = static_cast<u8>(m_rtpSeqNum & 0xFFu);
    rtpAndSbc[4] = static_cast<u8>((m_rtpTimestamp >> 24) & 0xFFu);
    rtpAndSbc[5] = static_cast<u8>((m_rtpTimestamp >> 16) & 0xFFu);
    rtpAndSbc[6] = static_cast<u8>((m_rtpTimestamp >> 8) & 0xFFu);
    rtpAndSbc[7] = static_cast<u8>(m_rtpTimestamp & 0xFFu);
    rtpAndSbc[8]  = 0x36u;
    rtpAndSbc[9]  = 0x0Au;
    rtpAndSbc[10] = 0x2Du;
    rtpAndSbc[11] = 0x01u;
    // Cabecera payload SBC (1 byte): F=0 S=0 L=0 | NumFrames
    rtpAndSbc[12] = static_cast<u8>(frameCount & 0x0Fu);
    memcpy(&rtpAndSbc[13], sbcFrames, sbcBytes);

    ++m_rtpSeqNum;
    m_rtpTimestamp += pcmSamples;

    return SendL2capData(m_avdtpMediaDcid, rtpAndSbc, static_cast<u16>(13u + sbcBytes));
}

void BtStack::Tick(u32 elapsedMs) {
    BtHid_Tick(elapsedMs);
    BleHogp_Tick(elapsedMs);
    CtlTick(elapsedMs);

    if (m_bleEnabled) {
        const bool hogpActive = BleHogp_IsConnecting() || BleHogp_IsPadReady();
        const bool radioBusy = BtScanPolicy::RadioBusy(
            hogpActive, m_streamActive, m_brInquiryActive, m_hfp.IsScoConnected(),
            IsAudioBusy(), m_hidPendingConnect);
        if (radioBusy) {
            // No competir con A2DP/AVDTP/HFP, Inquiry BR/EDR ni paginas de
            // conexion: el escaneo LE se pausa y se reanuda cuando la radio
            // queda libre (con enfriamiento para no saturar el controlador).
            m_bleRetryMs = 0u;
            m_bleScanActiveMs = 0u;
            if (BleLink_IsScanning()) BleLink_StopScan();
        } else if (BleLink_IsScanning()) {
            // Ciclo de trabajo en reposo (4 s ON / 5 s OFF): mantiene deteccion
            // automatica de mandos BLE sin dejar el escaneo activo 100 % en Realtek.
            m_bleScanActiveMs += elapsedMs;
            if (BtScanPolicy::ShouldStopIdleBleScan(true, m_bleScanActiveMs)) {
                m_bleScanActiveMs = 0u;
                m_bleRetryMs = 0u;
                BleLink_StopScan();
            }
        } else {
            m_bleScanActiveMs = 0u;
            m_bleRetryMs += elapsedMs;
            if (BtScanPolicy::ShouldStartBle(m_bleEnabled, hogpActive, m_streamActive,
                                             m_brInquiryActive, m_hfp.IsScoConnected(),
                                             IsAudioBusy(), m_hidPendingConnect,
                                             false, m_bleRetryMs)) {
                m_bleRetryMs = 0u;
                m_bleScanActiveMs = 0u;
                BleLink_StartScan();
            }
        }
    }

    if (m_hidPendingConnect) {
        m_hidPendingMs += elapsedMs;
        if (m_hidPendingMs >= 15000u) {
            LogError("[BT-HID] Timeout esperando ACL con [%s].", m_hidPendingTarget.macStr);
            CancelHidPage();
        }
    }

    m_hfp.Tick(elapsedMs);
    if (m_hfp.ConsumeFallbackNeeded() && m_audioProfileMode == 1) {
        ShowConsoleNotification(LT(LT_BT_HFP_FALLBACK));
        SetAudioProfileMode(0);
    }

    // Recuperacion de creditos ACL. IMPORTANTE: debe ejecutarse tambien SIN
    // audio activo. El gate de creditos de SendL2capDataOnHandle se aplica a
    // TODO paquete ACL (incluidos los del mando HID). Si con varios mandos se
    // perdia un "Number of Completed Packets" y no habia A2DP sonando, el
    // contador quedaba clavado en el maximo, el gate bloqueaba para siempre
    // toda transmision HID y los mandos dejaban de responder (parecia un
    // congelamiento). Antes este bloque estaba dentro de `if (m_streamActive)`.
    // Con un pool LE negociado, un atasco exige HCI_Reset antes de liberar
    // creditos. Una respuesta ACL o un timeout no confirma espacio en el pool.
    {
        u16 h = 0u;
        const bool shared = m_leAclMode == HCI_LE_ACL_SHARED;
        const u16 got = m_credits.Tick(elapsedMs, h, !shared);
        const bool stalled = (shared && got != 0u) ||
            (m_leAclMode == HCI_LE_ACL_DEDICATED && m_leCredits.Tick(elapsedMs, h, false) != 0u);
        if (stalled && !m_aclResetNeeded) {
            m_aclResetNeeded = true;
            LogError("[BT-ACL] Creditos sin confirmar en h=0x%04X; se requiere HCI_Reset.",
                     static_cast<unsigned>(h));
        } else if (!shared && got > 0u && m_creditRecoveryLogs < 5u) {
            ++m_creditRecoveryLogs;
            LogInfo("[BT-ACL] Recuperacion de creditos ACL (inFlight=%u, stream=%d, h=0x%04X, quedan=%u)",
                    static_cast<unsigned>(got), m_streamActive ? 1 : 0,
                    static_cast<unsigned>(h), static_cast<unsigned>(m_credits.total));
        }
    }

    if (m_streamActive) {
        return;
    }

    if (m_incomingWaitAvdtp && m_aclHandle != 0u && !m_avdtpRequested) {
        m_incomingAvdtpWaitMs += elapsedMs;
        if (m_incomingAvdtpWaitMs >= 1200u) {
            m_incomingWaitAvdtp   = false;
            m_avdtpRequested      = true;
            m_state               = BT_CONN_L2CAP_AVDTP_OPENING;
            m_elapsedMs           = 0u;
            LogInfo("[BT-ACL] Sin senal HID entrante -> abriendo AVDTP para [%s].", m_aclPeerMac);
            SendL2capConnReq(L2CAP_PSM_AVDTP, L2CAP_SCID_AVDTP_SIG);
        }
    }

    if (m_state != BT_CONN_ACL_PENDING &&
        m_state != BT_CONN_L2CAP_SDP_OPENING &&
        m_state != BT_CONN_L2CAP_AVDTP_OPENING &&
        m_state != BT_CONN_AVDTP_SIGNALING) {
        return;
    }

    m_elapsedMs += elapsedMs;
    if (m_elapsedMs >= kBtConnectTimeoutMs) {
        LogError("[BT-ACL] Timeout esperando conexion/AVDTP con [%s] (estado=%d avdtp=%d).",
                 m_target.macStr,
                 static_cast<int>(m_state),
                 static_cast<int>(m_avdtpStage));
        CancelOrDisconnect();
        m_state = BT_CONN_FAILED;
        ShowConsoleNotification(LT(LT_BT_TIMEOUT));
    }
}
