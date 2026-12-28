// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Arranque seguro. Cuenta los arranques seguidos que no llegaron a estar estables; tras
// kSafeBootLimit, el siguiente es minimo: sin ganchos ni drivers, solo registro, IPC y
// aviso. Un archivo de 36 bytes junto al log, dos escrituras por arranque sano.
// Si el archivo falta, esta danado o no se puede escribir, el arranque es normal.
// Sin XTL: lo prueba tests\host\test_safe_boot.cpp.

enum SafeBootPhase {
    SBP_UNKNOWN = 0,   // no quedo anotada
    SBP_SETTINGS,
    SBP_KERNEL,
    SBP_NETWORK,
    SBP_AMPJACK,
    SBP_USB,
    SBP_PADS,
    SBP_GUIDE,
    SBP_AUDIO,
    SBP_VOICE,
    SBP_FIRST_SECONDS,
    SBP_COUNT
};

enum SafeBootWhy {
    SBW_NORMAL = 0,
    SBW_FAILED_BOOTS,  // kSafeBootLimit arranques seguidos sin terminar
    SBW_FORCED         // safe_boot=2
};

// safe_boot de config.ini
enum { SAFE_BOOT_OFF = 0, SAFE_BOOT_AUTO = 1, SAFE_BOOT_FORCE = 2 };

// Con uno solo, apagar la consola con prisa ya contaria como fallo.
static const unsigned int kSafeBootLimit = 2u;

// dir vacio: sin unidad, arranque normal y no se cuenta. Otra compilacion empieza de cero.
void SafeBoot_Open(const char* dir, const char* buildId, int setting);
SafeBootWhy SafeBoot_Why();
SafeBootPhase SafeBoot_LastFailed();
const char* SafeBoot_PhaseName(int phase);   // para el log

void SafeBoot_Begin();                // cuenta este arranque como incompleto
void SafeBoot_Enter(int phase);       // al disco solo si el arranque anterior tambien fallo
void SafeBoot_Stable();               // en el normal, a cero; en el minimo, el siguiente se intenta normal
void SafeBoot_Undo();                 // apagado o cierre ordenado: no cuenta. Vale desde otro hilo
void SafeBoot_Crashed();              // excepcion capturada: cuenta, con su fase
void SafeBoot_Clear();                // el usuario pide volver al modo normal
unsigned long SafeBoot_Pack(int setting);   // ver AnyLink360_SafeBoot en anylink_ipc.h
