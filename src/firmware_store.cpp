// SPDX-License-Identifier: GPL-3.0-or-later
#include "firmware_store.h"
#include "firmware_paths.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>
#ifndef _XBOX
#include <sys/stat.h>
#include <errno.h>
#endif

#ifdef _XBOX
#include <xtl.h>

typedef LONG NTSTATUS;
#ifndef STATUS_SUCCESS
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#endif
#ifndef STATUS_UNSUCCESSFUL
#define STATUS_UNSUCCESSFUL ((NTSTATUS)0xC0000001L)
#endif

typedef struct _FWSTORE_ANSI_STRING {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} FWSTORE_ANSI_STRING, *PFWSTORE_ANSI_STRING;

typedef struct _FWSTORE_OBJECT_ATTRIBUTES {
    HANDLE RootDirectory;
    PFWSTORE_ANSI_STRING ObjectName;
    ULONG Attributes;
} FWSTORE_OBJECT_ATTRIBUTES, *PFWSTORE_OBJECT_ATTRIBUTES;

typedef struct _FWSTORE_IO_STATUS_BLOCK {
    union {
        LONG Status;
        PVOID Pointer;
    };
    ULONG_PTR Information;
} FWSTORE_IO_STATUS_BLOCK, *PFWSTORE_IO_STATUS_BLOCK;

typedef struct _FWSTORE_FILE_STANDARD_INFORMATION {
    LARGE_INTEGER AllocationSize;
    LARGE_INTEGER EndOfFile;
    ULONG NumberOfLinks;
    BOOLEAN DeletePending;
    BOOLEAN Directory;
} FWSTORE_FILE_STANDARD_INFORMATION, *PFWSTORE_FILE_STANDARD_INFORMATION;

extern "C" {
    LONG __stdcall NtCreateFile(
        PHANDLE FileHandle, ACCESS_MASK DesiredAccess,
        PFWSTORE_OBJECT_ATTRIBUTES ObjectAttributes,
        PFWSTORE_IO_STATUS_BLOCK IoStatusBlock,
        PLARGE_INTEGER AllocationSize, ULONG FileAttributes,
        ULONG ShareAccess, ULONG CreateDisposition, ULONG CreateOptions);
    LONG __stdcall NtReadFile(
        HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
        PFWSTORE_IO_STATUS_BLOCK IoStatusBlock, PVOID Buffer, ULONG Length,
        PLARGE_INTEGER ByteOffset);
    LONG __stdcall NtQueryInformationFile(
        HANDLE FileHandle, PFWSTORE_IO_STATUS_BLOCK IoStatusBlock,
        PVOID FileInformation, ULONG Length, ULONG FileInformationClass);
    LONG __stdcall NtClose(HANDLE Handle);
}
#endif

