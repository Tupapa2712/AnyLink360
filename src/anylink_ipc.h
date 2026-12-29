// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

static const unsigned int ANYLINK_IPC_MAGIC       = 0x414C3336u; // "AL36"
// Protocolo de IPC de AnyLink 360 v5.0.0. No cambiarlo sin
// revisar la ABI: un Manager antiguo debe poder seguir conectandose al plugin
// nuevo y viceversa (evita el falso "PLUGIN ON DISK - REBOOT CONSOLE").
// Protocolo 4.2: diagnostico de adaptador/firmware al final de AnyLinkIpcStatus.
// El plugin y el Manager se compilan juntos con este mismo encabezado.
static const unsigned int ANYLINK_IPC_VERSION     = 0x00050000u; // protocolo 5.0
static const unsigned int ANYLINK_IPC_MAX_DEVICES = 16u;

// Version real del release (independiente del protocolo IPC). El Manager la
// usa para comparar contra update.txt. Formato: MAJOR<<16 | MINOR<<8 | PATCH.
static const unsigned int ANYLINK_RELEASE_VERSION = 0x00060100u; // 6.1.0
static const char ANYLINK_RELEASE_VERSION_STR[] = "6.1.0";
#define ANYLINK_RELEASE_VERSION_TEXT "6.1.0"

// Variante de build reportada por el plugin activo.
static const unsigned int ANYLINK_BUILD_VARIANT_UNKNOWN = 0u;
static const unsigned int ANYLINK_BUILD_VARIANT_RGH     = 1u; // RGH/JTAG
static const unsigned int ANYLINK_BUILD_VARIANT_XE      = 2u; // XeUnshackle/ABadAvatar
static const unsigned int ANYLINK_BUILD_VARIANT_PEERPRESSURE = 3u; // Peer Pressure + pploader (experimental)

