// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include "usb_bt_detector.h"

#ifdef _XBOX
#include <xtl.h>
#else
typedef long LONG;
typedef void* HANDLE;
#endif

class AudioCapture;

// Conversión explícita PowerPC (Big-Endian) <-> Bus USB / HCI (Little-Endian)
static inline u16 BT_LE16(u16 v) {
#ifdef ANYLINK_HOST_TEST
    // Host x86 es little-endian: no hay que invertir.
    return v;
#else
    return static_cast<u16>((v >> 8) | (v << 8));
#endif
}

static inline u32 BT_LE32(u32 v) {
#ifdef ANYLINK_HOST_TEST
    return v;
#else
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
#endif
}

static inline u16 BT_READ_LE16(const u8* p) {
    return static_cast<u16>(static_cast<u16>(p[0]) | (static_cast<u16>(p[1]) << 8));
}

static inline u32 BT_READ_LE24(const u8* p) {
    return static_cast<u32>(p[0]) |
           (static_cast<u32>(p[1]) << 8) |
           (static_cast<u32>(p[2]) << 16);
}

static const int kMaxBtScanDevices = 16;

struct BtDiscoveredDevice {
    u8   bdAddr[6];      // Wire order LSB-first
    char macStr[18];     // "AA:BB:CC:DD:EE:FF"
    char name[64];       // Nombre legible o MAC si no respondió Remote Name
    u32  classOfDevice;  // 24-bit Class of Device (CoD)
    u8   pageScanRepMode;
    u16  clockOffset;
    signed char rssi;
    bool hasRssi;
    bool isAudioDevice;  // Audio Service bit (0x200000) o Major Class Audio/Video (0x04)
    bool nameResolved;
    bool isBle;          // true si fue descubierto por BLE advertising
    u8   bleAddrType;    // 0=public, 1=random
};

// Estado de firmware del adaptador (visible en el Manager/Diagnostico).
enum BtFirmwareState {
    BT_FW_NOT_ATTEMPTED = 0,
    BT_FW_NOT_NEEDED    = 1,
    BT_FW_LOADED        = 2,
    BT_FW_MISSING       = 3,
    BT_FW_FAILED        = 4
};

enum BtDetectSource {
    BT_DETECT_NONE      = 0,
    BT_DETECT_CLASS     = 1,
    BT_DETECT_ALLOWLIST = 2,
    BT_DETECT_DONGLEINI = 3
};

struct BtAdapterInfo {
    bool driverRegistered;
    bool usbAttached;
    bool hciReady;
    u16  vendorId;
    u16  productId;
    BtAdapterProfile profile;
    u8   hciVersion;
    u16  hciRevision;
    u8   lmpVersion;
    u16  manufacturerId;
    u16  lmpSubversion;
    u8   bdAddr[6];
    char macStr[18];
    char hciVersionStr[24];

    // Endpoints de la interfaz que hizo match (normalmente interfaz 0, pero
    // guardamos la real para dongles compuestos con HCI en if=1/2).
    u8   matchedInterface;
    u8   matchedAltSetting;
    u8   matchedBy;          // BtDetectSource
    u8   devClass;
    u8   devSubClass;
    u8   devProtocol;
    u16  bcdDevice;
    u8   intrInAddr;
    u16  intrInMaxPkt;
    u8   intrInInterval;
    bool hasBulkIn;
    u8   bulkInAddr;
    u16  bulkInMaxPkt;
    bool hasBulkOut;
    u8   bulkOutAddr;
    u16  bulkOutMaxPkt;

    // Diagnostico de adaptador (Fase 0): chipset, firmware y motivo exacto.
    u8   firmwareState;      // BtFirmwareState
    u8   preHciVersion;
    u8   preLmpVersion;
    u8   postHciVersion;
    u8   postLmpVersion;
    u16  preHciRevision;
    u16  preManufacturerId;
    u16  preLmpSubversion;
    u16  postHciRevision;
    u16  postManufacturerId;
    u16  postLmpSubversion;
    u32  quirks;
    u32  dropEvents;
    u32  dropAcl;
    u32  usbErrors;
    char chipsetFamily[24];
    char firmwareFile[64];
    char firmwareConfigFile[64];
    char statusText[96];
    char reasonText[96];
};

// Driver USB-HCI real en kernel Xbox 360 (xboxkrnl.exe) + secuencia de inicialización
// y descubrimiento Bluetooth en hilo dedicado (100% standalone, cero E71).
class UsbBtDriver {
public:
    UsbBtDriver();

