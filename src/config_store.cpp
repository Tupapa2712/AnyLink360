#include "config_store.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

#ifndef ANYLINK_INCLUDE_USBDSEC
#define ANYLINK_INCLUDE_USBDSEC 1
#endif

#ifdef _XBOX
#include <xtl.h>

typedef struct _ANSI_STRING_MIN {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_MIN, *PANSI_STRING_MIN;

typedef struct _UNICODE_STRING_MIN {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} UNICODE_STRING_MIN, *PUNICODE_STRING_MIN;

typedef struct _LDR_ENTRY_STORAGE {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InClosureOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID NtHeadersBase;
    PVOID ImageBase;
    DWORD SizeOfNtImage;
    UNICODE_STRING_MIN FullDllName;
} LDR_ENTRY_STORAGE, *PLDR_ENTRY_STORAGE;

extern "C" {
    HRESULT __stdcall ObCreateSymbolicLink(PANSI_STRING_MIN SymbolicLinkName, PANSI_STRING_MIN DeviceName);
    BOOLEAN __stdcall MmIsAddressValid(PVOID VirtualAddress);
}
#endif

namespace {

struct StorageCandidate {
    const char* driveName;  // ej. "Hdd:"
    const char* devicePath; // ej. "\\Device\\Harddisk0\\Partition1"
};

// Orden estricto sin tocar nunca \Device\Flash (NAND)
const StorageCandidate kStorageCandidates[] = {
    { "Hdd:",   "\\Device\\Harddisk0\\Partition1" },
    { "Usb0:",  "\\Device\\Mass0" },
    { "Usb1:",  "\\Device\\Mass1" },
    { "Usb2:",  "\\Device\\Mass2" },
    { "Usb3:",  "\\Device\\Mass3" },
    { "IntMu:", "\\Device\\BuiltInMuSfc" }
};

void SetDefaultConfig(AnyLinkConfig& cfg) {
    cfg.audioVolume = 80;
    cfg.audioMuted = false;
    cfg.micVolume = 80;
    cfg.micEnabled = true;
    cfg.micMuted = false;
    cfg.audioProfileMode = 0;
    cfg.audioOutputMode = 0;
    cfg.audioQuality = 1;      // HQ bitpool (up to 53, clamped to sink maxBp)
    cfg.audioLowLatency = 0;   // prioridad calidad por defecto
    cfg.usbVolume = 100;
    cfg.usbMuted = false;
    cfg.usbAudioEnabled = true; // UAC1/UAC2 integrado en el driver USBD
    cfg.usbChannelMode = 0;
    cfg.autoReconnect = true;
    // Por seguridad: en arranque en frio el Bluetooth espera a que el logo de
    // Xbox termine y el sistema se asiente. Evita cuelgues con auriculares ya
    // encendidos antes de arrancar la consola.
    cfg.btBootGuard = true;
    cfg.btBootGuardSec = 20;
    // Audio BT (A2DP) activado por defecto (prueba en XeUnshackle/ABadAvatar).
    cfg.btAudioEnabled = true;
    cfg.btOhciRescan = false; // seguridad: no resetear puertos OHCI ajenos
    cfg.btLastCtrl = 0xFF;
    cfg.btLastPort = 0xFF;
    cfg.btBleEnabled = true; // BLE/HOGP: Xbox Series X|S y mandos LE (escaneo de bajo duty)
    // Los mandos HID conocidos se capturan por defecto para que funcionen sin
    // tener que activar nada en el Manager. Teclado/raton y HID desconocido
    // siguen siendo opt-in para no quitar la entrada nativa.
    cfg.hidEnabled = true;
    cfg.hidGeneric = false;       // HID desconocido: opt-in experimental
    cfg.hidKeyboardMouse = false; // teclado/raton HID: opt-in
    // Mando virtual XInput: se instala con validacion de estabilidad; si el
    // hook falla, se retira solo (fail-closed).
    cfg.hidInject = true;
    cfg.xinputSafeHooks = true;  // compatible con Stealth Servers por defecto
    cfg.xinputKernelHooks = true; // ruta completa; desactivar en BadUpdate
    cfg.safeMode = false;        // activar solo en consolas con cuelgues de hooks
    cfg.overlayEnabled = true;    // overlay con combinacion de botones
    cfg.language = 0;             // 0 EN por defecto
    cfg.uiTheme = 0;              // verde por defecto
    cfg.managerAdvanced = false;  // interfaz simple por defecto
    cfg.lastDeviceAddress[0] = '\0';
    cfg.savedDeviceCount = 0;
    memset(cfg.savedDevices, 0, sizeof(cfg.savedDevices));
}

static int HexCharToNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    return -1;
}

static void TrimIniValue(char* s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[len - 1] = '\0';
        --len;
    }
}