// Ordinales fijos exportados por AnyLink360.xex (XexGetProcedureAddress)
static const unsigned int ANYLINK_ORD_GET_VERSION           = 1u;
static const unsigned int ANYLINK_ORD_GET_STATUS            = 2u;
static const unsigned int ANYLINK_ORD_START_SCAN            = 3u;
static const unsigned int ANYLINK_ORD_STOP_SCAN             = 4u;
static const unsigned int ANYLINK_ORD_CONNECT_DEVICE        = 5u;
static const unsigned int ANYLINK_ORD_DISCONNECT_DEVICE     = 6u;
static const unsigned int ANYLINK_ORD_SET_VOLUME            = 7u;
static const unsigned int ANYLINK_ORD_SET_MUTE              = 8u;
static const unsigned int ANYLINK_ORD_START_TEST_TONE_440HZ = 9u;
static const unsigned int ANYLINK_ORD_SAVE_CONFIG           = 10u;
static const unsigned int ANYLINK_ORD_FORGET_SAVED_DEVICE   = 11u;
static const unsigned int ANYLINK_ORD_FORGET_DEVICE_BY_MAC  = 12u;
static const unsigned int ANYLINK_ORD_SET_AUDIO_PROFILE_MODE = 13u;
static const unsigned int ANYLINK_ORD_GET_USB_AUDIO_STATUS   = 14u;
static const unsigned int ANYLINK_ORD_SET_AUDIO_OUTPUT_MODE  = 15u;
static const unsigned int ANYLINK_ORD_SET_USB_AUDIO_VOLUME   = 16u;
static const unsigned int ANYLINK_ORD_SET_USB_AUDIO_MUTE     = 17u;
static const unsigned int ANYLINK_ORD_SET_USB_CHANNEL_MODE   = 18u;
static const unsigned int ANYLINK_ORD_START_CHANNEL_TEST     = 19u;
static const unsigned int ANYLINK_ORD_GET_HID_STATUS         = 20u;
static const unsigned int ANYLINK_ORD_SET_HID_OPTIONS        = 21u;
static const unsigned int ANYLINK_ORD_GET_CONFLICT_TEXT      = 22u;
static const unsigned int ANYLINK_ORD_SET_REMAP              = 23u;
static const unsigned int ANYLINK_ORD_RESET_REMAP            = 24u;
static const unsigned int ANYLINK_ORD_SAVE_REMAP             = 25u;
static const unsigned int ANYLINK_ORD_SET_LANGUAGE           = 26u;
static const unsigned int ANYLINK_ORD_SET_THEME              = 27u;
static const unsigned int ANYLINK_ORD_DISCONNECT_CONTROLLERS = 28u;
static const unsigned int ANYLINK_ORD_FACTORY_RESET          = 29u;
static const unsigned int ANYLINK_ORD_SET_REMAP_AXIS         = 30u;
static const unsigned int ANYLINK_ORD_SET_SWAP_AB            = 31u;
static const unsigned int ANYLINK_ORD_GET_REMAP_EXT          = 32u;
static const unsigned int ANYLINK_ORD_SET_MANAGER_ADVANCED   = 33u;
static const unsigned int ANYLINK_ORD_SET_KBM_ENABLED        = 34u;
static const unsigned int ANYLINK_ORD_SET_KBM_SENSITIVITY    = 35u;
static const unsigned int ANYLINK_ORD_SET_KBM_DEADZONE       = 36u;
static const unsigned int ANYLINK_ORD_SET_KBM_INVERT_Y       = 37u;
static const unsigned int ANYLINK_ORD_SET_KBM_KEY            = 38u;
static const unsigned int ANYLINK_ORD_SET_KBM_MOUSE          = 39u;
static const unsigned int ANYLINK_ORD_RESET_KBM              = 40u;
static const unsigned int ANYLINK_ORD_SET_MIC_MONITOR        = 41u;
static const unsigned int ANYLINK_ORD_PREPARE_EXIT           = 42u;
static const unsigned int ANYLINK_ORD_GET_TITLE_EXCEPTIONS   = 43u;
static const unsigned int ANYLINK_ORD_GET_SEEN_TITLES        = 44u;
static const unsigned int ANYLINK_ORD_SET_TITLE_EXCEPTION    = 45u;
static const unsigned int ANYLINK_ORD_REMOVE_TITLE_EXCEPTION = 46u;
static const unsigned int ANYLINK_ORD_GET_CURRENT_TITLE_ID   = 47u;
static const unsigned int ANYLINK_ORD_SET_GUIDE_SUPPRESS     = 48u;
static const unsigned int ANYLINK_ORD_SET_DS4_AUDIO          = 49u;
static const unsigned int ANYLINK_ORD_SET_LS_TO_DPAD         = 50u;
static const unsigned int ANYLINK_ORD_GET_LS_TO_DPAD         = 51u;
static const unsigned int ANYLINK_ORD_SET_VIBRATION_SCALE    = 52u;
static const unsigned int ANYLINK_ORD_GET_VIBRATION_SCALE    = 53u;
static const unsigned int ANYLINK_ORD_SET_IMPULSE_TRIGGERS   = 54u;
static const unsigned int ANYLINK_ORD_GET_IMPULSE_TRIGGERS   = 55u;
static const unsigned int ANYLINK_ORD_GET_RELEASE_VERSION    = 56u;
static const unsigned int ANYLINK_ORD_GET_BUILD_VARIANT      = 57u;
static const unsigned int ANYLINK_ORD_GET_PLUGIN_PATH        = 58u;
static const unsigned int ANYLINK_ORD_GET_KBM_PROFILES       = 59u;
static const unsigned int ANYLINK_ORD_SAVE_KBM_PROFILE       = 60u;
static const unsigned int ANYLINK_ORD_LOAD_KBM_PROFILE       = 61u;
static const unsigned int ANYLINK_ORD_DELETE_KBM_PROFILE     = 62u;
static const unsigned int ANYLINK_ORD_SET_KBM_PRESET         = 63u;
static const unsigned int ANYLINK_ORD_SET_KBM_SENSITIVITY_Y  = 64u;
static const unsigned int ANYLINK_ORD_SET_KBM_SMOOTHING      = 65u;
static const unsigned int ANYLINK_ORD_DUPLICATE_KBM_PROFILE  = 66u;
static const unsigned int ANYLINK_ORD_SET_KBM_INVERT_X       = 76u;
static const unsigned int ANYLINK_ORD_SET_KBM_MOUSE_TO_STICK = 77u;
static const unsigned char ANYLINK_KBM_EXTRA_PRESENT = 0x80u;
static const unsigned char ANYLINK_KBM_INVERT_X = 0x01u;
static const unsigned char ANYLINK_KBM_MOUSE_TO_STICK = 0x02u;
static const unsigned char ANYLINK_KBM_MOUSEHOOK = 0x04u;
static const unsigned int ANYLINK_ORD_SET_MIC_CONTROL     = 67u;
static const unsigned int ANYLINK_ORD_DISCONNECT_CONTROLLER_MAC = 68u;
static const unsigned int ANYLINK_ORD_GET_WIRELESS_STATUS    = 69u;
static const unsigned int ANYLINK_ORD_GET_USB_ENET_STATUS    = 70u;
static const unsigned int ANYLINK_ORD_SET_USB_ETH_ENABLED    = 71u;
static const unsigned int ANYLINK_ORD_RELOAD_FIRMWARE        = 72u;
static const unsigned int ANYLINK_ORD_SET_GUITAR_MODE        = 73u;
static const unsigned int ANYLINK_ORD_SET_CLOUD_GAMING_MODE  = 74u;
static const unsigned int ANYLINK_ORD_GET_CLOUD_GAMING_MODE  = 75u;
static const unsigned int ANYLINK_ORD_SET_CLOUD_EXIT_FIXES = 78u;
static const unsigned int ANYLINK_ORD_GET_CLOUD_EXIT_FIXES = 79u;
static const unsigned int ANYLINK_ORD_SET_KBM_MOUSEHOOK = 80u;
static const unsigned int ANYLINK_ORD_GET_MOUSEHOOK_STATUS = 81u;
// 6.0 fase 5: ajustes del direct aim y recarga de camera_addresses.txt.
static const unsigned int ANYLINK_ORD_SET_MOUSEHOOK_OPTION = 83u;
static const unsigned int ANYLINK_ORD_PERIPH = 84u;
// 6.0 fase 7: ajustes de si/no que solo estaban en config.ini.
// value 0/1 = cambiar y guardar, ANYLINK_FLAG_QUERY = solo leer.
// Devuelve 0x100 | valor actual; 0 si no se pudo.
static const unsigned int ANYLINK_ORD_CONFIG_FLAG = 85u;
static const unsigned int ANYLINK_FLAG_MANAGER_UPDATE_CHECK = 0u;
static const unsigned int ANYLINK_FLAG_BLE_KEEPALIVE        = 1u;
static const unsigned int ANYLINK_FLAG_BT_WORKER_EVENT      = 2u;
static const unsigned int ANYLINK_FLAG_SWITCH_MINIMAL_INIT  = 3u;
static const unsigned int ANYLINK_FLAG_DIAG_VERBOSE         = 4u;
static const unsigned int ANYLINK_FLAG_CLOUD_EXIT_SAFE      = 5u;
static const unsigned int ANYLINK_FLAG_PROFILES             = 6u;
static const unsigned int ANYLINK_FLAG_PROFILE_NOTICE       = 7u;
static const unsigned int ANYLINK_FLAG_USB_TETHER           = 8u;  // cuenta al reiniciar
static const unsigned int ANYLINK_FLAG_COUNT                = 9u;
static const unsigned int ANYLINK_FLAG_QUERY                = 2u;
// Guitarras Rock Band 4 por GIP (config.ini, guitar_*). QUERY = solo leer.
// Devuelve 0x100 | valor ya normalizado; 0 si no se pudo.
static const unsigned int ANYLINK_ORD_GUITAR_OPTION = 86u;
static const unsigned int ANYLINK_GUITAR_PICKUP   = 0u;  // 0 auto, 1 off, 2 LT
static const unsigned int ANYLINK_GUITAR_SUBTYPE  = 1u;  // 0 auto, 6, 7
static const unsigned int ANYLINK_GUITAR_TILT_ON  = 2u;  // 2..255
static const unsigned int ANYLINK_GUITAR_TILT_OFF = 3u;  // 1..tilt_on-1
static const unsigned int ANYLINK_GUITAR_OPTIONS  = 4u;
static const unsigned int ANYLINK_GUITAR_QUERY    = 0xFFFFFFFFu;
// Wi-Fi USB (W0), solo lectura. Devuelve 0x100 | valor de config.ini; 0 si no
// se pudo o la opcion no existe.
static const unsigned int ANYLINK_ORD_WIFI_GET = 87u;
static const unsigned int ANYLINK_WIFI_GET_ENABLED = 0u;  // wifi: 0 o 1
static const unsigned int ANYLINK_WIFI_GET_STATE   = 1u;  // WifiUiState (src/wifi/wifi_ui_state.h)
static const unsigned int ANYLINK_WIFI_GET_TETHER  = 2u;  // TetherUiState (src/wifi/usb_tether.h)
// Pantalla Wi-Fi del Manager (W8). Un plugin anterior no tiene estos ordinales.
static const unsigned int ANYLINK_ORD_WIFI_INFO = 88u;
static const unsigned int ANYLINK_ORD_WIFI_LIST = 89u;
static const unsigned int ANYLINK_ORD_WIFI_DO   = 90u;
// Arranque seguro (src/safe_boot.h). Devuelve 0 si el plugin no lo tiene; si no, bit 31 y:
// bits 0-7 arranques seguidos sin terminar, 8-15 fase del ultimo que fallo (SafeBootPhase),
// 16-19 por que es minimo este arranque (SafeBootWhy), 20-23 safe_boot de config.ini.
static const unsigned int ANYLINK_ORD_SAFE_BOOT = 91u;
static const unsigned int ANYLINK_ORD_PADMAP = 92u;
static const unsigned int ANYLINK_ORD_GET_EMU_PADS = 93u; // AnyLink360_GetEmuPads (anylink_emu_api.h)
// Dispositivos sin tabla vistos en este arranque: texto de [DIAG-NEWDEV]. Devuelve
// 0x100 | cuantos hay; text queda vacio si index no existe. Hasta 219 caracteres.
static const unsigned int ANYLINK_ORD_NEW_DEVICE = 94u;
// Juego en la nube (src/boot_profile.h). Devuelve 0 si el plugin no lo tiene; si no, bit 31 y:
// bits 0-1 cloud_gaming_mode (CloudMode), 2-3 cloud_test (CloudTest), 4 este arranque es de
// nube, 5-6 su cloud_test, 7 sesion de nube abierta, 8 modo seguro. Los ajustes cuentan desde
// el proximo arranque.
static const unsigned int ANYLINK_ORD_CLOUD = 95u;
// Emparejados, del usado mas recientemente al mas antiguo, con su estado real. Devuelve 0 si
// no se pudo; si no, 0x100 | cuantos hay (LISTA) o 0x100 (DESCONECTAR, cualquier dispositivo).
static const unsigned int ANYLINK_ORD_BT_DEVICE = 96u;
static const unsigned int ANYLINK_BT_LIST       = 0u;    // arg: posicion
// Reiniciar dispositivos (src/dev_restart.h). Devuelve 0 si el plugin no lo tiene; si no, bit 31 y:
// bits 0-19 DevOutcome de cada DevKind (4 bits), 20-22 DevBlock (por que ahora no se puede) y
// 30 en marcha. CLOSE devuelve bit 31 y bit 0 cuando ya esta todo cerrado.
static const unsigned int ANYLINK_ORD_DEV_RESTART = 97u;
static const unsigned int ANYLINK_DEV_GET   = 0u;
static const unsigned int ANYLINK_DEV_START = 1u;    // arg: bits 1 << DevKind
static const unsigned int ANYLINK_DEV_BUSY  = 2u;    // arg: ms que el Manager sigue copiando; caduca solo
static const unsigned int ANYLINK_DEV_CLOSE = 3u;    // arg 1: la consola se va a reiniciar; 0: mirar
static const unsigned int ANYLINK_BT_DISCONNECT = 1u;    // mac
static const unsigned int BT_LINK_CONNECTED  = 0x01u;
static const unsigned int BT_LINK_CONNECTING = 0x02u;
static const unsigned int BT_LINK_CLOSING    = 0x04u;
static const unsigned int BT_LINK_FAILED     = 0x08u;
static const unsigned int BT_LINK_HELD       = 0x10u;    // desconectado a proposito: no vuelve solo
static const unsigned int ANYLINK_CLOUD_GET  = 0u;
static const unsigned int ANYLINK_CLOUD_MODE = 1u;   // arg: CloudMode
static const unsigned int ANYLINK_CLOUD_TEST = 2u;   // arg: CloudTest
static const unsigned int ANYLINK_SAFE_BOOT_GET   = 0u;
static const unsigned int ANYLINK_SAFE_BOOT_SET   = 1u;  // arg 0 apagado, 1 automatico, 2 siempre minimo
static const unsigned int ANYLINK_SAFE_BOOT_CLEAR = 2u;  // el proximo arranque es normal
static const unsigned int ANYLINK_WIFI_LIST_SEEN  = 0u;  // ultima busqueda, la mejor senal primero
static const unsigned int ANYLINK_WIFI_LIST_SAVED = 1u;  // wifi.ini, por preferencia
// WifiDo devuelve 0x100 | resultado; 0 si no se pudo. Las redes se eligen por su
// SSID, no por su posicion: la lista puede cambiar entre dos llamadas.
static const unsigned int ANYLINK_WIFI_DO_ENABLE  = 0u;  // value 0 o 1
static const unsigned int ANYLINK_WIFI_DO_SCAN    = 1u;
static const unsigned int ANYLINK_WIFI_DO_SAVE    = 2u;  // guarda la red y se conecta a ella
static const unsigned int ANYLINK_WIFI_DO_FORGET  = 3u;
static const unsigned int ANYLINK_WIFI_DO_JOIN    = 4u;  // a una guardada
static const unsigned int ANYLINK_WIFI_DO_AUTO    = 5u;  // value: conexion automatica
static const unsigned int ANYLINK_WIFI_DO_POLICY  = 6u;  // value: 0 auto, 1 WPA2, 2 WPA3
static const unsigned int ANYLINK_WIFI_DO_DRIVER  = 7u;  // value: WifiDriverId; 0, automatico
static const unsigned int ANYLINK_WIFI_DO_COUNTRY = 8u;  // country; vacio, automatico
static const unsigned int ANYLINK_WIFI_R_OK         = 0u;
static const unsigned int ANYLINK_WIFI_R_BAD        = 1u;
static const unsigned int ANYLINK_WIFI_R_BUSY       = 2u;  // aun no se ha leido wifi.ini: repetir
static const unsigned int ANYLINK_WIFI_R_FULL       = 3u;  // no caben mas redes
static const unsigned int ANYLINK_WIFI_R_NOT_FOUND  = 4u;
static const unsigned int ANYLINK_WIFI_R_BAD_KEY    = 5u;
static const unsigned int ANYLINK_WIFI_R_NO_ADAPTER = 6u;
static const unsigned int ANYLINK_WIFI_R_TRIED      = 7u;  // ese driver ya fallo en este arranque
static const unsigned int ANYLINK_WIFI_BAND_2G = 1u;
static const unsigned int ANYLINK_WIFI_BAND_5G = 2u;
static const unsigned int ANYLINK_WIFI_NET_SAVED   = 0x01u;
static const unsigned int ANYLINK_WIFI_NET_CURRENT = 0x02u;
static const unsigned int ANYLINK_WIFI_NET_AUTO    = 0x04u;
static const unsigned int ANYLINK_WIFI_NET_HIDDEN  = 0x08u;
static const unsigned int ANYLINK_WIFI_NET_KEY     = 0x10u;
static const unsigned int ANYLINK_WIFI_NET_USABLE  = 0x20u; // este adaptador puede con su seguridad
static const unsigned int ANYLINK_WIFI_PASS_KEEP = 0u;
static const unsigned int ANYLINK_WIFI_PASS_SET  = 1u;
static const unsigned int ANYLINK_WIFI_PASS_NONE = 2u;
// Informe de dispositivo (6.0 fase 3).
static const unsigned int ANYLINK_ORD_DEVICE_REPORT = 82u;

