// SPDX-License-Identifier: GPL-3.0-or-later
#include "ble_hogp.h"
#include "device_report.h"
#include "ble_gatt.h"
#include "ble_link_policy.h"
#include "rumble_radio.h"
#include "config_store.h"
#include "logger.h"
#include "pad_map.h"
#include "title_profile.h"

#include <stdio.h>
#include <string.h>
#ifdef _XBOX
#include <xtl.h>
#endif

// ---------------------------------------------------------------------------
// HCI LE / SMP
// ---------------------------------------------------------------------------
static const u16 HCI_OP_DISCONNECT              = 0x0406u;
static const u16 HCI_OP_READ_BD_ADDR            = 0x1009u;
static const u16 HCI_OP_LE_CREATE_CONNECTION    = 0x200Du;
static const u16 HCI_OP_LE_CREATE_CONN_CANCEL   = 0x200Eu;
static const u16 HCI_OP_LE_SET_SCAN_ENABLE      = 0x200Cu;
static const u16 HCI_OP_LE_ENCRYPT              = 0x2017u;
static const u16 HCI_OP_LE_RAND                 = 0x2018u;
static const u16 HCI_OP_LE_START_ENCRYPTION     = 0x2019u;
static const u16 HCI_OP_LE_CONNECTION_UPDATE    = 0x2013u;
static const u16 HCI_OP_LE_PARAM_REQ_REPLY      = 0x2020u;
static const u16 HCI_OP_LE_PARAM_REQ_NEG_REPLY  = 0x2021u;

static const u8  HCI_EVT_DISCONNECTION_COMPLETE = 0x05u;
static const u8  HCI_EVT_ENCRYPTION_CHANGE      = 0x08u;
static const u8  HCI_EVT_COMMAND_COMPLETE       = 0x0Eu;
static const u8  HCI_EVT_COMMAND_STATUS         = 0x0Fu;
static const u8  HCI_EVT_LE_META                = 0x3Eu;

static const u8  LE_SUBEVT_CONN_COMPLETE        = 0x01u;
static const u8  LE_SUBEVT_CONN_UPDATE_COMPLETE = 0x03u;
static const u8  LE_SUBEVT_REMOTE_FEATURES      = 0x04u;
static const u8  LE_SUBEVT_REMOTE_CONN_PARAM    = 0x06u;
static const u8  LE_SUBEVT_ENH_CONN_COMPLETE    = 0x0Au;

static const u16 L2CAP_CID_ATT = 0x0004u;
static const u16 L2CAP_CID_SMP = 0x0006u;

static const u8 SMP_PAIRING_REQUEST   = 0x01u;
static const u8 SMP_PAIRING_RESPONSE  = 0x02u;
static const u8 SMP_PAIRING_CONFIRM   = 0x03u;
static const u8 SMP_PAIRING_RANDOM    = 0x04u;
static const u8 SMP_PAIRING_FAILED    = 0x05u;
static const u8 SMP_ENCRYPTION_INFO   = 0x06u;
static const u8 SMP_MASTER_ID         = 0x07u;
static const u8 SMP_IDENTITY_INFO     = 0x08u;
static const u8 SMP_IDENTITY_ADDRESS  = 0x09u;
static const u8 SMP_SECURITY_REQUEST  = 0x0Bu;

// XInput: bit Guide. Se mantiene local para no exponer constantes internas.
static const u16 kGuideBit = 0x0400u;

enum BleState {
    BLE_IDLE = 0,
    BLE_CONNECTING,
    BLE_SMP_REQUEST,
    BLE_SMP_CONFIRM,
    BLE_SMP_RANDOM,
    BLE_SMP_ENCRYPT,
    BLE_GATT,
    BLE_READY
};

static BleHogpSendHciCmdFn  g_sendCmd = 0;
static BleHogpSendL2capFn   g_sendL2cap = 0;
static BleHogpSendHciWaitFn g_sendWait = 0;

static BleState g_state = BLE_IDLE;
static u16 g_handle = 0;
static u8  g_peerAddr[6];
static u8  g_peerAddrType = 0;
static u8  g_localAddr[6];

static BleGattClient g_gatt;
static HidPadState g_pad;
static HidDeviceInfo g_bleMap;
static bool g_bleHaveMap = false;
static u8 g_blePadId = 0;       // Report ID del informe de mando; 0 = el mapa no usa IDs
static u8 g_blePadBytes = 0;    // lo que ocupa ese informe sin el ID
static bool g_bleNoId = false;  // visto: las notificaciones llegan sin el ID
static bool g_stadia = false;
static bool g_steamBle = false;
// Ensamblador HOGP Valve Steam Controller BLE (report ID 0x03, segmentos de 18 B).
static SteamBleState g_steamBleState;
static volatile bool g_padReady = false;
static volatile bool g_guidePending = false;
static u32 g_msSinceAttRx = 0;     // ms desde el ultimo ATT recibido
static u32 g_msSinceConnect = 0;
static bool g_attPending = false; // peticion ATT propia sin respuesta
static u32 g_msAttPending = 0;
static u32 g_bondLoadRetryMs = 0;
static int g_connParamLogs = 0;
static u32 g_connectElapsedMs = 0;
static u32 g_reports = 0;
static char g_peerName[64] = "";
static const u32 kBattPollMs = 60000u;
static u32 g_battMs = 0;

// Reensamblado L2CAP de la conexion LE (un solo enlace BLE).
static u8  g_rxBuf[512];
static u16 g_rxLen = 0;
static u16 g_rxExpected = 0;
static bool g_rxActive = false;

// SMP (legacy Just Works, con bonding opcional).
static u8  g_preq[7];
static u8  g_pres[7];
static u8  g_localRand[16];
static u8  g_peerRand[16];
static u8  g_peerConfirm[16];
static u8  g_stk[16];
static bool g_gotPeerConfirm = false;

// Distribucion de claves SMP (fase 3). GATT arranca cuando ambos lados acaban.
static bool g_pairing = false;      // emparejamiento nuevo, no reconnect con LTK
static bool g_encrypted = false;
static u16  g_keysReceived = 0;     // bit n = codigo SMP n recibido
static u8   g_nextKeyToSend = 0;
static u32  g_keyWaitMs = 0;

// Bonding (LTK distribuida por el mando). Se conserva solo en RAM; sirve
// para reconectar sin re-emparejar durante la misma sesion de consola.
static bool g_haveLtk = false;
static u8   g_ltk[16];
static u8   g_ltkRand[8];
static u16  g_ltkEdiv = 0;

// Bonds en disco (ble_bonds.bin). La LTK es un secreto: nunca en logs.
static BleBondTable g_bonds;
static bool g_bondsLoaded = false;
static bool g_bondsConnectTried = false; // carga unica desde StartConnect
static char g_bondDir[260] = "";
static volatile bool g_bondRemovePending = false;
static u8 g_bondRemoveAddr[6];
static bool g_bondSavePending = false;
#ifdef _XBOX
static volatile LONG g_bondLock = 0;
#endif

// La vibracion la pide el hilo de XInput y la envia el del Bluetooth (Tick).
static volatile u32 g_rumbleAsk = 0;        // izquierdo << 16 | derecho
static volatile bool g_rumbleAsked = false;
static RadioRumble g_rumble;
static u32 g_rumbleClockMs = 0;

static void PutLe16(u8* p, u16 v) {
    p[0] = static_cast<u8>(v & 0xFFu);
    p[1] = static_cast<u8>((v >> 8) & 0xFFu);
}

