// SPDX-License-Identifier: GPL-3.0-or-later
#include "logger.h"
#include "anylink_time.h"
#include "anylink_ipc.h"
#include "build_id.h"
#include "log_core.h"
#include "cjk_system.h"

#if defined(ANYLINK_PEERPRESSURE) && ANYLINK_PEERPRESSURE
static const char kLogVariantName[] = "PeerPressure/pploader";
#elif defined(ANYLINK_INCLUDE_USBDSEC) && ANYLINK_INCLUDE_USBDSEC
static const char kLogVariantName[] = "RGH/JTAG";
#else
static const char kLogVariantName[] = "XeUnshackle/ABadAvatar";
#endif

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#include "lockfree_port.h"
#include "sys_mem.h"
#include "wifi/wifi_sys_thread.h"
typedef LONG NTSTATUS;
typedef void (*XNotifyQueueUI_t)(DWORD dwType, DWORD dwUserIndex, DWORD dwPriority, LPCWSTR pwszStringParam, ULONGLONG qwParam);

typedef struct _ANSI_STRING_LOG {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_LOG, *PANSI_STRING_LOG;

typedef struct _OBJECT_ATTRIBUTES_LOG {
    HANDLE RootDirectory;
    PANSI_STRING_LOG ObjectName;
    ULONG Attributes;
} OBJECT_ATTRIBUTES_LOG, *POBJECT_ATTRIBUTES_LOG;

typedef struct _IO_STATUS_BLOCK_LOG {
    union {
        NTSTATUS Status;
        PVOID Pointer;
    };
    ULONG_PTR Information;
} IO_STATUS_BLOCK_LOG, *PIO_STATUS_BLOCK_LOG;

extern "C" {
    DWORD    __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    DWORD    __stdcall XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID Address);
    BOOLEAN  __stdcall MmIsAddressValid(PVOID VirtualAddress);
    HRESULT  __stdcall ObCreateSymbolicLink(PANSI_STRING_LOG SymbolicLinkName, PANSI_STRING_LOG DeviceName);
    NTSTATUS __stdcall NtCreateFile(
        PHANDLE FileHandle,
        ACCESS_MASK DesiredAccess,
        POBJECT_ATTRIBUTES_LOG ObjectAttributes,
        PIO_STATUS_BLOCK_LOG IoStatusBlock,
        PLARGE_INTEGER AllocationSize,
        ULONG FileAttributes,
        ULONG ShareAccess,
        ULONG CreateDisposition,
        ULONG CreateOptions
    );
    NTSTATUS __stdcall NtWriteFile(
        HANDLE FileHandle,
        HANDLE Event,
        PVOID ApcRoutine,
        PVOID ApcContext,
        PIO_STATUS_BLOCK_LOG IoStatusBlock,
        PVOID Buffer,
        ULONG Length,
        PLARGE_INTEGER ByteOffset
    );
    NTSTATUS __stdcall NtClose(HANDLE Handle);
    VOID     __stdcall KeInitializeEvent(PVOID Event, ULONG Type, BOOLEAN State);
    LONG     __stdcall KeSetEvent(PVOID Event, LONG Increment, BOOLEAN Wait);
    LONG     __stdcall KeWaitForSingleObject(PVOID Object, ULONG WaitReason, ULONG WaitMode,
                                             BOOLEAN Alertable, LONGLONG* Timeout);
    BYTE     __stdcall KfAcquireSpinLock(PDWORD spinVar);
    VOID     __stdcall KfReleaseSpinLock(PDWORD spinVar, BYTE oldIrql);
}
#endif

