#include "audio_manager_ui.h"
#include "audio_capture.h"
#include "bt_stack.h"
#include "logger.h"
#include "usb_bt_driver.h"
#include "xbox_hooks.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>

typedef DWORD (*XamShowMessageBoxUI_t)(
    DWORD dwUserIndex,
    LPCWSTR wszTitle,
    LPCWSTR wszText,
    DWORD cButtons,
    LPCWSTR* pwszButtons,
    DWORD dwFocusButton,
    DWORD dwFlags,
    MESSAGEBOX_RESULT* pResult,
    XOVERLAPPED* pOverlapped
);

static MESSAGEBOX_RESULT s_msgBoxResult;
static XOVERLAPPED       s_msgBoxOverlapped;
static bool              s_msgBoxActive = false;

static int ShowGuideDialog(
    DWORD userIndex,
    const wchar_t* title,
    const wchar_t* body,
    const wchar_t** buttons,
    DWORD buttonCount,
    volatile long* pShutdownFlag,
    bool& outShouldExitAll
) {
    outShouldExitAll = false;

    if (pShutdownFlag && InterlockedCompareExchange(pShutdownFlag, 0, 0) != 0) {
        outShouldExitAll = true;
        return -1;
    }

    XamShowMessageBoxUI_t pfnShow = reinterpret_cast<XamShowMessageBoxUI_t>(
        ResolveModuleExport("xam.xex", 714) // Ordinal 714 = XamShowMessageBoxUI
    );
    if (!pfnShow) {
        LogError("No se pudo resolver XamShowMessageBoxUI (xam.xex@714).");
        outShouldExitAll = true;
        return -1;
    }

    if (userIndex >= 4u) {
        userIndex = 0u;
    }

    // No sobrescribir un XOVERLAPPED si un dialogo previo sigue activo en XAM
    if (s_msgBoxActive) {
        DWORD prevWaitMs = 0;
        while (!XHasOverlappedIoCompleted(&s_msgBoxOverlapped) && prevWaitMs < 500u) {
            if (pShutdownFlag && InterlockedCompareExchange(pShutdownFlag, 0, 0) != 0) {
                outShouldExitAll = true;
                return -1;
            }
            Sleep(15);
            prevWaitMs += 15u;
        }
        if (!XHasOverlappedIoCompleted(&s_msgBoxOverlapped)) {
            LogError("[UI] Dialogo previo aun pendiente en XOVERLAPPED; cancelando apertura.");
            outShouldExitAll = true;
            return -1;
        }
        s_msgBoxActive = false;
    }

    DWORD status = ERROR_GEN_FAILURE;
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (pShutdownFlag && InterlockedCompareExchange(pShutdownFlag, 0, 0) != 0) {
            outShouldExitAll = true;
            return -1;
        }
        memset(&s_msgBoxResult, 0, sizeof(s_msgBoxResult));
        memset(&s_msgBoxOverlapped, 0, sizeof(s_msgBoxOverlapped));
        status = pfnShow(
            userIndex,
            title,
            body,
            buttonCount,
            buttons,
            0,
            XMB_NOICON,
            &s_msgBoxResult,
            &s_msgBoxOverlapped
        );
        if (status == ERROR_IO_PENDING || status == ERROR_SUCCESS) {
            break;
        }
        Sleep(100);
    }
    if (status != ERROR_IO_PENDING && status != ERROR_SUCCESS) {
        LogError("[UI] XamShowMessageBoxUI fallo tras reintentos (status=0x%08X).",
                 static_cast<unsigned>(status));
        outShouldExitAll = true;
        return -1;
    }

    s_msgBoxActive = true;

    // Espera no bloqueante con Sleep(15) para no congelar ni saturar la consola
    DWORD waitMs = 0;
    while (!XHasOverlappedIoCompleted(&s_msgBoxOverlapped) && waitMs < 60000u) {
        if (pShutdownFlag && InterlockedCompareExchange(pShutdownFlag, 0, 0) != 0) {
            outShouldExitAll = true;
            return -1;
        }
        Sleep(15);
        waitMs += 15u;
    }

    if (!XHasOverlappedIoCompleted(&s_msgBoxOverlapped)) {
        // Dejar s_msgBoxActive = true para no pisar el XOVERLAPPED aun en curso
        LogError("[UI] Timeout esperando cierre de dialogo XamShowMessageBoxUI.");
        outShouldExitAll = true;
        return -1;
    }

    s_msgBoxActive = false;
    DWORD ovRes = XGetOverlappedResult(&s_msgBoxOverlapped, NULL, FALSE);

    // Pausa para que XAM/HUD complete la transicion de cierre antes de otro dialogo o de retornar
    Sleep(130);

    if (ovRes == ERROR_SUCCESS) {
        return static_cast<int>(s_msgBoxResult.dwButtonPressed);
    }

    if (ovRes != ERROR_CANCELLED) {
        LogError("[UI] Dialogo cerrado con ovRes=0x%08X.", static_cast<unsigned>(ovRes));
    }
    outShouldExitAll = true;
    return -1;
}

static void AsciiToWideSafe(const char* src, wchar_t* dst, int dstCap) {
    if (!dst || dstCap <= 0) return;
    if (!src || src[0] == '\0') {
        dst[0] = L'\0';
        return;
    }
    int i = 0;
    for (; i < dstCap - 1 && src[i] != '\0'; ++i) {
        unsigned char c = static_cast<unsigned char>(src[i]);
        dst[i] = (c >= 0x20u && c <= 0x7Eu) ? static_cast<wchar_t>(c) : L'?';
    }
    dst[i] = L'\0';
}
#endif

AudioManagerUI::AudioManagerUI()
    : m_btDriver(NULL),
      m_audioCapture(NULL),
      m_shutdownFlag(NULL),
      m_activeUserIndex(0),
      m_autoReconnect(true),
      m_exitRequested(false),
      m_configDirty(false),
      m_savedDeviceCount(0) {
    memset(m_appsDir, 0, sizeof(m_appsDir));
    memset(m_lastDeviceAddress, 0, sizeof(m_lastDeviceAddress));
    memset(m_savedDevices, 0, sizeof(m_savedDevices));
    memset(&m_state, 0, sizeof(m_state));
    m_state.volumePercent = 80;
    m_state.isMuted = false;
    m_state.micVolumePercent = 80;
    m_state.isMicEnabled = true;
    m_state.isMicMuted = false;
    m_state.isScanning = false;
    m_state.selectedIndex = -1;
}

