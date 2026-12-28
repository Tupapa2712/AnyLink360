// SPDX-License-Identifier: GPL-3.0-or-later
// #59: manager_update_check (1 por defecto; 0 = no buscar al abrir el Manager).
#include "src/config_store.h"
#include "src/launch_ini_editor.h"
#include <stdio.h>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    AnyLinkConfig cfg;
    ResetDefaultConfig(cfg);
    CHECK(cfg.managerUpdateCheck);

    // Config de 5.3/6.0 sin la clave, vacia o ausente: como siempre.
    CHECK(ManagerUpdateCheck_Enabled("language=1\r\nsetup_done=1\r\n"));
    CHECK(ManagerUpdateCheck_Enabled(""));
    CHECK(ManagerUpdateCheck_Enabled(NULL));
    CHECK(ManagerUpdateCheck_Enabled("manager_update_check=1\n"));
    CHECK(ManagerUpdateCheck_Enabled("manager_update_check=\n"));
    CHECK(ManagerUpdateCheck_Enabled("manager_update_check=hola\n"));
    // Apagado: CRLF, LF, espacios, mayusculas y ultima linea sin salto.
    CHECK(!ManagerUpdateCheck_Enabled("manager_update_check=0\n"));
    CHECK(!ManagerUpdateCheck_Enabled("language=1\r\nmanager_update_check=0\r\ntheme=2\r\n"));
    CHECK(!ManagerUpdateCheck_Enabled("a=1\n  Manager_Update_Check = 0  "));
    // Otras claves parecidas y comentarios no cuentan.
    CHECK(ManagerUpdateCheck_Enabled("manager_update_check2=0\nxmanager_update_check=0\n"));
    CHECK(ManagerUpdateCheck_Enabled("; manager_update_check=0\n"));

    printf("test_manager_update_check: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
