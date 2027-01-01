// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "acl_credits.h"
#include "bt_hfp.h"
#include "bt_hid.h"
#include "bt_link_ctl.h"
#include "usb_bt_driver.h"
#include "usb_hci_core.h"

// Opcodes HCI Fase 2.3 (host-order; enviados en wire como Little-Endian vía BT_LE16)
static const u16 HCI_OP_CREATE_CONNECTION        = 0x0405u;
static const u16 HCI_OP_DISCONNECT               = 0x0406u;
// Cancela un page saliente cuando el dispositivo inicia la conexion entrante.
static const u16 HCI_OP_CREATE_CONNECTION_CANCEL = 0x0408u;
static const u16 HCI_OP_ACCEPT_CONN_REQ          = 0x0409u;
static const u16 HCI_OP_REJECT_CONN_REQ          = 0x040Au;
static const u16 HCI_OP_LINK_KEY_REQ_REPLY       = 0x040Bu;
static const u16 HCI_OP_LINK_KEY_REQ_NEG_REPLY   = 0x040Cu;
static const u16 HCI_OP_PIN_CODE_REQ_REPLY       = 0x040Du;
static const u16 HCI_OP_PIN_CODE_REQ_NEG_REPLY   = 0x040Eu;
static const u16 HCI_OP_AUTH_REQUESTED           = 0x0411u;
static const u16 HCI_OP_SET_CONN_ENCRYPTION      = 0x0413u;
static const u16 HCI_OP_IO_CAP_REQ_REPLY         = 0x042Bu;
static const u16 HCI_OP_USER_CONF_REQ_REPLY      = 0x042Cu;
static const u16 HCI_OP_REMOTE_NAME_REQUEST      = 0x0419u;
static const u16 HCI_OP_EXIT_SNIFF_MODE          = 0x0804u;
static const u16 HCI_OP_WRITE_LINK_POLICY        = 0x080Du;
static const u16 HCI_OP_WRITE_DEFAULT_LINK_POLICY = 0x080Fu;
static const u16 HCI_OP_WRITE_LOCAL_NAME         = 0x0C13u;
static const u16 HCI_OP_WRITE_SCAN_ENABLE        = 0x0C1Au;
static const u16 HCI_OP_WRITE_CLASS_OF_DEVICE    = 0x0C24u;
static const u16 HCI_OP_WRITE_LINK_SUPERVISION_TO = 0x0C37u;
static const u16 HCI_OP_WRITE_SSP_MODE           = 0x0C56u;
static const u16 HCI_OP_READ_BUFFER_SIZE         = 0x1005u;

// Eventos HCI de enlace, seguridad y energía
static const u8 HCI_EVT_CONN_COMPLETE            = 0x03u;
static const u8 HCI_EVT_CONN_REQ                 = 0x04u;
static const u8 HCI_EVT_DISCONN_COMPLETE         = 0x05u;
static const u8 HCI_EVT_AUTH_COMPLETE            = 0x06u;
static const u8 HCI_EVT_REMOTE_NAME_REQ_COMPLETE = 0x07u;
static const u8 HCI_EVT_ENCRYPTION_CHANGE        = 0x08u;
static const u8 HCI_EVT_CMD_STATUS               = 0x0Fu;
static const u8 HCI_EVT_HARDWARE_ERROR           = 0x10u;
static const u8 HCI_EVT_ROLE_CHANGE              = 0x12u;
static const u8 HCI_EVT_NUM_COMPLETED_PACKETS    = 0x13u;
static const u8 HCI_EVT_MODE_CHANGE              = 0x14u; // 0x14 = Mode Change en Core Spec 7.7.20
static const u8 HCI_EVT_PIN_CODE_REQ             = 0x16u;
static const u8 HCI_EVT_LINK_KEY_REQ             = 0x17u;
static const u8 HCI_EVT_LINK_KEY_NOTIFY          = 0x18u;
static const u8 HCI_EVT_MAX_SLOTS_CHANGE         = 0x1Bu;
static const u8 HCI_EVT_IO_CAP_REQ               = 0x31u;
static const u8 HCI_EVT_IO_CAP_RSP               = 0x32u;
static const u8 HCI_EVT_USER_CONF_REQ            = 0x33u;
static const u8 HCI_EVT_SIMPLE_PAIRING_COMPLETE  = 0x36u;

