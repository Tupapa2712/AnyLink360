// SPDX-License-Identifier: GPL-3.0-or-later
#include "config_store.h"
#include "boot_profile.h"
#include "mem_guard.h"
#include "config_merge.h"
#include "file_txn.h"
#include "lang_setting.h"
#include "logger.h"
#include "sys_mem.h"

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>
#include <stdarg.h>

#ifndef ANYLINK_INCLUDE_USBDSEC
#define ANYLINK_INCLUDE_USBDSEC 1
#endif

#ifdef _XBOX
#include <xtl.h>
#else
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#ifdef _XBOX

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
    HRESULT __stdcall ObDeleteSymbolicLink(PANSI_STRING_MIN SymbolicLinkName);
    BOOLEAN __stdcall MmIsAddressValid(PVOID VirtualAddress);

    typedef struct _ANSI_STRING_CFG {
        USHORT Length;
        USHORT MaximumLength;
        PCHAR  Buffer;
    } ANSI_STRING_CFG, *PANSI_STRING_CFG;

    typedef struct _OBJECT_ATTRIBUTES_CFG {
        HANDLE RootDirectory;
        PANSI_STRING_CFG ObjectName;
        ULONG Attributes;
    } OBJECT_ATTRIBUTES_CFG, *POBJECT_ATTRIBUTES_CFG;

    typedef struct _IO_STATUS_BLOCK_CFG {
        union {
            LONG Status;
            PVOID Pointer;
        };
        ULONG_PTR Information;
    } IO_STATUS_BLOCK_CFG, *PIO_STATUS_BLOCK_CFG;

    LONG __stdcall NtCreateFile(
        PHANDLE FileHandle,
        ACCESS_MASK DesiredAccess,
        POBJECT_ATTRIBUTES_CFG ObjectAttributes,
        PIO_STATUS_BLOCK_CFG IoStatusBlock,
        PLARGE_INTEGER AllocationSize,
        ULONG FileAttributes,
        ULONG ShareAccess,
        ULONG CreateDisposition,
        ULONG CreateOptions);
    LONG __stdcall NtReadFile(
        HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
        PIO_STATUS_BLOCK_CFG IoStatusBlock, PVOID Buffer, ULONG Length,
        PLARGE_INTEGER ByteOffset);
    LONG __stdcall NtWriteFile(
        HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
        PIO_STATUS_BLOCK_CFG IoStatusBlock, PVOID Buffer, ULONG Length,
        PLARGE_INTEGER ByteOffset);
    LONG __stdcall NtClose(HANDLE Handle);
}
#endif

