// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager_firmware.h"
#include "manager_https.h"
#include "manager_update.h"
#include "ui_msg.h"
#include "../src/file_txn.h"

#include <xtl.h>
#include <stdio.h>
#include "../src/anylink_ipc.h"
#include <string.h>
#include <stdlib.h>

void ManagerLog(const char* fmt, ...);

namespace {

// Primero el firmware de la version de este Manager; si no esta publicada, el ultimo, y entonces
// no se quita nada: puede ser mas viejo que lo instalado.
static void FirmwareUrl(int base, const char* name, char* out, size_t cap) {
    _snprintf(out, cap - 1u, "https://github.com/Tupapa2712/AnyLink360/releases/%s%s/%s", base == 0 ? "download/v" : "latest/",
              base == 0 ? ANYLINK_RELEASE_VERSION_STR : "download", name);
    out[cap - 1u] = '\0';
}
static int g_base = 0;

static const unsigned int kMaxManifestBytes = 4096u;
static const unsigned long long kMaxPackBytes = 16ull * 1024ull * 1024ull;
static const unsigned int kMaxPackFiles = 256u;
static const unsigned int kMaxFirmwareFileBytes = 4u * 1024u * 1024u;
static const unsigned int kMaxFirmwareNameBytes = 96u;

static volatile LONG g_progressValue = 0;
static volatile LONG g_busy = 0;
static volatile LONG g_lockState = 0;
static CRITICAL_SECTION g_lock;
static AnyLinkFirmwareSnapshot g_snapshot;
static char g_startPluginPath[260];

// Los mensajes van por id (ui_msg.h): se traducen al dibujarlos.
#define SetErr UiMsgSet

// Dato que es otro texto traducible (ver ui_msg.h).
struct MsgArg {
    char s[16];
    explicit MsgArg(int id) { UiMsgSet(s, sizeof(s), id); }
};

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
    return _strnicmp(s, prefix, strlen(prefix)) == 0;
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

static unsigned int ReadU32LE(const unsigned char* p) {
    return static_cast<unsigned int>(p[0]) |
           (static_cast<unsigned int>(p[1]) << 8) |
           (static_cast<unsigned int>(p[2]) << 16) |
           (static_cast<unsigned int>(p[3]) << 24);
}

static unsigned short ReadU16LE(const unsigned char* p) {
    return static_cast<unsigned short>(static_cast<unsigned int>(p[0]) |
                                       (static_cast<unsigned int>(p[1]) << 8));
}

static bool ParseU64(const char* s, unsigned long long& out) {
    out = 0ull;
    if (!s) return false;
    while (*s == ' ' || *s == '\t') ++s;
    if (!*s) return false;
    while (*s) {
        if (*s < '0' || *s > '9') return false;
        const unsigned long long d = static_cast<unsigned long long>(*s - '0');
        if (out > (0xFFFFFFFFFFFFFFFFull - d) / 10ull) return false;
        out = out * 10ull + d;
        ++s;
    }
    return true;
}

static bool ParseU32(const char* s, unsigned long& out) {
    unsigned long long v = 0ull;
    if (!ParseU64(s, v) || v > 0xFFFFFFFFull) return false;
    out = static_cast<unsigned long>(v);
    return true;
}

static bool IsHex64(const char* s) {
    if (!s || strlen(s) != 64u) return false;
    for (int i = 0; i < 64; ++i) {
        const char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

static void LowerHex(char* s) {
    if (!s) return;
    for (char* p = s; *p; ++p) {
        if (*p >= 'A' && *p <= 'F') *p = static_cast<char>(*p - 'A' + 'a');
    }
}

static bool IsSafeAssetName(const char* s) {
    if (!s || !s[0] || strlen(s) >= 128u) return false;
    if (strstr(s, "..") != NULL) return false;
    for (const char* p = s; *p; ++p) {
        if (*p == '/' || *p == '\\' || *p == ':' || *p == '?' || *p == '*') return false;
    }
    return true;
}

static bool FileExists(const char* path) {
    if (!path || !path[0]) return false;
    const DWORD attrs = GetFileAttributesA(path);
    return attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u;
}

static void DeleteIfExists(const char* path) {
    if (path && path[0]) DeleteFileA(path);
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

static bool JoinPath(const char* dir, const char* leaf, char* out, size_t outCap) {
    if (!out || outCap < 2u) return false;
    if (!dir || !dir[0]) {
        _snprintf(out, outCap - 1u, "%s", leaf ? leaf : "");
        out[outCap - 1u] = '\0';
        return true;
    }
    const size_t n = strlen(dir);
    const bool hasSep = (n > 0u && (dir[n - 1u] == '\\' || dir[n - 1u] == '/'));
    const int written = _snprintf(out, outCap - 1u, "%s%s%s",
                                  dir, hasSep ? "" : "\\", leaf ? leaf : "");
    out[outCap - 1u] = '\0';
    return written > 0 && static_cast<size_t>(written) < outCap;
}

static bool EnsureDir(const char* path) {
    if (!path || !path[0]) return false;
    if (CreateDirectoryA(path, NULL)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

static bool GetDriveRoot(const char* path, char* root, size_t rootCap) {
    if (!root || rootCap < 4u) return false;
    root[0] = '\0';
    if (!path || !path[0]) return false;
    char tmp[520];
    _snprintf(tmp, sizeof(tmp) - 1u, "%s", path);
    tmp[sizeof(tmp) - 1u] = '\0';
    TrimInPlace(tmp);
    for (char* p = tmp; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    const char* p = tmp;
    if (StartsWithNoCase(p, "\\??\\")) p += 4;

    const char* value = NULL;
    if (StartsWithNoCase(p, "\\Device\\Harddisk0\\Partition1")) value = "Hdd1:";
    else if (StartsWithNoCase(p, "\\Device\\Mass0")) value = "Usb0:";
    else if (StartsWithNoCase(p, "\\Device\\Mass1")) value = "Usb1:";
    else if (StartsWithNoCase(p, "\\Device\\Mass2")) value = "Usb2:";
    else if (StartsWithNoCase(p, "\\Device\\Mass3")) value = "Usb3:";
    else if (StartsWithNoCase(p, "\\Device\\BuiltInMuSfc")) value = "IntMu:";
    else if (StartsWithNoCase(p, "\\Device\\BuiltInMuMmcStorage")) value = "IntMu:";
    else if (StartsWithNoCase(p, "Hdd:\\")) value = "Hdd1:";
    else if (StartsWithNoCase(p, "Usb:\\")) value = "Usb0:";
    else {
        const char* colon = strchr(p, ':');
        if (colon && (colon - p) >= 1 && (colon - p) < 16) {
            const size_t n = static_cast<size_t>(colon - p) + 1u;
            if (n >= rootCap) return false;
            memcpy(root, p, n);
            root[n] = '\0';
            return true;
        }
        return false;
    }
    if (strlen(value) >= rootCap) return false;
    strcpy(root, value);
    return true;
}

static bool DirectoryExists(const char* path) {
    if (!path || !path[0]) return false;
    const DWORD attrs = GetFileAttributesA(path);
    return attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u;
}

// Elige la unidad donde ya viven los archivos de AnyLink (plugin/Manager/
// config/firmware) para no forzar Hdd1: en consolas solo-USB o ABadAvatar.
static bool FindExistingInstallRoot(char* root, size_t rootCap) {
    static const char* const kRoots[] = {
        "Hdd1:", "Hdd:", "Usb0:", "Usb1:", "Usb2:", "Usb3:", "IntMu:"
    };
    static const char* const kProbes[] = {
        "Apps\\AnyLink 360\\firmware",
        "Apps\\AnyLink 360\\config.ini",
        "Apps\\AnyLink 360\\dongle.ini",
        "Apps\\AnyLink 360\\AnyLink360.log",
        "Apps\\AnyLink 360\\xw.presets",
        "Apps\\AnyLink 360 Manager\\default.xex",
        "Apps\\AnyLink 360",
        "Apps\\AnyLink 360 Manager",
        "AnyLink360.xex",
        "Plugins\\AnyLink360.xex"
    };
    for (size_t r = 0; r < sizeof(kRoots) / sizeof(kRoots[0]); ++r) {
        for (size_t i = 0; i < sizeof(kProbes) / sizeof(kProbes[0]); ++i) {
            char p[260];
            if (!JoinPath(kRoots[r], kProbes[i], p, sizeof(p))) continue;
            if (FileExists(p) || DirectoryExists(p)) {
                if (strlen(kRoots[r]) >= rootCap) return false;
                strcpy(root, kRoots[r]);
                return true;
            }
        }
    }
    return false;
}

static bool ResolveFirmwareDir(const char* pluginPath, char* out, size_t outCap) {
    char root[32];
    bool haveRoot = GetDriveRoot(pluginPath, root, sizeof(root));
    if (!haveRoot) {
        char managerPath[260];
        if (AnyLinkUpdate_GetManagerPath(managerPath, sizeof(managerPath))) {
            haveRoot = GetDriveRoot(managerPath, root, sizeof(root));
        }
    }
    if (!haveRoot) {
        haveRoot = FindExistingInstallRoot(root, sizeof(root));
    }
    if (!haveRoot) {
        strcpy(root, "Hdd1:");
    }

    char apps[260];
    char appDir[260];
    char fwDir[260];
    if (!JoinPath(root, "Apps", apps, sizeof(apps))) return false;
    if (!JoinPath(apps, "AnyLink 360", appDir, sizeof(appDir))) return false;
    if (!JoinPath(appDir, "firmware", fwDir, sizeof(fwDir))) return false;

    if (!EnsureDir(apps)) return false;
    if (!EnsureDir(appDir)) return false;
    if (!EnsureDir(fwDir)) return false;
    if (strlen(fwDir) >= outCap) return false;
    strcpy(out, fwDir);
    return true;
}

static void EnsureLock() {
    if (InterlockedCompareExchange(&g_lockState, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        InterlockedExchange(&g_lockState, 2);
        return;
    }
    while (InterlockedCompareExchange(&g_lockState, 0, 0) != 2) Sleep(1);
}

static void SetProgressValue(long value) {
    if (value < 0) value = 0;
    if (value > 100) value = 100;
    InterlockedExchange(&g_progressValue, value);
}

static void SetStateMsg(unsigned long state, const char* msg) {
    EnterCriticalSection(&g_lock);
    g_snapshot.state = state;
    _snprintf(g_snapshot.message, sizeof(g_snapshot.message) - 1u, "%s", msg);
    g_snapshot.message[sizeof(g_snapshot.message) - 1u] = '\0';
    LeaveCriticalSection(&g_lock);
}

static void SetStateLocked(unsigned long state, int id) {
    char msg[320];
    UiMsgSet(msg, sizeof(msg), id);
    SetStateMsg(state, msg);
}

static void SetStateLocked(unsigned long state, int id, const char* data) {
    char msg[320];
    UiMsgSet(msg, sizeof(msg), id, data);
    SetStateMsg(state, msg);
}

static void SetStateLocked(unsigned long state, int id, unsigned long data) {
    char msg[320];
    UiMsgSet(msg, sizeof(msg), id, data);
    SetStateMsg(state, msg);
}

static void SetVersionLocked(const char* versionText, unsigned long fileCount) {
    EnterCriticalSection(&g_lock);
    if (versionText) {
        _snprintf(g_snapshot.versionText, sizeof(g_snapshot.versionText) - 1u, "%s", versionText);
        g_snapshot.versionText[sizeof(g_snapshot.versionText) - 1u] = '\0';
    }
    g_snapshot.fileCount = fileCount;
    LeaveCriticalSection(&g_lock);
}

struct FirmwareManifest {
    unsigned long manifest;
    char versionText[32];
    char packName[128];
    char shaPack[65];
    unsigned long long sizePack;
    unsigned long fileCount;
    bool hasSize;
    bool hasFileCount;
};

static bool ParseManifest(char* text, FirmwareManifest& m, char* err, size_t errCap) {
    memset(&m, 0, sizeof(m));
    if (!text) { SetErr(err, errCap, MT_M_FILE_EMPTY, "firmware.txt"); return false; }
    char* p = text;
    while (*p) {
        char* line = p;
        char* nl = strchr(p, '\n');
        if (nl) { *nl = '\0'; p = nl + 1; }
        else { p += strlen(p); }
        TrimInPlace(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        char* key = line;
        char* val = eq + 1;
        TrimInPlace(key);
        TrimInPlace(val);

        if (_stricmp(key, "manifest") == 0) {
            unsigned long v = 0ul;
            if (!ParseU32(val, v) || v != 1ul) {
                SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "manifest");
                return false;
            }
            m.manifest = v;
        } else if (_stricmp(key, "version") == 0) {
            _snprintf(m.versionText, sizeof(m.versionText) - 1u, "%s", val);
            m.versionText[sizeof(m.versionText) - 1u] = '\0';
        } else if (_stricmp(key, "pack") == 0) {
            _snprintf(m.packName, sizeof(m.packName) - 1u, "%s", val);
            m.packName[sizeof(m.packName) - 1u] = '\0';
        } else if (_stricmp(key, "sha256_pack") == 0) {
            _snprintf(m.shaPack, sizeof(m.shaPack) - 1u, "%s", val);
            m.shaPack[sizeof(m.shaPack) - 1u] = '\0';
        } else if (_stricmp(key, "size_pack") == 0) {
            if (!ParseU64(val, m.sizePack)) {
                SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "size_pack");
                return false;
            }
            m.hasSize = true;
        } else if (_stricmp(key, "files") == 0) {
            if (!ParseU32(val, m.fileCount)) {
                SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "files");
                return false;
            }
            m.hasFileCount = true;
        }
    }

    if (m.manifest != 1ul) { SetErr(err, errCap, MT_M_FIELD_MISSING, "firmware.txt", "manifest=1"); return false; }
    if (!m.versionText[0]) { SetErr(err, errCap, MT_M_FIELD_MISSING, "firmware.txt", "version"); return false; }
    if (!IsSafeAssetName(m.packName)) {
        SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "pack");
        return false;
    }
    if (!IsHex64(m.shaPack)) {
        SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "sha256_pack");
        return false;
    }
    LowerHex(m.shaPack);
    if (!m.hasSize || m.sizePack == 0ull || m.sizePack > kMaxPackBytes) {
        SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "size_pack");
        return false;
    }
    if (!m.hasFileCount || m.fileCount == 0ul || m.fileCount > kMaxPackFiles) {
        SetErr(err, errCap, MT_M_FIELD_INVALID, "firmware.txt", "files");
        return false;
    }
    return true;
}

static bool FetchManifest(FirmwareManifest& m, char* err, size_t errCap) {
    char text[kMaxManifestBytes];
    memset(text, 0, sizeof(text));
    size_t len = 0u;
    char httpErr[256];
    bool got = false;
    for (g_base = 0; ; ++g_base) {
        char url[256];
        FirmwareUrl(g_base, "firmware.txt", url, sizeof(url));
        httpErr[0] = '\0';
        len = 0u;
        got = AnyLinkHttpsGet(url, text, sizeof(text), &len, NULL, kMaxManifestBytes, NULL, 0u,
                              NULL, NULL, httpErr, sizeof(httpErr));
        if (got || g_base == 1 || strcmp(httpErr, "HTTP 404") != 0) break;
    }
    if (!got) {
        SetErr(err, errCap, MT_M_PREFIXED, "firmware.txt", httpErr[0] ? httpErr : MsgArg(MT_M_NET_ERROR).s);
        return false;
    }
    if (len == 0u || len >= sizeof(text)) {
        SetErr(err, errCap, MT_M_FILE_EMPTY_BIG, "firmware.txt");
        return false;
    }
    text[len] = '\0';
    return ParseManifest(text, m, err, errCap);
}

struct DownloadProgressCtx {
    LONG base;
    LONG span;
};

static void DownloadProgress(unsigned long long received,
                             unsigned long long total,
                             void* userData) {
    DownloadProgressCtx* p = static_cast<DownloadProgressCtx*>(userData);
    if (!p || total == 0ull) return;
    const unsigned long long pct =
        (received * static_cast<unsigned long long>(p->span)) / total;
    SetProgressValue(p->base + static_cast<long>(pct));
}

static bool IsAllowedFirmwareName(const unsigned char* name, unsigned short len) {
    if (!name || len < 1u || len > kMaxFirmwareNameBytes) return false;
    char tmp[128];
    for (unsigned short i = 0; i < len; ++i) {
        const unsigned char c = name[i];
        if (c < 0x20u || c > 0x7Eu) return false;
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|') return false;
        tmp[i] = static_cast<char>(c);
    }
    tmp[len] = '\0';
    if (strstr(tmp, "..") != NULL) return false;
    const size_t n = strlen(tmp);
    if (n < 5u) return false;
    const char* ext = tmp + n - 4u;
    const bool ext4 = (_stricmp(ext, ".bin") == 0 || _stricmp(ext, ".hcd") == 0 ||
                       _stricmp(ext, ".sfi") == 0 || _stricmp(ext, ".ddc") == 0);
    const bool ext5 = (n >= 5u && _stricmp(tmp + n - 5u, ".bseq") == 0);
    if (!ext4 && !ext5) return false;
    if (ContainsNoCase(tmp, "xone_dongle") || ContainsNoCase(tmp, "FW_ACC")) return false;
    return true;
}

struct PackEntryInfo {
    char name[128];
    unsigned short nameLen;
    unsigned int dataOffset;
    unsigned int dataLen;
};

// ---------------------------------------------------------------------------
// Manifiesto del pack instalado: Apps\AnyLink 360\firmware\pack_manifest.txt
// Solo se eliminan archivos listados en el manifiesto anterior que ya no
// forman parte del pack nuevo. Nunca se tocan los firmwares propietarios del
// Xbox Wireless Adapter ni archivos referenciados por dongle.ini.
// ---------------------------------------------------------------------------
struct ProtectedFirmwareList {
    char names[80][128];
    int  count;
};

static void ProtectedAdd(ProtectedFirmwareList& pl, const char* name) {
    if (!name || !name[0] || !IsSafeAssetName(name)) return;
    for (int i = 0; i < pl.count; ++i) {
        if (_stricmp(pl.names[i], name) == 0) return;
    }
    if (pl.count >= 80) return;
    _snprintf(pl.names[pl.count], sizeof(pl.names[pl.count]) - 1u, "%s", name);
    pl.names[pl.count][sizeof(pl.names[pl.count]) - 1u] = '\0';
    ++pl.count;
}

static bool ProtectedHas(const ProtectedFirmwareList& pl, const char* name) {
    if (!name) return false;
    if (_stricmp(name, "xone_dongle_02fe.bin") == 0) return true;
    if (_stricmp(name, "xone_dongle_02e6.bin") == 0) return true;
    for (int i = 0; i < pl.count; ++i) {
        if (_stricmp(pl.names[i], name) == 0) return true;
    }
    return false;
}

static void LoadDongleIniProtection(const char* firmwareDir, ProtectedFirmwareList& pl) {
    ProtectedAdd(pl, "xone_dongle_02fe.bin");
    ProtectedAdd(pl, "xone_dongle_02e6.bin");

    char parent[260];
    DirName(firmwareDir, parent, sizeof(parent));
    char iniPaths[2][520];
    int pathCount = 0;
    if (JoinPath(parent, "dongle.ini", iniPaths[pathCount], sizeof(iniPaths[pathCount])))
        ++pathCount;
    // Algunos usuarios dejan dongle.ini dentro de firmware\; se acepta tambien.
    if (JoinPath(firmwareDir, "dongle.ini", iniPaths[pathCount], sizeof(iniPaths[pathCount])))
        ++pathCount;

    for (int pi = 0; pi < pathCount; ++pi) {
        FILE* f = fopen(iniPaths[pi], "rb");
        if (!f) continue;
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            char* hash = strchr(line, '#');
            if (hash) *hash = '\0';
            char* semi = strchr(line, ';');
            if (semi) *semi = '\0';
            TrimInPlace(line);
            if (!line[0] || line[0] == '[') continue;
            char* eq = strchr(line, '=');
            if (!eq) continue;
            *eq = '\0';
            char* key = line;
            char* val = eq + 1;
            TrimInPlace(key);
            TrimInPlace(val);
            if (!val[0]) continue;
            if (_stricmp(key, "firmware") != 0 && _stricmp(key, "config") != 0)
                continue;
            // Quitar comillas opcionales.
            if ((val[0] == '"' || val[0] == '\'') && strlen(val) >= 2u) {
                const size_t n = strlen(val);
                if (val[n - 1u] == val[0]) {
                    val[n - 1u] = '\0';
                    ++val;
                }
            }
            // Si incluye ruta, solo cuenta el nombre base.
            const char* base = val;
            for (const char* p = val; *p; ++p) {
                if (*p == '\\' || *p == '/') base = p + 1;
            }
            ProtectedAdd(pl, base);
        }
        fclose(f);
    }
}

static bool ManifestNameInPack(const PackEntryInfo* entries, unsigned long count,
                               const char* name) {
    if (!entries || !name) return false;
    for (unsigned long i = 0; i < count; ++i) {
        if (_stricmp(entries[i].name, name) == 0) return true;
    }
    return false;
}

// Transicion v4.1 -> v5.0: nombres obsoletos/legados que deben retirarse del
// firmware\ antiguo. Los 36 archivos originales de v4.1 siguen presentes en
// el pack v5.0 (60 archivos); aqui se cubren restos de instaladores antiguos
// (rtl8192ee/eu del payload v4.0 y extracciones bt_<vid>_<pid>_*). Nunca se
// borra xone_dongle_* ni un archivo referenciado por dongle.ini.
static const char* const kLegacyTransitionFiles[] = {
    "rtl8192ee_fw.bin",
    "rtl8192eu_fw.bin"
};

static bool IsLegacyBtExtractedName(const char* name) {
    if (!name || _strnicmp(name, "bt_", 3) != 0) return false;
    const size_t n = strlen(name);
    const char* dot = strrchr(name, '.');
    if (!dot) return false;
    const bool hcd = (_stricmp(dot, ".hcd") == 0);
    if (hcd) return true;
    if (_stricmp(dot, ".bin") == 0) {
        if (n >= 7u && _stricmp(name + n - 7u, "_fw.bin") == 0) return true;
        if (n >= 11u && _stricmp(name + n - 11u, "_config.bin") == 0) return true;
    }
    return false;
}

static bool RemoveObsoleteIfAllowed(const char* firmwareDir, const char* name,
                                    const PackEntryInfo* entries, unsigned long count,
                                    const ProtectedFirmwareList& prot) {
    if (!name || !name[0] || !IsSafeAssetName(name)) return false;
    if (ManifestNameInPack(entries, count, name)) return false;
    if (ProtectedHas(prot, name)) return false;
    char path[520];
    if (!JoinPath(firmwareDir, name, path, sizeof(path))) return false;
    if (!FileExists(path)) return false;
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
    if (DeleteFileA(path)) {
        ManagerLog("[FIRMWARE] Obsoleto eliminado: %s", name);
        return true;
    }
    ManagerLog("[FIRMWARE] No se pudo eliminar obsoleto: %s", name);
    return false;
}

static bool WritePackManifestFile(const char* path, const FirmwareManifest& m,
                                  const char* packName, const PackEntryInfo* entries,
                                  unsigned long count) {
    if (!path || !path[0]) return false;
    SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "# AnyLink 360 firmware pack manifest\r\n");
    fprintf(f, "manifest=1\r\n");
    fprintf(f, "version=%s\r\n", m.versionText);
    fprintf(f, "pack=%s\r\n", packName ? packName : m.packName);
    fprintf(f, "files=%lu\r\n", count);
    bool ok = true;
    for (unsigned long i = 0; i < count; ++i) {
        if (fprintf(f, "%s\r\n", entries[i].name) < 0) { ok = false; break; }
    }
    if (fclose(f) != 0) ok = false;
    return ok;
}

static void WritePackManifest(const char* firmwareDir, const FirmwareManifest& m,
                              const char* packName, const PackEntryInfo* entries,
                              unsigned long count) {
    char finalPath[520];
    char tempPath[520];
    if (!JoinPath(firmwareDir, "pack_manifest.txt", finalPath, sizeof(finalPath))) return;
    if (!JoinPath(firmwareDir, "pack_manifest.tmp", tempPath, sizeof(tempPath))) return;
    DeleteIfExists(tempPath);
    if (WritePackManifestFile(tempPath, m, packName, entries, count)) {
        DeleteIfExists(finalPath);
        if (MoveFileA(tempPath, finalPath)) return;
        DeleteIfExists(tempPath);
    }
    // Respaldo: escritura directa si el renombrado no esta soportado.
    WritePackManifestFile(finalPath, m, packName, entries, count);
}

static void CleanupObsoletePackFiles(const char* firmwareDir,
                                     const PackEntryInfo* entries, unsigned long count,
                                     const FirmwareManifest& m) {
    char manifestPath[520];
    if (!JoinPath(firmwareDir, "pack_manifest.txt", manifestPath, sizeof(manifestPath)))
        return;
    FILE* f = fopen(manifestPath, "rb");
    if (!f) return;

    ProtectedFirmwareList prot;
    memset(&prot, 0, sizeof(prot));
    LoadDongleIniProtection(firmwareDir, prot);

    char oldNames[256][128];
    int oldCount = 0;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        TrimInPlace(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        char* name = line;
        char* eq = strchr(line, '=');
        if (eq) {
            *eq = '\0';
            char* key = line;
            char* val = eq + 1;
            TrimInPlace(key);
            TrimInPlace(val);
            if (_stricmp(key, "file") != 0) continue; // metadata (version/pack/files)
            name = val;
        }
        if (!name[0] || !IsSafeAssetName(name)) continue;
        if (oldCount >= 256) break;
        bool dup = false;
        for (int i = 0; i < oldCount; ++i) {
            if (_stricmp(oldNames[i], name) == 0) { dup = true; break; }
        }
        if (dup) continue;
        _snprintf(oldNames[oldCount], sizeof(oldNames[oldCount]) - 1u, "%s", name);
        oldNames[oldCount][sizeof(oldNames[oldCount]) - 1u] = '\0';
        ++oldCount;
    }
    fclose(f);

    int removed = 0;
    for (int i = 0; i < oldCount; ++i) {
        const char* oldName = oldNames[i];
        if (ManifestNameInPack(entries, count, oldName)) continue; // sigue en el pack
        if (ProtectedHas(prot, oldName)) continue;                 // protegido
        if (RemoveObsoleteIfAllowed(firmwareDir, oldName, entries, count, prot)) ++removed;
    }

    // Transicion v4.1 -> v5.0: lista fija de nombres legados obsoletos.
    for (size_t i = 0; i < sizeof(kLegacyTransitionFiles) / sizeof(kLegacyTransitionFiles[0]); ++i) {
        if (RemoveObsoleteIfAllowed(firmwareDir, kLegacyTransitionFiles[i], entries, count, prot))
            ++removed;
    }

    // Restos de firmware extraido por el instalador antiguo (bt_*).
    char pattern[520];
    if (JoinPath(firmwareDir, "bt_*", pattern, sizeof(pattern))) {
        WIN32_FIND_DATAA fd;
        HANDLE hFind = FindFirstFileA(pattern, &fd);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
                if (!IsLegacyBtExtractedName(fd.cFileName)) continue;
                if (RemoveObsoleteIfAllowed(firmwareDir, fd.cFileName, entries, count, prot))
                    ++removed;
            } while (FindNextFileA(hFind, &fd));
            FindClose(hFind);
        }
    }
    if (removed > 0) {
        ManagerLog("[FIRMWARE] Limpieza selectiva: %d archivo(s) obsoleto(s) eliminado(s).", removed);
    }
    (void)m;
}