#pragma pack(push, 4)

struct AnyLinkBtDevice {
    unsigned int  cbSize;           // entrada: sizeof
    unsigned int  lastUsed;         // segundos desde 1970; 0: no se sabe
    char          mac[18];
    char          name[64];
    unsigned char kind;             // BtDeviceKind
    unsigned char link;             // BT_LINK_*
    unsigned char battery;          // 0-100; 0xFF: no la informa
    unsigned char reserved[3];
};

// Nunca llevan la clave.
struct AnyLinkWifiInfo {
    unsigned int   cbSize;          // entrada: sizeof
    unsigned int   listGen;         // cambia con cada busqueda
    unsigned int   ip;              // 192.168.1.2 = 0xC0A80102; 0: sin direccion
    unsigned int   connectMs;
    unsigned int   dhcpMs;
    unsigned short vid, pid;        // 0: sin adaptador
    unsigned short rateMbps;        // 0: el driver no lo dice
    unsigned short detail;          // codigo 802.11 del ultimo fallo
    unsigned char  enabled;         // wifi= de config.ini
    unsigned char  running;         // el plugin arranco con el Wi-Fi encendido
    unsigned char  ui;              // WifiUiState
    unsigned char  driver;          // WifiDriverId en uso; 0 ninguno
    unsigned char  driverMask;      // candidatos, bit por WifiDriverId
    unsigned char  driverFailed;    // los que ya fallaron en este arranque
    unsigned char  driverManual;
    unsigned char  wpa3;            // el driver en uso puede con WPA3 y PMF
    unsigned char  ssid[32];        // red conectada; ssidLen 0, ninguna
    unsigned char  ssidLen;
    unsigned char  bands;
    unsigned char  channel;
    unsigned char  security;        // WifiNetSecurity
    unsigned char  akm;             // 2 WPA2, 6 WPA2 con SHA-256, 8 WPA3
    unsigned char  reason;          // WifiReason del ultimo fallo
    unsigned char  listCount;
    unsigned char  savedCount;
    unsigned char  fileError;       // wifi.ini no se pudo guardar
    signed char    rssi;
    char           country[3];      // wifi_country; vacio, automatico
    char           region[3];       // pais en uso; 00, dominio mundial
};

