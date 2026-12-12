#pragma once

#ifdef __cplusplus
extern "C" {
#endif

static const unsigned int ANYLINK_IPC_MAGIC       = 0x414C3336u; // "AL36"
static const unsigned int ANYLINK_IPC_VERSION     = 0x00030104u; // v3.1.4 (emulacion por titulo)
static const unsigned int ANYLINK_IPC_MAX_DEVICES = 16u;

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

#pragma pack(push, 4)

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
    unsigned char  language;      // 0 EN, 1 ES, 2 PT, 3 FR, 4 RU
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
    unsigned char  kbmReserved;
    unsigned int   kbmKeySeq;
    unsigned int   kbmMouseSeq;
    unsigned char  kbmKeyMap[17];
    unsigned char  kbmMouseMap[10];
};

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
unsigned long ANYLINK_IPC_CALL AnyLink360_SetManagerAdvanced(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmEnabled(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSensitivity(unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmDeadzone(unsigned long value);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmInvertY(unsigned long enabled);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmKey(unsigned long action, unsigned long keyUsage);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMouse(unsigned long action, unsigned long button);
unsigned long ANYLINK_IPC_CALL AnyLink360_ResetKbm();

// Emulacion por titulo. Listas en texto: una linea "0xXXXXXXXX\n" por titulo.
unsigned long ANYLINK_IPC_CALL AnyLink360_GetTitleExceptions(char* outText, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetSeenTitles(char* outText, unsigned long outSize);
unsigned long ANYLINK_IPC_CALL AnyLink360_SetTitleException(unsigned long titleId, unsigned long excluded);
unsigned long ANYLINK_IPC_CALL AnyLink360_RemoveTitleException(unsigned long titleId);
unsigned long ANYLINK_IPC_CALL AnyLink360_GetCurrentTitleId();
unsigned long ANYLINK_IPC_CALL AnyLink360_SetGuideSuppress(unsigned long suppress);

#ifdef __cplusplus
}
#endif
