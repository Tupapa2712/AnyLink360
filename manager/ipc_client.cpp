// SPDX-License-Identifier: GPL-3.0-or-later
#include "ipc_client.h"
#include "manager_update.h"

#include <xtl.h>
#include <stdio.h>
#include <string.h>

typedef LONG NTSTATUS;
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif

typedef struct _ANSI_STRING_NT {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_NT, *PANSI_STRING_NT;

typedef struct _OBJECT_ATTRIBUTES_NT {
    HANDLE RootDirectory;
    PANSI_STRING_NT ObjectName;
    ULONG Attributes;
} OBJECT_ATTRIBUTES_NT, *POBJECT_ATTRIBUTES_NT;

typedef struct _IO_STATUS_BLOCK_NT {
    union {
        NTSTATUS Status;
        PVOID Pointer;
    };
    ULONG_PTR Information;
} IO_STATUS_BLOCK_NT, *PIO_STATUS_BLOCK_NT;

extern "C" {
    NTSTATUS __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    NTSTATUS __stdcall XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID Address);

    NTSTATUS __stdcall NtCreateFile(
        PHANDLE FileHandle,
        ACCESS_MASK DesiredAccess,
        POBJECT_ATTRIBUTES_NT ObjectAttributes,
        PIO_STATUS_BLOCK_NT IoStatusBlock,
        PLARGE_INTEGER AllocationSize,
        ULONG FileAttributes,
        ULONG ShareAccess,
        ULONG CreateDisposition,
        ULONG CreateOptions
    );
    NTSTATUS __stdcall NtReadFile(
        HANDLE FileHandle,
        HANDLE Event,
        PVOID ApcRoutine,
        PVOID ApcContext,
        PIO_STATUS_BLOCK_NT IoStatusBlock,
        PVOID Buffer,
        ULONG Length,
        PLARGE_INTEGER ByteOffset
    );
    NTSTATUS __stdcall NtClose(HANDLE Handle);
}

namespace {

static void* ResolveProc(HANDLE hMod, DWORD ordinal) {
    void* fn = NULL;
    if (XexGetProcedureAddress(hMod, ordinal, &fn) != STATUS_SUCCESS) {
        return NULL;
    }
    return fn;
}

static bool ReadTailFromDevicePath(const char* ntPath, char lines[10][120], int& outLineCount) {
    char pathBuf[192];
    _snprintf(pathBuf, sizeof(pathBuf) - 1, "%s", ntPath);
    pathBuf[sizeof(pathBuf) - 1] = '\0';

    ANSI_STRING_NT objName;
    objName.Length = static_cast<USHORT>(strlen(pathBuf));
    objName.MaximumLength = static_cast<USHORT>(objName.Length + 1);
    objName.Buffer = pathBuf;

    OBJECT_ATTRIBUTES_NT objAttr;
    objAttr.RootDirectory = NULL;
    objAttr.ObjectName = &objName;
    objAttr.Attributes = 0x40; // OBJ_CASE_INSENSITIVE

    IO_STATUS_BLOCK_NT ios;
    memset(&ios, 0, sizeof(ios));
    HANDLE hFile = NULL;
    // FILE_OPEN = 1, FILE_SYNCHRONOUS_IO_NONALERT = 0x20
    NTSTATUS st = NtCreateFile(
        &hFile,
        GENERIC_READ | SYNCHRONIZE,
        &objAttr,
        &ios,
        NULL,
        FILE_ATTRIBUTE_NORMAL,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        1,
        0x20
    );
    if (st != STATUS_SUCCESS || hFile == NULL) {
        return false;
    }

    // Leer un bloque fijo desde el inicio o avanzar hasta el final con bloques de 2 KB
    static char s_chunk[2048];
    static char s_tail[2048];
    DWORD tailLen = 0;
    LARGE_INTEGER offset;
    offset.QuadPart = 0;

    for (int iter = 0; iter < 512; ++iter) {
        memset(&ios, 0, sizeof(ios));
        NTSTATUS rdSt = NtReadFile(hFile, NULL, NULL, NULL, &ios, s_chunk, sizeof(s_chunk), &offset);
        if (rdSt != STATUS_SUCCESS || ios.Information == 0) {
            break;
        }
        ULONG got = static_cast<ULONG>(ios.Information);
        offset.QuadPart += static_cast<LONGLONG>(got);
        if (got >= sizeof(s_tail)) {
            memcpy(s_tail, s_chunk + (got - sizeof(s_tail)), sizeof(s_tail));
            tailLen = sizeof(s_tail);
        } else {
            if (tailLen + got > sizeof(s_tail)) {
                ULONG drop = (tailLen + got) - sizeof(s_tail);
                memmove(s_tail, s_tail + drop, tailLen - drop);
                tailLen -= drop;
            }
            memcpy(s_tail + tailLen, s_chunk, got);
            tailLen += got;
        }
    }
    NtClose(hFile);

    outLineCount = 0;
    if (tailLen == 0) {
        return true;
    }

    // Extraer últimas 10 líneas limpias ASCII
    int ends[10];
    int starts[10];
    int found = 0;
    int pos = static_cast<int>(tailLen) - 1;
    while (pos >= 0 && found < 10) {
        while (pos >= 0 && (s_tail[pos] == '\r' || s_tail[pos] == '\n')) {
            --pos;
        }
        if (pos < 0) break;
        int end = pos + 1;
        while (pos >= 0 && s_tail[pos] != '\n') {
            --pos;
        }
        int start = pos + 1;
        ends[found] = end;
        starts[found] = start;
        ++found;
    }

    for (int i = found - 1; i >= 0; --i) {
        int dstIdx = outLineCount++;
        int len = ends[i] - starts[i];
        if (len > 118) len = 118;
        int w = 0;
        for (int k = 0; k < len; ++k) {
            unsigned char c = static_cast<unsigned char>(s_tail[starts[i] + k]);
            if (c == '\r') continue;
            lines[dstIdx][w++] = (c >= 0x20u && c <= 0x7Eu) ? static_cast<char>(c) : '?';
        }
        lines[dstIdx][w] = '\0';
    }
    return true;
}

static const char* kLogPaths[] = {
    "\\Device\\Harddisk0\\Partition1\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\Mass0\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\Mass1\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\Mass2\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\Mass3\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\BuiltInMuSfc\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\BuiltInMuMmcStorage\\Apps\\AnyLink 360\\AnyLink360.log",
    "\\Device\\Harddisk0\\Partition1\\AnyLink360.log"
};

// Log de la misma unidad donde corre el Manager/plugin activo.
static void FindActiveLog(char* out, size_t cap) {
    out[0] = '\0';
    char managerPath[260];
    if (!AnyLinkUpdate_GetManagerPath(managerPath, sizeof(managerPath)) || !managerPath[0]) return;
    const char* dev = NULL;
    if (_strnicmp(managerPath, "Hdd1:", 5u) == 0 || _strnicmp(managerPath, "Hdd:", 4u) == 0)
        dev = "\\Device\\Harddisk0\\Partition1";
    else if (_strnicmp(managerPath, "Usb0:", 5u) == 0) dev = "\\Device\\Mass0";
    else if (_strnicmp(managerPath, "Usb1:", 5u) == 0) dev = "\\Device\\Mass1";
    else if (_strnicmp(managerPath, "Usb2:", 5u) == 0) dev = "\\Device\\Mass2";
    else if (_strnicmp(managerPath, "Usb3:", 5u) == 0) dev = "\\Device\\Mass3";
    else if (_strnicmp(managerPath, "IntMu:", 6u) == 0) dev = "\\Device\\BuiltInMuSfc";
    else if (_strnicmp(managerPath, "\\Device\\", 8u) == 0) {
        const char* rest = strstr(managerPath, "\\Apps\\");
        if (rest) {
            const size_t dn = static_cast<size_t>(rest - managerPath);
            if (dn + 40u < cap) {
                memcpy(out, managerPath, dn);
                out[dn] = '\0';
                strcat(out, "\\Apps\\AnyLink 360\\AnyLink360.log");
            }
        }
    }
    if (!out[0] && dev) {
        _snprintf(out, cap - 1u, "%s\\Apps\\AnyLink 360\\AnyLink360.log", dev);
        out[cap - 1u] = '\0';
    }
}

static bool ReadRawFromDevicePath(const char* ntPath, char* out, size_t cap) {
    char pathBuf[192];
    _snprintf(pathBuf, sizeof(pathBuf) - 1, "%s", ntPath);
    pathBuf[sizeof(pathBuf) - 1] = '\0';
    ANSI_STRING_NT objName;
    objName.Length = static_cast<USHORT>(strlen(pathBuf));
    objName.MaximumLength = static_cast<USHORT>(objName.Length + 1);
    objName.Buffer = pathBuf;
    OBJECT_ATTRIBUTES_NT objAttr;
    objAttr.RootDirectory = NULL;
    objAttr.ObjectName = &objName;
    objAttr.Attributes = 0x40; // OBJ_CASE_INSENSITIVE
    IO_STATUS_BLOCK_NT ios;
    memset(&ios, 0, sizeof(ios));
    HANDLE hFile = NULL;
    const NTSTATUS st = NtCreateFile(&hFile, GENERIC_READ | SYNCHRONIZE, &objAttr, &ios, NULL,
                                     FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE, 1, 0x20);
    if (st != STATUS_SUCCESS || hFile == NULL) return false;

    static char s_chunk[4096];
    LARGE_INTEGER offset;
    offset.QuadPart = 0;
    size_t len = 0u;
    const size_t room = cap - 1u;
    for (int iter = 0; iter < 2048; ++iter) {   // hasta 8 MB
        memset(&ios, 0, sizeof(ios));
        const NTSTATUS rd = NtReadFile(hFile, NULL, NULL, NULL, &ios, s_chunk, sizeof(s_chunk), &offset);
        if (rd != STATUS_SUCCESS || ios.Information == 0) break;
        const size_t got = static_cast<size_t>(ios.Information);
        offset.QuadPart += static_cast<LONGLONG>(got);
        if (got >= room) {
            memcpy(out, s_chunk + (got - room), room);
            len = room;
        } else {
            if (len + got > room) {
                const size_t drop = len + got - room;
                memmove(out, out + drop, len - drop);
                len -= drop;
            }
            memcpy(out + len, s_chunk, got);
            len += got;
        }
    }
    NtClose(hFile);
    out[len] = '\0';
    return true;
}

} // namespace

