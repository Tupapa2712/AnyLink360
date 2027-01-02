// SPDX-License-Identifier: GPL-3.0-or-later
#include "bt_hid.h"
#include "pad_snapshot.h"
#include "anylink_time.h"
#include "remap.h"
#include "periph.h"
#include "xinput_virtual.h"
#include "logger.h"
#include "lang.h"
#include "utf8_wide.h"
#include "kbm_map.h"
#include "sbc_encoder.h"
#include "audio_capture.h"
#include "wii_calib.h"
#include "wii_ext.h"
#include "pad_modes.h"
#include "pad_map.h"
#include "title_profile.h"
#include "device_report.h"
#include "rumble_radio.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#else
#include <windows.h>
#endif

namespace {

static inline u16 HidLe16(u16 v) {
    return static_cast<u16>((v >> 8) | (v << 8));
}

static inline u16 HidReadLe16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

static inline u16 HidReadBe16(const u8* p) {
    return static_cast<u16>((static_cast<u16>(p[0]) << 8) | static_cast<u16>(p[1]));
}

enum BtHidStage {
    BTHID_STAGE_IDLE = 0,
    BTHID_STAGE_WAIT_INCOMING,
    BTHID_STAGE_SDP_OPENING,
    BTHID_STAGE_SDP_QUERY,
    BTHID_STAGE_AUTH_WAIT,
    BTHID_STAGE_CTRL_OPENING,
    BTHID_STAGE_INTR_OPENING,
    BTHID_STAGE_READY
};

static const u16 L2CAP_CID_SIG      = 0x0001u;
static const u16 L2CAP_PSM_SDP_UUID = 0x0001u;

static const u8 SIG_CMD_REJECT  = 0x01u;
static const u8 SIG_CONN_REQ    = 0x02u;
static const u8 SIG_CONN_RSP    = 0x03u;
static const u8 SIG_CONF_REQ    = 0x04u;
static const u8 SIG_CONF_RSP    = 0x05u;
static const u8 SIG_DISCONN_REQ = 0x06u;
static const u8 SIG_DISCONN_RSP = 0x07u;
static const u8 SIG_ECHO_REQ    = 0x08u;
static const u8 SIG_ECHO_RSP    = 0x09u;
static const u8 SIG_INFO_REQ    = 0x0Au;
static const u8 SIG_INFO_RSP    = 0x0Bu;

#pragma pack(push, 1)
struct BtHidSigHdr {
    u8  code;
    u8  id;
    u16 lenLe;
};
struct BtHidConnReq {
    u16 psmLe;
    u16 scidLe;
};
struct BtHidConnRsp {
    u16 dcidLe;
    u16 scidLe;
    u16 resultLe;
    u16 statusLe;
};
struct BtHidConfReq {
    u16 dcidLe;
    u16 flagsLe;
};
struct BtHidConfRsp {
    u16 scidLe;
    u16 flagsLe;
    u16 resultLe;
};
#pragma pack(pop)

struct BtHidSlot {
    volatile LONG active;
    volatile LONG ready;
    volatile LONG padSeq;
    volatile LONG reports;
    volatile LONG battery;
    volatile LONG lastReportMs;

    BtHidStage stage;
    u32        stageElapsedMs;
    bool       initiator;
    u8         chRetry;   // reintentos de apertura de canales L2CAP HID

    u16 aclHandle;
    u8  bdAddr[6];
    char macStr[18];
    char remoteName[64];
    char displayName[48];
    u32 classOfDevice;

    u16 sdpDcid;
    u16 ctrlDcid;
    u16 intrDcid;
    bool sdpLocalConf;
    bool sdpRemoteConf;
    bool ctrlLocalConf;
    bool ctrlRemoteConf;
    bool intrLocalConf;
    bool intrRemoteConf;
    bool ctrlRequested;
    bool intrRequested;
    bool handshakeSent;
    bool handshakePending; // no salio entero (creditos ACL llenos): lo repite BtHid_Tick
    u8   handshakeTries;
    u32  handshakeRetryMs;
    bool wakeProbeSent;
    bool rawLogged;
    bool authRequested;
    bool authDone;
    bool sspDone;
    bool encrypted;
    bool authRetryPending;
    bool sdpInAccepted;
    bool savedNotified;
    u32  sspElapsedMs;
    u8   securityRetries;
    u8   prevGuide;
    u8   lastPlayer;
    u8   rumblePkt;
    u16  lastLeftMotor;   // ultima vibracion entregada
    u16  lastRightMotor;
    u32  readyElapsedMs;
    RadioRumble rumble;
    u8   switchFull;      // ya llego algun informe 0x30 (modo completo)
    u32  switchRetryMs;   // ultimo reintento del subcomando 0x03 0x30

    // Wii Remote + Nunchuk: calibracion del stick (#63).
    WiiStickCal wiiCal;
    u8   wiiHasCal;
    u8   wiiCalPending;
    u8   wiiCalTries;
    u8   wiiCalGot;       // bit 0 = bytes 0..15, bit 1 = bytes 16..31
    u8   wiiCalBuf[32];
    u32  wiiCalReqMs;
    u8   wiiCalLive;      // leida del mando en esta conexion, no del archivo
    u8   wiiLinkOn;
    WiiLink   wiiLink;
    WiiCalSet wiiSet;
    WiiMotion wiiMotion;
    u16  mapTag;          // distingue dos mandos iguales en los mapeos

    volatile LONG guideLatched;
    volatile LONG targetLeftMotor;
    volatile LONG targetRightMotor;
    volatile LONG targetPlayer;
    volatile LONG rumblePending;

    u16  sdpTxId;
    u8   sdpContRounds;
    u8   sdpContLen;
    u8   sdpCont[18];
    u16  sdpLen;
    u8   sdpBuf[1024];

