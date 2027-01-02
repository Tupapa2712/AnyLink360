// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include "../src/launch_ini_editor.h"
#include "install_logic.h"
#include "../src/common/dash_detect.h"
#include "../src/common/hack_detect.h"

enum AnyLinkInstallHackType {
    ANYLINK_HACK_RGH = 0,
    ANYLINK_HACK_ABADAVATAR = 1,
    ANYLINK_HACK_PEERPRESSURE = 2
};

enum AnyLinkInstallSource {
    ANYLINK_SRC_ONLINE = 0,
    ANYLINK_SRC_LOCAL = 1
};

enum AnyLinkInstallDrive {
    ANYLINK_DRIVE_HDD1 = 0,
    ANYLINK_DRIVE_USB0 = 1
};

enum AnyLinkInstallState {
    ANYLINK_INSTALL_IDLE = 0,
    ANYLINK_INSTALL_WORKING = 1,
    ANYLINK_INSTALL_DONE_REBOOT = 2,
    ANYLINK_INSTALL_ERROR = 3
};

struct AnyLinkInstallerOptions {
    int  lang;              // 0..8 (ML_EN..ML_DA)
    int  hackType;          // AnyLinkInstallHackType
    int  sourceMode;        // AnyLinkInstallSource
    int  driveMode;         // AnyLinkInstallDrive
    int  pluginSlot;        // 0 = Auto (first free), 1..5 = plugin1..plugin5
    unsigned int removeSlots; // slots que el usuario marco para quitar; bit 0 = plugin1
    bool enableUsbEth;      // Activar USB Ethernet en config.ini
    int  dash;              // DashKind; DASH_AUTO = el que se detecte
    bool hackManual;        // hackType no es lo detectado: se guarda en config.ini
    bool repair;            // Solo volver a dejar AnyLink en su slot (6.0 fase 7)
};

struct AnyLinkInstallerEnv {
    LaunchIniSlots slots;
    char           iniPath[260];
    int            detectedHack;
    bool           detectedHackConfident;
    HackResult     found;            // lo que se ve, sin contar lo elegido a mano
    int            totalConflicts;
    bool           oldAnyLinkFound;
    char           oldAnyLinkPath[260];
    bool           hddAvailable;
    bool           usbAvailable;
    bool           localRghFound;
    bool           localXeFound;
    bool           localPpFound;
    bool           localFwFound;
    int            pploaderLineCount;
    bool           usbIniHidesHdd;   // pploader: hay ini en el USB y tapa al del disco
};

enum AnyLinkStartupUpdState {
    ANYLINK_STARTUP_UPD_IDLE = 0,
    ANYLINK_STARTUP_UPD_CHECKING = 1,
    ANYLINK_STARTUP_UPD_AVAILABLE = 2,
    ANYLINK_STARTUP_UPD_UP_TO_DATE = 3,
    ANYLINK_STARTUP_UPD_OFFLINE = 4
};

struct AnyLinkStartupUpdateInfo {
    unsigned long state;
    bool          dismissed;
    bool          incomplete;          // no hay otra version: a la puesta le faltan archivos
    char          remoteVersionText[32];
    char          currentVersionText[32];
    char          remoteBuildText[32];
    char          currentBuildText[32];
};

struct AnyLinkInstallerSnapshot {
    unsigned long state;
    unsigned long progress; // 0..100
    int           chosenSlot;
    int           conflictsRemoved;
    char          pluginDest[260];
    char          iniDest[260];
    char          stepText[160];
    char          message[320];
};

void AnyLinkInstaller_Init();
bool AnyLinkInstaller_IsBusy();
void AnyLinkInstaller_GetSnapshot(AnyLinkInstallerSnapshot& out);

// Lee config.ini local para cargar idioma guardado aunque el plugin no este
// activo y decide si se debe abrir el asistente de configuracion inicial.
bool AnyLinkInstaller_CheckFirstRunNeeded(bool pluginActive, int* outSavedLang);