// L2CAP Signaling / PSM / Local CIDs sin colisión (rango 0x0050+)
static const u16 L2CAP_CID_SIGNALING             = 0x0001u;
static const u16 L2CAP_PSM_SDP                   = 0x0001u;
static const u16 L2CAP_PSM_AVDTP                 = 0x0019u;

static const u8 L2CAP_SIG_CMD_REJECT             = 0x01u;
static const u8 L2CAP_SIG_CONN_REQ               = 0x02u;
static const u8 L2CAP_SIG_CONN_RSP               = 0x03u;
static const u8 L2CAP_SIG_CONF_REQ               = 0x04u;
static const u8 L2CAP_SIG_CONF_RSP               = 0x05u;
static const u8 L2CAP_SIG_DISCONN_REQ            = 0x06u;
static const u8 L2CAP_SIG_DISCONN_RSP            = 0x07u;
static const u8 L2CAP_SIG_ECHO_REQ               = 0x08u;
static const u8 L2CAP_SIG_ECHO_RSP               = 0x09u;
static const u8 L2CAP_SIG_INFO_REQ               = 0x0Au;
static const u8 L2CAP_SIG_INFO_RSP               = 0x0Bu;

static const u16 L2CAP_SCID_SDP                  = 0x0050u;
static const u16 L2CAP_SCID_AVDTP_SIG            = 0x0051u;
static const u16 L2CAP_SCID_AVDTP_MEDIA          = 0x0052u;
static const u16 L2CAP_SCID_SDP_IN               = 0x0053u;

// Señalización AVDTP 1.3 (PSM=0x0019)
static const u8 AVDTP_SIG_DISCOVER               = 0x01u;
static const u8 AVDTP_SIG_GET_CAPABILITIES       = 0x02u;
static const u8 AVDTP_SIG_SET_CONFIGURATION      = 0x03u;
static const u8 AVDTP_SIG_GET_CONFIGURATION      = 0x04u;
static const u8 AVDTP_SIG_RECONFIGURE            = 0x05u;
static const u8 AVDTP_SIG_OPEN                   = 0x06u;
static const u8 AVDTP_SIG_START                  = 0x07u;
static const u8 AVDTP_SIG_CLOSE                  = 0x08u;
static const u8 AVDTP_SIG_SUSPEND                = 0x09u;
static const u8 AVDTP_SIG_ABORT                  = 0x0Au;
static const u8 AVDTP_SIG_GET_ALL_CAPABILITIES   = 0x0Cu;

static const u8 AVDTP_MSG_COMMAND                = 0x00u;
static const u8 AVDTP_MSG_RESPONSE_ACCEPT        = 0x02u;
static const u8 AVDTP_MSG_RESPONSE_REJECT        = 0x03u;

#pragma pack(push, 1)
struct HciAclHeader {
    u16 handleFlagsLe; // (handle & 0x0FFF) | (pb << 12) | (bc << 14) en LE
    u16 dataLenLe;     // longitud de carga L2CAP en LE
};

struct L2capHeader {
    u16 lenLe;         // longitud de payload tras cabecera L2CAP en LE
    u16 cidLe;         // Channel ID en LE
};

struct L2capSigHeader {
    u8  code;
    u8  id;
    u16 lenLe;
};

struct L2capConnReq {
    u16 psmLe;
    u16 scidLe;
};

struct L2capConnRsp {
    u16 dcidLe;
    u16 scidLe;
    u16 resultLe;
    u16 statusLe;
};

struct L2capConfigReq {
    u16 dcidLe;
    u16 flagsLe;
};

