// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bt_chipset_db.h"
#include "cloud_exit_policy.h"
#include "gip_guitar_policy.h"

static const int kMaxSavedBtDevices = 16;

// Tipo de dispositivo Bluetooth. Cada categoria tiene su propio flujo:
// audio -> A2DP/HFP; gamepad/teclado/raton -> HIDP (Fase 2). Nunca se mezclan.
enum BtDeviceKind {
    BT_KIND_UNKNOWN  = 0,
    BT_KIND_AUDIO    = 1,
    BT_KIND_GAMEPAD  = 2,
    BT_KIND_KEYBOARD = 3,
    BT_KIND_MOUSE    = 4
};

u8 ClassifyBtDeviceKind(u32 classOfDevice);
const char* BtDeviceKindName(u8 kind);

struct SavedBtDevice {
    char macStr[18];
    char name[64];
    u32 classOfDevice;
    u8  kind;           // BtDeviceKind
    bool hasLinkKey;
    u8 linkKey[16];
    u32 lastUsed;       // segundos desde 1970; 0 = no se sabe
};

struct AnyLinkConfig {
    u8 audioVolume;
    bool audioMuted;
    u8 micVolume;
    bool micEnabled;
    bool micMuted;
    u8 audioProfileMode; // 0 = A2DP Estereo (48 kHz Juego), 1 = HFP/SCO Voz + Mic (8 kHz Chat)
    u8 audioOutputMode;  // 0 = Auto/Both, 1 = Solo BT, 2 = Solo USB, 3 = Off
    // Calidad de audio BT: 0 = ruta validada (SBC joint, bp38, buffers
    // holgados), 1 = HQ experimental (bitpool dinamico 45/53).
    u8 audioQuality;
    // 0 = prioridad calidad (buffers ~32-43 ms), 1 = baja latencia (~21 ms).
    u8 audioLowLatency;
    u8 usbVolume;
    bool usbMuted;
    bool usbAudioEnabled;
    u8 usbChannelMode; // 0 Auto, 1 Stereo, 2 3.1, 3 4.1, 4 5.1, 5 7.1
    bool autoReconnect;
    // Guard de arranque: retiene HCI/reconexion Bluetooth hasta pasar el logo
    // de Xbox y asentar el sistema. Evita cuelgues si los auriculares ya estan
    // encendidos antes de arrancar la consola.
    bool btBootGuard;
    u8   btBootGuardSec;   // segundos de espera desde la carga del plugin (8..60)
    // USB Ethernet interno (Fase E2, solo kernel 17559; apagado por defecto).
    bool usbEthEnabled;
    // Override de timeout por comando HCI (0 = automatico por opcode/quirk; 100..10000 ms).
    u16  btHciCmdTimeoutMs;
    // Audio Bluetooth (A2DP). OFF por defecto en ABadAvatar/XeUnshackle (el
    // audio BT sobrecarga la memoria y crashea); el usuario puede activarlo con
    // bt_audio_enabled=1 para probar en esa variante.
    bool btAudioEnabled;
    // Audio por el jack de 3.5 mm de mandos DualShock 4 / DualSense por USB
    // (experimental, protocolo propietario HID). OFF por defecto; activar con
    // ds4_audio_enabled=1 y probar (emite un tono de 440 Hz como prueba).
    bool ds4AudioEnabled;
    // Fallback avanzado de arranque en frio: reset de puertos OHCI con un
    // dispositivo conectado pero deshabilitado. Desactivado por seguridad
    // para no tocar Wi-Fi/almacenamiento/otros USB.
    bool btOhciRescan;
    // Ultimo puerto OHCI donde se vio el dongle BT (0xFF = desconocido).
    // En arranque en frio se resetea SOLO ese puerto, nunca Wi-Fi/almacenamiento.
    u8 btLastCtrl;
    u8 btLastPort;
    // BLE/HOGP (Xbox One S / Series X|S). Activo por defecto; se puede
    // desactivar con bt_ble_enabled=0 si el dongle no soporta LE.
    bool btBleEnabled;
    // Keep-alive de mandos BLE quietos (ble_keepalive, 1 por defecto).
    bool bleKeepalive;
    // Worker BT despertado por evento en vez de Sleep (bt_worker_event, 0 por
    // defecto; solo config.ini, experimental).
    bool btWorkerEvent;
    bool a2dpAdaptiveBitpool;   // a2dp_adaptive_bitpool: baja la calidad si el adaptador no da abasto (0)
    // Init USB minima para 057E:2009 (hid_switch_minimal_init, 0 por defecto;
    // solo config.ini). Ver SwitchProMinimalInit (#55).
    bool hidSwitchMinimalInit;
    bool usbdCfgLenPatch;   // usbd_cfglen_patch: dongles que fallan al conectarse (#53), 0; solo config.ini
    // Wi-Fi USB (wifi, 0 por defecto). Arranca el hilo del Wi-Fi (wifi_thread);
    // se consulta por IPC (ordinal 87).
    bool wifiEnabled;
    bool usbTether;         // usb_tether: Internet del movil por USB (0 por defecto)
    // Pais del Wi-Fi (wifi_country): dos letras ISO, o vacio ("auto", por
    // defecto) para usar la region de la consola. Ver wifi/wifi_regdom.h.
    char wifiCountry[3];
    // Con cable y Wi-Fi a la vez, quien gana (net_prefer): 0 enet (por defecto),
    // 1 wifi. Solo cuenta con wifi=1. Ver wifi/net_prefer.h.
    u8 netPrefer;
    // Diagnostico (diag_net_loopback, 0 por defecto; solo config.ini y con wifi=1):
    // cambia el Wi-Fi por una red simulada. La consola se queda sin red real.
    bool netLoopback;
    // Cambio de modo de adaptadores Wi-Fi que arrancan como unidad USB
    // (usb_modeswitch, solo config.ini, no depende de wifi): 0 apagado, 1 los
    // de la tabla (por defecto), 2 ademas 1111:1111 con producto "88M80".
    // Con 0 tampoco se carga el firmware del AIC8800D80 (ANYLINK_WIFI_AIC).
    u8 usbModeSwitch;
    // Arranque seguro (safe_boot): 0 apagado, 1 automatico (por defecto), 2 siempre
    // minimo. Ver safe_boot.h.
    u8 safeBoot;
    // Controles y perifericos
    bool hidEnabled;       // capturar mandos HID USB
    bool hidGeneric;       // aceptar HID desconocido (experimental)
    bool hidKeyboardMouse; // reclamar teclado/raton HID (avanzado)
    bool hidInject;        // inyectar mando virtual XInput
    // Compatibilidad con Stealth Servers: no encadenar sobre hooks ajenos
    // (Proto, etc.). Desactivarlo solo para diagnostico avanzado.
    bool xinputSafeHooks;
    // En BadUpdate/XeUnshackle el trampolin de kernel XInputdReadState puede
    // congelar la consola. Con esto en false se usa solo la ruta XAM
    // (XamInputGetState), manteniendo audio y mandos.
    bool xinputKernelHooks;
    // Modo seguro para ABadAvatar/XeUnshackle: no instala trampolines de
    // kernel (XInput/Guide/Overlay) ni captura MEC. Deja USB/BT/HID y el
    // microfono, pero desactiva el enrutado de audio del juego.
    bool safeMode;
    // Modo cloud gaming (GodStix/NexusPlay): no inicializa AmpJack en este
    // arranque; requiere reinicio para aplicar y para volver al modo normal.
    // cloud_gaming_mode: 0 apagado, 1 siempre, 2 solo el proximo arranque (vuelve a 0 al
    // estabilizarse). cloudOnce marca el 2.
    bool cloudGamingMode;
    bool cloudOnce;
    u8   cloudTest;        // cloud_test: CloudTest de boot_profile.h
    // Arreglos candidatos para la salida de Cloud (cloud_exit_fix_*), apagados.
    CloudExitFixConfig cloudExit;
    bool guideQuickPanel;  // mini-panel rapido en el menu Guia (guide_quick_panel)
    u8 language;           // 0 EN, 1 ES, 2 PT, 3 FR, 4 RU, 5 PL, 6 DE, 7 ZH
    u8 uiTheme;            // 0 verde, 1 azul, 2 rojo, 3 naranja, 4 morado
    // Interfaz del Manager: modo simple por defecto; el avanzado muestra
    // diagnostico y opciones tecnicas.
    bool managerAdvanced;
    // Buscar actualizaciones al abrir el Manager (manager_update_check, 1 por
    // defecto; solo config.ini). Lo usa el Manager: el plugin solo lo conserva.
    bool managerUpdateCheck;
    // Perfiles por juego (profiles, 1 por defecto) y su aviso en pantalla (profile_notice, 0).
    bool profiles;
    bool profileNotice;
    // Cerrar Bluetooth, Ethernet y Wi-Fi antes de reiniciar desde el Manager (reboot_close, 1).
    bool rebootClose;
    // Vibracion: 0..100 % aplicado a los motores de todos los mandos (0 = silencio).
    u8 vibrationScale;
    // Gatillos de impulso (Xbox One/Series por GIP): true = activados.
    bool impulseTriggers;
    // Guitarras Rock Band 4 por GIP: guitar_pickup, guitar_subtype,
    // guitar_tilt_on y guitar_tilt_off.
    GuitarConfig guitar;
    // Diagnostico verboso ([RAZER-DIAG], [FLYDIGI-DIAG], [WLS-DIAG], [TITLE-BEFORE/AFTER]).
    // Apagado por defecto (0) para no llenar el log; activar con diag_verbose=1 en config.ini.
    bool diagVerbose;
    // Freno por memoria baja, en KB de margen (mem_guard_kb; 0 = apagado). Ver mem_guard.h.
    u16 memGuardKb;
    char lastDeviceAddress[18]; // "AA:BB:CC:DD:EE:FF"
    int savedDeviceCount;
    SavedBtDevice savedDevices[kMaxSavedBtDevices];
};