    HidDeviceInfo info;
    HidPadState   pad;
    HidKeyboardState keyboard;
    HidMouseState    mouse;
};

struct BtHidPairedItem {
    u8   bdAddr[6];
    char macStr[18];
    char name[64];
    u32  cod;
};

static const int      kPairedRingCap = 8;
static BtHidPairedItem g_pairedRing[kPairedRingCap];
static u8             g_pairedHead = 0u;
static u8             g_pairedTail = 0u;

static BtHidTransport g_tr;

// Audio por jack DS4 por Bluetooth (experimental): SBC 32 kHz en el informe 0x11.
static AudioCapture* g_btAudioCapture = NULL;
static volatile LONG g_btDs4AudioEnabled = 0;
static SbcEncoder    g_btDs4Sbc;
static bool          g_btDs4SbcConfigured = false;
static DWORD         g_lastDs4AudioMs = 0;
static BtHidSlot      g_slots[BT_HID_MAX_SLOTS];
static volatile LONG  g_generation = 0;
static volatile LONG  g_guideLatched = 0;

// Contadores de diagnostico por slot; sobreviven a la desconexion.
static volatile LONG  g_diagConnects[BT_HID_MAX_SLOTS];
static volatile LONG  g_diagSnapFails[BT_HID_MAX_SLOTS];

// Calibraciones guardadas en <carpeta de config>\wii_calib.bin. Solo el hilo
// BT lee y escribe el archivo.
static char        g_calibDir[260] = "";
static WiiCalTable g_calib;
static bool        g_calibLoaded = false;

static bool ReadCalibFile(const char* name) {
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\%s", g_calibDir, name);
    path[sizeof(path) - 1u] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    u8 buf[kWiiCalFileMax + 1];
    const size_t n = fread(buf, 1u, sizeof(buf), f);
    fclose(f);
    if (!WiiCalib_Parse(buf, n, g_calib)) {
        LogError("[BT-HID] wii_calib.bin ignorado: formato o CRC no validos.");
    }
    return true;
}

static void LoadCalibOnce() {
    if (g_calibLoaded || g_calibDir[0] == '\0') return;
    g_calibLoaded = true;
    // El .tmp solo queda si se corto el guardado entre borrar y renombrar.
    if (!ReadCalibFile("wii_calib.bin")) ReadCalibFile("wii_calib.tmp");
}

static void SaveCalib() {
    if (g_calibDir[0] == '\0') return;
    char path[300];
    char tmp[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\wii_calib.bin", g_calibDir);
    _snprintf(tmp, sizeof(tmp) - 1u, "%s\\wii_calib.tmp", g_calibDir);
    path[sizeof(path) - 1u] = '\0';
    tmp[sizeof(tmp) - 1u] = '\0';
    u8 buf[kWiiCalFileMax];
    const size_t n = WiiCalib_Serialize(g_calib, buf, sizeof(buf));
    FILE* f = (n != 0u) ? fopen(tmp, "wb") : NULL;
    bool ok = false;
    if (f) {
        ok = fwrite(buf, 1u, n, f) == n && fflush(f) == 0;
        if (fclose(f) != 0) ok = false;
    }
    if (ok) {
        remove(path);
        ok = rename(tmp, path) == 0;
    }
    if (!ok) LogError("[BT-HID] No se pudo guardar wii_calib.bin.");
}

// Lectura de 32 bytes del registro 0xA40020 (salida 0x17).
static void RequestWiiCalib(BtHidSlot& s) {
    if (!g_tr.sendL2capData || s.intrDcid == 0u) return;
    const u8 rumbleBit = (s.lastLeftMotor > 0u || s.lastRightMotor > 0u) ? 0x01u : 0x00u;
    const u8 req[8] = { 0xA2u, 0x17u, static_cast<u8>(0x04u | rumbleBit),
                        0xA4u, 0x00u, 0x20u, 0x00u, 0x20u };
    s.wiiCalPending = 1u;
    s.wiiCalGot = 0u;
    ++s.wiiCalTries;
    s.wiiCalReqMs = AnyLink_NowMs();
    g_tr.sendL2capData(s.aclHandle, s.intrDcid, req, sizeof(req));
}

static void StartWiiCalib(int idx, BtHidSlot& s) {
    LoadCalibOnce();
    const int known = WiiCalib_Find(g_calib, s.bdAddr);
    if (known >= 0) {
        // Vale mientras llega la lectura nueva.
        s.wiiCal = g_calib.cal[known];
        s.wiiHasCal = 1u;
    }
    s.wiiCalTries = 0u;
    RequestWiiCalib(s);
    LogInfo("[BT-HID] slot %d Wii: leyendo calibracion del Nunchuk (guardada=%d).",
            idx, known >= 0 ? 1 : 0);
}

static const char* WiiExtName(u8 ext) {
    static const char* const k[7] = { "sin identificar", "ninguna", "Nunchuk", "Classic Controller",
                                      "Classic Controller Pro", "Wii U Pro", "desconocida (se ignora)" };
    return ext < 7u ? k[ext] : "?";
}

static void OnWiiExtChanged(int idx, BtHidSlot& s) {
    const u8 ext = s.wiiLink.ext;
    if (ext == WII_EXT_PENDING) return;
    LogInfo("[BT-HID] slot %d Wii: extension %s.", idx, WiiExtName(ext));
    WiiExt_ResetCal(s.wiiSet);
    memset(&s.wiiMotion, 0, sizeof(s.wiiMotion));
    if (ext == WII_EXT_NUNCHUK) {
        if (!s.wiiHasCal) {
            const int known = WiiCalib_Find(g_calib, s.bdAddr);
            if (known >= 0) {
                s.wiiCal = g_calib.cal[known];
                s.wiiHasCal = 1u;
            }
        }
    } else {
        s.wiiHasCal = 0u;
        s.wiiCalLive = 0u;
        s.wiiCalPending = 0u;
    }
}

// Un paquete por vuelta. Las respuestas llegan por HandleHidIntrData.
static void ServiceWiiLink(int idx, BtHidSlot& s, u32 now) {
    if (!s.wiiLinkOn || s.info.family != HID_FAMILY_WII_REMOTE || !g_tr.sendL2capData || s.intrDcid == 0u) return;
    WiiLink& l = s.wiiLink;
    if (l.step == WII_STEP_EXTCAL && !l.waiting && !l.modeDirty) {
        if (s.wiiCalPending) return;            // la lectura del saludo sigue en marcha
        if (s.wiiCalLive) WiiLink_ExtCalDone(l, now);
    }
    u8 out[23];
    const u8 n = WiiLink_Next(l, now, s.lastLeftMotor > 0u || s.lastRightMotor > 0u, out);
    if (n == 0u) return;
    if (l.step == WII_STEP_EXTCAL && !l.modeDirty) {
        s.wiiCalPending = 1u;
        s.wiiCalGot = 0u;
        s.wiiCalTries = 2u;                     // los reintentos los lleva WiiLink
        s.wiiCalReqMs = now;
    }
    const bool ok = g_tr.sendL2capData(s.aclHandle, s.intrDcid, out, n);
    if (!ok && l.step == WII_STEP_EXTCAL && !l.modeDirty) s.wiiCalPending = 0u;
    WiiLink_Sent(l, now, ok);
    (void)idx;
}

static void HandleWiiCalibReply(int idx, BtHidSlot& s, int err, u16 addr, const u8* data, int size);

static void HandleWiiReadReply(int idx, BtHidSlot& s, const u8* rep, u16 len) {
    u16 addr = 0u;
    const u8* data = NULL;
    int size = 0;
    const int err = WiiCalib_ParseReadReply(rep, len, addr, data, size);
    if (err < 0) return;
    const u32 now = AnyLink_NowMs();
    if (addr == 0x00FAu) {
        const u8 before = s.wiiLink.ext;
        const u32 ev = WiiLink_OnId(s.wiiLink, err, data, size, now);
        if (ev & WII_EV_EXT_CHANGED) OnWiiExtChanged(idx, s);
        if (err == 0 && size >= 6 && s.wiiLink.ext == WII_EXT_OTHER && before != WII_EXT_OTHER) {
            LogInfo("[BT-HID] slot %d Wii: identificador %02X %02X %02X %02X %02X %02X.", idx,
                    data[0], data[1], data[2], data[3], data[4], data[5]);
        }
        return;
    }
    if (addr == 0x0016u) {
        if (err == 0 && size >= 10 && WiiAccel_EepromChecksumOk(data) &&
            WiiAccel_ParseCal(data, s.wiiSet.accel)) s.wiiSet.hasAccel = 1u;
        WiiLink_AccelDone(s.wiiLink, now);
        return;
    }
    HandleWiiCalibReply(idx, s, err, addr, data, size);
    if (!s.wiiCalPending) WiiLink_ExtCalDone(s.wiiLink, now);
}

static void HandleWiiCalibReply(int idx, BtHidSlot& s, int err, u16 addr, const u8* data, int size) {
    if (!s.wiiCalPending) return;
    if (err != 0) {
        // Sin extension (7) o registro inexistente: centro 128 y rango de siempre.
        s.wiiCalPending = 0u;
        s.wiiHasCal = 0u;
        LogInfo("[BT-HID] slot %d Wii: sin calibracion de Nunchuk (error %d); valores por defecto.",
                idx, err);
        return;
    }
    if ((addr != 0x0020u && addr != 0x0030u) || size != kWiiCalBlockSize) return;
    const int half = (addr == 0x0020u) ? 0 : 1;
    memcpy(s.wiiCalBuf + half * kWiiCalBlockSize, data, kWiiCalBlockSize);
    s.wiiCalGot = static_cast<u8>(s.wiiCalGot | (1u << half));
    if (s.wiiCalGot != 3u) return;
    s.wiiCalPending = 0u;
    WiiStickCal cal;
    const u8* block = s.wiiCalBuf;
    if (!WiiCalib_ParseBlock(block, cal)) {
        block += kWiiCalBlockSize; // copia de respaldo
        if (!WiiCalib_ParseBlock(block, cal)) {
            s.wiiHasCal = 0u;
            LogInfo("[BT-HID] slot %d Wii: calibracion de Nunchuk no valida; valores por defecto.", idx);
            return;
        }
    }
    s.wiiCal = cal;
    s.wiiHasCal = 1u;
    s.wiiCalLive = 1u;
    if (WiiAccel_ParseCal(block, s.wiiSet.extAccel)) s.wiiSet.hasExtAccel = 1u;
    LogInfo("[BT-HID] slot %d Wii: calibracion Nunchuk X=%u/%u/%u Y=%u/%u/%u checksum=%d.",
            idx, static_cast<unsigned>(cal.xMin), static_cast<unsigned>(cal.xCtr),
            static_cast<unsigned>(cal.xMax), static_cast<unsigned>(cal.yMin),
            static_cast<unsigned>(cal.yCtr), static_cast<unsigned>(cal.yMax),
            WiiCalib_ChecksumOk(block) ? 1 : 0);
    if (WiiCalib_Upsert(g_calib, s.bdAddr, cal)) SaveCalib();
}

static void PushPairedDevice(const BtHidSlot& s) {
    if (s.macStr[0] == '\0') return;
    const u8 next = static_cast<u8>((g_pairedHead + 1u) % static_cast<u8>(kPairedRingCap));
    if (next == g_pairedTail) {
        g_pairedTail = static_cast<u8>((g_pairedTail + 1u) % static_cast<u8>(kPairedRingCap));
    }
    BtHidPairedItem& it = g_pairedRing[g_pairedHead];
    memcpy(it.bdAddr, s.bdAddr, 6);
    _snprintf(it.macStr, sizeof(it.macStr) - 1, "%s", s.macStr);
    it.macStr[sizeof(it.macStr) - 1] = '\0';
    const char* useName = (s.remoteName[0] != '\0') ? s.remoteName : s.displayName;
    _snprintf(it.name, sizeof(it.name) - 1, "%s", useName ? useName : s.macStr);
    it.name[sizeof(it.name) - 1] = '\0';
    it.cod = (s.classOfDevice != 0u) ? s.classOfDevice : 0x002508u;
    g_pairedHead = next;
}

static bool ContainsNoCaseAscii(const char* haystack, const char* needle) {
    if (!haystack || !needle || needle[0] == '\0') return false;
    const size_t n = strlen(needle);
    for (const char* p = haystack; *p != '\0'; ++p) {
        size_t i = 0;
        while (i < n && p[i] != '\0') {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) break;
            ++i;
        }
        if (i == n) return true;
    }
    return false;
}

static bool IsIpegaPad(const BtHidSlot& s) {
    return s.info.brand == HID_BRAND_IPEGA || s.info.vid == 0x1949u ||
           ContainsNoCaseAscii(s.remoteName, "ipega") ||
           ContainsNoCaseAscii(s.remoteName, "PG-");
}

static void ApplyCodKind(BtHidSlot& s) {
    // iPega suele anunciar Class of Device de teclado aunque sea un mando.
    // Nunca degradarlo a teclado.
    if (IsIpegaPad(s)) {
        s.info.kind = HID_KIND_GAMEPAD;
        s.info.family = HID_FAMILY_GENERIC;
        s.info.protocol = HID_PROTO_ANDROID;
        s.info.brand = HID_BRAND_IPEGA;
        return;
    }
    // Si el descriptor HID ya confirmo un gamepad, el Class of Device no puede
    // degradarlo a teclado/raton. Muchos iPega/clones anuncian CoD de teclado.
    if (s.info.fieldCount > 0u && s.info.kind == HID_KIND_GAMEPAD) {
        return;
    }
    // BT360 identifica el mando por VID/PID/nombre, no por Class of Device.
    // Muchos clones (GameSir en modo DS4, "Wireless Controller", etc.) anuncian
    // CoD de teclado aunque sean mandos: nunca degradar un mando ya identificado.
    const bool knownPad = (s.info.family != HID_FAMILY_GENERIC) ||
                          (s.info.brand != HID_BRAND_GENERIC);
    if (knownPad && s.info.kind == HID_KIND_GAMEPAD) {
        return;
    }
    if (s.classOfDevice == 0u) return;
    const u32 major = (s.classOfDevice >> 8) & 0x1Fu;
    if (major != 0x05u) return;
    // Un nombre que delata mando/control (iPega, PG-, GameSir, 8BitDo,
    // Gamepad, Controller...) no debe degradarse a teclado/raton aunque el CoD
    // del periferico anuncie teclado (muy comun en clones iPega/hibridos).
    if (ContainsNoCaseAscii(s.remoteName, "gamepad") ||
        ContainsNoCaseAscii(s.remoteName, "game pad") ||
        ContainsNoCaseAscii(s.remoteName, "controller") ||
        ContainsNoCaseAscii(s.remoteName, "joystick") ||
        ContainsNoCaseAscii(s.remoteName, "ipega") ||
        ContainsNoCaseAscii(s.remoteName, "PG-") ||
        ContainsNoCaseAscii(s.remoteName, "gamesir") ||
        ContainsNoCaseAscii(s.remoteName, "easysmx") ||
        ContainsNoCaseAscii(s.remoteName, "x05") ||
        ContainsNoCaseAscii(s.remoteName, "direwolf") ||
        ContainsNoCaseAscii(s.remoteName, "8bitdo") ||
        ContainsNoCaseAscii(s.remoteName, "dualshock") ||
        ContainsNoCaseAscii(s.remoteName, "dualsense") ||
        ContainsNoCaseAscii(s.remoteName, "playstation") ||
        ContainsNoCaseAscii(s.remoteName, "xbox") ||
        ContainsNoCaseAscii(s.remoteName, "pro controller") ||
        ContainsNoCaseAscii(s.remoteName, "switch")) {
        s.info.kind = HID_KIND_GAMEPAD;
        return;
    }
    const u32 minor = (s.classOfDevice >> 2) & 0x3Fu;
    if (minor == 0x10u || minor == 0x30u) {
        s.info.kind = HID_KIND_KEYBOARD;
        s.info.family = HID_FAMILY_GENERIC;
        s.info.protocol = HID_PROTO_GENERIC;
        s.info.brand = HID_BRAND_GENERIC;
        s.info.model = HID_MODEL_GENERIC;
        s.info.hasReportIds = 1u;
    } else if (minor == 0x20u || minor == 0x28u) {
        s.info.kind = HID_KIND_MOUSE;
        s.info.family = HID_FAMILY_GENERIC;
        s.info.protocol = HID_PROTO_GENERIC;
        s.info.brand = HID_BRAND_GENERIC;
        s.info.model = HID_MODEL_GENERIC;
        s.info.hasReportIds = 1u;
    }
}

static void InferProfileFromName(const char* name, HidDeviceInfo& info) {
    memset(&info, 0, sizeof(info));
    info.kind     = HID_KIND_GAMEPAD;
    info.brand    = HID_BRAND_GENERIC;
    info.model    = HID_MODEL_GENERIC;
    info.protocol = HID_PROTO_GENERIC;
    info.family   = HID_FAMILY_GENERIC;

    if (!name || name[0] == '\0') return;

    if (ContainsNoCaseAscii(name, "DualSense")) {
        info.brand    = HID_BRAND_SONY;
        info.model    = HID_MODEL_PS5_DUALSENSE;
        info.protocol = HID_PROTO_PS5;
        info.family   = HID_FAMILY_PS5;
        info.vid      = 0x054Cu;
        info.pid      = 0x0CE6u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "Wireless Controller") ||
               ContainsNoCaseAscii(name, "DualShock 4")) {
        info.brand    = HID_BRAND_SONY;
        info.model    = HID_MODEL_PS4_DS4;
        info.protocol = HID_PROTO_PS4;
        info.family   = HID_FAMILY_PS4;
        info.vid      = 0x054Cu;
        info.pid      = 0x09CCu;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "PLAYSTATION") ||
               ContainsNoCaseAscii(name, "DualShock 3") ||
               ContainsNoCaseAscii(name, "SIXAXIS")) {
        info.brand    = HID_BRAND_SONY;
        info.model    = HID_MODEL_PS3_DS3;
        info.protocol = HID_PROTO_PS3;
        info.family   = HID_FAMILY_PS3;
        info.vid      = 0x054Cu;
        info.pid      = 0x0268u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "RVL-CNT-01-UC")) {
        // Wii U Pro Controller: habla como un Wii Remote con la extension fija.
        info.brand    = HID_BRAND_NINTENDO;
        info.model    = HID_MODEL_WIIU_PRO;
        info.protocol = HID_PROTO_GENERIC;
        info.family   = HID_FAMILY_WII_REMOTE;
        info.vid      = 0x057Eu;
        info.pid      = 0x0330u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "RVL-CNT-01")) {
        info.brand    = HID_BRAND_NINTENDO;
        info.model    = HID_MODEL_WII_REMOTE;
        info.protocol = HID_PROTO_GENERIC;
        info.family   = HID_FAMILY_WII_REMOTE;
        info.vid      = 0x057Eu;
        info.pid      = 0x0306u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "Wii Remote") ||
               ContainsNoCaseAscii(name, "Wiimote")) {
        info.brand    = HID_BRAND_NINTENDO;
        info.model    = HID_MODEL_WII_REMOTE;
        info.protocol = HID_PROTO_GENERIC;
        info.family   = HID_FAMILY_WII_REMOTE;
        info.vid      = 0x057Eu;
        info.pid      = 0x0306u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "Pro Controller") ||
               ContainsNoCaseAscii(name, "Joy-Con")) {
        info.brand    = HID_BRAND_NINTENDO;
        info.model    = ContainsNoCaseAscii(name, "Joy-Con") ? HID_MODEL_JOYCON : HID_MODEL_SWITCH_PRO;
        info.protocol = HID_PROTO_SWITCH;
        info.family   = HID_FAMILY_SWITCH_PRO;
        info.vid      = 0x057Eu;
        info.pid      = 0x2009u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "Xbox Wireless") ||
               ContainsNoCaseAscii(name, "Xbox Elite") ||
               ContainsNoCaseAscii(name, "Xbox One") ||
               ContainsNoCaseAscii(name, "Xbox Series")) {
        info.brand    = HID_BRAND_MICROSOFT;
        info.model    = HID_MODEL_XBOX_SERIES;
        info.protocol = HID_PROTO_GIP;
        info.family   = HID_FAMILY_XBOX_BT;
        info.vid      = 0x045Eu;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "Vader") ||
               ContainsNoCaseAscii(name, "Flydigi") ||
               ContainsNoCaseAscii(name, "Direwolf") ||
               ContainsNoCaseAscii(name, "APEX")) {
        // Vader 4 Pro por Bluetooth (D7D7:0041): DInput de 15 bytes. El
        // reporte BLE/HOGP se decodifica ademas con su Report Map; aqui se
        // cubre el caso de un enlace HID clasico con el mismo nombre.
        info.brand    = HID_BRAND_GENERIC;
        info.model    = HID_MODEL_GENERIC;
        info.protocol = HID_PROTO_GENERIC;
        info.family   = HID_FAMILY_FLYDIGI;
        info.vid      = 0xD7D7u;
        info.pid      = 0x0041u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "Xiaomi") ||
               ContainsNoCaseAscii(name, "Mi Gamepad") ||
               ContainsNoCaseAscii(name, "Mi Bluetooth")) {
        info.brand    = HID_BRAND_GENERIC;
        info.model    = HID_MODEL_ANDROID;
        info.protocol = HID_PROTO_ANDROID;
        info.vid      = 0x2717u;
        info.pid      = 0x3144u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "GameSir") ||
               ContainsNoCaseAscii(name, "ipega") ||
               ContainsNoCaseAscii(name, "PG-") ||
               ContainsNoCaseAscii(name, "ShanWan") ||
               ContainsNoCaseAscii(name, "Mocute") ||
               ContainsNoCaseAscii(name, "Xbox")) {
        if (ContainsNoCaseAscii(name, "GameSir")) info.brand = HID_BRAND_GAMESIR;
        else if (ContainsNoCaseAscii(name, "ipega") || ContainsNoCaseAscii(name, "PG-")) info.brand = HID_BRAND_IPEGA;
        else if (ContainsNoCaseAscii(name, "ShanWan")) info.brand = HID_BRAND_BROOK;
        else info.brand = HID_BRAND_GENERIC;
        info.model    = HID_MODEL_ANDROID;
        info.protocol = HID_PROTO_ANDROID;
        info.vid      = (info.brand == HID_BRAND_GAMESIR) ? 0x3537u
                      : ((info.brand == HID_BRAND_IPEGA) ? 0x1949u
                      : ((info.brand == HID_BRAND_BROOK) ? 0x2563u : 0u));
    } else if (ContainsNoCaseAscii(name, "PLAYSTATION") ||
               ContainsNoCaseAscii(name, "PS3") ||
               ContainsNoCaseAscii(name, "DualShock 3") ||
               ContainsNoCaseAscii(name, "SIXAXIS")) {
        info.brand    = HID_BRAND_SONY;
        info.model    = HID_MODEL_PS3_DS3;
        info.protocol = HID_PROTO_PS3;
        info.family   = HID_FAMILY_PS3;
        info.vid      = 0x054Cu;
        info.pid      = 0x0268u;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "EasySMX") ||
               ContainsNoCaseAscii(name, "X05")) {
        info.brand    = HID_BRAND_GENERIC;
        info.model    = HID_MODEL_ANDROID;
        info.protocol = HID_PROTO_ANDROID;
        info.vid      = 0x20BCu;
        info.hasReportIds = 1u;
    } else if (ContainsNoCaseAscii(name, "8BitDo")) {
        info.brand    = HID_BRAND_8BITDO;
        info.model    = HID_MODEL_GENERIC;
        info.protocol = HID_PROTO_DIRECTINPUT;
        info.vid      = 0x2DC8u;
    }
}

static void BuildDisplayName(BtHidSlot& s) {
    if (s.remoteName[0] != '\0' && strcmp(s.remoteName, s.macStr) != 0) {
        _snprintf(s.displayName, sizeof(s.displayName) - 1, "%s (BT)", s.remoteName);
    } else if (s.info.model != HID_MODEL_GENERIC && s.info.model != HID_MODEL_UNKNOWN) {
        _snprintf(s.displayName, sizeof(s.displayName) - 1, "%s %s (BT)",
                  Hid_BrandName(s.info.brand), Hid_ModelName(s.info.model));
    } else {
        _snprintf(s.displayName, sizeof(s.displayName) - 1, "BT HID %s", s.macStr);
    }
    s.displayName[sizeof(s.displayName) - 1] = '\0';
}

static void NotifyConnected(const BtHidSlot& s) {
    wchar_t wname[64];
    Utf8ToWideSafe(wname, 64u, s.displayName);
    wchar_t msg[160];
    _snwprintf(msg, 159, LT(LT_HID_CONNECTED), wname);
    msg[159] = L'\0';
    ShowConsoleNotification(msg);
}

static void NotifyDisconnected(const BtHidSlot& s) {
    wchar_t wname[64];
    Utf8ToWideSafe(wname, 64u, s.displayName);
    wchar_t msg[160];
    _snwprintf(msg, 159, LT(LT_HID_DISCONNECTED), wname);
    msg[159] = L'\0';
    ShowConsoleNotification(msg);
}

