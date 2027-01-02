// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager_update.h"
#include "manager_set.h"
#include "ui_msg.h"
#include "../src/anylink_ipc.h"
#include "../src/build_id.h"
#include "../src/launch_ini_editor.h"
#include "../src/file_txn.h"
#include "../src/common/semver.h"
#include "inc/bearssl_hash.h"

#include <xtl.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

void ManagerLog(const char* fmt, ...);

typedef struct _ANSI_STRING_XE {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_XE;

typedef struct _UNICODE_STRING_XE {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR  Buffer;
} UNICODE_STRING_XE;

typedef struct _LDR_ENTRY_XE {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InClosureOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID NtHeadersBase;
    PVOID ImageBase;
    DWORD SizeOfNtImage;
    UNICODE_STRING_XE FullDllName;
} LDR_ENTRY_XE, *PLDR_ENTRY_XE;

extern "C" {
    LONG __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    LONG __stdcall XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID* address);
}

namespace {

static volatile LONG g_progressValue = 0;
static volatile LONG g_busy = 0;
static volatile LONG g_lockState = 0;
static CRITICAL_SECTION g_lock;
static AnyLinkUpdateSnapshot g_snapshot;
static AnyLinkUpdateRequest g_request;
static MsetInfo g_info;
static MsetOffer g_offer;
static ReleaseTags g_tags;
static char g_pendingLaunchPath[260];
static volatile LONG g_pendingLaunch = 0;

// Los mensajes van por id (ui_msg.h): se traducen al dibujarlos.
#define SetErr UiMsgSet

static void TrimInPlace(char* s) {
    if (!s) return;
    char* p = s;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    if (p != s) memmove(s, p, strlen(p) + 1u);
    size_t n = strlen(s);
    while (n > 0u && (s[n - 1u] == ' ' || s[n - 1u] == '\t' ||
                      s[n - 1u] == '\r' || s[n - 1u] == '\n')) {
        s[--n] = '\0';
    }
}

static bool StartsWithNoCase(const char* s, const char* prefix) {
    if (!s || !prefix) return false;
    const size_t n = strlen(prefix);
    return _strnicmp(s, prefix, n) == 0;
}

static bool ContainsNoCase(const char* haystack, const char* needle) {
    if (!haystack || !needle) return false;
    const size_t n = strlen(needle);
    if (n == 0u) return true;
    for (const char* p = haystack; *p; ++p) {
        if (_strnicmp(p, needle, n) == 0) return true;
    }
    return false;
}

static bool FileExists(const char* path) {
    if (!path || !path[0]) return false;
    const DWORD attrs = GetFileAttributesA(path);
    return attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u;
}

static void NormalizePath(const char* in, char* out, size_t outCap) {
    if (!out || outCap < 2u) return;
    out[0] = '\0';
    if (!in) return;
    char tmp[520];
    _snprintf(tmp, sizeof(tmp) - 1u, "%s", in);
    tmp[sizeof(tmp) - 1u] = '\0';
    TrimInPlace(tmp);
    size_t n = strlen(tmp);
    if (n >= 2u && tmp[0] == '"' && tmp[n - 1u] == '"') {
        memmove(tmp, tmp + 1u, n - 2u);
        tmp[n - 2u] = '\0';
        n -= 2u;
    }
    for (size_t i = 0; i < n; ++i) {
        if (tmp[i] == '/') tmp[i] = '\\';
    }
    const char* p = tmp;
    if (StartsWithNoCase(p, "\\??\\")) p += 4;
    char mapped[520];
    if (StartsWithNoCase(p, "\\Device\\Harddisk0\\Partition1")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Hdd1:%s", p + 28);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "\\Device\\Mass0")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Usb0:%s", p + 13);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "\\Device\\Mass1")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Usb1:%s", p + 13);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "\\Device\\Mass2")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Usb2:%s", p + 13);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "\\Device\\Mass3")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Usb3:%s", p + 13);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "\\Device\\BuiltInMuSfc")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "IntMu:%s", p + 20);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "\\Device\\BuiltInMuMmcStorage")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "IntMu:%s", p + 27);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "Hdd:\\")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Hdd1:%s", p + 4);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    } else if (StartsWithNoCase(p, "Usb:\\")) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Usb0:%s", p + 4);
        mapped[sizeof(mapped) - 1u] = '\0';
        p = mapped;
    }
    _snprintf(out, outCap - 1u, "%s", p);
    out[outCap - 1u] = '\0';
}

static void DirName(const char* path, char* out, size_t outCap) {
    if (!out || outCap < 2u) return;
    out[0] = '\0';
    if (!path) return;
    char tmp[520];
    _snprintf(tmp, sizeof(tmp) - 1u, "%s", path);
    tmp[sizeof(tmp) - 1u] = '\0';
    char* last = NULL;
    for (char* p = tmp; *p; ++p) {
        if (*p == '\\' || *p == '/') last = p;
    }
    if (!last) return;
    size_t n = static_cast<size_t>(last - tmp);
    if (n == 2u && tmp[1] == ':') n = 3u;
    if (n >= outCap) n = outCap - 1u;
    memcpy(out, tmp, n);
    out[n] = '\0';
}

static void JoinPath(const char* dir, const char* leaf, char* out, size_t outCap) {
    if (!out || outCap < 2u) return;
    if (!dir || !dir[0]) {
        _snprintf(out, outCap - 1u, "%s", leaf ? leaf : "");
        out[outCap - 1u] = '\0';
        return;
    }
    const size_t n = strlen(dir);
    const bool hasSep = (n > 0u && (dir[n - 1u] == '\\' || dir[n - 1u] == '/'));
    _snprintf(out, outCap - 1u, "%s%s%s", dir, hasSep ? "" : "\\", leaf ? leaf : "");
    out[outCap - 1u] = '\0';
}