// ForgetDevice llega por el hilo IPC; el resto por el worker.
struct BondLock {
    BondLock() {
#ifdef _XBOX
        while (InterlockedCompareExchange(&g_bondLock, 1, 0) != 0) Sleep(1);
#endif
    }
    ~BondLock() {
#ifdef _XBOX
        InterlockedExchange(&g_bondLock, 0);
#endif
    }
};

static bool ReadBondFile(const char* path, BleBondTable& table) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    u8 buf[kBleBondsMaxSize + 1u];
    const size_t n = fread(buf, 1u, sizeof(buf), f);
    fclose(f);
    const bool ok = BleBonds_Parse(buf, n, table);
    memset(buf, 0, sizeof(buf));
    if (!ok) LogError("[BLE] ble_bonds.bin ignorado: formato o CRC no validos.");
    return true;
}

// Con el lock tomado. Si la unidad aun no esta montada se reintenta despues.
static void LoadBondsLocked() {
    if (g_bondsLoaded || g_bondDir[0] == '\0') return;
    char path[300];
    char tmp[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\ble_bonds.bin", g_bondDir);
    _snprintf(tmp, sizeof(tmp) - 1u, "%s\\ble_bonds.tmp", g_bondDir);
    path[sizeof(path) - 1u] = '\0';
    tmp[sizeof(tmp) - 1u] = '\0';
    BleBondTable fromDisk;
    BleBonds_Clear(fromDisk);
    // El .tmp solo queda si se corto el guardado entre borrar y renombrar.
    if (ReadBondFile(path, fromDisk) || ReadBondFile(tmp, fromDisk)) {
        // Lo que ya este en memoria es mas reciente que el archivo.
        for (int i = 0; i < g_bonds.count; ++i) BleBonds_Upsert(fromDisk, g_bonds.items[i]);
        g_bonds = fromDisk;
        g_bondsLoaded = true;
    }
}

static void SaveBondsLocked() {
    if (g_bondDir[0] == '\0') return;
    char path[300];
    char tmp[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\ble_bonds.bin", g_bondDir);
    _snprintf(tmp, sizeof(tmp) - 1u, "%s\\ble_bonds.tmp", g_bondDir);
    path[sizeof(path) - 1u] = '\0';
    tmp[sizeof(tmp) - 1u] = '\0';
    u8 buf[kBleBondsMaxSize];
    const size_t n = BleBonds_Serialize(g_bonds, buf, sizeof(buf));
    FILE* f = (n != 0u) ? fopen(tmp, "wb") : NULL;
    bool ok = false;
    if (f) {
        ok = fwrite(buf, 1u, n, f) == n && fflush(f) == 0;
        if (fclose(f) != 0) ok = false;
    }
    memset(buf, 0, sizeof(buf));
    if (ok) {
        remove(path);
        ok = rename(tmp, path) == 0;
    }
    if (ok) {
        g_bondsLoaded = true;
    } else {
        LogError("[BLE] No se pudo guardar ble_bonds.bin.");
    }
}

void BleHogp_SetBondDir(const char* appsDir) {
    if (!appsDir || appsDir[0] == '\0') return;
    BondLock lock;
    if (strcmp(g_bondDir, appsDir) == 0) return;
    _snprintf(g_bondDir, sizeof(g_bondDir) - 1u, "%s", appsDir);
    g_bondDir[sizeof(g_bondDir) - 1u] = '\0';
    g_bondsLoaded = false;
    g_bondsConnectTried = false;
    g_bondLoadRetryMs = 0u;
}

static void ForgetRamLtk() {
    g_haveLtk = false;
    g_bondSavePending = false;
    memset(g_ltk, 0, sizeof(g_ltk));
    memset(g_ltkRand, 0, sizeof(g_ltkRand));
    g_ltkEdiv = 0;
}

void BleHogp_ForgetAllBonds() {
    BondLock lock;
    BleBonds_Clear(g_bonds);
    ForgetRamLtk();
    SaveBondsLocked();
    LogInfo("[BLE] Emparejamientos BLE borrados.");
}

void BleHogp_ForgetBond(const u8 addr[6]) {
    if (!addr) return;
    BondLock lock;
    LoadBondsLocked();
    if (memcmp(addr, g_peerAddr, 6) == 0) ForgetRamLtk();
    if (BleBonds_Remove(g_bonds, addr)) {
        SaveBondsLocked();
        LogInfo("[BLE] Emparejamiento borrado %02X:%02X:%02X:%02X:%02X:%02X.",
                addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
    }
}

// Solo desde Tick (worker): escribir en disco fuera de los eventos HCI.
static void FlushBondChanges() {
    if (g_bondRemovePending) {
        g_bondRemovePending = false;
        BleHogp_ForgetBond(g_bondRemoveAddr);
    }
    if (g_bondSavePending) {
        g_bondSavePending = false;
        BondLock lock;
        LoadBondsLocked();
        BleBond bond;
        memset(&bond, 0, sizeof(bond));
        memcpy(bond.addr, g_peerAddr, 6);
        bond.addrType = g_peerAddrType;
        bond.keySize = (g_pres[4] < 16u) ? g_pres[4] : 16u;
        memcpy(bond.ltk, g_ltk, 16);
        bond.ediv = g_ltkEdiv;
        memcpy(bond.rand, g_ltkRand, 8);
        BleBonds_Upsert(g_bonds, bond);
        memset(&bond, 0, sizeof(bond));
        SaveBondsLocked();
        LogInfo("[BLE] Emparejamiento guardado %02X:%02X:%02X:%02X:%02X:%02X.",
                g_peerAddr[5], g_peerAddr[4], g_peerAddr[3],
                g_peerAddr[2], g_peerAddr[1], g_peerAddr[0]);
    }
}

static bool SendAttPdu(const u8* pdu, u16 len) {
    if (g_sendL2cap && g_handle && pdu && len) {
        const u8 op = pdu[0];
        if (op == 0x02u || op == 0x04u || op == 0x08u || op == 0x0Au ||
            op == 0x0Cu || op == 0x10u || op == 0x12u) {
            if (!g_attPending) g_msAttPending = 0;
            g_attPending = true;
        }
        return g_sendL2cap(g_handle, L2CAP_CID_ATT, pdu, len);
    }
    return false;
}

static void SendAtt(const u8* pdu, u16 len) {
    SendAttPdu(pdu, len);
}

static void SendSmp(const u8* pdu, u16 len) {
    if (g_sendL2cap && g_handle && pdu && len) {
        g_sendL2cap(g_handle, L2CAP_CID_SMP, pdu, len);
    }
}

static void SendSmpCode(u8 code, u8 reason) {
    u8 pdu[2] = { code, reason };
    SendSmp(pdu, 2);
}

// AES-128 en el propio controlador (HCI_LE_Encrypt). Los arrays van en el
// mismo orden little-endian que se transmite por el aire.
static bool Aes128(const u8 key[16], const u8 plain[16], u8 out[16]) {
    if (!g_sendWait) return false;
    u8 params[32];
    memcpy(params, key, 16);
    memcpy(params + 16, plain, 16);
    u8 evt[64];
    u16 evtLen = 0;
    if (!g_sendWait(HCI_OP_LE_ENCRYPT, params, 32, evt, sizeof(evt), &evtLen, 3000)) {
        return false;
    }
    // Command Complete: [0]=0x0E [1]=len [2]=ncmd [3..4]=opcode [5]=status
    if (evtLen < 22u || evt[0] != HCI_EVT_COMMAND_COMPLETE || evt[5] != 0x00u) {
        return false;
    }
    memcpy(out, &evt[6], 16);
    return true;
}

static bool LeRand16(u8 out[16]) {
    if (!g_sendWait) return false;
    for (int half = 0; half < 2; ++half) {
        u8 evt[32];
        u16 evtLen = 0;
        if (!g_sendWait(HCI_OP_LE_RAND, 0, 0, evt, sizeof(evt), &evtLen, 3000)) return false;
        if (evtLen < 14u || evt[0] != HCI_EVT_COMMAND_COMPLETE || evt[5] != 0x00u) return false;
        memcpy(out + half * 8, &evt[6], 8);
    }
    return true;
}

// c1 = e(k, e(k, r XOR p1) XOR p2), con TK=0 en Just Works.
static bool BuildConfirm(const u8 random[16], u8 out[16]) {
    u8 p1[16];
    u8 p2[16];
    u8 k[16];
    u8 t[16];
    u8 e1[16];

    // La spec escribe p1/p2 MSB primero; estos buffers son little-endian,
    // asi que los campos van en orden inverso.
    // p1 = pres || preq || rat || iat (iat = direccion publica local)
    p1[0] = 0x00u;
    p1[1] = g_peerAddrType;
    memcpy(p1 + 2, g_preq, 7);
    memcpy(p1 + 9, g_pres, 7);

    // p2 = padding(4) || ia || ra
    memset(p2, 0, sizeof(p2));
    memcpy(p2, g_peerAddr, 6);
    memcpy(p2 + 6, g_localAddr, 6);

    memset(k, 0, sizeof(k));
    for (int i = 0; i < 16; ++i) t[i] = static_cast<u8>(random[i] ^ p1[i]);
    if (!Aes128(k, t, e1)) return false;
    for (int i = 0; i < 16; ++i) t[i] = static_cast<u8>(e1[i] ^ p2[i]);
    return Aes128(k, t, out);
}

// STK = s1(TK, Srand, Mrand) = e(TK, Srand[0..7] || Mrand[0..7]), MSB first:
// en little-endian Mrand va primero.
static bool BuildStk() {
    u8 k[16];
    u8 t[16];
    memset(k, 0, sizeof(k));
    memcpy(t, g_localRand, 8);
    memcpy(t + 8, g_peerRand, 8);
    return Aes128(k, t, g_stk);
}

static void StartEncryption() {
    if (!g_sendCmd || !g_handle) return;
    u8 params[28];
    memset(params, 0, sizeof(params));
    PutLe16(params, g_handle);

    const u8* key = g_stk;
    if (g_haveLtk) {
        memcpy(params + 2, g_ltkRand, 8);
        PutLe16(params + 10, g_ltkEdiv);
        key = g_ltk;
    }
    memcpy(params + 12, key, 16);

    g_sendCmd(HCI_OP_LE_START_ENCRYPTION, params, sizeof(params));
    g_state = BLE_SMP_ENCRYPT;
    LogInfo("[BLE-SMP] LE_Start_Encryption handle=0x%04X (%s).",
            static_cast<unsigned>(g_handle), g_haveLtk ? "LTK guardada" : "STK Just Works");
}

static void GattReportCb(const u8* report, u16 len);

static void FindPadReport() {
    g_blePadId = g_blePadBytes = 0;
    int best = 0;
    for (int i = 0; i < g_bleMap.fieldCount; ++i) {
        const HidField& f = g_bleMap.fields[i];
        if (f.reportType != 0u || f.usagePage != 0x01u || f.usage != 0x30u) continue;
        // Un raton tambien tiene eje X: manda el informe con mas ejes y cruceta.
        int axes = 1;
        for (int k = 0; k < g_bleMap.fieldCount; ++k) {
            const HidField& o = g_bleMap.fields[k];
            if (o.reportType == 0u && o.reportId == f.reportId && o.usagePage == 0x01u &&
                ((o.usage >= 0x32u && o.usage <= 0x35u) || o.usage == 0x39u)) ++axes;
        }
        if (axes <= best) continue;
        best = axes;
        g_blePadId = f.reportId;
    }
    for (int i = 0; i < g_bleMap.fieldCount; ++i) {
        const HidField& f = g_bleMap.fields[i];
        const u16 end = static_cast<u16>((f.bitOffset + f.bitSize * f.count + 7) / 8);
        if (f.reportType == 0u && f.reportId == g_blePadId && end <= 64u && end > g_blePadBytes) {
            g_blePadBytes = static_cast<u8>(end);
        }
    }
    // Stadia: vibracion en el informe de salida 5, dos motores de 16 bits.
    g_stadia = g_bleMap.hasSimTriggers && g_bleMap.outputFirstId == 5u && g_bleMap.outputFirstBits == 32u;
    if (g_stadia && !strncmp(g_peerName, "Xbox", 4)) strcpy(g_peerName, "Google Stadia Controller");
}

static void GattMapCb(const u8* map, u16 len) {
    if (!map || len < 6u) return;
    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    if (Hid_ParseReportDescriptor(map, len, info)) {
        info.kind = HID_KIND_GAMEPAD;
        info.family = HID_FAMILY_GENERIC;
        info.protocol = HID_PROTO_GENERIC;
        g_bleMap = info;
        g_bleHaveMap = true;
        FindPadReport();
        LogInfo("[BLE-HOGP] Report Map OK: fields=%u reportIds=%u.",
                static_cast<unsigned>(info.fieldCount),
                static_cast<unsigned>(info.hasReportIds));
    } else {
        LogInfo("[BLE-HOGP] Report Map no interpretable (%u bytes); se usan decodificadores fijos.",
                static_cast<unsigned>(len));
    }
}

static void StartGatt() {
    g_gatt.Reset();
    if (g_steamBle) g_gatt.LimitReports(1u); // sus datos no van por el teclado y raton HID
    g_battMs = kBattPollMs - 2000u;          // la primera lectura, a los 2 s
    g_gatt.SetCallbacks(SendAtt, GattMapCb, GattReportCb);
    g_gatt.SetRxMtu(BleLink_ChooseMtu(sizeof(g_rxBuf)));
    g_attPending = false;
    g_gatt.Start();
    g_state = BLE_GATT;
    LogInfo("[BLE-HOGP] Enlace cifrado; descubriendo HID/GATT.");
}

static bool PeerIsFlydigi() {
    return strstr(g_peerName, "Flydigi") != 0 || strstr(g_peerName, "Vader") != 0;
}

static void GattReportCb(const u8* report, u16 len) {
    if (!report || len == 0u) return;
    DevReport_CaptureInput(DEVREP_SRC_BLE, 0, report, len);

    if (g_steamBle) {
        HidPadState st;
        memset(&st, 0, sizeof(st));
        if (!SteamBle_HandleReport(g_steamBleState, report, len, st) || !st.valid) return;
        TitleProfile_Chain(TPROF_BLE, 0u, PadMap_MacTag(g_peerAddr), g_bleMap, report, len, st);
        if ((st.buttons & kGuideBit) != 0u && (g_pad.buttons & kGuideBit) == 0u) {
            g_guidePending = true;
        }
        g_pad = st;
        g_padReady = true;
        ++g_reports;
        return;
    }

    // Teclado, raton o botones multimedia del mismo mando: no son sus botones.
    const u8 id = g_gatt.LastReportId();
    if (g_gatt.ReportCount() > 1u && g_blePadId != 0u && id != 0u && id != g_blePadId) return;

    HidPadState st;
    memset(&st, 0, sizeof(st));
    bool ok = false;
    const bool flydigi = PeerIsFlydigi();
    const u8* rep = report;     // el informe como lo describe el mapa
    u16 repLen = len;
    u8 full[65];
    // Las notificaciones HOGP no llevan Report ID: 16 bytes son el reporte
    // Xbox puro aunque su primer byte (eje X) sea 0x01.
    if (len == 16u) {
        ok = DecodeXboxBt(report, len, st);
    } else if (len > 16u && report[0] == 0x01u) {
        ok = DecodeXboxBt(report + 1, static_cast<u16>(len - 1u), st);
    }
    if (!ok && g_bleHaveMap) {
        HidPadState mapped;
        memset(&mapped, 0, sizeof(mapped));
        // HOGP no manda el Report ID aunque el mapa lo declare (Stadia, #76): sin el,
        // el primer dato pasaba por ID. Si algun mando lo manda, se respeta.
        if (g_blePadId != 0u && len >= g_blePadBytes && len < sizeof(full)) {
            if (report[0] != g_blePadId) g_bleNoId = true;
            if (g_bleNoId || len == g_blePadBytes) {
                full[0] = g_blePadId;
                memcpy(full + 1, report, len);
                rep = full;
                repLen = static_cast<u16>(len + 1u);
            }
        }
        if (Hid_DecodeGamepad(g_bleMap, rep, repLen, mapped)) {
            st = mapped;
            ok = true;
        }
    }
    // Respaldo Flydigi Vader/Apex BLE (reporte 0x01 de 15 bytes). El mapa HID
    // ya decodifica los botones estandar cuando esta disponible; esto cubre
    // mandos cuyo Report Map no se pudo leer y el Home de byte 12.
    if (!ok && flydigi && rep == report && len >= 12u && len < 15u) { // sin su ID (#38)
        full[0] = 0x01u;
        memcpy(full + 1, report, len);
        rep = full;
        repLen = static_cast<u16>(len + 1u);
    }
    if (!ok && repLen >= 13u && rep[0] == 0x01u && (rep == report || flydigi)) {
        HidPadState fg;
        memset(&fg, 0, sizeof(fg));
        if (DecodeFlydigiBle(rep, repLen, fg)) {
            st = fg;
            ok = true;
        }
    }
    if (!ok) {
        ok = DecodeXboxBt(report, len, st);
    }
    if (!ok) return;

    // El descriptor/decodificador de Flydigi no siempre expone Home. El
    // reporte Bluetooth DInput de 15 bytes lo lleva en byte 12 (0x80).
    if ((rep == report || flydigi) && repLen >= 13u && repLen < 16u && rep[0] == 0x01u) {
        if ((rep[12] & 0x80u) != 0u) {
            st.buttons |= HID_PAD_GUIDE_BIT;
            st.rawButtons |= HID_RAW_HOME_BIT;
        } else {
            st.buttons = static_cast<u16>(st.buttons & ~HID_PAD_GUIDE_BIT);
            st.rawButtons &= ~HID_RAW_HOME_BIT;
        }
    }
    st.valid = 1u;
    TitleProfile_Chain(TPROF_BLE, 0u, PadMap_MacTag(g_peerAddr), g_bleMap, rep, repLen, st);
    if ((st.buttons & kGuideBit) != 0u && (g_pad.buttons & kGuideBit) == 0u) {
        g_guidePending = true;
    }
    g_pad = st;
    g_padReady = true;
    ++g_reports;
}

// Claves que pedimos en Pairing Request y el peer acepto enviar.
static bool AllPeerKeysReceived() {
    u16 need = 0;
    if (g_pres[6] & 0x01u) need |= (1u << SMP_ENCRYPTION_INFO) | (1u << SMP_MASTER_ID);
    if (g_pres[6] & 0x02u) need |= (1u << SMP_IDENTITY_INFO) | (1u << SMP_IDENTITY_ADDRESS);
    return (g_keysReceived & need) == need;
}

// Se ejecuta en Tick y envia una clave por llamada para no agotar creditos ACL.
// El mando sigue parpadeando y no manda input si no intercambiamos nuestras claves.
static void ContinueKeyDistribution(u32 elapsedMs) {
    if (!g_pairing || !g_encrypted) return;
    g_keyWaitMs += elapsedMs;
    if (!AllPeerKeysReceived() && g_keyWaitMs < 2000u) return;

    while (g_nextKeyToSend < 4u) {
        const u8 code = static_cast<u8>(SMP_ENCRYPTION_INFO + g_nextKeyToSend++);
        const u8 group = (code <= SMP_MASTER_ID) ? 0x01u : 0x02u; // EncKey : IdKey
        if ((g_pres[5] & group) == 0u) continue;

        u8 pdu[17];
        memset(pdu, 0, sizeof(pdu));
        if (code != SMP_IDENTITY_ADDRESS && !LeRand16(pdu + 1)) {
            LogError("[BLE-SMP] LE_Rand fallo.");
        }
        pdu[0] = code;
        u16 pduLen = 17u;                                  // LTK / IRK
        if (code == SMP_MASTER_ID) pduLen = 11u;           // EDIV + Rand
        if (code == SMP_IDENTITY_ADDRESS) {
            pdu[1] = 0x00u;                                // public address
            memcpy(pdu + 2, g_localAddr, 6);
            pduLen = 8u;
        }
        SendSmp(pdu, pduLen);
        return;
    }
    g_pairing = false;
    // LTK y EDIV/Rand recibidos: guardar el emparejamiento (lo hace Tick).
    if (g_haveLtk && (g_keysReceived & (1u << SMP_MASTER_ID)) != 0u) {
        g_bondSavePending = true;
    }
    StartGatt();
}

static void SendPairingRequest() {
    g_pairing = true;
    g_encrypted = false;
    g_keysReceived = 0;
    g_nextKeyToSend = 0;
    g_keyWaitMs = 0;
    g_preq[0] = SMP_PAIRING_REQUEST;
    g_preq[1] = 0x03u; // NoInputNoOutput -> Just Works
    g_preq[2] = 0x00u; // OOB no disponible
    g_preq[3] = 0x01u; // bonding, sin MITM, sin Secure Connections (legacy)
    g_preq[4] = 16u;   // tamano maximo de clave
    g_preq[5] = 0x03u; // nosotros distribuimos EncKey + IdKey
    g_preq[6] = 0x03u; // el mando distribuye EncKey + IdKey
    SendSmp(g_preq, sizeof(g_preq));
    g_state = BLE_SMP_REQUEST;
    LogInfo("[BLE-SMP] Pairing Request Just Works (legacy, bonding).");
}

static void HandleSmp(const u8* pdu, u16 len) {
    if (!pdu || len < 1u) return;
    const u8 code = pdu[0];
    if (code < 0x10u) g_keysReceived |= static_cast<u16>(1u << code);

    if (code == SMP_SECURITY_REQUEST) {
        // El mando pide seguridad; ya somos nosotros quienes iniciamos el
        // pairing justo tras conectar.
        return;
    }

    if (code == SMP_PAIRING_RESPONSE && len >= 7u) {
        memcpy(g_pres, pdu, 7);
        if (!LeRand16(g_localRand)) {
            LogError("[BLE-SMP] LE_Rand fallo.");
            SendSmpCode(SMP_PAIRING_FAILED, 0x03u);
            return;
        }
        u8 confirm[16];
        if (!BuildConfirm(g_localRand, confirm)) {
            LogError("[BLE-SMP] AES/confirm fallo.");
            SendSmpCode(SMP_PAIRING_FAILED, 0x03u);
            return;
        }
        u8 out[17];
        out[0] = SMP_PAIRING_CONFIRM;
        memcpy(out + 1, confirm, 16);
        SendSmp(out, sizeof(out));
        g_state = BLE_SMP_CONFIRM;
    } else if (code == SMP_PAIRING_CONFIRM && len >= 17u) {
        memcpy(g_peerConfirm, pdu + 1, 16);
        g_gotPeerConfirm = true;
        // Como iniciador, tras el confirm del mando enviamos nuestro random.
        u8 out[17];
        out[0] = SMP_PAIRING_RANDOM;
        memcpy(out + 1, g_localRand, 16);
        SendSmp(out, sizeof(out));
        g_state = BLE_SMP_RANDOM;
    } else if (code == SMP_PAIRING_RANDOM && len >= 17u) {
        if (!g_gotPeerConfirm) {
            SendSmpCode(SMP_PAIRING_FAILED, 0x03u);
            return;
        }
        memcpy(g_peerRand, pdu + 1, 16);
        if (!BuildStk()) {
            SendSmpCode(SMP_PAIRING_FAILED, 0x03u);
            return;
        }
        StartEncryption();
    } else if (code == SMP_ENCRYPTION_INFO && len >= 17u) {
        memcpy(g_ltk, pdu + 1, 16);
        g_haveLtk = true;
    } else if (code == SMP_MASTER_ID && len >= 11u) {
        g_ltkEdiv = static_cast<u16>(pdu[1] | (static_cast<u16>(pdu[2]) << 8));
        memcpy(g_ltkRand, pdu + 3, 8);
    } else if (code == SMP_PAIRING_FAILED && len >= 2u) {
        LogError("[BLE-SMP] Pairing failed reason=0x%02X.", static_cast<unsigned>(pdu[1]));
        if (g_handle != 0u) {
            u8 disc[3];
            PutLe16(disc, g_handle);
            disc[2] = 0x05u;
            g_sendCmd(HCI_OP_DISCONNECT, disc, sizeof(disc));
        }
        BleHogp_Reset();
    }
}

void BleHogp_SetTransport(BleHogpSendHciCmdFn sendCmd,
                          BleHogpSendL2capFn sendL2cap,
                          BleHogpSendHciWaitFn sendWait) {
    g_sendCmd = sendCmd;
    g_sendL2cap = sendL2cap;
    g_sendWait = sendWait;
}

void BleHogp_Reset() {
    g_state = BLE_IDLE;
    g_handle = 0;
    g_rxLen = 0;
    g_rxExpected = 0;
    g_rxActive = false;
    g_padReady = false;
    g_guidePending = false;
    g_steamBle = false;
    memset(&g_steamBleState, 0, sizeof(g_steamBleState));
    g_gotPeerConfirm = false;
    g_pairing = false;
    g_encrypted = false;
    g_keysReceived = 0;
    g_nextKeyToSend = 0;
    g_keyWaitMs = 0;
    g_msSinceAttRx = 0;
    g_msSinceConnect = 0;
    g_attPending = false;
    g_connParamLogs = 0;
    g_rumbleAsk = 0;
    g_rumbleAsked = false;
    g_rumble.Reset();
    memset(&g_pad, 0, sizeof(g_pad));
    memset(g_stk, 0, sizeof(g_stk));
    memset(g_peerRand, 0, sizeof(g_peerRand));
    memset(g_peerConfirm, 0, sizeof(g_peerConfirm));
    g_gatt.Reset();
    g_bleHaveMap = false;
    g_bleNoId = g_stadia = false;
    g_blePadId = g_blePadBytes = 0;
    memset(&g_bleMap, 0, sizeof(g_bleMap));
}

bool BleHogp_StartConnect(const u8 addr[6], u8 addrType, bool isSteam, const char* peerName) {
    if (!g_sendCmd || !addr || g_state != BLE_IDLE) return false;

    const bool samePeer = (memcmp(addr, g_peerAddr, 6) == 0);
    if (!samePeer) {
        g_haveLtk = false;
        memset(g_ltk, 0, sizeof(g_ltk));
        memset(g_ltkRand, 0, sizeof(g_ltkRand));
        g_ltkEdiv = 0;
    }

    BleHogp_Reset();
    g_steamBle = isSteam;
    g_connectElapsedMs = 0u;
    g_reports = 0u;
    if (peerName && peerName[0] != '\0') {
        _snprintf(g_peerName, sizeof(g_peerName) - 1u, "%s", peerName);
        g_peerName[sizeof(g_peerName) - 1u] = '\0';
    } else {
        _snprintf(g_peerName, sizeof(g_peerName) - 1u, "%s",
                  isSteam ? "Steam Controller (BLE)" : "Xbox Wireless Controller (BLE)");
        g_peerName[sizeof(g_peerName) - 1u] = '\0';
    }
    // Bond guardado para esta direccion: cifrar con su LTK sin re-emparejar.
    // El archivo lo carga Tick; si el mando conecta antes del primer Tick se lee
    // aqui, una sola vez (si no existe, los reintentos siguen solo en Tick).
    {
        BondLock lock;
        if (!g_bondsLoaded && !g_bondsConnectTried && g_bondDir[0] != '\0') {
            g_bondsConnectTried = true;
            LoadBondsLocked();
        }
        const int bi = BleBonds_Find(g_bonds, addr);
        if (bi < 0 && BleLink_IsResolvablePrivate(addrType, addr)) {
            LogInfo("[BLE] %02X:%02X:%02X:%02X:%02X:%02X usa direccion privada resoluble: "
                    "el emparejamiento guardado no se reconoce sin IRK (pendiente).",
                    addr[5], addr[4], addr[3], addr[2], addr[1], addr[0]);
        }
        if (bi >= 0) {
            memcpy(g_ltk, g_bonds.items[bi].ltk, 16);
            memcpy(g_ltkRand, g_bonds.items[bi].rand, 8);
            g_ltkEdiv = g_bonds.items[bi].ediv;
            g_haveLtk = true;
        }
    }

    // Reservar el estado antes de cualquier comando sincrono: el puente
    // HCI puede bombear eventos y re-entrar en el escaneo.
    g_state = BLE_CONNECTING;

    // Necesitamos la direccion publica local para c1 (SMP).
    bool localZero = true;
    for (int i = 0; i < 6; ++i) {
        if (g_localAddr[i] != 0u) { localZero = false; break; }
    }
    if (localZero && g_sendWait) {
        u8 evt[32];
        u16 evtLen = 0;
        if (g_sendWait(HCI_OP_READ_BD_ADDR, 0, 0, evt, sizeof(evt), &evtLen, 2000) &&
            evtLen >= 12u && evt[0] == HCI_EVT_COMMAND_COMPLETE && evt[5] == 0x00u) {
            memcpy(g_localAddr, &evt[6], 6);
            LogInfo("[BLE-HOGP] Direccion local %02X:%02X:%02X:%02X:%02X:%02X.",
                    g_localAddr[5], g_localAddr[4], g_localAddr[3],
                    g_localAddr[2], g_localAddr[1], g_localAddr[0]);
        }
    }

    // Asegurar que el escaneo LE esta detenido antes de crear la conexion.
    if (g_sendWait) {
        const u8 scanOff[2] = { 0x00u, 0x00u };
        u8 evt[32];
        u16 evtLen = 0;
        g_sendWait(HCI_OP_LE_SET_SCAN_ENABLE, scanOff, 2, evt, sizeof(evt), &evtLen, 1200);
    }

    memcpy(g_peerAddr, addr, 6);
    g_peerAddrType = addrType;
    u8 params[25];
    memset(params, 0, sizeof(params));
    PutLe16(params + 0, 0x0060u); // scan interval 60 ms
    PutLe16(params + 2, 0x0030u); // scan window 30 ms
    params[4] = 0x00u;            // filtro: direccion explicita
    params[5] = addrType;
    memcpy(params + 6, addr, 6);
    params[12] = 0x00u;           // direccion propia publica
    PutLe16(params + 13, 0x0006u); // conn interval min 7.5 ms
    PutLe16(params + 15, 0x000Cu); // conn interval max 15 ms
    PutLe16(params + 17, 0x0000u); // latency 0
    PutLe16(params + 19, 0x0190u); // supervision timeout 5 s
    PutLe16(params + 21, 0x0000u); // min CE length
    PutLe16(params + 23, 0x0000u); // max CE length

    if (!g_sendCmd(HCI_OP_LE_CREATE_CONNECTION, params, sizeof(params))) {
        LogError("[BLE-HOGP] LE_Create_Connection fallo.");
        BleHogp_Reset();
        return false;
    }

    g_state = BLE_CONNECTING;
    LogInfo("[BLE-HOGP] Creando conexion LE con %02X:%02X:%02X:%02X:%02X:%02X (type=%u).",
            addr[5], addr[4], addr[3], addr[2], addr[1], addr[0],
            static_cast<unsigned>(addrType));
    return true;
}

bool BleHogp_IsConnecting() {
    return g_state != BLE_IDLE && g_state != BLE_READY;
}

bool BleHogp_IsConnected() {
    return g_handle != 0u && g_state != BLE_IDLE && g_state != BLE_CONNECTING;
}

bool BleHogp_IsHandle(u16 handle) {
    return g_handle != 0u && handle == g_handle;
}

bool BleHogp_GetConnectedMac(char outMac[18]) {
    if (!outMac) return false;
    outMac[0] = '\0';
    if (!BleHogp_IsConnected() && !BleHogp_IsPadReady()) return false;
    _snprintf(outMac, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
              static_cast<unsigned>(g_peerAddr[5]),
              static_cast<unsigned>(g_peerAddr[4]),
              static_cast<unsigned>(g_peerAddr[3]),
              static_cast<unsigned>(g_peerAddr[2]),
              static_cast<unsigned>(g_peerAddr[1]),
              static_cast<unsigned>(g_peerAddr[0]));
    outMac[17] = '\0';
    return true;
}

bool BleHogp_GetDisplayName(char outName[64]) {
    if (!outName) return false;
    outName[0] = '\0';
    if (!BleHogp_IsConnected() && !BleHogp_IsPadReady()) return false;
    _snprintf(outName, 64, "%s",
              g_peerName[0] ? g_peerName : (g_steamBle ? "Steam Controller (BLE)" : "Xbox Wireless Controller (BLE)"));
    outName[63] = '\0';
    return true;
}

u32 BleHogp_GetReportCount() {
    return g_reports;
}

static void HandleConnectionComplete(const u8* evt, u16 len, bool enhanced) {
    const u8 status = evt[3];
    const u16 handle = static_cast<u16>((static_cast<u16>(evt[4]) |
                        (static_cast<u16>(evt[5]) << 8)) & 0x0FFFu);
    if (status != 0x00u || handle == 0u) {
        LogError("[BLE-HOGP] Connection Complete fallo status=0x%02X.", static_cast<unsigned>(status));
        g_state = BLE_IDLE;
        g_handle = 0;
        return;
    }

    const u8 peerType = evt[7];
    const u8* peerAddr = evt + 8;
    const bool samePeer = (memcmp(peerAddr, g_peerAddr, 6) == 0);
    if (!samePeer && g_state != BLE_CONNECTING) {
        return;
    }

    memcpy(g_peerAddr, peerAddr, 6);
    g_peerAddrType = peerType;
    g_handle = handle;
    g_rxLen = 0;
    g_rxExpected = 0;
    g_rxActive = false;
    g_gotPeerConfirm = false;
    g_padReady = false;
    g_msSinceAttRx = 0;
    g_msSinceConnect = 0;
    g_attPending = false;
    g_connParamLogs = 0;
    // El periferico puede enviar peticiones ATT antes de que arranque GATT.
    g_gatt.SetCallbacks(SendAtt, GattMapCb, GattReportCb);
    g_gatt.SetRxMtu(BleLink_ChooseMtu(sizeof(g_rxBuf)));

    LogInfo("[BLE-HOGP] Conexion LE OK handle=0x%04X role=%u enhanced=%u.",
            static_cast<unsigned>(g_handle), static_cast<unsigned>(evt[6]), enhanced ? 1u : 0u);

    // Si tenemos LTK de esta misma sesion, reintentar cifrado directo;
    // si el mando ya no la acepta, Pairing Failed/PIN missing forzara
    // una nueva conexion limpia.
    if (g_haveLtk) {
        StartEncryption();
    } else {
        SendPairingRequest();
    }
}

static void LogConnParams(const char* via, const BleConnParams& p, bool accepted) {
    if (g_connParamLogs >= kBleConnLogLimit) return;
    ++g_connParamLogs;
    LogInfo("[BLE] Connection timing %s: min=%u max=%u latency=%u timeout=%u (%s).",
            via, static_cast<unsigned>(p.intervalMin), static_cast<unsigned>(p.intervalMax),
            static_cast<unsigned>(p.latency), static_cast<unsigned>(p.timeout),
            accepted ? "accepted" : "rejected");
}

// CID 0x0005: el periferico pide parametros de conexion.
static void HandleSignaling(const u8* pdu, u16 len) {
    u8 rsp[6];
    BleConnParams p;
    const BleSigAction action = BleLink_HandleSignaling(pdu, len, rsp, &p);
    if (action == BLE_SIG_NONE || !g_sendL2cap || !g_handle) return;
    g_sendL2cap(g_handle, kBleL2capCidSignaling, rsp, sizeof(rsp));
    if (action == BLE_SIG_REJECT_COMMAND) return;
    if (action == BLE_SIG_PARAMS_ACCEPTED && g_sendCmd) {
        u8 update[14];
        BleLink_BuildConnUpdate(g_handle, p, update);
        g_sendCmd(HCI_OP_LE_CONNECTION_UPDATE, update, sizeof(update));
    }
    LogConnParams("L2CAP", p, action == BLE_SIG_PARAMS_ACCEPTED);
}

bool BleHogp_OnHciEvent(const u8* evt, u16 len) {
    if (!evt || len < 3u) return false;
    const u8 code = evt[0];

    if (code == HCI_EVT_DISCONNECTION_COMPLETE && len >= 6u) {
        const u16 handle = static_cast<u16>((static_cast<u16>(evt[3]) |
                            (static_cast<u16>(evt[4]) << 8)) & 0x0FFFu);
        if (handle == g_handle && g_handle != 0u) {
            LogInfo("[BLE-HOGP] Mando LE desconectado handle=0x%04X reason=0x%02X.",
                    static_cast<unsigned>(g_handle), static_cast<unsigned>(evt[5]));
            BleHogp_Reset();
            return true;
        }
        return false;
    }

    if (code == HCI_EVT_ENCRYPTION_CHANGE && len >= 6u) {
        const u16 handle = static_cast<u16>((static_cast<u16>(evt[3]) |
                            (static_cast<u16>(evt[4]) << 8)) & 0x0FFFu);
        if (handle != g_handle || g_handle == 0u) return false;

        if (evt[2] == 0x00u && evt[5] != 0x00u) {
            LogInfo("[BLE-HOGP] Enlace cifrado (handle=0x%04X).", static_cast<unsigned>(handle));
            g_encrypted = true;
            if (!g_pairing) StartGatt(); // si emparejamos, ContinueKeyDistribution lo hace
        } else {
            LogError("[BLE-HOGP] Encryption Change fallo status=0x%02X enc=%u.",
                     static_cast<unsigned>(evt[2]), static_cast<unsigned>(evt[5]));
            if (g_haveLtk) {
                // La LTK ya no vale para este mando: re-emparejar en la
                // siguiente conexion y quitar el bond guardado (en Tick).
                memcpy(g_bondRemoveAddr, g_peerAddr, 6);
                g_bondRemovePending = true;
                g_haveLtk = false;
                memset(g_ltk, 0, sizeof(g_ltk));
                memset(g_ltkRand, 0, sizeof(g_ltkRand));
                g_ltkEdiv = 0;
            }
            u8 disc[3];
            PutLe16(disc, g_handle);
            disc[2] = 0x05u; // authentication failure
            g_sendCmd(HCI_OP_DISCONNECT, disc, sizeof(disc));
            BleHogp_Reset();
        }
        return true;
    }

    if (code == HCI_EVT_COMMAND_COMPLETE && len >= 6u) {
        const u16 opcode = static_cast<u16>(static_cast<u16>(evt[3]) |
                          (static_cast<u16>(evt[4]) << 8));
        if (opcode == HCI_OP_LE_CREATE_CONNECTION && g_state == BLE_CONNECTING) {
            if (evt[5] != 0x00u) {
                LogError("[BLE-HOGP] LE_Create_Connection status=0x%02X.", static_cast<unsigned>(evt[5]));
                BleHogp_Reset();
            }
            return true;
        }
        if (opcode == HCI_OP_LE_PARAM_REQ_REPLY || opcode == HCI_OP_LE_PARAM_REQ_NEG_REPLY) {
            if (evt[5] != 0x00u) {
                LogInfo("[BLE] Respuesta HCI 0x%04X status=0x%02X.",
                        static_cast<unsigned>(opcode), static_cast<unsigned>(evt[5]));
            }
            return true;
        }
        if (opcode == HCI_OP_LE_START_ENCRYPTION) {
            if (evt[5] != 0x00u) {
                LogError("[BLE-HOGP] LE_Start_Encryption status=0x%02X.", static_cast<unsigned>(evt[5]));
                BleHogp_Reset();
            }
            return true;
        }
        return false;
    }

    if (code == HCI_EVT_COMMAND_STATUS && len >= 6u) {
        const u16 opcode = static_cast<u16>(static_cast<u16>(evt[4]) |
                          (static_cast<u16>(evt[5]) << 8));
        if (opcode == HCI_OP_LE_CREATE_CONNECTION && g_state == BLE_CONNECTING) {
            if (evt[2] != 0x00u) {
                LogError("[BLE-HOGP] LE_Create_Connection status=0x%02X.", static_cast<unsigned>(evt[2]));
                BleHogp_Reset();
            }
            return true;
        }
        if (opcode == HCI_OP_LE_CONNECTION_UPDATE && g_handle != 0u) {
            if (evt[2] != 0x00u) {
                LogInfo("[BLE] LE_Connection_Update status=0x%02X.", static_cast<unsigned>(evt[2]));
            }
            return true;
        }
        return false;
    }

    if (code != HCI_EVT_LE_META) return false;
    const u8 sub = evt[2];

    if (sub == LE_SUBEVT_CONN_COMPLETE && len >= 21u) {
        HandleConnectionComplete(evt, len, false);
        return true;
    }
    if (sub == LE_SUBEVT_ENH_CONN_COMPLETE && len >= 33u) {
        HandleConnectionComplete(evt, len, true);
        return true;
    }
    if (sub == LE_SUBEVT_REMOTE_CONN_PARAM && len >= 13u) {
        const u16 handle = static_cast<u16>(BleLink_Le16(evt + 3) & 0x0FFFu);
        if (handle != g_handle || g_handle == 0u || !g_sendCmd) return false;
        BleConnParams p;
        p.intervalMin = BleLink_Le16(evt + 5);
        p.intervalMax = BleLink_Le16(evt + 7);
        p.latency     = BleLink_Le16(evt + 9);
        p.timeout     = BleLink_Le16(evt + 11);
        const bool ok = BleLink_ConnParamsValid(p.intervalMin, p.intervalMax, p.latency, p.timeout);
        if (ok) {
            u8 reply[14];
            BleLink_BuildConnUpdate(g_handle, p, reply);
            g_sendCmd(HCI_OP_LE_PARAM_REQ_REPLY, reply, sizeof(reply));
        } else {
            u8 neg[3];
            BleLink_BuildParamNegReply(g_handle, 0x3Bu, neg);
            g_sendCmd(HCI_OP_LE_PARAM_REQ_NEG_REPLY, neg, sizeof(neg));
        }
        LogConnParams("LL 0x06", p, ok);
        return true;
    }
    if ((sub == LE_SUBEVT_CONN_UPDATE_COMPLETE || sub == LE_SUBEVT_REMOTE_FEATURES) && len >= 6u) {
        const u16 handle = static_cast<u16>((static_cast<u16>(evt[4]) |
                            (static_cast<u16>(evt[5]) << 8)) & 0x0FFFu);
        if (handle == g_handle && g_handle != 0u) {
            return true;
        }
    }
    return false;
}

void BleHogp_OnAclPacket(u16 handle, u8 pbFlag, const u8* payload, u16 len) {
    if (handle != g_handle || !payload || len == 0u) return;

    if (pbFlag == 0x01u) {
        if (!g_rxActive || g_rxExpected == 0u ||
            static_cast<u32>(g_rxLen) + len > sizeof(g_rxBuf)) {
            g_rxActive = false;
            g_rxLen = 0;
            g_rxExpected = 0;
            return;
        }
        memcpy(g_rxBuf + g_rxLen, payload, len);
        g_rxLen = static_cast<u16>(g_rxLen + len);
    } else {
        if (len > sizeof(g_rxBuf)) return;
        g_rxActive = true;
        g_rxLen = len;
        g_rxExpected = 0;
        memcpy(g_rxBuf, payload, len);
        if (g_rxLen >= 4u) {
            const u16 l2Len = static_cast<u16>(static_cast<u16>(g_rxBuf[0]) |
                              (static_cast<u16>(g_rxBuf[1]) << 8));
            g_rxExpected = static_cast<u16>(4u + l2Len);
        }
    }

    if (g_rxExpected >= 4u && g_rxLen >= g_rxExpected) {
        const u16 cid = static_cast<u16>(static_cast<u16>(g_rxBuf[2]) |
                        (static_cast<u16>(g_rxBuf[3]) << 8));
        const u8* data = g_rxBuf + 4;
        const u16 dataLen = static_cast<u16>(g_rxExpected - 4u);
        if (cid == L2CAP_CID_ATT) {
            g_msSinceAttRx = 0;
            if (dataLen != 0u) {
                const u8 op = data[0];
                if (op == 0x01u || op == 0x03u || op == 0x05u || op == 0x09u ||
                    op == 0x0Bu || op == 0x0Du || op == 0x11u || op == 0x13u) {
                    g_attPending = false; // antes de OnPdu: puede enviar otra peticion
                }
            }
            g_gatt.OnPdu(data, dataLen);
        } else if (cid == L2CAP_CID_SMP) {
            HandleSmp(data, dataLen);
        } else if (cid == kBleL2capCidSignaling) {
            HandleSignaling(data, dataLen);
        }
        g_rxActive = false;
        g_rxLen = 0;
        g_rxExpected = 0;
    }
}

static void ServiceRumble(u32 elapsedMs) {
    g_rumbleClockMs += elapsedMs;
    if (g_steamBle || !g_padReady || g_gatt.OutputHandle() == 0u) return;
    const u32 now = g_rumbleClockMs;
    const bool asked = g_rumbleAsked;
    if (asked) g_rumbleAsked = false; // antes de leer: si cambia en medio, queda otra marca
    const u32 ask = g_rumbleAsk;
    g_rumble.Poll(now, static_cast<u16>(ask >> 16), static_cast<u16>(ask & 0xFFFFu), asked, false);
    if (g_rumble.Due(now, 0u, Rumble_BtTiming(HID_FAMILY_XBOX_BT)) == RadioRumble::kNone) return;
    const bool noRsp = g_gatt.OutputWriteNoRsp();
    if (!noRsp && g_attPending) return; // ATT solo admite una peticion a la vez

    u8 rep[8];
    u16 repLen = sizeof(rep);
    if (g_stadia) {
        PutLe16(rep, g_rumble.left);
        PutLe16(rep + 2, g_rumble.right);
        repLen = 4u;
    } else {
        Rumble_BuildXboxBle(g_rumble.left, g_rumble.right, rep);
    }
    u8 pdu[24];
    const size_t n = noRsp ? Ble_AttBuildWriteCmd(pdu, g_gatt.OutputHandle(), rep, repLen)
                           : Ble_AttBuildWriteReq(pdu, g_gatt.OutputHandle(), rep, repLen);
    const bool ok = n > 0u && SendAttPdu(pdu, static_cast<u16>(n));
    if (!ok && !noRsp) g_attPending = false; // no salio: nadie va a contestar
    g_rumble.Sent(now, 0u, ok);
}

void BleHogp_Tick(u32 elapsedMs) {
    if (g_state == BLE_CONNECTING) {
        g_connectElapsedMs += elapsedMs;
        if (g_connectElapsedMs >= 15000u) {
            LogError("[BLE-HOGP] Timeout esperando LE Connection Complete (15 s); cancelando.");
            if (g_sendCmd) {
                g_sendCmd(HCI_OP_LE_CREATE_CONN_CANCEL, 0, 0);
            }
            BleHogp_Reset();
            return;
        }
    } else {
        g_connectElapsedMs = 0u;
    }
    ContinueKeyDistribution(elapsedMs);
    // Cargar ble_bonds.bin aqui (worker); si la unidad aun no esta, cada 5 s.
    if (!g_bondsLoaded && g_bondDir[0] != '\0') {
        if (g_bondLoadRetryMs == 0u || g_bondLoadRetryMs >= 5000u) {
            g_bondLoadRetryMs = 1u;
            BondLock lock;
            LoadBondsLocked();
        } else {
            g_bondLoadRetryMs += elapsedMs;
        }
    }
    FlushBondChanges();

    if (g_handle == 0u || g_state == BLE_IDLE || g_state == BLE_CONNECTING) return;
    g_msSinceConnect += elapsedMs;
    g_msSinceAttRx += elapsedMs;
    if (g_attPending) {
        g_msAttPending += elapsedMs;
        if (BleLink_AttPendingExpired(g_attPending, g_msAttPending)) {
            LogError("[BLE-HOGP] Peticion ATT sin respuesta en 30 s; se libera para no bloquear el keep-alive.");
            g_attPending = false;
            g_msAttPending = 0;
        }
    }
    BleLinkState link;
    link.connected = true;
    link.keepaliveEnabled = Config_GetBleKeepalive();
    link.haveReadableHandle = g_gatt.ReadableHandle() != 0u;
    // Un mando que ya entrega reportes cuenta como listo.
    const BleTickAction action = BleLink_TickDecision(
        link, g_msSinceAttRx, g_msSinceConnect, g_gatt.IsReady() || g_padReady, g_attPending);
    if (action == BLE_TICK_KEEPALIVE) {
        u8 req[4];
        const size_t n = Ble_AttBuildReadReq(req, g_gatt.ReadableHandle());
        SendAtt(req, static_cast<u16>(n));
    } else if (action == BLE_TICK_DISCONNECT && g_sendCmd) {
        LogError("[BLE-HOGP] GATT no listo tras 20 s; desconectando (watchdog).");
        u8 disc[3];
        PutLe16(disc, g_handle);
        disc[2] = 0x13u;
        g_sendCmd(HCI_OP_DISCONNECT, disc, sizeof(disc));
        g_msSinceConnect = 0; // si no llega el evento, reintentar en 20 s
    }
    if (g_gatt.IsReady() && g_gatt.BatteryHandle() != 0u) {
        g_battMs += elapsedMs;
        if (g_battMs >= kBattPollMs && !g_attPending) {
            u8 req[4];
            g_battMs = 0;
            SendAtt(req, static_cast<u16>(Ble_AttBuildReadReq(req, g_gatt.BatteryHandle())));
        }
    }
    ServiceRumble(elapsedMs);
}

u8 BleHogp_GetBattery() {
    return g_gatt.Battery();
}

bool BleHogp_GetPadState(HidPadState& out) {
    if (!g_padReady) return false;
    out = g_pad;
    return true;
}

bool BleHogp_IsPadReady() {
    return g_padReady;
}

int BleHogp_LinkLevel(const u8 addr[6]) {
    if (g_state == BLE_IDLE || memcmp(addr, g_peerAddr, 6) != 0) return 0;
    return g_padReady ? 2 : 1;
}

bool BleHogp_GetPeerAddr(u8 outAddr[6]) {
    if (g_state == BLE_IDLE) return false;
    memcpy(outAddr, g_peerAddr, 6);
    return true;
}

u16 BleHogp_BeginDisconnect() {
    const u16 h = g_handle;
    if (h == 0u) BleHogp_Reset();
    return h;
}

bool BleHogp_FindBondType(const u8 addr[6], u8& outAddrType) {
    BondLock lock;
    const int i = BleBonds_Find(g_bonds, addr);
    if (i < 0) return false;
    outAddrType = g_bonds.items[i].addrType;
    return true;
}

bool BleHogp_ConsumeGuidePressed() {
    const bool pressed = g_guidePending;
    g_guidePending = false;
    return pressed;
}

void BleHogp_SetRumble(u16 left, u16 right) {
    if (g_steamBle) return; // haptics Valve BLE no implementadas
    if (!g_padReady || g_gatt.OutputHandle() == 0u) return;
    g_rumbleAsk = (static_cast<u32>(left) << 16) | right;
    g_rumbleAsked = true;
}

void BleHogp_RequestDisconnect() {
    if (!g_sendCmd) return;
    if (g_handle != 0u) {
        u8 params[3];
        PutLe16(params, g_handle);
        params[2] = 0x13u; // remote user terminated
        g_sendCmd(HCI_OP_DISCONNECT, params, sizeof(params));
    } else if (g_state == BLE_CONNECTING) {
        g_sendCmd(HCI_OP_LE_CREATE_CONN_CANCEL, 0, 0);
        BleHogp_Reset();
    }
}