    void BindAudioCapture(AudioCapture* capture);
    // Ruta de Apps\AnyLink 360 (para localizar firmware\*.bin de adaptadores
    // Realtek/Broadcom que requieren parche de arranque).
    void SetAppsDir(const char* appsDir);
    // Re-verifica el firmware canonico desde el plugin (usado por el Manager tras
    // instalar/subir firmware). Si hay adaptador esperando firmware, solicita un
    // reintento inmediato y devuelve en outFoundPath la ruta exacta detectada.
    bool ReloadFirmware(const char* hintAppsDir, char* outFoundPath, size_t outCap);
    // Fallback avanzado de arranque en frio. Por defecto DESACTIVADO: no se
    // tocan registros OHCI ni puertos de Wi-Fi/almacenamiento.
    void SetOhciRescanEnabled(bool enabled);
    // BLE experimental (solo escaneo LE). Desactivado por defecto.
    void SetBleEnabled(bool enabled);
    // Calidad de audio A2DP: 0 = validada (bp38), 1 = HQ.
    void SetAudioQuality(u8 quality);
    // 0 = prioridad calidad (buffers holgados), 1 = baja latencia.
    void SetAudioLowLatency(bool enabled);
    // Guard de arranque: si enabled, el HCI/reconexion BT espera `seconds`
    // desde la carga del plugin (solo en arranque en frio) para no tocar el
    // bus mientras el logo de Xbox esta en pantalla.
    void SetBootGuard(bool enabled, unsigned int seconds);
    // Timeout configurable de comandos HCI (0 = automatico; 100..10000 ms).
    void SetHciCommandTimeoutMs(unsigned int ms);
    bool IsBootGuardReady() const;
    // Pausa el trabajo BT durante un cambio de titulo: evita tocar el dongle
    // mientras Aurora arranca (causa HCI_Reset sin respuesta y cuelgue).
    void PauseForTitleChange(unsigned int ms);
    void PauseForCloudExit(unsigned int ms);
    // Ultimo puerto OHCI donde se enumero el dongle (para reset en frio dirigido).
    void SetColdPort(unsigned char ctrl, unsigned char port);
    bool GetLearnedPort(unsigned char& ctrl, unsigned char& port);
    bool Initialize();
    void Shutdown();

    // Dispara HCI_Inquiry + HCI_Remote_Name_Request en el hilo trabajador dedicado.
    bool StartBluetoothScan();
    void StopBluetoothScan();

    // Base Fase 2.3/2.4: inicia conexión ACL + PIN/SSP + canales L2CAP (SDP/AVDTP/RFCOMM-HFP).
    bool StartConnectDevice(const BtDiscoveredDevice& dev, bool manual = true);
    void DisconnectActiveDevice();
    void DisconnectAllControllers();
    // Cualquier dispositivo (audio, mando o BLE), conectado o intentandolo. En cola: pedir
    // varios seguidos no pisa ninguno.
    bool DisconnectByMac(const char* macStr);
    // Estado que ve el usuario: BT_LINK_* de anylink_ipc.h.
    u8   GetLinkView(const char* macStr) const;
    bool IsUserHeld(const char* macStr) const;
    u32  GetConnectedAddrs(u8 (*out)[6], u32 cap) const;   // los que ya funcionan
    // Detiene A2DP/HFP antes de lanzar Aurora (evita pantalla negra con audio).
    void StopAudioForExit();
    // Pausa A2DP y MEC durante una transicion de titulo (Manager -> Aurora)
    // manteniendo conectado el enlace ACL/AVDTP de los auriculares BT.
    void PauseAudioForTitleExit(unsigned int pauseMs);
    void SetStoredLinkKey(const u8 bdAddr[6], const u8 linkKey[16]);
    void ClearStoredLinkKey();
    void ClearStoredLinkKeyFor(const u8 bdAddr[6]);
    void SetSavedDeviceMeta(const u8 bdAddr[6], const char* name, u32 cod, u8 kind);
    void ClearSavedDeviceMeta(const u8 bdAddr[6]);
    bool ConsumeNewLinkKey(u8 outBdAddr[6], u8 outLinkKey[16]);

    // Fase 2.4: Control de perfil A2DP (0) <-> HFP/SCO Voz+Mic (1)
    void   SetAudioProfileMode(int mode);
    int    GetAudioProfileMode() const;
    bool   IsHfpActive() const;
    bool   IsScoConnected() const;
    u16    GetMicLevel() const;
    size_t ReadMicPcm16(short* dst, size_t maxSamples);