static bool SamePath(const char* a, const char* b) {
    if (!a || !b) return false;
    return _stricmp(a, b) == 0;
}

static void DeleteIfExists(const char* path) {
    if (path && path[0]) DeleteFileA(path);
}

static bool Sha256File(const char* path, char outHex[65]) {
    if (!outHex) return false;
    outHex[0] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    br_sha256_context ctx;
    br_sha256_init(&ctx);
    unsigned char buf[16384];
    for (;;) {
        const size_t n = fread(buf, 1u, sizeof(buf), f);
        if (n == 0u) break;
        br_sha256_update(&ctx, buf, n);
    }
    const bool readOk = !ferror(f);
    fclose(f);
    if (!readOk) return false;
    unsigned char digest[32];
    br_sha256_out(&ctx, digest);
    static const char kHex[] = "0123456789abcdef";
    for (int i = 0; i < 32; ++i) {
        outHex[i * 2] = kHex[digest[i] >> 4];
        outHex[i * 2 + 1] = kHex[digest[i] & 15];
    }
    outHex[64] = '\0';
    return true;
}

static bool FindBytes(const unsigned char* data, size_t size, const char* needle, size_t& offset) {
    if (!data || !needle) return false;
    const size_t n = strlen(needle);
    if (n == 0u || size < n) return false;
    for (size_t i = 0; i + n <= size; ++i) {
        if (memcmp(data + i, needle, n) == 0) {
            offset = i;
            return true;
        }
    }
    return false;
}

static void ReadMarker(const unsigned char* data, size_t got, const char* key, char* out, size_t cap) {
    size_t off = 0u, j = 0u;
    if (FindBytes(data, got, key, off)) {
        off += strlen(key);
        for (; j + 1u < cap && off + j < got; ++j) {
            const unsigned char c = data[off + j];
            if (c <= ' ' || c > '~' || c == ',' || c == ']') break;
            out[j] = static_cast<char>(c);
        }
    }
    out[j] = '\0';
}

static const char* const kManagerCandidates[] = {
    "Hdd1:\\Apps\\AnyLink 360 Manager\\default.xex",
    "Usb0:\\Apps\\AnyLink 360 Manager\\default.xex",
    "Usb1:\\Apps\\AnyLink 360 Manager\\default.xex",
    "Usb2:\\Apps\\AnyLink 360 Manager\\default.xex",
    "Usb3:\\Apps\\AnyLink 360 Manager\\default.xex",
    "Hdd1:\\Apps\\AnyLink 360 Manager\\AnyLink360_Manager.xex",
    "Usb0:\\Apps\\AnyLink 360 Manager\\AnyLink360_Manager.xex",
    "Usb1:\\Apps\\AnyLink 360 Manager\\AnyLink360_Manager.xex",
    "Usb2:\\Apps\\AnyLink 360 Manager\\AnyLink360_Manager.xex",
    "Usb3:\\Apps\\AnyLink 360 Manager\\AnyLink360_Manager.xex",
    "Hdd1:\\Apps\\AnyLink 360\\default.xex",
    "Usb0:\\Apps\\AnyLink 360\\default.xex",
    "Usb1:\\Apps\\AnyLink 360\\default.xex",
    "Usb2:\\Apps\\AnyLink 360\\default.xex",
    "Usb3:\\Apps\\AnyLink 360\\default.xex",
    "Hdd1:\\Apps\\AnyLink 360\\AnyLink360_Manager.xex",
    "Usb0:\\Apps\\AnyLink 360\\AnyLink360_Manager.xex",
    "Usb1:\\Apps\\AnyLink 360\\AnyLink360_Manager.xex",
    "Usb2:\\Apps\\AnyLink 360\\AnyLink360_Manager.xex",
    "Usb3:\\Apps\\AnyLink 360\\AnyLink360_Manager.xex",
    "Hdd1:\\AnyLink360_Manager.xex",
    "Usb0:\\AnyLink360_Manager.xex",
    "Usb1:\\AnyLink360_Manager.xex",
    "Usb2:\\AnyLink360_Manager.xex",
    "Usb3:\\AnyLink360_Manager.xex",
    "IntMu:\\Apps\\AnyLink 360 Manager\\default.xex",
    "IntMu:\\Apps\\AnyLink 360\\default.xex",
    "IntMu:\\Apps\\AnyLink 360\\AnyLink360_Manager.xex",
    "IntMu:\\AnyLink360_Manager.xex"
};

static bool AnsiImageToPath(ANSI_STRING_XE* s, char* out, size_t outCap) {
    if (!s || !out || outCap < 2u) return false;
    if (!s->Buffer) return false;
    const unsigned int len = s->Length;
    if (len == 0u || len > s->MaximumLength || len >= 520u) return false;
    char tmp[520];
    memcpy(tmp, s->Buffer, len);
    tmp[len] = '\0';
    NormalizePath(tmp, out, outCap);
    return FileExists(out);
}

// La ruta se consulta una vez por segundo mientras no hay plugin: se anota solo
// la primera vez o cuando cambia (#64 llenaba el log).
static void LogSelfPathOnChange(const char* source, const char* path) {
    static char s_last[520] = "";
    if (strcmp(s_last, path) == 0) return;
    _snprintf(s_last, sizeof(s_last) - 1u, "%s", path);
    s_last[sizeof(s_last) - 1u] = '\0';
    ManagerLog("[UPDATE] Ruta del Manager (%s): %s", source, path);
}

