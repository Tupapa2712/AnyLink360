// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Vuelta atras al arrancar (ver common\set_rollback.h). Solo se mira una vez, en el arranque.

enum UpdateGuardResult {
    UG_NOTHING = 0,
    UG_RESTORED,      // se volvio a la version anterior: hay que reiniciar para usarla
    UG_FAILED
};

// appsDir: "<unidad>:\Apps\AnyLink 360".
UpdateGuardResult UpdateGuard_Boot(const char* appsDir, const char* buildId, bool failedBoots);
void UpdateGuard_Stable(const char* appsDir, const char* buildId);
// Configuracion restaurada desde el Manager (common\set_settings.h). Antes de leer ningun ajuste.
void UpdateGuard_Settings(const char* appsDir);