namespace {
char g_logPath[260] = "";
char g_logAppsDir[260] = "";
#ifdef _XBOX
CRITICAL_SECTION g_logCs;
volatile LONG    g_logCsState = 0; // 0=uninit, 1=initing, 2=ready

void EnsureLogCriticalSection() {
    if (InterlockedCompareExchange(&g_logCsState, 1, 0) == 0) {
        InitializeCriticalSection(&g_logCs);
        InterlockedExchange(&g_logCsState, 2);
    } else {
        while (InterlockedCompareExchange(&g_logCsState, 0, 0) == 1) {
            Sleep(1);
        }
    }
}

void EnsureLogSymlink(const char* driveName, const char* devPath) {
    char linkBuf[32];
    char devBuf[64];
    _snprintf(linkBuf, sizeof(linkBuf) - 1, "\\??\\%s", driveName);
    linkBuf[sizeof(linkBuf) - 1] = '\0';
    _snprintf(devBuf, sizeof(devBuf) - 1, "%s", devPath);
    devBuf[sizeof(devBuf) - 1] = '\0';
    ANSI_STRING_LOG linkStr = { static_cast<USHORT>(strlen(linkBuf)), static_cast<USHORT>(strlen(linkBuf) + 1u), linkBuf };
    ANSI_STRING_LOG devStr  = { static_cast<USHORT>(strlen(devBuf)),  static_cast<USHORT>(strlen(devBuf) + 1u),  devBuf };
    ObCreateSymbolicLink(&linkStr, &devStr);
}

void EnsureNtDirectory(const char* ntDirPath) {
    if (!ntDirPath || ntDirPath[0] == '\0') return;
    __try {
        char buf[192];
        _snprintf(buf, sizeof(buf) - 1, "%s", ntDirPath);
        buf[sizeof(buf) - 1] = '\0';
        ANSI_STRING_LOG objName = { static_cast<USHORT>(strlen(buf)), static_cast<USHORT>(strlen(buf) + 1u), buf };
        OBJECT_ATTRIBUTES_LOG objAttr = { NULL, &objName, 0x40u };
        IO_STATUS_BLOCK_LOG ios;
        memset(&ios, 0, sizeof(ios));
        HANDLE hDir = NULL;
        // FILE_OPEN_IF = 3, FILE_DIRECTORY_FILE | FILE_SYNCHRONOUS_IO_NONALERT = 0x21
        NTSTATUS st = NtCreateFile(&hDir, 0x00100001u, &objAttr, &ios, NULL,
                                   FILE_ATTRIBUTE_DIRECTORY, 3u, 3u, 0x21u);
        if (st == 0 && hDir != NULL) {
            NtClose(hDir);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool TryAppendNtPath(const char* ntFilePath, const char* data, ULONG len) {
    if (!ntFilePath || !data || len == 0u) return false;
    __try {
        char buf[192];
        _snprintf(buf, sizeof(buf) - 1, "%s", ntFilePath);
        buf[sizeof(buf) - 1] = '\0';
        ANSI_STRING_LOG objName = { static_cast<USHORT>(strlen(buf)), static_cast<USHORT>(strlen(buf) + 1u), buf };
        OBJECT_ATTRIBUTES_LOG objAttr = { NULL, &objName, 0x40u };
        IO_STATUS_BLOCK_LOG ios;
        memset(&ios, 0, sizeof(ios));
        HANDLE hFile = NULL;
        // FILE_APPEND_DATA | SYNCHRONIZE = 0x00100004, FILE_OPEN_IF = 3, FILE_SYNCHRONOUS_IO_NONALERT = 0x20
        NTSTATUS st = NtCreateFile(&hFile, 0x00100004u, &objAttr, &ios, NULL,
                                   FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   3u, 0x20u);
        if (st == 0 && hFile != NULL) {
            LARGE_INTEGER off;
            off.HighPart = -1;
            off.LowPart = 0xFFFFFFFFu; // FILE_WRITE_TO_END_OF_FILE
            memset(&ios, 0, sizeof(ios));
            NTSTATUS wst = NtWriteFile(hFile, NULL, NULL, NULL, &ios, const_cast<char*>(data), len, &off);
            NtClose(hFile);
            return (wst == 0);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

void EnsureNtDirectoryTree(const char* ntDirPath) {
    if (!ntDirPath || ntDirPath[0] == '\0') return;
    char buf[192];
    _snprintf(buf, sizeof(buf) - 1, "%s", ntDirPath);
    buf[sizeof(buf) - 1] = '\0';
    // Crear cada componente a partir de "\Device\<nombre>".
    size_t start = 0;
    if (strncmp(buf, "\\Device\\", 8) == 0) {
        const char* p = buf + 8;
        const char* slash = strchr(p, '\\');
        start = slash ? static_cast<size_t>(slash - buf) : strlen(buf);
    }
    for (size_t i = start; i < strlen(buf); ++i) {
        if (buf[i] == '\\' && i > 0) {
            char saved = buf[i];
            buf[i] = '\0';
            if (buf[0] != '\0') EnsureNtDirectory(buf);
            buf[i] = saved;
        }
    }
    EnsureNtDirectory(buf);
}

void MapAppsDirToNtLog(const char* dir, char* out, size_t outCap, bool useMmcForIntMu = false) {
    if (!out || outCap < 8u) return;
    out[0] = '\0';
    if (!dir || dir[0] == '\0') return;
    if (_strnicmp(dir, "\\Device\\", 8) == 0) {
        _snprintf(out, outCap, "%s", dir);
        out[outCap - 1u] = '\0';
        return;
    }
    struct Map { const char* prefix; const char* dev; };
    static const Map kMap[] = {
        { "Hdd1:", "\\Device\\Harddisk0\\Partition1" },
        { "Hdd:",  "\\Device\\Harddisk0\\Partition1" },
        { "Usb0:", "\\Device\\Mass0" },
        { "Usb1:", "\\Device\\Mass1" },
        { "Usb2:", "\\Device\\Mass2" },
        { "Usb3:", "\\Device\\Mass3" },
        { "Usb:",  "\\Device\\Mass0" },
        { "IntMu:", "\\Device\\BuiltInMuSfc" }
    };
    for (unsigned int i = 0; i < sizeof(kMap) / sizeof(kMap[0]); ++i) {
        const size_t n = strlen(kMap[i].prefix);
        if (_strnicmp(dir, kMap[i].prefix, n) == 0) {
            const char* dev = (useMmcForIntMu && _stricmp(kMap[i].prefix, "IntMu:") == 0)
                ? "\\Device\\BuiltInMuMmcStorage" : kMap[i].dev;
            const char* rest = dir + n;
            while (*rest == '\\' || *rest == '/') ++rest;
            if (*rest == '\0') rest = "Apps\\AnyLink 360";
            _snprintf(out, outCap, "%s\\%s", dev, rest);
            out[outCap - 1u] = '\0';
            for (size_t j = 0; out[j] != '\0'; ++j) {
                if (out[j] == '/') out[j] = '\\';
            }
            return;
        }
    }
}

// true cuando el plugin vive fuera de la memoria interna: entonces, si su unidad
// falla, no se busca sitio en la memoria interna de la consola.
bool g_logInternalOk = false;
bool SkipInternalMemory() {
    if (g_logAppsDir[0] == '\0') return !g_logInternalOk;
    return _strnicmp(g_logAppsDir, "IntMu:", 6) != 0 &&
           strstr(g_logAppsDir, "BuiltInMu") == NULL;
}

bool AppendRawNtLog(const char* data, ULONG len) {
    char cand[9][192];
    int count = 0;
    char mapped[192];
    MapAppsDirToNtLog(g_logAppsDir, mapped, sizeof(mapped), false);
    if (mapped[0] != '\0') {
        _snprintf(cand[count], sizeof(cand[count]) - 1, "%s", mapped);
        cand[count][sizeof(cand[count]) - 1] = '\0';
        ++count;
    }
    if (_strnicmp(g_logAppsDir, "IntMu:", 6) == 0) {
        MapAppsDirToNtLog(g_logAppsDir, mapped, sizeof(mapped), true);
        if (mapped[0] != '\0' && count < 9) {
            _snprintf(cand[count], sizeof(cand[count]) - 1, "%s", mapped);
            cand[count][sizeof(cand[count]) - 1] = '\0';
            ++count;
        }
    }
    static const char* const kDeviceRoots[] = {
        "\\Device\\Harddisk0\\Partition1",
        "\\Device\\Mass0",
        "\\Device\\Mass1",
        "\\Device\\Mass2",
        "\\Device\\Mass3",
        "\\Device\\BuiltInMuSfc",
        "\\Device\\BuiltInMuMmcStorage"
    };
    for (unsigned int i = 0; i < sizeof(kDeviceRoots) / sizeof(kDeviceRoots[0]) && count < 9; ++i) {
        if (SkipInternalMemory() && strstr(kDeviceRoots[i], "BuiltInMu") != NULL) continue;
        _snprintf(cand[count], sizeof(cand[count]) - 1, "%s\\Apps\\AnyLink 360", kDeviceRoots[i]);
        cand[count][sizeof(cand[count]) - 1] = '\0';
        bool dup = false;
        for (int j = 0; j < count; ++j) {
            if (strcmp(cand[j], cand[count]) == 0) { dup = true; break; }
        }
        if (!dup) ++count;
    }
    for (int i = 0; i < count; ++i) {
        EnsureNtDirectoryTree(cand[i]);
        char logPath[260];
        _snprintf(logPath, sizeof(logPath) - 1, "%s\\AnyLink360.log", cand[i]);
        logPath[sizeof(logPath) - 1] = '\0';
        if (TryAppendNtPath(logPath, data, len)) {
            return true;
        }
    }
    return false;
}

void EnsureLogDriveSymlinks() {
    EnsureLogSymlink("Hdd1:", "\\Device\\Harddisk0\\Partition1");
    EnsureLogSymlink("Hdd:",  "\\Device\\Harddisk0\\Partition1");
    EnsureLogSymlink("Usb0:", "\\Device\\Mass0");
    EnsureLogSymlink("Usb1:", "\\Device\\Mass1");
    EnsureLogSymlink("Usb2:", "\\Device\\Mass2");
    EnsureLogSymlink("Usb3:", "\\Device\\Mass3");
    EnsureLogSymlink("IntMu:", "\\Device\\BuiltInMuSfc");
    EnsureLogSymlink("IntMu:", "\\Device\\BuiltInMuMmcStorage");
}
#endif

void EnsureParentDirs(const char* filePath) {
#ifdef _XBOX
    if (!filePath || filePath[0] == '\0') return;
    char dir[260];
    size_t len = strlen(filePath);
    if (len >= sizeof(dir)) len = sizeof(dir) - 1u;
    memcpy(dir, filePath, len);
    dir[len] = '\0';
    for (size_t i = 0; dir[i] != '\0'; ++i) {
        if (dir[i] == '\\' || dir[i] == '/') {
            if (i > 0 && dir[i - 1] == ':') continue; // omitir "Hdd:\"
            const char saved = dir[i];
            dir[i] = '\0';
            CreateDirectoryA(dir, NULL);
            dir[i] = saved;
        }
    }
#else
    (void)filePath;
#endif
}

#ifdef _XBOX
// --- Hilo del registro ---------------------------------------------------------
const unsigned int kLogRingBytes    = 65536u;           // potencia de 2 (ver LogRing)
const unsigned int kLogBatchBytes   = 8192u;
const unsigned int kLogRotateBytes  = 262144u;
const unsigned int kLogSessionBytes = 4u * 1024u * 1024u;

// KEVENT real del kernel (16 bytes); el del SDK es un tipo opaco mas pequeno.
struct LogKevent { DWORD raw[4]; };

DWORD         g_ringLock = 0u;
LogRing       g_ring;
LogSession    g_session;
LogWriter     g_writer;
char*         g_batch = NULL;
__declspec(align(16)) LogKevent g_logEvent;
HANDLE        g_logThread = NULL;
volatile LONG g_async = 0;      // 1 = las lineas van al anillo
volatile LONG g_logStop = 0;
volatile LONG g_writing = 0;
void (* volatile g_logTick)(unsigned long) = NULL;

// Con el IRQL a DISPATCH nadie puede parar ni matar al que copia (los hilos de un
// juego mueren al cambiar de titulo). Son como mucho 600 bytes.
void RingLock(void* irql)   { *static_cast<BYTE*>(irql) = KfAcquireSpinLock(&g_ringLock); }
void RingUnlock(void* irql) { KfReleaseSpinLock(&g_ringLock, *static_cast<BYTE*>(irql)); }

// Solo con g_logCs tomado (o desde el hilo del registro). En binario: las lineas ya traen
// \r\n y en modo texto salian con un \r de mas.
bool AppendToDisk(const char* data, unsigned int len, unsigned int* size) {
    if (size) *size = 0u;
    if (g_logPath[0] != '\0') {
        FILE* f = fopen(g_logPath, "ab");
        if (!f) {
            EnsureParentDirs(g_logPath);
            f = fopen(g_logPath, "ab");
        }
        if (f) {
            const bool ok = fwrite(data, 1u, len, f) == len && fflush(f) == 0;
            const long at = ftell(f);
            fclose(f);
            if (size && at > 0) *size = static_cast<unsigned int>(at);
            if (ok) return true;
        }
    }
    return AppendRawNtLog(data, static_cast<ULONG>(len));
}

void ArchiveLog() {
    char oldPath[272];
    _snprintf(oldPath, sizeof(oldPath) - 1, "%s.old", g_logPath);
    oldPath[sizeof(oldPath) - 1] = '\0';
    remove(oldPath);
    rename(g_logPath, oldPath);
}

bool SinkAppend(void*, const char* data, unsigned int len, unsigned int* size) {
    EnterCriticalSection(&g_logCs);
    const bool ok = AppendToDisk(data, len, size);
    LeaveCriticalSection(&g_logCs);
    return ok;
}

void SinkRotate(void*) {
    char line[260];
    int n = _snprintf(line, sizeof(line) - 1,
                      "[INFO] [%lu] [LOG] Continua la sesion v%s [%s] build=%s; lo anterior esta en AnyLink360.log.old.\r\n",
                      static_cast<unsigned long>(AnyLink_NowMs()), ANYLINK_RELEASE_VERSION_STR,
                      kLogVariantName, ANYLINK_BUILD_ID);
    EnterCriticalSection(&g_logCs);
    ArchiveLog();
    if (n > 0) AppendToDisk(line, static_cast<unsigned int>(n), NULL);
    LeaveCriticalSection(&g_logCs);
}

void ServiceWriter() {
    BYTE irql = 0u;
    LogSink sink;
    sink.ctx = &irql;
    sink.append = SinkAppend;
    sink.rotate = SinkRotate;
    sink.lock = RingLock;
    sink.unlock = RingUnlock;
    InterlockedExchange(&g_writing, 1);
    g_writer.Service(g_ring, sink, g_batch, kLogBatchBytes, AnyLink_NowMs());
    InterlockedExchange(&g_writing, 0);
}

DWORD WINAPI LogThreadProc(LPVOID) {
    unsigned int lostLogged = 0u;
    while (InterlockedCompareExchange(&g_logStop, 0, 0) == 0) {
        LONGLONG timeout = -1000LL * 10000LL; // 1 s
        KeWaitForSingleObject(&g_logEvent, 0u, 0u, FALSE, &timeout);
        ServiceWriter();
        if (g_ring.lost != lostLogged) {
            const unsigned int lost = g_ring.lost;
            LogInfo("[LOG] Cola del registro llena: %u lineas perdidas en esta sesion.", lost);
            lostLogged = g_ring.lost;
        }
        void (*tick)(unsigned long) = g_logTick;
        if (tick) {
            __try {
                tick(AnyLink_NowMs());
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                g_logTick = NULL;
            }
        }
    }
    ServiceWriter();
    return 0;
}

void PushLine(const char* line, unsigned int len) {
    BYTE irql = 0u;
    RingLock(&irql);
    g_ring.Push(line, len);
    RingUnlock(&irql);
}
#endif

void WriteLogLine(const char* level, const char* fmt, va_list args) {
    char buffer[512];
    _vsnprintf(buffer, sizeof(buffer), fmt, args);
    buffer[sizeof(buffer) - 1] = '\0';

#ifdef _XBOX
    char lineBuf[600];
    const DWORD now = AnyLink_NowMs();
    int lineLen = _snprintf(lineBuf, sizeof(lineBuf) - 1, "[%s] [%lu] %s\r\n",
                            level, static_cast<unsigned long>(now), buffer);
    if (lineLen <= 0) return;
    if (lineLen >= static_cast<int>(sizeof(lineBuf))) lineLen = static_cast<int>(sizeof(lineBuf)) - 1;
    lineBuf[lineLen] = '\0';

    if (InterlockedCompareExchange(&g_async, 0, 0) != 0) {
        const LogVerdict v = g_session.Decide(level[0] == 'E', buffer, static_cast<unsigned int>(lineLen), now);
        if (v == LOG_DROP) return;
        PushLine(lineBuf, static_cast<unsigned int>(lineLen));
        if (v == LOG_KEEP_AND_NOTICE) {
            const int n = _snprintf(lineBuf, sizeof(lineBuf) - 1,
                                    "[INFO] [%lu] [LOG] Tope de %u KB por sesion alcanzado: desde aqui solo errores y latidos.\r\n",
                                    static_cast<unsigned long>(now), kLogSessionBytes / 1024u);
            if (n > 0) PushLine(lineBuf, static_cast<unsigned int>(n));
        }
        KeSetEvent(&g_logEvent, 0, FALSE);
        return;
    }
    if (KeGetCurrentIrql360() >= 2u) return; // sin hilo todavia y en un DPC: no hay donde escribir
    EnsureLogCriticalSection();
    EnterCriticalSection(&g_logCs);
    AppendToDisk(lineBuf, static_cast<unsigned int>(lineLen), NULL);
    LeaveCriticalSection(&g_logCs);
#else
    if (g_logPath[0] == '\0') return;
    FILE* f = fopen(g_logPath, "ab");
    if (f) {
        fprintf(f, "[%s] %s\r\n", level, buffer);
        fflush(f);
        fclose(f);
    }
#endif
}
} // namespace

void LogInitEarly(bool internalMemory) {
#ifdef _XBOX
    g_logInternalOk = internalMemory;
    EnsureLogCriticalSection();
    EnterCriticalSection(&g_logCs);
    EnsureLogDriveSymlinks();
    char banner[220];
    int blen = _snprintf(banner, sizeof(banner) - 1,
                         "\r\n=== AnyLink 360 Plugin boot [%lu] v%s [%s] build=%s ===\r\n",
                         static_cast<unsigned long>(AnyLink_NowMs()),
                         ANYLINK_RELEASE_VERSION_STR,
                         kLogVariantName,
                         ANYLINK_BUILD_ID);
    if (blen > 0) {
        if (blen >= static_cast<int>(sizeof(banner))) blen = static_cast<int>(sizeof(banner)) - 1;
        AppendRawNtLog(banner, static_cast<ULONG>(blen));
    }
    LeaveCriticalSection(&g_logCs);
#else
    (void)internalMemory;
#endif
}

void LogInit(const char* logFilePath) {
    if (!logFilePath || logFilePath[0] == '\0') {
        return;
    }
#ifdef _XBOX
    EnsureLogCriticalSection();
    EnterCriticalSection(&g_logCs);
    EnsureLogDriveSymlinks();
#endif
    _snprintf(g_logPath, sizeof(g_logPath), "%s", logFilePath);
    g_logPath[sizeof(g_logPath) - 1] = '\0';
    // Guardar la carpeta activa del log para que el fallback NT escriba en la
    // misma unidad donde vive el plugin antes de probar Hdd/Usb/IntMu.
    {
        const size_t n = strlen(g_logPath);
        size_t cut = n;
        for (size_t i = n; i > 0u; --i) {
            if (g_logPath[i - 1u] == '\\' || g_logPath[i - 1u] == '/') {
                cut = i - 1u;
                break;
            }
        }
        if (cut >= sizeof(g_logAppsDir)) cut = sizeof(g_logAppsDir) - 1u;
        memcpy(g_logAppsDir, g_logPath, cut);
        g_logAppsDir[cut] = '\0';
    }
    EnsureParentDirs(g_logPath);

    // Rotacion: si el log supera 256 KB, se archiva y se empieza uno nuevo.
    // Asi los diagnosticos actuales nunca se pierden por un archivo gigante.
    {
        FILE* probe = fopen(g_logPath, "rb");
        if (probe) {
            fseek(probe, 0, SEEK_END);
            const long size = ftell(probe);
            fclose(probe);
            if (size > 262144L) {
#ifdef _XBOX
                ArchiveLog();
#else
                char oldPath[272];
                _snprintf(oldPath, sizeof(oldPath) - 1, "%s.old", g_logPath);
                oldPath[sizeof(oldPath) - 1] = '\0';
                remove(oldPath);
                rename(g_logPath, oldPath);
#endif
            }
        }
    }

    FILE* f = fopen(g_logPath, "ab");
    if (!f) {
        const char* drives[8];
        int driveCount = 0;
        char activeDrive[16];
        activeDrive[0] = '\0';
        if (g_logAppsDir[0] != '\0') {
            const char* colon = strchr(g_logAppsDir, ':');
            if (colon && (colon - g_logAppsDir) < (int)sizeof(activeDrive) - 1) {
                size_t dn = static_cast<size_t>(colon - g_logAppsDir) + 1u;
                memcpy(activeDrive, g_logAppsDir, dn);
                activeDrive[dn] = '\0';
                drives[driveCount++] = activeDrive;
            }
        }
        static const char* const kFallbackDrives[] = {
            "Hdd1:", "Hdd:", "Usb0:", "Usb1:", "Usb2:", "Usb3:", "IntMu:"
        };
        for (unsigned int di = 0; di < sizeof(kFallbackDrives) / sizeof(kFallbackDrives[0]) && driveCount < 8; ++di) {
            if (activeDrive[0] != '\0' && strcmp(activeDrive, kFallbackDrives[di]) == 0) continue;
            drives[driveCount++] = kFallbackDrives[di];
        }
        for (int di = 0; di < driveCount && !f; ++di) {
            char candidates[2][300];
            _snprintf(candidates[0], sizeof(candidates[0]) - 1,
                      "%s\\Apps\\AnyLink 360\\AnyLink360.log", drives[di]);
            candidates[0][sizeof(candidates[0]) - 1] = '\0';
            _snprintf(candidates[1], sizeof(candidates[1]) - 1,
                      "%s\\AnyLink360.log", drives[di]);
            candidates[1][sizeof(candidates[1]) - 1] = '\0';
            for (int ci = 0; ci < 2 && !f; ++ci) {
                EnsureParentDirs(candidates[ci]);
                FILE* fb = fopen(candidates[ci], "ab");
                if (fb) {
                    _snprintf(g_logPath, sizeof(g_logPath), "%s", candidates[ci]);
                    g_logPath[sizeof(g_logPath) - 1] = '\0';
                    f = fb;
                }
            }
        }
    }
    if (f) {
        fprintf(f, "\r\n=== AnyLink 360 Plugin iniciado (Standalone Retail) v%s [%s] build=%s ===\r\n",
                ANYLINK_RELEASE_VERSION_STR, kLogVariantName, ANYLINK_BUILD_ID);
        fflush(f);
        fclose(f);
    }
#ifdef _XBOX
    else {
        char hdr[220];
        int hlen = _snprintf(hdr, sizeof(hdr) - 1,
                             "\r\n=== AnyLink 360 Plugin iniciado (NT fallback) v%s [%s] build=%s ===\r\n",
                             ANYLINK_RELEASE_VERSION_STR, kLogVariantName, ANYLINK_BUILD_ID);
        if (hlen > 0) {
            if (hlen >= static_cast<int>(sizeof(hdr))) hlen = static_cast<int>(sizeof(hdr)) - 1;
            AppendRawNtLog(hdr, static_cast<ULONG>(hlen));
        }
    }
    LeaveCriticalSection(&g_logCs);
#endif
}

void LogStartWriter() {
#ifdef _XBOX
    if (g_logThread != NULL) return;
    EnsureLogCriticalSection();
    char* mem = static_cast<char*>(SysMem_Alloc(kLogRingBytes + kLogBatchBytes));
    if (!mem) {
        LogError("[LOG] Sin memoria para el hilo del registro; se sigue escribiendo al momento.");
        return;
    }
    g_ring.Init(mem, kLogRingBytes);
    g_batch = mem + kLogRingBytes;
    g_session.Init(kLogSessionBytes);
    g_writer.Init(kLogRotateBytes);
    KeInitializeEvent(&g_logEvent, 1u /* SynchronizationEvent */, FALSE);
    InterlockedExchange(&g_logStop, 0);
    __lwsync();
    DWORD status = 0u;
    g_logThread = WifiSys_StartThread(LogThreadProc, 0x8000u, &status);
    if (!g_logThread) {
        SysMem_Free(mem);
        LogError("[LOG] No se pudo crear el hilo del registro (0x%08X); se sigue escribiendo al momento.",
                 static_cast<unsigned>(status));
        return;
    }
    InterlockedExchange(&g_async, 1);
#endif
}

void LogFlush(unsigned long maxMs) {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_async, 0, 0) == 0) return;
    const DWORD start = AnyLink_NowMs();
    KeSetEvent(&g_logEvent, 0, FALSE);
    while ((g_ring.Used() != 0u || InterlockedCompareExchange(&g_writing, 0, 0) != 0) &&
           AnyLink_NowMs() - start < maxMs) {
        Sleep(5);
    }
#else
    (void)maxMs;
#endif
}

void LogStopWriter() {
#ifdef _XBOX
    if (g_logThread == NULL) return;
    g_logTick = NULL;
    LogFlush(1000u);
    InterlockedExchange(&g_async, 0);
    InterlockedExchange(&g_logStop, 1);
    KeSetEvent(&g_logEvent, 0, FALSE);
    WaitForSingleObject(g_logThread, 1500);
    CloseHandle(g_logThread);
    g_logThread = NULL;
    // El anillo no se libera: una linea a medio copiar en otro hilo aun lo toca.
#endif
}

void LogWake() {
#ifdef _XBOX
    if (InterlockedCompareExchange(&g_async, 0, 0) != 0) KeSetEvent(&g_logEvent, 0, FALSE);
#endif
}

void LogSetTick(void (*fn)(unsigned long nowMs)) {
#ifdef _XBOX
    g_logTick = fn;
#else
    (void)fn;
#endif
}

void LogInfo(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    WriteLogLine("INFO", fmt, args);
    va_end(args);
}

void LogError(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    WriteLogLine("ERROR", fmt, args);
    va_end(args);
}

void Cjk_FitConsole(wchar_t* text) {
#ifdef _XBOX
    // El idioma de Ajustes de la consola, que decide la fuente. XGetLanguage puede dar otro.
    static volatile LONG s_lang = -1;
    LONG lang = s_lang;
    if (lang < 0) {
        typedef NTSTATUS (__stdcall *GetSetting_t)(WORD category, WORD setting, PVOID out, WORD cb, PWORD got);
        HANDLE hKernel = NULL;
        GetSetting_t get = NULL;
        DWORD value = 0u;
        WORD got = 0u;
        lang = 0;
        if (XexGetModuleHandle("xboxkrnl.exe", &hKernel) == 0 && hKernel != NULL &&
            XexGetProcedureAddress(hKernel, 16, &get) == 0 && get != NULL &&     // ExGetXConfigSetting
            get(3, 9, &value, sizeof(value), &got) >= 0) {                       // usuario, idioma
            lang = static_cast<LONG>(value & 0xFFu);
        }
        InterlockedExchange(&s_lang, lang);
    }
    if (lang != CONSOLE_LANG_SCHINESE) Cjk_ToTraditional(text);
#else
    (void)text;
#endif
}

void ShowConsoleNotification(const wchar_t* message) {
#ifdef _XBOX
    if (!message || message[0] == L'\0') {
        return;
    }
    __try {
        HANDLE hXam = NULL;
        if (XexGetModuleHandle("xam.xex", &hXam) == 0 && hXam != NULL) {
            XNotifyQueueUI_t pfnNotify = NULL;
            // Ordinal 656 de xam.xex = XNotifyQueueUI (sin dependencia de xbdm ni JRPC2)
            if (XexGetProcedureAddress(hXam, 656, &pfnNotify) == 0 &&
                pfnNotify != NULL && MmIsAddressValid(reinterpret_cast<PVOID>(pfnNotify))) {
                // XAM puede leer el texto de forma asincrona: copiar a ring estatico.
                static wchar_t s_notifyRing[8][256];
                static volatile LONG s_notifyIdx = 0;
                const LONG idx = InterlockedIncrement(&s_notifyIdx) & 7;
                wchar_t* dst = s_notifyRing[idx];
                int i = 0;
                for (; i < 255 && message[i] != L'\0'; ++i) {
                    dst[i] = message[i];
                }
                dst[i] = L'\0';
                Cjk_FitConsole(dst);
                pfnNotify(14, 0xFFu, 2, dst, 0);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca permitir que una notificación bloquee o crashee la consola
    }
#else
    (void)message;
#endif
}
