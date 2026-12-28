// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// AIC8800D80 en modo ROM (A69C:8D80): lo reclama, le carga el firmware y lo
// deja reaparecer como Bluetooth + Wi-Fi (Wi-Fi W2). No depende de wifi=: sin
// este paso el adaptador no ofrece ni Bluetooth.
//
// Procedencia: codigo propio; identidades USB y uso de endpoints segun
// aic_load_fw de https://github.com/radxa-pkg/aic8800 (AICSemi / Radxa).
// Licencia sin aclarar, ver docs/LICENCIAS_v6.md. Solo con ANYLINK_WIFI_AIC=1.
#if ANYLINK_WIFI_AIC

#include "aic_fw_loader.h"
#include "../../firmware_store.h"

// --- Parte pura -------------------------------------------------------------
struct AicEndpoints {
    u8  configValue;
    u8  inAddr;
    u8  outAddr;
    u16 inMaxPkt;
    u16 outMaxPkt;
};
bool Aic_IsBootRom(u16 vid, u16 pid);
// modeSwitch: usb_modeswitch de config.ini (0 tambien apaga esta carga).
bool Aic_ShouldClaim(int modeSwitch, u16 vid, u16 pid, u8 ifClass, u8 altSetting, u8 numEndpoints);
bool Aic_FindEndpoints(const u8* cfg, u32 len, u8 ifNum, AicEndpoints* out);

// Tras `tries` intentos fallidos: ms de espera antes de otro, o 0 si no toca. Solo por
// fallos USB y mientras no se haya escrito nada en el chip.
static const int AIC_MAX_USB_TRIES = 3;
u32  Aic_RetryDelayMs(AicResult r, bool touched, int tries);

enum AicBootState {
    AIC_BOOT_IDLE = 0,
    AIC_BOOT_LOADING,
    AIC_BOOT_MISSING,
    AIC_BOOT_CORRUPT,
    AIC_BOOT_FAILED,
    AIC_BOOT_STARTED    // firmware arrancado; se espera al adaptador Bluetooth
};
struct AicBootStatus {
    u32  seq;           // cambia con cada estado nuevo
    u32  sinceMs;
    u8   state;         // AicBootState
    u16  vid;
    u16  pid;
    char file[48];
    char reason[96];
};
// Texto de estado del adaptador. El Manager reconoce el prefijo
// (manager/bt_status_label.h).
void Aic_FormatStatus(const AicBootStatus& st, char* out, size_t cap);

// --- Carpeta de firmware (src/bt_chipset_aic.cpp) ---------------------------
struct AicFolder {
    char   dir[260];
    FwFile file;
};
static const int AIC_FOLDER_COMPLETE = 4; // tabla, adid, parche y firmware principal
// Elige la carpeta con mas archivos de los que pide ese chip (la primera si empatan).
// Devuelve cuantos de los cuatro basicos hay; con 0 no se ha elegido ninguna.
int  AicFw_PickFolder(const char* const* dirs, int count, u32 chipWord, AicFolder* out);
void AicFw_BindFiles(AicFolder* folder, AicFiles* out);
extern const char* const kAicFwDirs[];
extern const int kAicFwDirCount;
// Apunta que este arranque cargo el firmware (lo lee el modulo de chipset).
void BtAic_NoteLoaded(const char* mainFile);

// --- Modulo de consola ------------------------------------------------------
bool AicBoot_Initialize();
void AicBoot_Shutdown();
// MatchDevice / AddDevice / RemoveDevice de USBD (DISPATCH_LEVEL).
bool AicBoot_MatchInterface(const u8* ifDesc, u16 vid, u16 pid);
bool AicBoot_TryAddDevice(void* device, u16 vid, u16 pid);
bool AicBoot_IsDevice(void* device);
void AicBoot_RemoveDevice(void* device);
// Bucle principal: solo crea el hilo de carga cuando hay algo que cargar.
void AicBoot_TickPassive();
void AicBoot_GetStatus(AicBootStatus* out);
u32  AicBoot_ChipWord();    // AIC_CHIP_UNKNOWN si la ROM aun no ha contestado
// Vuelve a buscar los archivos (boton del Manager). Sin efecto si no faltaban.
void AicBoot_RequestRetry();

#endif // ANYLINK_WIFI_AIC
