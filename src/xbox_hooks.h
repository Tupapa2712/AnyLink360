#pragma once

#ifdef _XBOX
#include <xtl.h>
#include <ppcintrinsics.h>
#endif

#include "bt_chipset_db.h"

// Registro de un hook XEX2 (IAT data slot y/o thunk PowerPC de 16 bytes) reversible y encadenable.
// Siempre preserva el puntero previo/original (compatible con Stealth Servers).
struct IatHookRecord {
    u32* iatSlot;               // Slot IAT en memoria de datos (si existe)
    u32  originalIatValue;      // Valor original del slot IAT
    bool hasIatSlot;

    u32* thunkAddress;          // Dirección del thunk PowerPC de 16 bytes en .text (si existe)
    u32  originalThunkBytes[4]; // 4 opcodes PowerPC originales para SafeShutdown()
    bool hasThunkPatch;

    u32  originalTarget;        // Dirección original/previa de la función importada
    u32  detourTarget;          // Dirección de nuestra función detour
    u32  ordinal;               // Ordinal del export enganchado
    bool active;
};

// Registro de un hook trampoline PowerPC reversible y encadenable en sección .text ejecutable.
struct TrampolineHookRecord {
    u32* targetAddress;    // Dirección de la función enganchada
    u32* execStubAddress;  // Puntero a stub ejecutable en sección .text (mín. 24 words = 96 bytes)
    u32  originalBytes[4]; // 4 instrucciones PowerPC originales (16 bytes) para SafeShutdown()
    bool active;
};

// Utilidades de memoria y caché PowerPC (Capa 2 Fail-Safe)
bool IsMemoryAddressValid(const void* address);
void* ResolveModuleExport(const char* moduleName, u32 ordinal);

// UsbdSecPatch en tiempo de ejecucion:
// - Si UsbdIsDeviceAuthenticated YA devuelve TRUE (XeUnshackle/FreeMyXe),
//   no se toca: nos apoyamos en el parche existente.
// - Si no, se aplica aqui (RGH/JTAG sin parche en NAND).
// Devuelve true si el parche queda activo.
bool UsbdSec_EnsurePatch();
void UsbdSec_RestorePatch();

// XInputCapsPatch (dispew): parches RAM-only del relleno de capabilities XInput
// de clase 2 para que mandos de terceros reporten GAMEPAD en vez de Unknown.
// Solo build 17559, con verificacion de opcode original antes de escribir.
bool XInputCaps_EnsurePatch();
void XInputCaps_RestorePatch();

void FlushPowerPCCache(void* address, u32 size);

// Verifica firma/opcodes esperados antes de parchear (si mask != 0, valida (word & mask) == expected).
bool VerifyOpcodeSignature(const u32* address, u32 expectedOpcode, u32 opcodeMask);

// Registra diagnóstico de la tabla de importaciones XEX2 de un módulo cargado (ej. "hud.xex" -> "xam.xex").
void LogXex2ModuleImports(
    const char* targetModuleName,
    const char* importedModuleName,
    const u32* probeOrdinals,
    u32 probeCount
);

// Parchea de forma reversible las importaciones XEX2 (IAT slot y/o thunks lis/addi/ori/lwz)
// de targetModuleName hacia importedModuleName@importOrdinal, preservando el puntero previo.
bool InstallChainedIatHook(
    const char* targetModuleName,
    const char* importedModuleName,
    u32 importOrdinal,
    void* detourFunction,
    IatHookRecord& outRecord
);

// Restaura el slot IAT y/o los 4 opcodes originales del thunk y limpia la caché PowerPC.
void RestoreChainedIatHook(IatHookRecord& record);

// Detecta si en la dirección ya existe un salto de otro plugin/Stealth Server:
// thunk absoluto de 16 bytes o rama b/bl de 4 bytes. Encadenar un salto de
// 16 bytes sobre un hook ajeno de 4 bytes rompe el trampolín del otro plugin
// (su retorno a target+4 cae dentro de nuestro thunk), causando cuelgues.
// Devuelve true también si no se puede validar la dirección (fail-closed).
bool HasForeignHookAt(const void* targetAddress);

// Instala un hook trampoline PowerPC reversible usando un stub ejecutable en .text (mín. 24 words),
// relocalizando instrucciones bl/b en los primeros 4 opcodes y encadenando detours previos.
bool InstallChainedTrampoline(
    void* targetAddress,
    void* detourFunction,
    void* execStubBuffer,
    u32 execStubWordCapacity,
    TrampolineHookRecord& outRecord
);

// Restaura los 16 bytes originales del trampoline y sincroniza caché PowerPC.
void RestoreChainedTrampoline(TrampolineHookRecord& record);