static int FindSlotByHandle(u16 aclHandle) {
    if (aclHandle == 0u) return -1;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].active, 0, 0) != 0 &&
            g_slots[i].aclHandle == aclHandle) {
            return i;
        }
    }
    return -1;
}

static int SlotFromLocalCid(int slotIdx, u16 localCid) {
    if (localCid == BT_HID_SCID_SDP(slotIdx))  return 1;
    if (localCid == BT_HID_SCID_CTRL(slotIdx)) return 2;
    if (localCid == BT_HID_SCID_INTR(slotIdx)) return 3;
    return 0;
}

static bool SendSigPacket(u16 aclHandle, u8 code, u8 sigId, const u8* payload, u16 len) {
    if (!g_tr.sendL2capData || aclHandle == 0u || len > 64u) return false;
    u8 buf[72];
    BtHidSigHdr* hdr = reinterpret_cast<BtHidSigHdr*>(buf);
    hdr->code  = code;
    hdr->id    = sigId;
    hdr->lenLe = HidLe16(len);
    if (len > 0u && payload) {
        memcpy(buf + sizeof(BtHidSigHdr), payload, len);
    }
    return g_tr.sendL2capData(aclHandle, L2CAP_CID_SIG, buf,
                              static_cast<u16>(sizeof(BtHidSigHdr) + len));
}

static void SendSdpHidQuery(BtHidSlot& s) {
    if (!g_tr.sendL2capData || s.sdpDcid == 0u) return;
    const u16 tx = (s.sdpTxId == 0u) ? 1u : s.sdpTxId;
    s.sdpTxId = static_cast<u16>(tx + 1u);

    u8 pkt[48];
    const u16 paramLen = static_cast<u16>(15u + s.sdpContLen);
    pkt[0] = 0x06u; // SDP_ServiceSearchAttributeRequest
    pkt[1] = static_cast<u8>((tx >> 8) & 0xFFu);
    pkt[2] = static_cast<u8>(tx & 0xFFu);
    pkt[3] = static_cast<u8>((paramLen >> 8) & 0xFFu);
    pkt[4] = static_cast<u8>(paramLen & 0xFFu);
    // ServiceSearchPattern: { UUID16 0x1124 (HID) }
    pkt[5] = 0x35u; pkt[6] = 0x03u; pkt[7] = 0x19u; pkt[8] = 0x11u; pkt[9] = 0x24u;
    // MaximumAttributeByteCount = 0x0200 (512)
    pkt[10] = 0x02u; pkt[11] = 0x00u;
    // AttributeIDList: range 0x0000..0xFFFF
    pkt[12] = 0x35u; pkt[13] = 0x05u; pkt[14] = 0x0Au;
    pkt[15] = 0x00u; pkt[16] = 0x00u; pkt[17] = 0xFFu; pkt[18] = 0xFFu;
    // ContinuationState
    pkt[19] = s.sdpContLen;
    if (s.sdpContLen > 0u && s.sdpContLen <= 16u) {
        memcpy(&pkt[20], s.sdpCont, s.sdpContLen);
    }
    const u16 totalLen = static_cast<u16>(20u + s.sdpContLen);
    g_tr.sendL2capData(s.aclHandle, s.sdpDcid, pkt, totalLen);
}

static bool InfoLooksLikeSwitchPro(const HidDeviceInfo& info) {
    if (info.fieldCount == 0u) return false;
    bool has30 = false, has21 = false;
    for (int i = 0; i < info.fieldCount; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportId == 0x30u && f.reportType == 0u) has30 = true;
        if (f.reportId == 0x21u && f.reportType != 0u) has21 = true;
    }
    return has30 && (has21 || info.buttonCount >= 10u);
}

static void ParseSdpHidRecord(BtHidSlot& s) {
    if (s.sdpLen < 8u) return;

    // Buscar atributo 0x0206 (HIDDescriptorList) -> descriptor tipo 0x22 + String (0x25/0x26).
    const u8* buf = s.sdpBuf;
    const u16 len = s.sdpLen;
    for (u16 i = 0; i + 8u < len; ++i) {
        if (buf[i] == 0x09u && buf[i + 1u] == 0x02u && buf[i + 2u] == 0x06u) {
            const u16 end = (i + 768u < len) ? static_cast<u16>(i + 768u) : len;
            for (u16 j = static_cast<u16>(i + 3u); j + 4u < end; ++j) {
                if (buf[j] == 0x08u && buf[j + 1u] == 0x22u) {
                    const u8 strTag = buf[j + 2u];
                    u16 repLen = 0u;
                    u16 repOff = 0u;
                    if (strTag == 0x25u && j + 4u <= end) {
                        repLen = buf[j + 3u];
                        repOff = static_cast<u16>(j + 4u);
                    } else if (strTag == 0x26u && j + 5u <= end) {
                        repLen = HidReadBe16(&buf[j + 3u]);
                        repOff = static_cast<u16>(j + 5u);
                    }
                    if (repLen >= 6u && repOff != 0u &&
                        static_cast<u32>(repOff) + repLen <= len) {
                        HidDeviceInfo parsedInfo;
                        memset(&parsedInfo, 0, sizeof(parsedInfo));
                        parsedInfo.vid = s.info.vid;
                        parsedInfo.pid = s.info.pid;
                        const u8 keepFamily = s.info.family;
                        const u8 keepBrand  = s.info.brand;
                        const u8 keepModel  = s.info.model;
                        const u8 keepProto  = s.info.protocol;
                        if (Hid_ParseReportDescriptor(&buf[repOff], repLen, parsedInfo)) {
                            s.info = parsedInfo;
                            const bool switchDesc = InfoLooksLikeSwitchPro(s.info);
                            if (ContainsNoCaseAscii(s.remoteName, "ipega") ||
                                ContainsNoCaseAscii(s.remoteName, "PG-") ||
                                s.info.vid == 0x1949u) {
                                s.info.kind = HID_KIND_GAMEPAD;
                                s.info.family = HID_FAMILY_GENERIC;
                                s.info.protocol = HID_PROTO_ANDROID;
                                s.info.brand = HID_BRAND_IPEGA;
                            } else if (keepFamily != HID_FAMILY_GENERIC ||
                                       keepBrand != HID_BRAND_GENERIC) {
                                // BT360: el tipo de mando lo decide VID/PID/nombre y el
                                // descriptor solo aporta el layout de campos. Evita que un
                                // CoD/descriptor raro convierta el mando en teclado/raton.
                                s.info.family   = keepFamily;
                                s.info.brand    = keepBrand;
                                s.info.model    = keepModel;
                                s.info.protocol = keepProto;
                                s.info.kind     = HID_KIND_GAMEPAD;
                            } else if (switchDesc) {
                                // Clones Switch Pro con nombre raro (p.ej. TUYA_...):
                                // el descriptor con Report IDs 0x30/0x21 los identifica y
                                // permite enviar el handshake completo y no desconectar.
                                s.info.kind     = HID_KIND_GAMEPAD;
                                s.info.family   = HID_FAMILY_SWITCH_PRO;
                                s.info.brand    = HID_BRAND_NINTENDO;
                                s.info.model    = HID_MODEL_SWITCH_PRO;
                                s.info.protocol = HID_PROTO_SWITCH;
                                s.info.vid      = 0x057Eu;
                                s.info.pid      = 0x2009u;
                                s.info.hasReportIds = 1u;
                                LogInfo("[BT-HID] slot descriptor Switch Pro detectado por Report IDs 0x30/0x21.");
                            }
                            LogInfo("[BT-HID] SDP 0x1124 OK: reportDesc=%uB campos=%u reportIds=%u.",
                                    static_cast<unsigned>(repLen),
                                    static_cast<unsigned>(s.info.fieldCount),
                                    static_cast<unsigned>(s.info.hasReportIds));
                            return;
                        }
                    }
                }
            }
        }
    }
    LogInfo("[BT-HID] SDP 0x1124 sin HIDDescriptorList usable (se usa perfil/fallback).");
}

static void StartHidChannels(int idx, BtHidSlot& s) {
    if (!g_tr.sendL2capConnReq) return;
    if (s.initiator && !s.authRequested && !s.encrypted && g_tr.requestAuth) {
        s.authRequested = true;
        s.stage = BTHID_STAGE_AUTH_WAIT;
        s.stageElapsedMs = 0u;
        LogInfo("[BT-HID] slot %d solicitando autenticacion/General Bonding h=0x%04X...",
                idx, static_cast<unsigned>(s.aclHandle));
        g_tr.requestAuth(s.aclHandle);
        return;
    }
    if (!s.ctrlRequested && s.ctrlDcid == 0u) {
        s.ctrlRequested = true;
        s.stage = BTHID_STAGE_CTRL_OPENING;
        s.stageElapsedMs = 0u;
        g_tr.sendL2capConnReq(s.aclHandle, L2CAP_PSM_HID_CTRL, BT_HID_SCID_CTRL(idx));
    } else if (s.ctrlLocalConf && s.ctrlRemoteConf && !s.intrRequested && s.intrDcid == 0u) {
        s.intrRequested = true;
        s.stage = BTHID_STAGE_INTR_OPENING;
        s.stageElapsedMs = 0u;
        g_tr.sendL2capConnReq(s.aclHandle, L2CAP_PSM_HID_INTR, BT_HID_SCID_INTR(idx));
    }
}

static u32 BtHidCrc32(const u8* data, u16 len) {
    u32 crc = 0xFFFFFFFFu;
    for (u16 i = 0u; i < len; ++i) {
        crc ^= static_cast<u32>(data[i]);
        for (int b = 0; b < 8; ++b) {
            if (crc & 1u) crc = (crc >> 1) ^ 0xEDB88320u;
            else          crc >>= 1;
        }
    }
    return ~crc;
}

// CRC32 con byte semilla (0xA2 = cabecera HIDP de un Output Report por BT).
// Es el que usa el DualShock 4 en su reporte 0x11.
static u32 BtHidCrc32Seed(u8 seed, const u8* data, u16 len) {
    u32 crc = 0xFFFFFFFFu;
    crc ^= static_cast<u32>(seed);
    for (int b = 0; b < 8; ++b) {
        if (crc & 1u) crc = (crc >> 1) ^ 0xEDB88320u;
        else          crc >>= 1;
    }
    for (u16 i = 0u; i < len; ++i) {
        crc ^= static_cast<u32>(data[i]);
        for (int b = 0; b < 8; ++b) {
            if (crc & 1u) crc = (crc >> 1) ^ 0xEDB88320u;
            else          crc >>= 1;
        }
    }
    return ~crc;
}

static bool SendPs3OutputReport(BtHidSlot& s, u16 left, u16 right, u8 playerIdx) {
    if (!g_tr.sendL2capData || s.intrDcid == 0u) return false;
    u8 buf[50];
    memset(buf, 0, sizeof(buf));
    buf[0] = 0xA2u; // HIDP DATA | OUTPUT (canal Interrupt, PSM 0x13)
    buf[1] = 0x01u; // Report ID 1
    buf[3] = (right > 0u) ? 0xFEu : 0x00u;
    buf[4] = (right > 0u) ? 0x01u : 0x00u;
    buf[5] = (left > 0u)  ? 0xFEu : 0x00u;
    buf[6] = static_cast<u8>((left >> 8) & 0xFFu);
    buf[11] = static_cast<u8>(0x02u << (playerIdx & 3u));
    static const u8 kLedCfg[5] = { 0xFFu, 0x27u, 0x10u, 0x00u, 0x32u };
    memcpy(&buf[12], kLedCfg, 5);
    memcpy(&buf[17], kLedCfg, 5);
    memcpy(&buf[22], kLedCfg, 5);
    memcpy(&buf[27], kLedCfg, 5);
    return g_tr.sendL2capData(s.aclHandle, s.intrDcid, buf, sizeof(buf));
}

// DualShock 4 por Bluetooth: Output Report 0x11 (78 bytes) + CRC32 semilla 0xA2.
// El fork de BT360 lo usa; se envia solo cuando cambia la vibracion (no continuo)
// para no colgar los clones.
static bool SendPs4BtOutput(BtHidSlot& s, u8 left, u8 right, u8 playerIdx) {
    if (!g_tr.sendL2capData || s.intrDcid == 0u) return false;
    u8 pkt[79];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0xA2u; // HIDP DATA | OUTPUT
    u8* r = pkt + 1; // reporte 0x11 (78 bytes)
    r[0]  = 0x11u;  // BT report ID
    r[1]  = 0xC0u;  // poll rate + HID
    r[3]  = 0x03u;  // habilitar rumble + lightbar
    r[6]  = right;  // motor debil/derecho
    r[7]  = left;   // motor fuerte/izquierdo
    static const u8 kRgb[4][3] = {
        { 0x00u, 0xC0u, 0x18u }, // P1 verde
        { 0xC0u, 0x00u, 0x08u }, // P2 rojo
        { 0x00u, 0x18u, 0xC0u }, // P3 azul
        { 0xC0u, 0x90u, 0x00u }  // P4 ambar
    };
    const u8 pi = static_cast<u8>(playerIdx & 3u);
    r[8]  = kRgb[pi][0];
    r[9]  = kRgb[pi][1];
    r[10] = kRgb[pi][2];
    const u32 crc = BtHidCrc32Seed(0xA2u, r, 74u);
    r[74] = static_cast<u8>(crc & 0xFFu);
    r[75] = static_cast<u8>((crc >> 8) & 0xFFu);
    r[76] = static_cast<u8>((crc >> 16) & 0xFFu);
    r[77] = static_cast<u8>((crc >> 24) & 0xFFu);
    return g_tr.sendL2capData(s.aclHandle, s.intrDcid, pkt, sizeof(pkt));
}

// Audio por jack DS4 por Bluetooth (experimental): codifica PCM a SBC 32 kHz
// y lo envía en los bytes 20..73 del informe 0x11 (54 bytes). El rumble/LED va
// en los bytes 6..10 y el CRC32 en 74..77.
static void SendDs4BtAudio(BtHidSlot& s) {
    if (!g_tr.sendL2capData || s.intrDcid == 0u) return;
    if (InterlockedCompareExchange(&g_btDs4AudioEnabled, 0, 0) == 0) return;
    if (s.info.family != HID_FAMILY_PS4) return;

    const u8 right = static_cast<u8>((InterlockedCompareExchange(&s.targetRightMotor, 0, 0) >> 8) & 0xFFu);
    const u8 left  = static_cast<u8>((InterlockedCompareExchange(&s.targetLeftMotor, 0, 0) >> 8) & 0xFFu);
    const u8 pl    = static_cast<u8>(InterlockedCompareExchange(&s.targetPlayer, 0, 0) & 0x03u);

    short pcm[256];
    size_t got = g_btAudioCapture
        ? g_btAudioCapture->ReadPcmStereo16(AUDIO_READER_DS4_BT, pcm, 256u)
        : 0u;
    if (got < 256u) memset(pcm, 0, sizeof(pcm));

    u8 sbc[64];
    const u16 fb = g_btDs4Sbc.EncodeFrameFromPcm16(pcm, sbc, sizeof(sbc));

    u8 pkt[79];
    memset(pkt, 0, sizeof(pkt));
    pkt[0] = 0xA2u;
    u8* r = pkt + 1;
    r[0] = 0x11u;
    r[1] = 0xC0u;
    r[3] = 0x03u;
    r[6] = right;
    r[7] = left;
    static const u8 kRgb[4][3] = {
        { 0x00u, 0xC0u, 0x18u }, { 0xC0u, 0x00u, 0x08u },
        { 0x00u, 0x18u, 0xC0u }, { 0xC0u, 0x90u, 0x00u }
    };
    r[8]  = kRgb[pl][0];
    r[9]  = kRgb[pl][1];
    r[10] = kRgb[pl][2];

    if (fb > 0u) {
        const u16 n = (fb > 54u) ? 54u : fb;
        memcpy(&r[20], sbc, n);
    }

    const u32 crc = BtHidCrc32Seed(0xA2u, r, 74u);
    r[74] = static_cast<u8>(crc & 0xFFu);
    r[75] = static_cast<u8>((crc >> 8) & 0xFFu);
    r[76] = static_cast<u8>((crc >> 16) & 0xFFu);
    r[77] = static_cast<u8>((crc >> 24) & 0xFFu);
    g_tr.sendL2capData(s.aclHandle, s.intrDcid, pkt, sizeof(pkt));
}