struct AnyLinkWifiNet {
    unsigned char ssid[32];
    unsigned char ssidLen;
    unsigned char bands;
    unsigned char channel;          // 0: no se ve ahora
    unsigned char security;         // WifiNetSecurity
    unsigned char flags;
    unsigned char policy;           // de las guardadas: 0 auto, 1 WPA2, 2 WPA3
    signed char   rssi;
    unsigned char block;            // sin USABLE, el motivo: WifiSecurity
};

struct AnyLinkWifiRequest {
    unsigned char ssid[32];
    unsigned char ssidLen;
    unsigned char passLen;
    unsigned char passMode;
    unsigned char hidden;
    unsigned char policy;
    unsigned char autoConnect;
    char          country[3];
    char          pass[65];
};

struct AnyLinkIpcDevice {
    char          name[64];
    char          macStr[18];
    unsigned char bdAddr[6];
    unsigned int  classOfDevice;
    signed char   rssi;
    unsigned char isAudioDevice;
    unsigned char isSaved;
    unsigned char isConnected;
    unsigned char deviceKind;   // 0 desconocido, 1 audio, 2 mando, 3 teclado, 4 raton
};

struct AnyLinkIpcStatus {
    unsigned int   magic;
    unsigned int   version;
    unsigned int   structSize;

    unsigned char  dongleConnected;
    unsigned char  hciReady;
    unsigned char  isScanning;
    unsigned char  audioCaptureActive;

    unsigned short vendorId;
    unsigned short productId;
    unsigned char  hciVersion;
    unsigned char  streamActive;
    unsigned char  testToneActive;
    unsigned char  muted;

    unsigned char  volumePercent;
    unsigned char  micVolumePercent;
    unsigned char  micMuted;
    unsigned char  audioProfileMode; // 0 = A2DP Estereo (48 kHz Juego), 1 = HFP/SCO Voz + Mic (8 kHz Chat)

    char           adapterName[64];
    char           hciVersionStr[24];
    char           adapterMac[18];
    char           pad1[2];

    unsigned int   connState;
    char           connectedName[64];
    char           connectedMac[18];
    char           pad2[2];
    char           lastTargetMac[18];
    char           pad3[2];

    unsigned int   negotiatedSampleRate;
    unsigned int   negotiatedBitpool;
    unsigned int   a2dpPacketsSent;
    unsigned int   a2dpPacketsFailed;
    unsigned int   aclCreditsAvailable;
    unsigned int   aclCreditsMax;

    unsigned short levelLeft;
    unsigned short levelRight;
    unsigned int   audioCapturedFrames;
    unsigned int   audioDroppedFrames;
    unsigned char  hfpActive;
    unsigned char  scoConnected;
    unsigned short micLevel; // 0..32767

    unsigned int   lastUsbStatus;
    char           lastErrorText[128];

    unsigned int   deviceCount;
    AnyLinkIpcDevice devices[16];

    // --- Diagnostico del adaptador Bluetooth (Fase 0, IPC 4.2) ---
    unsigned char  btDiagValid;
    unsigned char  btDiagDevClass;
    unsigned char  btDiagDevSubClass;
    unsigned char  btDiagDevProtocol;
    unsigned char  btDiagIfNum;
    unsigned char  btDiagAltSetting;
    unsigned char  btDiagMatchedBy;      // 1 clase, 2 allowlist, 3 dongle.ini
    unsigned char  btDiagFirmwareState;  // 0 no intentado, 1 no necesario, 2 cargado, 3 falta, 4 fallo
    unsigned char  btDiagIntrAddr;
    unsigned char  btDiagIntrInterval;
    unsigned char  btDiagBulkInAddr;
    unsigned char  btDiagBulkOutAddr;
    unsigned char  btDiagHasBulkIn;
    unsigned char  btDiagHasBulkOut;
    unsigned char  btDiagPreHciVersion;
    unsigned char  btDiagPreLmpVersion;
    unsigned char  btDiagPostHciVersion;
    unsigned char  btDiagPostLmpVersion;
    unsigned char  btDiagReserved0[2];

    unsigned short btDiagIntrMaxPkt;
    unsigned short btDiagBulkInMaxPkt;
    unsigned short btDiagBulkOutMaxPkt;
    unsigned short btDiagHciRevision;
    unsigned short btDiagManufacturerId;
    unsigned short btDiagLmpSubversion;
    unsigned short btDiagPreHciRevision;
    unsigned short btDiagPreManufacturerId;
    unsigned short btDiagPreLmpSubversion;
    unsigned short btDiagPostHciRevision;
    unsigned short btDiagPostManufacturerId;
    unsigned short btDiagPostLmpSubversion;