namespace {

struct StorageCandidate {
    const char* driveName;  // ej. "Hdd:"
    const char* devicePath; // ej. "\\Device\\Harddisk0\\Partition1"
};

// Orden estricto sin tocar nunca \Device\Flash (NAND)
const StorageCandidate kStorageCandidates[] = {
    { "Hdd1:",  "\\Device\\Harddisk0\\Partition1" },
    { "Hdd:",   "\\Device\\Harddisk0\\Partition1" },
    { "Usb0:",  "\\Device\\Mass0" },
    { "Usb1:",  "\\Device\\Mass1" },
    { "Usb2:",  "\\Device\\Mass2" },
    { "Usb3:",  "\\Device\\Mass3" },
    { "IntMu:", "\\Device\\BuiltInMuSfc" },
    { "IntMu:", "\\Device\\BuiltInMuMmcStorage" }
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
    cfg.btHciCmdTimeoutMs = 0;
    // Audio BT (A2DP) activado por defecto (prueba en XeUnshackle/ABadAvatar).
    cfg.btAudioEnabled = true;
    cfg.ds4AudioEnabled = false; // experimental: audio jack DS4/DualSense por USB
    cfg.btOhciRescan = false; // seguridad: no resetear puertos OHCI ajenos
    cfg.wifiEnabled = false;  // Wi-Fi USB: apagado por defecto
    cfg.usbTether = false;
    memset(cfg.wifiCountry, 0, sizeof(cfg.wifiCountry));
    cfg.netPrefer = 0u;
    cfg.netLoopback = false;
    cfg.usbModeSwitch = 1u;
    cfg.safeBoot = 1u;
    cfg.btLastCtrl = 0xFF;
    cfg.btLastPort = 0xFF;
    // BLE/HOGP activo por defecto: los mandos Xbox Series/One S y muchos
    // mandos modernos solo se anuncian por LE. El driver ya comprueba que el
    // adaptador soporte LE y lo desactiva solo si no es utilizable.
    cfg.usbEthEnabled = false; // USB Ethernet (17559) apagado por defecto
    cfg.btBleEnabled = true;
    cfg.bleKeepalive = true;
    cfg.btWorkerEvent = false; // opt-in
    cfg.a2dpAdaptiveBitpool = false;
    cfg.hidSwitchMinimalInit = false; // opt-in (#55)
    cfg.usbdCfgLenPatch = false;      // opt-in (#53)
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
    cfg.cloudGamingMode = false; // modo cloud gaming desactivado por defecto
    cfg.cloudOnce = false;
    cfg.cloudTest = 0;
    cfg.cloudExit = CloudExitFix_Defaults();
    cfg.guideQuickPanel = true;   // mini-panel rapido en el menu Guia
    cfg.language = 0;             // 0 EN por defecto
    cfg.uiTheme = 0;              // verde por defecto
    cfg.managerUpdateCheck = true;
    cfg.managerAdvanced = false;  // interfaz simple por defecto
    cfg.profiles = true;
    cfg.profileNotice = false;
    cfg.rebootClose = true;
    cfg.vibrationScale = 100;     // vibracion al 100 %
    cfg.impulseTriggers = true;   // gatillos de impulso activados (Xbox One/Series)
    Guitar_Defaults(&cfg.guitar);
    cfg.diagVerbose = false;      // diagnostico verboso apagado por defecto (diag_verbose=0)
    cfg.memGuardKb = static_cast<u16>(kMemGuardDefaultKb);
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

#ifdef _XBOX
// ---------------------------------------------------------------------------
// Config por ruta NT nativa. En algunas consolas (Corona 4GB/ABadAvatar) las
// letras Hdd1:/Usb0: no existen durante los primeros segundos y ResolveAppsConfigDir
// falla; el logger ya escribe por \Device\... y funciona. Usamos el mismo camino
// para config.ini, de forma que los ajustes y las Link Keys se conserven aunque
// la unidad no tenga letra todavia.
// ---------------------------------------------------------------------------
static const int kConfigMaxText = 16384;
static char g_cfgNtUsedDir[260] = "";

static void EnsureNtDirConfig(const char* ntDirPath) {
    if (!ntDirPath || ntDirPath[0] == '\0') return;
    __try {
        char buf[260];
        _snprintf(buf, sizeof(buf) - 1, "%s", ntDirPath);
        buf[sizeof(buf) - 1] = '\0';
        ANSI_STRING_CFG objName = { static_cast<USHORT>(strlen(buf)),
                                    static_cast<USHORT>(strlen(buf) + 1u), buf };
        OBJECT_ATTRIBUTES_CFG objAttr = { NULL, &objName, 0x40u };
        IO_STATUS_BLOCK_CFG ios;
        memset(&ios, 0, sizeof(ios));
        HANDLE hDir = NULL;
        // FILE_OPEN_IF = 3, FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT = 0x21
        LONG st = NtCreateFile(&hDir, 0x00100001u, &objAttr, &ios, NULL,
                               FILE_ATTRIBUTE_DIRECTORY, 3u, 3u, 0x21u);
        if (st == 0 && hDir != NULL) NtClose(hDir);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

static bool MapAppsDirToNt(const char* appsDir, char* out, int outSize, bool useMmcForIntMu = false) {
    if (!appsDir || appsDir[0] == '\0' || !out || outSize <= 0) return false;
    const char* dev = NULL;
    const char* rest = NULL;
    if (_strnicmp(appsDir, "\\\\Device\\\\", 9) == 0 ||
        _strnicmp(appsDir, "\\Device\\", 8) == 0) {
        _snprintf(out, outSize, "%s", appsDir);
        out[outSize - 1] = '\0';
        return true;
    }
    if (_strnicmp(appsDir, "Hdd1:", 5) == 0) { dev = "\\Device\\Harddisk0\\Partition1"; rest = appsDir + 5; }
    else if (_strnicmp(appsDir, "Hdd:", 4) == 0) { dev = "\\Device\\Harddisk0\\Partition1"; rest = appsDir + 4; }
    else if (_strnicmp(appsDir, "Usb0:", 5) == 0) { dev = "\\Device\\Mass0"; rest = appsDir + 5; }
    else if (_strnicmp(appsDir, "Usb1:", 5) == 0) { dev = "\\Device\\Mass1"; rest = appsDir + 5; }
    else if (_strnicmp(appsDir, "Usb2:", 5) == 0) { dev = "\\Device\\Mass2"; rest = appsDir + 5; }
    else if (_strnicmp(appsDir, "Usb3:", 5) == 0) { dev = "\\Device\\Mass3"; rest = appsDir + 5; }
    else if (_strnicmp(appsDir, "Usb:", 4) == 0)  { dev = "\\Device\\Mass0"; rest = appsDir + 4; }
    else if (_strnicmp(appsDir, "IntMu:", 6) == 0) {
        dev = useMmcForIntMu ? "\\Device\\BuiltInMuMmcStorage" : "\\Device\\BuiltInMuSfc";
        rest = appsDir + 6;
    }
    else return false;
    while (rest && (*rest == '\\' || *rest == '/')) ++rest;
    if (rest && rest[0] == '\0') rest = "Apps\\AnyLink 360";
    _snprintf(out, outSize, "%s\\%s", dev, rest);
    out[outSize - 1] = '\0';
    for (int i = 0; out[i] != '\0'; ++i) {
        if (out[i] == '/') out[i] = '\\';
    }
    return true;
}

static int BuildConfigNtCandidates(const char* appsDir, char dirs[][260], int maxDirs) {
    int n = 0;
    char mapped[260];
    if (MapAppsDirToNt(appsDir, mapped, sizeof(mapped), false) && n < maxDirs) {
        _snprintf(dirs[n], 260, "%s", mapped);
        dirs[n][259] = '\0';
        ++n;
    }
    if (appsDir && _strnicmp(appsDir, "IntMu:", 6) == 0 &&
        MapAppsDirToNt(appsDir, mapped, sizeof(mapped), true) && n < maxDirs) {
        _snprintf(dirs[n], 260, "%s", mapped);
        dirs[n][259] = '\0';
        ++n;
    }
    if ((!appsDir || appsDir[0] == '\0') && g_cfgNtUsedDir[0] != '\0' && n < maxDirs) {
        _snprintf(dirs[n], 260, "%s", g_cfgNtUsedDir);
        dirs[n][259] = '\0';
        ++n;
    }
    const int count = static_cast<int>(sizeof(kStorageCandidates) / sizeof(kStorageCandidates[0]));
    for (int i = 0; i < count && n < maxDirs; ++i) {
        char dir[260];
        _snprintf(dir, sizeof(dir), "%s\\Apps\\AnyLink 360", kStorageCandidates[i].devicePath);
        dir[sizeof(dir) - 1] = '\0';
        bool dup = false;
        for (int j = 0; j < n; ++j) {
            if (strcmp(dirs[j], dir) == 0) { dup = true; break; }
        }
        if (!dup) {
            _snprintf(dirs[n], 260, "%s", dir);
            dirs[n][259] = '\0';
            ++n;
        }
    }
    return n;
}

static bool TryReadConfigNt(const char* appsDir, char* outBuf, int cap, int* outLen,
                            char* outUsedDir, int outUsedSize) {
    if (!outBuf || cap <= 1) return false;
    char dirs[14][260];
    const int n = BuildConfigNtCandidates(appsDir, dirs, 14);
    for (int i = 0; i < n * 2; ++i) {
        const bool pending = (i % 2) == 0;
        char path[260];
        _snprintf(path, sizeof(path), pending ? "%s\\config.ini.new" : "%s\\config.ini", dirs[i / 2]);
        path[sizeof(path) - 1] = '\0';
        __try {
            ANSI_STRING_CFG objName = { static_cast<USHORT>(strlen(path)),
                                        static_cast<USHORT>(strlen(path) + 1u), path };
            OBJECT_ATTRIBUTES_CFG objAttr = { NULL, &objName, 0x40u };
            IO_STATUS_BLOCK_CFG ios;
            memset(&ios, 0, sizeof(ios));
            HANDLE hFile = NULL;
            // FILE_READ_DATA | SYNCHRONIZE, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT
            LONG st = NtCreateFile(&hFile, 0x00100001u, &objAttr, &ios, NULL,
                                   FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   1u, 0x20u);
            if (st == 0 && hFile != NULL) {
                LARGE_INTEGER off;
                off.HighPart = 0;
                off.LowPart = 0;
                memset(&ios, 0, sizeof(ios));
                LONG rst = NtReadFile(hFile, NULL, NULL, NULL, &ios, outBuf,
                                      static_cast<ULONG>(cap - 1), &off);
                // STATUS_END_OF_FILE = 0xC0000011; un archivo vacio es valido.
                if (rst == 0 || rst == static_cast<LONG>(0xC0000011)) {
                    int len = (rst == 0) ? static_cast<int>(ios.Information) : 0;
                    if (len < 0) len = 0;
                    if (len >= cap) len = cap - 1;
                    outBuf[len] = '\0';
                    if (pending && !ConfigMerge_IsComplete(outBuf)) {
                        NtClose(hFile);
                        continue;
                    }
                    if (outLen) *outLen = len;
                    if (outUsedDir && outUsedSize > 0) {
                        _snprintf(outUsedDir, outUsedSize, "%s", dirs[i / 2]);
                        outUsedDir[outUsedSize - 1] = '\0';
                    }
                    _snprintf(g_cfgNtUsedDir, sizeof(g_cfgNtUsedDir), "%s", dirs[i / 2]);
                    g_cfgNtUsedDir[sizeof(g_cfgNtUsedDir) - 1] = '\0';
                    NtClose(hFile);
                    return true;
                }
                NtClose(hFile);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}

// Escribe un archivo completo por ruta NT (len 0 = vaciarlo).
static bool WriteNtFile(const char* path, const char* data, int len) {
    __try {
        ANSI_STRING_CFG objName = { static_cast<USHORT>(strlen(path)),
                                    static_cast<USHORT>(strlen(path) + 1u),
                                    const_cast<char*>(path) };
        OBJECT_ATTRIBUTES_CFG objAttr = { NULL, &objName, 0x40u };
        IO_STATUS_BLOCK_CFG ios;
        memset(&ios, 0, sizeof(ios));
        HANDLE hFile = NULL;
        // FILE_WRITE_DATA | SYNCHRONIZE, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT
        LONG st = NtCreateFile(&hFile, 0x00100002u, &objAttr, &ios, NULL,
                               FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               5u, 0x20u);
        if (st != 0 || hFile == NULL) return false;
        LONG wst = 0;
        bool full = true;
        if (len > 0) {
            LARGE_INTEGER off;
            off.HighPart = 0;
            off.LowPart = 0;
            memset(&ios, 0, sizeof(ios));
            wst = NtWriteFile(hFile, NULL, NULL, NULL, &ios,
                              const_cast<char*>(data), static_cast<ULONG>(len), &off);
            full = static_cast<int>(ios.Information) == len;
        }
        NtClose(hFile);
        return wst == 0 && full;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Sin renombrado por ruta NT: primero config.ini.new completo, luego
// config.ini y por ultimo se vacia el .new (un .new completo manda al leer).
static bool TryWriteConfigNt(const char* appsDir, const char* data, int len) {
    if (!data || len <= 0) return false;
    char dirs[14][260];
    const int n = BuildConfigNtCandidates(appsDir, dirs, 14);
    for (int i = 0; i < n; ++i) {
        char parent[260];
        _snprintf(parent, sizeof(parent), "%s", dirs[i]);
        parent[sizeof(parent) - 1] = '\0';
        char* last = NULL;
        for (char* p = parent; *p; ++p) if (*p == '\\') last = p;
        if (last) *last = '\0';
        if (parent[0]) EnsureNtDirConfig(parent);
        EnsureNtDirConfig(dirs[i]);
        char path[260];
        char pending[260];
        _snprintf(path, sizeof(path), "%s\\config.ini", dirs[i]);
        path[sizeof(path) - 1] = '\0';
        _snprintf(pending, sizeof(pending), "%s\\config.ini.new", dirs[i]);
        pending[sizeof(pending) - 1] = '\0';
        if (!WriteNtFile(pending, data, len)) continue;
        if (!WriteNtFile(path, data, len)) return false;
        WriteNtFile(pending, data, 0);
        return true;
    }
    return false;
}
#endif

bool EnsureSymbolicLinkMounted(const char* driveName, const char* devicePath) {
#ifdef _XBOX
    char rootTest[32];
    char appsTest[48];
    _snprintf(rootTest, sizeof(rootTest), "%s\\", driveName);
    _snprintf(appsTest, sizeof(appsTest), "%s\\Apps", driveName);
    DWORD attrs = GetFileAttributesA(rootTest);
    if (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return true; // Ya estÃƒÂ¡ montado
    }
    attrs = GetFileAttributesA(appsTest);
    if (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return true;
    }

    char linkBuf[32];
    char sysLinkBuf[40];
    char devBuf[64];
    _snprintf(linkBuf, sizeof(linkBuf), "\\??\\%s", driveName);
    _snprintf(sysLinkBuf, sizeof(sysLinkBuf), "\\System??\\%s", driveName);
    _snprintf(devBuf, sizeof(devBuf), "%s", devicePath);

    ANSI_STRING_MIN linkStr = { (USHORT)strlen(linkBuf), (USHORT)(strlen(linkBuf) + 1), linkBuf };
    ANSI_STRING_MIN sysLinkStr = { (USHORT)strlen(sysLinkBuf), (USHORT)(strlen(sysLinkBuf) + 1), sysLinkBuf };
    ANSI_STRING_MIN devStr  = { (USHORT)strlen(devBuf),  (USHORT)(strlen(devBuf) + 1),  devBuf };
    // Los plugins/hilos de sistema resuelven letras via \System??\; los titulos
    // usan \??\. Crear ambos maximiza compatibilidad (RGH/XeUnshackle).
    ObCreateSymbolicLink(&sysLinkStr, &devStr);
    ObCreateSymbolicLink(&linkStr, &devStr);

    attrs = GetFileAttributesA(rootTest);
    if (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return true;
    }
    // Si existia un symlink obsoleto o roto en boot temprano, recrearlo una vez.
    ObDeleteSymbolicLink(&sysLinkStr);
    ObDeleteSymbolicLink(&linkStr);
    ObCreateSymbolicLink(&sysLinkStr, &devStr);
    ObCreateSymbolicLink(&linkStr, &devStr);

    attrs = GetFileAttributesA(rootTest);
    if (attrs != 0xFFFFFFFF && (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        return true;
    }
    if (CreateDirectoryA(appsTest, NULL)) {
        return true;
    }
    attrs = GetFileAttributesA(appsTest);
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
        } else if (wcsstr(wbuf, L"Harddisk0") != NULL || wcsstr(wbuf, L"Hdd1:") != NULL || wcsstr(wbuf, L"Hdd:") != NULL) {
            if (EnsureSymbolicLinkMounted("Hdd1:", "\\Device\\Harddisk0\\Partition1")) {
                _snprintf(outDrive, outDriveSize, "Hdd1:");
                return true;
            }
            if (EnsureSymbolicLinkMounted("Hdd:", "\\Device\\Harddisk0\\Partition1")) {
                _snprintf(outDrive, outDriveSize, "Hdd:");
                return true;
            }
        } else if (wcsstr(wbuf, L"BuiltInMuMmc") != NULL) {
            if (EnsureSymbolicLinkMounted("IntMu:", "\\Device\\BuiltInMuMmcStorage")) {
                _snprintf(outDrive, outDriveSize, "IntMu:");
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

bool ExtractPluginLoadPath(void* pluginModuleHandle, char* outPath, int outPathSize) {
    if (!outPath || outPathSize <= 0) return false;
    outPath[0] = '\0';
#ifdef _XBOX
    if (!pluginModuleHandle || !MmIsAddressValid(pluginModuleHandle)) return false;
    __try {
        PLDR_ENTRY_STORAGE ldr = reinterpret_cast<PLDR_ENTRY_STORAGE>(pluginModuleHandle);
        if (!ldr->FullDllName.Buffer || !MmIsAddressValid(ldr->FullDllName.Buffer)) return false;
        const int chars = static_cast<int>(ldr->FullDllName.Length / sizeof(wchar_t));
        int i = 0;
        for (; i < chars && i < outPathSize - 1; ++i) {
            const wchar_t c = ldr->FullDllName.Buffer[i];
            if (c == L'\0') break;
            outPath[i] = (c < 0x80) ? static_cast<char>(c) : '?';
        }
        outPath[i] = '\0';
        return i > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outPath[0] = '\0';
        return false;
    }
#else
    (void)pluginModuleHandle;
    return false;
#endif
}

bool ResolveAppsConfigDir(void* pluginModuleHandle, char* outDir, int outDirSize) {
    if (!outDir || outDirSize <= 0) {
        return false;
    }

    // 1. Prioridad: unidad desde donde se cargÃƒÂ³ el plugin (ideal para ABadAvatar / XeUnshackle en USB)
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

bool MountStorageDrive(const char* path) {
    const int count = sizeof(kStorageCandidates) / sizeof(kStorageCandidates[0]);
    for (int i = 0; i < count; ++i) {
        const StorageCandidate& c = kStorageCandidates[i];
        if (_strnicmp(path, c.driveName, strlen(c.driveName)) == 0 &&
            EnsureSymbolicLinkMounted(c.driveName, c.devicePath)) return true;
    }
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

struct ConfigParseState {
    int parsedCount;
    bool seenHidDefaultsV2;
    bool seenLangDefaultsV11;
    bool seenUsbAudioDefaultV2;
    bool seenBleDefaultV2;
    bool seenCloudOffV62;
};

static void ApplyConfigLine(char* line, AnyLinkConfig& outConfig, ConfigParseState& st) {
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
    } else if (sscanf(line, "usb_eth_enabled=%d", &val) == 1) {
        outConfig.usbEthEnabled = (val != 0);
    } else if (sscanf(line, "bt_hci_cmd_timeout_ms=%d", &val) == 1) {
        if (val >= 100 && val <= 10000) outConfig.btHciCmdTimeoutMs = static_cast<u16>(val);
        else outConfig.btHciCmdTimeoutMs = 0u;
    } else if (sscanf(line, "bt_audio_enabled=%d", &val) == 1) {
        outConfig.btAudioEnabled = (val != 0);
    } else if (sscanf(line, "ds4_audio_enabled=%d", &val) == 1) {
        outConfig.ds4AudioEnabled = (val != 0);
    } else if (sscanf(line, "bt_ble_enabled=%d", &val) == 1) {
        outConfig.btBleEnabled = (val != 0);
    } else if (sscanf(line, "ble_keepalive=%d", &val) == 1) {
        outConfig.bleKeepalive = (val != 0);
    } else if (sscanf(line, "bt_worker_event=%d", &val) == 1) {
        outConfig.btWorkerEvent = (val == 1);
    } else if (sscanf(line, "hid_switch_minimal_init=%d", &val) == 1) {
        outConfig.hidSwitchMinimalInit = (val == 1);
    } else if (sscanf(line, "usbd_cfglen_patch=%d", &val) == 1) {
        outConfig.usbdCfgLenPatch = (val == 1);
    } else if (sscanf(line, "wifi=%d", &val) == 1) {
        outConfig.wifiEnabled = (val == 1);
    } else if (sscanf(line, "usb_tether=%d", &val) == 1) {
        outConfig.usbTether = (val == 1);
    } else if (sscanf(line, "a2dp_adaptive_bitpool=%d", &val) == 1) {
        outConfig.a2dpAdaptiveBitpool = (val == 1);
    } else if (strncmp(line, "wifi_country=", 13) == 0) {
        // Dos letras; cualquier otra cosa es "auto".
        char cc[3] = { 0, 0, 0 };
        const char* v = line + 13;
        if (isalpha(static_cast<unsigned char>(v[0])) && isalpha(static_cast<unsigned char>(v[1])) &&
            (v[2] == '\0' || isspace(static_cast<unsigned char>(v[2])))) {
            cc[0] = static_cast<char>(toupper(static_cast<unsigned char>(v[0])));
            cc[1] = static_cast<char>(toupper(static_cast<unsigned char>(v[1])));
        }
        memcpy(outConfig.wifiCountry, cc, sizeof(cc));
    } else if (strncmp(line, "net_prefer=", 11) == 0) {
        // Todo lo que no sea "wifi" es "enet".
        const char* v = line + 11;
        outConfig.netPrefer = (strncmp(v, "wifi", 4) == 0 &&
            (v[4] == '\0' || isspace(static_cast<unsigned char>(v[4])))) ? 1u : 0u;
    } else if (sscanf(line, "diag_net_loopback=%d", &val) == 1) {
        outConfig.netLoopback = (val == 1);
    } else if (sscanf(line, "usb_modeswitch=%d", &val) == 1) {
        // Un valor que no se entiende apaga el cambio de modo.
        outConfig.usbModeSwitch = (val == 1 || val == 2) ? static_cast<u8>(val) : 0u;
    } else if (sscanf(line, "safe_boot=%d", &val) == 1) {
        outConfig.safeBoot = (val == 0 || val == 2) ? static_cast<u8>(val) : 1u;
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
    } else if (sscanf(line, "cloud_gaming_mode=%d", &val) == 1) {
        outConfig.cloudGamingMode = (val != 0);
        outConfig.cloudOnce = (val == CLOUD_MODE_ONCE);
    } else if (sscanf(line, "cloud_test=%d", &val) == 1) {
        outConfig.cloudTest = static_cast<u8>(val > 0 && val < CLOUD_TEST_COUNT ? val : 0);
    } else if (sscanf(line, "cloud_exit_safe=%d", &val) == 1) {
        outConfig.cloudExit.safe = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_all=%d", &val) == 1) {
        outConfig.cloudExit.all = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_early_notify=%d", &val) == 1) {
        outConfig.cloudExit.earlyNotify = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_enet_detach=%d", &val) == 1) {
        outConfig.cloudExit.enetDetach = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_enet_sync_detach=%d", &val) == 1) {
        outConfig.cloudExit.enetSyncDetach = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_enet_offline=%d", &val) == 1) {
        outConfig.cloudExit.enetOffline = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_bt_quiesce=%d", &val) == 1) {
        outConfig.cloudExit.btQuiesce = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_usb_quiet=%d", &val) == 1) {
        outConfig.cloudExit.usbQuiet = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_delay_resume=%d", &val) == 1) {
        outConfig.cloudExit.delayResume = (val != 0);
    } else if (sscanf(line, "cloud_exit_fix_hold_ms=%d", &val) == 1) {
        outConfig.cloudExit.holdMs = val > 0 ? static_cast<unsigned int>(val) : kCloudExitHoldDefaultMs;
    } else if (sscanf(line, "hid_defaults_v2=%d", &val) == 1) {
        st.seenHidDefaultsV2 = (val != 0);
    } else if (sscanf(line, "lang_defaults_v11=%d", &val) == 1) {
        st.seenLangDefaultsV11 = (val != 0);
    } else if (sscanf(line, "usb_audio_default_v2=%d", &val) == 1) {
        st.seenUsbAudioDefaultV2 = (val != 0);
    } else if (sscanf(line, "cloud_off_v62=%d", &val) == 1) {
        st.seenCloudOffV62 = (val != 0);
    } else if (sscanf(line, "ble_default_v2=%d", &val) == 1) {
        st.seenBleDefaultV2 = (val != 0);
    } else if (sscanf(line, "guide_quick_panel=%d", &val) == 1) {
        outConfig.guideQuickPanel = (val != 0);
    } else if (sscanf(line, "overlay_enabled=%d", &val) == 1) {
        // compatibilidad con config.ini antiguo: overlay retirado en v5.0 Fase D
    } else if (strncmp(line, "language=", 9) == 0) {
        outConfig.language = static_cast<u8>(LangSetting_OrDefault(line + 9));
    } else if (sscanf(line, "theme=%d", &val) == 1) {
        outConfig.uiTheme = (val >= 0 && val <= 4) ? static_cast<u8>(val) : 0u;
    } else if (sscanf(line, "manager_update_check=%d", &val) == 1) {
        outConfig.managerUpdateCheck = (val != 0);
    } else if (sscanf(line, "manager_advanced=%d", &val) == 1) {
        outConfig.managerAdvanced = (val != 0);
    } else if (sscanf(line, "profiles=%d", &val) == 1) {
        outConfig.profiles = (val != 0);
    } else if (sscanf(line, "profile_notice=%d", &val) == 1) {
        outConfig.profileNotice = (val != 0);
    } else if (sscanf(line, "reboot_close=%d", &val) == 1) {
        outConfig.rebootClose = (val != 0);
    } else if (sscanf(line, "vibration_scale=%d", &val) == 1) {
        outConfig.vibrationScale = static_cast<u8>(val < 0 ? 0 : (val > 200 ? 200 : val));
    } else if (sscanf(line, "impulse_triggers=%d", &val) == 1) {
        outConfig.impulseTriggers = (val != 0);
    } else if (sscanf(line, "guitar_pickup=%17s", strVal) == 1) {
        outConfig.guitar.pickup = Guitar_ParsePickup(strVal);
    } else if (sscanf(line, "guitar_subtype=%17s", strVal) == 1) {
        outConfig.guitar.subtype = Guitar_ParseSubtype(strVal);
    } else if (sscanf(line, "guitar_tilt_on=%d", &val) == 1) {
        outConfig.guitar.tiltOn = (val >= 0 && val <= 255) ? static_cast<u8>(val) : 0u;
    } else if (sscanf(line, "guitar_tilt_off=%d", &val) == 1) {
        outConfig.guitar.tiltOff = (val >= 0 && val <= 255) ? static_cast<u8>(val) : 0u;
    } else if (sscanf(line, "diag_verbose=%d", &val) == 1) {
        outConfig.diagVerbose = (val != 0);
    } else if (sscanf(line, "mem_guard_kb=%d", &val) == 1) {
        outConfig.memGuardKb = static_cast<u16>(MemGuard_ClampKb(val));
    } else if (sscanf(line, "last_device=%17s", strVal) == 1) {
        _snprintf(outConfig.lastDeviceAddress, sizeof(outConfig.lastDeviceAddress), "%s", strVal);
        outConfig.lastDeviceAddress[sizeof(outConfig.lastDeviceAddress) - 1] = '\0';
    } else if (sscanf(line, "saved_count=%d", &val) == 1) {
        st.parsedCount = (val < 0) ? 0 : ((val > kMaxSavedBtDevices) ? kMaxSavedBtDevices : val);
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
            } else if (strncmp(rest, "used=", 5) == 0) {
                unsigned int used = 0u;
                if (sscanf(rest + 5, "%u", &used) == 1) outConfig.savedDevices[idx].lastUsed = used;
            } else if (strncmp(rest, "kind=", 5) == 0) {
                int k = 0;
                if (sscanf(rest + 5, "%d", &k) == 1 && k >= 0 && k <= 4) {
                    outConfig.savedDevices[idx].kind = static_cast<u8>(k);
                }
            }
        }
    }
}

bool LoadAnyLinkConfig(const char* appsDir, AnyLinkConfig& outConfig) {
    SetDefaultConfig(outConfig);

    char path[260] = "";
    FILE* f = NULL;
    if (appsDir && appsDir[0] != '\0') {
        _snprintf(path, sizeof(path), "%s\\config.ini", appsDir);
        path[sizeof(path) - 1] = '\0';
        // Guardado cortado: un .new completo es mas reciente que config.ini.
        char pending[280];
        _snprintf(pending, sizeof(pending) - 1, "%s.new", path);
        pending[sizeof(pending) - 1] = '\0';
        char* text = static_cast<char*>(SysMem_Alloc(32768u));
        if (text && FileTxn_ReadText(pending, text, 32768u) == TXN_READ_OK &&
            ConfigMerge_IsComplete(text)) {
            f = fopen(pending, "r");
        }
        SysMem_Free(text);
        if (!f) f = fopen(path, "r");
    }

    bool readNt = false;
    int ntLen = 0;
    char ntUsed[260] = "";
#ifdef _XBOX
    char* ntText = NULL;
    if (!f) {
        ntText = static_cast<char*>(SysMem_Alloc(kConfigMaxText));
        if (!ntText) {
            // Sin leerlo no se sabe si existe: no se pisa con los valores por defecto.
            LogError("Sin memoria para leer config.ini; se usan los valores por defecto sin guardar.");
            return false;
        }
        readNt = TryReadConfigNt(appsDir, ntText, kConfigMaxText,
                                 &ntLen, ntUsed, sizeof(ntUsed));
    }
#endif
    if (!f && !readNt) {
#ifdef _XBOX
        SysMem_Free(ntText);
#endif
        if (path[0] != '\0') {
            LogInfo("No existe %s aun; creando configuracion por defecto.", path);
        } else {
            LogInfo("No existe config.ini aun (ruta NT); creando configuracion por defecto.");
        }
        SaveAnyLinkConfig(appsDir, outConfig);
        return false;
    }

    ConfigParseState st;
    memset(&st, 0, sizeof(st));
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            ApplyConfigLine(line, outConfig, st);
        }
        fclose(f);
    }
#ifdef _XBOX
    else {
        char* p = ntText;
        while (*p) {
            char line[256];
            int n = 0;
            while (*p && *p != '\n' && n < static_cast<int>(sizeof(line)) - 1) {
                line[n++] = *p++;
            }
            line[n] = '\0';
            if (*p == '\n') ++p;
            ApplyConfigLine(line, outConfig, st);
        }
    }
    SysMem_Free(ntText);
#endif
    (void)ntLen;
    const int parsedCount = st.parsedCount;
    const bool seenHidDefaultsV2 = st.seenHidDefaultsV2;
    const bool seenLangDefaultsV11 = st.seenLangDefaultsV11;
    const bool seenUsbAudioDefaultV2 = st.seenUsbAudioDefaultV2;
    const bool seenBleDefaultV2 = st.seenBleDefaultV2;

    // Compactar entradas vÃƒÂ¡lidas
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

    // Compatibilidad hacia atrÃƒÂ¡s con config.ini previo que solo guardaba last_device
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

    // v4.1: BLE estaba desactivado por defecto en versiones anteriores. Los
    // mandos Xbox Series X|S y otros mandos LE solo se anuncian por BLE, por
    // lo que se activa una vez en configuraciones antiguas. El usuario puede
    // volver a poner bt_ble_enabled=0; la marca evita reactivarlo despues.
    if (!seenBleDefaultV2) {
        outConfig.btBleEnabled = true;
        needSaveAfterMigration = true;
        LogInfo("[CFG] Migracion BLE: escaneo LE/HOGP activado por defecto.");
    }

    // v6.2: el modo nube ya no hace falta y el Manager no lo muestra. Se apaga una vez en
    // quien lo tuviera encendido; la marca respeta a quien lo vuelva a poner a mano.
    if (!st.seenCloudOffV62) {
        outConfig.cloudGamingMode = false;
        outConfig.cloudOnce = false;
        outConfig.cloudTest = 0;
        needSaveAfterMigration = true;
        LogInfo("[CFG] Modo nube apagado (6.2)");
    }

    Guitar_Normalize(&outConfig.guitar);
    if (needSaveAfterMigration) {
        SaveAnyLinkConfig(appsDir, outConfig);
    }
    Config_SetBleKeepalive(outConfig.bleKeepalive);
    Config_SetBtWorkerEvent(outConfig.btWorkerEvent);
    Config_SetA2dpAdaptiveBitpool(outConfig.a2dpAdaptiveBitpool);
    Config_SetSwitchMinimalInit(outConfig.hidSwitchMinimalInit);
    Config_SetGuitar(outConfig.guitar);

    LogInfo("Configuracion cargada desde %s.",
            (path[0] != '\0') ? path : ((ntUsed[0] != '\0') ? ntUsed : "(NT)"));
    return true;
}

static void AppendCfg(char* buf, size_t cap, int& len, const char* fmt, ...) {
    if (!buf || cap == 0 || len < 0) return;
    if (static_cast<size_t>(len) >= cap - 1) { len = static_cast<int>(cap - 1); return; }
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(buf + len, cap - static_cast<size_t>(len), fmt, ap);
    va_end(ap);
    buf[cap - 1] = '\0';
    len = static_cast<int>(strlen(buf));
}

#ifdef _XBOX
static volatile LONG g_cfgSaveLock = 0;
#endif

#ifndef _XBOX
bool (*g_configHostSave)(const char* appsDir, const char* text) = NULL;   // pruebas: test_config_53
#endif

bool SaveAnyLinkConfig(const char* appsDir, const AnyLinkConfig& config) {
    char cfgBuf[8192];
    int cfgLen = 0;
    cfgBuf[0] = '\0';
    char path[260] = "";

#ifdef _XBOX
    if (appsDir && appsDir[0] != '\0') {
        char dirCopy[260];
        _snprintf(dirCopy, sizeof(dirCopy) - 1, "%s", appsDir);
        dirCopy[sizeof(dirCopy) - 1] = '\0';
        for (char* p = dirCopy; *p; ++p) {
            if (*p == '\\' && p > dirCopy && *(p - 1) != ':') {
                *p = '\0';
                CreateDirectoryA(dirCopy, NULL);
                *p = '\\';
            }
        }
        CreateDirectoryA(dirCopy, NULL);
        _snprintf(path, sizeof(path), "%s\\config.ini", appsDir);
        path[sizeof(path) - 1] = '\0';
    }
#endif

#define CFG_APPEND(...) AppendCfg(cfgBuf, sizeof(cfgBuf), cfgLen, __VA_ARGS__)
    CFG_APPEND( "[AnyLink360]\n");
    CFG_APPEND( "audio_volume=%u\n", static_cast<unsigned>(config.audioVolume));
    CFG_APPEND( "audio_muted=%d\n", config.audioMuted ? 1 : 0);
    CFG_APPEND( "mic_volume=%u\n", static_cast<unsigned>(config.micVolume));
    CFG_APPEND( "mic_enabled=%d\n", config.micEnabled ? 1 : 0);
    CFG_APPEND( "mic_muted=%d\n", config.micMuted ? 1 : 0);
    CFG_APPEND( "audio_profile_mode=%u\n", static_cast<unsigned>(config.audioProfileMode));
    CFG_APPEND( "audio_quality=%u\n", static_cast<unsigned>(config.audioQuality));
    CFG_APPEND( "audio_low_latency=%u\n", static_cast<unsigned>(config.audioLowLatency));
    CFG_APPEND( "audio_output_mode=%u\n", static_cast<unsigned>(config.audioOutputMode));
    CFG_APPEND( "usb_volume=%u\n", static_cast<unsigned>(config.usbVolume));
    CFG_APPEND( "usb_muted=%d\n", config.usbMuted ? 1 : 0);
    CFG_APPEND( "usb_audio_enabled=%d\n", config.usbAudioEnabled ? 1 : 0);
    CFG_APPEND( "usb_audio_default_v2=1\n");
    CFG_APPEND( "ble_default_v2=1\n");
    CFG_APPEND( "usb_channel_mode=%u\n", static_cast<unsigned>(config.usbChannelMode));
    CFG_APPEND( "auto_reconnect=%d\n", config.autoReconnect ? 1 : 0);
    CFG_APPEND( "bt_boot_guard=%d\n", config.btBootGuard ? 1 : 0);
    CFG_APPEND( "bt_boot_guard_sec=%u\n", static_cast<unsigned>(config.btBootGuardSec));
    CFG_APPEND( "usb_eth_enabled=%d\n", config.usbEthEnabled ? 1 : 0);
    CFG_APPEND( "bt_hci_cmd_timeout_ms=%u\n", static_cast<unsigned>(config.btHciCmdTimeoutMs));
    CFG_APPEND( "bt_ohci_rescan=%d\n", config.btOhciRescan ? 1 : 0);
    CFG_APPEND( "bt_last_ctrl=%u\n", static_cast<unsigned>(config.btLastCtrl));
    CFG_APPEND( "bt_last_port=%u\n", static_cast<unsigned>(config.btLastPort));
    CFG_APPEND( "bt_audio_enabled=%d\n", config.btAudioEnabled ? 1 : 0);
    CFG_APPEND( "ds4_audio_enabled=%d\n", config.ds4AudioEnabled ? 1 : 0);
    CFG_APPEND( "bt_ble_enabled=%d\n", config.btBleEnabled ? 1 : 0);
    CFG_APPEND( "ble_keepalive=%d\n", config.bleKeepalive ? 1 : 0);
    CFG_APPEND( "bt_worker_event=%d\n", config.btWorkerEvent ? 1 : 0);
    CFG_APPEND( "hid_switch_minimal_init=%d\n", config.hidSwitchMinimalInit ? 1 : 0);
    CFG_APPEND( "usbd_cfglen_patch=%d\n", config.usbdCfgLenPatch ? 1 : 0);
    CFG_APPEND( "wifi=%d\n", config.wifiEnabled ? 1 : 0);
    CFG_APPEND( "usb_tether=%d\n", config.usbTether ? 1 : 0);
    CFG_APPEND( "a2dp_adaptive_bitpool=%d\n", config.a2dpAdaptiveBitpool ? 1 : 0);
    CFG_APPEND( "wifi_country=%s\n", config.wifiCountry[0] != '\0' ? config.wifiCountry : "auto");
    CFG_APPEND( "net_prefer=%s\n", config.netPrefer == 1u ? "wifi" : "enet");
    CFG_APPEND( "diag_net_loopback=%d\n", config.netLoopback ? 1 : 0);
    CFG_APPEND( "usb_modeswitch=%u\n", static_cast<unsigned int>(config.usbModeSwitch));
    CFG_APPEND( "safe_boot=%u\n", static_cast<unsigned int>(config.safeBoot));
    CFG_APPEND( "hid_enabled=%d\n", config.hidEnabled ? 1 : 0);
    CFG_APPEND( "hid_generic=%d\n", config.hidGeneric ? 1 : 0);
    CFG_APPEND( "hid_keyboard_mouse=%d\n", config.hidKeyboardMouse ? 1 : 0);
    CFG_APPEND( "hid_inject=%d\n", config.hidInject ? 1 : 0);
    CFG_APPEND( "xinput_safe_hooks=%d\n", config.xinputSafeHooks ? 1 : 0);
    CFG_APPEND( "xinput_kernel_hooks=%d\n", config.xinputKernelHooks ? 1 : 0);
    CFG_APPEND( "safe_mode=%d\n", config.safeMode ? 1 : 0);
    CFG_APPEND( "cloud_gaming_mode=%d\n", config.cloudGamingMode ? (config.cloudOnce ? CLOUD_MODE_ONCE : CLOUD_MODE_ON) : CLOUD_MODE_OFF);
    CFG_APPEND( "cloud_off_v62=1\n");
    CFG_APPEND( "cloud_test=%u\n", static_cast<unsigned int>(config.cloudTest));
    CFG_APPEND( "cloud_exit_safe=%d\n", config.cloudExit.safe ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_all=%d\n", config.cloudExit.all ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_early_notify=%d\n", config.cloudExit.earlyNotify ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_enet_detach=%d\n", config.cloudExit.enetDetach ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_enet_sync_detach=%d\n", config.cloudExit.enetSyncDetach ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_enet_offline=%d\n", config.cloudExit.enetOffline ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_bt_quiesce=%d\n", config.cloudExit.btQuiesce ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_usb_quiet=%d\n", config.cloudExit.usbQuiet ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_delay_resume=%d\n", config.cloudExit.delayResume ? 1 : 0);
    CFG_APPEND( "cloud_exit_fix_hold_ms=%u\n", config.cloudExit.holdMs);
    CFG_APPEND( "hid_defaults_v2=1\n");
    CFG_APPEND( "guide_quick_panel=%d\n", config.guideQuickPanel ? 1 : 0);
    CFG_APPEND( "language=%u\n", static_cast<unsigned>(config.language));
    CFG_APPEND( "lang_defaults_v11=1\n");
    CFG_APPEND( "theme=%u\n", static_cast<unsigned>(config.uiTheme));
    CFG_APPEND( "manager_update_check=%d\n", config.managerUpdateCheck ? 1 : 0);
    CFG_APPEND( "manager_advanced=%d\n", config.managerAdvanced ? 1 : 0);
    CFG_APPEND( "profiles=%d\n", config.profiles ? 1 : 0);
    CFG_APPEND( "profile_notice=%d\n", config.profileNotice ? 1 : 0);
    CFG_APPEND( "reboot_close=%d\n", config.rebootClose ? 1 : 0);
    CFG_APPEND( "vibration_scale=%u\n", static_cast<unsigned>(config.vibrationScale));
    CFG_APPEND( "impulse_triggers=%d\n", config.impulseTriggers ? 1 : 0);
    CFG_APPEND( "guitar_pickup=%s\n", Guitar_PickupName(config.guitar.pickup));
    CFG_APPEND( "guitar_subtype=%s\n", Guitar_SubtypeName(config.guitar.subtype));
    CFG_APPEND( "guitar_tilt_on=%u\n", static_cast<unsigned>(config.guitar.tiltOn));
    CFG_APPEND( "guitar_tilt_off=%u\n", static_cast<unsigned>(config.guitar.tiltOff));
    CFG_APPEND( "diag_verbose=%d\n", config.diagVerbose ? 1 : 0);
    CFG_APPEND( "mem_guard_kb=%u\n", static_cast<unsigned>(config.memGuardKb));
    CFG_APPEND( "last_device=%s\n", config.lastDeviceAddress);

    int saveCount = (config.savedDeviceCount < 0) ? 0 :
                    ((config.savedDeviceCount > kMaxSavedBtDevices) ? kMaxSavedBtDevices : config.savedDeviceCount);
    CFG_APPEND( "saved_count=%d\n", saveCount);
    for (int i = 0; i < saveCount; ++i) {
        CFG_APPEND( "saved_%d_mac=%s\n", i, config.savedDevices[i].macStr);
        CFG_APPEND( "saved_%d_name=%s\n", i, config.savedDevices[i].name);
        CFG_APPEND( "saved_%d_cod=0x%06X\n", i, static_cast<unsigned>(config.savedDevices[i].classOfDevice));
        CFG_APPEND( "saved_%d_kind=%u\n", i, static_cast<unsigned>(config.savedDevices[i].kind));
        if (config.savedDevices[i].lastUsed != 0u) {
            CFG_APPEND( "saved_%d_used=%u\n", i, static_cast<unsigned>(config.savedDevices[i].lastUsed));
        }
        if (config.savedDevices[i].hasLinkKey) {
            char keyHex[33];
            for (int k = 0; k < 16; ++k) {
                _snprintf(&keyHex[k * 2], 3, "%02X", static_cast<unsigned>(config.savedDevices[i].linkKey[k]));
            }
            keyHex[32] = '\0';
            CFG_APPEND( "saved_%d_key=%s\n", i, keyHex);
        }
    }

#undef CFG_APPEND

#ifdef _XBOX
    while (InterlockedCompareExchange(&g_cfgSaveLock, 1, 0) != 0) Sleep(1);
    char* oldText = static_cast<char*>(SysMem_Alloc(kConfigMaxText));
    char* merged = static_cast<char*>(SysMem_Alloc(kConfigMaxText));
    bool saved = false;
    const char* used = "(NT)";
    if (oldText && merged) {
        oldText[0] = '\0';
        TxnReadResult rd = TXN_READ_MISSING;
        if (path[0] != '\0') rd = FileTxn_ReadText(path, oldText, kConfigMaxText);
        if (rd == TXN_READ_MISSING) {
            int oldLen = 0;
            char usedDir[260];
            if (!TryReadConfigNt(appsDir, oldText, kConfigMaxText, &oldLen, usedDir, sizeof(usedDir))) {
                oldText[0] = '\0';
            }
        }
        // Un archivo que no cabe no se reescribe: se perderia lo que sobra.
        if (rd != TXN_READ_TOO_BIG && rd != TXN_READ_ERROR &&
            ConfigMerge_Build(oldText, cfgBuf, "saved_", merged, kConfigMaxText)) {
            const size_t n = strlen(merged);
            FileTxnFs fs;
            if (path[0] != '\0' && FileTxn_WriteConfig(fs, path, merged, n)) {
                saved = true;
                used = path;
            } else if (TryWriteConfigNt(appsDir, merged, static_cast<int>(n))) {
                saved = true;
                if (path[0] != '\0') used = path;
                else if (g_cfgNtUsedDir[0] != '\0') used = g_cfgNtUsedDir;
            }
        }
    }
    SysMem_Free(oldText);
    SysMem_Free(merged);
    InterlockedExchange(&g_cfgSaveLock, 0);
    if (saved) {
        LogInfo("Configuracion guardada en %s.", used);
        return true;
    }
#else
    if (g_configHostSave) return g_configHostSave(appsDir, cfgBuf);
#endif

    LogError("No se pudo guardar la configuracion en %s.",
             (path[0] != '\0') ? path : "(NT)");
    return false;
}
void ResetDefaultConfig(AnyLinkConfig& outConfig) {
    SetDefaultConfig(outConfig);
}

// Ajustes de vibracion compartidos entre el hilo pasivo (Xv_Tick), AmpJack y el
// Manager. Se mantienen en una copia atomica para leerlos sin locks desde el
// hilo del driver de AmpJack (rumble_360.c) y desde XInput hooks.
static volatile LONG g_vibScaleLive = 100;
static volatile LONG g_impulseLive = 1;

void Config_SetVibrationScale(u8 percent) {
    if (percent > 200u) percent = 200u;
    InterlockedExchange(&g_vibScaleLive, static_cast<LONG>(percent));
}

u8 Config_GetVibrationScale() {
    LONG v = InterlockedCompareExchange(&g_vibScaleLive, 0, 0);
    if (v < 0) v = 0;
    if (v > 200) v = 200;
    return static_cast<u8>(v);
}

void Config_SetImpulseTriggers(bool enabled) {
    InterlockedExchange(&g_impulseLive, enabled ? 1 : 0);
}

bool Config_GetImpulseTriggers() {
    return InterlockedCompareExchange(&g_impulseLive, 0, 0) != 0;
}

static volatile LONG g_cloudGamingModeLive = 0;

void Config_SetCloudGamingMode(bool enabled) {
#ifdef _XBOX
    InterlockedExchange(&g_cloudGamingModeLive, enabled ? 1 : 0);
#else
    g_cloudGamingModeLive = enabled ? 1 : 0;
#endif
}

bool Config_GetCloudGamingMode() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_cloudGamingModeLive, 0, 0) != 0;
#else
    return g_cloudGamingModeLive != 0;
#endif
}


// ---------------------------------------------------------------------------
// Control en caliente del microfono (volumen/mute) compartido por BT HFP y USB.
// ---------------------------------------------------------------------------
static volatile LONG g_micCtlVolume  = 80;
static volatile LONG g_micCtlEnabled = 1;
static volatile LONG g_micCtlMuted   = 0;

void Config_SetMicControl(u8 volumePercent, bool enabled, bool muted) {
    LONG v = (volumePercent > 100u) ? 100 : static_cast<LONG>(volumePercent);
#ifdef _XBOX
    InterlockedExchange(&g_micCtlVolume, v);
    InterlockedExchange(&g_micCtlEnabled, enabled ? 1 : 0);
    InterlockedExchange(&g_micCtlMuted, muted ? 1 : 0);
#else
    g_micCtlVolume = v;
    g_micCtlEnabled = enabled ? 1 : 0;
    g_micCtlMuted = muted ? 1 : 0;
#endif
}

u8 Config_GetMicGainPercent() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_micCtlEnabled, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_micCtlMuted, 0, 0) != 0) {
        return 0u;
    }
    const LONG v = InterlockedCompareExchange(&g_micCtlVolume, 0, 0);
    return static_cast<u8>((v < 0) ? 0 : ((v > 100) ? 100 : v));
#else
    if (!g_micCtlEnabled || g_micCtlMuted != 0) return 0u;
    return static_cast<u8>((g_micCtlVolume < 0) ? 0 : ((g_micCtlVolume > 100) ? 100 : g_micCtlVolume));
#endif
}

static volatile LONG g_guitarLive = GUITAR_PICKUP_AUTO << 24 | GUITAR_SUBTYPE_AUTO << 16 |
                                    GUITAR_TILT_ON_DEFAULT << 8 | GUITAR_TILT_OFF_DEFAULT;

void Config_SetGuitar(const GuitarConfig& guitar) {
    const LONG packed = static_cast<LONG>(Guitar_Pack(&guitar));
#ifdef _XBOX
    InterlockedExchange(&g_guitarLive, packed);
#else
    g_guitarLive = packed;
#endif
}

u32 Config_GetGuitar() {
#ifdef _XBOX
    return static_cast<u32>(InterlockedCompareExchange(&g_guitarLive, 0, 0));
#else
    return static_cast<u32>(g_guitarLive);
#endif
}

static volatile LONG g_bleKeepaliveLive = 1;

void Config_SetBleKeepalive(bool enabled) {
#ifdef _XBOX
    InterlockedExchange(&g_bleKeepaliveLive, enabled ? 1 : 0);
#else
    g_bleKeepaliveLive = enabled ? 1 : 0;
#endif
}

bool Config_GetBleKeepalive() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_bleKeepaliveLive, 0, 0) != 0;
#else
    return g_bleKeepaliveLive != 0;
#endif
}

static volatile LONG g_btWorkerEventLive = 0;

void Config_SetBtWorkerEvent(bool enabled) {
#ifdef _XBOX
    InterlockedExchange(&g_btWorkerEventLive, enabled ? 1 : 0);
#else
    g_btWorkerEventLive = enabled ? 1 : 0;
#endif
}

bool Config_GetBtWorkerEvent() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_btWorkerEventLive, 0, 0) != 0;
#else
    return g_btWorkerEventLive != 0;
#endif
}

