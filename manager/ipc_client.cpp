#include "ipc_client.h"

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
      m_pSetAudioProfileMode(NULL),
      m_pGetUsbAudioStatus(NULL),
      m_pSetAudioOutputMode(NULL),
      m_pSetUsbAudioVolume(NULL),
      m_pSetUsbAudioMute(NULL),
      m_pSetUsbChannelMode(NULL),
      m_pSetMicMonitor(NULL),
      m_pStartChannelTest(NULL),
      m_pGetHidStatus(NULL),
      m_pSetHidOptions(NULL),
      m_pSetRemap(NULL),
      m_pResetRemap(NULL),
      m_pSaveRemap(NULL),
      m_pSetRemapAxis(NULL),
      m_pSetSwapAB(NULL),
      m_pGetRemapExt(NULL),
      m_pSetLanguage(NULL),
      m_pSetTheme(NULL),
      m_pSetManagerAdvanced(NULL),
      m_pSetKbmEnabled(NULL),
      m_pSetKbmSensitivity(NULL),
      m_pSetKbmDeadzone(NULL),
      m_pSetKbmInvertY(NULL),
      m_pSetKbmKey(NULL),
      m_pSetKbmMouse(NULL),
      m_pResetKbm(NULL),
      m_pDisconnectControllers(NULL),
      m_pPrepareExit(NULL),
      m_pFactoryReset(NULL),
      m_pGetTitleExceptions(NULL),
      m_pGetSeenTitles(NULL),
      m_pSetTitleException(NULL),
      m_pRemoveTitleException(NULL),
      m_pGetCurrentTitleId(NULL),
      m_pSetGuideSuppress(NULL) {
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
            "AnyLink360_XeUnshackle.xex"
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
        m_pSetAudioProfileMode = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_AUDIO_PROFILE_MODE));
        m_pGetUsbAudioStatus   = reinterpret_cast<FnGetUsbStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_USB_AUDIO_STATUS));
        m_pSetAudioOutputMode  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_AUDIO_OUTPUT_MODE));
        m_pSetUsbAudioVolume   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_AUDIO_VOLUME));
        m_pSetUsbAudioMute     = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_AUDIO_MUTE));
        m_pSetUsbChannelMode   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_USB_CHANNEL_MODE));
        m_pSetMicMonitor       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_MIC_MONITOR));
        m_pStartChannelTest    = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_START_CHANNEL_TEST));
        m_pGetHidStatus        = reinterpret_cast<FnGetHidStatus>(ResolveProc(hMod, ANYLINK_ORD_GET_HID_STATUS));
        m_pSetHidOptions       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_HID_OPTIONS));
        m_pSetRemap            = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_REMAP));
        m_pResetRemap          = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_RESET_REMAP));
        m_pSaveRemap           = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_SAVE_REMAP));
        m_pSetRemapAxis        = reinterpret_cast<FnUlongUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_REMAP_AXIS));
        m_pSetSwapAB           = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_SWAP_AB));
        m_pGetRemapExt         = reinterpret_cast<FnGetRemapExt>(ResolveProc(hMod, ANYLINK_ORD_GET_REMAP_EXT));
        m_pSetLanguage         = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_LANGUAGE));
        m_pSetTheme            = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_THEME));
        m_pSetManagerAdvanced  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_MANAGER_ADVANCED));
        m_pSetKbmEnabled       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_ENABLED));
        m_pSetKbmSensitivity   = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_SENSITIVITY));
        m_pSetKbmDeadzone      = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_DEADZONE));
        m_pSetKbmInvertY       = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_INVERT_Y));
        m_pSetKbmKey           = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_KEY));
        m_pSetKbmMouse         = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_KBM_MOUSE));
        m_pResetKbm            = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_RESET_KBM));
        m_pDisconnectControllers = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_DISCONNECT_CONTROLLERS));
        m_pPrepareExit           = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_PREPARE_EXIT));
        m_pFactoryReset          = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_FACTORY_RESET));
        m_pGetTitleExceptions    = reinterpret_cast<FnStrUlong>(ResolveProc(hMod, ANYLINK_ORD_GET_TITLE_EXCEPTIONS));
        m_pGetSeenTitles         = reinterpret_cast<FnStrUlong>(ResolveProc(hMod, ANYLINK_ORD_GET_SEEN_TITLES));
        m_pSetTitleException     = reinterpret_cast<FnUlongUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_TITLE_EXCEPTION));
        m_pRemoveTitleException  = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_REMOVE_TITLE_EXCEPTION));
        m_pGetCurrentTitleId     = reinterpret_cast<FnNoArg>(ResolveProc(hMod, ANYLINK_ORD_GET_CURRENT_TITLE_ID));
        m_pSetGuideSuppress     = reinterpret_cast<FnUlong>(ResolveProc(hMod, ANYLINK_ORD_SET_GUIDE_SUPPRESS));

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
            return false;
        }
        if (outStatus.magic != ANYLINK_IPC_MAGIC || outStatus.version != ANYLINK_IPC_VERSION) {
            return false;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m_attached = false;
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

bool AnyLinkIpcClient::GetRemapExt(AnyLinkRemapExt& outExt) {
    memset(&outExt, 0, sizeof(outExt));
    if (!m_attached || !m_pGetRemapExt) return false;
    __try {
        if (m_pGetRemapExt(&outExt) == 0u) return false;
        if (outExt.magic != 0x524D4150u /* 'RMAP' */ || outExt.version > 1u) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { m_attached = false; return false; }
}

bool AnyLinkIpcClient::ReadLogTail(char lines[10][120], int& outLineCount) {
    outLineCount = 0;
    for (int i = 0; i < 10; ++i) {
        lines[i][0] = '\0';
    }
    __try {
        static const char* kPaths[] = {
            "\\Device\\Harddisk0\\Partition1\\Apps\\AnyLink 360\\AnyLink360.log",
            "\\Device\\Mass0\\Apps\\AnyLink 360\\AnyLink360.log",
            "\\Device\\Mass1\\Apps\\AnyLink 360\\AnyLink360.log",
            "\\Device\\Mass2\\Apps\\AnyLink 360\\AnyLink360.log",
            "\\Device\\Mass3\\Apps\\AnyLink 360\\AnyLink360.log"
        };
        for (int p = 0; p < (int)(sizeof(kPaths) / sizeof(kPaths[0])); ++p) {
            if (ReadTailFromDevicePath(kPaths[p], lines, outLineCount)) {
                return true;
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