struct L2capConfigRsp {
    u16 scidLe;
    u16 flagsLe;
    u16 resultLe;
};
#pragma pack(pop)

enum BtConnState {
    BT_CONN_IDLE = 0,
    BT_CONN_ACL_PENDING,
    BT_CONN_ACL_OPEN,
    BT_CONN_L2CAP_SDP_OPENING,
    BT_CONN_L2CAP_AVDTP_OPENING,
    BT_CONN_L2CAP_READY,
    BT_CONN_AVDTP_SIGNALING,
    BT_CONN_A2DP_STREAMING,
    BT_CONN_FAILED,
    BT_CONN_HFP_ACTIVE,
    BT_CONN_HID_DETECTED   // periferico HID BT: HIDP es Fase 2, no se toca A2DP
};

enum AvdtpStage {
    AVDTP_STAGE_NONE = 0,
    AVDTP_STAGE_WAIT_DISCOVER,
    AVDTP_STAGE_WAIT_CAPS,
    AVDTP_STAGE_WAIT_SET_CONF,
    AVDTP_STAGE_WAIT_OPEN,
    AVDTP_STAGE_WAIT_MEDIA_L2CAP,
    AVDTP_STAGE_WAIT_START,
    AVDTP_STAGE_STREAMING,
    AVDTP_STAGE_SUSPENDED
};

struct BtStackTransport {
    bool (*sendHciCmd)(u16 opcode, const u8* params, u8 paramLen);
    bool (*sendAclData)(const u8* data, u16 len);
    bool (*sendHciCmdWait)(u16 opcode, const u8* params, u8 paramLen,
                           u8* outEvt, u16 outCap, u16* outLen,
                           unsigned int timeoutMs);
};

// Base Fase 2.3: conexión ACL, seguridad PIN/SSP, L2CAP SDP+AVDTP, señalización AVDTP
// y envío de tramas RTP/SBC por Bulk OUT.
class BtStack {
public:
    BtStack();

    void Reset();
    void ResetHidState();
    void BindTransport(const BtStackTransport& transport);
    void SetControllerBufferLimits(u16 maxAclDataLen, u16 totalAclPackets,
                                   HciLeAclMode leMode = HCI_LE_ACL_UNAVAILABLE,
                                   u16 leDataLen = 0u, u16 lePackets = 0u);
    // Calidad de audio A2DP: 0 = ruta validada (SBC joint, bp38), 1 = HQ.
    void SetAudioQuality(u8 quality);
    // BLE experimental (opt-in): escaneo LE. No afecta a BR/EDR si está off.
    void SetBleEnabled(bool enabled);
    bool IsBleEnabled() const { return m_bleEnabled; }
    void SetStoredLinkKey(const u8 bdAddr[6], const u8 linkKey[16]);
    void SetLocalBdAddr(const u8 bdAddr[6]);
    void ClearStoredLinkKey();
    void ClearStoredLinkKeyFor(const u8 bdAddr[6]);
    void SetSavedDeviceMeta(const u8 bdAddr[6], const char* name, u32 cod, u8 kind);
    void ClearSavedDeviceMeta(const u8 bdAddr[6]);
    void ClearAllSavedDeviceMeta();
    bool ConsumeNewLinkKey(u8 outBdAddr[6], u8 outLinkKey[16]);

    bool BeginConnection(const BtDiscoveredDevice& dev, bool manual = true);
    void CancelOrDisconnect();
    // Peticiones del usuario: cortan ese dispositivo (audio, mando o BLE), o cancelan su
    // intento, y lo dejan retenido: no vuelve solo hasta Conectar o hasta su boton.
    bool UserDisconnect(const u8 bdAddr[6]);
    void UserDisconnectAudio();
    u32  UserDisconnectPads();
    u32  CloseAll();                    // sin retener: se reinicia la consola o el adaptador
    bool IsClosingAny() const { return m_ctl.Any(); }
    // El adaptador ya puede recibir una conexion nueva con ese dispositivo.
    bool CanConnect(const u8 bdAddr[6]) const { return m_ctl.CanConnect(bdAddr); }
    const BtLinkCtl& LinkCtl() const { return m_ctl; }
    bool GetAudioPeer(u8 outAddr[6]) const {
        if (m_aclHandle == 0u && m_state != BT_CONN_ACL_PENDING) return false;
        memcpy(outAddr, m_aclHandle != 0u ? m_aclPeerAddr : m_target.bdAddr, 6);
        return true;
    }
    // 0 = sin enlace, 1 = abriendose, 2 = listo.
    int  LinkLevel(const u8 bdAddr[6]) const;
    void StopStreamOnError(const char* reason);

