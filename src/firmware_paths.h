// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Rutas donde FwStore busca firmware y su traduccion a rutas NT. Logica pura
// (sin E/S) para poder probarla en host.
#include <stdio.h>
#include <string.h>

// Raices conocidas. Las letras de unidad se traducen a \Device\... antes de
// abrir, asi que funcionan aunque la unidad aun no tenga letra.
static const char* const kFwRoots[] = {
    "Hdd1:\\Apps\\AnyLink 360",
    "Hdd:\\Apps\\AnyLink 360",
    "Usb0:\\Apps\\AnyLink 360",
    "Usb1:\\Apps\\AnyLink 360",
    "Usb2:\\Apps\\AnyLink 360",
    "Usb3:\\Apps\\AnyLink 360",
    "Usb:\\Apps\\AnyLink 360",
    "IntMu:\\Apps\\AnyLink 360",
    "\\Device\\BuiltInMuSfc\\Apps\\AnyLink 360",
    "\\Device\\BuiltInMuMmcStorage\\Apps\\AnyLink 360"
};
static const int kFwRootCount = static_cast<int>(sizeof(kFwRoots) / sizeof(kFwRoots[0]));

// appsDir primero (si lo hay) y despues las raices conocidas, sin repetir.
static inline int FwPaths_BuildRoots(const char* appsDir, const char** out, int cap) {
    int n = 0;
    if (appsDir && appsDir[0] != '\0' && n < cap) out[n++] = appsDir;
    for (int i = 0; i < kFwRootCount && n < cap; ++i) {
        bool dup = false;
        for (int j = 0; j < n; ++j) {
            if (_stricmp(out[j], kFwRoots[i]) == 0) { dup = true; break; }
        }
        if (!dup) out[n++] = kFwRoots[i];
    }
    return n;
}

// IntMu: puede ser SFC o MMC segun la consola: se prueban las dos.
static inline int FwPaths_NtPassCount(const char* path) {
    return (path && _strnicmp(path, "IntMu:", 6) == 0) ? 2 : 1;
}

static inline bool FwPaths_MapToNt(const char* path, char* out, size_t outSize, int pass) {
    if (!path || path[0] == '\0' || !out || outSize < 8u) return false;
    if (_strnicmp(path, "\\Device\\", 8) == 0 || _strnicmp(path, "\\??\\", 4) == 0) {
        _snprintf(out, outSize, "%s", path);
        out[outSize - 1] = '\0';
        return true;
    }
    static const struct { const char* prefix; const char* dev; } kMap[] = {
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
        const size_t plen = strlen(kMap[i].prefix);
        if (_strnicmp(path, kMap[i].prefix, plen) != 0) continue;
        const char* dev = (pass == 1 && _stricmp(kMap[i].prefix, "IntMu:") == 0)
            ? "\\Device\\BuiltInMuMmcStorage" : kMap[i].dev;
        const char* rest = path + plen;
        while (*rest == '\\' || *rest == '/') ++rest;
        if (*rest == '\0') {
            _snprintf(out, outSize, "%s", dev);
        } else {
            _snprintf(out, outSize, "%s\\%s", dev, rest);
        }
        out[outSize - 1] = '\0';
        for (size_t j = 0; out[j] != '\0'; ++j) {
            if (out[j] == '/') out[j] = '\\';
        }
        return true;
    }
    return false;
}

// Lista compacta de las raices probadas para una sola linea de log: quita el
// sufijo comun "\Apps\AnyLink 360" de las raices conocidas.
static inline void FwPaths_RootList(const char* const* roots, int count, char* out, size_t cap) {
    static const char kSuffix[] = "\\Apps\\AnyLink 360";
    const size_t sufLen = sizeof(kSuffix) - 1u;
    if (!out || cap == 0u) return;
    out[0] = '\0';
    size_t used = 0u;
    for (int r = 0; r < count && used + 1u < cap; ++r) {
        size_t len = strlen(roots[r]);
        if (len > sufLen && _stricmp(roots[r] + len - sufLen, kSuffix) == 0) len -= sufLen;
        const int w = _snprintf(out + used, cap - used, "%s%.*s", (r == 0) ? "" : "; ",
                                static_cast<int>(len), roots[r]);
        out[cap - 1u] = '\0';
        if (w < 0) break;
        used += static_cast<size_t>(w);
    }
}