static bool GetSelfPathFromXeImage(char* out, size_t outCap) {
    HANDLE hKernel = NULL;
    static const char* kKernelNames[] = { "xboxkrnl.exe", "xboxkrnl", "XboxKrnl.exe" };
    for (size_t i = 0; i < sizeof(kKernelNames) / sizeof(kKernelNames[0]); ++i) {
        hKernel = NULL;
        if (XexGetModuleHandle(kKernelNames[i], &hKernel) == 0 && hKernel) break;
    }
    if (!hKernel) return false;
    void* data = NULL;
    if (XexGetProcedureAddress(hKernel, 326u, &data) != 0 || !data) return false;
    __try {
        // La exportacion 326 es un ANSI_STRING. Algunas builds antiguas la
        // exponen como puntero al ANSI_STRING; se prueban ambas formas.
        ANSI_STRING_XE* s = reinterpret_cast<ANSI_STRING_XE*>(data);
        if (AnsiImageToPath(s, out, outCap)) {
            LogSelfPathOnChange("XeImageFileName", out);
            return true;
        }
        ANSI_STRING_XE** pp = reinterpret_cast<ANSI_STRING_XE**>(data);
        if (pp && *pp && AnsiImageToPath(*pp, out, outCap)) {
            LogSelfPathOnChange("XeImageFileName*", out);
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

static bool GetSelfPathFromLdr(char* out, size_t outCap) {
    static const char* kNames[] = {
        "default.xex",
        "AnyLink360Manager.xex",
        "AnyLink360_Manager.xex",
        "AnyLink360_Manager_update.xex"
    };
    HANDLE handles[4] = { NULL, NULL, NULL, NULL };
    for (int i = 0; i < 4; ++i) {
        XexGetModuleHandle(kNames[i], &handles[i]);
    }
    for (int i = 0; i < 4; ++i) {
        if (!handles[i]) continue;
        __try {
            PLDR_ENTRY_XE ldr = reinterpret_cast<PLDR_ENTRY_XE>(handles[i]);
            if (!ldr->FullDllName.Buffer) continue;
            const unsigned int chars = ldr->FullDllName.Length / sizeof(wchar_t);
            if (chars == 0u || chars >= 520u) continue;
            char tmp[520];
            unsigned int j = 0u;
            for (; j < chars; ++j) {
                const wchar_t c = ldr->FullDllName.Buffer[j];
                if (!c) break;
                tmp[j] = (c < 0x80) ? static_cast<char>(c) : '?';
            }
            tmp[j] = '\0';
            NormalizePath(tmp, out, outCap);
            if (FileExists(out)) {
                LogSelfPathOnChange("LDR", out);
                return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}

static bool GetSelfPath(char* out, size_t outCap) {
    if (!out || outCap < 2u) return false;
    out[0] = '\0';
    if (GetSelfPathFromXeImage(out, outCap)) return true;
    if (GetSelfPathFromLdr(out, outCap)) return true;
    for (size_t i = 0; i < sizeof(kManagerCandidates) / sizeof(kManagerCandidates[0]); ++i) {
        char p[260];
        NormalizePath(kManagerCandidates[i], p, sizeof(p));
        if (FileExists(p)) {
            _snprintf(out, outCap - 1u, "%s", p);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    return false;
}

static bool FindPluginPathInLaunchIni(char* out, size_t outCap) {
    static const char* kLaunchIniPaths[] = {
        "Hdd1:\\launch.ini",
        "Hdd:\\launch.ini",
        "Usb0:\\launch.ini",
        "Usb1:\\launch.ini",
        "Usb2:\\launch.ini",
        "Usb3:\\launch.ini",
        "Usb:\\launch.ini",
        "IntMu:\\launch.ini"
    };
    for (size_t i = 0; i < sizeof(kLaunchIniPaths) / sizeof(kLaunchIniPaths[0]); ++i) {
        char iniPath[260];
        NormalizePath(kLaunchIniPaths[i], iniPath, sizeof(iniPath));
        FILE* f = fopen(iniPath, "rb");
        if (!f) continue;
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            TrimInPlace(line);
            if (!line[0] || line[0] == ';' || line[0] == '#') continue;
            if (!ContainsNoCase(line, "anylink")) continue;
            char* eq = strchr(line, '=');
            if (!eq) continue;
            char* val = eq + 1;
            TrimInPlace(val);
            if (ContainsNoCase(val, "manager")) continue;
            if (!ContainsNoCase(val, ".xex")) continue;
            char candidate[520];
            NormalizePath(val, candidate, sizeof(candidate));
            if (FileExists(candidate)) {
                _snprintf(out, outCap - 1u, "%s", candidate);
                out[outCap - 1u] = '\0';
                fclose(f);
                return true;
            }
        }
        fclose(f);
    }
    return false;
}

static bool FindPluginPathInPploaderIni(char* out, size_t outCap) {
    // pploader carga este archivo desde la raiz de USB (prioridad) o HDD.
    static const char* kIniPaths[] = {
        "Usb0:\\pploader.ini",
        "Usb:\\pploader.ini",
        "Usb1:\\pploader.ini",
        "Usb2:\\pploader.ini",
        "Usb3:\\pploader.ini",
        "Hdd1:\\pploader.ini",
        "Hdd:\\pploader.ini",
        "IntMu:\\pploader.ini"
    };
    for (size_t i = 0; i < sizeof(kIniPaths) / sizeof(kIniPaths[0]); ++i) {
        char iniPath[260];
        NormalizePath(kIniPaths[i], iniPath, sizeof(iniPath));
        FILE* f = fopen(iniPath, "rb");
        if (!f) continue;
        char line[512];
        bool inPlugins = false;
        while (fgets(line, sizeof(line), f)) {
            TrimInPlace(line);
            if (!line[0] || line[0] == ';' || line[0] == '#') continue;
            if (line[0] == '[') {
                char* close = strchr(line + 1, ']');
                if (!close) { inPlugins = false; continue; }
                *close = '\0';
                char* section = line + 1;
                TrimInPlace(section);
                inPlugins = _stricmp(section, "Plugins") == 0;
                continue;
            }
            if (!inPlugins) continue;
            if (_strnicmp(line, "Plugin", 6) != 0) continue;
            if (!ContainsNoCase(line, "anylink")) continue;
            if (!ContainsNoCase(line, ".xex")) continue;
            char* eq = strchr(line, '=');
            if (!eq) continue;
            char* val = eq + 1;
            TrimInPlace(val);
            char* comment = strpbrk(val, ";#");
            if (comment) *comment = '\0';
            TrimInPlace(val);
            if (ContainsNoCase(val, "manager")) continue;
            char candidate[520];
            NormalizePath(val, candidate, sizeof(candidate));
            if (FileExists(candidate)) {
                _snprintf(out, outCap - 1u, "%s", candidate);
                out[outCap - 1u] = '\0';
                fclose(f);
                return true;
            }
        }
        fclose(f);
    }
    return false;
}

static bool GetDrivePrefix(const char* path, char* out, size_t outCap) {
    if (!path || !out || outCap < 4u) return false;
    out[0] = '\0';
    const char* colon = strchr(path, ':');
    if (!colon) return false;
    const size_t n = static_cast<size_t>(colon - path) + 1u;
    if (n < 2u || n >= outCap) return false;
    for (size_t i = 0; i < n - 1u; ++i) {
        const char c = path[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9'))) return false;
    }
    memcpy(out, path, n);
    out[n] = '\0';
    return true;
}

static bool FindPluginPathOnDrive(const char* drive, char* out, size_t outCap) {
    if (!drive || !drive[0]) return false;
    static const char* const kRels[] = {
        "AnyLink360.xex",
        "Plugins\\AnyLink360.xex",
        "Apps\\AnyLink 360\\AnyLink360.xex",
        "DashLaunch\\Plugins\\AnyLink360.xex",
        "PeerPressure\\AnyLink360.xex",
        "PeerPressure\\AnyLink360_PeerPressure.xex",
        "AnyLink360_RGH.xex",
        "AnyLink360_XeUnshackle.xex"
    };
    for (size_t i = 0; i < sizeof(kRels) / sizeof(kRels[0]); ++i) {
        char p[260];
        _snprintf(p, sizeof(p) - 1u, "%s\\%s", drive, kRels[i]);
        p[sizeof(p) - 1u] = '\0';
        if (FileExists(p)) {
            _snprintf(out, outCap - 1u, "%s", p);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    return false;
}

static bool FindPluginPath(char* out, size_t outCap, bool preferPploader) {
    // Manda el ini que lee el cargador; despues, la unidad del Manager y las rutas de siempre.
    if (preferPploader) {
        if (FindPluginPathInPploaderIni(out, outCap)) return true;
        if (FindPluginPathInLaunchIni(out, outCap)) return true;
    } else {
        if (FindPluginPathInLaunchIni(out, outCap)) return true;
        if (FindPluginPathInPploaderIni(out, outCap)) return true;
    }
    char selfPath[260];
    if (GetSelfPath(selfPath, sizeof(selfPath))) {
        char drive[16];
        if (GetDrivePrefix(selfPath, drive, sizeof(drive))) {
            if (FindPluginPathOnDrive(drive, out, outCap)) return true;
        }
    }
    static const char* kCandidates[] = {
        "Hdd1:\\AnyLink360.xex",
        "Hdd:\\AnyLink360.xex",
        "Usb0:\\AnyLink360.xex",
        "Usb1:\\AnyLink360.xex",
        "Usb2:\\AnyLink360.xex",
        "Usb3:\\AnyLink360.xex",
        "Hdd1:\\AnyLink360_RGH.xex",
        "Hdd1:\\AnyLink360_RGH_JTAG.xex",
        "Hdd1:\\AnyLink360_XeUnshackle.xex",
        "Usb0:\\AnyLink360_RGH.xex",
        "Usb0:\\AnyLink360_RGH_JTAG.xex",
        "Usb0:\\AnyLink360_XeUnshackle.xex",
        "Hdd1:\\Plugins\\AnyLink360.xex",
        "Usb0:\\Plugins\\AnyLink360.xex",
        "Hdd1:\\DashLaunch\\Plugins\\AnyLink360.xex",
        "Usb0:\\DashLaunch\\Plugins\\AnyLink360.xex",
        "Hdd1:\\Apps\\AnyLink 360\\AnyLink360.xex",
        "Usb0:\\Apps\\AnyLink 360\\AnyLink360.xex",
        "Hdd1:\\PeerPressure\\AnyLink360.xex",
        "Usb0:\\PeerPressure\\AnyLink360.xex",
        "Hdd1:\\PeerPressure\\AnyLink360_PeerPressure.xex",
        "Usb0:\\PeerPressure\\AnyLink360_PeerPressure.xex",
        "Usb1:\\AnyLink360.xex",
        "Usb1:\\Plugins\\AnyLink360.xex",
        "Usb2:\\AnyLink360.xex",
        "Usb2:\\Plugins\\AnyLink360.xex",
        "Usb3:\\AnyLink360.xex",
        "Usb3:\\Plugins\\AnyLink360.xex",
        "Usb1:\\AnyLink360_RGH.xex",
        "Usb1:\\AnyLink360_XeUnshackle.xex",
        "IntMu:\\AnyLink360.xex",
        "IntMu:\\Plugins\\AnyLink360.xex"
    };
    for (size_t i = 0; i < sizeof(kCandidates) / sizeof(kCandidates[0]); ++i) {
        char p[260];
        NormalizePath(kCandidates[i], p, sizeof(p));
        if (FileExists(p)) {
            _snprintf(out, outCap - 1u, "%s", p);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    return false;
}

static bool ReadIniValue(const char* file, const char* key, char* out, size_t outCap) {
    if (!file || !key || !out || outCap < 2u) return false;
    out[0] = '\0';
    FILE* f = fopen(file, "rb");
    if (!f) return false;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        TrimInPlace(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char* k = line;
        char* v = eq + 1;
        TrimInPlace(k);
        TrimInPlace(v);
        if (_stricmp(k, key) == 0) {
            _snprintf(out, outCap - 1u, "%s", v);
            out[outCap - 1u] = '\0';
            fclose(f);
            return true;
        }
    }
    fclose(f);
    return false;
}

static void SetProgressValue(long value) {
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    InterlockedExchange(&g_progressValue, value);
}

static void EnsureUpdateLock() {
    if (InterlockedCompareExchange(&g_lockState, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        memset(&g_snapshot, 0, sizeof(g_snapshot));
        InterlockedExchange(&g_lockState, 2);
    } else {
        while (InterlockedCompareExchange(&g_lockState, 0, 0) != 2) Sleep(1);
    }
}

static void SetSnapshotState(unsigned long state, const char* message) {
    EnsureUpdateLock();
    EnterCriticalSection(&g_lock);
    g_snapshot.state = state;
    if (message) {
        _snprintf(g_snapshot.message, sizeof(g_snapshot.message) - 1u, "%s", message);
        g_snapshot.message[sizeof(g_snapshot.message) - 1u] = '\0';
    } else {
        g_snapshot.message[0] = '\0';
    }
    LeaveCriticalSection(&g_lock);
}

static void SetSnapshotMsg(unsigned long state, int id, const char* data = "") {
    char msg[320];
    UiMsgSet(msg, sizeof(msg), id, data);
    SetSnapshotState(state, msg);
}

// Mensaje ya codificado para pasarlo como dato o como error (ver ui_msg.h).
struct MsgArg {
    char s[64];
    explicit MsgArg(int id, const char* data = "") { UiMsgSet(s, sizeof(s), id, data); }
};

// stage ya verificado -> target, conservando target.bak (6.0 fase 7: el destino
// no se abre para escribir; ver file_txn.h).
static bool ReplaceFileSafely(const char* stage, const char* target,
                              const char* expectedSha, char* err, size_t errCap) {
    char sha[65];
    if (!FileExists(stage) || !Sha256File(stage, sha) || _stricmp(sha, expectedSha) != 0) {
        SetErr(err, errCap, MT_M_SHA_UNTOUCHED);
        return false;
    }
    FileTxnFs fs;
    const TxnResult r = FileTxn_Replace(fs, stage, target, true);
    if (r != TXN_OK) {
        SetErr(err, errCap, MT_M_REPLACE_FAIL, target, TxnResultName(r));
        return false;
    }
    return true;
}

static bool ApplySelfUpdateFailure(const char* message, char* outMessage, size_t outCap) {
    EnsureUpdateLock();
    EnterCriticalSection(&g_lock);
    _snprintf(g_snapshot.message, sizeof(g_snapshot.message) - 1u, "%s", message);
    g_snapshot.message[sizeof(g_snapshot.message) - 1u] = '\0';
    g_snapshot.state = ANYLINK_UPDATE_ERROR;
    LeaveCriticalSection(&g_lock);
    if (outMessage && outCap > 0u) {
        _snprintf(outMessage, outCap - 1u, "%s", message);
        outMessage[outCap - 1u] = '\0';
    }
    return false;
}

static void OnProgress(unsigned long pct, int id, const char* data, void*) {
    SetProgressValue(static_cast<long>(pct));
    static int s_id = 0;
    static char s_data[64];
    if (id == s_id && strncmp(s_data, data ? data : "", sizeof(s_data) - 1u) == 0 && pct > 9u) return;
    s_id = id;
    _snprintf(s_data, sizeof(s_data) - 1u, "%s", data ? data : "");
    s_data[sizeof(s_data) - 1u] = '\0';
    SetSnapshotMsg(id == MT_M_SET_DOWNLOADING ? ANYLINK_UPDATE_DOWNLOADING : ANYLINK_UPDATE_INSTALLING, id, s_data);
}

static void PublishInfo(const MsetInfo& in) {
    EnterCriticalSection(&g_lock);
    g_info = in;
    LeaveCriticalSection(&g_lock);
}

static void Confirm(int op, const char* msg) {
    EnterCriticalSection(&g_lock);
    g_snapshot.confirmOp = op;
    strcpy(g_snapshot.confirmTag, op == ANYLINK_UPDATE_OP_INSTALL ? g_request.tag : "");
    LeaveCriticalSection(&g_lock);
    SetSnapshotState(ANYLINK_UPDATE_CONFIRM, msg);
}

// Mira y decide; no escribe nada. El resultado se confirma en pantalla.
static void DoCheck(const AnyLinkUpdateRequest& rq, const MsetInfo& in) {
    char msg[320], kb[16];
    MsetOffer offer;
    msg[0] = '\0';
    SetSnapshotMsg(ANYLINK_UPDATE_CHECKING, MT_M_UPD_CHECKING);
    if (!in.plugin[0]) { SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_NO_PLUGIN); return; }
    if (in.choice.kind == HACK_UNKNOWN) { SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_NO_VARIANT); return; }
    int source = rq.tag[0] ? MSET_TAG : MSET_LATEST;
    bool ok = ManagerSet_Check(in, source, rq.tag, offer, msg, sizeof(msg));
    // Falta algo de la version puesta y la publicada no es mas nueva: se completa con la suya.
    if (source == MSET_LATEST && !in.whole && (!ok || offer.verdict != UPD_NEWER) && (!ok || offer.verdict != UPD_SAME)) {
        MsetOffer own;
        char other[320];
        if (ManagerSet_Check(in, MSET_OWN, "", own, other, sizeof(other))) { offer = own; ok = true; source = MSET_OWN; }
        else if (!ok) { SetSnapshotState(ANYLINK_UPDATE_ERROR, msg); return; }
        else { UiMsgSet(msg, sizeof(msg), MT_M_SET_NOT_PUBLISHED, ANYLINK_RELEASE_VERSION_STR); SetSnapshotState(ANYLINK_UPDATE_ERROR, msg); return; }
    }
    if (!ok) { SetSnapshotState(ANYLINK_UPDATE_ERROR, msg); return; }
    EnterCriticalSection(&g_lock);
    g_offer = offer;
    g_snapshot.offerSource = source;
    _snprintf(g_snapshot.latestVersionText, sizeof(g_snapshot.latestVersionText) - 1u, "%s", offer.version);
    LeaveCriticalSection(&g_lock);
    SetProgressValue(100);
    _snprintf(kb, sizeof(kb) - 1u, "%lu", offer.kb / 1024ul + 1ul);
    kb[sizeof(kb) - 1u] = '\0';
    if (source == MSET_TAG) {
        if (offer.verdict == UPD_TOO_OLD) UiMsgSet(msg, sizeof(msg), MT_M_SET_TOO_OLD, offer.version);
        else {
            UiMsgSet(msg, sizeof(msg), offer.verdict == UPD_NEWER ? MT_M_SET_NEW : MT_M_SET_DOWN_ASK, in.version, offer.version,
                     Hack_VariantKey(in.choice.kind), kb);
            Confirm(ANYLINK_UPDATE_OP_INSTALL, msg);
            return;
        }
        SetSnapshotState(ANYLINK_UPDATE_ERROR, msg);
        return;
    }
    switch (offer.verdict) {
        case UPD_NEWER:
            UiMsgSet(msg, sizeof(msg), MT_M_SET_NEW, in.version, offer.version, Hack_VariantKey(in.choice.kind), kb);
            Confirm(ANYLINK_UPDATE_OP_INSTALL, msg);
            return;
        case UPD_SAME:
            if (in.whole && in.pluginHack == in.choice.kind) { SetSnapshotMsg(ANYLINK_UPDATE_UP_TO_DATE, MT_M_UPD_LATEST, in.version); return; }
            UiMsgSet(msg, sizeof(msg), MT_M_SET_FIX, offer.version, kb);
            Confirm(ANYLINK_UPDATE_OP_INSTALL, msg);
            return;
        case UPD_CHANNEL_OFF: SetSnapshotMsg(ANYLINK_UPDATE_UP_TO_DATE, MT_M_SET_IS_TEST, offer.version); return;
        case UPD_TOO_OLD:     SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_SET_TOO_OLD, offer.version); return;
        case UPD_OLDER:       SetSnapshotMsg(ANYLINK_UPDATE_UP_TO_DATE, MT_M_SET_OLDER, offer.version); return;
        default:              SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_SET_NO_LIST, offer.version); return;
    }
}

static void SetLaunch(const char* path) {
    EnterCriticalSection(&g_lock);
    _snprintf(g_pendingLaunchPath, sizeof(g_pendingLaunchPath) - 1u, "%s", path);
    g_pendingLaunchPath[sizeof(g_pendingLaunchPath) - 1u] = '\0';
    LeaveCriticalSection(&g_lock);
    InterlockedExchange(&g_pendingLaunch, 1);
}

static void Finish(int done, const char* msg, const char* launch) {
    char text[400];
    ManagerLog("[UPDATE] fin=%d %s", done, UiMsgLog(msg, text, sizeof(text)));
    SetProgressValue(done == MSET_FAILED ? 0 : 100);
    if (done == MSET_RELAUNCH) {
        SetSnapshotState(ANYLINK_UPDATE_READY, msg);
        SetLaunch(launch);
        return;
    }
    SetSnapshotState(done == MSET_FAILED ? ANYLINK_UPDATE_ERROR
                     : done == MSET_DONE ? ANYLINK_UPDATE_DONE_REBOOT : ANYLINK_UPDATE_UP_TO_DATE, msg);
}

static DWORD WINAPI UpdateThreadProc(LPVOID /*param*/) {
    AnyLinkUpdateRequest* rq = NULL;
    MsetInfo* in = NULL;
    __try {
        rq = static_cast<AnyLinkUpdateRequest*>(malloc(sizeof(*rq)));
        in = static_cast<MsetInfo*>(malloc(sizeof(*in)));
        if (!rq || !in) { SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_INTERNAL); return 0; }
        EnterCriticalSection(&g_lock);
        *rq = g_request;
        LeaveCriticalSection(&g_lock);
        char msg[320], launch[260];
        msg[0] = launch[0] = '\0';
        const MsetProgress p = { OnProgress, NULL };
        bool finished = false;
        if (rq->op == ANYLINK_UPDATE_OP_RESUME) {
            char self[260];
            GetSelfPath(self, sizeof(self));
            const int done = ManagerSet_Resume(self, p, msg, sizeof(msg), launch, sizeof(launch));
            if (msg[0]) Finish(done, msg, launch);
            else SetSnapshotState(ANYLINK_UPDATE_IDLE, "");
            if (done == MSET_RELAUNCH) return 0;
            finished = done == MSET_DONE;
        }
        ManagerSet_Scan(rq->path, rq->variant, *in);
        if (finished) ManagerSet_DropTemps(*in);
        PublishInfo(*in);
        if (rq->op == ANYLINK_UPDATE_OP_SCAN) {
            SetSnapshotState(ANYLINK_UPDATE_IDLE, "");
        } else if (rq->op == ANYLINK_UPDATE_OP_CHECK) {
            DoCheck(*rq, *in);
        } else if (rq->op == ANYLINK_UPDATE_OP_LIST) {
            SetSnapshotMsg(ANYLINK_UPDATE_CHECKING, MT_M_UPD_CHECKING);
            ReleaseTags tags, older;
            if (!ManagerSet_ListTags(in->channel, tags, msg, sizeof(msg))) SetSnapshotState(ANYLINK_UPDATE_ERROR, msg);
            else {
                older.count = 0;
                for (int i = 0; i < tags.count; ++i) {
                    if (Update_Decide(in->version, in->build, tags.tag[i], "", "", UPD_CHANNEL_TEST) == UPD_OLDER) strcpy(older.tag[older.count++], tags.tag[i]);
                }
                EnterCriticalSection(&g_lock);
                g_tags = older;
                LeaveCriticalSection(&g_lock);
                SetSnapshotMsg(ANYLINK_UPDATE_IDLE, older.count ? MT_M_SET_PICK : MT_M_SET_NO_OLDER);
            }
        } else if (rq->op == ANYLINK_UPDATE_OP_BACK_ASK) {
            if (!in->backVersion[0]) SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_SET_NO_BACK);
            else { UiMsgSet(msg, sizeof(msg), MT_M_SET_BACK_ASK, in->backVersion); Confirm(ANYLINK_UPDATE_OP_BACK, msg); }
        } else if (rq->op == ANYLINK_UPDATE_OP_BACK) {
            const int done = ManagerSet_GoBack(*in, msg, sizeof(msg), launch, sizeof(launch));
            Finish(done, msg, launch);
            if (done == MSET_RELAUNCH) return 0;
        } else if (rq->op == ANYLINK_UPDATE_OP_INSTALL) {
            if (!in->plugin[0]) SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_NO_PLUGIN);
            else if (in->choice.kind == HACK_UNKNOWN) SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_NO_VARIANT);
            else {
                static MsetInstall ins;
                memset(&ins, 0, sizeof(ins));
                strcpy(ins.root, in->root);
                strcpy(ins.plugin, in->plugin);
                ins.hack = in->choice.kind;
                EnterCriticalSection(&g_lock);
                ins.source = rq->tag[0] ? MSET_TAG : g_snapshot.offerSource;
                strcpy(ins.tag, rq->tag);
                strcpy(ins.expectBuild, g_offer.build);
                LeaveCriticalSection(&g_lock);
                const int done = ManagerSet_Install(*in, ins, p, msg, sizeof(msg), launch, sizeof(launch), NULL);
                Finish(done, msg, launch);
                if (done == MSET_RELAUNCH) return 0;
                ManagerSet_Scan(rq->path, rq->variant, *in);
                PublishInfo(*in);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ManagerLog("[UPDATE] excepcion 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_INTERNAL);
    }
    free(rq);
    free(in);
    InterlockedExchange(&g_busy, 0);
    return 0;
}

} // namespace

void AnyLinkUpdate_Init() {
    EnsureUpdateLock();
}

void AnyLinkUpdate_GetSnapshot(AnyLinkUpdateSnapshot& out) {
    EnsureUpdateLock();
    EnterCriticalSection(&g_lock);
    out = g_snapshot;
    LeaveCriticalSection(&g_lock);
    out.progress = static_cast<unsigned long>(InterlockedCompareExchange(&g_progressValue, 0, 0));
}

bool AnyLinkUpdate_IsBusy() {
    return InterlockedCompareExchange(&g_busy, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_pendingLaunch, 0, 0) != 0;
}

bool AnyLinkUpdate_HasPendingLaunch() {
    return InterlockedCompareExchange(&g_pendingLaunch, 0, 0) != 0;
}

void AnyLinkUpdate_GetInfo(MsetInfo& out) {
    EnsureUpdateLock();
    EnterCriticalSection(&g_lock);
    out = g_info;
    LeaveCriticalSection(&g_lock);
}

void AnyLinkUpdate_SetLaunch(const char* path) {
    EnsureUpdateLock();
    SetLaunch(path);
}

void AnyLinkUpdate_GetTags(ReleaseTags& out) {
    EnsureUpdateLock();
    EnterCriticalSection(&g_lock);
    out = g_tags;
    LeaveCriticalSection(&g_lock);
}

void AnyLinkUpdate_NormalizePath(const char* in, char* out, size_t cap) { NormalizePath(in, out, cap); }

bool AnyLinkUpdate_FindPlugin(char* out, size_t cap, bool preferPploader) {
    out[0] = '\0';
    return FindPluginPath(out, cap, preferPploader);
}

bool AnyLinkUpdate_ReadMarkers(const char* path, int& hack, char* version, size_t versionCap, char* build, size_t buildCap) {
    hack = HACK_UNKNOWN;
    version[0] = build[0] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    const long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* data = sz > 0 && sz <= 8 * 1024 * 1024 ? static_cast<unsigned char*>(malloc(static_cast<size_t>(sz))) : NULL;
    const size_t got = data ? fread(data, 1u, static_cast<size_t>(sz), f) : 0u;
    fclose(f);
    if (data && got == static_cast<size_t>(sz)) {
        char v[24];
        ReadMarker(data, got, "ANYLINK_BUILD_VARIANT=", v, sizeof(v));
        if (strncmp(v, "PEERPRESSURE", 12u) == 0) hack = HACK_PEERPRESSURE;
        else if (strncmp(v, "RGH", 3u) == 0) hack = HACK_RGH;
        else if (strncmp(v, "XE", 2u) == 0) hack = HACK_ABADAVATAR;
        ReadMarker(data, got, "ANYLINK_RELEASE_VERSION=", version, versionCap);
        ReadMarker(data, got, "ANYLINK_BUILD_ID=", build, buildCap);
    }
    free(data);
    return hack != HACK_UNKNOWN || version[0] != '\0';
}

bool AnyLinkUpdate_GetManagerPath(char* out, size_t outCap) {
    if (!out || outCap < 2u) return false;
    out[0] = '\0';
    return GetSelfPath(out, outCap);
}

bool AnyLinkUpdate_Start(const AnyLinkUpdateRequest& rq) {
    EnsureUpdateLock();
    if (InterlockedCompareExchange(&g_pendingLaunch, 0, 0) != 0 || InterlockedCompareExchange(&g_busy, 1, 0) != 0) return false;
    EnterCriticalSection(&g_lock);
    g_request = rq;
    if (rq.op != ANYLINK_UPDATE_OP_SCAN) UiMsgSet(g_snapshot.message, sizeof(g_snapshot.message), MT_M_UPD_STARTING);
    g_snapshot.state = ANYLINK_UPDATE_CHECKING;
    g_snapshot.confirmOp = 0;
    g_pendingLaunchPath[0] = '\0';
    LeaveCriticalSection(&g_lock);
    SetProgressValue(0);
    HANDLE th = CreateThread(NULL, 256u * 1024u, UpdateThreadProc, NULL, CREATE_SUSPENDED, NULL);
    if (!th) {
        SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_THREAD_FAIL);
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    XSetThreadProcessor(th, 4);                         // el dibujo va en el 0 y el USB de red en el 2
    ResumeThread(th);
    CloseHandle(th);
    return true;
}

bool AnyLinkUpdate_LaunchPending() {
    if (InterlockedCompareExchange(&g_pendingLaunch, 0, 0) == 0) return false;
    char path[260];
    _snprintf(path, sizeof(path) - 1u, "%s", g_pendingLaunchPath);
    path[sizeof(path) - 1u] = '\0';
    if (!path[0]) {
        SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_RELAUNCH_FAIL);
        InterlockedExchange(&g_pendingLaunch, 0);
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    ManagerLog("[UPDATE] Lanzando Manager actualizado: %s", path);
    XLaunchNewImage(path, 0);
    SetSnapshotMsg(ANYLINK_UPDATE_ERROR, MT_M_UPD_LAUNCH_FAIL);
    InterlockedExchange(&g_pendingLaunch, 0);
    InterlockedExchange(&g_busy, 0);
    return false;
}

static bool FindSelfUpdateStatePath(char* out, size_t outCap) {
    if (!out || outCap < 2u) return false;
    out[0] = '\0';
    char selfPath[260];
    if (GetSelfPath(selfPath, sizeof(selfPath))) {
        char dir[260];
        DirName(selfPath, dir, sizeof(dir));
        char state[260];
        JoinPath(dir, "AnyLink360_update.ini", state, sizeof(state));
        if (FileExists(state)) {
            _snprintf(out, outCap - 1u, "%s", state);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    for (size_t i = 0; i < sizeof(kManagerCandidates) / sizeof(kManagerCandidates[0]); ++i) {
        char p[260];
        NormalizePath(kManagerCandidates[i], p, sizeof(p));
        char dir[260];
        DirName(p, dir, sizeof(dir));
        char state[260];
        JoinPath(dir, "AnyLink360_update.ini", state, sizeof(state));
        if (FileExists(state)) {
            _snprintf(out, outCap - 1u, "%s", state);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    static const char* kStates[] = {
        "Hdd1:\\AnyLink360_update.ini",
        "Usb0:\\AnyLink360_update.ini",
        "Usb1:\\AnyLink360_update.ini",
        "Usb2:\\AnyLink360_update.ini",
        "Usb3:\\AnyLink360_update.ini",
        "IntMu:\\AnyLink360_update.ini"
    };
    for (size_t i = 0; i < sizeof(kStates) / sizeof(kStates[0]); ++i) {
        if (FileExists(kStates[i])) {
            _snprintf(out, outCap - 1u, "%s", kStates[i]);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    return false;
}

bool AnyLinkUpdate_ProcessStagedSelfUpdate(char* message, size_t messageCap) {
    if (message && messageCap > 0u) message[0] = '\0';
    char statePath[260];
    if (!FindSelfUpdateStatePath(statePath, sizeof(statePath))) {
        return true;
    }

    char sourceRaw[260];
    char targetRaw[260];
    char sha[65];
    if (!ReadIniValue(statePath, "manager_source", sourceRaw, sizeof(sourceRaw)) ||
        !ReadIniValue(statePath, "manager_target", targetRaw, sizeof(targetRaw)) ||
        !ReadIniValue(statePath, "manager_sha256", sha, sizeof(sha))) {
        DeleteIfExists(statePath);
        return ApplySelfUpdateFailure(MsgArg(MT_M_UPD_STATE_BAD).s, message, messageCap);
    }
    char source[260];
    char target[260];
    NormalizePath(sourceRaw, source, sizeof(source));
    NormalizePath(targetRaw, target, sizeof(target));

    if (!target[0] || SamePath(target, source)) {
        DeleteIfExists(statePath);
        return true;
    }
    ManagerLog("[UPDATE] Aplicando Manager: origen=%s destino=%s", source, target);

    char actualSha[65];
    if (!FileExists(source) || !Sha256File(source, actualSha) || _stricmp(actualSha, sha) != 0) {
        DeleteIfExists(statePath);
        return ApplySelfUpdateFailure(MsgArg(MT_M_SHA_BAD, "Manager").s, message, messageCap);
    }

    char replaceErr[320];
    replaceErr[0] = '\0';
    if (!ReplaceFileSafely(source, target, sha, replaceErr, sizeof(replaceErr))) {
        // Se conserva lo bajado y su estado: se vuelve a intentar al abrir el Manager otra vez.
        return ApplySelfUpdateFailure(replaceErr, message, messageCap);
    }

    DeleteIfExists(statePath);
    ManagerLog("[UPDATE] Manager reemplazado en %s; relanzando copia canonica", target);
    XLaunchNewImage(target, 0);
    return ApplySelfUpdateFailure(MsgArg(MT_M_UPD_LAUNCH_FAIL).s, message, messageCap);
}