static bool ReadExactFile(FILE* f, unsigned char* dst, size_t len) {
    if (len == 0u) return true;
    return fread(dst, 1u, len, f) == len;
}

static bool ParsePackFile(FILE* f, unsigned long long fileSize,
                          unsigned long long expectedFiles,
                          PackEntryInfo* entries, unsigned long& entryCount,
                          char* err, size_t errCap) {
    if (!f || !entries) {
        SetErr(err, errCap, MT_M_PACK_INVALID);
        return false;
    }
    if (fileSize < 16u || fileSize > kMaxPackBytes) {
        SetErr(err, errCap, MT_M_PACK_SIZE_RANGE);
        return false;
    }
    if (fseek(f, 0L, SEEK_SET) != 0) {
        SetErr(err, errCap, MT_M_PACK_READ);
        return false;
    }
    unsigned char hdr[16];
    if (!ReadExactFile(f, hdr, sizeof(hdr))) {
        SetErr(err, errCap, MT_M_PACK_TRUNCATED, MsgArg(MT_M_PART_HEADER).s);
        return false;
    }
    if (memcmp(hdr, "ALFWPACK", 8u) != 0) {
        SetErr(err, errCap, MT_M_PACK_MAGIC);
        return false;
    }
    const unsigned int version = ReadU32LE(hdr + 8u);
    if (version != 1u) {
        SetErr(err, errCap, MT_M_PACK_VERSION, version);
        return false;
    }
    const unsigned int count = ReadU32LE(hdr + 12u);
    if (count == 0u || count > kMaxPackFiles) {
        SetErr(err, errCap, MT_M_PACK_COUNT);
        return false;
    }
    if (expectedFiles != 0ull && count != expectedFiles) {
        SetErr(err, errCap, MT_M_PACK_COUNT_DIFF,
               count, static_cast<unsigned long>(expectedFiles));
        return false;
    }

    unsigned long long off = 16ull;
    for (unsigned int i = 0; i < count; ++i) {
        unsigned char nl[2];
        if (off + 2ull > fileSize || !ReadExactFile(f, nl, 2u)) {
            SetErr(err, errCap, MT_M_PACK_TRUNCATED, MsgArg(MT_M_PART_NAME).s);
            return false;
        }
        const unsigned int nameLen = static_cast<unsigned int>(ReadU16LE(nl));
        off += 2ull;
        if (nameLen == 0u || nameLen > kMaxFirmwareNameBytes ||
            off + nameLen > fileSize) {
            SetErr(err, errCap, MT_M_PACK_TRUNCATED, MsgArg(MT_M_PART_NAME).s);
            return false;
        }
        unsigned char nameBuf[128];
        if (!ReadExactFile(f, nameBuf, nameLen)) {
            SetErr(err, errCap, MT_M_PACK_TRUNCATED, MsgArg(MT_M_PART_NAME).s);
            return false;
        }
        off += nameLen;
        if (!IsAllowedFirmwareName(nameBuf, static_cast<unsigned short>(nameLen))) {
            SetErr(err, errCap, MT_M_PACK_NAME_BAD);
            return false;
        }
        for (unsigned int j = 0; j < i; ++j) {
            if (entries[j].nameLen == nameLen &&
                _strnicmp(entries[j].name,
                          reinterpret_cast<const char*>(nameBuf), nameLen) == 0) {
                SetErr(err, errCap, MT_M_PACK_DUP);
                return false;
            }
        }
        unsigned char lb[4];
        if (off + 4ull > fileSize || !ReadExactFile(f, lb, 4u)) {
            SetErr(err, errCap, MT_M_PACK_TRUNCATED, MsgArg(MT_M_PART_LENGTH).s);
            return false;
        }
        const unsigned int dataLen = ReadU32LE(lb);
        off += 4ull;
        if (dataLen == 0u || dataLen > kMaxFirmwareFileBytes ||
            off + dataLen > fileSize) {
            SetErr(err, errCap, MT_M_PACK_TRUNC_BIG);
            return false;
        }
        memset(&entries[i], 0, sizeof(entries[i]));
        memcpy(entries[i].name, nameBuf, nameLen);
        entries[i].name[nameLen] = '\0';
        entries[i].nameLen = static_cast<unsigned short>(nameLen);
        entries[i].dataOffset = static_cast<unsigned int>(off);
        entries[i].dataLen = dataLen;
        off += dataLen;
        if (fseek(f, static_cast<long>(off), SEEK_SET) != 0) {
            SetErr(err, errCap, MT_M_PACK_READ);
            return false;
        }
    }
    if (off != fileSize) {
        SetErr(err, errCap, MT_M_PACK_EXTRA);
        return false;
    }
    entryCount = count;
    return true;
}