// Guarda idioma, marca setup_done=1 y (si usbEthEnabled >= 0) usb_eth_enabled
// directamente en config.ini preservando todas las demas claves.
bool AnyLinkInstaller_SaveConfigPrefs(int lang, bool setupDone, int usbEthEnabled, const char* driveRoot);

// Guarda solo el idioma en el config.ini en uso (plugin ausente o que no responde).
bool AnyLinkInstaller_SaveLanguage(int lang);

// Tipo de consola: el elegido a mano en config.ini (hack_type) o el detectado. Con false en
// outHighConfidence las senales no bastan o se contradicen y hay que preguntar.
int AnyLinkInstaller_DetectHack(unsigned long activePluginVariant, bool* outHighConfidence);

// Por que el plugin no esta activo (6.0 fase 7).
struct AnyLinkPluginDiag {
    int  state;          // PluginState
    int  hack;           // AnyLinkInstallHackType
    bool hackConfident;
    char ini[64];        // ini efectivo
    char value[192];     // ruta que lista para AnyLink
    int  slot;           // 0 = no listado
};
void AnyLinkInstaller_DiagnosePlugin(bool ipcOk, unsigned long activeVariant, AnyLinkPluginDiag& out);

// Ajustes de si/no de config.ini cuando no hay plugin que los escriba.
int  AnyLinkInstaller_ReadNumber(const char* key, int defaultValue);
bool AnyLinkInstaller_WriteNumber(const char* key, int value);
// Texto; "" si la clave no esta.
bool AnyLinkInstaller_ReadText(const char* key, char* out, size_t cap);
// Da letra a todas las unidades que puede tener la consola.
void AnyLinkInstaller_MountDrives();
bool AnyLinkInstaller_WriteText(const char* key, const char* value);
bool AnyLinkInstaller_ReadSetting(const char* key, bool defaultValue);
bool AnyLinkInstaller_WriteSetting(const char* key, bool value);

// Escanea unidades disponibles, slots actuales en launch.ini/pploader.ini,
// conflictos (incl. Blue360), versiones anteriores de AnyLink y archivos locales.
void AnyLinkInstaller_ScanEnvironment(int hackType, int driveMode, unsigned long activePluginVariant, AnyLinkInstallerEnv& out);

// Comprobacion ligera y opcional de actualizacion en GitHub al iniciar.
// No hace nada con manager_update_check=0 en config.ini.
void AnyLinkInstaller_StartStartupUpdateCheck(const char* pluginPath, unsigned long pluginVariant);
void AnyLinkInstaller_GetStartupUpdate(AnyLinkStartupUpdateInfo& out);
void AnyLinkInstaller_DismissStartupUpdate();

// Vacia los slots elegidos (bit 0 = plugin1) del launch.ini o pploader.ini actual, con
// copia .bak y sin tocar nada mas.
bool AnyLinkInstaller_ClearSlots(int hackType, int driveMode, unsigned int slotMask,
                                         int* outRemoved, char* outIniPath, size_t iniCap);

// "Plugins de la consola" (plugin_screen.h): los inis que hay y lo que lista el numero 'at'.
struct PluginView;
struct PluginSource;
struct PluginEntry;
void AnyLinkInstaller_LoadPlugins(unsigned long activeVariant, PluginView& v, int at);
// Desactiva o reactiva esa entrada. Devuelve un PluginSlotsResult.
int  AnyLinkInstaller_ChangePlugin(const PluginSource& ini, const PluginEntry& what, int* slot);

// Inicia la instalacion completa en un hilo en segundo plano.
bool AnyLinkInstaller_Start(const AnyLinkInstallerOptions& opts);

// Reinicio limpio de la consola tras completar la instalacion.
void AnyLinkInstaller_RebootConsole();

// La instalacion cambia este mismo Manager: ruta de la copia que hay que abrir para acabarla.
bool AnyLinkInstaller_TakeLaunch(char* out, size_t cap);
