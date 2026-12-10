#pragma once

#include "bt_chipset_db.h"
#include "config_store.h"

class UsbBtDriver;
class AudioCapture;
struct BtDiscoveredDevice;

static const int kMaxDiscoveredDevices = 16;

struct AudioDeviceEntry {
    char name[64];
    u8 btAddress[6];
    bool isConnected;
    bool isActiveOutput;
};

struct AudioManagerState {
    u8 volumePercent;    // 0 - 100
    bool isMuted;
    u8 micVolumePercent; // 0 - 100
    bool isMicEnabled;
    bool isMicMuted;
    bool isScanning;
    int deviceCount;
    int selectedIndex;
    AudioDeviceEntry devices[kMaxDiscoveredDevices];
};

// Controlador lógico + interfaz interactiva XUI (XamShowMessageBoxUI) dentro de la Guía Xbox:
// - Volumen de audio y Mute
// - Volumen de micrófono, encendido/apagado y Mute
// - Escanear / Conectar / Desconectar / Cambiar dispositivo Bluetooth
// - Persistencia inmediata en <Unidad>:\Apps\AnyLink 360\config.ini
class AudioManagerUI {
public:
    AudioManagerUI();

    void BindStorageDir(const char* appsDir);
    void BindBluetoothDriver(UsbBtDriver* driver);
    void BindAudioCapture(AudioCapture* capture);
    void BindShutdownFlag(volatile long* shutdownFlag);
    void SetActiveUserIndex(u32 userIndex);
    void ApplySavedConfig(const AnyLinkConfig& cfg);
    void ExportConfig(AnyLinkConfig& outCfg) const;
    void PersistConfig() const;

    void UpsertSavedDevice(const char* macStr, const char* name, u32 cod, const u8* optionalLinkKey);
    void SaveLearnedLinkKey(const u8 bdAddr[6], const u8 linkKey[16]);
    bool GetSavedLinkKeyForMac(const char* macStr, u8 outLinkKey[16]) const;

    void SetVolume(u8 percent);
    void ToggleMute();
    void SetMicVolume(u8 percent);
    void ToggleMicEnabled();
    void ToggleMicMute();
    void StartScan();
    void StopScan();
    bool ConnectDevice(int index);
    bool DisconnectDevice(int index);
    bool SwitchActiveDevice(int index);

    // Abre el menú interactivo "Configurar dispositivos Bluetooth y de audio" en la Guía Xbox
    void OpenGuideMenuModal();

    const AudioManagerState& GetState() const { return m_state; }

private:
    void ShowAudioSubMenu();
    void ShowMicSubMenu();
    void ShowBluetoothSubMenu();
    void ShowBluetoothDeviceListSubMenu();
    void ShowSavedDevicesSubMenu();
    void ShowSavedDeviceActionsSubMenu(int savedIndex);
    void SelectDiscoveredDevice(const BtDiscoveredDevice& dev);
    void RunScanAndWait();
    bool IsShuttingDown() const;

    char m_appsDir[260];
    UsbBtDriver* m_btDriver;
    AudioCapture* m_audioCapture;
    volatile long* m_shutdownFlag;
    u32 m_activeUserIndex;
    bool m_autoReconnect;
    bool m_exitRequested;
    bool m_configDirty;
    char m_lastDeviceAddress[18];
    int m_savedDeviceCount;
    SavedBtDevice m_savedDevices[kMaxSavedBtDevices];
    AudioManagerState m_state;
};