    unsigned int   btDiagQuirks;
    unsigned int   btDiagDropEvents;
    unsigned int   btDiagDropAcl;
    unsigned int   btDiagUsbErrors;

    char           btDiagFamily[24];
    char           btDiagFirmwareFile[64];
    char           btDiagFirmwareConfigFile[64];
    char           btDiagStatusText[96];
    char           btDiagReasonText[96];
};

// Estado real del Xbox Wireless Adapter (MT76 045E:02FE / 045E:02E6).
// Struct separado (ordinal 69) para no alterar la ABI de AnyLinkIpcStatus.
enum AnyLinkWirelessState {
    ANYLINK_WLS_NOT_CONNECTED = 0u,
    ANYLINK_WLS_DETECTED      = 1u,
    ANYLINK_WLS_FW_MISSING    = 2u,
    ANYLINK_WLS_FW_ERROR      = 3u,
    ANYLINK_WLS_READY         = 4u
};

struct AnyLinkWirelessStatus {
    unsigned int   magic;
    unsigned int   version;
    unsigned int   structSize;

    unsigned char  attached;       // reclamado por el driver (Match/AddDevice)
    unsigned char  ready;          // radio/firmware operativos
    unsigned char  state;          // AnyLinkWirelessState
    unsigned char  pairing;        // emparejamiento activo

    unsigned char  controllerCount;
    unsigned char  reserved[3];

    unsigned short vendorId;
    unsigned short productId;

    unsigned int   xaState;        // estado interno del modulo MT76
    int            lastError;
    unsigned int   firmwareSize;
    unsigned int   clients;
    unsigned int   rxCmd;
    unsigned int   rxWlan;

    char           stateText[32];
    char           firmwareFile[32];
    unsigned char  mac[6];
    unsigned char  pad[2];
};

// Estado de USB Ethernet (Fase E2). Struct separado, ordinal 70/71.
enum AnyLinkUsbEnetState {
    ANYLINK_ENET_DISABLED        = 0u,
    ANYLINK_ENET_UNSUPPORTED     = 1u, // kernel != 17559 / firmas no validas
    ANYLINK_ENET_HOOK_CONFLICT   = 2u,
    ANYLINK_ENET_WAITING_ADAPTER = 3u,
    ANYLINK_ENET_INITIALIZING    = 4u,
    ANYLINK_ENET_LINK_DOWN       = 5u,
    ANYLINK_ENET_CONNECTED       = 6u
};

struct AnyLinkUsbEnetStatus {
    unsigned int   magic;
    unsigned int   version;
    unsigned int   structSize;

    unsigned char  enabled;         // activo en este arranque
    unsigned char  configured;      // valor en config.ini
    unsigned char  restartRequired; // requiere reinicio
    unsigned char  attached;
    unsigned char  linkUp;
    unsigned char  fullDuplex;
    unsigned char  state;           // AnyLinkUsbEnetState
    unsigned char  speedMbps;       // 0, 10, 100, 255=1G

    unsigned short vendorId;
    unsigned short productId;
    unsigned int   linkState;
    unsigned int   rxBytes;
    unsigned int   txBytes;
    unsigned int   rxPackets;
    unsigned int   txPackets;
    unsigned int   errors;
    int            lastError;

    unsigned char  mac[6];
    unsigned char  pad[2];

    char           stateText[80];
    char           chipset[32];
    char           conflictFunction[32];
};

// Estado del audio USB (struct separado para no romper la ABI de AnyLinkIpcStatus).
struct AnyLinkUsbAudioStatus {
    unsigned int   magic;
    unsigned int   version;
    unsigned int   structSize;

    unsigned char  attached;
    unsigned char  ready;
    unsigned char  streaming;
    unsigned char  outputMode;     // 0 Auto/Both, 1 Solo BT, 2 Solo USB, 3 Off
    unsigned char  muted;
    unsigned char  volumePercent;
    unsigned char  channels;
    unsigned char  bitDepth;

    unsigned short vendorId;
    unsigned short productId;
    unsigned short sampleRate;
    unsigned short maxPacket;

    unsigned char  ifNum;
    unsigned char  altSetting;
    unsigned char  epAddr;
    unsigned char  hasMic;
    unsigned char  enabled;
    unsigned char  channelMode;    // 0 Auto, 1 Stereo, 2 3.1, 3 4.1, 4 5.1, 5 7.1
    unsigned char  micReady;
    unsigned char  micMonitor;
    unsigned short micLevel;       // 0..32767

    unsigned int   packetsSent;
    unsigned int   underruns;
    unsigned int   overruns;
    unsigned int   lastStatus;

    char           deviceName[64];
    char           lastErrorText[96];
};

// Un slot HID fisico (hasta 4 simultaneos: dongle + cable, etc.).
struct AnyLinkHidSlotInfo {
    unsigned char  attached;
    unsigned char  ready;
    unsigned char  kind;
    unsigned char  battery;
    unsigned char  brand;
    unsigned char  model;
    unsigned char  protocol;
    unsigned char  transport;
    unsigned short vid;
    unsigned short pid;
    unsigned short buttons;
    unsigned int   reports;
    char           name[32];
    // Datos en vivo por jugador (para el tester P1..P4 aunque XInput no
    // responda en ese puerto). Se anaden al final para no alterar el prefijo.
    unsigned char  leftTrigger;
    unsigned char  rightTrigger;
    unsigned char  hat;
    short          leftX;
    short          leftY;
    short          rightX;
    short          rightY;
};

// Estado HID (mandos/teclado/raton) y mando virtual. Struct separado.
struct AnyLinkHidStatus {
    unsigned int   magic;
    unsigned int   version;
    unsigned int   structSize;

    unsigned char  attached;
    unsigned char  ready;
    unsigned char  kind;          // 0 none, 1 mando, 2 teclado, 3 raton, 4 otro, 5 compuesto
    unsigned char  brand;         // HidBrand
    unsigned char  model;         // HidModel
    unsigned char  hidProtocol;   // HidProtocol
    unsigned char  transport;     // 1 USB, 2 BT, 3 dongle 2.4G
    unsigned char  ifNum;
    unsigned char  protocol;
    unsigned char  epAddr;
    unsigned char  interval;
    unsigned char  battery;       // 0..100, 255 = no reporta

    unsigned short vid;
    unsigned short pid;
    unsigned short maxPacket;
    unsigned short reportLen;
    unsigned short buttons;       // mascara XInput
    unsigned int   rawButtons;    // botones fisicos HID (bit0 = boton 1)
    unsigned char  leftTrigger;
    unsigned char  rightTrigger;
    unsigned char  hat;
    unsigned char  keyboardConnected;
    unsigned char  mouseConnected;
    unsigned char  lastKey;
    unsigned char  mouseButtons;

    short          leftX;
    short          leftY;
    short          rightX;
    short          rightY;
    short          mouseDx;
    short          mouseDy;