// Streaming: valida el pack desde disco y extrae cada archivo por bloques de
// 4 KB. No reserva el pack completo (~9 MB) en RAM del Manager.
static bool InstallPackFile(const char* firmwareDir, const char* tempPath,
                            unsigned long long expectedFiles,
                            const FirmwareManifest& manifest,
                            char* err, size_t errCap) {
    FILE* src = fopen(tempPath, "rb");
    if (!src) {
        SetErr(err, errCap, MT_M_PACK_OPEN);
        return false;
    }
    if (fseek(src, 0L, SEEK_END) != 0) {
        fclose(src);
        SetErr(err, errCap, MT_M_PACK_SIZE_READ);
        return false;
    }
    const long sizeLong = ftell(src);
    if (sizeLong <= 0L || static_cast<unsigned long long>(sizeLong) > kMaxPackBytes) {
        fclose(src);
        SetErr(err, errCap, MT_M_PACK_SIZE_BAD);
        return false;
    }
    const unsigned long long fileSize = static_cast<unsigned long long>(sizeLong);

    static PackEntryInfo entries[kMaxPackFiles];
    unsigned long count = 0ul;
    if (!ParsePackFile(src, fileSize, expectedFiles, entries, count, err, errCap)) {
        fclose(src);
        return false;
    }

    unsigned char ioBuf[4096];
    for (unsigned long i = 0; i < count; ++i) {
        char path[520];
        if (!JoinPath(firmwareDir, entries[i].name, path, sizeof(path))) {
            fclose(src);
            SetErr(err, errCap, MT_M_PATH_LONG);
            return false;
        }
        if (fseek(src, static_cast<long>(entries[i].dataOffset), SEEK_SET) != 0) {
            fclose(src);
            SetErr(err, errCap, MT_M_PACK_READ_FILE, entries[i].name);
            return false;
        }
        // Se extrae aparte y solo sustituye al anterior si salio completo.
        char tmp[520];
        if (!FileTxn_Sidecar(path, ".tmp", tmp, sizeof(tmp))) {
            fclose(src);
            SetErr(err, errCap, MT_M_PATH_LONG);
            return false;
        }
        SetFileAttributesA(path, FILE_ATTRIBUTE_NORMAL);
        FILE* out = fopen(tmp, "wb");
        if (!out) {
            fclose(src);
            SetErr(err, errCap, MT_M_WRITE_FILE, entries[i].name);
            return false;
        }
        unsigned int remain = entries[i].dataLen;
        bool wrote = true;
        while (remain > 0u) {
            const unsigned int want = (remain > sizeof(ioBuf)) ? static_cast<unsigned int>(sizeof(ioBuf)) : remain;
            if (!ReadExactFile(src, ioBuf, want)) {
                wrote = false;
                break;
            }
            if (fwrite(ioBuf, 1u, want, out) != want) {
                wrote = false;
                break;
            }
            remain -= want;
        }
        if (fclose(out) != 0) wrote = false;
        if (wrote) {
            FileTxnFs fs;
            wrote = FileTxn_Replace(fs, tmp, path, false) == TXN_OK;
        }
        DeleteFileA(tmp);
        if (!wrote) {
            fclose(src);
            SetErr(err, errCap, MT_M_WRITE_FILE, entries[i].name);
            return false;
        }
        SetProgressValue(82l + static_cast<long>((i + 1ul) * 16ul / count));
    }
    fclose(src);

    // Limpieza selectiva de sobrantes del pack anterior y nuevo manifiesto.
    if (g_base == 0) CleanupObsoletePackFiles(firmwareDir, entries, count, manifest);
    WritePackManifest(firmwareDir, manifest, manifest.packName, entries, count);
    return true;
}