    void OnHciEvent(const u8* evt, u16 len);
    void OnAclPacket(const u8* data, u16 len);
    void Tick(u32 elapsedMs);
    // Marca si hay un HCI_Inquiry BR/EDR activo para que el escaneo BLE no se
    // solape ni compita por la radio/ACL.
    void SetInquiryActive(bool active);
    bool IsInquiryActive() const { return m_brInquiryActive; }
    bool IsAudioBusy() const {
        return m_streamActive || m_hfp.IsScoConnected() || m_state == BT_CONN_HFP_ACTIVE ||
               m_state == BT_CONN_ACL_PENDING || m_state == BT_CONN_L2CAP_AVDTP_OPENING ||
               m_state == BT_CONN_AVDTP_SIGNALING;
    }

    // Envía tramas SBC empaquetadas en RTP/AVDTP por el canal L2CAP Media (Bulk OUT).
    bool SendA2dpMediaPacket(const u8* sbcFrames, u16 sbcBytes, u8 frameCount, u32 pcmSamples);

    // Fase 2.4: Cambio de perfil A2DP Estéreo (0) <-> HFP/SCO Voz + Micrófono (1)
    void   SetAudioProfileMode(int mode);
    int    GetAudioProfileMode() const { return m_audioProfileMode; }
    bool   IsHfpActive() const { return m_hfp.IsHfpActive(); }
    bool   IsScoConnected() const { return m_hfp.IsScoConnected(); }
    u16    GetMicLevel() const { return m_hfp.GetMicLevel(); }
    size_t ReadMicPcm16(short* dst, size_t maxSamples) { return m_hfp.ReadMicPcm16(dst, maxSamples); }
    bool   SendRfcommL2capPayload(const u8* payload, u16 len);

    BtConnState GetState() const { return m_state; }
    bool        IsStreamActive() const { return m_streamActive; }
    bool        IsHidConnection() const { return m_hidDetected; }
    bool        CanSendMediaPacket() const;
    bool        HasSpareAclCredit() const;
    u16         GetMaxAclDataLen() const { return m_maxAclDataLen; }
    u16         GetRemoteMediaMtu() const { return m_remoteMediaMtu; }
    u16         GetAclCreditsAvailable() const {
        return (m_maxAclPackets > m_credits.total)
            ? static_cast<u16>(m_maxAclPackets - m_credits.total)
            : 0u;
    }
    u16         GetAclCreditsMax() const { return m_maxAclPackets; }
    u16         GetAudioAclHandle() const { return m_aclHandle; }
    u32         GetAclCompletedCount() const { return m_credits.completed; }
    // HCI_Reset hecho o adaptador retirado: ya no hay paquetes en vuelo.
    void        OnControllerReset();
    bool        NeedsAclReset() const { return m_aclResetNeeded; }
    // Devolver el credito cuando el paquete no llego al controlador.
    void        OnAclTxDropped(u16 aclHandle, bool deliveryUncertain = false);
    // Se descarto algun evento HCI (cola llena): puede faltar un aviso de completados.
    void        OnHciEventsLost() { m_credits.lossHint = true; }
    u16         GetRtpSeqNum() const { return m_rtpSeqNum; }
    u32         GetRtpTimestamp() const { return m_rtpTimestamp; }
    int         GetNegotiatedSampleRate() const { return m_sampleRate; }
    u8          GetNegotiatedBitpool() const { return m_bitpool; }
    u8          GetMinimumBitpool() const { return m_minBitpool; }
    void        SetMediaPacketUs(u32 us) { m_mediaPacketUs = us; }
    bool        IsJointStereo() const { return m_jointStereo; }
    u16         GetAclHandle() const { return m_aclHandle; }
    const char* GetTargetMac() const { return m_target.macStr; }
    const char* GetTargetName() const { return m_target.name; }