namespace {

#ifdef _XBOX
u32 NtSizeByReads(HANDLE h) {
    u32 total = 0u;
    u8 tmp[512];
    for (int guard = 0; guard < 8192; ++guard) {
        __try {
            FWSTORE_IO_STATUS_BLOCK ios;
            memset(&ios, 0, sizeof(ios));
            LARGE_INTEGER off;
            off.QuadPart = static_cast<LONGLONG>(total);
            LONG st = NtReadFile(h, NULL, NULL, NULL, &ios, tmp, sizeof(tmp), &off);
            if (st != 0 || ios.Information == 0u) break;
            total += static_cast<u32>(ios.Information);
            if (ios.Information < sizeof(tmp)) break;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            break;
        }
    }
    return total;
}
#endif

static bool EndsWithIgnoreCase(const char* s, const char* suffix) {
    if (!s || !suffix) return false;
    const size_t slen = strlen(s);
    const size_t suflen = strlen(suffix);
    if (slen < suflen) return false;
    return _stricmp(s + (slen - suflen), suffix) == 0;
}

static bool IsSmallConfigFileName(const char* name) {
    if (!name) return false;
    return EndsWithIgnoreCase(name, "_config.bin") ||
           EndsWithIgnoreCase(name, ".ddc");
}

#ifdef _XBOX
static LONG OpenFileNtStatus(const char* rawPath, bool asDirectory, HANDLE* outHandle) {
    if (outHandle) *outHandle = NULL;
    if (!rawPath || rawPath[0] == '\0') return static_cast<LONG>(0xC000000DL);
    const int ntPasses = FwPaths_NtPassCount(rawPath);
    LONG lastSt = static_cast<LONG>(0xC0000034L);
    for (int pass = 0; pass < ntPasses; ++pass) {
        char ntPath[320];
        if (!FwPaths_MapToNt(rawPath, ntPath, sizeof(ntPath), pass)) break;
        __try {
            FWSTORE_ANSI_STRING objName;
            objName.Length        = static_cast<USHORT>(strlen(ntPath));
            objName.MaximumLength = static_cast<USHORT>(strlen(ntPath) + 1u);
            objName.Buffer        = ntPath;
            FWSTORE_OBJECT_ATTRIBUTES objAttr;
            objAttr.RootDirectory = NULL;
            objAttr.ObjectName    = &objName;
            objAttr.Attributes    = 0x40u;
            FWSTORE_IO_STATUS_BLOCK ios;
            memset(&ios, 0, sizeof(ios));
            HANDLE h = NULL;
            const ULONG opts = asDirectory ? 0x00000021u : 0x00000020u;
            LONG st = NtCreateFile(&h, 0x00100001u, &objAttr, &ios, NULL,
                                   asDirectory ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   1u, opts);
            lastSt = st;
            if (st == 0 && h != NULL) {
                if (outHandle) *outHandle = h;
                else NtClose(h);
                return 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            lastSt = static_cast<LONG>(0xC0000005L);
        }
    }
    return lastSt;
}
#endif

} // namespace

const char* FwStore_GetRootsLabel() {
    return "Hdd1:/Hdd:/Usb0-3:/Usb:/IntMu:";
}

bool FwStore_DirExists(const char* dirPath) {
    if (!dirPath || dirPath[0] == '\0') return false;
#ifdef _XBOX
    if (OpenFileNtStatus(dirPath, true, NULL) == 0) return true;
    const DWORD attrs = GetFileAttributesA(dirPath);
    return (attrs != static_cast<DWORD>(0xFFFFFFFFu)) && ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u);
#else
    struct _stat st;
    if (_stat(dirPath, &st) != 0) return false;
    return (st.st_mode & _S_IFDIR) != 0;
#endif
}

bool FwStore_ValidateCandidate(const char* name, const u8* hdr, size_t got, u32 fileSize,
                               const char** outReason) {
    if (outReason) *outReason = "ok";
    if (fileSize == 0u) {
        if (outReason) *outReason = "vacio_0B";
        return false;
    }
    const u32 minBytes = IsSmallConfigFileName(name) ? 4u : 16u;
    if (fileSize < minBytes) {
        if (outReason) *outReason = "tamano_insuficiente";
        return false;
    }
    if (!hdr || got < (minBytes < 6u ? minBytes : 6u)) {
        if (outReason) *outReason = "lectura_incompleta";
        return false;
    }
    const bool looksText = (got >= 4u &&
        (hdr[0] == '<' || memcmp(hdr, "<!DO", 4) == 0 ||
         memcmp(hdr, "<htm", 4) == 0 || memcmp(hdr, "HTTP", 4) == 0 ||
         memcmp(hdr, "404:", 4) == 0 || memcmp(hdr, "Not ", 4) == 0));
    if (looksText) {
        if (outReason) *outReason = "formato_html_o_texto";
        return false;
    }
    return true;
}