static bool DownloadPack(const char* firmwareDir, const FirmwareManifest& m,
                         char* tempPath, size_t tempPathCap,
                         char* err, size_t errCap) {
    if (!JoinPath(firmwareDir, "firmware.pack.tmp", tempPath, tempPathCap)) {
        SetErr(err, errCap, MT_M_PATH_LONG);
        return false;
    }
    DeleteIfExists(tempPath);
    FILE* f = fopen(tempPath, "wb");
    if (!f) {
        SetErr(err, errCap, MT_M_TEMP_CREATE);
        return false;
    }
    char url[512];
    FirmwareUrl(g_base, m.packName, url, sizeof(url));
    char sha[65];
    char httpErr[256];
    httpErr[0] = '\0';
    DownloadProgressCtx pctx;
    pctx.base = 5l;
    pctx.span = 70l;
    const bool ok = AnyLinkHttpsGet(url, NULL, 0u, NULL, f, kMaxPackBytes,
                                    sha, sizeof(sha),
                                    DownloadProgress, &pctx,
                                    httpErr, sizeof(httpErr));
    if (fclose(f) != 0) {
        DeleteIfExists(tempPath);
        SetErr(err, errCap, MT_M_TEMP_CLOSE);
        return false;
    }
    if (!ok) {
        DeleteIfExists(tempPath);
        SetErr(err, errCap, MT_M_DOWNLOAD_OF, m.packName,
               httpErr[0] ? httpErr : MsgArg(MT_M_NET_ERROR).s);
        return false;
    }
    if (_stricmp(sha, m.shaPack) != 0) {
        DeleteIfExists(tempPath);
        SetErr(err, errCap, MT_M_SHA_BAD, m.packName);
        return false;
    }
    return true;
}