void AudioManagerUI::BindStorageDir(const char* appsDir) {
    if (appsDir) {
        _snprintf(m_appsDir, sizeof(m_appsDir), "%s", appsDir);
        m_appsDir[sizeof(m_appsDir) - 1] = '\0';
    }
}

void AudioManagerUI::BindBluetoothDriver(UsbBtDriver* driver) {
    m_btDriver = driver;
}

void AudioManagerUI::BindAudioCapture(AudioCapture* capture) {
    m_audioCapture = capture;
}

void AudioManagerUI::BindShutdownFlag(volatile long* shutdownFlag) {
    m_shutdownFlag = shutdownFlag;
}

bool AudioManagerUI::IsShuttingDown() const {
#ifdef _XBOX
    return (m_shutdownFlag != NULL && InterlockedCompareExchange(m_shutdownFlag, 0, 0) != 0);
#else
    return false;
#endif
}

void AudioManagerUI::SetActiveUserIndex(u32 userIndex) {
    m_activeUserIndex = (userIndex < 4u) ? userIndex : 0u;
}

void AudioManagerUI::ApplySavedConfig(const AnyLinkConfig& cfg) {
    m_state.volumePercent = (cfg.audioVolume > 100) ? 100 : cfg.audioVolume;
    m_state.isMuted = cfg.audioMuted;
    m_state.micVolumePercent = (cfg.micVolume > 100) ? 100 : cfg.micVolume;
    m_state.isMicEnabled = cfg.micEnabled;
    m_state.isMicMuted = cfg.micMuted;
    m_autoReconnect = cfg.autoReconnect;
    _snprintf(m_lastDeviceAddress, sizeof(m_lastDeviceAddress), "%s", cfg.lastDeviceAddress);
    m_lastDeviceAddress[sizeof(m_lastDeviceAddress) - 1] = '\0';

    m_savedDeviceCount = (cfg.savedDeviceCount < 0) ? 0 :
                         ((cfg.savedDeviceCount > kMaxSavedBtDevices) ? kMaxSavedBtDevices : cfg.savedDeviceCount);
    memset(m_savedDevices, 0, sizeof(m_savedDevices));
    for (int i = 0; i < m_savedDeviceCount; ++i) {
        m_savedDevices[i] = cfg.savedDevices[i];
    }
}

void AudioManagerUI::ExportConfig(AnyLinkConfig& outCfg) const {
    outCfg.audioVolume = m_state.volumePercent;
    outCfg.audioMuted = m_state.isMuted;
    outCfg.micVolume = m_state.micVolumePercent;
    outCfg.micEnabled = m_state.isMicEnabled;
    outCfg.micMuted = m_state.isMicMuted;
    outCfg.autoReconnect = m_autoReconnect;
    _snprintf(outCfg.lastDeviceAddress, sizeof(outCfg.lastDeviceAddress), "%s", m_lastDeviceAddress);
    outCfg.lastDeviceAddress[sizeof(outCfg.lastDeviceAddress) - 1] = '\0';

    outCfg.savedDeviceCount = m_savedDeviceCount;
    memset(outCfg.savedDevices, 0, sizeof(outCfg.savedDevices));
    for (int i = 0; i < m_savedDeviceCount && i < kMaxSavedBtDevices; ++i) {
        outCfg.savedDevices[i] = m_savedDevices[i];
    }
}

void AudioManagerUI::PersistConfig() const {
    if (m_appsDir[0] == '\0') {
        return;
    }
    AnyLinkConfig cfg;
    ExportConfig(cfg);
    SaveAnyLinkConfig(m_appsDir, cfg);
}

void AudioManagerUI::UpsertSavedDevice(const char* macStr, const char* name, u32 cod, const u8* optionalLinkKey) {
    if (!macStr || macStr[0] == '\0') return;
    u8 tmpMac[6];
    if (!ParseBtMacString(macStr, tmpMac)) return;

    int foundIdx = -1;
    for (int i = 0; i < m_savedDeviceCount; ++i) {
        if (_stricmp(m_savedDevices[i].macStr, macStr) == 0) {
            foundIdx = i;
            break;
        }
    }

    if (foundIdx < 0) {
        if (m_savedDeviceCount < kMaxSavedBtDevices) {
            foundIdx = m_savedDeviceCount++;
        } else {
            // Reemplazar la última entrada si el arreglo está lleno
            foundIdx = kMaxSavedBtDevices - 1;
        }
        memset(&m_savedDevices[foundIdx], 0, sizeof(m_savedDevices[foundIdx]));
    }

    _snprintf(m_savedDevices[foundIdx].macStr, sizeof(m_savedDevices[foundIdx].macStr), "%s", macStr);
    m_savedDevices[foundIdx].macStr[sizeof(m_savedDevices[foundIdx].macStr) - 1] = '\0';
    if (name && name[0] != '\0') {
        _snprintf(m_savedDevices[foundIdx].name, sizeof(m_savedDevices[foundIdx].name), "%s", name);
        m_savedDevices[foundIdx].name[sizeof(m_savedDevices[foundIdx].name) - 1] = '\0';
    } else if (m_savedDevices[foundIdx].name[0] == '\0') {
        _snprintf(m_savedDevices[foundIdx].name, sizeof(m_savedDevices[foundIdx].name), "%s", macStr);
    }
    if (cod != 0u) {
        m_savedDevices[foundIdx].classOfDevice = cod;
    } else if (m_savedDevices[foundIdx].classOfDevice == 0u) {
        m_savedDevices[foundIdx].classOfDevice = 0x240404u;
    }
    if (optionalLinkKey != NULL) {
        memcpy(m_savedDevices[foundIdx].linkKey, optionalLinkKey, 16);
        m_savedDevices[foundIdx].hasLinkKey = true;
    }

    // Mover el dispositivo seleccionado al inicio de la lista (MRU)
    if (foundIdx > 0) {
        SavedBtDevice chosen = m_savedDevices[foundIdx];
        for (int k = foundIdx; k > 0; --k) {
            m_savedDevices[k] = m_savedDevices[k - 1];
        }
        m_savedDevices[0] = chosen;
    }
}