AnyLinkIpcClient::AnyLinkIpcClient()
    : m_attached(false),
      m_pGetVersion(NULL),
      m_pGetStatus(NULL),
      m_pStartScan(NULL),
      m_pStopScan(NULL),
      m_pConnectDevice(NULL),
      m_pDisconnectDevice(NULL),
      m_pSetVolume(NULL),
      m_pSetMute(NULL),
      m_pStartTestTone(NULL),
      m_pSaveConfig(NULL),
      m_pForgetSavedDevice(NULL),
      m_pForgetDeviceByMac(NULL),
      m_pDisconnectControllerMac(NULL),
      m_pSetAudioProfileMode(NULL),
      m_pGetUsbAudioStatus(NULL),
      m_pGetWirelessStatus(NULL),
      m_pGetUsbEnetStatus(NULL),
      m_pSetUsbEthEnabled(NULL),
      m_pReloadFirmware(NULL),
      m_pSetAudioOutputMode(NULL),
      m_pSetUsbAudioVolume(NULL),
      m_pSetUsbAudioMute(NULL),
      m_pSetUsbChannelMode(NULL),
      m_pSetMicMonitor(NULL),
      m_pStartChannelTest(NULL),
      m_pGetHidStatus(NULL),
      m_pGetMousehookStatus(NULL),
      m_pSetMousehookOption(NULL),
      m_pSetHidOptions(NULL),
      m_pSetRemap(NULL),
      m_pResetRemap(NULL),
      m_pSaveRemap(NULL),
      m_pSetRemapAxis(NULL),
      m_pSetSwapAB(NULL),
      m_pSetGuitarMode(NULL),
      m_pGetRemapExt(NULL),
      m_pSetLanguage(NULL),
      m_pSetTheme(NULL),
      m_pSetManagerAdvanced(NULL),
      m_pSetDs4Audio(NULL),
      m_pSetCloudGamingMode(NULL),
      m_pGetCloudGamingMode(NULL),
      m_pSetCloudExitFixes(NULL),
      m_pGetCloudExitFixes(NULL),
      m_pSetKbmEnabled(NULL),
      m_pSetKbmSensitivity(NULL),
      m_pSetKbmDeadzone(NULL),
      m_pSetKbmInvertY(NULL),
      m_pSetKbmInvertX(NULL),
      m_pSetKbmMouseToStick(NULL),
      m_pSetKbmMousehook(NULL),
      m_pSetKbmKey(NULL),
      m_pSetKbmMouse(NULL),
      m_pResetKbm(NULL),
      m_pSetKbmPreset(NULL),
      m_pSetKbmSensitivityY(NULL),
      m_pSetKbmSmoothing(NULL),
      m_pGetKbmProfiles(NULL),
      m_pSaveKbmProfile(NULL),
      m_pLoadKbmProfile(NULL),
      m_pDeleteKbmProfile(NULL),
      m_pDuplicateKbmProfile(NULL),
      m_pDisconnectControllers(NULL),
      m_pPrepareExit(NULL),
      m_pFactoryReset(NULL),
      m_pGetTitleExceptions(NULL),
      m_pGetSeenTitles(NULL),
      m_pSetTitleException(NULL),
      m_pRemoveTitleException(NULL),
      m_pGetCurrentTitleId(NULL),
      m_pSetGuideSuppress(NULL),
      m_pSetLsToDpad(NULL),
      m_pGetLsToDpad(NULL),
      m_pSetVibrationScale(NULL),
      m_pGetVibrationScale(NULL),
      m_pSetImpulseTriggers(NULL),
      m_pGetImpulseTriggers(NULL),
      m_pGetReleaseVersion(NULL),
      m_pGetBuildVariant(NULL),
      m_pGetPluginPath(NULL),
      m_pDeviceReport(NULL),
      m_pPeriph(NULL),
      m_pPadMap(NULL),
      m_pConfigFlag(NULL),
      m_pGuitarOption(NULL),
      m_pWifiGet(NULL),
      m_pNewDevice(NULL),
      m_pWifiInfo(NULL),
      m_pWifiList(NULL),
      m_pBtDevice(NULL),
      m_pWifiDo(NULL),
      m_pSafeBoot(NULL),
      m_pCloud(NULL),
      m_pDevRestart(NULL) {
}