static bool FirmwareWorker(char* err, size_t errCap) {
    char firmwareDir[260];
    if (!ResolveFirmwareDir(g_startPluginPath, firmwareDir, sizeof(firmwareDir))) {
        SetErr(err, errCap, MT_M_PREPARE_DIR, "Apps\\AnyLink 360\\firmware");
        return false;
    }
    EnterCriticalSection(&g_lock);
    _snprintf(g_snapshot.firmwareDir, sizeof(g_snapshot.firmwareDir) - 1u, "%s", firmwareDir);
    g_snapshot.firmwareDir[sizeof(g_snapshot.firmwareDir) - 1u] = '\0';
    LeaveCriticalSection(&g_lock);

    SetProgressValue(1l);
    SetStateLocked(ANYLINK_FIRMWARE_CHECKING, MT_M_FW_CHECKING);
    FirmwareManifest manifest;
    if (!FetchManifest(manifest, err, errCap)) return false;
    SetVersionLocked(manifest.versionText, manifest.fileCount);
    SetProgressValue(3l);

    SetStateLocked(ANYLINK_FIRMWARE_DOWNLOADING, MT_M_DOWNLOADING, manifest.packName);
    char tempPath[260];
    if (!DownloadPack(firmwareDir, manifest, tempPath, sizeof(tempPath), err, errCap))
        return false;

    SetStateLocked(ANYLINK_FIRMWARE_VERIFYING, MT_M_FW_VERIFYING);
    SetProgressValue(78l);

    // Verificar tamano declarado contra firmware.txt (SHA256 ya validado en DownloadPack).
    FILE* fsz = fopen(tempPath, "rb");
    if (!fsz) {
        SetErr(err, errCap, MT_M_PACK_OPEN);
        DeleteIfExists(tempPath);
        return false;
    }
    if (fseek(fsz, 0L, SEEK_END) != 0) {
        fclose(fsz);
        DeleteIfExists(tempPath);
        SetErr(err, errCap, MT_M_PACK_SIZE_READ);
        return false;
    }
    const long sizeLong = ftell(fsz);
    fclose(fsz);
    if (sizeLong <= 0L || static_cast<unsigned long long>(sizeLong) > kMaxPackBytes) {
        DeleteIfExists(tempPath);
        SetErr(err, errCap, MT_M_PACK_SIZE_BAD);
        return false;
    }
    if (manifest.hasSize &&
        static_cast<unsigned long long>(sizeLong) != manifest.sizePack) {
        DeleteIfExists(tempPath);
        SetErr(err, errCap, MT_M_FW_SIZE_DIFF);
        return false;
    }

    SetStateLocked(ANYLINK_FIRMWARE_INSTALLING, MT_M_FW_INSTALLING,
                   manifest.fileCount);
    const bool installed = InstallPackFile(firmwareDir, tempPath,
                                           static_cast<unsigned long long>(manifest.fileCount),
                                           manifest, err, errCap);
    DeleteIfExists(tempPath);
    if (!installed) return false;

    SetProgressValue(100l);
    SetStateLocked(ANYLINK_FIRMWARE_DONE_REBOOT,
                   MT_M_FW_DONE,
                   manifest.fileCount);
    ManagerLog("[FIRMWARE] Paquete v%s instalado en %s (%lu archivos).",
               manifest.versionText, firmwareDir, manifest.fileCount);
    return true;
}

