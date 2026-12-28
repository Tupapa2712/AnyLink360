// SPDX-License-Identifier: GPL-3.0-or-later
// Arranque seguro: ejecuta src/safe_boot.cpp con cortes de verdad (se vuelve a abrir el
// archivo que quedo en disco), archivo danado, disco sin sitio y arranques al azar.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <windows.h>

#include "safe_boot.cpp"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("  FALLO %s\n", what); }
}

static std::string g_dir, g_file;
static const char* const kB = "20261225-0001+aabbccdd";

static void Boot(const char* build = kB, int setting = SAFE_BOOT_AUTO) {
    SafeBoot_Open(g_dir.c_str(), build, setting);
    SafeBoot_Begin();
}
static void Wipe() { DeleteFileA(g_file.c_str()); }
static bool Read36(unsigned char* b) {
    FILE* f = fopen(g_file.c_str(), "rb");
    if (!f) return false;
    const size_t n = fread(b, 1, 64, f);
    fclose(f);
    return n == 36;
}

static void TestCutAtEachPhase() {
    for (int phase = SBP_SETTINGS; phase < SBP_COUNT; ++phase) {
        Wipe();
        for (int boot = 0; boot < static_cast<int>(kSafeBootLimit); ++boot) {
            Boot();
            ck(SafeBoot_Why() == SBW_NORMAL, "aun no toca arranque minimo");
            for (int p = SBP_SETTINGS; p <= phase; ++p) SafeBoot_Enter(p);
            // corte: nadie avisa
        }
        Boot();
        ck(SafeBoot_Why() == SBW_FAILED_BOOTS, "tras el limite, arranque minimo");
        ck(SafeBoot_LastFailed() == phase, "dice la fase que fallo");
        // Un corte dentro del minimo no lo saca del minimo.
        Boot();
        ck(SafeBoot_Why() == SBW_FAILED_BOOTS && SafeBoot_LastFailed() == phase, "sigue minimo");
        SafeBoot_Stable();
        Boot();
        ck(SafeBoot_Why() == SBW_NORMAL, "tras un minimo estable se prueba uno normal");
        SafeBoot_Enter(phase);
        Boot();
        ck(SafeBoot_Why() == SBW_FAILED_BOOTS, "si vuelve a fallar, minimo otra vez");
        SafeBoot_Clear();
        Boot();
        ck(SafeBoot_Why() == SBW_NORMAL && (SafeBoot_Pack(1) & 0xFFu) == 1u, "limpiar desde el Manager");
        SafeBoot_Stable();
        Boot();
        ck((SafeBoot_Pack(1) & 0xFFu) == 1u && SafeBoot_LastFailed() == SBP_UNKNOWN, "el exito pone a cero");
    }
}

static void TestOrderly() {
    Wipe();
    for (int i = 0; i < 50; ++i) {
        Boot();
        ck(SafeBoot_Why() == SBW_NORMAL, "apagar durante el arranque no cuenta");
        SafeBoot_Enter(SBP_USB);
        SafeBoot_Undo();
        SafeBoot_Undo();
    }
    Boot(); SafeBoot_Enter(SBP_USB);
    Boot(); SafeBoot_Undo();                 // uno fallido y uno apagado bien
    Boot();
    ck(SafeBoot_Why() == SBW_NORMAL && (SafeBoot_Pack(1) & 0xFFu) == 2u, "apagar bien no borra los fallos de antes");
    // Excepcion capturada: guarda la fase, tambien en el primer fallo.
    Wipe();
    Boot(); SafeBoot_Enter(SBP_GUIDE); SafeBoot_Crashed();
    SafeBoot_Undo();                         // el cierre posterior no lo borra
    Boot();
    ck(SafeBoot_LastFailed() == SBP_GUIDE && SafeBoot_Why() == SBW_NORMAL, "excepcion con su fase");
    // Despues de estable, una excepcion no cuenta.
    SafeBoot_Stable(); SafeBoot_Crashed();
    Boot();
    ck((SafeBoot_Pack(1) & 0xFFu) == 1u, "fallo con el arranque ya hecho no cuenta");
}

static void TestSettings() {
    Wipe();
    for (int i = 0; i < 5; ++i) Boot(kB, SAFE_BOOT_OFF);
    ck(SafeBoot_Why() == SBW_NORMAL && GetFileAttributesA(g_file.c_str()) == INVALID_FILE_ATTRIBUTES,
       "apagado: ni cuenta ni escribe");
    Boot(kB, SAFE_BOOT_FORCE);
    ck(SafeBoot_Why() == SBW_FORCED, "forzado");
    SafeBoot_Stable();
    Boot();
    ck(SafeBoot_Why() == SBW_NORMAL, "al quitar el forzado vuelve a normal");
    for (int i = 0; i < 4; ++i) Boot();
    ck(SafeBoot_Why() == SBW_FAILED_BOOTS, "minimo");
    Boot("20261226-0001+00112233");
    ck(SafeBoot_Why() == SBW_NORMAL, "una version nueva empieza de cero");
    ck((SafeBoot_Pack(2) >> 20 & 15u) == 2u && (SafeBoot_Pack(2) & 0x80000000u) != 0u, "ajuste en el paquete");
}