// false si no salio (sin creditos ACL): hay que repetirlo.
static bool SendSlotRumbleNow(BtHidSlot& s, u16 left, u16 right, u8 playerIdx) {
    if (!g_tr.sendL2capData) return false;
    const u8 left8  = static_cast<u8>((left >> 8) & 0xFFu);
    const u8 right8 = static_cast<u8>((right >> 8) & 0xFFu);

    if (s.info.family == HID_FAMILY_PS4) {
        // Vibracion DS4 por BT: reporte 0x11 solo al cambiar (el bucle no lo
        // reenvia continuamente), con CRC correcto para los clones GameSir.
        return SendPs4BtOutput(s, left8, right8, playerIdx);
    } else if (s.info.family == HID_FAMILY_PS5 && s.intrDcid != 0u) {
        u8 buf[79];
        memset(buf, 0, sizeof(buf));
        buf[0] = 0xA2u;
        buf[1] = 0x31u;
        buf[2] = 0x02u;
        buf[3] = 0x03u; // COMPATIBLE_VIBRATION | HAPTICS_SELECT
        buf[4] = 0x14u; // lightbar color (0x04) | player LEDs (0x10)
        buf[5] = right8;
        buf[6] = left8;
        buf[41] = 0x06u; // COMPATIBLE_VIBRATION2 (0x04) | LIGHTBAR_SETUP_CONTROL_ENABLE (0x02)
        buf[44] = 0x02u; // LIGHTBAR_SETUP_LIGHT_OUT
        static const u8 kPs5PlayerLedsBt[4] = { 0x04u, 0x0Au, 0x15u, 0x1Bu };
        buf[46] = kPs5PlayerLedsBt[playerIdx & 3u];
        if ((playerIdx & 3u) == 0u)      { buf[47] = 0x00u; buf[48] = 0x00u; buf[49] = 0x40u; }
        else if ((playerIdx & 3u) == 1u) { buf[47] = 0x40u; buf[48] = 0x00u; buf[49] = 0x00u; }
        else if ((playerIdx & 3u) == 2u) { buf[47] = 0x00u; buf[48] = 0x40u; buf[49] = 0x00u; }
        else                             { buf[47] = 0x40u; buf[48] = 0x00u; buf[49] = 0x40u; }
        const u32 crc = BtHidCrc32(buf, 75u);
        buf[75] = static_cast<u8>(crc & 0xFFu);
        buf[76] = static_cast<u8>((crc >> 8) & 0xFFu);
        buf[77] = static_cast<u8>((crc >> 16) & 0xFFu);
        buf[78] = static_cast<u8>((crc >> 24) & 0xFFu);
        return g_tr.sendL2capData(s.aclHandle, s.intrDcid, buf, sizeof(buf));
    } else if (s.info.family == HID_FAMILY_PS3 && s.intrDcid != 0u) {
        return SendPs3OutputReport(s, left, right, playerIdx);
    } else if (s.info.family == HID_FAMILY_SWITCH_PRO && s.intrDcid != 0u) {
        u8 buf[11];
        buf[0] = 0xA2u;
        buf[1] = 0x10u;
        buf[2] = static_cast<u8>(s.rumblePkt++ & 0x0Fu);
        SwitchRumble_Encode(left, right, &buf[3]);
        return g_tr.sendL2capData(s.aclHandle, s.intrDcid, buf, sizeof(buf));
    } else if (s.info.family == HID_FAMILY_XBOX_BT && s.intrDcid != 0u) {
        const u8 left100  = static_cast<u8>((static_cast<u32>(left8)  * 100u) / 255u);
        const u8 right100 = static_cast<u8>((static_cast<u32>(right8) * 100u) / 255u);
        u8 buf[10];
        buf[0] = 0xA2u;
        buf[1] = 0x03u;
        buf[2] = 0x0Fu; // activar los 4 motores principales
        buf[3] = 0x00u;
        buf[4] = 0x00u;
        buf[5] = left100;
        buf[6] = right100;
        buf[7] = (left == 0u && right == 0u) ? 0x00u : 0xFFu;
        buf[8] = 0x00u;
        buf[9] = 0x01u;
        return g_tr.sendL2capData(s.aclHandle, s.intrDcid, buf, sizeof(buf));
    } else if (s.info.family == HID_FAMILY_WII_REMOTE && s.intrDcid != 0u) {
        const u8 led = static_cast<u8>((1u << (playerIdx & 3u)) << 4);
        const bool buzz = (left > 0u || right > 0u);
        const u8 buf[3] = { 0xA2u, 0x11u, static_cast<u8>(led | (buzz ? 0x01u : 0x00u)) };
        return g_tr.sendL2capData(s.aclHandle, s.intrDcid, buf, sizeof(buf));
    }
    return true; // familia sin vibracion: nada que repetir
}

// Peticiones del juego, reenvio antes de que caduquen y parada. Si no hay creditos
// ACL se repite en la vuelta siguiente; el reenvio, ademas, cede su turno al audio.
static void ServiceSlotRumble(BtHidSlot& s, u32 now) {
    // Primero la marca y luego los valores: si cambian en medio, queda otra marca.
    const bool asked = InterlockedExchange(&s.rumblePending, 0) != 0;
    const u16 left  = static_cast<u16>(InterlockedCompareExchange(&s.targetLeftMotor, 0, 0) & 0xFFFF);
    const u16 right = static_cast<u16>(InterlockedCompareExchange(&s.targetRightMotor, 0, 0) & 0xFFFF);
    s.rumble.Poll(now, left, right, asked, true);
    const u8 pl = static_cast<u8>(InterlockedCompareExchange(&s.targetPlayer, 0, 0) & 0x03);
    const RumbleTiming t = Rumble_BtTiming(s.info.family);
    const RadioRumble::What what = s.rumble.Due(now, pl, t);
    if (what == RadioRumble::kNone) return;
    if (what == RadioRumble::kKeep && !s.rumble.MustNotYield(now, t) &&
        g_tr.hasSpareCredit && !g_tr.hasSpareCredit()) {
        return;
    }
    const u16 outL = s.rumble.left, outR = s.rumble.right; // Sent puede dejar ya la parada
    const bool ok = SendSlotRumbleNow(s, outL, outR, pl);
    s.rumble.Sent(now, pl, ok);
    if (ok) {
        s.lastLeftMotor  = outL;
        s.lastRightMotor = outR;
        s.lastPlayer     = pl;
    }
}

static bool SendSwitchProSubcmd(BtHidSlot& s, u8 subcmd, u8 arg) {
    if (!g_tr.sendL2capData || s.intrDcid == 0u) return false;
    // Reporte de salida 0x01 de Switch sobre HID Bluetooth: 0xA2 + report id +
    // 49 bytes del reporte (contador, 8 rumble, subcomando, dato y relleno).
    // Enviarlo de 13 bytes hacia que el Pro Controller ignorara el subcomando y
    // siguiera en modo simple 0x3F (entradas erroneas y sticks inertes).
    u8 pkt[50];
    memset(pkt, 0, sizeof(pkt));
    pkt[0]  = 0xA2u;
    pkt[1]  = 0x01u;
    pkt[2]  = static_cast<u8>(s.rumblePkt++ & 0x0Fu);
    // El subcomando lleva la vibracion en curso: con la neutra la cortaria.
    SwitchRumble_Encode(s.lastLeftMotor, s.lastRightMotor, &pkt[3]);
    pkt[11] = subcmd;
    pkt[12] = arg;
    return g_tr.sendL2capData(s.aclHandle, s.intrDcid, pkt, sizeof(pkt));
}

// True si el slot corresponde a un DualShock 3 real o a un mando generico
// (CoD periferico/gamepad) que en conexion entrante aun no fue identificado
// por nombre. El DS3 necesita el SET_REPORT Feature 0xF4 para activarse.
static bool IsDs3Candidate(const BtHidSlot& s) {
    if (s.info.family == HID_FAMILY_PS3) return true;
    if (s.info.family != HID_FAMILY_GENERIC) return false;
    const u32 major = (s.classOfDevice >> 8) & 0x1Fu;
    const u32 minor = (s.classOfDevice >> 2) & 0x3Fu;
    return major == 0x05u && (minor == 0x00u || minor == 0x01u || minor == 0x02u);
}

static void SendFamilyHandshake(BtHidSlot& s) {
    if (s.handshakeSent || !g_tr.sendL2capData) return;
    s.handshakeSent = true;
    bool ok = true;
    if (IsDs3Candidate(s) && s.ctrlDcid != 0u) {
        // Activacion DualShock 3 (SET_REPORT Feature 0xF4) sobre canal de
        // control. Tambien para mandos genericos con CoD periferico/gamepad
        // en conexion entrante (donde el nombre aun no llega y family=GENERIC).
        static const u8 kDs3BtEnable[6] = { 0x53u, 0xF4u, 0x42u, 0x03u, 0x00u, 0x00u };
        ok = g_tr.sendL2capData(s.aclHandle, s.ctrlDcid, kDs3BtEnable, sizeof(kDs3BtEnable));
        const LONG tp = InterlockedCompareExchange(&s.targetPlayer, 0, 0);
        SendPs3OutputReport(s, 0u, 0u, static_cast<u8>(tp & 3));
    } else if (s.info.family == HID_FAMILY_PS4) {
        // Al conectar, emitir el Output Report 0x11 (lightbar verde + rumble)
        // para "reclamar" el mando y evitar la luz azul parpadeante. No se
        // envia GET_REPORT Feature 0x02 (cuelga en clones).
        const LONG tp = InterlockedCompareExchange(&s.targetPlayer, 0, 0);
        ok = SendPs4BtOutput(s, 0u, 0u, static_cast<u8>(tp & 3));
    } else if (s.info.family == HID_FAMILY_PS5 && s.ctrlDcid != 0u) {
        static const u8 kDs5Feat[2] = { 0x43u, 0x05u }; // GET_REPORT Feature 0x05
        ok = g_tr.sendL2capData(s.aclHandle, s.ctrlDcid, kDs5Feat, sizeof(kDs5Feat));
    } else if (s.info.family == HID_FAMILY_SWITCH_PRO && s.intrDcid != 0u) {
        const LONG tp = InterlockedCompareExchange(&s.targetPlayer, 0, 0);
        ok = SendSwitchProSubcmd(s, 0x48u, 0x01u); // habilitar vibracion
        if (!SendSwitchProSubcmd(s, 0x03u, 0x30u)) ok = false; // reportes completos 0x30
        if (!SendSwitchProSubcmd(s, 0x30u, static_cast<u8>(1u << (tp & 3)))) ok = false; // LED jugador
    } else if (s.info.family == HID_FAMILY_WII_REMOTE && s.intrDcid != 0u) {
        const LONG tp = InterlockedCompareExchange(&s.targetPlayer, 0, 0);
        const u8 led = static_cast<u8>((1u << (tp & 3)) << 4);
        const u8 out11[3] = { 0xA2u, 0x11u, led };
        g_tr.sendL2capData(s.aclHandle, s.intrDcid, out11, sizeof(out11));
        // Init de extension (Nunchuk/Classic): desactivar cifrado y preparar
        // el puerto de extension. Son escrituras estandar de Wiimote.
        const u8 ext1[8] = { 0xA2u, 0x16u, 0x04u, 0xA4u, 0x00u, 0xF0u, 0x01u, 0x55u };
        const u8 ext2[8] = { 0xA2u, 0x16u, 0x04u, 0xA4u, 0x00u, 0xFBu, 0x01u, 0x00u };
        const u8 ext3[8] = { 0xA2u, 0x16u, 0x04u, 0xA4u, 0x00u, 0x40u, 0x01u, 0x00u };
        g_tr.sendL2capData(s.aclHandle, s.intrDcid, ext1, sizeof(ext1));
        g_tr.sendL2capData(s.aclHandle, s.intrDcid, ext2, sizeof(ext2));
        g_tr.sendL2capData(s.aclHandle, s.intrDcid, ext3, sizeof(ext3));
        // Continuo, 0x35 = botones + acelerometro + extension; 0x3D = solo extension.
        const bool uPro = s.info.model == HID_MODEL_WIIU_PRO;
        const u8 out12[4] = { 0xA2u, 0x12u, 0x04u, static_cast<u8>(uPro ? 0x3Du : 0x35u) };
        ok = g_tr.sendL2capData(s.aclHandle, s.intrDcid, out12, sizeof(out12));
        if (ok || !s.handshakePending) {
            WiiCalSet_Reset(s.wiiSet);
            WiiLink_Begin(s.wiiLink, uPro, AnyLink_NowMs());
            s.wiiLinkOn = 1u;
            s.wiiCalLive = 0u;
            if (!uPro) StartWiiCalib(static_cast<int>(&s - g_slots), s);
        }
    } else if (s.ctrlDcid != 0u) {
        static const u8 kSetReportProto[1] = { 0x71u }; // SET_PROTOCOL(Report)
        ok = g_tr.sendL2capData(s.aclHandle, s.ctrlDcid, kSetReportProto, sizeof(kSetReportProto));
    }
    // Con musica los creditos ACL pueden estar llenos. Sin este paquete el DualSense se queda en
    // el informe corto y el DualShock 4 con su luz de espera: se repite en BtHid_Tick, con limite.
    s.handshakePending = !ok;
    s.handshakeRetryMs = AnyLink_NowMs();
}

static void ActivateReadyIfOpen(int idx, BtHidSlot& s) {
    if (!s.intrLocalConf || !s.intrRemoteConf) return;
    if (InterlockedCompareExchange(&s.ready, 0, 0) != 0) return;

    SendFamilyHandshake(s);

    memset(&s.pad, 0, sizeof(s.pad));
    s.pad.hat     = 0xFFu;
    s.pad.battery = 0xFFu;
    s.pad.valid   = 0u; // Se valida al llegar el primer reporte real de entrada.
    PadModes_Clear(XV_SRC_BT, static_cast<u32>(idx));
    s.mapTag = PadMap_MacTag(s.bdAddr);
    BuildDisplayName(s);
    s.stage = BTHID_STAGE_READY;
    s.stageElapsedMs = 0u;
    s.readyElapsedMs = 0u;
    s.wakeProbeSent  = false;
    InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
    InterlockedExchange(&s.ready, 1);
    InterlockedIncrement(&g_generation);
    if (!s.savedNotified) {
        s.savedNotified = true;
        PushPairedDevice(s);
    }

    LogInfo("[BT-HID] slot %d listo: %s [%s] (familia=%s campos=%u).",
            idx, s.displayName, s.macStr,
            Hid_FamilyName(s.info.family),
            static_cast<unsigned>(s.info.fieldCount));
    NotifyConnected(s);
}

