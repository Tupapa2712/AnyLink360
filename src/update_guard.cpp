// SPDX-License-Identifier: GPL-3.0-or-later
#include "update_guard.h"

#include <xtl.h>
#include "common/set_settings.h"
#include "config_store.h"
#include "health_policy.h"
#include "logger.h"
#include "sys_mem.h"

namespace {

bool RootOf(const char* appsDir, char root[16]) {
    const char* colon = strchr(appsDir, ':');
    if (!colon || colon - appsDir > 13) return false;
    const size_t n = static_cast<size_t>(colon - appsDir) + 1u;
    memcpy(root, appsDir, n);
    root[n] = '\0';
    return true;
}

// A estas alturas solo tiene letra segura la unidad de AnyLink. La copia puede nombrar otra (el
// launch.ini de un USB con el resto en el disco), y un USB tarda en aparecer.
class BootFs : public FileTxnFs {
public:
    DWORD left;
    BootFs() : left(8000u) {}
    virtual bool Mounted(const char* path) {
        for (;;) {
            if (Health_PathAllowed(path) && MountStorageDrive(path)) return true;
            if (left == 0u) return false;
            Sleep(200u);
            left -= 200u;
        }
    }
};

} // namespace

UpdateGuardResult UpdateGuard_Boot(const char* appsDir, const char* buildId, bool failedBoots) {
    char root[16];
    RollbackResult r = RB_OK;
    BootFs fs;
    int inis = 0;
    if (!Health_PathAllowed(appsDir) || !RootOf(appsDir, root)) return UG_NOTHING;
    char* mem = failedBoots ? static_cast<char*>(SysMem_Alloc(kSetKeepMem)) : NULL;
    const bool tried = Set_GuardBoot(fs, root, buildId, failedBoots, mem, r, inis);
    SysMem_Free(mem);
    if (!tried) return UG_NOTHING;
    if (inis != 0) {
        LogError("[ACTUALIZAR] El ini de plugins habia cambiado despues de instalar: %s",
                 (inis & SETI_SAVED) ? "el tuyo queda al lado como .bak y vuelve el de antes."
                 : (inis & SETI_POINTED) ? "se conserva; solo cambia la linea de AnyLink." : "se conserva.");
    }
    if (r == RB_OK) {
        LogError("[ACTUALIZAR] %s: restaurada la version anterior. Reinicia para usarla.",
                 failedBoots ? "La version nueva no llego a arrancar" : "Instalacion cortada a medias");
        return UG_RESTORED;
    }
    LogError("[ACTUALIZAR] No se pudo restaurar la version anterior (%d). Abre el Manager.", static_cast<int>(r));
    return UG_FAILED;
}

void UpdateGuard_Settings(const char* appsDir) {
    char root[16];
    FileTxnFs fs;
    const SettingsResult r = RootOf(appsDir, root) ? Set_ApplySettings(fs, appsDir, root) : SETS_NOTHING;
    if (r == SETS_DONE) LogInfo("[RESPALDO] Configuracion restaurada.");
    else if (r != SETS_NOTHING) LogError("[RESPALDO] No se pudo restaurar la configuracion (%d).", static_cast<int>(r));
}

void UpdateGuard_Stable(const char* appsDir, const char* buildId) {
    char root[16];
    FileTxnFs fs;
    if (Health_PathAllowed(appsDir) && RootOf(appsDir, root) && Set_GuardStable(fs, root, buildId)) {
        LogInfo("[ACTUALIZAR] La version nueva arranco bien: ya no se deshace sola.");
    }
}