// La hora de uso guardada solo merece otra escritura si se quedo vieja (una hora).
inline bool RecentTime_WorthSaving(u32 saved, u32 now) {
    return now != 0u && (now < saved || now - saved >= 3600u);
}
bool ParseBtMacString(const char* macStr, u8 outBdAddr[6]);

// Detecta y monta dinámicamente (solo si no existe el enlace simbólico) la unidad de almacenamiento:
// Orden: unidad de carga del plugin -> Hdd: -> Usb0: -> Usb1: -> IntMu:
// CERO escrituras en \Device\Flash (NAND). Crea <Unidad>:\Apps\AnyLink 360 solo si no existe.
bool ResolveAppsConfigDir(void* pluginModuleHandle, char* outDir, int outDirSize);
// Da letra a la unidad de esa ruta ("Usb0:\\..."). false si no es conocida o no esta puesta.
bool MountStorageDrive(const char* path);
// Ruta completa del XEX que cargo el plugin (ANSI, sin normalizar). La usa el
// IPC de actualizacion para que el Manager sepa que archivo reemplazar.
bool ExtractPluginLoadPath(void* pluginModuleHandle, char* outPath, int outPathSize);

// Helpers de protección anti-bootloop (Capa 4 Fail-Safe: boot.lock)
bool BootLockExists(const char* appsDir);
void RemoveBootLock(const char* appsDir);