    void StartTestTone(u32 durationMs);
    void SetTestToneEnabled(bool enable);
    bool IsTestToneActive() const;
    bool IsStreamActive() const;
    int  GetConnectionState() const;
    void GetConnectedTargetMac(char* outMac, int outCap) const;
    void GetConnectedTargetName(char* outName, int outCap) const;
    void GetStreamTelemetry(
        u32& outSent,
        u32& outFailed,
        u32& outSampleRate,
        u32& outBitpool,
        u32& outCredAvail,
        u32& outCredMax
    ) const;
    void GetLastError(u32& outUsbdStatus, char* outText, int outCap) const;

    bool IsDriverRegistered() const;
    bool IsAdapterConnected() const;
    bool IsAdapterReady() const;
    bool IsScanning() const;

void GetAdapterInfo(BtAdapterInfo& outInfo) const;
    int  GetDiscoveredDevices(BtDiscoveredDevice* outList, int maxCount) const;
    int  GetDiscoveredCount() const;

    // Permite a main.cpp sincronizar la barra de estado de guide_hook sin modificar guide_hook.cpp.
    bool ConsumeAdapterStateChanged(DetectedBtDevice& outDev);

    // Rutina interna ejecutada en el hilo trabajador (no llamar externamente).
    void WorkerThreadLoop();

private:
    volatile LONG m_initialized;
    volatile LONG m_shuttingDown;
    volatile LONG m_titlePauseUntil;
    AudioCapture* m_audioCapture;
    bool          m_bootGuardEnabled;
    unsigned int  m_bootGuardSeconds;
};

// Serializador USBD en el procesador DPC de USBD (kernel 17559).
// USBD no usa locks internos: cualquier llamada desde un hilo pasivo debe
// encolarse en el DPC del procesador de USBD para evitar corrupcion de listas
// cuando corren simultaneamente audio BT, mandos BT y dispositivos USB HID.
// false = la transferencia no se encolo: quien llama debe liberar su estado.
bool UsbdDpc_QueueAsync(void* dev, void* trb);
void UsbdDpc_CancelAsync(void* trb);
// Turno del endpoint 0 en un adaptador doble: una transferencia cada vez, sea del
// Bluetooth o del Wi-Fi. Solo desde hilos, sin otro bloqueo cogido.
void UsbBt_Ep0Lock();
void UsbBt_Ep0Unlock();
void UsbdDpc_CloseEndpoint(void* dev, void* trb, bool isDefault);
void UsbdDpc_RemoveComplete(void* dev);
// pollMs: cadencia de espera del resultado (0 = espera por evento sin cuantizacion de Sleep;
// si otro hilo ya usa el evento, cae de forma segura a Sleep(1)).
long UsbdDpc_OpenDefaultEndpoint(void* dev, u32* outEp, u32 pollMs = 5u);
long UsbdDpc_OpenEndpoint(void* dev, u8 epType, u8 epAddr, u16 maxPkt, u8 interval, u32* outEp,
                          u32 pollMs = 5u);
void UsbdDpc_DrainFromDpc();
// Diagnostico: build del kernel y si las llamadas USBD van serializadas en su
// DPC (false = modo directo).
u16  UsbBt_KernelBuild();
bool UsbdDpc_IsSerialized();
// Las llamadas van por el DPC aunque el kernel no sea el reconocido.
bool UsbdDpc_IsQueued();

// Reiniciar dispositivos (dev_restart.h). Desde cualquier hilo en PASSIVE_LEVEL; lo hace el
// hilo del adaptador, tambien para Ethernet, Wi-Fi, audio y mandos USB.
bool UsbBt_DevRestartAsk(u32 kinds);        // 0 cancela; false: ya hay otro en marcha
u32  UsbBt_DevRestartState();               // DevRestart::Pack; bit 30 mientras dura
bool UsbBt_CloseForReboot(bool ask);        // enlaces fuera y HCI_Reset; true: ya esta
// target_processor (CPU + 1) del DPC de USBD; 0 = llamadas directas.
unsigned char UsbdDpc_TargetProcessor();

// BD_ADDR local del adaptador BT (wire order: outAddr[5]..outAddr[0] es la MAC
// legible AA:BB:CC:DD:EE:FF). Devuelve false si aun no se conoce (adaptador no listo).
bool BtDriver_GetLocalBdAddr(u8 outAddr[6]);

// Lo que HID y Bluetooth tienen entre manos, para que el Wi-Fi les ceda el paso
// (usb_bandwidth_policy.h). Sin bloqueos ni esperas.
struct UsbBwLoad;
void UsbBt_GetBandwidthLoad(UsbBwLoad* out);

// Cloud y modo seguro: no se vuelve a ofrecer lo que ya estaba enchufado al encender.
void UsbBt_SkipColdPorts();