    unsigned int   reports;
    unsigned int   lastReportMs;
    unsigned int   generation;
    unsigned int   leftMotor;
    unsigned int   rightMotor;

    unsigned char  injectActive;
    unsigned char  injectUser;    // 0..3 o 255
    unsigned char  injectAvailable;
    unsigned char  conflicts;     // 1 = conflicto detectado
    unsigned char  options;       // bit0 HID, bit1 generico, bit2 teclado/raton, bit3 inyeccion, bit4 overlay
    unsigned char  language;      // 0 EN, 1 ES, 2 PT, 3 FR, 4 RU, 5 PL, 6 DE, 7 ZH
    unsigned char  theme;         // 0 verde, 1 azul, 2 rojo, 3 naranja, 4 morado
    unsigned char  remap[17];     // destino -> boton fisico (0 auto, 255 off)

    char           name[48];
    char           lastErrorText[96];
    char           conflictText[160];

    // Multi-slot (v3.1.1). Se rellena al final para no romper el prefijo.
    unsigned char  deviceCount;
    unsigned char  gamepadCount;
    unsigned char  slotsUsed;
    unsigned char  reservedHid;
    AnyLinkHidSlotInfo slots[4];
    // Interfaz del Manager (0 = simple, 1 = avanzada). Se anade al final para
    // no alterar el prefijo existente.
    unsigned char  managerAdvanced;

    // Mapeador teclado/raton (kbm.ini).
    unsigned char  kbmEnabled;
    unsigned char  kbmSensitivity;
    unsigned char  kbmDeadzone;
    unsigned char  kbmInvertY;
    unsigned char  kbmActive;
    unsigned char  kbmLastKey;
    unsigned char  kbmLastMouse;
    unsigned char  kbmReserved;  // ANYLINK_KBM_EXTRA_* flags, when present
    unsigned int   kbmKeySeq;
    unsigned int   kbmMouseSeq;
    unsigned char  kbmKeyMap[17];
    unsigned char  kbmMouseMap[12];
    // v5.0.0 Fase C: perfiles KBM por TitleID y controles de raton.
    unsigned char  kbmSensitivityY;
    unsigned char  kbmSmoothing;
    unsigned char  kbmPreset;
    unsigned char  kbmReserved2;   // modificadores del teclado USB (0 en plugins anteriores)
    unsigned int   kbmActiveTitleId;
};


static const unsigned int ANYLINK_MOUSEHOOK_STATUS_MAGIC = 0x4D485354u; // 'MHST'
// Operaciones de AnyLink360_DeviceReport.
static const unsigned int ANYLINK_DEVREP_QUERY   = 0u; // arg = indice de la lista
static const unsigned int ANYLINK_DEVREP_REFRESH = 1u; // rehacer la lista
static const unsigned int ANYLINK_DEVREP_START   = 2u; // arg = indice a informar

// Fase 6: guitarras, baterias, volantes y pedales (AnyLink360_Periph).
static const unsigned int ANYLINK_PERIPH_MAGIC = 0x50525048u;         // 'PRPH'
static const unsigned int ANYLINK_PERIPH_REQUEST_MAGIC = 0x50525251u; // 'PRRQ'
static const unsigned int ANYLINK_PERIPH_QUERY = 0u;  // arg = indice del dispositivo
static const unsigned int ANYLINK_PERIPH_SET = 1u;    // guarda info->profile
static const unsigned int ANYLINK_PERIPH_DELETE = 2u; // por vid/pid/titleId
#define ANYLINK_PERIPH_AXES 12    // HidAxisId
#define ANYLINK_PERIPH_ROLES 4
static const int ANYLINK_PERIPH_STEER = 0;
static const int ANYLINK_PERIPH_ACCEL = 1;
static const int ANYLINK_PERIPH_BRAKE = 2;
static const int ANYLINK_PERIPH_CLUTCH = 3;

struct AnyLinkPeriphAxis {
    unsigned char src;   // 0 = automatico, 1..12 = HidAxisId + 1
    unsigned char reserved[3];
    int minV;            // volante: tope izquierdo; pedal: suelto
    int center;          // volante: centro
    int maxV;            // volante: tope derecho; pedal: a fondo
};

struct AnyLinkPeriphProfile {
    unsigned short vid;
    unsigned short pid;
    unsigned int   titleId;     // 0 = todos los juegos
    unsigned char  cls;         // 0 auto, 1 mando, 2 guitarra, 3 bateria, 4 volante, 5 pedales
    unsigned char  clutchOut;   // 0 ninguno, 1 LY, 2 RX, 3 RY
    unsigned char  deadzone;    // %
    unsigned char  gearUp;      // boton HID 1..32 -> RB (0 = ninguno)
    unsigned char  gearDown;    // boton HID 1..32 -> LB (0 = ninguno)
    unsigned char  reserved;
    unsigned short sensitivity; // volante, %
    struct AnyLinkPeriphAxis axis[ANYLINK_PERIPH_ROLES];
};

// El Manager pone magic = REQUEST y structSize = su sizeof antes de llamar.
struct AnyLinkPeriphInfo {
    unsigned int magic;
    unsigned int structSize;
    unsigned int count;          // dispositivos listos
    unsigned int vid;
    unsigned int pid;
    unsigned int transport;      // 1 USB, 2 Bluetooth
    unsigned int detectedClass;  // HidDevClass
    unsigned int effectiveClass;
    unsigned int hasProfile;     // para el titleId pedido en profile.titleId
    unsigned int rawButtons;
    unsigned int axisMask;
    int axisValue[ANYLINK_PERIPH_AXES];
    int axisLo[ANYLINK_PERIPH_AXES];
    int axisHi[ANYLINK_PERIPH_AXES];
    struct AnyLinkPeriphProfile profile;
};

// Mapeo por mando y modos de Wii y GameCube (docs\MAPEO_MANDOS.md).
static const unsigned int ANYLINK_PADMAP_MAGIC = 0x504D4150u;         // 'PMAP'
static const unsigned int ANYLINK_PADMAP_REQUEST_MAGIC = 0x504D5251u; // 'PMRQ'
static const unsigned int ANYLINK_PADMAP_QUERY = 0u;          // arg = indice del mando; value = Title ID para titleMode, 0 = el actual
static const unsigned int ANYLINK_PADMAP_RESET = 1u;          // arg = indice: borra sus archivos
static const unsigned int ANYLINK_PADMAP_READ = 2u;           // arg = indice: text, value = alcance
static const unsigned int ANYLINK_PADMAP_WRITE = 3u;          // arg = indice; text, textLen (0 = borrar ese archivo), value = alcance
static const unsigned int ANYLINK_PADMAP_SET_OPTION = 4u;     // arg = PadOption, value
static const unsigned int ANYLINK_PADMAP_SET_TITLE_MODE = 5u; // arg = Title ID, value = PadMode
static const unsigned int ANYLINK_PADMAP_LIVE = 6u;           // arg = indice: text empieza por AnyLinkPadLive
// Origen del mapeo (source).
static const unsigned int ANYLINK_PADMAP_PARSER = 0u;
static const unsigned int ANYLINK_PADMAP_BASE = 1u;
static const unsigned int ANYLINK_PADMAP_USER = 2u;
static const unsigned int ANYLINK_PADMAP_USER_TITLE = 3u;
#define ANYLINK_PADMAP_OPTIONS 8
#define ANYLINK_PADMAP_TEXT 4096

