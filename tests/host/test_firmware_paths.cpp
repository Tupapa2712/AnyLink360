// SPDX-License-Identifier: GPL-3.0-or-later
// Busqueda de firmware (#48/#33) y estado "FALTA FIRMWARE" del Manager.
#include <direct.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../../manager/bt_status_label.h"
#include "../../src/firmware_paths.h"
#include "../../src/firmware_store.h"

static char g_log[32768];
static size_t g_logLen = 0u;
static size_t g_maxLine = 0u;
static void Capture(const char* fmt, va_list args) {
    char line[2048];
    _vsnprintf(line, sizeof(line) - 1u, fmt, args);
    line[sizeof(line) - 1u] = '\0';
    const size_t len = strlen(line);
    if (len > g_maxLine) g_maxLine = len;
    if (g_logLen + len + 2u >= sizeof(g_log)) return;
    memcpy(g_log + g_logLen, line, len);
    g_logLen += len;
    g_log[g_logLen++] = '\n';
    g_log[g_logLen] = '\0';
}
void LogInfo(const char* fmt, ...) { va_list a; va_start(a, fmt); Capture(fmt, a); va_end(a); }
void LogError(const char* fmt, ...) { va_list a; va_start(a, fmt); Capture(fmt, a); va_end(a); }
static void ResetLog() { g_logLen = 0u; g_log[0] = '\0'; g_maxLine = 0u; }

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static bool Maps(const char* in, const char* expected, int pass) {
    char out[320];
    return FwPaths_MapToNt(in, out, sizeof(out), pass) && strcmp(out, expected) == 0;
}