bool AnyLinkIpcClient::TryAttach() {
    __try {
        HANDLE hMod = NULL;
        // El usuario puede renombrar el plugin; aceptar los nombres de build
        // por defecto para que "funcione desde cualquier slot y con cualquier
        // nombre de archivo".
        static const char* kModuleNames[] = {
            "AnyLink360.xex",
            "AnyLink360_RGH.xex",
            "AnyLink360_RGH_JTAG.xex",
            "AnyLink360_XeUnshackle.xex",
            "bt360.xex",
            "AnyLink.xex",
            "AnyLink360_v3.xex",
            "AnyLink360_v2.xex"
        };
        for (int i = 0; i < (int)(sizeof(kModuleNames) / sizeof(kModuleNames[0])); ++i) {
            if (XexGetModuleHandle(kModuleNames[i], &hMod) == STATUS_SUCCESS && hMod != NULL) {
                break;
            }
            hMod = NULL;
        }
        if (hMod == NULL) {
            m_attached = false;
            return false;
        }

        m_pGetVersion       = reinterpret_cast<FnGetVersion>(ResolveProc(hMod, ANYLINK_ORD_GET_VERSION));
        m_pGetStatus        = reinterpret_cast<FnGetStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_STATUS));
        m_pStartScan        = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_START_SCAN));
        m_pStopScan         = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_STOP_SCAN));
        m_pConnectDevice    = reinterpret_cast<FnStr>(ResolveProc(hMod, ANYLINK_ORD_CONNECT_DEVICE));
        m_pDisconnectDevice = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_DISCONNECT_DEVICE));
        m_pSetVolume        = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_VOLUME));
        m_pSetMute          = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_MUTE));
        m_pStartTestTone    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_START_TEST_TONE_440HZ));
        m_pSaveConfig       = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_SAVE_CONFIG));
        m_pForgetSavedDevice   = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_FORGET_SAVED_DEVICE));
        m_pForgetDeviceByMac   = reinterpret_cast<FnStr>(ResolveProc(hMod, ANYLINK_ORD_FORGET_DEVICE_BY_MAC));
        m_pDisconnectControllerMac = reinterpret_cast<FnStr>(ResolveProc(hMod, ANYLINK_ORD_DISCONNECT_CONTROLLER_MAC));
        m_pSetAudioProfileMode = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_AUDIO_PROFILE_MODE));
        m_pGetUsbAudioStatus   = reinterpret_cast<FnGetUsbStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_USB_AUDIO_STATUS));
        m_pGetWirelessStatus   = reinterpret_cast<FnGetWirelessStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_WIRELESS_STATUS));
        m_pGetUsbEnetStatus    = reinterpret_cast<FnGetUsbEnetStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_USB_ENET_STATUS));
        m_pSetUsbEthEnabled    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_ETH_ENABLED));
        m_pReloadFirmware      = reinterpret_cast<FnReloadFw>(ResolveProc(hMod, ANYLINK_ORD_RELOAD_FIRMWARE));
        m_pSetAudioOutputMode  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_AUDIO_OUTPUT_MODE));
        m_pSetUsbAudioVolume   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_AUDIO_VOLUME));
        m_pSetUsbAudioMute     = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_AUDIO_MUTE));
        m_pSetUsbChannelMode   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_CHANNEL_MODE));
        m_pSetMicMonitor       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_MIC_MONITOR));
        m_pStartChannelTest    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_START_CHANNEL_TEST));
        m_pGetHidStatus        = reinterpret_cast<FnGetHidStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_HID_STATUS));
        m_pGetMousehookStatus  = reinterpret_cast<FnGetMousehookStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_MOUSEHOOK_STATUS));
        m_pSetMousehookOption  = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_MOUSEHOOK_OPTION));
        m_pSetHidOptions       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_HID_OPTIONS));
        m_pSetRemap            = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_REMAP));
        m_pResetRemap          = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_RESET_REMAP));
        m_pSaveRemap           = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_SAVE_REMAP));
        m_pSetRemapAxis        = reinterpret_cast<FnUlongUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_REMAP_AXIS));
        m_pSetSwapAB           = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_SWAP_AB));
        m_pSetGuitarMode       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_GUITAR_MODE));
        m_pGetRemapExt         = reinterpret_cast<FnGetRemapExt>(ResolveProc(hMod, ANYLINK_ORD_GET_REMAP_EXT));
        m_pSetLanguage         = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_LANGUAGE));
        m_pSetTheme            = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_THEME));
        m_pSetManagerAdvanced  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_MANAGER_ADVANCED));
        m_pSetDs4Audio         = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_DS4_AUDIO));
        m_pSetCloudGamingMode  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_CLOUD_GAMING_MODE));
        m_pGetCloudGamingMode  = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_CLOUD_GAMING_MODE));
        m_pSetCloudExitFixes   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_CLOUD_EXIT_FIXES));
        m_pGetCloudExitFixes   = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_CLOUD_EXIT_FIXES));
        m_pSetKbmEnabled       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_ENABLED));
        m_pSetKbmSensitivity   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_SENSITIVITY));
        m_pSetKbmDeadzone      = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_DEADZONE));
        m_pSetKbmInvertY       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_INVERT_Y));
        m_pSetKbmInvertX       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_INVERT_X));
        m_pSetKbmMouseToStick  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_MOUSE_TO_STICK));
        m_pSetKbmMousehook    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_MOUSEHOOK));
        m_pSetKbmKey           = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_KEY));
        m_pSetKbmMouse         = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_MOUSE));
        m_pResetKbm            = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_RESET_KBM));
        m_pSetKbmPreset        = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_PRESET));
        m_pSetKbmSensitivityY  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_SENSITIVITY_Y));
        m_pSetKbmSmoothing     = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_SMOOTHING));
        m_pGetKbmProfiles      = reinterpret_cast<FnStrUlong>(ResolveProc(hMod, ANYLINK_ORD_GET_KBM_PROFILES));
        m_pSaveKbmProfile      = reinterpret_cast<FnUlongConstStr>(ResolveProc(hMod, ANYLINK_ORD_SAVE_KBM_PROFILE));
        m_pLoadKbmProfile      = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_LOAD_KBM_PROFILE));
        m_pDeleteKbmProfile    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_DELETE_KBM_PROFILE));
        m_pDuplicateKbmProfile = reinterpret_cast<FnUlongUlongConstStr>(ResolveProc(hMod, ANYLINK_ORD_DUPLICATE_KBM_PROFILE));
        m_pDisconnectControllers = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_DISCONNECT_CONTROLLERS));
        m_pPrepareExit           = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_PREPARE_EXIT));
        m_pFactoryReset          = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_FACTORY_RESET));
        m_pGetTitleExceptions    = reinterpret_cast<FnStrUlong>(ResolveProc(hMod, ANYLINK_ORD_GET_TITLE_EXCEPTIONS));
        m_pGetSeenTitles         = reinterpret_cast<FnStrUlong>(ResolveProc(hMod, ANYLINK_ORD_GET_SEEN_TITLES));
        m_pSetTitleException     = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_TITLE_EXCEPTION));
        m_pRemoveTitleException  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_REMOVE_TITLE_EXCEPTION));
        m_pGetCurrentTitleId     = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_CURRENT_TITLE_ID));
        m_pSetGuideSuppress     = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_GUIDE_SUPPRESS));
        m_pSetLsToDpad          = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_LS_TO_DPAD));
        m_pGetLsToDpad          = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_LS_TO_DPAD));
        m_pSetVibrationScale    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_VIBRATION_SCALE));
        m_pGetVibrationScale    = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_VIBRATION_SCALE));
        m_pSetImpulseTriggers   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_IMPULSE_TRIGGERS));
        m_pGetImpulseTriggers   = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_IMPULSE_TRIGGERS));
        m_pGetReleaseVersion    = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_RELEASE_VERSION));
        m_pGetBuildVariant      = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_BUILD_VARIANT));
        m_pGetPluginPath        = reinterpret_cast<FnStrUlong>(ResolveProc(hMod, ANYLINK_ORD_GET_PLUGIN_PATH));
        m_pDeviceReport         = reinterpret_cast<FnDeviceReport>(ResolveProc(hMod, ANYLINK_ORD_DEVICE_REPORT));
        m_pPeriph               = reinterpret_cast<FnPeriph>(ResolveProc(hMod, ANYLINK_ORD_PERIPH));
        m_pPadMap               = reinterpret_cast<FnPadMap>(ResolveProc(hMod, ANYLINK_ORD_PADMAP));
        m_pConfigFlag           = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_CONFIG_FLAG));
        m_pGuitarOption         = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_GUITAR_OPTION));
        m_pWifiGet              = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_WIFI_GET));
        m_pNewDevice            = reinterpret_cast<FnNewDevice>(ResolveProc(hMod, ANYLINK_ORD_NEW_DEVICE));
        m_pWifiInfo             = reinterpret_cast<FnWifiInfo>(ResolveProc(hMod, ANYLINK_ORD_WIFI_INFO));
        m_pWifiList             = reinterpret_cast<FnWifiList>(ResolveProc(hMod, ANYLINK_ORD_WIFI_LIST));
        m_pBtDevice             = reinterpret_cast<FnBtDevice>(ResolveProc(hMod, ANYLINK_ORD_BT_DEVICE));
        m_pWifiDo               = reinterpret_cast<FnWifiDo>(ResolveProc(hMod, ANYLINK_ORD_WIFI_DO));
        m_pSafeBoot             = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SAFE_BOOT));
        m_pCloud                = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_CLOUD));
        m_pDevRestart           = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_DEV_RESTART));

        if (!m_pGetVersion || !m_pGetStatus) {
            m_attached = false;
            return false;
        }
        if (m_pGetVersion() != ANYLINK_IPC_VERSION) {
            m_attached = false;
            return false;
        }

        m_attached = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::PollStatus(AnyLinkIpcStatus& outStatus) {
    if (!m_attached && !TryAttach()) {
        memset(&outStatus, 0, sizeof(outStatus));
        return false;
    }
    __try {
        if (!m_pGetStatus || m_pGetStatus(&outStatus) == 0u) {
            m_attached = false;
            memset(&outStatus, 0, sizeof(outStatus));
            return false;
        }
        if (outStatus.magic != ANYLINK_IPC_MAGIC ||
            outStatus.version != ANYLINK_IPC_VERSION ||
            outStatus.structSize != sizeof(AnyLinkIpcStatus)) {
            m_attached = false;
            memset(&outStatus, 0, sizeof(outStatus));
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        memset(&outStatus, 0, sizeof(outStatus));
        return false;
    }
}

bool AnyLinkIpcClient::StartScan() {
    if (!m_attached || !m_pStartScan) return false;
    __try { return m_pStartScan() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::StopScan() {
    if (!m_attached || !m_pStopScan) return false;
    __try { return m_pStopScan() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::ConnectDevice(const char* macStr) {
    if (!m_attached || !m_pConnectDevice || !macStr) return false;
    __try { return m_pConnectDevice(macStr) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::DisconnectDevice() {
    if (!m_attached || !m_pDisconnectDevice) return false;
    __try { return m_pDisconnectDevice() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetVolume(unsigned long volumePercent) {
    if (!m_attached || !m_pSetVolume) return false;
    __try { return m_pSetVolume(volumePercent) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetMute(bool muted) {
    if (!m_attached || !m_pSetMute) return false;
    __try { return m_pSetMute(muted ? 1u : 0u) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetTestTone(bool enable) {
    if (!m_attached || !m_pStartTestTone) return false;
    __try { return m_pStartTestTone(enable ? 1u : 0u) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SaveConfig() {
    if (!m_attached || !m_pSaveConfig) return false;
    __try { return m_pSaveConfig() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::ForgetSavedDevice() {
    if (!m_attached || !m_pForgetSavedDevice) return false;
    __try { return m_pForgetSavedDevice() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::ForgetDeviceByMac(const char* macStr) {
    if (!m_attached || !m_pForgetDeviceByMac || !macStr) return false;
    __try { return m_pForgetDeviceByMac(macStr) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::DisconnectControllerMac(const char* macStr) {
    if (!m_attached || !m_pDisconnectControllerMac || !macStr) return false;
    __try { return m_pDisconnectControllerMac(macStr) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetAudioProfileMode(unsigned long mode) {
    if (!m_attached || !m_pSetAudioProfileMode) return false;
    __try { return m_pSetAudioProfileMode(mode) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetUsbAudioStatus(AnyLinkUsbAudioStatus& outStatus) {
    memset(&outStatus, 0, sizeof(outStatus));
    if (!m_attached || !m_pGetUsbAudioStatus) return false;
    __try {
        if (m_pGetUsbAudioStatus(&outStatus) == 0u) return false;
        if (outStatus.magic != ANYLINK_IPC_MAGIC ||
            outStatus.version != ANYLINK_IPC_VERSION ||
            outStatus.structSize > sizeof(AnyLinkUsbAudioStatus)) {
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::SetAudioOutputMode(unsigned long mode) {
    if (!m_attached || !m_pSetAudioOutputMode) return false;
    __try { return m_pSetAudioOutputMode(mode) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetUsbAudioVolume(unsigned long volumePercent) {
    if (!m_attached || !m_pSetUsbAudioVolume) return false;
    __try { return m_pSetUsbAudioVolume(volumePercent) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetUsbAudioMute(bool muted) {
    if (!m_attached || !m_pSetUsbAudioMute) return false;
    __try { return m_pSetUsbAudioMute(muted ? 1u : 0u) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetUsbChannelMode(unsigned long mode) {
    if (!m_attached || !m_pSetUsbChannelMode) return false;
    __try { return m_pSetUsbChannelMode(mode) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetMicMonitor(bool enabled) {
    if (!m_attached || !m_pSetMicMonitor) return false;
    __try { return m_pSetMicMonitor(enabled ? 1u : 0u) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::StartChannelTest(unsigned long msPerChannel) {
    if (!m_attached || !m_pStartChannelTest) return false;
    __try { return m_pStartChannelTest(msPerChannel) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetWirelessStatus(AnyLinkWirelessStatus& outStatus) {
    memset(&outStatus, 0, sizeof(outStatus));
    if (!m_attached && !TryAttach()) {
        return false;
    }
    if (!m_pGetWirelessStatus) return false;
    __try {
        if (m_pGetWirelessStatus(&outStatus) == 0u) return false;
        if (outStatus.magic != ANYLINK_IPC_MAGIC ||
            outStatus.version != ANYLINK_IPC_VERSION ||
            outStatus.structSize > sizeof(AnyLinkWirelessStatus)) {
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::GetUsbEnetStatus(AnyLinkUsbEnetStatus& outStatus) {
    memset(&outStatus, 0, sizeof(outStatus));
    if (!m_attached && !TryAttach()) return false;
    if (!m_pGetUsbEnetStatus) return false;
    __try {
        if (m_pGetUsbEnetStatus(&outStatus) == 0u) return false;
        if (outStatus.magic != ANYLINK_IPC_MAGIC ||
            outStatus.version != ANYLINK_IPC_VERSION ||
            outStatus.structSize > sizeof(AnyLinkUsbEnetStatus)) {
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::SetUsbEthEnabled(bool enabled) {
    if (!m_attached && !TryAttach()) return false;
    if (!m_pSetUsbEthEnabled) return false;
    __try {
        return m_pSetUsbEthEnabled(enabled ? 1u : 0u) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::ReloadFirmware(const char* hintAppsDir, char* outFoundPath, unsigned long outSize) {
    if (outFoundPath && outSize > 0u) outFoundPath[0] = '\0';
    if (!m_attached && !TryAttach()) return false;
    if (!m_pReloadFirmware) return false;
    __try {
        return m_pReloadFirmware(hintAppsDir, outFoundPath, outSize) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::GetHidStatus(AnyLinkHidStatus& outStatus) {
    memset(&outStatus, 0, sizeof(outStatus));
    if (!m_attached && !TryAttach()) {
        return false;
    }
    if (!m_pGetHidStatus) return false;
    __try {
        if (m_pGetHidStatus(&outStatus) == 0u) return false;
        if (outStatus.magic != ANYLINK_IPC_MAGIC ||
            outStatus.version != ANYLINK_IPC_VERSION ||
            outStatus.structSize > sizeof(AnyLinkHidStatus)) {
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::SetTheme(unsigned long theme) {
    if (!m_attached || !m_pSetTheme) return false;
    __try { return m_pSetTheme(theme) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetManagerAdvanced(unsigned long enabled) {
    if (!m_attached || !m_pSetManagerAdvanced) return false;
    __try { return m_pSetManagerAdvanced(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetDs4Audio(unsigned long enabled) {
    if (!m_attached || !m_pSetDs4Audio) return false;
    __try { return m_pSetDs4Audio(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetCloudGamingMode(unsigned long enabled) {
    if (!m_attached || !m_pSetCloudGamingMode) return false;
    __try { return m_pSetCloudGamingMode(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetCloudGamingMode(bool& outEnabled) {
    outEnabled = false;
    if (!m_attached || !m_pGetCloudGamingMode) return false;
    __try { outEnabled = (m_pGetCloudGamingMode() != 0u); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetCloudExitFixes(unsigned long enabled) {
    if (!m_attached || !m_pSetCloudExitFixes) return false;
    __try { return m_pSetCloudExitFixes(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetCloudExitFixes(bool& outEnabled) {
    outEnabled = false;
    if (!m_attached || !m_pGetCloudExitFixes) return false;
    __try { outEnabled = (m_pGetCloudExitFixes() != 0u); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetKbmEnabled(unsigned long enabled) {
    if (!m_attached || !m_pSetKbmEnabled) return false;
    __try { return m_pSetKbmEnabled(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmSensitivity(unsigned long value) {
    if (!m_attached || !m_pSetKbmSensitivity) return false;
    __try { return m_pSetKbmSensitivity(value) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmDeadzone(unsigned long value) {
    if (!m_attached || !m_pSetKbmDeadzone) return false;
    __try { return m_pSetKbmDeadzone(value) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmInvertY(unsigned long enabled) {
    if (!m_attached || !m_pSetKbmInvertY) return false;
    __try { return m_pSetKbmInvertY(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SupportsKbmMouseOptions() const {
    return m_attached && m_pSetKbmInvertX && m_pSetKbmMouseToStick;
}

bool AnyLinkIpcClient::SupportsKbmMousehook() const {
    return m_attached && m_pSetKbmMousehook != NULL;
}
bool AnyLinkIpcClient::SetKbmInvertX(unsigned long enabled) {
    if (!m_attached || !m_pSetKbmInvertX) return false;
    __try { return m_pSetKbmInvertX(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmMouseToStick(unsigned long enabled) {
    if (!m_attached || !m_pSetKbmMouseToStick) return false;
    __try { return m_pSetKbmMouseToStick(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetKbmMousehook(unsigned long enabled) {
    if (!m_attached || !m_pSetKbmMousehook) return false;
    __try { return m_pSetKbmMousehook(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmKey(unsigned long action, unsigned long keyUsage) {
    if (!m_attached || !m_pSetKbmKey) return false;
    __try { return m_pSetKbmKey(action, keyUsage) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmMouse(unsigned long action, unsigned long button) {
    if (!m_attached || !m_pSetKbmMouse) return false;
    __try { return m_pSetKbmMouse(action, button) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::ResetKbm() {
    if (!m_attached || !m_pResetKbm) return false;
    __try { return m_pResetKbm() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmPreset(unsigned long preset) {
    if (!m_attached || !m_pSetKbmPreset) return false;
    __try { return m_pSetKbmPreset(preset) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmSensitivityY(unsigned long value) {
    if (!m_attached || !m_pSetKbmSensitivityY) return false;
    __try { return m_pSetKbmSensitivityY(value) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SetKbmSmoothing(unsigned long value) {
    if (!m_attached || !m_pSetKbmSmoothing) return false;
    __try { return m_pSetKbmSmoothing(value) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::GetKbmProfiles(char* outText, unsigned long outSize) {
    if (!outText || outSize == 0u) return false;
    outText[0] = '\0';
    if (!m_attached || !m_pGetKbmProfiles) return false;
    __try { return m_pGetKbmProfiles(outText, outSize) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::SaveKbmProfile(unsigned long titleId, const char* name) {
    if (!m_attached || !m_pSaveKbmProfile) return false;
    __try { return m_pSaveKbmProfile(titleId, name ? name : "") != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::LoadKbmProfile(unsigned long titleId) {
    if (!m_attached || !m_pLoadKbmProfile) return false;
    __try { return m_pLoadKbmProfile(titleId) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::DeleteKbmProfile(unsigned long titleId) {
    if (!m_attached || !m_pDeleteKbmProfile) return false;
    __try { return m_pDeleteKbmProfile(titleId) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
bool AnyLinkIpcClient::DuplicateKbmProfile(unsigned long srcTitleId, unsigned long dstTitleId, const char* name) {
    if (!m_attached || !m_pDuplicateKbmProfile) return false;
    __try { return m_pDuplicateKbmProfile(srcTitleId, dstTitleId, name ? name : "") != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetHidOptions(unsigned long mask) {
    if (!m_attached || !m_pSetHidOptions) return false;
    __try { return m_pSetHidOptions(mask) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetRemap(unsigned long target, unsigned long physicalButton) {
    if (!m_attached || !m_pSetRemap) return false;
    __try { return m_pSetRemap(target, physicalButton) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::ResetRemap() {
    if (!m_attached || !m_pResetRemap) return false;
    __try { return m_pResetRemap() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SaveRemap() {
    if (!m_attached || !m_pSaveRemap) return false;
    __try { return m_pSaveRemap() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetLanguage(unsigned long language) {
    if (!m_attached || !m_pSetLanguage) return false;
    __try { return m_pSetLanguage(language) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::DisconnectControllers() {
    if (!m_attached || !m_pDisconnectControllers) return false;
    __try { return m_pDisconnectControllers() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::PrepareExit() {
    if (!m_attached || !m_pPrepareExit) return false;
    __try { return m_pPrepareExit() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::FactoryReset() {
    if (!m_attached || !m_pFactoryReset) return false;
    __try { return m_pFactoryReset() != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetTitleExceptions(char* outText, unsigned long outSize) {
    if (!outText || outSize == 0u) return false;
    outText[0] = '\0';
    if (!m_attached || !m_pGetTitleExceptions) return false;
    __try { return m_pGetTitleExceptions(outText, outSize) != 0u; }
    __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetSeenTitles(char* outText, unsigned long outSize) {
    if (!outText || outSize == 0u) return false;
    outText[0] = '\0';
    if (!m_attached || !m_pGetSeenTitles) return false;
    __try { return m_pGetSeenTitles(outText, outSize) != 0u; }
    __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetTitleException(unsigned long titleId, unsigned long excluded) {
    if (!m_attached || !m_pSetTitleException) return false;
    __try { return m_pSetTitleException(titleId, excluded) != 0u; }
    __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::RemoveTitleException(unsigned long titleId) {
    if (!m_attached || !m_pRemoveTitleException) return false;
    __try { return m_pRemoveTitleException(titleId) != 0u; }
    __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetCurrentTitleId(unsigned long& outId) {
    outId = 0u;
    if (!m_attached || !m_pGetCurrentTitleId) return false;
    __try { outId = m_pGetCurrentTitleId(); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetGuideSuppress(unsigned long suppress) {
    if (!m_attached || !m_pSetGuideSuppress) return false;
    __try { return m_pSetGuideSuppress(suppress) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetRemapAxis(unsigned long axis, unsigned long source, unsigned long invert) {
    if (!m_attached || !m_pSetRemapAxis) return false;
    __try { return m_pSetRemapAxis(axis, source, invert) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetSwapAB(unsigned long enabled) {
    if (!m_attached || !m_pSetSwapAB) return false;
    __try { return m_pSetSwapAB(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetLsToDpad(unsigned long enabled) {
    if (!m_attached || !m_pSetLsToDpad) return false;
    __try { return m_pSetLsToDpad(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetLsToDpad(bool& outEnabled) {
    outEnabled = false;
    if (!m_attached || !m_pGetLsToDpad) return false;
    __try { outEnabled = (m_pGetLsToDpad() != 0u); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetGuitarMode(unsigned long enabled) {
    if (!m_attached || !m_pSetGuitarMode) return false;
    __try { return m_pSetGuitarMode(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetVibrationScale(unsigned long percent) {
    if (!m_attached || !m_pSetVibrationScale) return false;
    __try { return m_pSetVibrationScale(percent) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetVibrationScale(unsigned long& outPercent) {
    outPercent = 100u;
    if (!m_attached || !m_pGetVibrationScale) return false;
    __try { outPercent = m_pGetVibrationScale(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::SetImpulseTriggers(unsigned long enabled) {
    if (!m_attached || !m_pSetImpulseTriggers) return false;
    __try { return m_pSetImpulseTriggers(enabled) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetImpulseTriggers(bool& outEnabled) {
    outEnabled = true;
    if (!m_attached || !m_pGetImpulseTriggers) return false;
    __try { outEnabled = (m_pGetImpulseTriggers() != 0u); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetPluginReleaseVersion(unsigned long& outVersion) {
    outVersion = 0u;
    if (!m_attached || !m_pGetReleaseVersion) return false;
    __try { outVersion = m_pGetReleaseVersion(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetPluginBuildVariant(unsigned long& outVariant) {
    outVariant = 0u;
    if (!m_attached || !m_pGetBuildVariant) return false;
    __try { outVariant = m_pGetBuildVariant(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetPluginPath(char* outPath, unsigned long outSize) {
    if (!outPath || outSize < 2u) return false;
    outPath[0] = '\0';
    if (!m_attached || !m_pGetPluginPath) return false;
    __try {
        return (m_pGetPluginPath(outPath, outSize) != 0u);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        outPath[0] = '\0';
        return false;
    }
}

bool AnyLinkIpcClient::GetRemapExt(AnyLinkRemapExt& outExt) {
    memset(&outExt, 0, sizeof(outExt));
    if (!m_attached || !m_pGetRemapExt) return false;
    __try {
        if (m_pGetRemapExt(&outExt) == 0u) return false;
        if (outExt.magic != 0x524D4150u /* 'RMAP' */ || outExt.version > 2u) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::ReadLogTail(char lines[10][120], int& outLineCount) {
    outLineCount = 0;
    for (int i = 0; i < 10; ++i) {
        lines[i][0] = '\0';
    }
    __try {
        char activeLog[260];
        FindActiveLog(activeLog, sizeof(activeLog));
        if (activeLog[0] && ReadTailFromDevicePath(activeLog, lines, outLineCount)) {
            return true;
        }
        for (int p = 0; p < (int)(sizeof(kLogPaths) / sizeof(kLogPaths[0])); ++p) {
            if (ReadTailFromDevicePath(kLogPaths[p], lines, outLineCount)) {
                return true;
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool AnyLinkIpcClient::ReadLogRaw(char* out, size_t cap) {
    if (!out || cap < 2u) return false;
    out[0] = '\0';
    __try {
        char activeLog[260];
        FindActiveLog(activeLog, sizeof(activeLog));
        if (activeLog[0] && ReadRawFromDevicePath(activeLog, out, cap)) return true;
        for (int p = 0; p < (int)(sizeof(kLogPaths) / sizeof(kLogPaths[0])); ++p) {
            if (ReadRawFromDevicePath(kLogPaths[p], out, cap)) return true;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = '\0';
        return false;
    }
}

bool AnyLinkIpcClient::QueryPeriph(unsigned long index, unsigned long scope, AnyLinkPeriphInfo& outInfo) {
    memset(&outInfo, 0, sizeof(outInfo));
    if (!m_attached && !TryAttach()) return false;
    if (!m_pPeriph) return false;
    outInfo.magic = ANYLINK_PERIPH_REQUEST_MAGIC;
    outInfo.structSize = sizeof(outInfo);
    outInfo.profile.titleId = scope;
    __try {
        const unsigned long ok = m_pPeriph(ANYLINK_PERIPH_QUERY, index, &outInfo);
        if (ok == 0u || outInfo.magic != ANYLINK_PERIPH_MAGIC || outInfo.structSize < sizeof(outInfo)) {
            memset(&outInfo, 0, sizeof(outInfo));
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::PadMapOp(unsigned long op, unsigned long arg, AnyLinkPadMapInfo& ioInfo) {
    if (!m_attached && !TryAttach()) return false;
    if (!m_pPadMap) return false;
    ioInfo.magic = ANYLINK_PADMAP_REQUEST_MAGIC;
    ioInfo.structSize = sizeof(ioInfo);
    __try {
        return m_pPadMap(op, arg, &ioInfo) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::QueryPad(unsigned long index, unsigned long titleId, AnyLinkPadMapInfo& outInfo) {
    memset(&outInfo, 0, sizeof(outInfo));
    outInfo.value = titleId;
    if (PadMapOp(ANYLINK_PADMAP_QUERY, index, outInfo) && outInfo.magic == ANYLINK_PADMAP_MAGIC) return true;
    memset(&outInfo, 0, sizeof(outInfo));
    return false;
}

bool AnyLinkIpcClient::ChangePeriph(unsigned long op, const AnyLinkPeriphProfile& profile) {
    if (!m_attached && !TryAttach()) return false;
    if (!m_pPeriph) return false;
    AnyLinkPeriphInfo io;
    memset(&io, 0, sizeof(io));
    io.magic = ANYLINK_PERIPH_REQUEST_MAGIC;
    io.structSize = sizeof(io);
    io.profile = profile;
    __try {
        return m_pPeriph(op, 0u, &io) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::DeviceReport(unsigned long op, unsigned long arg, AnyLinkDevReportInfo& outInfo) {
    memset(&outInfo, 0, sizeof(outInfo));
    if (!m_attached && !TryAttach()) return false;
    if (!m_pDeviceReport) return false;
    __try {
        const unsigned long ok = m_pDeviceReport(op, arg, &outInfo);
        if (outInfo.magic != ANYLINK_IPC_MAGIC || outInfo.structSize < sizeof(AnyLinkDevReportInfo)) {
            memset(&outInfo, 0, sizeof(outInfo));
            return false;
        }
        outInfo.name[sizeof(outInfo.name) - 1] = '\0';
        outInfo.fileName[sizeof(outInfo.fileName) - 1] = '\0';
        return ok != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::SetMousehookOption(unsigned long option, unsigned long value) {
    if (!m_attached || !m_pSetMousehookOption) return false;
    __try { return m_pSetMousehookOption(option, value) != 0u; } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GetMousehookStatus(AnyLinkMousehookStatus& outStatus) {
    memset(&outStatus, 0, sizeof(outStatus));
    if (!m_attached && !TryAttach()) return false;
    if (!m_pGetMousehookStatus) return false;
    // Anunciar el tamano: un plugin viejo lo ignora y rellena la version 1.
    outStatus.magic = ANYLINK_MOUSEHOOK_REQUEST_MAGIC;
    outStatus.structSize = sizeof(AnyLinkMousehookStatus);
    __try {
        if (m_pGetMousehookStatus(&outStatus) == 0u) return false;
        return outStatus.magic == ANYLINK_MOUSEHOOK_STATUS_MAGIC &&
               outStatus.structSize >= ANYLINK_MOUSEHOOK_STATUS_V1_SIZE;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
        return false;
    }
}

bool AnyLinkIpcClient::GetConfigFlag(unsigned long id, bool& outValue) {
    if (!m_attached || !m_pConfigFlag) return false;
    __try {
        const unsigned long r = m_pConfigFlag(id, ANYLINK_FLAG_QUERY);
        if ((r & 0x100u) == 0u) return false;
        outValue = (r & 1u) != 0u;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::GuitarOption(unsigned long option, unsigned long& value) {
    if (!m_attached || !m_pGuitarOption) return false;
    __try {
        const unsigned long r = m_pGuitarOption(option, value);
        if ((r & 0x100u) == 0u) return false;
        value = r & 0xFFu;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

unsigned int AnyLinkIpcClient::WifiState() {
    if (!m_attached || !m_pWifiGet) return 0u;
    __try {
        const unsigned long r = m_pWifiGet(ANYLINK_WIFI_GET_STATE);
        return (r & 0x100u) != 0u ? static_cast<unsigned int>(r & 0xFFu) : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0u; }
}

unsigned int AnyLinkIpcClient::TetherState() {
    if (!m_attached || !m_pWifiGet) return 0u;
    __try {
        const unsigned long r = m_pWifiGet(ANYLINK_WIFI_GET_TETHER);
        return (r & 0x100u) != 0u ? static_cast<unsigned int>(r & 0xFFu) : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0u; }
}

bool AnyLinkIpcClient::NewDevice(unsigned long index, char* out, unsigned long cap) {
    out[0] = '\0';
    if (!m_attached || !m_pNewDevice) return false;
    __try {
        const unsigned long r = m_pNewDevice(index, out, cap);
        return (r & 0x100u) != 0u && index < (r & 0xFFu) && out[0] != '\0';
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::WifiInfo(AnyLinkWifiInfo& out) {
    memset(&out, 0, sizeof(out));
    if (!HasWifi()) return false;
    __try {
        out.cbSize = sizeof(out);
        return m_pWifiInfo(&out) == 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

int AnyLinkIpcClient::WifiList(unsigned long kind, AnyLinkWifiNet* out, int cap) {
    if (!HasWifi()) return 0;
    __try {
        int n = 0;
        // La cuenta puede cambiar entre dos llamadas: manda la ultima.
        for (int total = 1; n < total && n < cap; ++n) {
            const unsigned long r = m_pWifiList(kind, static_cast<unsigned long>(n), &out[n]);
            total = (r & 0x100u) != 0u ? static_cast<int>(r & 0xFFu) : 0;
            if (n >= total) break;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0; }
}

int AnyLinkIpcClient::BtDevices(AnyLinkBtDevice* out, int cap) {
    if (!m_attached || !m_pBtDevice) return 0;
    __try {
        int n = 0;
        for (int total = 1; n < total && n < cap; ++n) {
            out[n].cbSize = sizeof(out[n]);
            const unsigned long r = m_pBtDevice(ANYLINK_BT_LIST, static_cast<unsigned long>(n), &out[n]);
            total = (r & 0x100u) != 0u ? static_cast<int>(r & 0xFFu) : 0;
            if (n >= total) break;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0; }
}

bool AnyLinkIpcClient::BtDisconnect(const char* macStr, bool audio) {
    if (!m_attached || !macStr) return false;
    if (!m_pBtDevice) return audio ? DisconnectDevice() : DisconnectControllerMac(macStr);
    __try {
        AnyLinkBtDevice d;
        memset(&d, 0, sizeof(d));
        d.cbSize = sizeof(d);
        _snprintf(d.mac, sizeof(d.mac) - 1u, "%s", macStr);
        return m_pBtDevice(ANYLINK_BT_DISCONNECT, 0u, &d) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

unsigned int AnyLinkIpcClient::WifiDo(unsigned long op, unsigned long value, const AnyLinkWifiRequest* request) {
    if (!HasWifi()) return 0xFFu;
    __try {
        const unsigned long r = m_pWifiDo(op, value, request);
        return (r & 0x100u) != 0u ? static_cast<unsigned int>(r & 0xFFu) : 0xFFu;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0xFFu; }
}

unsigned long AnyLinkIpcClient::SafeBoot(unsigned long op, unsigned long arg) {
    if (!m_attached || !m_pSafeBoot) return 0u;
    __try {
        return m_pSafeBoot(op, arg);
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0u; }
}

unsigned long AnyLinkIpcClient::Cloud(unsigned long op, unsigned long arg) {
    if (!m_attached || !m_pCloud) return 0u;
    __try {
        return m_pCloud(op, arg);
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0u; }
}

unsigned long AnyLinkIpcClient::DevRestart(unsigned long op, unsigned long arg) {
    if (!m_attached || !m_pDevRestart) return 0u;
    __try {
        return m_pDevRestart(op, arg);
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return 0u; }
}

bool AnyLinkIpcClient::SetConfigFlag(unsigned long id, bool value) {
    if (!m_attached || !m_pConfigFlag) return false;
    __try {
        return (m_pConfigFlag(id, value ? 1u : 0u) & 0x100u) != 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}