// El Manager pone magic = REQUEST y structSize = su sizeof antes de llamar.
struct AnyLinkPadMapInfo {
    unsigned int magic;
    unsigned int structSize;
    unsigned int count;          // mandos listos
    unsigned int vid;
    unsigned int pid;
    unsigned int transport;      // 1 USB, 2 Bluetooth, 3 BLE
    unsigned int slot;
    unsigned int player;         // 0..3, 0xFE = sin jugador
    unsigned int tag;            // distingue dos mandos iguales; 0 = no se puede
    unsigned int source;         // ANYLINK_PADMAP_*
    unsigned int hasFile;        // alcance del archivo: 1 modelo, 2 transporte, 3 este mando
    unsigned int nativeKind;     // ANYLINK_EMU_WII...; 0 = otro mando
    unsigned int nativeExt;      // ANYLINK_EMU_EXT_*
    unsigned int battery;        // 0..100, 255 = no se sabe
    unsigned int option[ANYLINK_PADMAP_OPTIONS];
    unsigned int titleId;
    unsigned int titleMode;      // PadMode del titulo pedido; 0 = sin ajuste propio
    unsigned int profile;        // perfil de emulador activo; 0 = modo Xbox
    unsigned int newPads;        // sube con cada mando nuevo con mapeo automatico
    unsigned int newVid;
    unsigned int newPid;
    unsigned int value;
    unsigned int textLen;
    char         profileName[24];
    char         text[ANYLINK_PADMAP_TEXT];
};

// Lo que el mapeo ve de un mando. El plugin solo lo guarda mientras alguien lo pide.
static const unsigned int ANYLINK_PADLIVE_MAGIC = 0x504C4956u;        // 'PLIV'
struct AnyLinkPadLive {
    unsigned int magic;
    unsigned int structSize;
    unsigned int reports;        // informes desde que se pregunta; 0 = aun ninguno
    unsigned int rawButtons;     // button N de los .cfg = bit N
    unsigned int hat;            // bits 0 arriba, 1 derecha, 2 abajo, 3 izquierda
    unsigned int axisMask;       // axis N de los .cfg = bit N
    int axisValue[ANYLINK_PERIPH_AXES];
    int axisLo[ANYLINK_PERIPH_AXES];
    int axisHi[ANYLINK_PERIPH_AXES];
    unsigned int nativeButtons;  // NativeButton (mandos de Wii y GameCube)
    unsigned int rawAxes;        // 1 = ejes del descriptor, 0 = los del mando ya leido
    unsigned int buttonCount;
    unsigned int hasHat;
    unsigned int brand;          // HidBrand
    unsigned int model;          // HidModel
    unsigned int protocol;       // HidProtocol
    unsigned int family;         // HidFamily
    unsigned int hidClass;       // HidDevClass detectada
    // Despues del mapeo y antes de los ajustes de volantes y del remapeo general.
    unsigned int mappedButtons;  // XINPUT_GAMEPAD_*, 0x0400 = guia
    unsigned int leftTrigger;
    unsigned int rightTrigger;
    int leftX, leftY, rightX, rightY;
    // 6.0 X4 (structSize lo dice): sticks sin zona muerta, curva ni sentido, y los que pone
    // el mapeo: zona izquierda y derecha, curva izquierda y derecha, bits de sentido.
    int bare[4];
    unsigned int shape[5];
};

struct AnyLinkDevReportInfo {
    unsigned int magic;
    unsigned int version;
    unsigned int structSize;
    unsigned int state;      // 0 libre, 1 capturando, 2 escribiendo, 3 guardado, 4 error
    unsigned int count;      // dispositivos en la lista
    unsigned int captured;   // reportes de entrada capturados
    unsigned int vid;        // entrada consultada
    unsigned int pid;
    unsigned int transport;  // 1 USB, 2 Bluetooth, 3 BLE
    unsigned int claimed;
    char         name[48];
    char         fileName[48];
};

struct AnyLinkMousehookStatus {
    unsigned int magic;
    unsigned int version;
    unsigned int structSize;
    unsigned int enabled;
    unsigned int matched;
    unsigned int kbmActive;
    unsigned int currentTitleId;
    unsigned int loadedLines;
    unsigned int lastActiveMs;
    char cameraName[48];
    // --- fin de la version 1 (ANYLINK_MOUSEHOOK_STATUS_V1_SIZE). Fase 5: ---
    unsigned int reason;            // MhReason del titulo actual
    unsigned int rejectedWrites;    // en el titulo actual
    unsigned int rejectAddr;
    unsigned int angleFlags;        // ANYLINK_MH_HAVE_YAW / _PITCH
    float        yaw;
    float        pitch;
    unsigned int sensitivity;       // 1..400 %
    unsigned int invertX;
    unsigned int invertY;
    // El Manager es otro titulo: se conserva lo ultimo del juego con lineas.
    unsigned int lastTitleId;       // 0 = ninguno
    unsigned int lastReason;
    unsigned int lastRejectedWrites;
    unsigned int lastAngleFlags;
    float        lastYaw;
    float        lastPitch;
    char         lastCameraName[48];
    char         appsDir[96];       // carpeta de camera_addresses.txt en el plugin
};

// Version 1 = hasta cameraName. Quien quiera mas pone en el bufer, antes de
// llamar, magic = REQUEST y structSize = su sizeof; si no, el plugin solo
// escribe la version 1 (un Manager viejo reserva justo eso).
static const unsigned int ANYLINK_MOUSEHOOK_STATUS_V1_SIZE = 84u;
static const unsigned int ANYLINK_MOUSEHOOK_REQUEST_MAGIC = 0x4D485251u; // 'MHRQ'
static const unsigned int ANYLINK_MH_HAVE_YAW = 1u;
static const unsigned int ANYLINK_MH_HAVE_PITCH = 2u;
// Opciones de AnyLink360_SetMousehookOption.
static const unsigned long ANYLINK_MH_OPT_SENSITIVITY = 0u;
static const unsigned long ANYLINK_MH_OPT_INVERT_X = 1u;
static const unsigned long ANYLINK_MH_OPT_INVERT_Y = 2u;
static const unsigned long ANYLINK_MH_OPT_RELOAD_LINES = 3u;

#pragma pack(pop)

