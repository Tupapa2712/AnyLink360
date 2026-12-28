// SPDX-License-Identifier: GPL-3.0-or-later
// Tablas que pasaron de la imagen a memoria del sistema: con reserva funcionan como antes y
// sin ella la funcion queda apagada, sin punteros nulos en uso.
#include "x12a_test.h"
#include <windows.h>
#include "src/sys_mem.h"
static int g_live = 0;
static bool g_noMem = false;
static void* FakeAlloc(unsigned n) {
    if (g_noMem) return NULL;
    ++g_live;
    void* const p = malloc(n);
    memset(p, 0xCD, n);     // la reserva real tampoco viene a cero
    return p;
}
static void FakeFree(void* p) { if (p) { --g_live; free(p); } }
#define SysMem_Alloc FakeAlloc
#define SysMem_Free FakeFree
#include "src/mousehook/camera_table.h"
#include "src/dongle_ini.cpp"

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static void TestCameras() {
    CamTable t = { NULL, 0 };
    LearnedCamera e; memset(&e, 0, sizeof(e));
    CHECK(!CamTable_Add(t, e));          // antes de iniciar
    g_noMem = true;
    CHECK(!CamTable_Reset(t) && !t.v && t.n == 0 && !CamTable_Add(t, e));
    g_noMem = false;
    CHECK(CamTable_Reset(t) && t.v);     // la recarga siguiente lo vuelve a intentar
    for (int i = 0; i < kMousehookMaxCams + 5; ++i) { e.titleId = i; CamTable_Add(t, e); }
    CHECK(t.n == kMousehookMaxCams && t.v[191].titleId == 191);
    CHECK(CamTable_Reset(t) && t.n == 0 && g_live == 1);   // recargar no reserva otra vez
    CamTable_Free(t); CamTable_Free(t);
    CHECK(!t.v && t.n == 0 && g_live == 0 && !CamTable_Add(t, e));
}

static void TestDongleIni(const char* dir) {
    char path[600];
    _snprintf(path, sizeof(path), "%s\\dongle.ini", dir);
    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (!f) return;
    fputs("[usb]\r\nvid=0x0BDA\r\npid=0x8771\r\ninit_delay_ms=250\r\n", f);
    fclose(f);
    DongleIniProfile p;
    CHECK(DongleIni_Reload(dir) && DongleIni_Count() == 1);
    CHECK(DongleIni_FindCached(0x0BDA, 0x8771, &p) && p.initDelayMs == 250);
    CHECK(g_live == 0);
    g_noMem = true;
    CHECK(!DongleIni_Reload(dir) && DongleIni_Count() == 0 && !DongleIni_IsKnownCached(0x0BDA, 0x8771));
    g_noMem = false;
    CHECK(DongleIni_Reload(dir) && DongleIni_Count() == 1 && g_live == 0);
    remove(path);
}

int main(int argc, char** argv) {
    TestCameras();
    TestDongleIni(argc > 1 ? argv[1] : ".");
    return Finish("test_pool_tables");
}
