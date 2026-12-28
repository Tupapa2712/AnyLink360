// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Copia de la carpeta firmware del paquete al instalar con origen local. Los
// archivos de firmware\wifi van sueltos al destino, como hace el paquete que
// descarga el Manager: el plugin mira firmware\wifi y despues firmware.
// Se incluye detras de <xtl.h> (consola) o <windows.h> (pruebas host).

#include <stdio.h>
#include <string.h>

typedef bool (*FwCopyFileFn)(const char* src, const char* dst);

static bool FwIsFirmwareFile(const char* name) {
    const char* dot = strrchr(name, '.');
    if (!dot) return false;
    return _stricmp(dot, ".bin") == 0 || _stricmp(dot, ".hcd") == 0 || _stricmp(dot, ".sfi") == 0 ||
           _stricmp(dot, ".ddc") == 0 || _stricmp(dot, ".bseq") == 0;
}

static void FwCopyOneDir(const char* srcDir, const char* dstDir, FwCopyFileFn copy,
                         unsigned long* copied, unsigned long* failed) {
    char pat[260];
    _snprintf(pat, sizeof(pat) - 1u, "%s\\*", srcDir);
    pat[sizeof(pat) - 1u] = '\0';
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0u || !FwIsFirmwareFile(fd.cFileName)) continue;
        char sp[260];
        char dp[260];
        _snprintf(sp, sizeof(sp) - 1u, "%s\\%s", srcDir, fd.cFileName);
        sp[sizeof(sp) - 1u] = '\0';
        _snprintf(dp, sizeof(dp) - 1u, "%s\\%s", dstDir, fd.cFileName);
        dp[sizeof(dp) - 1u] = '\0';
        if (copy(sp, dp)) ++*copied;
        else if (failed) ++*failed;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

// Devuelve cuantos archivos se copiaron. dstDir ya debe existir.
static unsigned long FwCopyLocalTree(const char* srcDir, const char* dstDir, FwCopyFileFn copy,
                                     unsigned long* outFailed) {
    unsigned long copied = 0u;
    FwCopyOneDir(srcDir, dstDir, copy, &copied, outFailed);
    char wifi[260];
    _snprintf(wifi, sizeof(wifi) - 1u, "%s\\wifi", srcDir);
    wifi[sizeof(wifi) - 1u] = '\0';
    FwCopyOneDir(wifi, dstDir, copy, &copied, outFailed);
    return copied;
}