static DWORD WINAPI FirmwareThreadProc(LPVOID) {
    char err[320];
    err[0] = '\0';
    ManagerLog("[FIRMWARE] Iniciando descarga de firmware desde GitHub Releases.");
    if (!FirmwareWorker(err, sizeof(err))) {
        if (!err[0]) UiMsgSet(err, sizeof(err), MT_M_UNKNOWN_ERROR);
        SetStateMsg(ANYLINK_FIRMWARE_ERROR, err);
        char text[400];
        ManagerLog("[FIRMWARE] ERROR: %s", UiMsgLog(err, text, sizeof(text)));
    }
    InterlockedExchange(&g_busy, 0);
    return 0;
}

} // namespace

void AnyLinkFirmware_Init() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    UiMsgSet(g_snapshot.message, sizeof(g_snapshot.message), MT_M_FW_READY);
    LeaveCriticalSection(&g_lock);
    SetProgressValue(0);
}

void AnyLinkFirmware_GetSnapshot(AnyLinkFirmwareSnapshot& out) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    out = g_snapshot;
    LeaveCriticalSection(&g_lock);
    out.progress = static_cast<unsigned long>(InterlockedCompareExchange(&g_progressValue, 0, 0));
}

bool AnyLinkFirmware_IsBusy() {
    return InterlockedCompareExchange(&g_busy, 0, 0) != 0;
}