static void HandleIncomingSdpQuery(BtHidSlot& s, const u8* data, u16 len) {
    if (!g_tr.sendL2capData || s.sdpDcid == 0u || !data || len < 5u) return;
    const u8 pdu = data[0];
    if (pdu == 0x02u) {
        u8 rsp[10] = { 0x03u, data[1], data[2], 0x00u, 0x05u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u };
        g_tr.sendL2capData(s.aclHandle, s.sdpDcid, rsp, sizeof(rsp));
    } else if (pdu == 0x04u) {
        u8 rsp[10] = { 0x05u, data[1], data[2], 0x00u, 0x05u, 0x00u, 0x02u, 0x35u, 0x00u, 0x00u };
        g_tr.sendL2capData(s.aclHandle, s.sdpDcid, rsp, sizeof(rsp));
    } else if (pdu == 0x06u) {
        u8 rsp[10] = { 0x07u, data[1], data[2], 0x00u, 0x05u, 0x00u, 0x02u, 0x35u, 0x00u, 0x00u };
        g_tr.sendL2capData(s.aclHandle, s.sdpDcid, rsp, sizeof(rsp));
    }
}

static void HandleSdpResponse(int idx, BtHidSlot& s, const u8* data, u16 len) {
    if (!data || len < 5u) return;
    if (s.sdpInAccepted && (data[0] == 0x02u || data[0] == 0x04u || data[0] == 0x06u)) {
        HandleIncomingSdpQuery(s, data, len);
        return;
    }
    if (len < 7u) return;
    const u8 pdu = data[0];
    if (pdu == 0x07u) { // SDP_ServiceSearchAttributeResponse
        const u16 byteCount = HidReadBe16(&data[5]);
        if (7u + byteCount <= len) {
            const u16 copyMax = static_cast<u16>(sizeof(s.sdpBuf) - s.sdpLen);
            const u16 toCopy  = (byteCount < copyMax) ? byteCount : copyMax;
            if (toCopy > 0u) {
                memcpy(s.sdpBuf + s.sdpLen, data + 7, toCopy);
                s.sdpLen = static_cast<u16>(s.sdpLen + toCopy);
            }
            const u16 contOff = static_cast<u16>(7u + byteCount);
            const u8 contLen  = (contOff < len) ? data[contOff] : 0u;
            if (contLen > 0u && contLen <= 16u &&
                static_cast<u16>(contOff + 1u + contLen) <= len &&
                s.sdpContRounds < 4u) {
                ++s.sdpContRounds;
                s.sdpContLen = contLen;
                memcpy(s.sdpCont, &data[contOff + 1u], contLen);
                SendSdpHidQuery(s);
                return;
            }
            ParseSdpHidRecord(s);
            StartHidChannels(idx, s);
            return;
        }
    } else if (pdu == 0x01u) { // SDP_ErrorResponse -> fail-open a canales HID
        StartHidChannels(idx, s);
    }
}

static short InvertShort8(short v) {
    return (v == -32768) ? 32767 : static_cast<short>(-v);
}

static short ScaleByte8(int v) {
    int r = (v - 128) * 256;
    if (r < -32768) r = -32768;
    if (r > 32767) r = 32767;
    return static_cast<short>(r);
}

static bool DecodeGenericBtFallback(const u8* rep, u16 len, HidPadState& pad) {
    if (!rep || len < 7u) return false;
    u16 off = 0u;
    if (len >= 9u && (rep[0] == 0x01u || rep[0] == 0x03u || rep[0] == 0x07u)) {
        off = 1u;
    }
    const u16 rem = static_cast<u16>(len - off);
    if (rem < 7u) return false;
    const u8* d = rep + off;

    u16 buttons = 0u;
    u32 raw = 0u;
    u8 hat = 0xFFu;
    u8 lt = 0u;
    u8 rt = 0u;
    int lx = 128, ly = 128, rx = 128, ry = 128;

    if (rem >= 9u) {
        lx = d[0]; ly = d[1]; rx = d[2]; ry = d[3];
        const u8 h = static_cast<u8>(d[4] & 0x0Fu);
        if (h <= 7u) {
            hat = h;
            if (h == 0u || h == 1u || h == 7u) buttons |= 0x0001u;
            if (h == 1u || h == 2u || h == 3u) buttons |= 0x0008u;
            if (h == 3u || h == 4u || h == 5u) buttons |= 0x0002u;
            if (h == 5u || h == 6u || h == 7u) buttons |= 0x0004u;
        }
        const u8 b0 = d[5];
        const u8 b1 = d[6];
        raw = static_cast<u32>(b0) | (static_cast<u32>(b1) << 8);
        if (b0 & 0x01u) buttons |= 0x1000u; // A
        if (b0 & 0x02u) buttons |= 0x2000u; // B
        if (b0 & 0x08u) buttons |= 0x4000u; // X
        if (b0 & 0x10u) buttons |= 0x8000u; // Y
        if (b0 & 0x40u) buttons |= 0x0100u; // LB
        if (b0 & 0x80u) buttons |= 0x0200u; // RB
        if (b1 & 0x04u) buttons |= 0x0020u; // Back
        if (b1 & 0x08u) buttons |= 0x0010u; // Start
        if (b1 & 0x20u) buttons |= 0x0040u; // L3
        if (b1 & 0x40u) buttons |= 0x0080u; // R3
        // Gatillos: d[7]/d[8] son los ejes analogicos. Si el mando reporta un
        // solo eje combinado (mismo valor), se separan con los bits digitales
        // b1&0x01/0x02. Asi LT y RT no se pisan en modo Bluetooth (por cable
        // usa otro decodificador).
        {
            // Datos reales del iPega (log): Report 0x07 usa SOLO los bits
            // b1&0x01 (LT) y b1&0x02 (RT). Los bytes d[7]/d[8] de este modelo
            // llevan un valor comun que hacia que LT y RT se pisaran, asi que
            // para 0x07 se ignoran y se usan exclusivamente los bits.
            if (rep[0] == 0x07u) {
                lt = ((b1 & 0x01u) != 0u) ? 255u : 0u;
                rt = ((b1 & 0x02u) != 0u) ? 255u : 0u;
            } else {
                const bool bLt = (b1 & 0x01u) != 0u;
                const bool bRt = (b1 & 0x02u) != 0u;
                lt = bLt ? 255u : d[7];
                rt = bRt ? 255u : d[8];
            }
        }
        // En este iPega, el bit d[9]&1 es L1 (LB), no Home: mapearlo a LB.
        // No se mapea Guia a ciegas: b1&0x10 podia ser L1/extra y provocaba
        // pulsaciones fantasma del boton Guia.
        if (rem >= 10u && (d[9] & 0x01u) != 0u) {
            buttons |= 0x0100u; // LB / L1
        }
    } else {
        lx = d[0]; ly = d[1]; rx = d[2]; ry = d[3];
        const u8 b0 = d[4];
        const u8 b1 = d[5];
        const u8 b2 = d[6];
        raw = static_cast<u32>(b0) | (static_cast<u32>(b1) << 8) | (static_cast<u32>(b2) << 16);
        if (b0 & 0x01u) buttons |= 0x1000u;
        if (b0 & 0x02u) buttons |= 0x2000u;
        if (b0 & 0x04u) buttons |= 0x4000u;
        if (b0 & 0x08u) buttons |= 0x8000u;
        if (b0 & 0x10u) buttons |= 0x0100u;
        if (b0 & 0x20u) buttons |= 0x0200u;
        if (b0 & 0x40u) lt = 255u;
        if (b0 & 0x80u) rt = 255u;
        if (b1 & 0x01u) buttons |= 0x0020u;
        if (b1 & 0x02u) buttons |= 0x0010u;
        if (b1 & 0x04u) buttons |= 0x0040u;
        if (b1 & 0x08u) buttons |= 0x0080u;
        if (b1 & 0x10u) buttons |= HID_PAD_GUIDE_BIT;
        const u8 h = static_cast<u8>(b2 & 0x0Fu);
        if (h <= 7u) {
            hat = h;
            if (h == 0u || h == 1u || h == 7u) buttons |= 0x0001u;
            if (h == 1u || h == 2u || h == 3u) buttons |= 0x0008u;
            if (h == 3u || h == 4u || h == 5u) buttons |= 0x0002u;
            if (h == 5u || h == 6u || h == 7u) buttons |= 0x0004u;
        }
    }

    memset(&pad, 0, sizeof(pad));
    pad.buttons = buttons;
    pad.rawButtons = raw;
    pad.leftTrigger = lt;
    pad.rightTrigger = rt;
    pad.leftX = ScaleByte8(lx);
    pad.leftY = InvertShort8(ScaleByte8(ly));
    pad.rightX = ScaleByte8(rx);
    pad.rightY = InvertShort8(ScaleByte8(ry));
    pad.hat = hat;
    pad.battery = 0xFFu;
    pad.valid = 1u;
    return true;
}

static void ReadPadSnapshot(const BtHidSlot& s, HidPadState& out) {
    if (!PadSnapshot_Read(&s.padSeq, &s.pad, &out)) {
        InterlockedIncrement(&g_diagSnapFails[&s - g_slots]);
    }
}

// Informe simple 0x3F de un mando de Switch, pasado al completo 0x30 para leerlo igual.
static bool SwitchSimpleToFull(const u8* r, u16 len, u8 out[12]) {
    if (len < 12u) return false;
    const u8 a = r[1], b = r[2], h = r[3];
    memset(out, 0, 12);
    out[0] = 0x30u;
    out[3] = static_cast<u8>(((a & 0x04u) >> 2) | ((a & 0x08u) >> 2) | ((a & 0x01u) << 2) | ((a & 0x02u) << 2) |
                             ((a & 0x20u) << 1) | (a & 0x80u));                 // Y X B A R ZR
    out[4] = static_cast<u8>((b & 0x33u) | ((b & 0x04u) << 1) | ((b & 0x08u) >> 1)); // - + R3 L3 Home Captura
    out[5] = static_cast<u8>(((a & 0x10u) << 2) | ((a & 0x40u) << 1));          // L ZL
    if (h >= 3u && h <= 5u) out[5] |= 0x01u;
    if (h <= 1u || h == 7u) out[5] |= 0x02u;
    if (h >= 1u && h <= 3u) out[5] |= 0x04u;
    if (h >= 5u && h <= 7u) out[5] |= 0x08u;
    for (int i = 0; i < 2; ++i) { // 16 bits con Y hacia abajo -> 12 bits con Y hacia arriba
        const u8* p = r + 4 + i * 4;
        const u32 x = (p[0] | (static_cast<u32>(p[1]) << 8)) >> 4;
        const u32 y = 4095u - ((p[2] | (static_cast<u32>(p[3]) << 8)) >> 4);
        u8* q = out + 6 + i * 3;
        q[0] = static_cast<u8>(x);
        q[1] = static_cast<u8>((x >> 8) | ((y & 0x0Fu) << 4));
        q[2] = static_cast<u8>(y >> 4);
    }
    return true;
}