static volatile LONG g_switchMinimalInitLive = 0;

void Config_SetSwitchMinimalInit(bool enabled) {
#ifdef _XBOX
    InterlockedExchange(&g_switchMinimalInitLive, enabled ? 1 : 0);
#else
    g_switchMinimalInitLive = enabled ? 1 : 0;
#endif
}

bool Config_GetSwitchMinimalInit() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_switchMinimalInitLive, 0, 0) != 0;
#else
    return g_switchMinimalInitLive != 0;
#endif
}

static volatile LONG g_a2dpAdaptiveLive = 0;
void Config_SetA2dpAdaptiveBitpool(bool enabled) { g_a2dpAdaptiveLive = enabled ? 1 : 0; }
bool Config_GetA2dpAdaptiveBitpool() { return g_a2dpAdaptiveLive != 0; }

static volatile LONG g_diagVerboseLive = 0;

void Config_SetDiagVerbose(bool enabled) {
#ifdef _XBOX
    InterlockedExchange(&g_diagVerboseLive, enabled ? 1 : 0);
#else
    g_diagVerboseLive = enabled ? 1 : 0;
#endif
}

bool Config_GetDiagVerbose() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_diagVerboseLive, 0, 0) != 0;
#else
    return g_diagVerboseLive != 0;
#endif
}

extern "C" int AnyLink_IsDiagVerbose(void) {
    return Config_GetDiagVerbose() ? 1 : 0;
}