void AudioManagerUI::SaveLearnedLinkKey(const u8 bdAddr[6], const u8 linkKey[16]) {
    if (!bdAddr || !linkKey) return;
    char macStr[18];
    _snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
              static_cast<unsigned>(bdAddr[5]),
              static_cast<unsigned>(bdAddr[4]),
              static_cast<unsigned>(bdAddr[3]),
              static_cast<unsigned>(bdAddr[2]),
              static_cast<unsigned>(bdAddr[1]),
              static_cast<unsigned>(bdAddr[0]));
    macStr[17] = '\0';
    UpsertSavedDevice(macStr, NULL, 0u, linkKey);
    PersistConfig();
    LogInfo("[BT-SSP] Link Key persistida en config.ini para [%s].", macStr);
}

bool AudioManagerUI::GetSavedLinkKeyForMac(const char* macStr, u8 outLinkKey[16]) const {
    if (!macStr || !outLinkKey) return false;
    for (int i = 0; i < m_savedDeviceCount; ++i) {
        if (_stricmp(m_savedDevices[i].macStr, macStr) == 0 && m_savedDevices[i].hasLinkKey) {
            memcpy(outLinkKey, m_savedDevices[i].linkKey, 16);
            return true;
        }
    }
    return false;
}

void AudioManagerUI::SetVolume(u8 percent) {
    if (percent > 100) percent = 100;
    if (m_state.volumePercent == percent) return;
    m_state.volumePercent = percent;
    if (m_audioCapture) {
        m_audioCapture->SetVolumeAndMute(m_state.volumePercent, m_state.isMuted);
    }
    m_configDirty = true;
    LogInfo("Volumen de audio ajustado a %u%%.", static_cast<unsigned>(m_state.volumePercent));
    PersistConfig();
}

void AudioManagerUI::ToggleMute() {
    m_state.isMuted = !m_state.isMuted;
    if (m_audioCapture) {
        m_audioCapture->SetVolumeAndMute(m_state.volumePercent, m_state.isMuted);
    }
    m_configDirty = true;
    LogInfo("Audio %s.", m_state.isMuted ? "silenciado (MUTE)" : "reactivado");
    PersistConfig();
}

void AudioManagerUI::SetMicVolume(u8 percent) {
    if (percent > 100) percent = 100;
    if (m_state.micVolumePercent == percent) return;
    m_state.micVolumePercent = percent;
    m_configDirty = true;
    LogInfo("Volumen de micrófono ajustado a %u%%.", static_cast<unsigned>(m_state.micVolumePercent));
    PersistConfig();
}

void AudioManagerUI::ToggleMicEnabled() {
    m_state.isMicEnabled = !m_state.isMicEnabled;
    m_configDirty = true;
    LogInfo("Micrófono %s.", m_state.isMicEnabled ? "encendido" : "apagado");
    PersistConfig();
}

void AudioManagerUI::ToggleMicMute() {
    m_state.isMicMuted = !m_state.isMicMuted;
    m_configDirty = true;
    LogInfo("Micrófono %s.", m_state.isMicMuted ? "silenciado (MUTE)" : "reactivado");
    PersistConfig();
}

void AudioManagerUI::StartScan() {
    m_state.isScanning = true;
    LogInfo("Escaneando nuevos dispositivos Bluetooth de audio...");
    ShowConsoleNotification(LT(LT_BT_SCAN_START));
}

void AudioManagerUI::StopScan() {
    m_state.isScanning = false;
    LogInfo("Escaneo Bluetooth detenido.");
}

bool AudioManagerUI::ConnectDevice(int index) {
    if (index < 0 || index >= m_state.deviceCount) return false;
    m_state.devices[index].isConnected = true;
    LogInfo("Conectando dispositivo: %s", m_state.devices[index].name);
    ShowConsoleNotification(LT(LT_BT_CONNECTED));
    return true;
}

bool AudioManagerUI::DisconnectDevice(int index) {
    if (index < 0 || index >= m_state.deviceCount) return false;
    m_state.devices[index].isConnected = false;
    m_state.devices[index].isActiveOutput = false;
    LogInfo("Dispositivo desconectado: %s", m_state.devices[index].name);
    ShowConsoleNotification(LT(LT_BT_DEVICE_DISCONNECTED));
    return true;
}

bool AudioManagerUI::SwitchActiveDevice(int index) {
    if (index < 0 || index >= m_state.deviceCount) return false;
    for (int i = 0; i < m_state.deviceCount; ++i) {
        m_state.devices[i].isActiveOutput = (i == index);
    }
    m_state.selectedIndex = index;
    LogInfo("Salida de audio cambiada a: %s", m_state.devices[index].name);
    return true;
}

void AudioManagerUI::ShowAudioSubMenu() {
#ifdef _XBOX
    for (;;) {
        if (m_exitRequested || IsShuttingDown()) {
            m_exitRequested = true;
            break;
        }
        wchar_t body[256];
        _snwprintf(body, 255,
            L"Audio actual: %u%% | Estado: %ls\n\nSelecciona una opci\x00F3" L"n (B = Volver):",
            static_cast<unsigned>(m_state.volumePercent),
            m_state.isMuted ? L"SILENCIADO" : L"ACTIVO");
        body[255] = L'\0';

        const wchar_t* btns[3] = { L"Subir/Bajar (+10%)", m_state.isMuted ? L"Activar Audio" : L"Mutear Audio", L"Probar tono 440Hz" };
        bool exitAll = false;
        int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Audio", body, btns, 3, m_shutdownFlag, exitAll);
        if (exitAll || choice < 0) {
            m_exitRequested = true;
            break;
        }
        if (choice == 0) {
            u8 next = (m_state.volumePercent >= 100) ? 10 : static_cast<u8>(m_state.volumePercent + 10);
            SetVolume(next);
        } else if (choice == 1) {
            ToggleMute();
        } else if (choice == 2) {
            if (m_btDriver && m_btDriver->GetConnectionState() == BT_CONN_A2DP_STREAMING) {
                m_btDriver->StartTestTone(3000u);
                ShowConsoleNotification(LT(LT_BT_TEST_TONE));
            } else {
                ShowConsoleNotification(LT(LT_BT_HEADSET_FIRST));
            }
        } else {
            m_exitRequested = true;
            break;
        }
    }
#endif
}