    // Puentes Multi-ACL para Fase 2 BT HID (no interfieren con A2DP/HFP)
    bool SendL2capDataOnHandle(u16 aclHandle, u16 remoteCid, const u8* payload, u16 payloadLen);
    bool SendL2capConnReqOnHandle(u16 aclHandle, u16 psm, u16 scid);
    bool SendL2capConnRspOnHandle(u16 aclHandle, u8 sigId, u16 dcid, u16 scid, u16 result, u16 status);
    bool SendL2capConfigReqOnHandle(u16 aclHandle, u16 dcid, bool includeMtu);
    bool SendL2capConfigRspOnHandle(u16 aclHandle, u8 sigId, u16 remoteCid);
    bool DisconnectAclHandle(u16 aclHandle);
    bool RequestAuthOnHandle(u16 aclHandle);

private:
    struct BtStoredLinkKey {
        bool valid;
        u8   bdAddr[6];
        u8   linkKey[16];
    };

    struct BtSavedMeta {
        bool valid;
        u8   bdAddr[6];
        char name[64];
        u32  cod;
        u8   kind;
    };

    struct BtNewLinkKeyItem {
        u8 bdAddr[6];
        u8 linkKey[16];
    };

    struct BtHidReasm {
        u16 aclHandle;
        u8  buf[768];
        u16 len;
        u16 expectedLen;
    };

    void HandleL2capPdu(const u8* pdu, u16 pduLen);
    void HandleHidL2capPdu(u16 aclHandle, const u8* pdu, u16 pduLen);
    void HandleL2capSignaling(const u8* sigData, u16 sigLen);
    void HandleSdpRequest(const u8* data, u16 len);
    void HandleAvdtpSignaling(const u8* data, u16 len);
    void CheckChannelsReady();
    void AccountLinkEvent(const u8* evt, u16 len);
    AclCredits& CreditsForHandle(u16 handle);
    bool CtlOnEvent(const u8* evt, u16 len);
    void CtlRun();
    void CtlTick(u32 elapsedMs);
    void CtlClose(u16 handle, const u8 bdAddr[6], bool le);
    void CloseLocal(u16 handle);
    void CancelHidPage();

    bool SendL2capData(u16 remoteCid, const u8* payload, u16 payloadLen);
    bool SendL2capSignalOnHandle(u16 aclHandle, u8 code, u8 sigId, const u8* payload, u16 payloadLen);
    bool SendL2capSignal(u8 code, u8 sigId, const u8* payload, u16 payloadLen);
    bool SendL2capConnReq(u16 psm, u16 scid);
    bool SendL2capConnRsp(u8 sigId, u16 dcid, u16 scid, u16 result, u16 status);
    bool SendL2capConfigReq(u16 dcid, bool includeMtu);
    bool SendL2capConfigRsp(u8 sigId, u16 remoteCid);

    int  FindLinkKeySlot(const u8 bdAddr[6]) const;
    int  FindSavedMetaSlot(const u8 bdAddr[6]) const;
    void RequestRemoteName(const u8 bdAddr[6]);
    void PromoteActiveAclToHid(u16 aclHandle, const u8* firstSigData, u16 firstSigLen);
    int  FindHidReasmSlot(u16 aclHandle) const;
    int  AllocHidReasmSlot(u16 aclHandle);
    void FreeHidReasmSlot(u16 aclHandle);