static void TestDamaged() {
    // Cada byte del archivo cambiado, y todos los tamanos.
    unsigned char good[64];
    Wipe();
    Boot(); Boot();
    ck(Read36(good), "archivo de 36 bytes");
    for (int i = 0; i < 36; ++i) {
        unsigned char bad[64];
        memcpy(bad, good, 36);
        bad[i] ^= 0x41;
        FILE* f = fopen(g_file.c_str(), "wb"); fwrite(bad, 1, 36, f); fclose(f);
        Boot();
        ck(SafeBoot_Why() == SBW_NORMAL && (SafeBoot_Pack(1) & 0xFFu) == 1u, "danado = normal");
    }
    for (int n = 0; n < 36; ++n) {
        FILE* f = fopen(g_file.c_str(), "wb"); fwrite(good, 1, n, f); fclose(f);
        Boot();
        ck(SafeBoot_Why() == SBW_NORMAL, "cortado = normal");
    }
}

static void TestNoWrite() {
    // Sin sitio o sin permiso: el archivo no se puede crear.
    const std::string file = g_dir;
    g_dir += "\\no_existe";
    for (int i = 0; i < 6; ++i) {
        Boot();
        SafeBoot_Enter(SBP_KERNEL);
        ck(SafeBoot_Why() == SBW_NORMAL, "sin poder escribir = normal");
        SafeBoot_Stable(); SafeBoot_Undo(); SafeBoot_Crashed();
    }
    g_dir = file;
    // Archivo de solo lectura con un contador a medias: tampoco se queda en minimo.
    Wipe();
    Boot();
    SetFileAttributesA(g_file.c_str(), FILE_ATTRIBUTE_READONLY);
    for (int i = 0; i < 6; ++i) { Boot(); ck(SafeBoot_Why() == SBW_NORMAL, "solo lectura = normal"); }
    SetFileAttributesA(g_file.c_str(), FILE_ATTRIBUTE_NORMAL);
    // Nunca en la memoria interna, y con ruta vacia o larguisima no falla.
    static const char* const kNo[] = { "", "IntMu:\\Apps\\AnyLink 360", "\\Device\\BuiltInMuSfc\\Apps", "Flash:\\" };
    for (int k = 0; k < 4; ++k) {
        for (int i = 0; i < 4; ++i) {
            SafeBoot_Open(kNo[k], kB, SAFE_BOOT_AUTO);
            SafeBoot_Begin();
            ck(SafeBoot_Why() == SBW_NORMAL && g_path[0] == '\0', "memoria interna: ni lee ni escribe");
        }
    }
    const std::string lon(300, 'x');
    SafeBoot_Open(lon.c_str(), kB, SAFE_BOOT_AUTO);
    SafeBoot_Open(NULL, NULL, SAFE_BOOT_AUTO);
    ck(g_path[0] == '\0', "ruta larga o nula");
}

// Miles de arranques al azar contra un modelo minimo de lo que debe pasar.
static void TestRandom() {
    srand(20261225);
    Wipe();
    unsigned count = 0;
    int minimal = 0, normal = 0;
    for (int i = 0; i < 6000; ++i) {
        const bool wantMinimal = count >= kSafeBootLimit;
        Boot();
        ck((SafeBoot_Why() == SBW_FAILED_BOOTS) == wantMinimal, "modelo: modo");
        const int end = rand() % 5;
        const int phases = rand() % SBP_COUNT;
        for (int p = 1; p <= phases; ++p) SafeBoot_Enter(p);
        if (wantMinimal) {
            ++minimal;
            if (end == 0) { SafeBoot_Stable(); count = kSafeBootLimit - 1; }
            else if (end == 1) { SafeBoot_Clear(); count = 0; }
            else if (end == 2) SafeBoot_Undo();
            continue;
        }
        ++normal;
        if (end == 0) { SafeBoot_Stable(); count = 0; }
        else if (end == 1) SafeBoot_Undo();
        else if (end == 2) { SafeBoot_Crashed(); ++count; }
        else ++count;
    }
    ck(minimal > 300 && normal > 300, "se recorrieron los dos modos");
    printf("  al azar: %d normales, %d minimos\n", normal, minimal);
}

// Un arranque bueno escribe dos veces 36 bytes: contar y poner a cero.
static void TestFewWrites() {
    Wipe();
    Boot(); SafeBoot_Stable();
    Boot();
    unsigned char a[64], b[64];
    ck(Read36(a), "contado");
    for (int p = 1; p < SBP_COUNT; ++p) SafeBoot_Enter(p);
    ck(Read36(b) && memcmp(a, b, 36) == 0, "sin fallos previos las fases no escriben");
}

int main(int argc, char** argv) {
    g_dir = argc > 1 ? argv[1] : ".";
    g_file = g_dir + "\\AnyLink360.arranque";
    SetFileAttributesA(g_file.c_str(), FILE_ATTRIBUTE_NORMAL);
    TestCutAtEachPhase();
    TestOrderly();
    TestSettings();
    TestDamaged();
    TestNoWrite();
    TestRandom();
    TestFewWrites();
    Wipe();
    printf("test_safe_boot: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