static void HandleHidIntrData(int idx, BtHidSlot& s, const u8* payload, u16 len) {
    if (!payload || len < 2u) return;
    if (payload[0] != 0xA1u) return; // HIDP DATA | INPUT

    const u8* rep = payload + 1;
    u16 repLen = static_cast<u16>(len - 1u);
    bool switchSimple = false;
    u8 switchRep[12];

    DevReport_CaptureInput(DEVREP_SRC_BT, idx, rep, repLen);

    // Respuestas del Wii Remote (estado, lectura de registros, acuse): no son del mando.
    const bool wii = s.info.family == HID_FAMILY_WII_REMOTE;
    if (wii && rep[0] == 0x21u) {
        HandleWiiReadReply(idx, s, rep, repLen);
        return;
    }
    if (wii && rep[0] == 0x20u) {
        if (WiiLink_OnStatus(s.wiiLink, rep, repLen, AnyLink_NowMs()) & WII_EV_EXT_CHANGED) OnWiiExtChanged(idx, s);
        return;
    }
    if (wii && rep[0] == 0x22u) return;

    if (s.info.family == HID_FAMILY_SWITCH_PRO) {
        if (rep[0] == 0x30u) {
            s.switchFull = 1u; // ya esta en modo completo: sticks de 12 bits
        } else if (rep[0] == 0x3Fu) {
            // Informe simple. Hay mandos compatibles que no pasan al completo aunque se
            // pida: ignorarlo los dejaba conectados y sin botones (#38). Con el generico
            // el mando "se volvia loco": se lee con su propio formato.
            if (s.switchFull || s.info.model == HID_MODEL_JOYCON || repLen < 12u) return;
            switchSimple = true;
        }
    }

    if (!s.rawLogged) {
        s.rawLogged = true;
        LogInfo("[BT-HID] raw report slot=%d len=%u: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                idx, static_cast<unsigned>(repLen),
                static_cast<unsigned>(repLen > 0 ? rep[0] : 0),
                static_cast<unsigned>(repLen > 1 ? rep[1] : 0),
                static_cast<unsigned>(repLen > 2 ? rep[2] : 0),
                static_cast<unsigned>(repLen > 3 ? rep[3] : 0),
                static_cast<unsigned>(repLen > 4 ? rep[4] : 0),
                static_cast<unsigned>(repLen > 5 ? rep[5] : 0),
                static_cast<unsigned>(repLen > 6 ? rep[6] : 0),
                static_cast<unsigned>(repLen > 7 ? rep[7] : 0),
                static_cast<unsigned>(repLen > 8 ? rep[8] : 0),
                static_cast<unsigned>(repLen > 9 ? rep[9] : 0));
    }

    // Diagnostico de cambios desactivado: escribir al log desde el hilo HID
    // introducia latencia y volvia loco al iPega. Solo se conserva el primer
    // raw report (arriba), que se emite una vez por slot.

    // iPega/ShanWan/Android sin descriptor SDP: Report 0x07 de 10+ bytes.
    // Muchos anuncian CoD de teclado aunque el reporte sea de gamepad.
    // Reclasificar antes de la rama de teclado para no perder los ejes/botones.
    if (repLen >= 10u && rep[0] == 0x07u &&
        (s.info.fieldCount == 0u || s.info.family == HID_FAMILY_GENERIC)) {
        if (s.info.kind != HID_KIND_GAMEPAD) {
            s.info.kind     = HID_KIND_GAMEPAD;
            s.info.family   = HID_FAMILY_GENERIC;
            s.info.protocol = HID_PROTO_ANDROID;
            if (s.info.brand == HID_BRAND_GENERIC) s.info.brand = HID_BRAND_IPEGA;
            InterlockedIncrement(&g_generation);
            LogInfo("[BT-HID] slot %d Report 0x07 sin descriptor -> GAMEPAD (Android/iPega).", idx);
        }
    }

    // Teclado/raton por Bluetooth HID: misma ruta que USB y alimentan el
    // mapeador kbm. Se admiten descriptores completos y boot protocol.
    if (s.info.kind == HID_KIND_KEYBOARD || s.info.kind == HID_KIND_MOUSE ||
        s.info.kind == HID_KIND_MULTI) {
        bool any = false;
        if (s.info.kind == HID_KIND_KEYBOARD || s.info.kind == HID_KIND_MULTI) {
            HidKeyboardState kb;
            memset(&kb, 0, sizeof(kb));
            bool ok = Hid_DecodeKeyboard(s.info, rep, repLen, kb);
            if (!ok && s.info.kind == HID_KIND_KEYBOARD) {
                // Boot solo si el dispositivo es un teclado (ver usb_hid.cpp).
                const u8* b = rep;
                u16 bl = repLen;
                if (s.info.hasReportIds && bl > 1u) { b++; bl--; }
                ok = Hid_DecodeKeyboardBoot(b, bl, kb);
                if (!ok && b != rep) ok = Hid_DecodeKeyboardBoot(rep, repLen, kb);
            }
            if (ok && kb.valid) {
                memcpy(&s.keyboard, &kb, sizeof(kb));
                Kbm_UpdateKeyboard(kb);
                any = true;
            }
        }
        if (s.info.kind == HID_KIND_MOUSE || s.info.kind == HID_KIND_MULTI) {
            HidMouseState ms;
            memset(&ms, 0, sizeof(ms));
            bool ok = Hid_DecodeMouse(s.info, rep, repLen, ms);
            if (!ok && s.info.kind == HID_KIND_MOUSE) {
                const u8* b = rep;
                u16 bl = repLen;
                if (s.info.hasReportIds && bl > 1u) { b++; bl--; }
                ok = Hid_DecodeMouseBoot(b, bl, ms);
                if (!ok && b != rep) ok = Hid_DecodeMouseBoot(rep, repLen, ms);
            }
            if (ok && ms.valid) {
                memcpy(&s.mouse, &ms, sizeof(ms));
                Kbm_UpdateMouse(ms);
                any = true;
            }
        }
        if (any && s.info.kind != HID_KIND_MULTI) {
            // En un HID compuesto el mismo paquete puede traer tambien el mando:
            // se deja seguir la ruta de gamepad (los decodificadores ya ignoran
            // los reportes que no son de su tipo).
            InterlockedIncrement(&s.reports);
            InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
            return;
        }
        if (s.info.kind != HID_KIND_MULTI) return;
    }

    if (s.info.family == HID_FAMILY_XBOX_BT && rep[0] == 0x02u && repLen >= 2u) {
        HidPadState st;
        ReadPadSnapshot(s, st);
        TitleProfile_Fresh(st);
        const u8 gNow = (rep[1] & 0x01u) ? 1u : 0u;
        if (gNow != 0u) st.buttons |= HID_PAD_GUIDE_BIT;
        else            st.buttons = static_cast<u16>(st.buttons & ~HID_PAD_GUIDE_BIT);
        st.valid = 1u;
        if (gNow != 0u && s.prevGuide == 0u) {
            InterlockedExchange(&g_guideLatched, 1);
            InterlockedExchange(&s.guideLatched, 1);
        }
        s.prevGuide = gNow;
        InterlockedIncrement(&s.padSeq);
#ifdef _XBOX
        __lwsync();
#endif
        memcpy(&s.pad, &st, sizeof(st));
#ifdef _XBOX
        __lwsync();
#endif
        InterlockedIncrement(&s.padSeq);
        InterlockedIncrement(&s.reports);
        InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
        return;
    }

    // El reporte 0x11 es DS4 Bluetooth extendido (78 bytes, +2 de cabecera).
    // Reclasificar SIEMPRE que la familia siga generica, aunque el SDP haya
    // aportado un descriptor de campos (clones con descriptor incompleto).
    if (s.info.family == HID_FAMILY_GENERIC && rep[0] == 0x11u && repLen >= 10u) {
        s.info.family = HID_FAMILY_PS4;
        s.info.brand = HID_BRAND_SONY;
        s.info.model = HID_MODEL_PS4_DS4;
        s.info.protocol = HID_PROTO_PS4;
        s.info.hasReportIds = 1u;
    }
    if (switchSimple && SwitchSimpleToFull(rep, repLen, switchRep)) {
        rep = switchRep;
        repLen = sizeof(switchRep);
    }
    if (s.info.family == HID_FAMILY_GENERIC && s.info.fieldCount == 0u) {
        if (rep[0] == 0x31u && repLen >= 12u) {
            s.info.family = HID_FAMILY_PS5;
            s.info.brand = HID_BRAND_SONY;
            s.info.model = HID_MODEL_PS5_DUALSENSE;
            s.info.protocol = HID_PROTO_PS5;
            s.info.hasReportIds = 1u;
        } else if (rep[0] == 0x30u && repLen >= 12u) {
            s.info.family = HID_FAMILY_SWITCH_PRO;
            s.info.brand = HID_BRAND_NINTENDO;
            s.info.model = HID_MODEL_SWITCH_PRO;
            s.info.protocol = HID_PROTO_SWITCH;
            s.info.hasReportIds = 1u;
        } else if (rep[0] == 0x3Fu && repLen == 12u) {
            // Switch Pro en modo simple antes del subcomando 0x03 0x30.
            s.info.family = HID_FAMILY_SWITCH_PRO;
            s.info.brand = HID_BRAND_NINTENDO;
            s.info.model = HID_MODEL_SWITCH_PRO;
            s.info.protocol = HID_PROTO_SWITCH;
            s.info.hasReportIds = 1u;
            return; // no decodificar como generico
        } else if (rep[0] == 0x01u && repLen >= 49u && s.info.brand == HID_BRAND_SONY) {
            s.info.family = HID_FAMILY_PS3;
            s.info.model = HID_MODEL_PS3_DS3;
            s.info.protocol = HID_PROTO_PS3;
            s.info.hasReportIds = 1u;
        }
    }

    HidPadState st;
    memset(&st, 0, sizeof(st));
    bool decoded = false;
    NativePad native;
    bool haveNative = false;
    u8 noExt[24];
    if (wii) {
        s.wiiSet.nunchuk = s.wiiCal;
        s.wiiSet.hasNunchuk = s.wiiHasCal;
        haveNative = WiiNative_Decode(rep, repLen, s.wiiLink.ext, s.wiiLink.wide != 0u, s.wiiSet, native);
        if (haveNative && native.kind == NATIVE_WIIU_PRO) {
            st.hat = 0xFFu;
            st.valid = 1u;
            decoded = true;
        } else if (rep[0] == 0x3Du || s.info.model == HID_MODEL_WIIU_PRO) {
            return;
        } else if (repLen <= sizeof(noExt) && WiiLink_IgnoreExt(s.wiiLink)) {
            const u32 off = rep[0] == 0x32u ? 3u : rep[0] == 0x35u ? 6u : repLen;
            memcpy(noExt, rep, repLen);
            for (u32 i = off; i < repLen; ++i) noExt[i] = 0xFFu;
            rep = noExt;
        }
    }
    // iPega/Android Report 0x07: el descriptor SDP suele venir mal y mezcla
    // LT/RT. Se usa SIEMPRE el decodificador conocido (r[8]=LT, r[9]=RT) para
    // estos mandos, aunque tengan descriptor.
    const bool androidReport07 =
        (repLen >= 10u && rep[0] == 0x07u &&
         (s.info.brand == HID_BRAND_IPEGA ||
          s.info.protocol == HID_PROTO_ANDROID ||
          s.info.family == HID_FAMILY_GENERIC));
    if (androidReport07) {
        decoded = DecodeGenericBtFallback(rep, repLen, st);
    }
    // Xiaomi Mi Gamepad: reporte Bluetooth 0x04 de 21 bytes. Se intenta antes
    // del descriptor generico para Android/GameSir/Xiaomi, porque el layout
    // propietario no coincide con el descriptor estandar.
    if (!decoded && repLen >= 21u && rep[0] == 0x04u &&
        (s.info.model == HID_MODEL_ANDROID || s.info.protocol == HID_PROTO_ANDROID ||
         s.info.brand == HID_BRAND_GAMESIR || s.info.vid == 0x2717u ||
         (s.info.family == HID_FAMILY_GENERIC && s.info.fieldCount == 0u))) {
        decoded = Hid_DecodeXiaomiBt(rep, repLen, st);
        if (decoded) LogInfo("[BT-HID] slot %d reporte 0x04 -> layout Xiaomi/Android.", idx);
    }
    if (!decoded && (s.info.family != HID_FAMILY_GENERIC || s.info.fieldCount > 0u)) {
        decoded = Hid_DecodeGamepad(s.info, rep, repLen, st);
    }
    if (!decoded) {
        decoded = DecodeGenericBtFallback(rep, repLen, st);
    }

    if (decoded) {
        const u8 knownBatt = Hid_ExtractKnownBattery(s.info.vid, s.info.pid, s.info, rep, repLen);
        if (knownBatt != 0xFFu && !switchSimple) st.battery = knownBatt; // el simple no la trae
        if (wii && s.wiiHasCal) {
            WiiCalib_Apply(rep, repLen, s.wiiCal, st.leftX, st.leftY);
        }
        if (haveNative) {
            if (native.battery == 0xFFu) native.battery = s.wiiLink.battery;
            st.battery = native.battery;
            if (WiiLink_Settled(s.wiiLink)) PadModes_ApplyWii(native, s.wiiMotion, AnyLink_NowMs(), st);
            PadModes_Publish(XV_SRC_BT, static_cast<u32>(idx), native);
        }
        TitleProfile_Chain(TPROF_BT, static_cast<u32>(idx), s.mapTag, s.info, rep, repLen, st);
        const u8 guideNow = ((st.buttons & HID_PAD_GUIDE_BIT) != 0u) ? 1u : 0u;
        if (guideNow != 0u && s.prevGuide == 0u) {
            InterlockedExchange(&g_guideLatched, 1);
            InterlockedExchange(&s.guideLatched, 1);
        }
        s.prevGuide = guideNow;

        InterlockedIncrement(&s.padSeq);
#ifdef _XBOX
        __lwsync();
#endif
        memcpy(&s.pad, &st, sizeof(st));
#ifdef _XBOX
        __lwsync();
#endif
        InterlockedIncrement(&s.padSeq);
        InterlockedExchange(&s.battery, (knownBatt != 0xFFu) ? knownBatt : st.battery);
        InterlockedIncrement(&s.reports);
        InterlockedExchange(&s.lastReportMs, static_cast<LONG>(AnyLink_NowMs()));
    }
}

} // namespace

void BtHid_Reset() {
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        memset(&g_slots[i], 0, sizeof(g_slots[i]));
        InterlockedExchange(&g_slots[i].battery, 0xFF);
    }
    memset(g_pairedRing, 0, sizeof(g_pairedRing));
    g_pairedHead = 0u;
    g_pairedTail = 0u;
    InterlockedExchange(&g_guideLatched, 0);
    InterlockedIncrement(&g_generation);
}

void BtHid_BindTransport(const BtHidTransport& tr) {
    g_tr = tr;
}

void BtHid_SetCalibDir(const char* appsDir) {
    if (!appsDir || appsDir[0] == '\0') return;
    _snprintf(g_calibDir, sizeof(g_calibDir) - 1u, "%s", appsDir);
    g_calibDir[sizeof(g_calibDir) - 1u] = '\0';
}

bool BtHid_GetSlotMac(u32 index, char outMac[18]) {
    if (!outMac || index >= static_cast<u32>(BT_HID_MAX_SLOTS)) return false;
    _snprintf(outMac, 17, "%s", g_slots[index].macStr);
    outMac[17] = '\0';
    return outMac[0] != '\0';
}

void BtHid_GetDiagCounters(u32 index, u32& outConnects, u32& outSnapshotFails) {
    outConnects = 0u;
    outSnapshotFails = 0u;
    if (index >= static_cast<u32>(BT_HID_MAX_SLOTS)) return;
    outConnects = static_cast<u32>(InterlockedCompareExchange(&g_diagConnects[index], 0, 0));
    outSnapshotFails = static_cast<u32>(InterlockedCompareExchange(&g_diagSnapFails[index], 0, 0));
}

void BtHid_SetAudioCapture(AudioCapture* capture) {
    g_btAudioCapture = capture;
}

void BtHid_SetDs4AudioEnabled(bool enabled) {
    InterlockedExchange(&g_btDs4AudioEnabled, enabled ? 1 : 0);
    if (enabled && !g_btDs4SbcConfigured) {
        // 32 kHz, 16 bloques, 8 subbandas, dual, Loudness, bitpool 8 (~52 B).
        g_btDs4Sbc.Configure(32000, 8, false);
        g_btDs4SbcConfigured = true;
    }
}

bool BtHid_HasFreeSlot() {
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].active, 0, 0) == 0) {
            return true;
        }
    }
    return false;
}

bool BtHid_IsHandle(u16 aclHandle) {
    return FindSlotByHandle(aclHandle) >= 0;
}

bool BtHid_GetAddrByHandle(u16 aclHandle, u8 outBdAddr[6]) {
    if (!outBdAddr) return false;
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0) return false;
    memcpy(outBdAddr, g_slots[idx].bdAddr, 6);
    return true;
}

bool BtHid_IsMacConnected(const char* macStr) {
    if (!macStr || macStr[0] == '\0') return false;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].active, 0, 0) != 0 &&
            _stricmp(g_slots[i].macStr, macStr) == 0) {
            return true;
        }
    }
    return false;
}

bool BtHid_WantsEncryption(u16 aclHandle) {
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0) return false;
    const BtHidSlot& s = g_slots[idx];
    return (s.authRequested || s.authRetryPending) && !s.encrypted;
}

int BtHid_OnAclConnected(u16 aclHandle, const u8 bdAddr[6], const char* macStr,
                         const char* name, u32 cod, bool initiator) {
    if (aclHandle == 0u) return -1;
    int existing = FindSlotByHandle(aclHandle);
    if (existing >= 0) return existing;

    int pick = -1;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].active, 1, 0) == 0) {
            pick = i;
            break;
        }
    }
    if (pick < 0) return -1;

    BtHidSlot& s = g_slots[pick];
    memset(&s, 0, sizeof(s));
    s.aclHandle     = aclHandle;
    s.classOfDevice = cod;
    s.initiator     = initiator;
    s.sdpTxId       = 1u;
    if (bdAddr) memcpy(s.bdAddr, bdAddr, 6);
    if (macStr) {
        _snprintf(s.macStr, sizeof(s.macStr) - 1, "%s", macStr);
        s.macStr[sizeof(s.macStr) - 1] = '\0';
    }
    if (name) {
        _snprintf(s.remoteName, sizeof(s.remoteName) - 1, "%s", name);
        s.remoteName[sizeof(s.remoteName) - 1] = '\0';
    }

    InferProfileFromName(s.remoteName, s.info);
    ApplyCodKind(s);
    BuildDisplayName(s);
    InterlockedExchange(&s.battery, 0xFF);
    InterlockedExchange(&s.ready, 0);
    InterlockedExchange(&s.active, 1);
    InterlockedIncrement(&g_generation);
    InterlockedIncrement(&g_diagConnects[pick]);

    LogInfo("[BT-HID] slot %d ACL abierto h=0x%04X [%s] (%s) initiator=%d.",
            pick, static_cast<unsigned>(aclHandle), s.macStr,
            s.displayName, initiator ? 1 : 0);

    if (initiator && g_tr.sendL2capConnReq) {
        s.stage = BTHID_STAGE_SDP_OPENING;
        s.stageElapsedMs = 0u;
        g_tr.sendL2capConnReq(aclHandle, L2CAP_PSM_SDP_UUID, BT_HID_SCID_SDP(pick));
    } else {
        s.stage = BTHID_STAGE_WAIT_INCOMING;
        s.stageElapsedMs = 0u;
    }
    return pick;
}