bool AnyLinkFirmware_Start(const char* pluginPath) {
    EnsureLock();
    if (AnyLinkUpdate_IsBusy() || InterlockedCompareExchange(&g_busy, 0, 0) != 0)
        return false;

    EnterCriticalSection(&g_lock);
    _snprintf(g_startPluginPath, sizeof(g_startPluginPath) - 1u, "%s", pluginPath ? pluginPath : "");
    g_startPluginPath[sizeof(g_startPluginPath) - 1u] = '\0';
    memset(&g_snapshot, 0, sizeof(g_snapshot));
    UiMsgSet(g_snapshot.message, sizeof(g_snapshot.message), MT_M_FW_STARTING);
    g_snapshot.state = ANYLINK_FIRMWARE_CHECKING;
    LeaveCriticalSection(&g_lock);
    SetProgressValue(0);
    InterlockedExchange(&g_busy, 1);

    DWORD tid = 0u;
    HANDLE th = CreateThread(NULL, 256u * 1024u, FirmwareThreadProc, NULL, CREATE_SUSPENDED, &tid);
    if (!th) {
        SetStateLocked(ANYLINK_FIRMWARE_ERROR, MT_M_THREAD_FAIL);
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    XSetThreadProcessor(th, 4);                         // el dibujo va en el 0 y el USB de red en el 2
    ResumeThread(th);
    CloseHandle(th);
    return true;
}

bool AnyLinkFirmware_VerifyLocal(const char* pluginPath, char* outFirmwareDir, size_t dirCap,
                                 char* outAppsDir, size_t appsCap,
                                 unsigned long* outFileCount, bool* outHasRtl8761bu) {
    if (outFirmwareDir && dirCap > 0u) outFirmwareDir[0] = '\0';
    if (outAppsDir && appsCap > 0u) outAppsDir[0] = '\0';
    if (outFileCount) *outFileCount = 0u;
    if (outHasRtl8761bu) *outHasRtl8761bu = false;

    char fwDir[260];
    if (!ResolveFirmwareDir(pluginPath, fwDir, sizeof(fwDir))) {
        return false;
    }
    if (outFirmwareDir && dirCap > 0u) {
        _snprintf(outFirmwareDir, dirCap - 1u, "%s", fwDir);
        outFirmwareDir[dirCap - 1u] = '\0';
    }
    if (outAppsDir && appsCap > 0u) {
        _snprintf(outAppsDir, appsCap - 1u, "%s", fwDir);
        outAppsDir[appsCap - 1u] = '\0';
        char* sep = strrchr(outAppsDir, '\\');
        if (sep && _stricmp(sep + 1, "firmware") == 0) {
            *sep = '\0';
        }
    }

    char pattern[280];
    _snprintf(pattern, sizeof(pattern) - 1u, "%s\\*", fwDir);
    pattern[sizeof(pattern) - 1u] = '\0';
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    unsigned long count = 0u;
    bool hasRtl = false;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            if (fd.cFileName[0] == '.') continue;
            if (_stricmp(fd.cFileName, "pack_manifest.txt") == 0) continue;
            if (fd.nFileSizeLow == 0u && fd.nFileSizeHigh == 0u) continue;
            ++count;
            if (_stricmp(fd.cFileName, "rtl8761bu_fw.bin") == 0) hasRtl = true;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    if (outFileCount) *outFileCount = count;
    if (outHasRtl8761bu) *outHasRtl8761bu = hasRtl;
    return count > 0u;
}