void AudioManagerUI::ShowMicSubMenu() {
#ifdef _XBOX
    for (;;) {
        if (m_exitRequested || IsShuttingDown()) {
            m_exitRequested = true;
            break;
        }
        wchar_t body[256];
        _snwprintf(body, 255,
            L"Micr\x00F3" L"fono: %u%% | %ls | %ls\n\nSelecciona una opci\x00F3" L"n:",
            static_cast<unsigned>(m_state.micVolumePercent),
            m_state.isMicEnabled ? L"ENCENDIDO" : L"APAGADO",
            m_state.isMicMuted ? L"MUTEADO" : L"CON VOZ");
        body[255] = L'\0';

        const wchar_t* btns[3] = {
            L"Volumen Mic (+10%)",
            m_state.isMicEnabled ? L"Apagar/Mutear Mic" : L"Encender Mic",
            L"Volver"
        };
        bool exitAll = false;
        int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Micr\x00F3" L"fono", body, btns, 3, m_shutdownFlag, exitAll);
        if (exitAll || choice < 0) {
            m_exitRequested = true;
            break;
        }
        if (choice == 0) {
            u8 next = (m_state.micVolumePercent >= 100) ? 10 : static_cast<u8>(m_state.micVolumePercent + 10);
            SetMicVolume(next);
        } else if (choice == 1) {
            if (!m_state.isMicEnabled) {
                ToggleMicEnabled();
            } else if (!m_state.isMicMuted) {
                ToggleMicMute();
            } else {
                ToggleMicMute();
                ToggleMicEnabled();
            }
        } else {
            m_exitRequested = true;
            break;
        }
    }
#endif
}

void AudioManagerUI::SelectDiscoveredDevice(const BtDiscoveredDevice& dev) {
#ifdef _XBOX
    _snprintf(m_lastDeviceAddress, sizeof(m_lastDeviceAddress), "%s", dev.macStr);
    m_lastDeviceAddress[sizeof(m_lastDeviceAddress) - 1] = '\0';
    UpsertSavedDevice(dev.macStr, dev.name, dev.classOfDevice, NULL);
    m_configDirty = true;
    PersistConfig();

    LogInfo("[BT] Dispositivo seleccionado y guardado: %s [%s] CoD=0x%06X (Audio=%d)",
            dev.name,
            dev.macStr,
            static_cast<unsigned>(dev.classOfDevice),
            dev.isAudioDevice ? 1 : 0);

    bool connQueued = false;
    if (m_btDriver && m_btDriver->IsAdapterReady()) {
        u8 savedKey[16];
        if (GetSavedLinkKeyForMac(dev.macStr, savedKey)) {
            m_btDriver->SetStoredLinkKey(dev.bdAddr, savedKey);
        }
        connQueued = m_btDriver->StartConnectDevice(dev);
    }

    wchar_t wName[64];
    wchar_t wMac[24];
    AsciiToWideSafe(dev.name, wName, 64);
    AsciiToWideSafe(dev.macStr, wMac, 24);

    wchar_t body[352];
    _snwprintf(body, 351,
        L"Nombre: %ls\nMAC: %ls\nTipo: %ls (CoD 0x%06X)\n\n"
        L"MAC guardada en config.ini.\n%ls",
        wName,
        wMac,
        dev.isAudioDevice ? L"Audio / Headset" : L"Bluetooth Est\x00E1" L"ndar",
        static_cast<unsigned>(dev.classOfDevice),
        connQueued ? L"Iniciando conexi\x00F3" L"n ACL y L2CAP en segundo plano."
                   : L"Listo para enlazar cuando el adaptador est\x00E9" L" activo.");
    body[351] = L'\0';

    const wchar_t* okBtn[1] = { L"Aceptar" };
    bool exitAll = false;
    int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Dispositivo BT", body, okBtn, 1, m_shutdownFlag, exitAll);
    if (exitAll || choice < 0) {
        m_exitRequested = true;
    }
    ShowConsoleNotification(connQueued ? LT(LT_BT_CONNECTING) : LT(LT_BT_CONNECTED));
#endif
}

void AudioManagerUI::RunScanAndWait() {
#ifdef _XBOX
    if (!m_btDriver || !m_btDriver->IsAdapterReady()) {
        ShowConsoleNotification(LT(LT_BT_ADAPTER_NOT_READY));
        return;
    }
    ShowConsoleNotification(LT(LT_BT_SCAN_START));
    m_btDriver->StartBluetoothScan();
    DWORD waitMs = 0;
    while (m_btDriver->IsScanning() && waitMs < 18000 && !IsShuttingDown()) {
        Sleep(150);
        waitMs += 150;
    }
#endif
}