    bool SendAvdtpCommand(u8 sigId, const u8* params, u16 paramsLen);
    bool SendAvdtpResponse(u8 txLabel, u8 msgType, u8 sigId, const u8* params, u16 paramsLen);

    BtStackTransport   m_transport;
    BtConnState        m_state;
    bool               m_manualConnect;
    bool               m_bleEnabled;
    AvdtpStage         m_avdtpStage;
    BtDiscoveredDevice m_target;
    u16                m_aclHandle;
    u16                m_sdpDcid;
    u16                m_sdpInDcid;
    u16                m_avdtpSigDcid;
    u16                m_avdtpMediaDcid;
    u16                m_rfcommDcid;
    bool               m_sdpLocalConf;
    bool               m_sdpRemoteConf;
    bool               m_sdpOpen;
    bool               m_sdpInLocalConf;
    bool               m_sdpInRemoteConf;
    bool               m_avdtpSigLocalConf;
    bool               m_avdtpSigRemoteConf;
    bool               m_avdtpSigOpen;
    bool               m_mediaLocalConf;
    bool               m_mediaRemoteConf;
    bool               m_mediaOpen;
    bool               m_rfcommLocalConf;
    bool               m_rfcommRemoteConf;
    bool               m_rfcommOpen;
    bool               m_rfcommRequested;
    bool               m_avdtpRequested;
    bool               m_authPendingForL2cap;
    bool               m_streamActive;
    bool               m_hidDetected;
    bool               m_hidNoticeLogged;
    int                m_audioProfileMode;
    BtHfpSession       m_hfp;

    u16                m_maxAclDataLen;
    u16                m_maxAclPackets;
    u16                m_remoteMediaMtu;
    AclCredits         m_credits;
    AclCredits         m_leCredits;
    HciLeAclMode       m_leAclMode;
    u16                m_leAclHandle;
    u16                m_maxLeAclDataLen;
    u16                m_maxLeAclPackets;
    bool               m_aclResetNeeded;
    BtLinkCtl          m_ctl;
    u32                m_creditRecoveryLogs;
    u8                 m_l2capTxErrLogCount;

    u8                 m_localSeid;
    u8                 m_remoteSeid;
    int                m_sampleRate;
    u8                 m_bitpool;
    u8                 m_minBitpool;
    u32                m_mediaPacketUs;     // duracion de un paquete de audio; 0: sin saber
    bool               m_jointStereo;
    u8                 m_audioQuality;
    u16                m_rtpSeqNum;
    u32                m_rtpTimestamp;

    u8                 m_nextSigId;
    u8                 m_nextAvdtpTx;
    u32                m_elapsedMs;
    u16                m_aclRxLogged;

    u8                 m_aclReasm[512];
    u16                m_aclReasmLen;
    u16                m_aclReasmHandle;
    u16                m_aclExpectedLen;

    static const int   kMaxLinkKeys = 16;
    BtStoredLinkKey    m_linkKeys[16];
    BtSavedMeta        m_savedMeta[16];
    u8                 m_linkKeyCursor;
    static const int   kNewLinkKeyCap = 8;
    BtNewLinkKeyItem   m_newLinkKeyRing[8];
    u8                 m_newLinkKeyHead;
    u8                 m_newLinkKeyTail;
    bool               m_authRetriedAfterKeyClear;
    bool               m_encryptionEnabled;
    bool               m_incomingWaitAvdtp;
    u32                m_incomingAvdtpWaitMs;
    u32                m_bleRetryMs;
    u32                m_bleScanActiveMs;
    bool               m_brInquiryActive;
    u32                m_lastDiagBadAcl;

    BtDiscoveredDevice m_hidPendingTarget;
    bool               m_hidPendingConnect;
    u32                m_hidPendingMs;
    u8                 m_pendingInAddr[6];
    u32                m_pendingInCod;
    u8                 m_aclPeerAddr[6];
    char               m_aclPeerMac[18];
    u8                 m_localBdAddr[6];
    BtHidReasm         m_hidReasm[BT_HID_MAX_SLOTS];
};