void BtHid_OnAclDisconnected(u16 aclHandle) {
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0) return;

    BtHidSlot& s = g_slots[idx];
    const bool wasReady = (InterlockedCompareExchange(&s.ready, 0, 0) != 0);
    BtHidSlot snap = s;

    InterlockedExchange(&s.ready, 0);
    InterlockedExchange(&s.active, 0);
    memset(&s, 0, sizeof(s));
    InterlockedExchange(&s.battery, 0xFF);
    InterlockedIncrement(&g_generation);

    LogInfo("[BT-HID] slot %d desconectado: %s [%s].", idx, snap.displayName, snap.macStr);
    if (wasReady) {
        NotifyDisconnected(snap);
    }
}

void BtHid_OnSimplePairingComplete(const u8 bdAddr[6], u8 status) {
    if (!bdAddr) return;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        BtHidSlot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.active, 0, 0) == 0) continue;
        if (memcmp(s.bdAddr, bdAddr, 6) != 0) continue;
        s.sspDone = true;
        s.sspElapsedMs = 0u;
        s.stageElapsedMs = 0u;
        LogInfo("[BT-HID] slot %d Simple Pairing status=0x%02X.", i, static_cast<unsigned>(status));
        if (status != 0x00u && s.stage == BTHID_STAGE_AUTH_WAIT) {
            s.authDone = true;
            StartHidChannels(i, s);
        }
        break;
    }
}

void BtHid_OnAuthComplete(u16 aclHandle, u8 status) {
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0) return;
    BtHidSlot& s = g_slots[idx];
    s.authDone = true;
    s.stageElapsedMs = 0u;
    if (status != 0x00u) {
        LogInfo("[BT-HID] slot %d Auth status=0x%02X -> continuando a HID (fail-open).",
                idx, static_cast<unsigned>(status));
        s.authRetryPending = false;
        if (!s.ctrlRequested || !s.intrRequested) {
            StartHidChannels(idx, s);
        }
    } else if (s.encrypted) {
        s.authRetryPending = false;
        StartHidChannels(idx, s);
    }
}

void BtHid_OnSecurityReady(u16 aclHandle, bool encrypted) {
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0) return;
    BtHidSlot& s = g_slots[idx];
    s.encrypted = encrypted;
    s.stageElapsedMs = 0u;
    if (encrypted) {
        const bool shouldOpen = (s.stage == BTHID_STAGE_AUTH_WAIT) || s.authRetryPending;
        s.authRetryPending = false;
        if (shouldOpen || (s.initiator && (!s.ctrlRequested || (s.ctrlLocalConf && s.ctrlRemoteConf && !s.intrRequested)))) {
            LogInfo("[BT-HID] slot %d enlace cifrado OK -> abriendo canales HID.", idx);
            StartHidChannels(idx, s);
        }
    } else if (s.stage == BTHID_STAGE_AUTH_WAIT) {
        StartHidChannels(idx, s);
    }
}

void BtHid_OnL2capSignaling(u16 aclHandle, const u8* sigData, u16 sigLen) {
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0 || !sigData) return;
    BtHidSlot& s = g_slots[idx];

    u16 off = 0u;
    while (off + sizeof(BtHidSigHdr) <= sigLen) {
        const BtHidSigHdr* sig = reinterpret_cast<const BtHidSigHdr*>(sigData + off);
        const u16 cmdLen = HidLe16(sig->lenLe);
        if (off + sizeof(BtHidSigHdr) + cmdLen > sigLen) break;
        const u8* body = sigData + off + sizeof(BtHidSigHdr);

        if (sig->code == SIG_INFO_REQ && cmdLen >= 2u) {
            const u16 infoType = HidReadLe16(body);
            if (infoType == 0x0002u) {
                u8 rsp[8] = { 0x02u, 0x00u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u };
                SendSigPacket(aclHandle, SIG_INFO_RSP, sig->id, rsp, sizeof(rsp));
            } else {
                u8 rsp[4] = { body[0], body[1], 0x01u, 0x00u };
                SendSigPacket(aclHandle, SIG_INFO_RSP, sig->id, rsp, sizeof(rsp));
            }
        } else if (sig->code == SIG_ECHO_REQ) {
            SendSigPacket(aclHandle, SIG_ECHO_RSP, sig->id, NULL, 0u);
        } else if (sig->code == SIG_CONN_REQ && cmdLen >= sizeof(BtHidConnReq)) {
            const BtHidConnReq* creq = reinterpret_cast<const BtHidConnReq*>(body);
            const u16 psm        = HidLe16(creq->psmLe);
            const u16 remoteScid = HidLe16(creq->scidLe);
            s.stageElapsedMs = 0u;
            if (psm == L2CAP_PSM_SDP_UUID && g_tr.sendL2capConnRsp && g_tr.sendL2capConfigReq) {
                s.sdpInAccepted  = true;
                s.sdpDcid        = remoteScid;
                s.sdpLocalConf   = false;
                s.sdpRemoteConf  = false;
                LogInfo("[BT-HID] slot %d ConnReq SDP entrante (scid=0x%04X).", idx, static_cast<unsigned>(remoteScid));
                g_tr.sendL2capConnRsp(aclHandle, sig->id, BT_HID_SCID_SDP(idx), remoteScid, 0u, 0u);
                g_tr.sendL2capConfigReq(aclHandle, s.sdpDcid, true);
            } else if (psm == L2CAP_PSM_HID_CTRL && g_tr.sendL2capConnRsp && g_tr.sendL2capConfigReq) {
                s.ctrlDcid       = remoteScid;
                s.ctrlLocalConf  = false;
                s.ctrlRemoteConf = false;
                s.ctrlRequested  = true;
                LogInfo("[BT-HID] slot %d ConnReq HID_CTRL (scid=0x%04X).", idx, static_cast<unsigned>(remoteScid));
                g_tr.sendL2capConnRsp(aclHandle, sig->id, BT_HID_SCID_CTRL(idx), remoteScid, 0u, 0u);
                g_tr.sendL2capConfigReq(aclHandle, s.ctrlDcid, false);
            } else if (psm == L2CAP_PSM_HID_INTR && g_tr.sendL2capConnRsp && g_tr.sendL2capConfigReq) {
                s.intrDcid       = remoteScid;
                s.intrLocalConf  = false;
                s.intrRemoteConf = false;
                s.intrRequested  = true;
                LogInfo("[BT-HID] slot %d ConnReq HID_INTR (scid=0x%04X).", idx, static_cast<unsigned>(remoteScid));
                g_tr.sendL2capConnRsp(aclHandle, sig->id, BT_HID_SCID_INTR(idx), remoteScid, 0u, 0u);
                g_tr.sendL2capConfigReq(aclHandle, s.intrDcid, false);
            } else if (g_tr.sendL2capConnRsp) {
                g_tr.sendL2capConnRsp(aclHandle, sig->id, 0u, remoteScid, 0x0002u, 0u);
            }
        } else if (sig->code == SIG_CONN_RSP && cmdLen >= sizeof(BtHidConnRsp)) {
            const BtHidConnRsp* rsp = reinterpret_cast<const BtHidConnRsp*>(body);
            const u16 dcid   = HidLe16(rsp->dcidLe);
            const u16 scid   = HidLe16(rsp->scidLe);
            const u16 result = HidLe16(rsp->resultLe);
            if (result == 0x0000u) {
                if (scid == BT_HID_SCID_SDP(idx)) {
                    s.sdpDcid = dcid;
                    if (g_tr.sendL2capConfigReq) g_tr.sendL2capConfigReq(aclHandle, dcid, true);
                } else if (scid == BT_HID_SCID_CTRL(idx)) {
                    s.ctrlDcid = dcid;
                    if (g_tr.sendL2capConfigReq) g_tr.sendL2capConfigReq(aclHandle, dcid, false);
                } else if (scid == BT_HID_SCID_INTR(idx)) {
                    s.intrDcid = dcid;
                    if (g_tr.sendL2capConfigReq) g_tr.sendL2capConfigReq(aclHandle, dcid, false);
                }
            } else if (result != 0x0001u) {
                if (scid == BT_HID_SCID_SDP(idx)) {
                    // SDP rechazado -> fail-open directo a HID_CTRL + HID_INTR
                    StartHidChannels(idx, s);
                } else if (scid == BT_HID_SCID_CTRL(idx) || scid == BT_HID_SCID_INTR(idx)) {
                    if ((result == 0x0003u || result == 0x0005u) && s.securityRetries < 3u) {
                        ++s.securityRetries;
                        if (scid == BT_HID_SCID_CTRL(idx)) {
                            s.ctrlRequested = false;
                            s.ctrlDcid = 0u;
                        } else {
                            s.intrRequested = false;
                            s.intrDcid = 0u;
                        }
                        s.authRetryPending = true;
                        s.stageElapsedMs = 0u;
                        LogInfo("[BT-HID] slot %d Security Block L2CAP res=0x%04X -> esperando seguridad (%u/3).",
                                idx, static_cast<unsigned>(result), static_cast<unsigned>(s.securityRetries));
                        if (!s.authRequested && g_tr.requestAuth) {
                            s.authRequested = true;
                            g_tr.requestAuth(aclHandle);
                        } else if (s.encrypted) {
                            s.authRetryPending = false;
                            StartHidChannels(idx, s);
                        }
                    } else {
                        LogError("[BT-HID] slot %d rechazo L2CAP HID scid=0x%04X res=0x%04X.",
                                 idx, static_cast<unsigned>(scid), static_cast<unsigned>(result));
                    }
                }
            }
        } else if (sig->code == SIG_CONF_REQ && cmdLen >= sizeof(BtHidConfReq)) {
            const BtHidConfReq* creq = reinterpret_cast<const BtHidConfReq*>(body);
            const u16 localCid = HidLe16(creq->dcidLe);
            const u16 flags    = HidLe16(creq->flagsLe);
            const int which    = SlotFromLocalCid(idx, localCid);
            u16 remoteCid = 0u;
            if (which == 1) remoteCid = s.sdpDcid;
            else if (which == 2) remoteCid = s.ctrlDcid;
            else if (which == 3) remoteCid = s.intrDcid;

            if (remoteCid != 0u && g_tr.sendL2capConfigRsp) {
                g_tr.sendL2capConfigRsp(aclHandle, sig->id, remoteCid);
                if ((flags & 0x0001u) == 0u) {
                    if (which == 1) {
                        s.sdpRemoteConf = true;
                        if (s.sdpLocalConf && !s.sdpInAccepted && s.stage == BTHID_STAGE_SDP_OPENING) {
                            s.stage = BTHID_STAGE_SDP_QUERY;
                            s.stageElapsedMs = 0u;
                            SendSdpHidQuery(s);
                        }
                    } else if (which == 2) {
                        s.ctrlRemoteConf = true;
                        if (s.ctrlLocalConf && !s.intrRequested) {
                            if (s.initiator) {
                                StartHidChannels(idx, s);
                            } else {
                                s.stageElapsedMs = 0u;
                            }
                        }
                    } else if (which == 3) {
                        s.intrRemoteConf = true;
                        ActivateReadyIfOpen(idx, s);
                    }
                }
            }
        } else if (sig->code == SIG_CONF_RSP && cmdLen >= sizeof(BtHidConfRsp)) {
            const BtHidConfRsp* crsp = reinterpret_cast<const BtHidConfRsp*>(body);
            const u16 scid   = HidLe16(crsp->scidLe);
            const u16 result = HidLe16(crsp->resultLe);
            const int which  = SlotFromLocalCid(idx, scid);
            if (result == 0x0000u) {
                if (which == 1) {
                    s.sdpLocalConf = true;
                    if (s.sdpRemoteConf && !s.sdpInAccepted && s.stage == BTHID_STAGE_SDP_OPENING) {
                        s.stage = BTHID_STAGE_SDP_QUERY;
                        s.stageElapsedMs = 0u;
                        SendSdpHidQuery(s);
                    }
                } else if (which == 2) {
                    s.ctrlLocalConf = true;
                    if (s.ctrlRemoteConf && !s.intrRequested) {
                        if (s.initiator) {
                            StartHidChannels(idx, s);
                        } else {
                            s.stageElapsedMs = 0u;
                        }
                    }
                } else if (which == 3) {
                    s.intrLocalConf = true;
                    ActivateReadyIfOpen(idx, s);
                }
            } else if (result == 0x0001u && g_tr.sendL2capConfigReq) {
                u16 dcid = 0u;
                if (which == 1) dcid = s.sdpDcid;
                else if (which == 2) dcid = s.ctrlDcid;
                else if (which == 3) dcid = s.intrDcid;
                if (dcid != 0u) g_tr.sendL2capConfigReq(aclHandle, dcid, false);
            }
        } else if (sig->code == SIG_DISCONN_REQ && cmdLen >= 4u) {
            const u16 dcid = HidReadLe16(body);
            const u16 scid = HidReadLe16(body + 2);
            u8 rsp[4] = { body[0], body[1], body[2], body[3] };
            SendSigPacket(aclHandle, SIG_DISCONN_RSP, sig->id, rsp, sizeof(rsp));
            (void)scid;
            const int which = SlotFromLocalCid(idx, dcid);
            if (which == 1) {
                s.sdpDcid = 0u;
                s.sdpLocalConf = false;
                s.sdpRemoteConf = false;
            } else if (which == 2) {
                s.ctrlDcid = 0u;
                s.ctrlLocalConf = false;
                s.ctrlRemoteConf = false;
            } else if (which == 3) {
                s.intrDcid = 0u;
                s.intrLocalConf = false;
                s.intrRemoteConf = false;
                InterlockedExchange(&s.ready, 0);
            }
        } else if (sig->code == SIG_CMD_REJECT) {
            if (s.stage == BTHID_STAGE_SDP_OPENING || s.stage == BTHID_STAGE_SDP_QUERY) {
                StartHidChannels(idx, s);
            }
        }

        off = static_cast<u16>(off + sizeof(BtHidSigHdr) + cmdLen);
    }
}

void BtHid_OnL2capData(u16 aclHandle, u16 localCid, const u8* payload, u16 len) {
    int idx = FindSlotByHandle(aclHandle);
    if (idx < 0 || !payload || len == 0u) return;
    BtHidSlot& s = g_slots[idx];

    const int which = SlotFromLocalCid(idx, localCid);
    if (which == 1) {
        HandleSdpResponse(idx, s, payload, len);
    } else if (which == 2) {
        // HID_CTRL: responder Handshake Successful si el mando envia comando.
        const u8 msgType = static_cast<u8>((payload[0] >> 4) & 0x0Fu);
        if (msgType == 0x01u || msgType == 0x04u || msgType == 0x05u ||
            msgType == 0x06u || msgType == 0x07u) {
            if (g_tr.sendL2capData && s.ctrlDcid != 0u) {
                static const u8 kAck[1] = { 0x00u };
                g_tr.sendL2capData(aclHandle, s.ctrlDcid, kAck, 1u);
            }
        }
    } else if (which == 3) {
        HandleHidIntrData(idx, s, payload, len);
    }
}

