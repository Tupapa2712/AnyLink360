// SPDX-License-Identifier: GPL-3.0-or-later
// Instalacion local del Manager: firmware\wifi del paquete llega a la carpeta
// donde lo busca el plugin (Apps\AnyLink 360\firmware).
#include <windows.h>
#include <direct.h>
#include "../../manager/fw_local_copy.h"

static int g_fail = 0;
static int g_checks = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fail; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static bool Copy(const char* src, const char* dst) { return CopyFileA(src, dst, FALSE) != 0; }
static bool CopyNever(const char*, const char*) { return false; }

static void Put(const char* path, const char* text) {
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

static bool Holds(const char* path, const char* text) {
    char buf[64] = { 0 };
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fread(buf, 1u, sizeof(buf) - 1u, f);
    fclose(f);
    return strcmp(buf, text) == 0;
}

static bool Exists(const char* path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

int main() {
    char tmp[200];
    GetTempPathA(sizeof(tmp), tmp);
    char root[240];
    _snprintf(root, sizeof(root), "%sal_fwcopy_%lu", tmp, GetCurrentProcessId());
    _mkdir(root);
    char src[260], wifi[260], dst[260], p[300];
    _snprintf(src, sizeof(src), "%s\\src", root);
    _snprintf(wifi, sizeof(wifi), "%s\\wifi", src);
    _snprintf(dst, sizeof(dst), "%s\\dst", root);
    _mkdir(src); _mkdir(wifi); _mkdir(dst);

    const char* in[] = { "src\\rtl8761bu_fw.bin", "src\\BCM.hcd", "src\\ibt-1.sfi", "src\\ibt-1.ddc",
                         "src\\ibt-1.bseq", "src\\LEEME.txt", "src\\wifi\\rtw8822c_tables.bin",
                         "src\\wifi\\mt7662u.bin", "src\\wifi\\notas.txt" };
    for (int i = 0; i < 9; ++i) {
        _snprintf(p, sizeof(p), "%s\\%s", root, in[i]);
        Put(p, in[i]);
    }

    unsigned long failed = 0u;
    CHECK(FwCopyLocalTree(src, dst, Copy, &failed) == 7u);
    CHECK(failed == 0u);
    const char* out[] = { "rtl8761bu_fw.bin", "BCM.hcd", "ibt-1.sfi", "ibt-1.ddc", "ibt-1.bseq",
                          "rtw8822c_tables.bin", "mt7662u.bin" };
    for (int i = 0; i < 7; ++i) {
        _snprintf(p, sizeof(p), "%s\\%s", dst, out[i]);
        CHECK(Exists(p));
    }
    _snprintf(p, sizeof(p), "%s\\rtw8822c_tables.bin", dst);
    CHECK(Holds(p, "src\\wifi\\rtw8822c_tables.bin"));
    _snprintf(p, sizeof(p), "%s\\LEEME.txt", dst);
    CHECK(!Exists(p));
    _snprintf(p, sizeof(p), "%s\\notas.txt", dst);
    CHECK(!Exists(p));
    _snprintf(p, sizeof(p), "%s\\wifi", dst);
    CHECK(!Exists(p));

    failed = 0u;
    CHECK(FwCopyLocalTree(src, dst, CopyNever, &failed) == 0u);
    CHECK(failed == 7u);

    // Sin carpeta wifi (paquete antiguo) se copia lo demas.
    _snprintf(p, sizeof(p), "%s\\*", wifi);
    for (int i = 6; i < 9; ++i) {
        _snprintf(p, sizeof(p), "%s\\%s", root, in[i]);
        DeleteFileA(p);
    }
    _rmdir(wifi);
    CHECK(FwCopyLocalTree(src, dst, Copy, NULL) == 5u);

    for (int i = 0; i < 6; ++i) {
        _snprintf(p, sizeof(p), "%s\\%s", root, in[i]);
        DeleteFileA(p);
    }
    for (int i = 0; i < 7; ++i) {
        _snprintf(p, sizeof(p), "%s\\%s", dst, out[i]);
        DeleteFileA(p);
    }
    _rmdir(src); _rmdir(dst); _rmdir(root);
    printf("test_manager_fw_copy: %d ok, %d fallos\n", g_checks - g_fail, g_fail);
    return g_fail ? 1 : 0;
}