#ifdef _MSC_VER
#define ANYLINK_IPC_CALL __stdcall
#else
#define ANYLINK_IPC_CALL
#endif

// Configuracion extendida de remapeo (ejes + inversion A/B). Struct separado
// para no romper la ABI de AnyLinkHidStatus.
struct AnyLinkRemapExt {
    unsigned int  magic;
    unsigned int  version;
    unsigned int  swapAB;
    unsigned char axisSource[4];  // 0 auto, 1 LX, 2 LY, 3 RX, 4 RY, 5 LT, 6 RT
    unsigned char axisInvert[4];
    unsigned char guitarMode;     // 1 = XInput Guitar + stick izquierdo anulado
};

unsigned long ANYLINK_IPC_CALL AnyLink360_GetVersion();
unsigned long ANYLINK_IPC_CALL AnyLink360_GetStatus(struct AnyLinkIpcStatus* outStatus);
unsigned long ANYLINK_IPC_CALL AnyLink360_StartScan();
unsigned long ANYLINK_IPC_CALL AnyLink360_StopScan();
unsigned long ANYLINK_IPC_CALL AnyLink360_ConnectDevice(const char* macStr);
unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectDevice();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetVolume(unsigned long volumePercent);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetMute(unsigned long muted);
unsigned long ANYLINK_IPC_CALL AnyLink360_StartTestTone440Hz(unsigned long enable);
unsigned long ANYLINK_IPC_CALL AnyLink360_SaveConfig();
unsigned long ANYLINK_IPC_CALL AnyLink360_ForgetSavedDevice();
unsigned long ANYLINK_IPC_CALL AnyLink360_ForgetDeviceByMac(const char* macStr);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetAudioProfileMode(unsigned long mode);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetUsbAudioStatus(struct AnyLinkUsbAudioStatus* outStatus);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetAudioOutputMode(unsigned long mode);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbAudioVolume(unsigned long volumePercent);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbAudioMute(unsigned long muted);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbChannelMode(unsigned long mode);
unsigned long ANYLINK_IPC_CALL AnyLink360_StartChannelTest(unsigned long msPerChannel);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetHidStatus(struct AnyLinkHidStatus* outStatus);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetHidOptions(unsigned long mask);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetConflictText(char* outText, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetRemap(unsigned long target, unsigned long physicalButton);
unsigned long ANYLINK_IPC_CALL AnyLink360_ResetRemap();
unsigned long ANYLINK_IPC_CALL AnyLink360_SaveRemap();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetLanguage(unsigned long language);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetTheme(unsigned long theme);
unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectControllers();
unsigned long ANYLINK_IPC_CALL AnyLink360_FactoryReset();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetRemapAxis(unsigned long axis, unsigned long source, unsigned long invert);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetSwapAB(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetRemapExt(struct AnyLinkRemapExt* outExt);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetGuitarMode(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetManagerAdvanced(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmEnabled(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSensitivity(unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmDeadzone(unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmInvertY(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmInvertX(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMouseToStick(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMousehook(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetMousehookStatus(struct AnyLinkMousehookStatus* outStatus);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetMousehookOption(unsigned long option, unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_ConfigFlag(unsigned long id, unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_GuitarOption(unsigned long option, unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiGet(unsigned long option);
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiInfo(struct AnyLinkWifiInfo* ioInfo);                          // 1 si se relleno
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiList(unsigned long kind, unsigned long index, struct AnyLinkWifiNet* outNet);   // 0x100 | cuantas hay
unsigned long ANYLINK_IPC_CALL AnyLink360_WifiDo(unsigned long op, unsigned long value, const struct AnyLinkWifiRequest* request);
unsigned long ANYLINK_IPC_CALL AnyLink360_SafeBoot(unsigned long op, unsigned long arg);
unsigned long ANYLINK_IPC_CALL AnyLink360_Cloud(unsigned long op, unsigned long arg);
unsigned long ANYLINK_IPC_CALL AnyLink360_BtDevice(unsigned long op, unsigned long arg, struct AnyLinkBtDevice* io);
unsigned long ANYLINK_IPC_CALL AnyLink360_DevRestart(unsigned long op, unsigned long arg);
unsigned long ANYLINK_IPC_CALL AnyLink360_Periph(unsigned long op, unsigned long arg, struct AnyLinkPeriphInfo* ioInfo);
unsigned long ANYLINK_IPC_CALL AnyLink360_DeviceReport(unsigned long op, unsigned long arg, struct AnyLinkDevReportInfo* outInfo);
unsigned long ANYLINK_IPC_CALL AnyLink360_PadMap(unsigned long op, unsigned long arg, struct AnyLinkPadMapInfo* ioInfo);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmKey(unsigned long action, unsigned long keyUsage);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMouse(unsigned long action, unsigned long button);
unsigned long ANYLINK_IPC_CALL AnyLink360_ResetKbm();
unsigned long ANYLINK_IPC_CALL AnyLink360_GetKbmProfiles(char* outText, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_SaveKbmProfile(unsigned long titleId, const char* name);
unsigned long ANYLINK_IPC_CALL AnyLink360_LoadKbmProfile(unsigned long titleId);
unsigned long ANYLINK_IPC_CALL AnyLink360_DeleteKbmProfile(unsigned long titleId);
unsigned long ANYLINK_IPC_CALL AnyLink360_DuplicateKbmProfile(unsigned long srcTitleId, unsigned long dstTitleId, const char* name);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmPreset(unsigned long preset);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSensitivityY(unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSmoothing(unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetMicControl(unsigned long volumePercent, unsigned long muted);
unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectControllerMac(const char* macStr);

// Emulacion por titulo. Listas en texto: una linea "0xXXXXXXXX\n" por titulo.
unsigned long ANYLINK_IPC_CALL AnyLink360_GetTitleExceptions(char* outText, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetSeenTitles(char* outText, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetTitleException(unsigned long titleId, unsigned long excluded);
unsigned long ANYLINK_IPC_CALL AnyLink360_RemoveTitleException(unsigned long titleId);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetCurrentTitleId();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetGuideSuppress(unsigned long suppress);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetDs4Audio(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetLsToDpad(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetLsToDpad();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetVibrationScale(unsigned long percent);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetVibrationScale();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetImpulseTriggers(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetImpulseTriggers();

// Version del release, variante de build y ruta real del plugin cargado.
// GetPluginPath devuelve la longitud escrita (0 si no se pudo obtener).
unsigned long ANYLINK_IPC_CALL AnyLink360_GetReleaseVersion();
unsigned long ANYLINK_IPC_CALL AnyLink360_GetBuildVariant();
unsigned long ANYLINK_IPC_CALL AnyLink360_GetPluginPath(char* outPath, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_ReloadFirmware(const char* hintAppsDir, char* outFoundPath, unsigned long outSize);

#ifdef __cplusplus
}
#endif