bool FwStore_Open(const char* rawPath, FwFile* out) {
    if (!rawPath || !out) return false;
    memset(out, 0, sizeof(*out));
#ifdef _XBOX
    HANDLE h = NULL;
    if (OpenFileNtStatus(rawPath, false, &h) == 0 && h != NULL) {
        u32 sz = 0u;
        __try {
            FWSTORE_FILE_STANDARD_INFORMATION fsi;
            FWSTORE_IO_STATUS_BLOCK ios;
            memset(&fsi, 0, sizeof(fsi));
            memset(&ios, 0, sizeof(ios));
            LONG qst = NtQueryInformationFile(h, &ios, &fsi, sizeof(fsi), 5u);
            if (qst == 0) {
                LONGLONG eof = fsi.EndOfFile.QuadPart;
                if (eof < 0) eof = 0;
                if (eof > 0x7FFFFFFFLL) eof = 0x7FFFFFFFLL;
                sz = static_cast<u32>(eof);
            } else {
                sz = NtSizeByReads(h);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            sz = 0u;
        }
        out->isOpen = true;
        out->isNt   = true;
        out->hNt    = reinterpret_cast<void*>(h);
        out->size   = sz;
        return true;
    }
#endif
    FILE* fp = fopen(rawPath, "rb");
    if (!fp) return false;
    fseek(fp, 0, SEEK_END);
    const long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    out->isOpen = true;
    out->isNt   = false;
    out->hNt    = NULL;
    out->fp     = fp;
    out->size   = (sz > 0) ? static_cast<u32>(sz) : 0u;
    return true;
}

void FwStore_Close(FwFile* f) {
    if (!f || !f->isOpen) return;
#ifdef _XBOX
    if (f->isNt && f->hNt != NULL) {
        __try { NtClose(reinterpret_cast<HANDLE>(f->hNt)); } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
#endif
    if (f->fp) fclose(f->fp);
    memset(f, 0, sizeof(*f));
}

size_t FwStore_ReadAt(FwFile* f, u32 offset, u8* dst, size_t len) {
    if (!f || !f->isOpen || !dst || len == 0u) return 0u;
    if (offset >= f->size) return 0u;
    if (len > static_cast<size_t>(f->size - offset)) {
        len = static_cast<size_t>(f->size - offset);
    }
#ifdef _XBOX
    if (f->isNt && f->hNt != NULL) {
        size_t got = 0u;
        while (got < len) {
            __try {
                FWSTORE_IO_STATUS_BLOCK ios;
                memset(&ios, 0, sizeof(ios));
                LARGE_INTEGER off;
                off.QuadPart = static_cast<LONGLONG>(offset + static_cast<u32>(got));
                LONG st = NtReadFile(reinterpret_cast<HANDLE>(f->hNt), NULL, NULL, NULL,
                                     &ios, dst + got, static_cast<ULONG>(len - got), &off);
                if (st == 0 && ios.Information > 0u) {
                    got += static_cast<size_t>(ios.Information);
                } else {
                    break;
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                break;
            }
        }
        return got;
    }
#endif
    if (!f->fp) return 0u;
    if (fseek(f->fp, static_cast<long>(offset), SEEK_SET) != 0) return 0u;
    return fread(dst, 1u, len, f->fp);
}

static void LogFirmwareSearchDiagnostics(const char* appsDir, const char* const* names, int count) {
    const char* roots[16];
    const int rootCount = FwPaths_BuildRoots(appsDir, roots, 16);
    LogInfo("[BT-FW-STORE] Diagnostico de busqueda (%d candidatos, appsDir='%s'):",
            count, (appsDir && appsDir[0]) ? appsDir : "(vacio)");
    for (int r = 0; r < rootCount; ++r) {
        char fwDir[320];
        _snprintf(fwDir, sizeof(fwDir) - 1u, "%s\\firmware", roots[r]);
        fwDir[sizeof(fwDir) - 1u] = '\0';
        const bool dirOk = FwStore_DirExists(fwDir);
        LogInfo("[BT-FW-STORE]   dir '%s': %s", fwDir, dirOk ? "EXISTE" : "NO_EXISTE");
        if (!dirOk) continue;

        for (int c = 0; c < count; ++c) {
            if (!names[c] || names[c][0] == '\0') continue;
            char candPath[320];
            _snprintf(candPath, sizeof(candPath) - 1u, "%s\\%s", fwDir, names[c]);
            candPath[sizeof(candPath) - 1u] = '\0';
            FwFile probe;
            if (FwStore_Open(candPath, &probe)) {
                u8 hdr[16];
                memset(hdr, 0, sizeof(hdr));
                const size_t got = FwStore_ReadAt(&probe, 0u, hdr, sizeof(hdr));
                const u32 sz = probe.size;
                FwStore_Close(&probe);
                const char* reason = "ok";
                if (!FwStore_ValidateCandidate(names[c], hdr, got, sz, &reason)) {
                    LogError("[BT-FW-STORE]     '%s': RECHAZADO (%u B, motivo=%s)",
                             names[c], static_cast<unsigned>(sz), reason);
                } else {
                    LogInfo("[BT-FW-STORE]     '%s': EXISTE (%u B, valido)",
                            names[c], static_cast<unsigned>(sz));
                }
            } else {
#ifdef _XBOX
                const LONG st = OpenFileNtStatus(candPath, false, NULL);
                const bool missing = (st == static_cast<LONG>(0xC0000034L) ||
                                      st == static_cast<LONG>(0xC000003AL) ||
                                      st == static_cast<LONG>(0xC000000FL));
                LogInfo("[BT-FW-STORE]     '%s': %s (nt=0x%08X)",
                        names[c], missing ? "NO_EXISTE" : "FALLO_APERTURA",
                        static_cast<unsigned>(st));
#else
                struct _stat st;
                const bool exists = (_stat(candPath, &st) == 0);
                LogInfo("[BT-FW-STORE]     '%s': %s (errno=%d)",
                        names[c], exists ? "FALLO_APERTURA" : "NO_EXISTE", errno);
#endif
            }
        }
    }
}

bool FwStore_FindAnyFirmware(const char* appsDir, const char* const* names, int count,
                             const char** outName, char* outPath, size_t outCap,
                             char* outRoot, size_t rootCap) {
    if (!names || count <= 0 || !outPath || outCap == 0u) return false;
    const char* roots[16];
    const int rootCount = FwPaths_BuildRoots(appsDir, roots, 16);

    for (int c = 0; c < count; ++c) {
        const char* name = names[c];
        if (!name || name[0] == '\0') continue;
        for (int r = 0; r < rootCount; ++r) {
            _snprintf(outPath, outCap, "%s\\firmware\\%s", roots[r], name);
            outPath[outCap - 1u] = '\0';
            FwFile probe;
            if (!FwStore_Open(outPath, &probe)) continue;
            u8 hdr[16];
            memset(hdr, 0, sizeof(hdr));
            const size_t got = FwStore_ReadAt(&probe, 0u, hdr, sizeof(hdr));
            const u32 sz = probe.size;
            FwStore_Close(&probe);
            const char* reason = "ok";
            if (!FwStore_ValidateCandidate(name, hdr, got, sz, &reason)) {
                LogError("[BT-FW-STORE] Candidato rechazado '%s' (%u B, motivo=%s).",
                         outPath, static_cast<unsigned>(sz), reason);
                continue;
            }
            if (outName) *outName = name;
            if (outRoot && rootCap > 0u) {
                _snprintf(outRoot, rootCap, "%s", roots[r]);
                outRoot[rootCap - 1u] = '\0';
            }
            LogInfo("[BT-FW-STORE] Encontrado '%s' (%u B).", outPath, static_cast<unsigned>(sz));
            return true;
        }
    }

    char rootList[384];
    FwPaths_RootList(roots, rootCount, rootList, sizeof(rootList));
    LogError("[BT-FW-STORE] No encontrado '%s' (%d nombre(s)); probado <raiz>\\firmware en: %s",
             (names[0] && names[0][0]) ? names[0] : "?", count, rootList);
    LogFirmwareSearchDiagnostics(appsDir, names, count);
    outPath[0] = '\0';
    return false;
}

bool FwStore_FindFirmware(const char* appsDir, const char* name,
                          char* outPath, size_t outCap,
                          char* outRoot, size_t rootCap) {
    if (!name || name[0] == '\0' || !outPath || outCap == 0u) return false;
    const char* single[1] = { name };
    return FwStore_FindAnyFirmware(appsDir, single, 1, NULL, outPath, outCap, outRoot, rootCap);
}

bool FwStore_FindFileInApps(const char* appsDir, const char* name,
                            char* outPath, size_t outCap) {
    if (!name || name[0] == '\0' || !outPath || outCap == 0u) return false;
    for (int i = -1; i < kFwRootCount; ++i) {
        const char* root = (i < 0)
            ? ((appsDir && appsDir[0] != '\0') ? appsDir : NULL)
            : kFwRoots[i];
        if (!root || root[0] == '\0') continue;
        _snprintf(outPath, outCap, "%s\\%s", root, name);
        outPath[outCap - 1u] = '\0';
        FwFile probe;
        if (FwStore_Open(outPath, &probe)) {
            FwStore_Close(&probe);
            return true;
        }
    }
    return false;
}