void AudioManagerUI::ShowBluetoothDeviceListSubMenu() {
#ifdef _XBOX
    if (!m_btDriver) {
        ShowConsoleNotification(LT(LT_BT_DRIVER_NOT_READY));
        return;
    }

    int page = 0;
    for (;;) {
        if (m_exitRequested || IsShuttingDown()) {
            m_exitRequested = true;
            break;
        }
        BtDiscoveredDevice rawDevices[kMaxBtScanDevices];
        int count = m_btDriver->GetDiscoveredDevices(rawDevices, kMaxBtScanDevices);

        if (count <= 0) {
            const wchar_t* emptyBtns[2] = { L"Volver a buscar", L"Atr\x00E1" L"s" };
            bool exitAll = false;
            int choice = ShowGuideDialog(
                m_activeUserIndex,
                L"AnyLink 360 - Dispositivos BT",
                L"No se encontraron dispositivos Bluetooth.\n\n"
                L"Verifica que tus aud\x00ED" L"fonos o altavoces est\x00E9" L"n en modo emparejamiento:",
                emptyBtns,
                2,
                m_shutdownFlag,
                exitAll
            );
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                RunScanAndWait();
                page = 0;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        // Ordenación estable: dispositivos de Audio primero (ej. audífonos en página 1)
        BtDiscoveredDevice devices[kMaxBtScanDevices];
        int sorted = 0;
        for (int i = 0; i < count; ++i) {
            if (rawDevices[i].isAudioDevice) {
                devices[sorted++] = rawDevices[i];
            }
        }
        for (int i = 0; i < count; ++i) {
            if (!rawDevices[i].isAudioDevice) {
                devices[sorted++] = rawDevices[i];
            }
        }

        if (count == 1) {
            wchar_t wName0[64], wMac0[24], wBtn0[36];
            AsciiToWideSafe(devices[0].name, wName0, 64);
            AsciiToWideSafe(devices[0].macStr, wMac0, 24);
            _snwprintf(wBtn0, 35, L"%ls%.22ls", devices[0].isAudioDevice ? L"[Audio] " : L"", wName0);
            wBtn0[35] = L'\0';

            wchar_t body[256];
            _snwprintf(body, 255,
                L"1) %ls %ls\n   [%ls]\n\nSelecciona para guardar en config.ini:",
                wName0, devices[0].isAudioDevice ? L"[Audio]" : L"", wMac0);
            body[255] = L'\0';

            const wchar_t* btns[3] = { wBtn0, L"Volver a buscar", L"Atr\x00E1" L"s" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Dispositivos BT", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                SelectDiscoveredDevice(devices[0]);
                break;
            } else if (choice == 1) {
                RunScanAndWait();
                page = 0;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        if (count == 2) {
            wchar_t wName0[64], wMac0[24], wBtn0[36];
            wchar_t wName1[64], wMac1[24], wBtn1[36];
            AsciiToWideSafe(devices[0].name, wName0, 64);
            AsciiToWideSafe(devices[0].macStr, wMac0, 24);
            AsciiToWideSafe(devices[1].name, wName1, 64);
            AsciiToWideSafe(devices[1].macStr, wMac1, 24);
            _snwprintf(wBtn0, 35, L"%ls%.22ls", devices[0].isAudioDevice ? L"[Audio] " : L"", wName0);
            _snwprintf(wBtn1, 35, L"%ls%.22ls", devices[1].isAudioDevice ? L"[Audio] " : L"", wName1);
            wBtn0[35] = L'\0';
            wBtn1[35] = L'\0';

            wchar_t body[384];
            _snwprintf(body, 383,
                L"1) %ls %ls\n   [%ls]\n"
                L"2) %ls %ls\n   [%ls]\n\n"
                L"Elige dispositivo (B = Atr\x00E1" L"s):",
                wName0, devices[0].isAudioDevice ? L"[Audio]" : L"", wMac0,
                wName1, devices[1].isAudioDevice ? L"[Audio]" : L"", wMac1);
            body[383] = L'\0';

            const wchar_t* btns[3] = { wBtn0, wBtn1, L"Volver a buscar" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Dispositivos BT", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                SelectDiscoveredDevice(devices[0]);
                break;
            } else if (choice == 1) {
                SelectDiscoveredDevice(devices[1]);
                break;
            } else if (choice == 2) {
                RunScanAndWait();
                page = 0;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        // count >= 3: paginar 2 por página + página de acciones
        const int pageSize = 2;
        const int totalPages = (count + 1) / pageSize;
        if (page >= totalPages) {
            const wchar_t* actionBtns[3] = { L"Volver a buscar", L"P\x00E1" L"gina 1", L"Atr\x00E1" L"s" };
            bool exitAll = false;
            int actChoice = ShowGuideDialog(
                m_activeUserIndex,
                L"AnyLink 360 - Dispositivos BT",
                L"Opciones de lista de dispositivos.\n\nElige una acci\x00F3" L"n:",
                actionBtns,
                3,
                m_shutdownFlag,
                exitAll
            );
            if (exitAll || actChoice < 0) {
                m_exitRequested = true;
                break;
            }
            if (actChoice == 0) {
                RunScanAndWait();
                page = 0;
                continue;
            } else if (actChoice == 1) {
                page = 0;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        int idx0 = page * pageSize;
        int idx1 = idx0 + 1;
        bool hasSecond = (idx1 < count);

        wchar_t wName0[64], wMac0[24], wBtn0[36];
        AsciiToWideSafe(devices[idx0].name, wName0, 64);
        AsciiToWideSafe(devices[idx0].macStr, wMac0, 24);
        _snwprintf(wBtn0, 35, L"%ls%.22ls", devices[idx0].isAudioDevice ? L"[Audio] " : L"", wName0);
        wBtn0[35] = L'\0';

        wchar_t wName1[64], wMac1[24], wBtn1[36];
        wName1[0] = L'\0';
        wMac1[0]  = L'\0';
        wBtn1[0]  = L'\0';
        if (hasSecond) {
            AsciiToWideSafe(devices[idx1].name, wName1, 64);
            AsciiToWideSafe(devices[idx1].macStr, wMac1, 24);
            _snwprintf(wBtn1, 35, L"%ls%.22ls", devices[idx1].isAudioDevice ? L"[Audio] " : L"", wName1);
            wBtn1[35] = L'\0';
        }

        wchar_t body[384];
        if (hasSecond) {
            _snwprintf(body, 383,
                L"%d) %ls %ls\n   [%ls]\n"
                L"%d) %ls %ls\n   [%ls]\n\n"
                L"P\x00E1" L"gina %d/%d (Total: %d):",
                idx0 + 1, wName0, devices[idx0].isAudioDevice ? L"[Audio]" : L"", wMac0,
                idx1 + 1, wName1, devices[idx1].isAudioDevice ? L"[Audio]" : L"", wMac1,
                page + 1, totalPages, count);
        } else {
            _snwprintf(body, 383,
                L"%d) %ls %ls\n   [%ls]\n\n"
                L"P\x00E1" L"gina %d/%d (Total: %d):",
                idx0 + 1, wName0, devices[idx0].isAudioDevice ? L"[Audio]" : L"", wMac0,
                page + 1, totalPages, count);
        }
        body[383] = L'\0';

        if (hasSecond) {
            const wchar_t* thirdBtn = (page + 1 < totalPages) ? L"Siguiente" : L"M\x00E1" L"s opciones";
            const wchar_t* btns[3] = { wBtn0, wBtn1, thirdBtn };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Dispositivos BT", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                SelectDiscoveredDevice(devices[idx0]);
                break;
            } else if (choice == 1) {
                SelectDiscoveredDevice(devices[idx1]);
                break;
            } else if (choice == 2) {
                ++page;
                continue;
            }
            m_exitRequested = true;
            break;
        } else {
            const wchar_t* secondBtn = (page > 0) ? L"P\x00E1" L"gina anterior" : L"Volver a buscar";
            const wchar_t* btns[3] = { wBtn0, secondBtn, L"M\x00E1" L"s opciones" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Dispositivos BT", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                SelectDiscoveredDevice(devices[idx0]);
                break;
            } else if (choice == 1) {
                if (page > 0) {
                    --page;
                } else {
                    RunScanAndWait();
                    page = 0;
                }
                continue;
            } else if (choice == 2) {
                page = totalPages;
                continue;
            }
            m_exitRequested = true;
            break;
        }
    }
#endif
}

void AudioManagerUI::ShowSavedDeviceActionsSubMenu(int savedIndex) {
#ifdef _XBOX
    if (savedIndex < 0 || savedIndex >= m_savedDeviceCount) {
        return;
    }

    for (;;) {
        if (m_exitRequested || IsShuttingDown()) {
            m_exitRequested = true;
            break;
        }
        if (savedIndex < 0 || savedIndex >= m_savedDeviceCount) {
            break;
        }
        const SavedBtDevice& saved = m_savedDevices[savedIndex];

        bool isConnectedToThis = false;
        if (m_btDriver) {
            int st = m_btDriver->GetConnectionState();
            char curMac[24];
            m_btDriver->GetConnectedTargetMac(curMac, sizeof(curMac));
            if (st != BT_CONN_IDLE && st != BT_CONN_FAILED &&
                curMac[0] != '\0' && _stricmp(curMac, saved.macStr) == 0) {
                isConnectedToThis = true;
            }
        }

        wchar_t wName[64], wMac[24];
        AsciiToWideSafe(saved.name, wName, 64);
        AsciiToWideSafe(saved.macStr, wMac, 24);

        wchar_t body[384];
        _snwprintf(body, 383,
            L"Dispositivo guardado:\n%ls\nMAC: %ls | CoD: 0x%06X\nClave: %ls | Estado: %ls\n\n"
            L"Elige una acci\x00F3" L"n:",
            wName,
            wMac,
            static_cast<unsigned>(saved.classOfDevice),
            saved.hasLinkKey ? L"Emparejado (con clave)" : L"Sin clave",
            isConnectedToThis ? L"Conectado" : L"Desconectado");
        body[383] = L'\0';

        const wchar_t* btns[3] = {
            isConnectedToThis ? L"Desconectar" : L"Conectar",
            L"Eliminar guardado",
            L"Volver"
        };
        bool exitAll = false;
        int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Guardado", body, btns, 3, m_shutdownFlag, exitAll);
        if (exitAll || choice < 0) {
            m_exitRequested = true;
            break;
        }
        if (choice == 0) {
            if (!m_btDriver) {
                ShowConsoleNotification(LT(LT_BT_DRIVER_NOT_READY));
                continue;
            }
            if (isConnectedToThis) {
                m_btDriver->DisconnectActiveDevice();
                ShowConsoleNotification(LT(LT_BT_DISCONNECT_DEVICE));
                break;
            }
            if (!m_btDriver->IsAdapterReady()) {
                ShowConsoleNotification(LT(LT_BT_ADAPTER_NOT_READY));
                continue;
            }

            BtDiscoveredDevice dev;
            memset(&dev, 0, sizeof(dev));
            if (!ParseBtMacString(saved.macStr, dev.bdAddr)) {
                ShowConsoleNotification(LT(LT_BT_MAC_INVALID));
                continue;
            }
            _snprintf(dev.macStr, sizeof(dev.macStr), "%s", saved.macStr);
            _snprintf(dev.name, sizeof(dev.name), "%s", saved.name);
            dev.classOfDevice   = saved.classOfDevice;
            dev.pageScanRepMode = 0x01u;
            dev.isAudioDevice   = true;
            dev.nameResolved    = true;

            if (saved.hasLinkKey) {
                m_btDriver->SetStoredLinkKey(dev.bdAddr, saved.linkKey);
            }
            if (_stricmp(m_lastDeviceAddress, saved.macStr) != 0) {
                _snprintf(m_lastDeviceAddress, sizeof(m_lastDeviceAddress), "%s", saved.macStr);
                m_lastDeviceAddress[sizeof(m_lastDeviceAddress) - 1] = '\0';
                m_configDirty = true;
                PersistConfig();
            }

            if (m_btDriver->StartConnectDevice(dev)) {
                ShowConsoleNotification(LT(LT_BT_CONNECTING));
                break;
            } else {
                ShowConsoleNotification(LT(LT_BT_CONNECT_FAILED));
            }
        } else if (choice == 1) {
            for (int k = savedIndex; k + 1 < m_savedDeviceCount; ++k) {
                m_savedDevices[k] = m_savedDevices[k + 1];
            }
            if (m_savedDeviceCount > 0) {
                --m_savedDeviceCount;
                memset(&m_savedDevices[m_savedDeviceCount], 0, sizeof(m_savedDevices[m_savedDeviceCount]));
            }
            if (m_savedDeviceCount > 0) {
                _snprintf(m_lastDeviceAddress, sizeof(m_lastDeviceAddress), "%s", m_savedDevices[0].macStr);
            } else {
                m_lastDeviceAddress[0] = '\0';
            }
            m_configDirty = true;
            PersistConfig();
            ShowConsoleNotification(LT(LT_BT_FORGOTTEN));
            break;
        } else {
            m_exitRequested = true;
            break;
        }
    }
#else
    (void)savedIndex;
#endif
}

void AudioManagerUI::ShowSavedDevicesSubMenu() {
#ifdef _XBOX
    int page = 0;
    for (;;) {
        if (m_exitRequested || IsShuttingDown()) {
            m_exitRequested = true;
            break;
        }
        int discCount = m_btDriver ? m_btDriver->GetDiscoveredCount() : 0;

        if (m_savedDeviceCount <= 0) {
            if (discCount > 0) {
                const wchar_t* btns[3] = { L"Ver escaneados", L"Buscar dispositivos", L"Atr\x00E1" L"s" };
                wchar_t body[256];
                _snwprintf(body, 255,
                    L"No hay dispositivos Bluetooth guardados en config.ini.\n"
                    L"Hay %d dispositivos escaneados en memoria.\n\nElige una opci\x00F3" L"n:",
                    discCount);
                body[255] = L'\0';
                bool exitAll = false;
                int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Guardados", body, btns, 3, m_shutdownFlag, exitAll);
                if (exitAll || choice < 0) {
                    m_exitRequested = true;
                    break;
                }
                if (choice == 0) {
                    ShowBluetoothDeviceListSubMenu();
                    if (m_exitRequested || IsShuttingDown()) break;
                    continue;
                } else if (choice == 1) {
                    RunScanAndWait();
                    ShowBluetoothDeviceListSubMenu();
                    if (m_exitRequested || IsShuttingDown()) break;
                    continue;
                }
                m_exitRequested = true;
                break;
            } else {
                const wchar_t* btns[2] = { L"Buscar dispositivos", L"Atr\x00E1" L"s" };
                bool exitAll = false;
                int choice = ShowGuideDialog(
                    m_activeUserIndex,
                    L"AnyLink 360 - Guardados",
                    L"No hay dispositivos Bluetooth guardados todav\x00ED" L"a.\n\n"
                    L"Busca y selecciona tus aud\x00ED" L"fonos para guardarlos en config.ini:",
                    btns,
                    2,
                    m_shutdownFlag,
                    exitAll
                );
                if (exitAll || choice < 0) {
                    m_exitRequested = true;
                    break;
                }
                if (choice == 0) {
                    RunScanAndWait();
                    ShowBluetoothDeviceListSubMenu();
                    if (m_exitRequested || IsShuttingDown()) break;
                    continue;
                }
                m_exitRequested = true;
                break;
            }
        }

        if (m_savedDeviceCount == 1) {
            wchar_t wName0[64], wMac0[24], wBtn0[36];
            AsciiToWideSafe(m_savedDevices[0].name, wName0, 64);
            AsciiToWideSafe(m_savedDevices[0].macStr, wMac0, 24);
            _snwprintf(wBtn0, 35, L"%.24ls", wName0);
            wBtn0[35] = L'\0';

            wchar_t body[320];
            _snwprintf(body, 319,
                L"1) %ls\n   [%ls] (%ls)\n\n"
                L"Guardados: 1 | Escaneados: %d:",
                wName0, wMac0,
                m_savedDevices[0].hasLinkKey ? L"Con clave" : L"Guardado",
                discCount);
            body[319] = L'\0';

            const wchar_t* btns[3] = { wBtn0, L"Ver escaneados", L"Atr\x00E1" L"s" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Guardados", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                ShowSavedDeviceActionsSubMenu(0);
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            } else if (choice == 1) {
                ShowBluetoothDeviceListSubMenu();
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        if (m_savedDeviceCount == 2) {
            wchar_t wName0[64], wMac0[24], wBtn0[36];
            wchar_t wName1[64], wMac1[24], wBtn1[36];
            AsciiToWideSafe(m_savedDevices[0].name, wName0, 64);
            AsciiToWideSafe(m_savedDevices[0].macStr, wMac0, 24);
            AsciiToWideSafe(m_savedDevices[1].name, wName1, 64);
            AsciiToWideSafe(m_savedDevices[1].macStr, wMac1, 24);
            _snwprintf(wBtn0, 35, L"%.24ls", wName0);
            _snwprintf(wBtn1, 35, L"%.24ls", wName1);
            wBtn0[35] = L'\0';
            wBtn1[35] = L'\0';

            wchar_t body[384];
            _snwprintf(body, 383,
                L"1) %ls [%ls]\n"
                L"2) %ls [%ls]\n\n"
                L"Guardados: 2 (B = Atr\x00E1" L"s):",
                wName0, wMac0, wName1, wMac1);
            body[383] = L'\0';

            const wchar_t* btns[3] = { wBtn0, wBtn1, L"Ver escaneados" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Guardados", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                ShowSavedDeviceActionsSubMenu(0);
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            } else if (choice == 1) {
                ShowSavedDeviceActionsSubMenu(1);
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            } else if (choice == 2) {
                ShowBluetoothDeviceListSubMenu();
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        const int pageSize = 2;
        const int totalPages = (m_savedDeviceCount + 1) / pageSize;
        if (page >= totalPages) {
            const wchar_t* btns[3] = { L"Ver escaneados", L"P\x00E1" L"gina 1", L"Atr\x00E1" L"s" };
            bool exitAll = false;
            int choice = ShowGuideDialog(
                m_activeUserIndex,
                L"AnyLink 360 - Guardados",
                L"Opciones de dispositivos guardados.\n\nElige una acci\x00F3" L"n:",
                btns,
                3,
                m_shutdownFlag,
                exitAll
            );
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                ShowBluetoothDeviceListSubMenu();
                if (m_exitRequested || IsShuttingDown()) break;
                page = 0;
                continue;
            } else if (choice == 1) {
                page = 0;
                continue;
            }
            m_exitRequested = true;
            break;
        }

        int idx0 = page * pageSize;
        int idx1 = idx0 + 1;
        bool hasSecond = (idx1 < m_savedDeviceCount);

        wchar_t wName0[64], wMac0[24], wBtn0[36];
        AsciiToWideSafe(m_savedDevices[idx0].name, wName0, 64);
        AsciiToWideSafe(m_savedDevices[idx0].macStr, wMac0, 24);
        _snwprintf(wBtn0, 35, L"%.24ls", wName0);
        wBtn0[35] = L'\0';

        wchar_t wName1[64], wMac1[24], wBtn1[36];
        wName1[0] = L'\0';
        wMac1[0]  = L'\0';
        wBtn1[0]  = L'\0';
        if (hasSecond) {
            AsciiToWideSafe(m_savedDevices[idx1].name, wName1, 64);
            AsciiToWideSafe(m_savedDevices[idx1].macStr, wMac1, 24);
            _snwprintf(wBtn1, 35, L"%.24ls", wName1);
            wBtn1[35] = L'\0';
        }

        wchar_t body[384];
        if (hasSecond) {
            _snwprintf(body, 383,
                L"%d) %ls [%ls]\n"
                L"%d) %ls [%ls]\n\n"
                L"P\x00E1" L"gina %d/%d (Guardados: %d):",
                idx0 + 1, wName0, wMac0,
                idx1 + 1, wName1, wMac1,
                page + 1, totalPages, m_savedDeviceCount);
        } else {
            _snwprintf(body, 383,
                L"%d) %ls [%ls]\n\n"
                L"P\x00E1" L"gina %d/%d (Guardados: %d):",
                idx0 + 1, wName0, wMac0,
                page + 1, totalPages, m_savedDeviceCount);
        }
        body[383] = L'\0';

        if (hasSecond) {
            const wchar_t* thirdBtn = (page + 1 < totalPages) ? L"Siguiente" : L"M\x00E1" L"s opciones";
            const wchar_t* btns[3] = { wBtn0, wBtn1, thirdBtn };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Guardados", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                ShowSavedDeviceActionsSubMenu(idx0);
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            } else if (choice == 1) {
                ShowSavedDeviceActionsSubMenu(idx1);
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            } else if (choice == 2) {
                ++page;
                continue;
            }
            m_exitRequested = true;
            break;
        } else {
            const wchar_t* secondBtn = (page > 0) ? L"P\x00E1" L"gina anterior" : L"Ver escaneados";
            const wchar_t* btns[3] = { wBtn0, secondBtn, L"M\x00E1" L"s opciones" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Guardados", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                ShowSavedDeviceActionsSubMenu(idx0);
                if (m_exitRequested || IsShuttingDown()) break;
                continue;
            } else if (choice == 1) {
                if (page > 0) {
                    --page;
                } else {
                    ShowBluetoothDeviceListSubMenu();
                    if (m_exitRequested || IsShuttingDown()) break;
                }
                continue;
            } else if (choice == 2) {
                page = totalPages;
                continue;
            }
            m_exitRequested = true;
            break;
        }
    }
#endif
}

void AudioManagerUI::ShowBluetoothSubMenu() {
#ifdef _XBOX
    for (;;) {
        if (m_exitRequested || IsShuttingDown()) {
            m_exitRequested = true;
            break;
        }
        BtAdapterInfo info;
        memset(&info, 0, sizeof(info));
        int btCount = 0;
        if (m_btDriver) {
            m_btDriver->GetAdapterInfo(info);
            btCount = m_btDriver->GetDiscoveredCount();
        }

        wchar_t wMac[24], wVer[32], wTarget[24];
        AsciiToWideSafe(info.macStr[0] ? info.macStr : "00:00:00:00:00:00", wMac, 24);
        AsciiToWideSafe(info.hciVersionStr[0] ? info.hciVersionStr : "N/A", wVer, 32);
        AsciiToWideSafe(m_lastDeviceAddress[0] ? m_lastDeviceAddress : "Ninguno", wTarget, 24);

        wchar_t body[384];
        if (info.usbAttached && info.hciReady) {
            int connSt = m_btDriver ? m_btDriver->GetConnectionState() : BT_CONN_IDLE;
            const wchar_t* wConn = L"En espera";
            if (connSt == BT_CONN_ACL_PENDING) wConn = L"Conectando ACL...";
            else if (connSt == BT_CONN_L2CAP_SDP_OPENING || connSt == BT_CONN_L2CAP_AVDTP_OPENING) wConn = L"Abriendo L2CAP...";
            else if (connSt == BT_CONN_L2CAP_READY || connSt == BT_CONN_AVDTP_SIGNALING) wConn = L"Configurando AVDTP...";
            else if (connSt == BT_CONN_A2DP_STREAMING) wConn = L"Audio A2DP Activo";
            else if (connSt == BT_CONN_FAILED) wConn = L"Error enlace";

            _snwprintf(body, 383,
                L"Adaptador: Conectado (HCI %ls)\n"
                L"MAC: %ls | Enlace: %ls\n"
                L"Guardados: %d | Escaneados: %d\n"
                L"Objetivo: %ls\n\n"
                L"Selecciona una acci\x00F3" L"n:",
                wVer, wMac, wConn, m_savedDeviceCount, btCount, wTarget);
        } else if (info.usbAttached) {
            _snwprintf(body, 383,
                L"Adaptador: Conectado (Iniciando HCI...)\n"
                L"VID: 0x%04X | PID: 0x%04X\n"
                L"Guardados: %d | Objetivo: %ls\n\nSelecciona una acci\x00F3" L"n:",
                static_cast<unsigned>(info.vendorId),
                static_cast<unsigned>(info.productId),
                m_savedDeviceCount,
                wTarget);
        } else {
            _snwprintf(body, 383,
                L"Adaptador BT: No detectado\n"
                L"Guardados: %d | Objetivo: %ls\n\n"
                L"Selecciona una acci\x00F3" L"n:",
                m_savedDeviceCount,
                wTarget);
        }
        body[383] = L'\0';

        const wchar_t* btns[3] = { L"Buscar dispositivos", L"Dispositivos guardados", L"Atr\x00E1" L"s" };
        bool exitAll = false;
        int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Bluetooth", body, btns, 3, m_shutdownFlag, exitAll);
        if (exitAll || choice < 0) {
            m_exitRequested = true;
            break;
        }
        if (choice == 0) {
            if (!m_btDriver || !m_btDriver->IsAdapterReady()) {
                ShowConsoleNotification(LT(LT_BT_ADAPTER_NOT_READY));
            } else {
                RunScanAndWait();
                ShowBluetoothDeviceListSubMenu();
                if (m_exitRequested || IsShuttingDown()) break;
            }
        } else if (choice == 1) {
            ShowSavedDevicesSubMenu();
            if (m_exitRequested || IsShuttingDown()) break;
        } else {
            m_exitRequested = true;
            break;
        }
    }
#endif
}

void AudioManagerUI::OpenGuideMenuModal() {
#ifdef _XBOX
    __try {
        m_exitRequested = false;
        m_configDirty   = false;
        for (;;) {
            if (m_exitRequested || IsShuttingDown()) {
                break;
            }
            bool btConnected = (m_btDriver != NULL && m_btDriver->IsAdapterConnected());
            bool capActive   = (m_audioCapture != NULL && m_audioCapture->IsCaptureActive());
            int btCount = m_btDriver ? m_btDriver->GetDiscoveredCount() : m_state.deviceCount;

            wchar_t body[384];
            _snwprintf(body, 383,
                L"Audio: %u%% (%ls) | Mic: %u%% (%ls)\n"
                L"Adaptador BT: %ls\n"
                L"Captura Audio: %ls\n"
                L"Guardados: %d | Escaneados: %d\n\n"
                L"Elige una secci\x00F3" L"n:",
                static_cast<unsigned>(m_state.volumePercent),
                m_state.isMuted ? L"Mute" : L"On",
                static_cast<unsigned>(m_state.micVolumePercent),
                (!m_state.isMicEnabled ? L"Off" : (m_state.isMicMuted ? L"Mute" : L"On")),
                btConnected ? L"Conectado" : L"No detectado",
                capActive ? L"Activa" : L"Inactiva",
                m_savedDeviceCount,
                btCount);
            body[383] = L'\0';

            const wchar_t* btns[3] = { L"Audio y Volumen", L"Micr\x00F3" L"fono", L"Dispositivos BT" };
            bool exitAll = false;
            int choice = ShowGuideDialog(m_activeUserIndex, L"AnyLink 360 - Bluetooth y Audio", body, btns, 3, m_shutdownFlag, exitAll);
            if (exitAll || choice < 0) {
                m_exitRequested = true;
                break;
            }
            if (choice == 0) {
                ShowAudioSubMenu();
            } else if (choice == 1) {
                ShowMicSubMenu();
            } else if (choice == 2) {
                ShowBluetoothSubMenu();
            } else {
                m_exitRequested = true;
                break; // Usuario pulsó B / cerró
            }
            if (m_exitRequested || IsShuttingDown()) {
                break;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Excepción controlada en OpenGuideMenuModal: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
    }
#endif
}
