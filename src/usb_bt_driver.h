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

    // Endpoints de Interfaz 0 (Control EP0, Interrupt IN, Bulk IN/OUT listos para Fase 2.3)
    u8   intrInAddr;
    u16  intrInMaxPkt;
    u8   intrInInterval;
    bool hasBulkIn;
    u8   bulkInAddr;
    u16  bulkInMaxPkt;
    bool hasBulkOut;
    u8   bulkOutAddr;
    u16  bulkOutMaxPkt;
};

// Driver USB-HCI real en kernel Xbox 360 (xboxkrnl.exe) + secuencia de inicialización
// y descubrimiento Bluetooth en hilo dedicado (100% standalone, cero E71).
class UsbBtDriver {
public:
    UsbBtDriver();

    void BindAudioCapture(AudioCapture* capture);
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
    bool IsBootGuardReady() const;
    // Pausa el trabajo BT durante un cambio de titulo: evita tocar el dongle
    // mientras Aurora arranca (causa HCI_Reset sin respuesta y cuelgue).
    void PauseForTitleChange(unsigned int ms);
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