static bool ParseHexKey32(const char* hexStr, u8 outKey[16]) {
    if (!hexStr || !outKey) return false;
    if (strlen(hexStr) < 32) return false;
    for (int i = 0; i < 16; ++i) {
        int hi = HexCharToNibble(hexStr[i * 2]);
        int lo = HexCharToNibble(hexStr[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        outKey[i] = static_cast<u8>((hi << 4) | lo);
    }
    return true;
}

bool EnsureSymbolicLinkMounted(const char* driveName, const char* devicePath) {
#ifdef _XBOX
    char rootTest[32];
    _snprintf(rootTest, sizeof(rootTest), "%s\\", driveName);
    DWORD attrs = GetFileAttributesA(rootTest);
    if (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return true; // Ya está montado
    }

    char linkBuf[32];
    char devBuf[64];
    _snprintf(linkBuf, sizeof(linkBuf), "\\??\\%s", driveName);
    _snprintf(devBuf, sizeof(devBuf), "%s", devicePath);

    ANSI_STRING_MIN linkStr = { (USHORT)strlen(linkBuf), (USHORT)(strlen(linkBuf) + 1), linkBuf };
    ANSI_STRING_MIN devStr  = { (USHORT)strlen(devBuf),  (USHORT)(strlen(devBuf) + 1),  devBuf };
    ObCreateSymbolicLink(&linkStr, &devStr);

    attrs = GetFileAttributesA(rootTest);
    return (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY));
#else
    (void)driveName;
    (void)devicePath;
    return true;
#endif
}

bool DirectoryExistsOrCreate(const char* path) {
#ifdef _XBOX
    DWORD attrs = GetFileAttributesA(path);
    if (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return true;
    }
    return CreateDirectoryA(path, NULL) != 0;
#else
    (void)path;
    return true;
#endif
}

bool TryPrepareAppsDirOnDrive(const char* driveName, char* outDir, int outDirSize) {
    char appsPath[260];
    _snprintf(appsPath, sizeof(appsPath), "%s\\Apps", driveName);
    if (!DirectoryExistsOrCreate(appsPath)) {
        return false;
    }
    char pluginDir[260];
    _snprintf(pluginDir, sizeof(pluginDir), "%s\\AnyLink 360", appsPath);
    if (!DirectoryExistsOrCreate(pluginDir)) {
        return false;
    }
    _snprintf(outDir, outDirSize, "%s", pluginDir);
    outDir[outDirSize - 1] = '\0';
    return true;
}

bool ExtractPluginLoadDrive(void* pluginModuleHandle, char* outDrive, int outDriveSize) {
#ifdef _XBOX
    if (!pluginModuleHandle || !MmIsAddressValid(pluginModuleHandle)) {
        return false;
    }
    __try {
        PLDR_ENTRY_STORAGE ldr = reinterpret_cast<PLDR_ENTRY_STORAGE>(pluginModuleHandle);
        if (!ldr->FullDllName.Buffer || !MmIsAddressValid(ldr->FullDllName.Buffer)) {
            return false;
        }
        // Ejemplo: L"\\Device\\Mass0\\Plugins\\AnyLink360.xex" o L"Hdd:\\Plugins\\AnyLink360.xex"
        const wchar_t* wbuf = ldr->FullDllName.Buffer;
        if (wcsstr(wbuf, L"Mass3") != NULL || wcsstr(wbuf, L"Usb3:") != NULL) {
            if (EnsureSymbolicLinkMounted("Usb3:", "\\Device\\Mass3")) {
                _snprintf(outDrive, outDriveSize, "Usb3:");
                return true;
            }
        } else if (wcsstr(wbuf, L"Mass2") != NULL || wcsstr(wbuf, L"Usb2:") != NULL) {
            if (EnsureSymbolicLinkMounted("Usb2:", "\\Device\\Mass2")) {
                _snprintf(outDrive, outDriveSize, "Usb2:");
                return true;
            }
        } else if (wcsstr(wbuf, L"Mass1") != NULL || wcsstr(wbuf, L"Usb1:") != NULL) {
            if (EnsureSymbolicLinkMounted("Usb1:", "\\Device\\Mass1")) {
                _snprintf(outDrive, outDriveSize, "Usb1:");
                return true;
            }
        } else if (wcsstr(wbuf, L"Mass0") != NULL || wcsstr(wbuf, L"Usb0:") != NULL) {
            if (EnsureSymbolicLinkMounted("Usb0:", "\\Device\\Mass0")) {
                _snprintf(outDrive, outDriveSize, "Usb0:");
                return true;
            }
        } else if (wcsstr(wbuf, L"Harddisk0") != NULL || wcsstr(wbuf, L"Hdd:") != NULL) {
            if (EnsureSymbolicLinkMounted("Hdd:", "\\Device\\Harddisk0\\Partition1")) {
                _snprintf(outDrive, outDriveSize, "Hdd:");
                return true;
            }
        } else if (wcsstr(wbuf, L"BuiltInMuSfc") != NULL || wcsstr(wbuf, L"IntMu:") != NULL) {
            if (EnsureSymbolicLinkMounted("IntMu:", "\\Device\\BuiltInMuSfc")) {
                _snprintf(outDrive, outDriveSize, "IntMu:");
                return true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    (void)pluginModuleHandle;
    (void)outDrive;
    (void)outDriveSize;
#endif
    return false;
}

} // namespace

bool ResolveAppsConfigDir(void* pluginModuleHandle, char* outDir, int outDirSize) {
    if (!outDir || outDirSize <= 0) {
        return false;
    }

    // 1. Prioridad: unidad desde donde se cargó el plugin (ideal para ABadAvatar / XeUnshackle en USB)
    char loadDrive[16] = {0};
    if (ExtractPluginLoadDrive(pluginModuleHandle, loadDrive, sizeof(loadDrive))) {
        if (TryPrepareAppsDirOnDrive(loadDrive, outDir, outDirSize)) {
            return true;
        }
    }

    // 2. Fallback ordenado: Hdd: -> Usb0: -> Usb1: -> IntMu:
    const int count = sizeof(kStorageCandidates) / sizeof(kStorageCandidates[0]);
    for (int i = 0; i < count; ++i) {
        if (EnsureSymbolicLinkMounted(kStorageCandidates[i].driveName, kStorageCandidates[i].devicePath)) {
            if (TryPrepareAppsDirOnDrive(kStorageCandidates[i].driveName, outDir, outDirSize)) {
                return true;
            }
        }
    }

    outDir[0] = '\0';
    return false;
}

bool BootLockExists(const char* appsDir) {
    if (!appsDir || appsDir[0] == '\0') return false;
    char lockPath[260];
    _snprintf(lockPath, sizeof(lockPath), "%s\\boot.lock", appsDir);
    FILE* f = fopen(lockPath, "r");
    if (f) {
        fclose(f);
        return true;
    }
    return false;
}

bool CreateBootLock(const char* appsDir) {
    if (!appsDir || appsDir[0] == '\0') return false;
    char lockPath[260];
    _snprintf(lockPath, sizeof(lockPath), "%s\\boot.lock", appsDir);
    FILE* f = fopen(lockPath, "w");
    if (f) {
        fprintf(f, "AnyLink360 boot lock\n");
        fflush(f);
        fclose(f);
        return true;
    }
    return false;
}

void RemoveBootLock(const char* appsDir) {
    if (!appsDir || appsDir[0] == '\0') return;
    char lockPath[260];
    _snprintf(lockPath, sizeof(lockPath), "%s\\boot.lock", appsDir);
    remove(lockPath);
}

bool ParseBtMacString(const char* macStr, u8 outBdAddr[6]) {
    if (!macStr || !outBdAddr) return false;
    u8 msb[6];
    for (int i = 0; i < 6; ++i) {
        int off = i * 3;
        int hi = HexCharToNibble(macStr[off]);
        int lo = HexCharToNibble(macStr[off + 1]);
        if (hi < 0 || lo < 0) return false;
        if (i < 5 && macStr[off + 2] != ':') return false;
        msb[i] = static_cast<u8>((hi << 4) | lo);
    }
    if (macStr[17] != '\0') return false;
    bool nonZero = false;
    for (int i = 0; i < 6; ++i) {
        if (msb[i] != 0) nonZero = true;
        outBdAddr[5 - i] = msb[i];
    }
    return nonZero;
}

u8 ClassifyBtDeviceKind(u32 classOfDevice) {
    if (classOfDevice == 0u) return BT_KIND_UNKNOWN;
    const u32 major = (classOfDevice >> 8) & 0x1Fu;
    if (major == 0x04u) return BT_KIND_AUDIO; // Audio/Video
    if (major == 0x05u) {
        // Peripheral: el minor distingue teclado/raton/mando.
        const u32 minor = (classOfDevice >> 2) & 0x3Fu;
        if (minor == 0x10u || minor == 0x30u) return BT_KIND_KEYBOARD;
        if (minor == 0x20u || minor == 0x28u) return BT_KIND_MOUSE;
        return BT_KIND_GAMEPAD;
    }
    if (major == 0x01u || major == 0x02u) return BT_KIND_GAMEPAD; // computer/phone? periferico
    return BT_KIND_UNKNOWN;
}

const char* BtDeviceKindName(u8 kind) {
    switch (kind) {
        case BT_KIND_AUDIO:    return "Audio";
        case BT_KIND_GAMEPAD:  return "Mando";
        case BT_KIND_KEYBOARD: return "Teclado";
        case BT_KIND_MOUSE:    return "Raton";
        default:               return "BT";
    }
}

bool LoadAnyLinkConfig(const char* appsDir, AnyLinkConfig& outConfig) {
    SetDefaultConfig(outConfig);
    if (!appsDir || appsDir[0] == '\0') {
        return false;
    }

    char path[260];
    _snprintf(path, sizeof(path), "%s\\config.ini", appsDir);

    FILE* f = fopen(path, "r");
    if (!f) {
        LogInfo("No existe %s aún; creando configuración por defecto.", path);
        SaveAnyLinkConfig(appsDir, outConfig);
        return false;
    }

    char line[256];
    int parsedCount = 0;
    bool seenHidDefaultsV2 = false;
    bool seenLangDefaultsV11 = false;
    bool seenUsbAudioDefaultV2 = false;
    while (fgets(line, sizeof(line), f)) {
        TrimIniValue(line);
        int val = 0;
        char strVal[32] = {0};
        if (sscanf(line, "audio_volume=%d", &val) == 1) {
            outConfig.audioVolume = static_cast<u8>(val < 0 ? 0 : (val > 100 ? 100 : val));
        } else if (sscanf(line, "audio_muted=%d", &val) == 1) {
            outConfig.audioMuted = (val != 0);
        } else if (sscanf(line, "mic_volume=%d", &val) == 1) {
            outConfig.micVolume = static_cast<u8>(val < 0 ? 0 : (val > 100 ? 100 : val));
        } else if (sscanf(line, "mic_enabled=%d", &val) == 1) {
            outConfig.micEnabled = (val != 0);
        } else if (sscanf(line, "mic_muted=%d", &val) == 1) {
            outConfig.micMuted = (val != 0);
        } else if (sscanf(line, "audio_profile_mode=%d", &val) == 1) {
            outConfig.audioProfileMode = (val == 1) ? 1u : 0u;
        } else if (sscanf(line, "audio_quality=%d", &val) == 1) {
            outConfig.audioQuality = (val == 1) ? 1u : 0u;
        } else if (sscanf(line, "audio_low_latency=%d", &val) == 1) {
            outConfig.audioLowLatency = (val == 1) ? 1u : 0u;
        } else if (sscanf(line, "audio_output_mode=%d", &val) == 1) {
            outConfig.audioOutputMode = (val >= 0 && val <= 3) ? static_cast<u8>(val) : 0u;
        } else if (sscanf(line, "usb_volume=%d", &val) == 1) {
            outConfig.usbVolume = static_cast<u8>(val < 0 ? 0 : (val > 100 ? 100 : val));
        } else if (sscanf(line, "usb_muted=%d", &val) == 1) {
            outConfig.usbMuted = (val != 0);
        } else if (sscanf(line, "usb_audio_enabled=%d", &val) == 1) {
            outConfig.usbAudioEnabled = (val != 0);
        } else if (sscanf(line, "usb_channel_mode=%d", &val) == 1) {
            outConfig.usbChannelMode = (val >= 0 && val <= 5) ? static_cast<u8>(val) : 0u;
        } else if (sscanf(line, "auto_reconnect=%d", &val) == 1) {
            outConfig.autoReconnect = (val != 0);
        } else if (sscanf(line, "bt_boot_guard=%d", &val) == 1) {
            outConfig.btBootGuard = (val != 0);
        } else if (sscanf(line, "bt_boot_guard_sec=%d", &val) == 1) {
            outConfig.btBootGuardSec = static_cast<u8>(val < 8 ? 8 : (val > 60 ? 60 : val));
        } else if (sscanf(line, "bt_ohci_rescan=%d", &val) == 1) {
            outConfig.btOhciRescan = (val != 0);
        } else if (sscanf(line, "bt_last_ctrl=%d", &val) == 1) {
            outConfig.btLastCtrl = (val >= 0 && val <= 3) ? static_cast<u8>(val) : 0xFF;
        } else if (sscanf(line, "bt_last_port=%d", &val) == 1) {
            outConfig.btLastPort = (val >= 0 && val <= 15) ? static_cast<u8>(val) : 0xFF;
        } else if (sscanf(line, "bt_audio_enabled=%d", &val) == 1) {
            outConfig.btAudioEnabled = (val != 0);
        } else if (sscanf(line, "bt_ble_enabled=%d", &val) == 1) {
            outConfig.btBleEnabled = (val != 0);
        } else if (sscanf(line, "hid_enabled=%d", &val) == 1) {
            outConfig.hidEnabled = (val != 0);
        } else if (sscanf(line, "hid_generic=%d", &val) == 1) {
            outConfig.hidGeneric = (val != 0);
        } else if (sscanf(line, "hid_keyboard_mouse=%d", &val) == 1) {
            outConfig.hidKeyboardMouse = (val != 0);
        } else if (sscanf(line, "hid_inject=%d", &val) == 1) {
            outConfig.hidInject = (val != 0);
        } else if (sscanf(line, "xinput_safe_hooks=%d", &val) == 1) {
            outConfig.xinputSafeHooks = (val != 0);
        } else if (sscanf(line, "xinput_kernel_hooks=%d", &val) == 1) {
            outConfig.xinputKernelHooks = (val != 0);
        } else if (sscanf(line, "safe_mode=%d", &val) == 1) {
            outConfig.safeMode = (val != 0);
        } else if (sscanf(line, "hid_defaults_v2=%d", &val) == 1) {
            seenHidDefaultsV2 = (val != 0);
        } else if (sscanf(line, "lang_defaults_v11=%d", &val) == 1) {
            seenLangDefaultsV11 = (val != 0);
        } else if (sscanf(line, "usb_audio_default_v2=%d", &val) == 1) {
            seenUsbAudioDefaultV2 = (val != 0);
        } else if (sscanf(line, "overlay_enabled=%d", &val) == 1) {
            outConfig.overlayEnabled = (val != 0);
        } else if (sscanf(line, "language=%d", &val) == 1) {
            outConfig.language = (val >= 0 && val <= 4) ? static_cast<u8>(val) : 0u;
        } else if (sscanf(line, "theme=%d", &val) == 1) {
            outConfig.uiTheme = (val >= 0 && val <= 4) ? static_cast<u8>(val) : 0u;
        } else if (sscanf(line, "manager_advanced=%d", &val) == 1) {
            outConfig.managerAdvanced = (val != 0);
        } else if (sscanf(line, "last_device=%17s", strVal) == 1) {
            _snprintf(outConfig.lastDeviceAddress, sizeof(outConfig.lastDeviceAddress), "%s", strVal);
            outConfig.lastDeviceAddress[sizeof(outConfig.lastDeviceAddress) - 1] = '\0';
        } else if (sscanf(line, "saved_count=%d", &val) == 1) {
            parsedCount = (val < 0) ? 0 : ((val > kMaxSavedBtDevices) ? kMaxSavedBtDevices : val);
        } else if (strncmp(line, "saved_", 6) == 0) {
            const char* p = line + 6;
            int idx = 0;
            int digits = 0;
            while (*p >= '0' && *p <= '9' && digits < 2) {
                idx = idx * 10 + (*p - '0');
                ++p;
                ++digits;
            }
            if (digits > 0 && *p == '_' && idx >= 0 && idx < kMaxSavedBtDevices) {
                const char* rest = p + 1;
                if (strncmp(rest, "mac=", 4) == 0) {
                    _snprintf(outConfig.savedDevices[idx].macStr,
                              sizeof(outConfig.savedDevices[idx].macStr), "%s", rest + 4);
                    outConfig.savedDevices[idx].macStr[sizeof(outConfig.savedDevices[idx].macStr) - 1] = '\0';
                } else if (strncmp(rest, "name=", 5) == 0) {
                    _snprintf(outConfig.savedDevices[idx].name,
                              sizeof(outConfig.savedDevices[idx].name), "%s", rest + 5);
                    outConfig.savedDevices[idx].name[sizeof(outConfig.savedDevices[idx].name) - 1] = '\0';
                } else if (strncmp(rest, "cod=", 4) == 0) {
                    unsigned int codVal = 0;
                    if (sscanf(rest + 4, "%x", &codVal) == 1) {
                        outConfig.savedDevices[idx].classOfDevice = static_cast<u32>(codVal);
                    }
                } else if (strncmp(rest, "key=", 4) == 0) {
                    if (ParseHexKey32(rest + 4, outConfig.savedDevices[idx].linkKey)) {
                        outConfig.savedDevices[idx].hasLinkKey = true;
                    }
                } else if (strncmp(rest, "kind=", 5) == 0) {
                    int k = 0;
                    if (sscanf(rest + 5, "%d", &k) == 1 && k >= 0 && k <= 4) {
                        outConfig.savedDevices[idx].kind = static_cast<u8>(k);
                    }
                }
            }
        }
    }

    fclose(f);

    // Compactar entradas válidas
    int validCount = 0;
    int scanLimit = (parsedCount > 0) ? parsedCount : kMaxSavedBtDevices;
    for (int i = 0; i < scanLimit; ++i) {
        u8 tmpMac[6];
        if (ParseBtMacString(outConfig.savedDevices[i].macStr, tmpMac)) {
            if (outConfig.savedDevices[i].name[0] == '\0') {
                _snprintf(outConfig.savedDevices[i].name, sizeof(outConfig.savedDevices[i].name),
                          "%s", outConfig.savedDevices[i].macStr);
            }
            if (validCount != i) {
                outConfig.savedDevices[validCount] = outConfig.savedDevices[i];
            }
            ++validCount;
        }
    }
    outConfig.savedDeviceCount = validCount;

    // Compatibilidad hacia atrás con config.ini previo que solo guardaba last_device
    if (outConfig.savedDeviceCount == 0 && outConfig.lastDeviceAddress[0] != '\0') {
        u8 tmpMac[6];
        if (ParseBtMacString(outConfig.lastDeviceAddress, tmpMac)) {
            memset(&outConfig.savedDevices[0], 0, sizeof(outConfig.savedDevices[0]));
            _snprintf(outConfig.savedDevices[0].macStr, sizeof(outConfig.savedDevices[0].macStr),
                      "%s", outConfig.lastDeviceAddress);
            _snprintf(outConfig.savedDevices[0].name, sizeof(outConfig.savedDevices[0].name),
                      "%s", outConfig.lastDeviceAddress);
            outConfig.savedDevices[0].classOfDevice = 0x240404u;
            outConfig.savedDevices[0].hasLinkKey = false;
            outConfig.savedDeviceCount = 1;
        }
    }

    bool needSaveAfterMigration = false;

    // Migracion unica: los config.ini antiguos traian hid_enabled=0/hid_inject=0
    // y por eso los mandos se detectaban pero no se reclamaban. Se activan una
    // vez; el usuario puede volver a apagarlos y la marca evita re-activarlos.
    if (!seenHidDefaultsV2) {
        outConfig.hidEnabled = true;
        outConfig.hidInject = true;
        needSaveAfterMigration = true;
        LogInfo("[CFG] Migracion HID: captura USB e inyeccion XInput activadas por defecto.");
    }

    // v1.1: marca de migracion de idioma. El idioma por defecto ya es English
    // (SetDefaultConfig), asi que NO se debe pisar una eleccion real del usuario
    // (language=1..4) que exista en un config.ini previo. Solo se escribe la
    // marca una vez para no reintentar; se respeta el idioma guardado.
    if (!seenLangDefaultsV11) {
        needSaveAfterMigration = true;
        LogInfo("[CFG] Migracion v1.1: marca lang_defaults_v11 fijada (idioma del usuario respetado).");
    }

    // v1.1.1: el audio USB estaba desactivado por un valor por defecto obsoleto.
    // Se activa una vez; despues el usuario puede apagarlo y se respeta.
    if (!seenUsbAudioDefaultV2) {
        outConfig.usbAudioEnabled = true;
        needSaveAfterMigration = true;
        LogInfo("[CFG] Migracion USB-AUDIO: ruta UAC activada por defecto.");
    }

    if (needSaveAfterMigration) {
        SaveAnyLinkConfig(appsDir, outConfig);
    }

    LogInfo("Configuración cargada desde %s.", path);
    return true;
}

bool SaveAnyLinkConfig(const char* appsDir, const AnyLinkConfig& config) {
    if (!appsDir || appsDir[0] == '\0') {
        return false;
    }

    char path[260];
    _snprintf(path, sizeof(path), "%s\\config.ini", appsDir);

    FILE* f = fopen(path, "w");
    if (!f) {
        LogError("No se pudo guardar la configuración en %s.", path);
        return false;
    }

    fprintf(f, "[AnyLink360]\n");
    fprintf(f, "audio_volume=%u\n", static_cast<unsigned>(config.audioVolume));
    fprintf(f, "audio_muted=%d\n", config.audioMuted ? 1 : 0);
    fprintf(f, "mic_volume=%u\n", static_cast<unsigned>(config.micVolume));
    fprintf(f, "mic_enabled=%d\n", config.micEnabled ? 1 : 0);
    fprintf(f, "mic_muted=%d\n", config.micMuted ? 1 : 0);
    fprintf(f, "audio_profile_mode=%u\n", static_cast<unsigned>(config.audioProfileMode));
    fprintf(f, "audio_quality=%u\n", static_cast<unsigned>(config.audioQuality));
    fprintf(f, "audio_low_latency=%u\n", static_cast<unsigned>(config.audioLowLatency));
    fprintf(f, "audio_output_mode=%u\n", static_cast<unsigned>(config.audioOutputMode));
    fprintf(f, "usb_volume=%u\n", static_cast<unsigned>(config.usbVolume));
    fprintf(f, "usb_muted=%d\n", config.usbMuted ? 1 : 0);
    fprintf(f, "usb_audio_enabled=%d\n", config.usbAudioEnabled ? 1 : 0);
    fprintf(f, "usb_audio_default_v2=1\n");
    fprintf(f, "usb_channel_mode=%u\n", static_cast<unsigned>(config.usbChannelMode));
    fprintf(f, "auto_reconnect=%d\n", config.autoReconnect ? 1 : 0);
    fprintf(f, "bt_boot_guard=%d\n", config.btBootGuard ? 1 : 0);
    fprintf(f, "bt_boot_guard_sec=%u\n", static_cast<unsigned>(config.btBootGuardSec));
    fprintf(f, "bt_ohci_rescan=%d\n", config.btOhciRescan ? 1 : 0);
    fprintf(f, "bt_last_ctrl=%u\n", static_cast<unsigned>(config.btLastCtrl));
    fprintf(f, "bt_last_port=%u\n", static_cast<unsigned>(config.btLastPort));
    fprintf(f, "bt_audio_enabled=%d\n", config.btAudioEnabled ? 1 : 0);
    fprintf(f, "bt_ble_enabled=%d\n", config.btBleEnabled ? 1 : 0);
    fprintf(f, "hid_enabled=%d\n", config.hidEnabled ? 1 : 0);
    fprintf(f, "hid_generic=%d\n", config.hidGeneric ? 1 : 0);
    fprintf(f, "hid_keyboard_mouse=%d\n", config.hidKeyboardMouse ? 1 : 0);
    fprintf(f, "hid_inject=%d\n", config.hidInject ? 1 : 0);
    fprintf(f, "xinput_safe_hooks=%d\n", config.xinputSafeHooks ? 1 : 0);
    fprintf(f, "xinput_kernel_hooks=%d\n", config.xinputKernelHooks ? 1 : 0);
    fprintf(f, "safe_mode=%d\n", config.safeMode ? 1 : 0);
    fprintf(f, "hid_defaults_v2=1\n");
    fprintf(f, "overlay_enabled=%d\n", config.overlayEnabled ? 1 : 0);
    fprintf(f, "language=%u\n", static_cast<unsigned>(config.language));
    fprintf(f, "lang_defaults_v11=1\n");
    fprintf(f, "theme=%u\n", static_cast<unsigned>(config.uiTheme));
    fprintf(f, "manager_advanced=%d\n", config.managerAdvanced ? 1 : 0);
    fprintf(f, "last_device=%s\n", config.lastDeviceAddress);

    int saveCount = (config.savedDeviceCount < 0) ? 0 :
                    ((config.savedDeviceCount > kMaxSavedBtDevices) ? kMaxSavedBtDevices : config.savedDeviceCount);
    fprintf(f, "saved_count=%d\n", saveCount);
    for (int i = 0; i < saveCount; ++i) {
        fprintf(f, "saved_%d_mac=%s\n", i, config.savedDevices[i].macStr);
        fprintf(f, "saved_%d_name=%s\n", i, config.savedDevices[i].name);
        fprintf(f, "saved_%d_cod=0x%06X\n", i, static_cast<unsigned>(config.savedDevices[i].classOfDevice));
        fprintf(f, "saved_%d_kind=%u\n", i, static_cast<unsigned>(config.savedDevices[i].kind));
        if (config.savedDevices[i].hasLinkKey) {
            char keyHex[33];
            for (int k = 0; k < 16; ++k) {
                _snprintf(&keyHex[k * 2], 3, "%02X", static_cast<unsigned>(config.savedDevices[i].linkKey[k]));
            }
            keyHex[32] = '\0';
            fprintf(f, "saved_%d_key=%s\n", i, keyHex);
        }
    }

    fflush(f);
    fclose(f);

    LogInfo("Configuración guardada en %s.", path);
    return true;
}

void ResetDefaultConfig(AnyLinkConfig& outConfig) {
    SetDefaultConfig(outConfig);
}