bool LoadAnyLinkConfig(const char* appsDir, AnyLinkConfig& outConfig);
bool SaveAnyLinkConfig(const char* appsDir, const AnyLinkConfig& config);
void ResetDefaultConfig(AnyLinkConfig& outConfig);

// Accesos en caliente (hilo pasivo) a los ajustes de vibracion/impulso, usados por
// Xv_Tick() y por el motor de rumble de AmpJack.
void Config_SetVibrationScale(u8 percent);
u8   Config_GetVibrationScale();
void Config_SetImpulseTriggers(bool enabled);
bool Config_GetImpulseTriggers();
// Ajustes de guitarra GIP; Get devuelve Guitar_Pack().
void Config_SetGuitar(const GuitarConfig& guitar);
u32  Config_GetGuitar();
void Config_SetCloudGamingMode(bool enabled);
bool Config_GetCloudGamingMode();
// Control en caliente de volumen/mute del microfono (BT y USB). Devuelve 0..100.
void Config_SetMicControl(u8 volumePercent, bool enabled, bool muted);
u8   Config_GetMicGainPercent();
// Flag de diagnostico verboso (diag_verbose=1 en config.ini; por defecto 0).
void Config_SetBleKeepalive(bool enabled);
bool Config_GetBleKeepalive();
void Config_SetBtWorkerEvent(bool enabled);
bool Config_GetBtWorkerEvent();
void Config_SetSwitchMinimalInit(bool enabled);
bool Config_GetSwitchMinimalInit();
void Config_SetDiagVerbose(bool enabled);
void Config_SetA2dpAdaptiveBitpool(bool enabled);
bool Config_GetA2dpAdaptiveBitpool();
bool Config_GetDiagVerbose();
#ifdef __cplusplus
extern "C" int AnyLink_IsDiagVerbose(void);
#else
int AnyLink_IsDiagVerbose(void);
#endif