void BtHid_OnRemoteName(const u8 bdAddr[6], const char* name) {
    if (!bdAddr || !name || name[0] == '\0') return;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        BtHidSlot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.active, 0, 0) == 0) continue;
        if (memcmp(s.bdAddr, bdAddr, 6) != 0) continue;

        _snprintf(s.remoteName, sizeof(s.remoteName) - 1, "%s", name);
        s.remoteName[sizeof(s.remoteName) - 1] = '\0';

        HidDeviceInfo byName;
        InferProfileFromName(s.remoteName, byName);
        const bool keepDescriptorIdentity =
            (s.info.fieldCount != 0u) &&
            (s.info.family != HID_FAMILY_GENERIC) &&
            (byName.family == HID_FAMILY_GENERIC);
        if (s.info.fieldCount == 0u) {
            s.info = byName;
        } else if (!keepDescriptorIdentity) {
            s.info.brand    = byName.brand;
            s.info.model    = byName.model;
            s.info.protocol = byName.protocol;
            if (byName.family != HID_FAMILY_GENERIC) s.info.family = byName.family;
            if (byName.vid != 0u) s.info.vid = byName.vid;
            if (byName.pid != 0u) s.info.pid = byName.pid;
        }
        ApplyCodKind(s);
        BuildDisplayName(s);
        InterlockedIncrement(&g_generation);
        LogInfo("[BT-HID] slot %d nombre remoto: %s -> familia=%s.",
                i, s.displayName, Hid_FamilyName(s.info.family));

        if (InterlockedCompareExchange(&s.ready, 0, 0) != 0) {
            PushPairedDevice(s);
            if (s.info.family == HID_FAMILY_WII_REMOTE) {
                // El nombre llega despues de abrir HID; reenviar LED/modo 0x35
                // para habilitar Nunchuk y reporte continuo.
                s.handshakeSent = false;
                SendFamilyHandshake(s);
            } else if (InterlockedCompareExchange(&s.reports, 0, 0) == 0) {
                s.handshakeSent = false;
                SendFamilyHandshake(s);
            }
        }
        break;
    }
}

bool BtHid_GetSlotMetaByAddr(const u8 bdAddr[6], char* outName, int nameCap, u32& outCod) {
    outCod = 0u;
    if (outName && nameCap > 0) outName[0] = '\0';
    if (!bdAddr) return false;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        const BtHidSlot& s = g_slots[i];
        if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.active), 0, 0) == 0) continue;
        if (memcmp(s.bdAddr, bdAddr, 6) != 0) continue;
        outCod = (s.classOfDevice != 0u) ? s.classOfDevice : 0x002508u;
        if (outName && nameCap > 0) {
            const char* n = (s.remoteName[0] != '\0') ? s.remoteName : s.displayName;
            _snprintf(outName, nameCap - 1, "%s", n ? n : "");
            outName[nameCap - 1] = '\0';
        }
        return true;
    }
    return false;
}

bool BtHid_ConsumePairedDevice(u8 outBdAddr[6], char outMac[18], char outName[64], u32& outCod) {
    if (g_pairedTail == g_pairedHead) return false;
    const BtHidPairedItem& it = g_pairedRing[g_pairedTail];
    if (outBdAddr) memcpy(outBdAddr, it.bdAddr, 6);
    if (outMac) {
        _snprintf(outMac, 17, "%s", it.macStr);
        outMac[17] = '\0';
    }
    if (outName) {
        _snprintf(outName, 63, "%s", it.name);
        outName[63] = '\0';
    }
    outCod = it.cod;
    g_pairedTail = static_cast<u8>((g_pairedTail + 1u) % static_cast<u8>(kPairedRingCap));
    return true;
}

void BtHid_Tick(u32 elapsedMs) {
    const DWORD now = AnyLink_NowMs();
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        BtHidSlot& s = g_slots[i];
        if (InterlockedCompareExchange(&s.active, 0, 0) == 0) continue;
        if (s.stage == BTHID_STAGE_READY) {
            s.readyElapsedMs += elapsedMs;
            if (s.handshakePending && s.handshakeTries < 40u && (now - s.handshakeRetryMs) >= 100u) {
                ++s.handshakeTries;
                s.handshakeSent = false;
                SendFamilyHandshake(s);
            }
            // Switch Pro: si aun no llega algun informe 0x30 (modo completo),
            // reintentar el subcomando 0x03 0x30 aunque ya esten llegando los
            // 0x3F simples. Antes solo se reintentaba si reports==0, y como el
            // mando manda 0x3F desde el primer instante, nunca se reintentaba.
            if (s.info.family == HID_FAMILY_SWITCH_PRO && s.intrDcid != 0u && !s.switchFull) {
                if (s.switchRetryMs == 0u || (now - s.switchRetryMs) >= 1000u) {
                    s.switchRetryMs = now ? now : 1u;
                    SendSwitchProSubcmd(s, 0x03u, 0x30u);
                }
            }
            if (InterlockedCompareExchange(&s.reports, 0, 0) == 0 &&
                !s.wakeProbeSent && s.readyElapsedMs >= 1200u) {
                s.wakeProbeSent = true;
                if (s.ctrlDcid != 0u && g_tr.sendL2capData) {
                    if (IsDs3Candidate(s)) {
                        static const u8 kDs3Wake[6] = { 0x53u, 0xF4u, 0x42u, 0x03u, 0x00u, 0x00u };
                        g_tr.sendL2capData(s.aclHandle, s.ctrlDcid, kDs3Wake, sizeof(kDs3Wake));
                        SendPs3OutputReport(s, 0u, 0u, static_cast<u8>(s.lastPlayer & 3u));
                        LogInfo("[BT-HID] slot %d sin reportes -> enviado wake PS3 BT 0xF4.", i);
                    }
                    if (s.info.family == HID_FAMILY_SWITCH_PRO && s.intrDcid != 0u) {
                        SendSwitchProSubcmd(s, 0x03u, 0x30u);
                        LogInfo("[BT-HID] slot %d sin reportes -> reenviado Switch Pro 0x03 0x30.", i);
                    }
                }
            }

            // Lectura de calibracion Wii sin respuesta: un reintento; despues
            // se sigue con la guardada o con los valores por defecto.
            if (s.wiiCalPending && (now - s.wiiCalReqMs) >= 1500u) {
                if (s.wiiCalTries < 2u) {
                    RequestWiiCalib(s);
                } else {
                    s.wiiCalPending = 0u;
                    LogInfo("[BT-HID] slot %d Wii: la lectura de calibracion no responde (%s).",
                            i, s.wiiHasCal ? "se usa la guardada" : "valores por defecto");
                }
            }

            ServiceWiiLink(i, s, now);
            ServiceSlotRumble(s, now);

            // Audio DS4 por Bluetooth: enviar la trama SBC cada ~4 ms.
            if (InterlockedCompareExchange(&g_btDs4AudioEnabled, 0, 0) != 0 &&
                (now - g_lastDs4AudioMs) >= 4u) {
                g_lastDs4AudioMs = now;
                SendDs4BtAudio(s);
            }
            continue;
        }

        s.stageElapsedMs += elapsedMs;
        if (s.authRetryPending) {
            if (s.sspDone) {
                s.sspElapsedMs += elapsedMs;
                if (s.sspElapsedMs >= 500u) {
                    s.authRetryPending = false;
                    StartHidChannels(i, s);
                }
            } else if (s.stageElapsedMs >= 2500u) {
                s.authRetryPending = false;
                StartHidChannels(i, s);
            }
        } else if (s.stage == BTHID_STAGE_AUTH_WAIT) {
            if ((s.authDone && s.stageElapsedMs >= 600u) || s.stageElapsedMs >= 3500u) {
                LogInfo("[BT-HID] slot %d auth timeout/listo -> abriendo canales HID.", i);
                StartHidChannels(i, s);
            }
        } else if (s.stage == BTHID_STAGE_SDP_OPENING || s.stage == BTHID_STAGE_SDP_QUERY) {
            if (s.stageElapsedMs >= 2000u) {
                LogInfo("[BT-HID] slot %d SDP timeout -> abriendo HID CTRL/INTR (fail-open).", i);
                StartHidChannels(i, s);
            }
        } else if (s.stage == BTHID_STAGE_WAIT_INCOMING) {
            if (s.ctrlLocalConf && s.ctrlRemoteConf && !s.intrRequested && s.stageElapsedMs >= 1500u) {
                LogInfo("[BT-HID] slot %d CTRL listo sin INTR entrante -> abriendo HID_INTR.", i);
                StartHidChannels(i, s);
            } else if (s.stageElapsedMs >= 3500u && !s.ctrlRequested) {
                LogInfo("[BT-HID] slot %d mando entrante en espera -> abriendo HID CTRL/INTR.", i);
                StartHidChannels(i, s);
            }
        } else if (s.stage == BTHID_STAGE_CTRL_OPENING || s.stage == BTHID_STAGE_INTR_OPENING) {
            // Reintentar las peticiones L2CAP HID si el mando no respondio en
            // 4 s. Sin esto, una peticion perdida (iPega, clones DS4) dejaba el
            // canal sin abrir y se perdia la conexion a los 15 s.
            if (s.stageElapsedMs >= 4000u && s.chRetry < 2u) {
                if (s.ctrlDcid == 0u && g_tr.sendL2capConnReq) {
                    ++s.chRetry;
                    s.ctrlRequested = true;
                    g_tr.sendL2capConnReq(s.aclHandle, L2CAP_PSM_HID_CTRL, BT_HID_SCID_CTRL(i));
                    LogInfo("[BT-HID] slot %d reintento HID_CTRL (%u).",
                            i, static_cast<unsigned>(s.chRetry));
                } else if (s.intrDcid == 0u && s.ctrlLocalConf && s.ctrlRemoteConf &&
                           g_tr.sendL2capConnReq) {
                    ++s.chRetry;
                    s.intrRequested = true;
                    g_tr.sendL2capConnReq(s.aclHandle, L2CAP_PSM_HID_INTR, BT_HID_SCID_INTR(i));
                    LogInfo("[BT-HID] slot %d reintento HID_INTR (%u).",
                            i, static_cast<unsigned>(s.chRetry));
                }
            }
            // Algunos mandos (Switch Pro/DS4 clones/iPega) tardan >8 s tras el
            // SSP en abrir los canales HID. 15 s evita el falso timeout.
            if (s.stageElapsedMs >= 15000u) {
                LogError("[BT-HID] slot %d timeout abriendo canales HID.", i);
                if (g_tr.disconnectAcl && s.aclHandle != 0u) {
                    const u16 h = s.aclHandle;
                    g_tr.disconnectAcl(h);
                    BtHid_OnAclDisconnected(h);
                } else {
                    BtHid_OnAclDisconnected(s.aclHandle);
                }
            }
        }
    }
}

bool BtHid_GetSlotGamepadState(u32 index, HidPadState& out) {
    if (index < static_cast<u32>(BT_HID_MAX_SLOTS)) {
        const BtHidSlot& s = g_slots[index];
        if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) {
            memset(&out, 0, sizeof(out));
            return false;
        }
        if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.active), 0, 0) != 0 &&
            InterlockedCompareExchange(const_cast<volatile LONG*>(&s.ready), 0, 0) != 0 &&
            InterlockedCompareExchange(const_cast<volatile LONG*>(&s.reports), 0, 0) > 0) {
            HidPadState st;
            ReadPadSnapshot(s, st);
            if (st.valid) {
                memcpy(&out, &st, sizeof(out));
                return true;
            }
        }
    }
    memset(&out, 0, sizeof(out));
    return false;
}

bool BtHid_IsSlotReadyWithData(u32 index) {
    if (index >= static_cast<u32>(BT_HID_MAX_SLOTS)) return false;
    const BtHidSlot& s = g_slots[index];
    if (s.info.kind != HID_KIND_GAMEPAD && s.info.kind != HID_KIND_MULTI) return false;
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.active), 0, 0) == 0) return false;
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.ready), 0, 0) == 0) return false;
    return InterlockedCompareExchange(const_cast<volatile LONG*>(&s.reports), 0, 0) > 0;
}

bool BtHid_GetSlotStatus(u32 index, HidUsbStatus& out) {
    memset(&out, 0, sizeof(out));
    if (index >= static_cast<u32>(BT_HID_MAX_SLOTS)) return false;
    const BtHidSlot& s = g_slots[index];
    if (InterlockedCompareExchange(const_cast<volatile LONG*>(&s.active), 0, 0) == 0) return false;

    out.attached    = 1u;
    out.ready       = static_cast<u8>(InterlockedCompareExchange(const_cast<volatile LONG*>(&s.ready), 0, 0) ? 1u : 0u);
    out.kind        = s.info.kind;
    out.brand       = s.info.brand;
    out.model       = s.info.model;
    out.hidProtocol = s.info.protocol;
    out.transport   = 2u; // Bluetooth HID
    out.index       = static_cast<u8>(index);
    out.vid         = s.info.vid;
    out.pid         = s.info.pid;
    out.reports     = static_cast<u32>(InterlockedCompareExchange(const_cast<volatile LONG*>(&s.reports), 0, 0));
    out.lastReportMs = static_cast<u32>(InterlockedCompareExchange(const_cast<volatile LONG*>(&s.lastReportMs), 0, 0));
    const LONG b = InterlockedCompareExchange(const_cast<volatile LONG*>(&s.battery), 0, 0);
    out.battery = (b < 0 || b > 100) ? 0xFFu : static_cast<u8>(b);
    ReadPadSnapshot(s, out.pad);
    out.keyboard = s.keyboard;
    out.mouse = s.mouse;
    _snprintf(out.name, sizeof(out.name) - 1, "%s", s.displayName);
    out.name[sizeof(out.name) - 1] = '\0';
    return true;
}

u32 BtHid_GetDeviceCount() {
    u32 n = 0u;
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].active, 0, 0) != 0) ++n;
    }
    return n;
}

u32 BtHid_GetGeneration() {
    return static_cast<u32>(InterlockedCompareExchange(&g_generation, 0, 0));
}

bool BtHid_ConsumeSlotGuidePressed(u32 index) {
    if (index >= static_cast<u32>(BT_HID_MAX_SLOTS)) return false;
    return InterlockedExchange(&g_slots[index].guideLatched, 0) != 0;
}

void BtHid_SetSlotRumble(u32 index, u16 left, u16 right, u8 playerIdx) {
    if (index >= static_cast<u32>(BT_HID_MAX_SLOTS)) return;
    BtHidSlot& s = g_slots[index];
    if (InterlockedCompareExchange(&s.active, 0, 0) == 0) return;
    InterlockedExchange(&s.targetLeftMotor, static_cast<LONG>(left));
    InterlockedExchange(&s.targetRightMotor, static_cast<LONG>(right));
    InterlockedExchange(&s.targetPlayer, static_cast<LONG>(playerIdx & 3u));
    InterlockedExchange(&s.rumblePending, 1);
}

static int FindSlotByAddr(const u8 bdAddr[6]) {
    for (int i = 0; i < BT_HID_MAX_SLOTS; ++i) {
        if (InterlockedCompareExchange(&g_slots[i].active, 0, 0) != 0 &&
            memcmp(g_slots[i].bdAddr, bdAddr, 6) == 0) return i;
    }
    return -1;
}

int BtHid_LinkLevel(const u8 bdAddr[6]) {
    const int i = FindSlotByAddr(bdAddr);
    if (i < 0) return 0;
    return InterlockedCompareExchange(&g_slots[i].ready, 0, 0) != 0 ? 2 : 1;
}

bool BtHid_GetHandleByAddr(const u8 bdAddr[6], u16& outHandle) {
    const int i = FindSlotByAddr(bdAddr);
    if (i < 0) return false;
    outHandle = g_slots[i].aclHandle;
    return outHandle != 0u;
}

bool BtHid_GetSlotAddr(u32 index, u8 outAddr[6]) {
    if (index >= static_cast<u32>(BT_HID_MAX_SLOTS) ||
        InterlockedCompareExchange(&g_slots[index].active, 0, 0) == 0) return false;
    memcpy(outAddr, g_slots[index].bdAddr, 6);
    return true;
}