int main(int argc, char** argv) {
    // Raices: appsDir primero y despues todas las conocidas.
    const char* roots[16];
    const char* appsDir = "\\Device\\Harddisk0\\Partition1\\Plugins\\AnyLink";
    const int n = FwPaths_BuildRoots(appsDir, roots, 16);
    CHECK(n == 11);
    CHECK(strcmp(roots[0], appsDir) == 0);
    const char* expected[10] = {
        "Hdd1:", "Hdd:", "Usb0:", "Usb1:", "Usb2:", "Usb3:", "Usb:", "IntMu:",
        "\\Device\\BuiltInMuSfc", "\\Device\\BuiltInMuMmcStorage"
    };
    for (int i = 0; i < 10; ++i) {
        char want[96];
        _snprintf(want, sizeof(want), "%s\\Apps\\AnyLink 360", expected[i]);
        CHECK(strcmp(roots[i + 1], want) == 0);
    }
    CHECK(FwPaths_BuildRoots(NULL, roots, 16) == 10);
    CHECK(FwPaths_BuildRoots("", roots, 16) == 10);
    CHECK(FwPaths_BuildRoots("hdd1:\\apps\\anylink 360", roots, 16) == 10); // sin repetir

    // Rutas NT: no dependen de que la unidad tenga letra.
    CHECK(Maps("Hdd1:\\a\\b.bin", "\\Device\\Harddisk0\\Partition1\\a\\b.bin", 0));
    CHECK(Maps("Hdd:\\a", "\\Device\\Harddisk0\\Partition1\\a", 0));
    CHECK(Maps("Usb0:\\a", "\\Device\\Mass0\\a", 0));
    CHECK(Maps("Usb1:\\a", "\\Device\\Mass1\\a", 0));
    CHECK(Maps("Usb2:\\a", "\\Device\\Mass2\\a", 0));
    CHECK(Maps("Usb3:\\a", "\\Device\\Mass3\\a", 0));
    CHECK(Maps("Usb:\\a", "\\Device\\Mass0\\a", 0));
    CHECK(Maps("IntMu:\\a", "\\Device\\BuiltInMuSfc\\a", 0));
    CHECK(Maps("IntMu:\\a", "\\Device\\BuiltInMuMmcStorage\\a", 1));
    CHECK(FwPaths_NtPassCount("IntMu:\\a") == 2);
    CHECK(FwPaths_NtPassCount("Hdd1:\\a") == 1);
    CHECK(Maps("\\Device\\Mass2\\x", "\\Device\\Mass2\\x", 0));
    char tmp[64];
    CHECK(!FwPaths_MapToNt("Game:\\a", tmp, sizeof(tmp), 0));

    // Busqueda real en appsDir: el log dice la ruta que funciono.
    CHECK(argc > 1);
    const char* dir = (argc > 1) ? argv[1] : ".";
    char fwDir[520], fwFile[560], line[640];
    _snprintf(fwDir, sizeof(fwDir), "%s\\firmware", dir);
    _mkdir(fwDir);
    _snprintf(fwFile, sizeof(fwFile), "%s\\prueba_fw.bin", fwDir);
    FILE* f = fopen(fwFile, "wb");
    CHECK(f != NULL);
    if (f) {
        const unsigned char data[32] = { 'R', 'e', 'a', 'l', 't', 'e', 'c', 'h' };
        fwrite(data, 1, sizeof(data), f);
        fclose(f);
    }
    char found[600], root[600];
    ResetLog();
    CHECK(FwStore_FindFirmware(dir, "prueba_fw.bin", found, sizeof(found), root, sizeof(root)));
    CHECK(strcmp(found, fwFile) == 0 && strcmp(root, dir) == 0);
    _snprintf(line, sizeof(line), "Encontrado '%s'", fwFile);
    CHECK(strstr(g_log, line) != NULL);

    // No encontrado: una sola linea con todas las raices probadas.
    ResetLog();
    CHECK(!FwStore_FindFirmware("Hdd1:\\Apps\\AnyLink 360", "no_existe_fw.bin",
                                found, sizeof(found), NULL, 0));
    const char* one = strstr(g_log, "No encontrado 'no_existe_fw.bin'");
    CHECK(one != NULL);
    if (one) {
        const char* end = strchr(one, '\n');
        const char* list[10] = { "Hdd1:;", "Hdd:;", "Usb0:;", "Usb1:;", "Usb2:;", "Usb3:;",
                                 "Usb:;", "IntMu:;", "\\Device\\BuiltInMuSfc;",
                                 "\\Device\\BuiltInMuMmcStorage" };
        for (int i = 0; i < 10; ++i) {
            const char* at = strstr(one, list[i]);
            CHECK(at != NULL && end != NULL && at < end);
        }
    }

    // La linea cabe en el buffer del logger (512) aun con un appsDir largo.
    char rootList[384];
    const int n2 = FwPaths_BuildRoots(appsDir, roots, 16);
    FwPaths_RootList(roots, n2, rootList, sizeof(rootList));
    CHECK(strstr(rootList, appsDir) == rootList);
    CHECK(strstr(rootList, "BuiltInMuMmcStorage") != NULL);
    CHECK(strlen(rootList) + 120u < 512u);

    // #48: adaptador sin firmware obligatorio nunca sale como listo.
    CHECK(ManagerBt_FirmwareMissing(true, false, 3u, ""));
    CHECK(ManagerBt_FirmwareMissing(true, false, 0u, "FIRMWARE MISSING: a.bin"));
    CHECK(!ManagerBt_FirmwareMissing(true, false, 4u, "FIRMWARE FAILED: a.bin"));
    CHECK(!ManagerBt_FirmwareMissing(true, true, 3u, "READY"));
    CHECK(!ManagerBt_FirmwareMissing(false, false, 3u, "FIRMWARE MISSING: a.bin"));
    char label[96];
    ManagerBt_FormatFirmwareMissing("FALTA FIRMWARE", "rtl8761bu_fw.bin", label, sizeof(label));
    CHECK(strcmp(label, "FALTA FIRMWARE: rtl8761bu_fw.bin") == 0);
    ManagerBt_FormatFirmwareMissing("FALTA FIRMWARE", "", label, sizeof(label));
    CHECK(strcmp(label, "FALTA FIRMWARE") == 0);

    remove(fwFile);
    printf("Firmware paths: %d pass, %d fail\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
