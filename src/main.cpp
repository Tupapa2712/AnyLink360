// SPDX-License-Identifier: GPL-3.0-or-later
#include "anylink_time.h"

#if defined(_XBOX)
#include <xtl.h>
#else
#include <stdint.h>
#endif

#include <stdio.h>
#include <string.h>
#include "anylink_ipc.h"
#include "build_id.h"
#include "logger.h"
#include "lang.h"
#include "utf8_wide.h"
#include "remap.h"
#include "periph.h"
#include "pad_map.h"
#include "title_profile.h"
#include "pad_modes.h"
#include "anylink_emu_api.h"
#include "usb_bt_driver.h"
#include "config_store.h"
#include "config_save_policy.h"
#include "bt_audio_reconnect_policy.h"
#include "boot_profile.h"
#include "cloud_compat_policy.h"
#include "compat.h"
#include "audio_capture.h"
#include "audio_pipeline.h"
#include "bt_hid.h"
#include "ble_hogp.h"
#include "device_report.h"
#include "diag_policy.h"
#include "bt_stack.h"
#include "usb_audio.h"
#include "wifi/usb_combo_owner.h"
#include "wifi/usb_modeswitch.h"
#include "wifi/wifi_link.h"
#include "wifi/wifi_regdom.h"
#include "wifi/wifi_store.h"
#include "wifi/wifi_thread.h"
#include "wifi/wifi_usb_port.h"
#include "wifi/usb_tether.h"
#include "new_device.h"
#include "nic_arbiter.h"
#if ANYLINK_WIFI_AIC
#include "wifi/aic8800/aic_usb_boot.h"
#include "wifi/aic8800/aic_wifi_usb.h"
#endif
#include "usb_hid.h"
#include "xinput_virtual.h"
#include "kbm_map.h"
#include "mousehook/mousehook_directaim.h"
#include "mousehook/mousehook_status.h"
#include "guide_panel.h"
#include "health.h"
#include "sys_mem.h"
#include "lockfree_port.h"
#include "safe_boot.h"
#include "update_guard.h"
#include "dev_restart.h"
#include "bt_boot_guard.h"
#include "xbox_hooks.h"
#include "title_gate.h"
#include "ampjack_bridge.h"
#include "voice_sync.h"
#include "usb_enet.h"
#include "usb_enet_hooks.h"
#include "clock_sync.h"

#ifdef _XBOX
typedef LONG NTSTATUS;
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)

typedef struct _ANSI_STRING_NT {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_NT, *PANSI_STRING_NT;

typedef struct _OBJECT_ATTRIBUTES_NT {
    HANDLE RootDirectory;
    PANSI_STRING_NT ObjectName;
    ULONG Attributes;
} OBJECT_ATTRIBUTES_NT, *POBJECT_ATTRIBUTES_NT;

typedef struct _IO_STATUS_BLOCK_NT {
    union {
        NTSTATUS Status;
        PVOID Pointer;
    };
    ULONG_PTR Information;
} IO_STATUS_BLOCK_NT, *PIO_STATUS_BLOCK_NT;

typedef DWORD (*XamInputGetState_t)(DWORD dwUserIndex, DWORD dwFlags, XINPUT_STATE* pState);

extern "C" {
    VOID __cdecl XapiThreadStartup(VOID (__cdecl *StartRoutine)(VOID*), VOID* StartContext);

    DWORD __stdcall ExCreateThread(
        PHANDLE pHandle,
        DWORD dwStackSize,
        LPDWORD lpThreadId,
        PVOID apiThreadStartup,
        LPTHREAD_START_ROUTINE lpStartAddress,
        LPVOID lpParameter,
        DWORD dwCreationFlagsMod
    );

    NTSTATUS __stdcall NtCreateFile(
        PHANDLE FileHandle,
        ACCESS_MASK DesiredAccess,
        POBJECT_ATTRIBUTES_NT ObjectAttributes,
        PIO_STATUS_BLOCK_NT IoStatusBlock,
        PLARGE_INTEGER AllocationSize,
        ULONG FileAttributes,
        ULONG ShareAccess,
        ULONG CreateDisposition,
        ULONG CreateOptions
    );
    NTSTATUS __stdcall NtWriteFile(
        HANDLE FileHandle,
        HANDLE Event,
        PVOID ApcRoutine,
        PVOID ApcContext,
        PIO_STATUS_BLOCK_NT IoStatusBlock,
        PVOID Buffer,
        ULONG Length,
        PLARGE_INTEGER ByteOffset
    );
    NTSTATUS __stdcall NtClose(HANDLE Handle);
}

// PRUEBA DE VIDA INMEDIATA (LÃ­nea 1 de MainThread):
// Usa directamente NtCreateFile + NtWriteFile + NtClose de xboxkrnl.exe SIN CRT ni ObCreateSymbolicLink.
static bool WriteAliveProofOnDevice(const char* deviceRoot) {
    if (!deviceRoot || !deviceRoot[0]) return false;
    char pathBuf[160];
    _snprintf(pathBuf, sizeof(pathBuf) - 1, "%s\\AnyLink360_alive.txt", deviceRoot);
    pathBuf[sizeof(pathBuf) - 1] = '\0';
    __try {
        ANSI_STRING_NT objName;
        objName.Length = static_cast<USHORT>(strlen(pathBuf));
        objName.MaximumLength = static_cast<USHORT>(objName.Length + 1);
        objName.Buffer = pathBuf;

        OBJECT_ATTRIBUTES_NT objAttr;
        objAttr.RootDirectory = NULL;
        objAttr.ObjectName = &objName;
        objAttr.Attributes = 0x40; // OBJ_CASE_INSENSITIVE

        IO_STATUS_BLOCK_NT ioStatus;
        memset(&ioStatus, 0, sizeof(ioStatus));

        HANDLE hFile = NULL;
        // FILE_OVERWRITE_IF = 5, FILE_SYNCHRONOUS_IO_NONALERT = 0x20
        NTSTATUS st = NtCreateFile(
            &hFile,
            GENERIC_WRITE | SYNCHRONIZE,
            &objAttr,
            &ioStatus,
            NULL,
            FILE_ATTRIBUTE_NORMAL,
            FILE_SHARE_READ,
            5,
            0x20
        );
        if (st == STATUS_SUCCESS && hFile != NULL) {
            const char msg[] = "MainThread iniciado\r\n";
            LARGE_INTEGER offset;
            offset.QuadPart = 0;
            NtWriteFile(
                hFile,
                NULL,
                NULL,
                NULL,
                &ioStatus,
                const_cast<char*>(msg),
                static_cast<ULONG>(sizeof(msg) - 1),
                &offset
            );
            NtClose(hFile);
            return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        // Nunca propagar una excepciÃ³n desde la prueba de vida
    }
    return false;
}

// true si el plugin se cargo desde la memoria interna de la consola.
static bool WriteAliveProofRaw(void* pluginModuleHandle) {
    const char* activeRoot = NULL;
    char loadPath[260];
    if (ExtractPluginLoadPath(pluginModuleHandle, loadPath, sizeof(loadPath))) {
        if (strstr(loadPath, "Mass3")) activeRoot = "\\Device\\Mass3";
        else if (strstr(loadPath, "Mass2")) activeRoot = "\\Device\\Mass2";
        else if (strstr(loadPath, "Mass1")) activeRoot = "\\Device\\Mass1";
        else if (strstr(loadPath, "Mass0")) activeRoot = "\\Device\\Mass0";
        else if (strstr(loadPath, "Harddisk0")) activeRoot = "\\Device\\Harddisk0\\Partition1";
        else if (strstr(loadPath, "BuiltInMuMmc")) activeRoot = "\\Device\\BuiltInMuMmcStorage";
        else if (strstr(loadPath, "BuiltInMuSfc")) activeRoot = "\\Device\\BuiltInMuSfc";
    }
    static const char* const kRoots[] = {
        "\\Device\\Harddisk0\\Partition1",
        "\\Device\\Mass0",
        "\\Device\\Mass1",
        "\\Device\\Mass2",
        "\\Device\\Mass3"
    };
    const bool internalMemory = activeRoot != NULL && strstr(activeRoot, "BuiltInMu") != NULL;
    if (activeRoot && WriteAliveProofOnDevice(activeRoot)) return internalMemory;
    for (unsigned int i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); ++i) {
        if (activeRoot && strcmp(activeRoot, kRoots[i]) == 0) continue;
        if (WriteAliveProofOnDevice(kRoots[i])) break;
    }
    return internalMemory;
}
#endif

static void ServiceNetClose();

namespace {

volatile bool   g_running = true;
volatile LONG   g_shuttingDown = 0;
volatile LONG   g_ipcReady = 0;
volatile LONG   g_saveConfigRequested = 0;
volatile LONG   g_cfgSaveLastChangeMs = 0;
volatile LONG   g_saveRemapRequested = 0;
volatile LONG   g_manualAudioDisconnect = 0;
volatile LONG   g_autoConnectReset = 0;
volatile LONG   g_mecResumeAtTick = 0;
volatile LONG   g_safeBootClear = 0;
volatile LONG   g_mainDone = 0;
static u8       g_uiTheme = 0;
char            g_appsDir[260] = "";
HANDLE          g_pluginModule = NULL;

#if defined(ANYLINK_PEERPRESSURE) && ANYLINK_PEERPRESSURE
static const unsigned long kBuildVariantId = ANYLINK_BUILD_VARIANT_PEERPRESSURE;
static const char kBuildVariantMarker[] = "ANYLINK_BUILD_VARIANT=PEERPRESSURE";
static const char kBuildVariantName[] = "PeerPressure/pploader";
#elif defined(ANYLINK_INCLUDE_USBDSEC) && ANYLINK_INCLUDE_USBDSEC
static const unsigned long kBuildVariantId = ANYLINK_BUILD_VARIANT_RGH;
static const char kBuildVariantMarker[] = "ANYLINK_BUILD_VARIANT=RGH";
static const char kBuildVariantName[] = "RGH/JTAG";
#else
static const unsigned long kBuildVariantId = ANYLINK_BUILD_VARIANT_XE;
static const char kBuildVariantMarker[] = "ANYLINK_BUILD_VARIANT=XEUNSHACKLE";
static const char kBuildVariantName[] = "XeUnshackle/ABadAvatar";
#endif
static const char kReleaseMarker[] = "ANYLINK_RELEASE_VERSION=" ANYLINK_RELEASE_VERSION_TEXT;
static const char kBuildIdMarker[] = "ANYLINK_BUILD_ID=" ANYLINK_BUILD_ID;

UsbBtDriver*            g_btDriverPtr     = NULL;
AudioCapture*           g_audioCapturePtr = NULL;
LowLatencyAudioPipeline* g_pipelinePtr    = NULL;

CRITICAL_SECTION g_cfgLock;
bool             g_cfgLockInit = false;
AnyLinkConfig    g_cfg;

// Emulacion por titulo (exceptions.ini / seen_titles.txt).
CRITICAL_SECTION g_titleLock;
bool             g_titleLockInit = false;
volatile LONG    g_currentTitleId = 0;
typedef unsigned int (*XamGetCurrentTitleId_t)();
XamGetCurrentTitleId_t g_pfnGetTitleId = NULL;

// Instancias estaticas (nunca en pila de RunAnyLinkMain) para que SafeShutdown()
// y llamadas IPC no referencien memoria de pila liberada tras una excepcion SEH.
static AudioCapture s_audioCapture;
static UsbBtDriver  s_btDriver;
static volatile LONG g_safeModeActive = 0;
static volatile LONG g_cloudGamingModeActive = 0;
static BootProfile g_boot = BootProfile_Make(false, false, 0u);   // lo que se inicio en este arranque
static u8 g_bootCloudTest = 0;
static CloudSession g_cloudSession = { false, { 0u, 0u }, 0u, CLOUD_WHY_NONE };    // hilo principal
static bool g_cloudCompatLatch = false;
static CloudPause g_cloudPause = { CLOUD_RUN, 0u };

// ---- Arreglos candidatos de salida de Cloud (cloud_exit_fix_*) -------------
// NO verificados en consola. Todos apagados = comportamiento sin cambios.
static CloudExitFixConfig g_cloudExit = CloudExitFix_Defaults();
static volatile LONG g_cloudLatchActive = 0;
static volatile LONG g_cloudExitEarlyRan = 0;
static volatile LONG g_cloudExitDirty = 0;      // el Manager cambio cloud_exit_*
static volatile LONG g_cloudPauseState = CLOUD_RUN;

typedef struct _CLOUD_EXIT_TITLE_REG {
    void*      NotificationRoutine;
    DWORD      Priority;
    LIST_ENTRY ListEntry;
} CLOUD_EXIT_TITLE_REG;
typedef VOID (*FnRegisterTitleTerminate)(CLOUD_EXIT_TITLE_REG*, BOOL);
static CLOUD_EXIT_TITLE_REG g_cloudExitReg;
static FnRegisterTitleTerminate g_pfnRegisterTitleTerminate = NULL;
enum { NOTICE_OFF, NOTICE_ON, NOTICE_BUSY, NOTICE_FAILED };
static volatile LONG g_titleNotice = NOTICE_OFF;
static volatile LONG g_titleNoticeMs = 0;       // ultimo aviso del kernel; 0 = ninguno
static volatile LONG g_managerExitMs = 0;       // aviso de cierre del Manager; 0 = ninguno

static bool CloudExitFix_Session() {
    return InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0 ||
           InterlockedCompareExchange(&g_cloudLatchActive, 0, 0) != 0;
}

static void CloudExitFix_FormatActive(char* out, size_t cap) {
    _snprintf(out, cap, "%s%s%s%s%s%s%s",
              g_cloudExit.earlyNotify ? " early_notify" : "",
              g_cloudExit.enetDetach ? " enet_detach" : "",
              g_cloudExit.enetSyncDetach ? " enet_sync_detach" : "",
              g_cloudExit.enetOffline ? " enet_offline" : "",
              g_cloudExit.btQuiesce ? " bt_quiesce" : "",
              g_cloudExit.usbQuiet ? " usb_quiet" : "",
              g_cloudExit.delayResume ? " delay_resume" : "");
    out[cap - 1] = '\0';
    if (out[0] == '\0') _snprintf(out, cap, " ninguno");
}

static void CloudExitFix_Run(const char* source, unsigned int leavingTitleId) {
    char active[128];
    CloudExitFix_FormatActive(active, sizeof(active));
    LogInfo("[CLOUD-BC] salida de titulo 0x%08X en sesion Cloud (%s). Arreglos activos:%s",
            leavingTitleId, source, active);
    if (g_cloudExit.usbQuiet) {
        UsbEnetHooks_SetCloudQuiet(g_cloudExit.holdMs);
    }
    if (g_cloudExit.btQuiesce && g_btDriverPtr) {
        g_btDriverPtr->PauseForCloudExit(g_cloudExit.holdMs);
    }
    if (g_cloudExit.enetDetach || g_cloudExit.enetOffline) {
        UsbEnetHooks_CloudExit(g_cloudExit.holdMs, g_cloudExit.enetOffline);
    }
    LogInfo("[CLOUD-BC] acciones de salida aplicadas (ventana %u ms).", g_cloudExit.holdMs);
}

// Una linea con lo que hay en marcha. El disco es del hilo del registro: aqui solo se le
// espera, y nada mas que en una sesion Cloud y con el IRQL bajo.
static void ExitDiag_Leaving(unsigned int leaving) {
    char beats[260];
    char line[520];
    const unsigned int irql = KeGetCurrentIrql360();
    Health_FormatBeats(g_healthBeats, AnyLink_NowMs(), beats, sizeof(beats));
    CloudExitDiag d;
    d.titleId = leaving;
    d.cloud = CloudExitFix_Session();
    d.irql = irql;
    d.mec = s_audioCapture.IsHookInstalled();
    d.guide = GuidePanel_HasHooks();
    d.xinput = Xv_IsAvailable();
    d.nic = UsbEnetHooks_IsInstalled();
    d.nicUp = UsbEnetHooks_IsInterfaceActive();
    d.xnetUsers = irql <= 2u ? UsbEnetHooks_UserCount() : 0u;
    d.pause = static_cast<int>(InterlockedCompareExchange(&g_cloudPauseState, 0, 0));
    d.stopping = InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0;
    d.enetRemoving = UsbEnet_IsRemoving();
    d.beats = beats;
    CloudExitDiag_Format(d, line, sizeof(line));
    LogInfo("%s", line);
    if (d.cloud && irql < 2u) LogFlush(100u);
    else LogWake();
}

// El kernel avisa antes de descargar el titulo.
static VOID CloudExitFix_OnTitleTerminate() {
    __try {
        if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) return;
        const unsigned int leaving =
            static_cast<unsigned int>(InterlockedCompareExchange(&g_currentTitleId, 0, 0));
        InterlockedExchange(&g_titleNoticeMs, static_cast<LONG>(AnyLink_NowMs() | 1u));
        const bool manager = leaving == kManagerTitleId;
        const bool passive = KeGetCurrentIrql360() == 0u;
        // Nada de reinicios USB del adaptador Bluetooth mientras un titulo se va y entra otro.
        if (g_btDriverPtr) g_btDriverPtr->PauseForTitleChange(12000u);
        // En el disco antes de seguir: si la consola se cae al salir, es lo ultimo que queda.
        HealthMemory mem;
        memset(&mem, 0, sizeof(mem));
        if (passive) Health_ReadMemory(mem);
        LogInfo("[SALIDA] Se cierra 0x%08X: libreKB titulo=%u sistema=%u, usbEth=%d, usuariosXNet=%u.",
                leaving, mem.titleFreeKb, mem.systemFreeKb, UsbEnetHooks_IsInterfaceActive() ? 1 : 0,
                passive ? UsbEnetHooks_UserCount() : 0u);
        if (passive) LogFlush(100u);
        if (Config_GetDiagVerbose() || manager) ExitDiag_Leaving(leaving);
        if (manager) {
            InterlockedExchange(&g_managerExitMs, static_cast<LONG>(AnyLink_NowMs() | 1u));
            // Lo mismo que PrepareExit: por la Guia el audio Bluetooth seguia a tope.
            if (g_btDriverPtr) g_btDriverPtr->PauseAudioForTitleExit(6000u);
        }
        if (!g_cloudExit.earlyNotify) return;
        const bool entryTitle = leaving == 0x05AB81F0u || leaving == 0xFFFF011Du ||
                                leaving == 0xFFFE4E50u;
        if (!entryTitle && CloudExitFix_ShouldRun(CloudExitFix_Session(), leaving)) {
            InterlockedExchange(&g_cloudExitEarlyRan, 1);
            CloudExitFix_Run("aviso temprano", leaving);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[CLOUD-BC] excepcion 0x%08X en el aviso temprano.",
                 static_cast<unsigned>(GetExceptionCode()));
    }
}

// La entrada sigue en la lista del kernel, y donde se espera.
static bool TitleNotice_Linked() {
    const LIST_ENTRY* next = g_cloudExitReg.ListEntry.Flink;
    const LIST_ENTRY* prev = g_cloudExitReg.ListEntry.Blink;
    return IsMemoryAddressValid(next) && IsMemoryAddressValid(prev) &&
           next->Blink == &g_cloudExitReg.ListEntry && prev->Flink == &g_cloudExitReg.ListEntry;
}

static void CloudExitFix_Unregister() {
    if (InterlockedCompareExchange(&g_titleNotice, NOTICE_BUSY, NOTICE_ON) != NOTICE_ON) return;
    __try {
        // Sacar de la lista una entrada que el kernel ya solto la estropearia.
        if (TitleNotice_Linked()) g_pfnRegisterTitleTerminate(&g_cloudExitReg, FALSE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    InterlockedExchange(&g_titleNotice, NOTICE_OFF);
}

// Solo en el hilo principal: pone el aviso, y lo repone si el kernel vacio la lista.
static void TitleNotice_Tick() {
    if (InterlockedCompareExchange(&g_shuttingDown, 0, 0) != 0) return;
    const LONG state = InterlockedCompareExchange(&g_titleNotice, 0, 0);
    if (state == NOTICE_ON) {
        // Dos vueltas seguidas suelta: que no sea el kernel recorriendo la lista.
        static bool s_missed = false;
        bool linked = false;
        __try {
            linked = TitleNotice_Linked();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        const bool missed = s_missed;
        s_missed = !linked && !missed;
        if (linked || !missed) return;
        if (InterlockedCompareExchange(&g_titleNotice, NOTICE_BUSY, NOTICE_ON) != NOTICE_ON) return;
        LogInfo("[CLOUD-BC] El kernel solto el aviso de cierre de titulo; se vuelve a poner.");
    } else if (InterlockedCompareExchange(&g_titleNotice, NOTICE_BUSY, NOTICE_OFF) != NOTICE_OFF) {
        return;
    }
    LONG result = NOTICE_FAILED;
    __try {
        g_pfnRegisterTitleTerminate = reinterpret_cast<FnRegisterTitleTerminate>(
            ResolveModuleExport("xboxkrnl.exe", kTitleTerminateOrdinal));
        if (g_pfnRegisterTitleTerminate != NULL) {
            memset(&g_cloudExitReg, 0, sizeof(g_cloudExitReg));
            g_cloudExitReg.NotificationRoutine = reinterpret_cast<void*>(CloudExitFix_OnTitleTerminate);
            g_cloudExitReg.Priority = 0x7C800000u;
            g_pfnRegisterTitleTerminate(&g_cloudExitReg, TRUE);
            if (TitleNotice_Linked()) result = NOTICE_ON;
            else g_pfnRegisterTitleTerminate(&g_cloudExitReg, FALSE);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    InterlockedExchange(&g_titleNotice, result);
    if (result != NOTICE_ON) LogError("[CLOUD-BC] Aviso de cierre de titulo no disponible en este kernel; se omite.");
}

// Hilo principal, cada segundo: si el Manager no termina de cerrarse, que quede escrito que
// lo retiene. Con la pantalla en negro es lo unico que se puede leer despues.
static void ManagerExit_Tick() {
    const LONG since = InterlockedCompareExchange(&g_managerExitMs, 0, 0);
    if (since == 0) return;
    static LONG s_since = 0;
    static unsigned int s_last = 0u;
    if (since != s_since) {
        s_since = since;
        s_last = 0u;
    }
    const unsigned int title = static_cast<unsigned int>(InterlockedCompareExchange(&g_currentTitleId, 0, 0));
    const unsigned int secs = (AnyLink_NowMs() - static_cast<DWORD>(since) + 1u) / 1000u;
    if (title != kManagerTitleId || secs > 30u) {
        InterlockedCompareExchange(&g_managerExitMs, 0, since);
        return;
    }
    for (unsigned int s = s_last + 1u; s <= secs; ++s) {
        if (!ManagerExit_LogAt(s)) continue;
        char beats[260];
        Health_FormatBeats(g_healthBeats, AnyLink_NowMs(), beats, sizeof(beats));
        LogInfo("[DIAG-EXIT] %u s desde la salida del Manager y el titulo no cambia (normal si ya se ve el dashboard): NicDetach=%u ms, usuariosXNet=%u | ms sin latir: %s",
                s, UsbEnetHooks_DetachBusyMs(), UsbEnetHooks_UserCount(), beats);
        LogWake();
    }
    s_last = secs;
}

// Solo en el hilo principal.
static void CloudExitFix_Apply(const CloudExitFixConfig& cfg) {
    g_cloudExit = CloudExitFix_Effective(cfg);
    UsbEnetHooks_SetCloudSession(CloudExitFix_Session());
    UsbEnetHooks_SetCloudDetach(g_cloudExit.enetSyncDetach, g_cloudExit.safe);
    TitleNotice_Tick();
    char active[128];
    CloudExitFix_FormatActive(active, sizeof(active));
    LogInfo("[CLOUD-BC] arreglos de salida configurados (modoCloudArranque=%ld, salida segura=%d, ventana %u ms):%s",
            static_cast<long>(InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0)),
            g_cloudExit.safe ? 1 : 0, g_cloudExit.holdMs, active);
}

// El Manager cambia los ajustes desde su hilo; aplicarlos es cosa del principal.
static void CloudExitFix_Tick() {
    if (InterlockedExchange(&g_cloudExitDirty, 0) != 0) {
        EnterCriticalSection(&g_cfgLock);
        const CloudExitFixConfig cfg = g_cfg.cloudExit;
        LeaveCriticalSection(&g_cfgLock);
        CloudExitFix_Apply(cfg);
    } else {
        TitleNotice_Tick();
    }
}

static void CloudPause_Resume() {
    InterlockedExchange(&g_cloudPauseState, CLOUD_RUN);
    GuidePanel_SetEnabled(g_cfg.guideQuickPanel && g_boot.guide);
    AmpJack_SetCloudCompatibility(false);
    LogInfo("[CLOUD] Overlay/Guia/voz/MEC reanudados.");
}

// Ajuste del panel desde el Manager: en la espera de salida lo aplica CloudPause_Resume.
static void SetGuideFromManager(bool enabled) {
    if (InterlockedCompareExchange(&g_cloudPauseState, 0, 0) != CLOUD_LEAVING) GuidePanel_SetEnabled(enabled);
}

// Los ganchos de XInput solo se ponen en el arranque: en uno Cloud, seguro o minimo, guardar
// un ajuste del Manager o restaurar los de fabrica no los instala.
static void SetPadsFromManager(bool enabled) {
    if (g_boot.pads) Xv_SetEnabled(enabled);
}

// Deshace todas las fases del arranque, en el orden contrario. Cada modulo comprueba si
// llego a iniciarse, asi que sirve en cualquier punto; es la unica salida del plugin.
static void StopAll() {
    // Primero la captura MEC, el panel, los mandos virtuales y USBD, ANTES de que
    // AmpJack libere g_ports y sus detours XVoiced*.
    CloudExitFix_Unregister();
    if (g_audioCapturePtr) g_audioCapturePtr->Shutdown();
    GuidePanel_Shutdown();
    Xv_Shutdown();
    UsbAudio_Shutdown();
    WifiThread_Shutdown();
    ClockSync_Shutdown();
    UsbEnet_Shutdown();
    NicArbiter_Shutdown();
    if (g_btDriverPtr) g_btDriverPtr->Shutdown();
    AmpJack_Shutdown();
    UsbdCfgLen_RestorePatch();
    XInputWgcLen_RestorePatch();
    XInputCaps_RestorePatch();
    UsbdSec_RestorePatch();
    g_audioCapturePtr = NULL;
    g_btDriverPtr = NULL;
    g_pipelinePtr = NULL;
}

// Bloques que se piden una vez y duran hasta cerrar (once_buffer.h). Solo en el cierre
// pedido y despues de StopAll: el driver USBD ya no esta registrado y la captura ha parado.
// Tras un fallo no se tocan: otro hilo podria seguir vivo.
static void FreeKeptMemory() {
    void* kept[2 + 3 + LANG_COUNT];     // audio, informe y textos
    int n = UsbAudio_TakeMemory(kept);
    n += DevReport_TakeMemory(kept + n);
    n += Lang_TakeMemory(kept + n);
    Sleep(100);     // quien ya tuviera el puntero acaba de usarlo
    for (int i = 0; i < n; ++i) SysMem_Free(kept[i]);
}

void SafeShutdown(const char* moduleName, u32 exceptionCode, void* exceptionAddr) {
    g_running = false;
    InterlockedExchange(&g_shuttingDown, 1);
    InterlockedExchange(&g_ipcReady, 0);
    SafeBoot_Crashed();
    StopAll();

    LogError("SafeShutdown activado en [%s] | Codigo: 0x%08X | Dir: 0x%08X",
             moduleName ? moduleName : "AnyLink360",
             static_cast<unsigned>(exceptionCode),
             reinterpret_cast<unsigned>(exceptionAddr));
    // El registro y el latido siguen: la consola continua encendida sin el plugin.
    for (int t = 0; t < HT_COUNT; ++t) {
        if (t != HT_LOG) Health_Stop(t);
    }
    LogFlush(1000u);

    ShowConsoleNotification(LT(LT_ERR_PROTECTED));
}

static void FormatBtMacUpper(const u8 bdAddr[6], char outMac[18]) {
    _snprintf(outMac, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
              static_cast<unsigned>(bdAddr[5]),
              static_cast<unsigned>(bdAddr[4]),
              static_cast<unsigned>(bdAddr[3]),
              static_cast<unsigned>(bdAddr[2]),
              static_cast<unsigned>(bdAddr[1]),
              static_cast<unsigned>(bdAddr[0]));
    outMac[17] = '\0';
}

static bool UpsertSavedDeviceLocked(
    const char* macStr,
    const char* name,
    u32 cod,
    const u8* optionalLinkKey
) {
    if (!macStr || macStr[0] == '\0') return false;
    u8 tmpMac[6];
    if (!ParseBtMacString(macStr, tmpMac)) return false;

    int foundIdx = -1;
    for (int i = 0; i < g_cfg.savedDeviceCount; ++i) {
        if (_stricmp(g_cfg.savedDevices[i].macStr, macStr) == 0) {
            foundIdx = i;
            break;
        }
    }

    const bool existed = (foundIdx >= 0);
    bool changed = !existed;
    if (!existed) {
        if (g_cfg.savedDeviceCount < kMaxSavedBtDevices) {
            foundIdx = g_cfg.savedDeviceCount++;
        } else {
            foundIdx = kMaxSavedBtDevices - 1;
        }
        memset(&g_cfg.savedDevices[foundIdx], 0, sizeof(g_cfg.savedDevices[foundIdx]));
    }

    SavedBtDevice& entry = g_cfg.savedDevices[foundIdx];
    char normMac[sizeof(entry.macStr)];
    _snprintf(normMac, sizeof(normMac), "%s", macStr);
    normMac[sizeof(normMac) - 1] = '\0';
    if (strcmp(entry.macStr, normMac) != 0) {
        memcpy(entry.macStr, normMac, sizeof(entry.macStr));
        changed = true;
    }

    if (name && name[0] != '\0') {
        char normName[sizeof(entry.name)];
        _snprintf(normName, sizeof(normName), "%s", name);
        normName[sizeof(normName) - 1] = '\0';
        if (strcmp(entry.name, normName) != 0) {
            memcpy(entry.name, normName, sizeof(entry.name));
            changed = true;
        }
    } else if (entry.name[0] == '\0') {
        _snprintf(entry.name, sizeof(entry.name), "%s", normMac);
        entry.name[sizeof(entry.name) - 1] = '\0';
        changed = true;
    }

    if (cod != 0u) {
        if (entry.classOfDevice != cod) {
            entry.classOfDevice = cod;
            changed = true;
        }
        const u8 kind = ClassifyBtDeviceKind(cod);
        if (kind != BT_KIND_UNKNOWN && entry.kind != kind) {
            entry.kind = kind;
            changed = true;
        }
    } else if (!existed && entry.classOfDevice == 0u) {
        entry.classOfDevice = 0x240404u;
        if (entry.kind == BT_KIND_UNKNOWN) {
            entry.kind = BT_KIND_AUDIO;
        }
        changed = true;
    }

    if (optionalLinkKey != NULL) {
        if (!entry.hasLinkKey || memcmp(entry.linkKey, optionalLinkKey, 16) != 0) {
            memcpy(entry.linkKey, optionalLinkKey, 16);
            entry.hasLinkKey = true;
            changed = true;
        }
    }

    if (foundIdx > 0) {
        SavedBtDevice chosen = g_cfg.savedDevices[foundIdx];
        for (int k = foundIdx; k > 0; --k) {
            g_cfg.savedDevices[k] = g_cfg.savedDevices[k - 1];
        }
        g_cfg.savedDevices[0] = chosen;
        changed = true;
    }
    return changed;
}

#ifdef _XBOX
#pragma optimize("s", on)   // frio: importa el tamano
static u32 UnixNow() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const unsigned __int64 t = (static_cast<unsigned __int64>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    const unsigned __int64 s = t / 10000000ui64;
    // Con el reloj sin poner (antes de 2011) no hay hora que valga.
    return s > 12938400000ui64 ? static_cast<u32>(s - 11644473600ui64) : 0u;
}

// Orden y hora de uso de los emparejados. Solo se escribe al conectar, y si cambia el orden
// o la hora guardada tiene mas de una hora: el resto viaja con el proximo guardado.
static void TickRecentDevices(UsbBtDriver& bt) {
    static u8 s_was[8][6];
    static u32 s_wasCount = 0u;
    static DWORD s_nextMs = 0u;
    const DWORD nowMs = AnyLink_NowMs();
    if (!g_cfgLockInit || static_cast<LONG>(nowMs - s_nextMs) < 0) return;
    s_nextMs = nowMs + 1000u;
    u8 now[8][6];
    const u32 n = bt.GetConnectedAddrs(now, 8u);
    const u32 unixNow = UnixNow();
    bool save = false;
    for (u32 i = 0u; i < n; ++i) {
        bool fresh = true;
        for (u32 k = 0u; k < s_wasCount; ++k) {
            if (memcmp(s_was[k], now[i], 6) == 0) fresh = false;
        }
        char mac[18], bleMac[18], bleName[64];
        FormatBtMacUpper(now[i], mac);
        const bool ble = fresh && BleHogp_GetConnectedMac(bleMac) && _stricmp(bleMac, mac) == 0 &&
                         BleHogp_GetDisplayName(bleName);
        EnterCriticalSection(&g_cfgLock);
        int at = -1;
        for (int k = 0; k < g_cfg.savedDeviceCount; ++k) {
            if (_stricmp(g_cfg.savedDevices[k].macStr, mac) == 0) at = k;
        }
        if (fresh && (at >= 0 || ble)) {
            // Un mando BLE que se conecto solo tampoco faltara en la lista de recientes.
            save |= UpsertSavedDeviceLocked(mac, (at < 0) ? bleName : NULL, (at < 0) ? 0x002508u : 0u, NULL);
            save |= RecentTime_WorthSaving(g_cfg.savedDevices[0].lastUsed, unixNow);
            at = 0;
        }
        if (at >= 0 && unixNow != 0u) g_cfg.savedDevices[at].lastUsed = unixNow;
        LeaveCriticalSection(&g_cfgLock);
    }
    memcpy(s_was, now, sizeof(s_was));
    s_wasCount = n;
    if (save) InterlockedExchange(&g_saveConfigRequested, 1);
}

#pragma optimize("", on)

static bool IsSafeModeButtonComboHeld() {
    XamInputGetState_t pfnInput = reinterpret_cast<XamInputGetState_t>(
        ResolveModuleExport("xam.xex", 401)
    );
    if (!pfnInput) {
        return false;
    }
    for (DWORD i = 0; i < 4; ++i) {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (pfnInput(i, 0, &st) == ERROR_SUCCESS) {
            const WORD combo = XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER;
            if ((st.Gamepad.wButtons & combo) == combo) {
                return true;
            }
        }
    }
    return false;
}

static void FillDiagMemory(DiagSnapshot& snap) {
    HealthMemory mem;
    Health_ReadMemory(mem);
    snap.memOk = mem.ok;
    snap.titleFreeKb = mem.titleFreeKb;
    snap.systemFreeKb = mem.systemFreeKb;
    snap.systemPoolKb = mem.systemPoolKb;
}

static DiagPad* AddDiagPad(DiagSnapshot& snap, const char* transport, int slot) {
    if (snap.padCount >= kDiagMaxPads) return NULL;
    DiagPad& p = snap.pads[snap.padCount++];
    memset(&p, 0, sizeof(p));
    p.transport = transport;
    p.family = "?";
    p.slot = slot;
    return &p;
}

// Hilo principal: ruta de audio, mandos, memoria y contadores de reconexion.
static void FillDiagPads(DiagSnapshot& snap);

static void LogTitleDiagnostics(unsigned int titleId) {
    static DiagSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    snap.titleId = titleId;
    UsbBtDriver* drv = g_btDriverPtr;
    if (drv && drv->GetConnectionState() == BT_CONN_A2DP_STREAMING) snap.audio |= DIAG_AUDIO_BT_A2DP;
    if (drv && drv->IsHfpActive()) snap.audio |= DIAG_AUDIO_BT_HFP;
    UsbAudioRuntimeStatus usb;
    memset(&usb, 0, sizeof(usb));
    UsbAudio_GetStatus(usb);
    if (UsbAudio_IsUsbRouteEnabled() && usb.ready) snap.audio |= DIAG_AUDIO_USB;
    if (AmpJack_NeedsMecAudio()) snap.audio |= DIAG_AUDIO_AMPJACK;
    snap.kernel = UsbBt_KernelBuild();
    snap.usbdDpc = UsbdDpc_IsQueued();
    FillDiagMemory(snap);
    FillDiagPads(snap);
    static char line[500];
    Diag_FormatTitle(snap, line, sizeof(line));
    LogInfo("%s", line);
}

static void FillDiagPads(DiagSnapshot& snap) {
    for (u32 i = 0; i < static_cast<u32>(HID_USB_MAX_SLOTS); ++i) {
        u32 connects = 0u, dropped = 0u, errors = 0u, fails = 0u;
        HidUsb_GetDiagCounters(i, connects, dropped, errors, fails);
        HidUsbStatus st;
        const bool on = HidUsb_GetSlotStatus(i, st) && st.attached != 0u;
        if (!on && connects == 0u) continue;
        DiagPad* p = AddDiagPad(snap, "USB", static_cast<int>(i));
        if (!p) break;
        p->connected = on;
        if (on) p->family = Hid_ModelName(st.model);
        p->connects = connects;
        p->dropped = dropped;
        p->errors = errors;
        p->snapshotFails = fails;
        if (on) p->reports = st.reports;
    }
    for (u32 i = 0; i < static_cast<u32>(BT_HID_MAX_SLOTS); ++i) {
        u32 connects = 0u, fails = 0u;
        BtHid_GetDiagCounters(i, connects, fails);
        HidUsbStatus st;
        const bool on = BtHid_GetSlotStatus(i, st) && st.attached != 0u;
        if (!on && connects == 0u) continue;
        DiagPad* p = AddDiagPad(snap, "BT", static_cast<int>(i));
        if (!p) break;
        p->connected = on;
        if (on) p->family = Hid_ModelName(st.model);
        p->connects = connects;
        p->snapshotFails = fails;
        if (on) p->reports = st.reports;
    }
    if (BleHogp_IsConnected() || BleHogp_IsPadReady()) {
        DiagPad* p = AddDiagPad(snap, "BLE", 0);
        if (p) {
            p->connected = true;
            p->family = "BLE HOGP";
        }
    }
    for (int i = 0; i < 4; ++i) {
        if (!AmpJack_IsSlotReady(i)) continue;
        DiagPad* p = AddDiagPad(snap, "AmpJack", i);
        if (p) {
            p->connected = true;
            p->family = "Xbox GIP";
        }
    }
}

// Region de la consola: XCONFIG_USER_CATEGORY (3), XCONFIG_USER_COUNTRY (14). Un
// byte con la numeracion XONLINE_COUNTRY_*; 0 si no se puede leer.
static u32 ReadConsoleCountry() {
    typedef long (__stdcall *GetXConfigFn)(unsigned short, unsigned short, void*, unsigned short, unsigned short*);
    GetXConfigFn getSetting = reinterpret_cast<GetXConfigFn>(ResolveModuleExport("xboxkrnl.exe", 16u));
    if (!getSetting) return 0u;
    u8 country[4] = { 0u, 0u, 0u, 0u };
    unsigned short got = 0u;
    if (getSetting(3u, 14u, country, 1u, &got) < 0 || got != 1u) return 0u;
    return country[0];
}

// Con wifi=1: calcula el pais y lo escribe en el log al arrancar y si cambia el
// ajuste, y se lo pasa a los drivers.
static char g_wifiRegion[3] = { '0', '0', 0 };

static void TickWifiRegion(bool enabled, const char* configured) {
    static char last[3] = { '?', '?', 0 };
    if (!enabled || (last[0] == configured[0] && last[1] == configured[1])) return;
    last[0] = configured[0];
    last[1] = configured[1];
    const u32 console = ReadConsoleCountry();
    WifiRegDomain reg;
    WifiReg_Resolve(&reg, configured, console);
    memcpy(g_wifiRegion, reg.cc, 2u);
    WifiChanDef channels[WIFI_MAX_CHANNELS];
    const int count = WifiReg_ScanList(&reg, WIFI_CAP_2G | WIFI_CAP_5G, channels, WIFI_MAX_CHANNELS);
    int passive = 0;
    for (int i = 0; i < count; ++i) passive += channels[i].passive;
    LogInfo("[WIFI] Pais %s (%s; region de la consola %u): %d canales, %d solo de escucha.", reg.cc,
            reg.source == WIFI_COUNTRY_CONFIG ? "wifi_country" :
            reg.source == WIFI_COUNTRY_CONSOLE ? "consola" : "dominio mundial",
            static_cast<unsigned>(console), count, passive);
#if ANYLINK_WIFI_AIC
    AicWifiUsb_SetCountry(configured, console);
#endif
    WifiPort_SetCountry(configured, console);
}

// Con wifi=1, cuenta al arbitro de red si USB Ethernet puede dar servicio.
static void TickNetArbiter() {
    if (!NicArbiter_IsShared()) return;
    UsbEnetRuntimeStatus st;
    const bool up = UsbEnet_IsReadyForUsb() && UsbEnet_GetRuntimeStatus(st) &&
                    st.state == ANYLINK_ENET_CONNECTED;
    NicArbiter_ReportUsbCable(up);
}

// Con diag_verbose=1, cada 60 s: memoria, hilos y ritmo de los mandos (#68).
static void TickMemoryDiagnostics() {
    static DiagMemGate gate = { false, 0u };
    if (!Diag_MemDue(gate, Config_GetDiagVerbose(), AnyLink_NowMs())) return;
    static DiagSnapshot snap;
    memset(&snap, 0, sizeof(snap));
    FillDiagMemory(snap);
    static char line[460];
    Diag_FormatMem(snap, line, sizeof(line));
    LogInfo("%s", line);
    Health_StackReport(line, sizeof(line));     // cada hilo midio lo suyo desde la linea anterior
    if (line[0]) LogInfo("[DIAG-MEM] pilas maximo/total en bytes: %s", line);
    Health_BeatReport(line, sizeof(line));
    if (line[0]) LogInfo("[DIAG-MEM] hilos y ms desde su ultima vuelta: %s", line);
    static DiagRates rates;
    snap.usbdDpc = UsbdDpc_IsQueued();
    FillDiagPads(snap);
    Diag_FormatUsb(snap, rates, AnyLink_NowMs(), line, sizeof(line));
    LogInfo("%s", line);
}

// Perfil del juego: se lee aqui, en el hilo principal, y se publica entero.
static void TickTitleProfile() {
    const bool on = g_cfg.profiles && InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) == 0;
    if (!TitleProfile_Tick(PadModes_GetTitle(), on)) return;
    const TitleProfile* const p = TitleProfile_Current();
    Kbm_SetTitleOverlay(p);
    if (!p || !g_cfg.profileNotice) return;
    wchar_t name[48], msg[128];
    Utf8ToWideSafe(name, 48u, p->name);
    _snwprintf(msg, 127, LT(LT_PROFILE_ON), name);
    msg[127] = L'\0';
    ShowConsoleNotification(msg);
}

// [NUBE]: inicio, cambios y fin de una sesion de nube, con lo que AnyLink solto y por que.
static void LogCloudSession(bool before, bool now, unsigned int prevTitleId, unsigned int titleId, bool asked,
                            unsigned int modules, DWORD nowMs) {
    static DWORD s_startMs = 0u;
    if (!before && !now) return;
    if (before && !now) {
        LogInfo("[NUBE] fin: 0x%08X, %s; duro %lu s.", titleId, CloudWhy_Text(g_cloudSession.why),
                static_cast<unsigned long>((nowMs - s_startMs) / 1000u));
        return;
    }
    const bool cloudBoot = InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0;
    char loaded[64];
    if (asked) CloudModules_Text(modules, loaded, sizeof(loaded));
    else strcpy(loaded, "sin mirar");
    if (before) {
        LogInfo("[NUBE] sigue: 0x%08X -> 0x%08X, modulos=%s.", prevTitleId, titleId, loaded);
        return;
    }
    s_startMs = nowMs;
    LogInfo("[NUBE] inicio: 0x%08X desde 0x%08X, %s, modulos=%s, prueba=%s; %s.", titleId, prevTitleId,
            CloudWhy_Text(g_cloudSession.why), loaded, CloudTest_Text(g_bootCloudTest),
            cloudBoot ? "arranque en modo Cloud, lo cedido no se inicio"
                      : "arranque normal, en pausa Guia, HUD, voz y MEC; para jugar en la nube usa el modo Cloud");
}

// Consulta el Title ID actual (cada ~1 s) y aplica la lista de excepciones.
// El plugin se carga en cada titulo, pero algunos titulos cambian de ID en
// caliente (content packages); por eso se sondea en vez de asumir solo el
// arranque.
static void UpdateTitleGate() {
    static DWORD s_nextMs = 0;
    static unsigned int s_lastId = 0;
    static DWORD s_cloudExitAtMs = 0;
    static unsigned int s_cloudExitBeats = 0;
    const DWORD now = AnyLink_NowMs();
    if (s_nextMs != 0 && (now - s_nextMs) < 1000u) return;
    s_nextMs = now;

    CloudPause& s_pause = g_cloudPause;
    CloudExitFix_Tick();
    ManagerExit_Tick();
    if (CloudPause_Tick(s_pause, now) == CLOUD_ACT_RESUME) CloudPause_Resume();

    // Latidos tras salir de Cloud: el último que aparezca acota cuándo se cortó.
    if (s_cloudExitBeats != 0u) {
        --s_cloudExitBeats;
        LogInfo("[CLOUD-BC] vivo %lu ms despues de salir de Cloud.",
                static_cast<unsigned long>(now - s_cloudExitAtMs));
    }

    unsigned int titleId = 0;
    if (g_pfnGetTitleId) {
        __try {
            titleId = g_pfnGetTitleId();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            titleId = 0;
        }
    }
    if (titleId == 0u || titleId == s_lastId) return;
    const unsigned int prevTitleId = s_lastId;
    s_lastId = titleId;
    InterlockedExchange(&g_currentTitleId, static_cast<LONG>(titleId));
    AmpJack_LogTitleTransition(prevTitleId, titleId);

    bool excluded = false;
    bool isNew = false;
    if (g_titleLockInit) {
        EnterCriticalSection(&g_titleLock);
        // Recargar siempre: si el plugin es residente entre titulos, el Manager
        // pudo cambiar exceptions.ini mientras el juego no estaba activo.
        TitleGate_Load();
        isNew = TitleGate_MarkSeen(titleId);
        excluded = TitleGate_IsExcluded(titleId);
        if (isNew) TitleGate_SaveSeen();
        LeaveCriticalSection(&g_titleLock);
    }
    // No tocar el dongle BT mientras el titulo nuevo esta arrancando. Sin esto,
    // el HCI_Reset podia quedarse sin respuesta y congelar el splash de Aurora.
    if (g_btDriverPtr) {
        g_btDriverPtr->PauseForTitleChange(12000u);
    }
    Xv_SetTitleEmulationAllowed(!excluded);
    Xv_SetXbox1ModeEnabled(titleId == 0xFFFE07D2u);
    Kbm_OnTitleChanged(titleId);
    Periph_SetTitle(titleId);
    PadModes_SetTitle(titleId);
    AmpJack_SetTitle(titleId);
    Mousehook_OnTitleChanged(titleId);
    Xv_OnTitleChanged();
    {
        bool& s_cloudCompat = g_cloudCompatLatch;
        // Arrancado en modo Cloud, la sesion se decide igual que siempre.
        const bool cloudBoot = InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0;
        const bool askModules = (!cloudBoot || g_bootCloudTest != 0u) &&
                                (s_cloudCompat || CloudCompat_IsGodStixEntry(titleId) ||
                                 titleId == kGodStixNovaTitleId);
        const unsigned int modules = askModules ? Compat_CloudModules() : 0u;
        const bool cloud = CloudSession_OnTitle(g_cloudSession, cloudBoot, modules != 0u, prevTitleId, titleId);
        LogCloudSession(s_cloudCompat, cloud, prevTitleId, titleId, askModules, modules, now);
        const bool cloudSessionBefore = CloudExitFix_Session();
        const bool cloudBreadcrumbs = cloud || s_cloudCompat;
        if (cloudBreadcrumbs) {
            LogInfo("[CLOUD-BC] 0x%08X -> 0x%08X latch=%d->%d guia=%d xv=%d modoCloudArranque=%ld seguro=%ld",
                    prevTitleId, titleId, s_cloudCompat ? 1 : 0, cloud ? 1 : 0,
                    GuidePanel_IsEnabled() ? 1 : 0, Xv_IsEnabled() ? 1 : 0,
                    static_cast<long>(InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0)),
                    static_cast<long>(InterlockedCompareExchange(&g_safeModeActive, 0, 0)));
            LogFlush(100u);     // que quede en el disco antes de tocar nada
        }
        Kbm_SetCloudSession(cloud);
        const CloudPauseAction act = CloudPause_OnTitle(s_pause, cloud, g_cloudExit.safe || g_cloudExit.delayResume,
                                                        g_cloudExit.holdMs, now);
        InterlockedExchange(&g_cloudPauseState, s_pause.state);
        if (cloud != s_cloudCompat) {
            if (cloud) {
                if (act == CLOUD_ACT_PAUSE) {
                    GuidePanel_SetEnabled(false);
                    AmpJack_SetCloudCompatibility(true);
                }
                LogInfo("[CLOUD] Sesion GodStix/NexusPlay detectada: overlay/Guia/voz/MEC pausados; Ethernet/BT/HID/mandos activos.");
            } else {
                if (InterlockedCompareExchange(&g_cloudExitEarlyRan, 0, 0) == 0 &&
                    CloudExitFix_ShouldRun(cloudSessionBefore, prevTitleId)) {
                    CloudExitFix_Run("transicion", prevTitleId);
                }
                InterlockedExchange(&g_cloudExitEarlyRan, 0);
                if (act == CLOUD_ACT_RESUME) {
                    CloudPause_Resume();
                } else {
                    LogInfo("[CLOUD] Fin de la sesion GodStix/NexusPlay: overlay/Guia/voz/MEC siguen en pausa %u ms.",
                            g_cloudExit.holdMs);
                }
                s_cloudExitAtMs = now;
                s_cloudExitBeats = 15u;
            }
            s_cloudCompat = cloud;
        }
        InterlockedExchange(&g_cloudLatchActive, cloud ? 1 : 0);
        UsbEnetHooks_SetCloudSession(CloudExitFix_Session());
        if (cloudBreadcrumbs) {
            LogInfo("[CLOUD-BC] transicion completada para 0x%08X.", titleId);
        }
        // El titulo que entra no se conoce hasta ahora: el kernel solo avisa del que sale.
        const LONG noticeMs = InterlockedExchange(&g_titleNoticeMs, 0);
        if (Config_GetDiagVerbose()) {
            LogInfo("[DIAG-EXIT] entra 0x%08X, sale 0x%08X, cloud=%d->%d, aviso del kernel=%s (%lu ms antes), "
                    "usuariosXNet=%u, pausa=%d",
                    titleId, prevTitleId, cloudSessionBefore ? 1 : 0, CloudExitFix_Session() ? 1 : 0,
                    noticeMs != 0 ? "si" : "no",
                    noticeMs != 0 ? static_cast<unsigned long>(AnyLink_NowMs() - static_cast<DWORD>(noticeMs)) : 0ul,
                    UsbEnetHooks_UserCount(), s_pause.state);
            if (cloudSessionBefore) LogFlush(100u);
        }
    }
    LogInfo("[TITLE] 0x%08X (nuevo=%d). Emulacion de mando: %s.",
            titleId, isNew ? 1 : 0, excluded ? "OFF (excepcion)" : "ON");
    LogTitleDiagnostics(titleId);
}

// cloud_gaming_mode=2: este arranque de nube ya va bien, asi que el siguiente es normal. Si
// se corto antes, el ajuste sigue y se vuelve a intentar.
static void TickCloudOnce() {
    if (InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) == 0) return;
    EnterCriticalSection(&g_cfgLock);
    const bool once = g_cfg.cloudGamingMode && g_cfg.cloudOnce;
    if (once) {
        g_cfg.cloudGamingMode = false;
        g_cfg.cloudOnce = false;
        g_cfg.cloudTest = 0;
    }
    LeaveCriticalSection(&g_cfgLock);
    if (!once) return;
    InterlockedExchange(&g_saveConfigRequested, 1);
    LogInfo("[NUBE] modo Cloud de una vez: el proximo arranque sera normal.");
}

// El Manager pide "volver al modo normal" desde su hilo; el archivo lo toca solo este.
static void TickSafeBoot() {
    if (InterlockedExchange(&g_safeBootClear, 0) == 0) return;
    SafeBoot_Clear();
    LogInfo("[ARRANQUE] Contador a cero desde el Manager: el proximo arranque es normal.");
}

// Una actualizacion cortada, o que nunca llego a arrancar, se deshace aqui: al arrancar o, si la
// unidad tardo en aparecer, en cuanto se sabe cual es.
static void TickUpdateGuard(bool failedBoots, bool stable) {
    static bool s_done = false;
    if (s_done || g_appsDir[0] == '\0') return;
    s_done = true;
    if (UpdateGuard_Boot(g_appsDir, ANYLINK_BUILD_ID, failedBoots) == UG_RESTORED) {
        ShowConsoleNotification(LT(LT_UPDATE_UNDONE));
    }
    if (stable) UpdateGuard_Stable(g_appsDir, ANYLINK_BUILD_ID);
}

static void RunAnyLinkMain(void* pluginModuleHandle) {
    g_pluginModule = pluginModuleHandle;
    // 1. DetecciÃ³n temprana de unidad. En consolas solo-USB o ABadAvatar el
    // almacenamiento puede tardar varios segundos en enumerarse (DashLaunch
    // carga muy temprano). Si aÃºn no estÃ¡ listo tras 10 s, NO abortamos:
    // iniciamos los drivers con valores por defecto y reintentamos en 2Âº plano.
    bool hasStorage = false;
    for (int stAttempt = 0; stAttempt < 50 && g_running; ++stAttempt) {
        if (ResolveAppsConfigDir(pluginModuleHandle, g_appsDir, sizeof(g_appsDir))) {
            hasStorage = true;
            break;
        }
        if ((stAttempt % 10) == 9) {
            LogInfo("[STORAGE] Esperando almacenamiento (intento %d/50)...", stAttempt + 1);
        }
        Sleep(200);
    }
    if (!g_running) {
        return;
    }
    if (hasStorage) {
        char logPath[260];
        _snprintf(logPath, sizeof(logPath), "%s\\AnyLink360.log", g_appsDir);
        LogInit(logPath);
        LogInfo("AnyLink360 daemon iniciado (modo headless IPC, sin hooks XUI) v%s [%s] build=%s [%s] [%s] [%s]. Carpeta: %s",
                ANYLINK_RELEASE_VERSION_STR,
                kBuildVariantName,
                ANYLINK_BUILD_ID,
                kBuildVariantMarker,
                kReleaseMarker,
                kBuildIdMarker,
                g_appsDir);
        UpdateGuard_Settings(g_appsDir);
    } else {
        g_appsDir[0] = '\0';
        LogError("[STORAGE] Unidad aun no montada tras 10 s; iniciando con valores por defecto y reintentando.");
    }

    // Cargar configuracion e idioma antes de cualquier aviso (incluido modo
    // seguro), para que las notificaciones usen el idioma elegido en el Manager.
    InitializeCriticalSection(&g_cfgLock);
    g_cfgLockInit = true;
    EnterCriticalSection(&g_cfgLock);
    LoadAnyLinkConfig(g_appsDir, g_cfg);
    AnyLinkConfig initCfg = g_cfg;
    LeaveCriticalSection(&g_cfgLock);
    Config_SetVibrationScale(initCfg.vibrationScale);
    Config_SetImpulseTriggers(initCfg.impulseTriggers);
    Config_SetMicControl(initCfg.micVolume, initCfg.micEnabled, initCfg.micMuted);
    Config_SetDiagVerbose(initCfg.diagVerbose);
    Health_SetMemGuard(initCfg.memGuardKb);
    Config_SetCloudGamingMode(initCfg.cloudGamingMode);
    if (!Lang_Set(initCfg.language)) LogError("Sin memoria para los textos; los avisos salen solo con el nombre.");
    g_uiTheme = initCfg.uiTheme;

    // Arranque seguro: antes de tocar nada mas se decide y se cuenta este arranque.
    SafeBoot_Open(g_appsDir, ANYLINK_BUILD_ID, initCfg.safeBoot);
    TickUpdateGuard(SafeBoot_Why() == SBW_FAILED_BOOTS, false);
    SafeBoot_Begin();
    SafeBoot_Enter(SBP_SETTINGS);
    // Si lo que fallo fue leer estos archivos, el arranque minimo no los lee.
    const bool skipFiles = SafeBoot_Why() == SBW_FAILED_BOOTS && SafeBoot_LastFailed() == SBP_SETTINGS;
    const char* const settingsDir = skipFiles ? "" : g_appsDir;
    Kbm_Init(settingsDir);
    Periph_Init(settingsDir);
    PadModes_Init(settingsDir);
    PadMap_Init(settingsDir);
    TitleProfile_Init(settingsDir);
    Mousehook_Init(settingsDir, pluginModuleHandle);

    // Emulacion por titulo: cargar excepciones y titulos vistos. El gate se
    // consulta periodicamente en el bucle; por defecto la emulacion esta ON.
    InitializeCriticalSection(&g_titleLock);
    g_titleLockInit = true;
    EnterCriticalSection(&g_titleLock);
    TitleGate_SetAppsDir(g_appsDir);
    if (hasStorage && !skipFiles) {
        TitleGate_Load();
        TitleGate_LoadSeen();
    }
    LeaveCriticalSection(&g_titleLock);
    g_pfnGetTitleId = reinterpret_cast<XamGetCurrentTitleId_t>(
        ResolveModuleExport("xam.xex", 0x1CFu)); // XamGetCurrentTitleId

    // Deteccion de conflictos (UsbdSecPatch / BT360 / drivers HID ajenos).
    Compat_SetActiveDir(g_appsDir);
    if (!skipFiles) {
        Compat_Scan(pluginModuleHandle);
        Compat_NotifyOnce();
    }
    if (Compat_IsModuleLoaded("hidmouse.xex")) {
        HidUsb_SetPreserveNativeMouse(true);
        LogInfo("[COMPAT] hidmouse.xex cargado: raton/teclado HID nativos preservados para 240p Dream.");
    }

    // 2. Arranque minimo: varios arranques sin terminar, safe_boot=2, LB + RB, o un
    // boot.lock puesto a mano o por una version anterior.
    const bool bootLockPresent = hasStorage && BootLockExists(g_appsDir);
    const bool safeComboHeld = IsSafeModeButtonComboHeld();
    const SafeBootWhy bootWhy = SafeBoot_Why();
    if (bootLockPresent || safeComboHeld || bootWhy != SBW_NORMAL) {
        if (bootLockPresent) RemoveBootLock(g_appsDir);
        SafeBoot_Undo();    // elegido a mano: no es un arranque fallido
        g_boot = BootProfile_Make(true, false, 0u);
        const bool lockOnly = bootLockPresent && !safeComboHeld;
        if (bootWhy == SBW_FAILED_BOOTS) {
            const int phase = static_cast<int>(SafeBoot_LastFailed());
            LogError("[ARRANQUE] %u arranques seguidos sin terminar; el ultimo se quedo en la fase %d (%s). "
                     "Este es minimo: sin ganchos ni drivers.", kSafeBootLimit, phase, SafeBoot_PhaseName(phase));
            wchar_t msg[160];
            _snwprintf(msg, 159, LT(LT_SAFE_BOOT), phase);
            msg[159] = L'\0';
            ShowConsoleNotification(msg);
        } else if (bootWhy == SBW_FORCED) {
            LogInfo("[ARRANQUE] safe_boot=2: arranque minimo, sin ganchos ni drivers.");
            ShowConsoleNotification(LT(LT_SAFE_MODE));
        } else if (lockOnly) {
            LogError("Modo seguro activado solo por boot.lock residual; boot.lock eliminado al instante. "
                     "Reinicia para volver a la normalidad (driver USB/FTP omitidos en este arranque).");
            ShowConsoleNotification(LT(LT_SAFE_MODE_AUTO));
        } else {
            LogError("Modo seguro activado (boot.lock previo o LB+RB). Driver USB y captura omitidos.");
            ShowConsoleNotification(LT(LT_SAFE_MODE));
        }
        InterlockedExchange(&g_ipcReady, 1);
        const DWORD safeStart = AnyLink_NowMs();
        bool safeStable = false;
        while (g_running && InterlockedCompareExchange(&g_shuttingDown, 0, 0) == 0) {
            TickSafeBoot();
            if (!safeStable && AnyLink_NowMs() - safeStart >= 15000u) {
                safeStable = true;
                SafeBoot_Stable();
            }
            if (g_appsDir[0] == '\0' &&
                ResolveAppsConfigDir(pluginModuleHandle, g_appsDir, sizeof(g_appsDir))) {
                char lp[260];
                _snprintf(lp, sizeof(lp), "%s\\AnyLink360.log", g_appsDir);
                LogInit(lp);
                // Sin leerlos ahora, el siguiente guardado escribiria los de fabrica encima.
                UpdateGuard_Settings(g_appsDir);
                if (g_cfgLockInit) {
                    EnterCriticalSection(&g_cfgLock);
                    LoadAnyLinkConfig(g_appsDir, g_cfg);
                    LeaveCriticalSection(&g_cfgLock);
                }
            }
            TickUpdateGuard(false, false);
            const DWORD safeNow = AnyLink_NowMs();
            const bool newSaveRequest = InterlockedExchange(&g_saveConfigRequested, 0) != 0;
            uint32_t lastChange = static_cast<uint32_t>(
                InterlockedCompareExchange(&g_cfgSaveLastChangeMs, 0, 0));
            if (ConfigSaveDebouncePolicy::Observe(newSaveRequest, static_cast<uint32_t>(safeNow), lastChange)) {
                InterlockedExchange(&g_cfgSaveLastChangeMs, static_cast<LONG>(lastChange));
            }
            if (g_cfgLockInit && g_appsDir[0] != '\0' &&
                ConfigSaveDebouncePolicy::Due(false, lastChange, static_cast<uint32_t>(safeNow))) {
                InterlockedExchange(&g_cfgSaveLastChangeMs, 0);
                EnterCriticalSection(&g_cfgLock);
                AnyLinkConfig snap = g_cfg;
                LeaveCriticalSection(&g_cfgLock);
                SaveAnyLinkConfig(g_appsDir, snap);
            }
            Sleep(100);
        }
        InterlockedExchange(&g_ipcReady, 0);
        return;
    }

    g_bootCloudTest = initCfg.cloudGamingMode && !initCfg.safeMode ? initCfg.cloudTest : static_cast<u8>(0);
    g_boot = BootProfile_Make(initCfg.safeMode, initCfg.cloudGamingMode, g_bootCloudTest);
    if (initCfg.cloudGamingMode) {
        char missing[128];
        BootProfile_Missing(g_boot, missing, sizeof(missing));
        LogInfo("[NUBE] arranque en modo Cloud (%s), prueba=%s; sin iniciar: %s.",
                initCfg.cloudOnce ? "una vez" : "siempre", CloudTest_Text(g_bootCloudTest), missing);
    }
    if (!g_boot.net) UsbBt_SkipColdPorts();
    SafeBoot_Enter(SBP_KERNEL);
    // UsbdSecPatch condicional: en XeUnshackle ya esta y no se toca; en
    // RGH/JTAG sin parche se aplica aqui. NUNCA en modo seguro (safe_mode=1),
    // que es el escape hatch para consolas con cuelgues de kernel/E71.
    if (g_boot.kernel) {
        if (UsbdSec_EnsurePatch()) {
            Compat_SetUsbdSecPatchActive(true);
        }
        // XInputCapsPatch (dispew): mandos XInput de clase 2 reportan GAMEPAD
        // en vez de Unknown (arregla sticks/triggers en Aurora y rechazos de
        // apps). Solo build 17559 y con verificacion de opcode (fail-closed).
        XInputCaps_EnsurePatch();
        XInputWgcLen_EnsurePatch();
        if (initCfg.usbdCfgLenPatch) UsbdCfgLen_EnsurePatch();
    } else {
        LogInfo("[USBD] safe_mode activo: parches de kernel omitidos (UsbdSecPatch/XInputCaps).");
    }

    // Si el plugin arranca dentro de Aurora, esperar a que termine el splash
    // antes de tocar USB/BT/XAM. Sin esto, el HCI_Reset podia no responder y
    // congelar la consola en "Bienvenido a Aurora".
    unsigned int startTitleId = 0u;
    if (g_pfnGetTitleId) {
        __try {
            startTitleId = g_pfnGetTitleId();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            startTitleId = 0u;
        }
    }
    CloudSession_Learn(g_cloudSession, 0, startTitleId);
    const bool startInAurora = (startTitleId == 0xF5D10000u);
    if (startInAurora) {
        LogInfo("[TITLE] Aurora detectado al arrancar (0x%08X); init USB/BT retrasado 15 s (splash).",
                startTitleId);
    }

    // Remapeo persistido.
    Remap_Init();
    if (hasStorage) {
        Remap_Load(g_appsDir);
    }

    InterlockedExchange(&g_safeModeActive, initCfg.safeMode ? 1 : 0);
    InterlockedExchange(&g_cloudGamingModeActive, initCfg.cloudGamingMode ? 1 : 0);
    Kbm_SetCloudMode(initCfg.cloudGamingMode);
    CloudExitFix_Apply(initCfg.cloudExit);
    g_pipelinePtr = NULL;

    AudioCapture& audioCapture = s_audioCapture;
    g_audioCapturePtr = &audioCapture;
    audioCapture.SetVolumeAndMute(initCfg.audioVolume, initCfg.audioMuted);

    UsbBtDriver& btDriver = s_btDriver;
    g_btDriverPtr = &btDriver;
    if (startInAurora) {
        // El worker no toca el dongle hasta que Aurora termina de arrancar.
        btDriver.PauseForTitleChange(15000u);
    }
    btDriver.BindAudioCapture(&audioCapture);
    btDriver.SetAppsDir(g_appsDir);
    BleHogp_SetBondDir(g_appsDir);
    BtHid_SetCalibDir(g_appsDir);
    DevReport_SetDir(g_appsDir);
    WifiStore_Init();
    WifiStore_SetAppsDir(g_appsDir);
#if ANYLINK_WIFI_AIC
    AicWifiUsb_SetAppsDir(g_appsDir);
#endif
    WifiPort_SetAppsDir(g_appsDir);
    HidUsb_BindAudioCapture(&audioCapture);
    BtHid_SetAudioCapture(&audioCapture);
    // Por defecto desactivado: no se resetean puertos OHCI ajenos.
    btDriver.SetOhciRescanEnabled(initCfg.btOhciRescan);
    btDriver.SetBleEnabled(initCfg.btBleEnabled);
    btDriver.SetAudioQuality(initCfg.audioQuality);
    btDriver.SetAudioLowLatency(initCfg.audioLowLatency != 0u);
    btDriver.SetColdPort(initCfg.btLastCtrl, initCfg.btLastPort);
    // Seguridad de arranque: no tocar HCI/USB hasta que pase el logo de Xbox.
    btDriver.SetBootGuard(initCfg.btBootGuard, initCfg.btBootGuardSec);
    btDriver.SetHciCommandTimeoutMs(initCfg.btHciCmdTimeoutMs);

    // La captura HID se configura ANTES de registrar el driver USBD: asi un
    // dispositivo presente en el arranque nunca se reclama si esta desactivada.
    HidUsb_SetEnabled(initCfg.hidEnabled);
    HidUsb_SetGenericMode(initCfg.hidGeneric);
    {
        const bool kbmOn = initCfg.hidKeyboardMouse || Kbm_IsEnabled();
        HidUsb_SetKeyboardMouse(kbmOn);
        if (kbmOn && !Kbm_IsEnabled()) Kbm_SetEnabled(true);
    }
    HidUsb_SetDs4AudioEnabled(initCfg.ds4AudioEnabled);
    BtHid_SetDs4AudioEnabled(initCfg.ds4AudioEnabled);
    UsbAudio_SetDualSenseAudioEnabled(initCfg.ds4AudioEnabled);

    SafeBoot_Enter(SBP_NETWORK);
    // Decide antes que USB Ethernet si los puntos de red se comparten. Con
    // wifi=0, modo seguro o modo cloud no cambia nada.
    {
        WifiThreadConfig net;
        net.wifi = initCfg.wifiEnabled && g_boot.net;
        net.tether = initCfg.usbTether && g_boot.net;
        net.enabled = net.wifi || net.tether;
        net.loopback = initCfg.netLoopback;
        net.prefer = initCfg.netPrefer == 1u ? NET_PREFER_WIFI : NET_PREFER_ENET;
        WifiThread_Configure(&net);
    }

    // Armar el Match Ethernet antes de registrar USBD. El worker instala
    // los hooks NIC y arranca el motor despues de la ventana de arranque.
    UsbEnet_Initialize(initCfg.usbEthEnabled);

    // Cambio de modo de adaptadores Wi-Fi (no depende de wifi=). Sin config.ini
    // a la vista todavia, esperar: el usuario puede tenerlo apagado.
    UsbModeSwitch_SetMode(initCfg.safeMode ? USB_MSW_OFF
                          : (g_appsDir[0] != '\0' ? static_cast<int>(initCfg.usbModeSwitch) : USB_MSW_UNSET));

    SafeBoot_Enter(SBP_AMPJACK);
    // 2b. Inicializar modulo AmpJack solo fuera de Modo Seguro (en Modo Seguro no
    // arrancan los hilos AmpJack y no debe reclamar dispositivos USB GIP/MT76).
    if (g_boot.ampjack) {
        AmpJack_Initialize(false);
    } else if (initCfg.cloudGamingMode) {
        LogInfo("[CLOUD-MODE] Modo cloud gaming activo: AmpJack y captura MEC omitidos en este arranque.");
    }

    // 3. Registrar driver USBD Bluetooth en kernel
    SafeBoot_Enter(SBP_USB);
    if (!DevReport_Prepare()) LogError("[DIAG-REPORT] Sin memoria para apuntar los dispositivos vistos.");
    if (!btDriver.Initialize()) {
        LogError("No se pudo iniciar el driver USB Bluetooth en kernel (continuando sin bloqueo).");
    } else {
        // El despachador USBD de AnyLink ya esta registrado: habilitar el
        // rescaneo pasivo para un adaptador Ethernet presente desde el arranque.
        UsbEnet_NotifyUsbdRegistered();
    }
    btDriver.SetAudioProfileMode(initCfg.audioProfileMode);

    // Cargar link keys y metadatos de todos los dispositivos guardados para permitir
    // reconexiones ENTRANTES de auriculares y mandos BT al encenderse.
    if (initCfg.savedDeviceCount > 0) {
        for (int i = 0; i < initCfg.savedDeviceCount; ++i) {
            const SavedBtDevice& sd = initCfg.savedDevices[i];
            u8 addr[6];
            if (ParseBtMacString(sd.macStr, addr)) {
                btDriver.SetSavedDeviceMeta(addr, sd.name, sd.classOfDevice, sd.kind);
                if (sd.hasLinkKey) {
                    btDriver.SetStoredLinkKey(addr, sd.linkKey);
                    LogInfo("[BT] Link key cargada para conexion entrante de [%s] (%s).",
                            sd.macStr, sd.name);
                }
            }
        }
    }

    // Audio USB (UAC1/UAC2) integrado en el driver USBD del HCI. Sin CRT en
    // callbacks (logs diferidos) y con validacion de descriptores para evitar
    // cuelgues. Se respeta el ajuste guardado; por defecto esta activo.
    UsbAudio_SetEnabled(initCfg.usbAudioEnabled);
    UsbAudio_SetOutputMode(initCfg.audioOutputMode);
    UsbAudio_SetChannelMode(initCfg.usbChannelMode);
    UsbAudio_SetVolume(initCfg.usbVolume);
    UsbAudio_SetMute(initCfg.usbMuted);

    // HID (mandos/teclado/raton) y mando virtual XInput. Todo fail-closed:
    // si algo no valida, la consola sigue igual y solo se avisa por el log.
    // La captura HID se activa AQUI (despues del sondeo BT en frio), nunca
    // durante la enumeracion inicial del bus.
    HidUsb_SetEnabled(initCfg.hidEnabled);
    if (!g_boot.pads && !g_boot.guide) {
        LogInfo("[SAFE] Modo seguro activo: sin trampolines XInput/Guide/Overlay "
                "ni captura MEC. USB/BT/HID y microfono siguen activos.");
    }
    if (!g_boot.pads) {
        Xv_SetEnabled(false);
    } else {
        Xv_SetSafeHooks(initCfg.xinputSafeHooks);
        // Ruta kernel + XamUserBindDeviceCallback SIEMPRE activa (como BT360):
        // es la unica forma de registrar el mando dentro de XAM y que Aurora y
        // los juegos lo vean. El modo seguro la omite (Xv_SetEnabled(false)).
        Xv_SetKernelHooks(initCfg.xinputKernelHooks);
        Xv_SetEnabled(initCfg.hidInject);
        SafeBoot_Enter(SBP_PADS);
        Xv_Initialize();
    }
    if (!g_boot.guide) {
        GuidePanel_SetEnabled(false);
    } else {
        SafeBoot_Enter(SBP_GUIDE);
        GuidePanel_Initialize();
        GuidePanel_SetEnabled(initCfg.guideQuickPanel);
    }

    if (!g_running) {
        SafeBoot_Undo();
        Mousehook_Shutdown();
        StopAll();
        TitleProfile_Shutdown();
        FreeKeptMemory();
        return;
    }

    SafeBoot_Enter(SBP_AUDIO);
    // 4. Instalar captura PCM del sistema en kernel (sin tocar hud.xex ni XAM).
    // Bajo demanda: si aun no hay audio BT/USB/AmpJack, espera en el bucle pasivo
    // para dejar el Pool del Sistema libre (GsNetIso / juegos exigentes).
    if (initCfg.safeMode) {
        LogInfo("[SAFE] Captura MEC omitida (audio del juego por HDMI/AV intacto).");
    } else if (initCfg.cloudGamingMode) {
        LogInfo("[CLOUD-MODE] Captura MEC omitida (audio Bluetooth/DS4/AmpJack no disponible en este modo).");
    } else if (btDriver.IsStreamActive() || btDriver.GetConnectionState() == BT_CONN_AVDTP_SIGNALING ||
               btDriver.GetConnectionState() == BT_CONN_A2DP_STREAMING ||
               btDriver.GetConnectionState() == BT_CONN_HFP_ACTIVE || AmpJack_NeedsMecAudio()) {
        if (!audioCapture.Initialize()) {
            LogInfo("Captura de audio del sistema no instalada (audio HDMI/AV intacto).");
        }
    } else {
        LogInfo("[AUDIO] Captura MEC en espera bajo demanda (se activara al conectar audio BT/USB/AmpJack).");
    }
    SafeBoot_Enter(SBP_VOICE);
    if (g_boot.voice) {
        AmpJack_StartHooksAndThreads();
    } else {
        // Modo seguro omite hooks de voz: cerrar la ventana de voz para que
        // BT-COLD/ENET-COLD no queden retenidos esperando voiceDone.
        AmpJack_NotifyVoiceHooksEnd();
    }

    InterlockedExchange(&g_ipcReady, 1);

    // El arranque cuenta como incompleto hasta 15 s despues: un gancho o la animacion
    // pueden congelarse con todo ya iniciado. Si el Bluetooth espera antes de tocar el
    // adaptador, tambien se espera a eso.
    const DWORD stableMs = 15000u +
        (initCfg.btBootGuard ? static_cast<DWORD>(initCfg.btBootGuardSec) * 1000u : 0u);
    SafeBoot_Enter(SBP_FIRST_SECONDS);
    bool bootStable = false;
    const DWORD bootDoneTick = AnyLink_NowMs();
    DWORD nextStorageRetryTick = bootDoneTick + 2000u;
    LogInfo("Inicializacion headless completada sin errores. IPC v5.0 lista (AnyLink 360 v" ANYLINK_RELEASE_VERSION_TEXT ").");
    ClockSync_LogBootClock();
    ShowConsoleNotification(LT(initCfg.cloudGamingMode ? LT_CLOUD_MODE : LT_LOADED));

    // El arranque se ha escrito linea a linea; desde aqui el disco es cosa de un hilo.
    LogStartWriter();
    Health_Start();
    Health_SetDir(g_appsDir);

    // 5. Bucle ligero en segundo plano (100 ms): link keys, persistencia diferida y telemetrÃ­a
    while (g_running && InterlockedCompareExchange(&g_shuttingDown, 0, 0) == 0) {
        const DWORD loopNowTick = AnyLink_NowMs();
        Health_Beat(HT_MAIN, "bucle");
        TickSafeBoot();
        if (!bootStable && (loopNowTick - bootDoneTick) >= stableMs) {
            bootStable = true;
            SafeBoot_Stable();
            UpdateGuard_Stable(g_appsDir, ANYLINK_BUILD_ID);
            LogInfo("[ARRANQUE] Estable a los %u s.", static_cast<unsigned>(stableMs / 1000u));
            Compat_ScanModules(pluginModuleHandle);
            const unsigned int stableTitleId = static_cast<unsigned int>(InterlockedCompareExchange(&g_currentTitleId, 0, 0));
            CloudSession_Learn(g_cloudSession, 1, stableTitleId);
            Compat_LogSharing(pluginModuleHandle, g_cloudSession.boot[0] ? g_cloudSession.boot[0] : stableTitleId);
            TickCloudOnce();
        }
        TickUpdateGuard(false, bootStable);
        if (g_appsDir[0] == '\0' && static_cast<LONG>(loopNowTick - nextStorageRetryTick) >= 0) {
            nextStorageRetryTick = loopNowTick + 2000u;
            if (ResolveAppsConfigDir(pluginModuleHandle, g_appsDir, sizeof(g_appsDir))) {
                char lateLogPath[260];
                _snprintf(lateLogPath, sizeof(lateLogPath), "%s\\AnyLink360.log", g_appsDir);
                LogInit(lateLogPath);
                LogInfo("[STORAGE] Unidad detectada tardiamente: %s", g_appsDir);
                UpdateGuard_Settings(g_appsDir);
                Health_SetDir(g_appsDir);
                btDriver.SetAppsDir(g_appsDir);
                BleHogp_SetBondDir(g_appsDir);
                BtHid_SetCalibDir(g_appsDir);
                DevReport_SetDir(g_appsDir);
                WifiStore_SetAppsDir(g_appsDir);
#if ANYLINK_WIFI_AIC
                AicWifiUsb_SetAppsDir(g_appsDir);
#endif
                WifiPort_SetAppsDir(g_appsDir);
                Kbm_Init(g_appsDir);
                Periph_Init(g_appsDir);
                PadModes_Init(g_appsDir);
                PadMap_Init(g_appsDir);
                TitleProfile_Init(g_appsDir);
                if (g_titleLockInit) {
                    EnterCriticalSection(&g_titleLock);
                    TitleGate_SetAppsDir(g_appsDir);
                    TitleGate_Load();
                    TitleGate_LoadSeen();
                    LeaveCriticalSection(&g_titleLock);
                }
                if (g_cfgLockInit) {
                    AnyLinkConfig lateSnap;
                    EnterCriticalSection(&g_cfgLock);
                    LoadAnyLinkConfig(g_appsDir, g_cfg);
                    lateSnap = g_cfg;
                    LeaveCriticalSection(&g_cfgLock);
                    Config_SetVibrationScale(lateSnap.vibrationScale);
    Config_SetImpulseTriggers(lateSnap.impulseTriggers);
    Config_SetMicControl(lateSnap.micVolume, lateSnap.micEnabled, lateSnap.micMuted);
    Config_SetCloudGamingMode(lateSnap.cloudGamingMode);
                    Config_SetDiagVerbose(lateSnap.diagVerbose);
                    g_uiTheme = lateSnap.uiTheme;
                    Health_SetMemGuard(lateSnap.memGuardKb);
                    CloudExitFix_Apply(lateSnap.cloudExit);
                    UsbModeSwitch_SetMode(lateSnap.safeMode ? USB_MSW_OFF : static_cast<int>(lateSnap.usbModeSwitch));
                    GuidePanel_SetEnabled(lateSnap.guideQuickPanel && !lateSnap.safeMode && !lateSnap.cloudGamingMode);
                    Lang_Set(lateSnap.language);
                    HidUsb_SetDs4AudioEnabled(lateSnap.ds4AudioEnabled);
                    BtHid_SetDs4AudioEnabled(lateSnap.ds4AudioEnabled);
                    UsbAudio_SetDualSenseAudioEnabled(lateSnap.ds4AudioEnabled);
                    btDriver.SetBleEnabled(lateSnap.btBleEnabled);
                    btDriver.SetAudioQuality(lateSnap.audioQuality);
                    for (int si = 0; si < lateSnap.savedDeviceCount; ++si) {
                        u8 addr[6];
                        if (ParseBtMacString(lateSnap.savedDevices[si].macStr, addr)) {
                            const u8 k = (lateSnap.savedDevices[si].kind != BT_KIND_UNKNOWN)
                                ? lateSnap.savedDevices[si].kind
                                : ClassifyBtDeviceKind(lateSnap.savedDevices[si].classOfDevice);
                            btDriver.SetSavedDeviceMeta(addr, lateSnap.savedDevices[si].name,
                                                        lateSnap.savedDevices[si].classOfDevice, k);
                            if (lateSnap.savedDevices[si].hasLinkKey) {
                                btDriver.SetStoredLinkKey(addr, lateSnap.savedDevices[si].linkKey);
                            }
                        }
                    }
                }
                Remap_Load(g_appsDir);
            }
        }
        bool needSaveNow = false;
        u8 lkAddr[6];
        u8 lkBytes[16];
        while (btDriver.ConsumeNewLinkKey(lkAddr, lkBytes)) {
            char macStr[18];
            FormatBtMacUpper(lkAddr, macStr);
            char hidName[64];
            hidName[0] = '\0';
            u32 hidCod = 0u;
            BtHid_GetSlotMetaByAddr(lkAddr, hidName, sizeof(hidName), hidCod);
            if (hidCod != 0u) {
                const u8 kind = ClassifyBtDeviceKind(hidCod);
                btDriver.SetSavedDeviceMeta(lkAddr, hidName, hidCod, kind);
            }
            if (g_cfgLockInit) {
                EnterCriticalSection(&g_cfgLock);
                UpsertSavedDeviceLocked(macStr, hidName[0] ? hidName : NULL, hidCod, lkBytes);
                LeaveCriticalSection(&g_cfgLock);
                needSaveNow = true;
                LogInfo("[BT-SSP] Link Key persistida en config.ini para [%s].", macStr);
            }
        }

        u8 pAddr[6];
        char pMac[18];
        char pName[64];
        u32 pCod = 0u;
        while (BtHid_ConsumePairedDevice(pAddr, pMac, pName, pCod)) {
            const u32 useCod = (pCod != 0u) ? pCod : 0x002508u;
            const u8 useKind = ClassifyBtDeviceKind(useCod);
            btDriver.SetSavedDeviceMeta(pAddr, pName, useCod, useKind);
            if (g_cfgLockInit) {
                EnterCriticalSection(&g_cfgLock);
                const bool changed = UpsertSavedDeviceLocked(pMac, pName, useCod, NULL);
                LeaveCriticalSection(&g_cfgLock);
                if (changed) {
                    needSaveNow = true;
                    LogInfo("[BT-HID] Dispositivo emparejado guardado: %s [%s].", pName, pMac);
                }
            }
        }

        TickRecentDevices(btDriver);
        const bool newSaveRequest = InterlockedExchange(&g_saveConfigRequested, 0) != 0;
        uint32_t lastSaveChange = static_cast<uint32_t>(
            InterlockedCompareExchange(&g_cfgSaveLastChangeMs, 0, 0));
        if (ConfigSaveDebouncePolicy::Observe(newSaveRequest,
                                              static_cast<uint32_t>(loopNowTick),
                                              lastSaveChange)) {
            InterlockedExchange(&g_cfgSaveLastChangeMs, static_cast<LONG>(lastSaveChange));
        }
        if (g_cfgLockInit &&
            ConfigSaveDebouncePolicy::Due(needSaveNow, lastSaveChange,
                                          static_cast<uint32_t>(loopNowTick))) {
            InterlockedExchange(&g_cfgSaveLastChangeMs, 0);
            EnterCriticalSection(&g_cfgLock);
            AnyLinkConfig snap = g_cfg;
            LeaveCriticalSection(&g_cfgLock);
            SaveAnyLinkConfig(g_appsDir, snap);
        }

        // Remapeo: escritura diferida (nunca en el hilo de entrada).
        if (InterlockedExchange(&g_saveRemapRequested, 0) != 0) {
            Remap_Save(g_appsDir);
        }
        if (Periph_ConsumeDirty()) {
            Periph_Save();
        }
        if (PadModes_ConsumeDirty()) {
            PadModes_Save();
        }
        char newPad[24];
        if (PadMap_Tick(newPad)) {
            wchar_t name[24], msg[160];
            Utf8ToWideSafe(name, 24u, newPad);
            _snwprintf(msg, 159, LT(LT_PAD_AUTO_MAP), name);
            msg[159] = L'\0';
            ShowConsoleNotification(msg);
        }
        TickTitleProfile();

        // Estado de reconexion automatica (declarado antes de los eventos del
        // adaptador para poder reiniciarlo tambien tras una recuperacion USB).
        static DWORD s_nextAutoConnectMs = 0;
        static LONG  s_autoAttempts = 0;
        static int   s_autoFailCount = 0;
        static bool  s_autoInit = false;
        static bool  s_prevUsbAudioAttached = false;
        static int   s_autoAudioCursor = -1;

        DetectedBtDevice dev;
        if (btDriver.ConsumeAdapterStateChanged(dev)) {
            if (!dev.connected) {
                // Una recuperacion del adaptador tambien reinicia el backoff de audio.
                // Sin esto, tres fallos anteriores podian dejar la reconexion apagada
                // para siempre aunque el dongle ya volviera a estar sano.
                s_autoFailCount = 0;
                s_autoAttempts = 0;
                s_nextAutoConnectMs = AnyLink_NowMs() + 5000u;
                s_autoAudioCursor = -1;
            }
        }

        // Reconexion silenciosa del ultimo dispositivo de AUDIO guardado y recuperacion
        // automatica de audio BT tras desconectar el audio USB.
        {
            if (!s_autoInit) {
                s_autoInit = true;
                s_nextAutoConnectMs = AnyLink_NowMs() + 10000u;
            }
            UsbAudioRuntimeStatus ust;
            memset(&ust, 0, sizeof(ust));
            UsbAudio_GetStatus(ust);
            if (s_prevUsbAudioAttached && !ust.attached) {
                LogInfo("[USB-AUDIO] Dispositivo USB desconectado -> restaurando ruta Bluetooth.");
                if (UsbAudio_GetOutputMode() == 2u) {
                    UsbAudio_SetOutputMode(0u);
                    if (g_cfgLockInit) {
                        EnterCriticalSection(&g_cfgLock);
                        g_cfg.audioOutputMode = 0u;
                        LeaveCriticalSection(&g_cfgLock);
                        InterlockedExchange(&g_saveConfigRequested, 1);
                    }
                }
                s_autoFailCount = 0;
                InterlockedExchange(&g_manualAudioDisconnect, 0);
                s_nextAutoConnectMs = AnyLink_NowMs() + 2000u;
                s_autoAudioCursor = -1;
            }
            s_prevUsbAudioAttached = ust.attached;

            if (InterlockedExchange(&g_autoConnectReset, 0) != 0) {
                s_autoFailCount = 0;
                s_autoAttempts = 0;
                s_nextAutoConnectMs = AnyLink_NowMs() + 15000u;
                s_autoAudioCursor = -1;
            }
            const int connState = btDriver.GetConnectionState();
            if (connState == BT_CONN_A2DP_STREAMING) {
                s_autoFailCount = 0;
                s_autoAudioCursor = -1;
                InterlockedExchange(&g_manualAudioDisconnect, 0);
            } else if (connState == BT_CONN_L2CAP_READY ||
                       connState == BT_CONN_AVDTP_SIGNALING ||
                       connState == BT_CONN_HFP_ACTIVE) {
                // Enlace real establecido: reiniciar solo el contador de fallos.
                // No reiniciar en ACL_PENDING (cada intento fallido de page
                // pasaba por ahi y hacia que el backoff nunca creciera).
                s_autoFailCount = 0;
                s_autoAudioCursor = -1;
            }
            // Con un mando BT activo se espacia el paging saliente para no bloquear
            // la radio. Tras varios fallos se usa un backoff largo, pero NUNCA se
            // desactiva la reconexion para siempre: un auricular que vuelva a estar
            // disponible debe poder recuperarse sin reiniciar la consola.
            if (!UsbAudio_IsUsbRouteEnabled() &&
                btDriver.IsBootGuardReady() &&
                btDriver.IsAdapterReady() && !btDriver.IsScanning() &&
                (connState == BT_CONN_IDLE || connState == BT_CONN_FAILED)) {
                const DWORD nowMs = AnyLink_NowMs();
                if (static_cast<LONG>(nowMs - s_nextAutoConnectMs) >= 0) {
                    if (connState == BT_CONN_FAILED && s_autoAttempts > 0) {
                        ++s_autoFailCount;
                        if (s_autoFailCount <= 3) {
                             LogInfo("[BT-AUTO] Reconexion no completada (intento %d); aplicando backoff.",
                                    static_cast<int>(s_autoFailCount));
                        }
                    }
                    {
                        // Un auricular apagado (p. ej. GM-12) no debe paginarse en
                        // bucle: cada pagina fallida deja al dongle ocupado unos
                        // segundos y, repetida, puede colgar el adaptador. El
                        // backoff crece hasta 10 min; la reconexion entrante o un
                        // escaneo/conexion manual lo reinician al instante.
                        s_nextAutoConnectMs = nowMs + BtAudioReconnectPolicy_BackoffMs(
                            static_cast<int>(s_autoFailCount), BtHid_GetDeviceCount() != 0u);
                        AnyLinkConfig cfgSnap;
                        memset(&cfgSnap, 0, sizeof(cfgSnap));
                        if (g_cfgLockInit) {
                            EnterCriticalSection(&g_cfgLock);
                            cfgSnap = g_cfg;
                            LeaveCriticalSection(&g_cfgLock);
                        }
                        const bool allowAudioAuto =
                            cfgSnap.btAudioEnabled &&
                            cfgSnap.autoReconnect &&
                            (InterlockedCompareExchange(&g_manualAudioDisconnect, 0, 0) == 0);
                        if (cfgSnap.savedDeviceCount > 0) {
                            int pick = -1;
                            bool pickHid = false;
                            if (allowAudioAuto) {
                                const int totalSaved = (cfgSnap.savedDeviceCount > kMaxSavedBtDevices)
                                    ? kMaxSavedBtDevices : cfgSnap.savedDeviceCount;
                                bool audioCand[kMaxSavedBtDevices];
                                memset(audioCand, 0, sizeof(audioCand));
                                for (int si = 0; si < totalSaved; ++si) {
                                    const u8 k = (cfgSnap.savedDevices[si].kind != BT_KIND_UNKNOWN)
                                        ? cfgSnap.savedDevices[si].kind
                                        : ClassifyBtDeviceKind(cfgSnap.savedDevices[si].classOfDevice);
                                    audioCand[si] = (k != BT_KIND_GAMEPAD &&
                                                     k != BT_KIND_KEYBOARD &&
                                                     k != BT_KIND_MOUSE &&
                                                     !btDriver.IsUserHeld(cfgSnap.savedDevices[si].macStr));
                                }
                                // Primera pasada: respetar lastDeviceAddress. Si
                                // falla, el siguiente intento rota al siguiente
                                // audio guardado (evita quedarse con GM-12 apagado).
                                if (s_autoAudioCursor < 0 && cfgSnap.lastDeviceAddress[0] != '\0') {
                                    for (int si = 0; si < totalSaved; ++si) {
                                        if (audioCand[si] &&
                                            _stricmp(cfgSnap.savedDevices[si].macStr,
                                                     cfgSnap.lastDeviceAddress) == 0 &&
                                            totalSaved > 0) {
                                            s_autoAudioCursor = (si + totalSaved - 1) % totalSaved;
                                            break;
                                        }
                                    }
                                }
                                const int nextAudio = BtAudioReconnectPolicy_NextIndex(
                                    audioCand, totalSaved, s_autoAudioCursor);
                                if (nextAudio >= 0) {
                                    pick = nextAudio;
                                    s_autoAudioCursor = nextAudio;
                                }
                            }
                            if (pick < 0) {
                                // Segundo paso: reconectar tambien mandos/teclados/raton HID
                                // guardados que NO esten ya conectados por Bluetooth.
                                // Round-robin para no quedar atascado en el 1er mando apagado (#36).
                                static int s_autoHidCursor = 0;
                                const int totalSaved = cfgSnap.savedDeviceCount;
                                for (int step = 0; step < totalSaved; ++step) {
                                    const int si = (s_autoHidCursor + step) % totalSaved;
                                    const SavedBtDevice& cand = cfgSnap.savedDevices[si];
                                    const u8 k = (cand.kind != BT_KIND_UNKNOWN)
                                        ? cand.kind
                                        : ClassifyBtDeviceKind(cand.classOfDevice);
                                    if (k != BT_KIND_GAMEPAD && k != BT_KIND_KEYBOARD && k != BT_KIND_MOUSE) continue;
                                    if (!cand.hasLinkKey) continue; // sin Link Key requiere pairing manual
                                    if (BtHid_IsMacConnected(cand.macStr)) continue;
                                    if (btDriver.IsUserHeld(cand.macStr)) continue;
                                    pick = si;
                                    pickHid = true;
                                    s_autoHidCursor = (si + 1) % totalSaved;
                                    break;
                                }
                            }
                            if (pick < 0) {
                                if ((s_autoAttempts++ % 4) == 1) {
                                    LogInfo("[BT-AUTO] Sin dispositivos pendientes; esperando reconexion entrante.");
                                }
                            } else {
                                const SavedBtDevice& sd = cfgSnap.savedDevices[pick];
                                BtDiscoveredDevice target;
                                memset(&target, 0, sizeof(target));
                                if (ParseBtMacString(sd.macStr, target.bdAddr)) {
                                    _snprintf(target.macStr, sizeof(target.macStr) - 1, "%s", sd.macStr);
                                    target.macStr[sizeof(target.macStr) - 1] = '\0';
                                    _snprintf(target.name, sizeof(target.name) - 1, "%s",
                                              (sd.name[0] != '\0') ? sd.name : sd.macStr);
                                    target.name[sizeof(target.name) - 1] = '\0';
                                    if (pickHid) {
                                        // CoD de periferico HID para que el stack abra
                                        // HIDP (PSM 0x11/0x13) y no AVDTP.
                                        const u32 codMajor = (sd.classOfDevice >> 8) & 0x1Fu;
                                        target.classOfDevice = (sd.classOfDevice != 0u && codMajor == 0x05u)
                                            ? sd.classOfDevice : 0x002508u;
                                        target.isAudioDevice = false;
                                    } else {
                                        target.classOfDevice = (sd.classOfDevice != 0u) ? sd.classOfDevice : 0x240404u;
                                        target.isAudioDevice = true;
                                    }
                                    if (sd.hasLinkKey) {
                                        btDriver.SetStoredLinkKey(target.bdAddr, sd.linkKey);
                                    }
                                    if (btDriver.StartConnectDevice(target, false)) {
                                        ++s_autoAttempts;
                                        if ((s_autoAttempts % 4) == 1) {
                                            LogInfo("[BT-AUTO] Intento silencioso de reconexion a %s [%s] (%s).",
                                                    target.name, target.macStr, pickHid ? "HID" : "audio");
                                        }
                                        if (pickHid) {
                                            // Los mandos suelen paginar al host: no saturar
                                            // con pages salientes cada 20 s ni acortar un
                                            // backoff largo ya programado por otros fallos.
                                            const DWORD hidNextMs = nowMs + 60000u;
                                            if (static_cast<LONG>(hidNextMs - s_nextAutoConnectMs) > 0) {
                                                s_nextAutoConnectMs = hidNextMs;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        Health_Beat(HT_MAIN, "audio del sistema");
        audioCapture.PollTelemetry();
        // Deteccion en vivo de modulos de nube (ej. GsNetIso.xex cargado dinamicamente por GodStix 2.0.0)
        {
            static DWORD s_nextCloudModCheckMs = 0u;
            if (bootStable &&
                InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) == 0 &&
                InterlockedCompareExchange(&g_cloudLatchActive, 0, 0) == 0 &&
                static_cast<LONG>(loopNowTick - s_nextCloudModCheckMs) >= 0) {
                s_nextCloudModCheckMs = loopNowTick + 1000u;
                const unsigned int curTid = static_cast<unsigned int>(
                    InterlockedCompareExchange(&g_currentTitleId, 0, 0));
                if (curTid != 0u &&
                    !CloudCompat_IsKnownDashboard(curTid) &&
                    curTid != g_cloudSession.boot[0] &&
                    curTid != g_cloudSession.boot[1] &&
                    !CloudCompat_IsCommercial(curTid)) {
                    const unsigned int modMask = Compat_CloudModules();
                    if (modMask != 0u) {
                        g_cloudSession.active = true;
                        g_cloudSession.why = CLOUD_WHY_MODULE;
                        g_cloudCompatLatch = true;
                        InterlockedExchange(&g_cloudLatchActive, 1);
                        Kbm_SetCloudSession(true);
                        CloudPause_OnTitle(g_cloudPause, true, g_cloudExit.safe || g_cloudExit.delayResume,
                                           g_cloudExit.holdMs, loopNowTick);
                        InterlockedExchange(&g_cloudPauseState, g_cloudPause.state);
                        GuidePanel_SetEnabled(false);
                        AmpJack_SetCloudCompatibility(true);
                        UsbEnetHooks_SetCloudSession(CloudExitFix_Session());
                        LogInfo("[CLOUD] Modulo de nube detectado en vivo (0x%08X, mod=0x%X): capas opcionales pausadas.",
                                curTid, modMask);
                    }
                }
            }
        }
        // Activacion bajo demanda de captura MEC cuando hay audio BT, USB o AmpJack
        if (g_boot.capture && !audioCapture.IsHookInstalled() &&
            InterlockedCompareExchange(&g_cloudLatchActive, 0, 0) == 0) {
            const int cs = btDriver.GetConnectionState();
            bool needMec = btDriver.IsStreamActive() || cs == BT_CONN_AVDTP_SIGNALING ||
                           cs == BT_CONN_A2DP_STREAMING || cs == BT_CONN_HFP_ACTIVE ||
                           UsbAudio_IsChannelTestActive() || AmpJack_NeedsMecAudio();
            if (!needMec) {
                UsbAudioRuntimeStatus ust;
                UsbAudio_GetStatus(ust);
                needMec = ust.attached && ust.enabled;
            }
            if (needMec) {
                if (audioCapture.Initialize()) {
                    LogInfo("[AUDIO] Captura MEC activada bajo demanda.");
                }
            }
        }
        {
            const DWORD resumeAt = static_cast<DWORD>(InterlockedCompareExchange(&g_mecResumeAtTick, 0, 0));
            if (resumeAt != 0u && static_cast<LONG>(AnyLink_NowMs() - resumeAt) >= 0) {
                InterlockedExchange(&g_mecResumeAtTick, 0);
                if (InterlockedCompareExchange(&g_safeModeActive, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) == 0 &&
                    !audioCapture.IsHookInstalled()) {
                    audioCapture.Initialize();
                    LogInfo("[AUDIO] MEC reactivado tras transicion de titulo.");
                }
            }
        }
        {
            u8 learnedCtrl = 0xFF;
            u8 learnedPort = 0xFF;
            if (btDriver.GetLearnedPort(learnedCtrl, learnedPort)) {
                bool changed = false;
                if (g_cfgLockInit) {
                    EnterCriticalSection(&g_cfgLock);
                    if (g_cfg.btLastCtrl != learnedCtrl || g_cfg.btLastPort != learnedPort) {
                        g_cfg.btLastCtrl = learnedCtrl;
                        g_cfg.btLastPort = learnedPort;
                        changed = true;
                    }
                    LeaveCriticalSection(&g_cfgLock);
                }
                if (changed) {
                    InterlockedExchange(&g_saveConfigRequested, 1);
                    LogInfo("[BT-COLD] Puerto del dongle guardado: c=%u p=%u.",
                            static_cast<unsigned>(learnedCtrl), static_cast<unsigned>(learnedPort));
                }
            }
        }
        ServiceNetClose();
        Health_Beat(HT_MAIN, "usb");
        UsbAudio_TickPassive();
        UsbEnet_TickPassive();
        HidUsb_TickPassive();
        UsbModeSwitch_TickPassive();
#if ANYLINK_WIFI_AIC
        AicBoot_TickPassive();
#endif
        Health_Beat(HT_MAIN, "wifi");
        UsbCombo_TickPassive(g_cfg.wifiEnabled);
        NewDev_TickPassive();
        TickWifiRegion(g_cfg.wifiEnabled, g_cfg.wifiCountry);
        WifiStore_SetEnabled(g_cfg.wifiEnabled);
        WifiStore_TickPassive(AnyLink_NowMs());     // antes de los transportes: leen esa copia
#if ANYLINK_WIFI_AIC
        AicWifiUsb_TickPassive();   // despues de la region: el firmware la recibe al empezar
#endif
        WifiPort_TickPassive();
        UsbTether_TickPassive();
        TickNetArbiter();
        WifiThread_TickPassive();
        Health_Beat(HT_MAIN, "ampjack y juego");
        AmpJack_TickPassive();
        UpdateTitleGate();
        TickMemoryDiagnostics();
        Health_Beat(HT_MAIN, "informe y panel");
        DevReport_Tick();
        Mousehook_Poll();
        if (g_boot.pads || g_boot.guide) {
            bool mousehookCaptured = false;
            if (MhMayRun(initCfg.safeMode, initCfg.cloudGamingMode, g_cloudPauseState != CLOUD_RUN,
                         Kbm_IsReady(), Kbm_IsActive())) {
                int mdx = 0, mdy = 0;
                if (Kbm_GetMouseHookDelta(mdx, mdy)) {
                    const unsigned int hookTitle = static_cast<unsigned int>(
                        InterlockedCompareExchange(&g_currentTitleId, 0, 0));
                    mousehookCaptured = Mousehook_Tick(hookTitle, mdx, mdy);
                }
            }
            Kbm_SetMouseMovementCaptured(mousehookCaptured);
            Xv_Tick();
            GuidePanel_Tick();
        }

        // Latido cada 60 s: si la consola se congela, la ultima linea del log
        // dice hasta donde llego el bucle principal y en que estado estaba el BT.
        {
            static AnyLinkHeartbeatGate s_heartbeatGate = { 0u, false };
            const unsigned long beatNow = AnyLink_NowMs();
            if (AnyLinkHeartbeatDue(s_heartbeatGate, beatNow, 60000u)) {
                LogInfo("[BT] latido t=%u conn=%d ready=%d scan=%d stream=%d hid=%u ipc=%ld",
                        static_cast<unsigned>(beatNow),
                        static_cast<int>(btDriver.GetConnectionState()),
                        btDriver.IsAdapterReady() ? 1 : 0,
                        btDriver.IsScanning() ? 1 : 0,
                        btDriver.IsStreamActive() ? 1 : 0,
                        static_cast<unsigned>(BtHid_GetDeviceCount()),
                        static_cast<long>(InterlockedCompareExchange(&g_ipcReady, 0, 0)));
            }
        }

        Sleep(100);
    }

    InterlockedExchange(&g_ipcReady, 0);
    Health_MarkOrderly();
    SafeBoot_Undo();    // cierre pedido: solo cuenta si aun no habia pasado el margen
    Mousehook_Shutdown();   // aqui y no en StopAll: SafeShutdown puede venir de otro hilo con el bucle vivo
    StopAll();
    Kbm_SetTitleOverlay(NULL);
    TitleProfile_Shutdown();    // ya no quedan hilos de entrada
    FreeKeptMemory();

    if (g_cfgLockInit) {
        DeleteCriticalSection(&g_cfgLock);
        g_cfgLockInit = false;
    }
    if (g_titleLockInit) {
        DeleteCriticalSection(&g_titleLock);
        g_titleLockInit = false;
    }
    LogStopWriter();
}

DWORD WINAPI AnyLinkMonitorThread(LPVOID lpParam) {
    // LÃNEA 1: Prueba de vida inmediata vÃ­a NtCreateFile/NtWriteFile ANTES de boot.lock o USBD.
    LogInitEarly(WriteAliveProofRaw(lpParam));

    DWORD excCode = 0;
    void* excAddr = NULL;
    bool faulted = false;

    __try {
        RunAnyLinkMain(lpParam);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        excCode = GetExceptionCode();
        faulted = true;
    }

    if (faulted) {
        SafeShutdown("AnyLinkMonitorThread", excCode, excAddr);
    }
    InterlockedExchange(&g_mainDone, 1);
    return 0;
}
#endif

} // namespace

// ============================================================================
// Exports IPC oficiales (@1 .. @10) para AnyLink 360 Manager
// ============================================================================

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetVersion() {
    return ANYLINK_IPC_VERSION;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetReleaseVersion() {
    return ANYLINK_RELEASE_VERSION;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetBuildVariant() {
    return kBuildVariantId;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetPluginPath(char* outPath, unsigned long outSize) {
    if (!outPath || outSize < 2u) return 0u;
    outPath[0] = '\0';
#ifdef _XBOX
    if (!g_pluginModule) return 0u;
    char tmp[260];
    if (!ExtractPluginLoadPath(g_pluginModule, tmp, sizeof(tmp))) return 0u;
    if (strlen(tmp) >= outSize) return 0u;
    strcpy(outPath, tmp);
    return static_cast<unsigned long>(strlen(outPath));
#else
    return 0u;
#endif
}

static void AppendMergedHidSlot(const HidUsbStatus& slot, u8 assignedPlayer,
                                struct AnyLinkHidStatus* outStatus,
                                unsigned char& mergedCount,
                                unsigned char& mergedPads,
                                unsigned char& mergedMask) {
    if (!outStatus || mergedCount >= 4u || slot.attached == 0u) return;
    AnyLinkHidSlotInfo& dst = outStatus->slots[mergedCount];
    dst.attached  = slot.attached;
    dst.ready     = slot.ready;
    dst.kind      = slot.kind;
    dst.battery   = slot.battery;
    dst.brand     = slot.brand;
    dst.model     = slot.model;
    dst.protocol  = slot.hidProtocol;
    dst.transport = static_cast<unsigned char>(
        (slot.transport & 0x0Fu) | ((assignedPlayer < 4u) ? ((assignedPlayer + 1u) << 4) : 0u));
    dst.vid       = slot.vid;
    dst.pid       = slot.pid;
    dst.buttons   = slot.pad.buttons;
    dst.reports   = slot.reports;
    dst.leftTrigger = slot.pad.leftTrigger;
    dst.rightTrigger = slot.pad.rightTrigger;
    dst.hat = slot.pad.hat;
    dst.leftX = slot.pad.leftX;
    dst.leftY = slot.pad.leftY;
    dst.rightX = slot.pad.rightX;
    dst.rightY = slot.pad.rightY;
    _snprintf(dst.name, sizeof(dst.name) - 1, "%s", slot.name);
    dst.name[sizeof(dst.name) - 1] = '\0';
    mergedMask |= static_cast<unsigned char>(1u << mergedCount);
    if (slot.kind == HID_KIND_GAMEPAD || slot.kind == HID_KIND_MULTI) {
        ++mergedPads;
    }
    ++mergedCount;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DeviceReport(unsigned long op, unsigned long arg,
                                                                  struct AnyLinkDevReportInfo* outInfo) {
#ifdef _XBOX
    __try {
        if (!outInfo || !IsMemoryAddressValid(outInfo)) return 0u;
        return DevReport_Ipc(op, arg, outInfo);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)op; (void)arg; (void)outInfo;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_Periph(unsigned long op, unsigned long arg,
                                                            struct AnyLinkPeriphInfo* ioInfo) {
#ifdef _XBOX
    __try {
        if (!ioInfo || !IsMemoryAddressValid(ioInfo)) return 0u;
        u32 alive = 0u;
        for (u32 i = 0u; i < static_cast<u32>(HID_USB_SOURCES) && i < PERIPH_SLOTS; ++i) {
            if (HidUsb_IsSlotGamepadReady(i)) alive |= 1u << i;
        }
        for (u32 i = 0u; i < static_cast<u32>(BT_HID_MAX_SLOTS) && i < PERIPH_SLOTS; ++i) {
            if (BtHid_IsSlotReadyWithData(i)) alive |= 1u << (PERIPH_SLOTS + i);
        }
        return Periph_Ipc(op, arg, alive, ioInfo);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)op; (void)arg; (void)ioInfo;
    return 0u;
#endif
}

#ifdef _XBOX
// Jugador de cada fuente de mando: USB, Bluetooth y BLE. 0xFE = lista, sin jugador.
static void FillPadPlayers(u8 out[24]) {
    memset(out, 0xFF, 24u);
    for (u8 i = 0u; i < 8u; ++i) {
        const bool usb = i < HID_USB_SOURCES && HidUsb_IsSlotGamepadReady(i);
        const bool bt = i < BT_HID_MAX_SLOTS && BtHid_IsSlotReadyWithData(i);
        if (usb) out[i] = Xv_GetPlayerForSource(XV_SRC_USB, i);
        if (bt) out[8 + i] = Xv_GetPlayerForSource(XV_SRC_BT, i);
        if (usb && out[i] > 3u) out[i] = 0xFEu;
        if (bt && out[8 + i] > 3u) out[8 + i] = 0xFEu;
    }
    if (BleHogp_IsPadReady()) {
        out[16] = Xv_GetPlayerForSource(XV_SRC_BLE, 0u);
        if (out[16] > 3u) out[16] = 0xFEu;
    }
}
#endif

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_PadMap(unsigned long op, unsigned long arg,
                                                            struct AnyLinkPadMapInfo* ioInfo) {
#ifdef _XBOX
    __try {
        if (!ioInfo || !IsMemoryAddressValid(ioInfo) ||
            !IsMemoryAddressValid(reinterpret_cast<const u8*>(ioInfo + 1) - 1)) return 0u;
        u8 players[24];
        FillPadPlayers(players);
        return PadMap_Ipc(op, arg, players, ioInfo);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)op; (void)arg; (void)ioInfo;
    return 0u;
#endif
}

extern "C" unsigned long __stdcall AnyLink360_GetEmuPads(struct AnyLinkEmuPads* out, unsigned long size) {
#ifdef _XBOX
    __try {
        if (!out || size < sizeof(AnyLinkEmuPads) || !IsMemoryAddressValid(out) ||
            !IsMemoryAddressValid(reinterpret_cast<const u8*>(out) + sizeof(AnyLinkEmuPads) - 1u)) return 0u;
        u8 players[24];
        FillPadPlayers(players);
        return PadModes_FillApi(out, size, reinterpret_cast<const u8 (*)[8]>(players));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)out; (void)size;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetHidStatus(struct AnyLinkHidStatus* outStatus) {
#ifdef _XBOX
    __try {
        if (!outStatus || !IsMemoryAddressValid(outStatus)) {
            return 0u;
        }
        memset(outStatus, 0, sizeof(AnyLinkHidStatus));
        outStatus->magic      = ANYLINK_IPC_MAGIC;
        outStatus->version    = ANYLINK_IPC_VERSION;
        outStatus->structSize = static_cast<unsigned int>(sizeof(AnyLinkHidStatus));

        HidUsbStatus st;
        HidUsb_GetStatus(st);
        const u32 usbCount = st.count;
        HidUsbStatus btFirst;
        memset(&btFirst, 0, sizeof(btFirst));
        const bool hasBtFirst = BtHid_GetSlotStatus(0u, btFirst);
        if (usbCount == 0u && hasBtFirst) {
            st = btFirst;
        }
        outStatus->attached      = st.attached;
        outStatus->ready         = st.ready;
        outStatus->kind          = st.kind;
        outStatus->brand         = st.brand;
        outStatus->model         = st.model;
        outStatus->hidProtocol   = st.hidProtocol;
        outStatus->transport     = st.transport;
        outStatus->ifNum         = st.ifNum;
        outStatus->protocol      = st.protocol;
        outStatus->epAddr        = st.epAddr;
        outStatus->interval      = st.interval;
        outStatus->battery       = st.battery;
        outStatus->vid           = st.vid;
        outStatus->pid           = st.pid;
        outStatus->maxPacket     = st.maxPacket;
        outStatus->reportLen     = st.reportLen;
        outStatus->reports       = st.reports;
        outStatus->lastReportMs  = st.lastReportMs;
        outStatus->generation    = HidUsb_GetGeneration() + BtHid_GetGeneration();
        outStatus->buttons       = st.pad.buttons;
        outStatus->rawButtons    = Hid_RawWithDpad(st.pad);
        outStatus->language      = Lang_Get();
        outStatus->theme         = g_uiTheme;
        outStatus->managerAdvanced = g_cfg.managerAdvanced ? 1u : 0u;

        KbmConfig kbmCfg;
        Kbm_GetConfig(kbmCfg);
        outStatus->kbmEnabled     = kbmCfg.enabled ? 1u : 0u;
        outStatus->kbmSensitivity = kbmCfg.mouseSensitivity;
        outStatus->kbmDeadzone    = kbmCfg.deadzone;
        outStatus->kbmInvertY     = kbmCfg.invertY ? 1u : 0u;
        outStatus->kbmReserved    = ANYLINK_KBM_EXTRA_PRESENT |
            (kbmCfg.invertX ? ANYLINK_KBM_INVERT_X : 0u) |
            (kbmCfg.mouseToStick ? ANYLINK_KBM_MOUSE_TO_STICK : 0u) |
            (kbmCfg.mousehook ? ANYLINK_KBM_MOUSEHOOK : 0u);
        outStatus->kbmActive      = Kbm_IsActive() ? 1u : 0u;
        outStatus->kbmLastKey     = Kbm_GetLastKey();
        outStatus->kbmLastMouse   = Kbm_GetLastMouseButton();
        outStatus->kbmKeySeq      = Kbm_GetLastKeySeq();
        outStatus->kbmReserved2   = Kbm_GetModifiers();      // teclado en pantalla del Manager
        outStatus->kbmMouseSeq    = Kbm_GetLastMouseSeq();
        for (int ki = 0; ki < KBM_ACTION_COUNT; ++ki) {
            outStatus->kbmKeyMap[ki] = static_cast<unsigned char>(kbmCfg.keyMap[ki]);
        }
        for (int mi = 0; mi < KBM_MOUSE_ACTION_COUNT; ++mi) {
            outStatus->kbmMouseMap[mi] = kbmCfg.mouseMap[mi];
        }
        outStatus->kbmSensitivityY  = kbmCfg.mouseSensitivityY;
        outStatus->kbmSmoothing     = kbmCfg.smoothing;
        outStatus->kbmPreset        = kbmCfg.basePreset;
        outStatus->kbmActiveTitleId = Kbm_GetActiveTitleId();
        Remap_GetAll(outStatus->remap);
        outStatus->leftTrigger   = st.pad.leftTrigger;
        outStatus->rightTrigger  = st.pad.rightTrigger;
        outStatus->hat           = st.pad.hat;
        outStatus->leftX         = st.pad.leftX;
        outStatus->leftY         = st.pad.leftY;
        outStatus->rightX        = st.pad.rightX;
        outStatus->rightY        = st.pad.rightY;
        outStatus->keyboardConnected = st.keyboard.valid;
        outStatus->mouseConnected    = st.mouse.valid;
        outStatus->lastKey       = st.keyboard.lastKey;
        outStatus->mouseButtons  = static_cast<unsigned char>(st.mouse.buttons & 0xFFu);
        outStatus->mouseDx       = st.mouse.deltaX;
        outStatus->mouseDy       = st.mouse.deltaY;
        outStatus->injectActive     = Xv_IsActive() ? 1u : 0u;
        outStatus->injectAvailable  = Xv_IsAvailable() ? 1u : 0u;
        outStatus->injectUser       = Xv_GetUserIndex();
        outStatus->leftMotor     = Xv_GetLeftMotor();
        outStatus->rightMotor    = Xv_GetRightMotor();
        outStatus->conflicts     = Compat_HasConflict() ? 1u : 0u;
        outStatus->options       = static_cast<unsigned char>(
            (HidUsb_IsEnabled() ? 1u : 0u) |
            (HidUsb_GetGenericMode() ? 2u : 0u) |
            (HidUsb_GetKeyboardMouse() ? 4u : 0u) |
            (Xv_IsEnabled() ? 8u : 0u) |
            (GuidePanel_IsEnabled() ? 16u : 0u));
        _snprintf(outStatus->name, sizeof(outStatus->name) - 1, "%s", st.name);
        _snprintf(outStatus->lastErrorText, sizeof(outStatus->lastErrorText) - 1, "%s", st.lastError);
        _snprintf(outStatus->conflictText, sizeof(outStatus->conflictText) - 1, "%s", Compat_GetText());
        outStatus->name[sizeof(outStatus->name) - 1] = '\0';
        outStatus->lastErrorText[sizeof(outStatus->lastErrorText) - 1] = '\0';
        outStatus->conflictText[sizeof(outStatus->conflictText) - 1] = '\0';

        // Multi-slot: lista compacta para el Manager (hasta 4 dispositivos USB + BT HID),
        // incluyendo jugador asignado (P1..P4) en el nibble alto de slot.transport y mascara en reservedHid.
        unsigned char mergedCount   = 0u;
        unsigned char mergedPads    = 0u;
        unsigned char mergedMask    = 0u;
        for (unsigned int si = 0u; si < 4u && mergedCount < 4u; ++si) {
            HidUsbStatus slot;
            if (HidUsb_GetSlotStatus(si, slot) && slot.attached != 0u) {
                const u8 pIdx = Xv_GetPlayerForSource(XV_SRC_USB, static_cast<u8>(si));
                AppendMergedHidSlot(slot, pIdx, outStatus, mergedCount, mergedPads, mergedMask);
            }
        }
        for (unsigned int bi = 0u; bi < static_cast<unsigned int>(BT_HID_MAX_SLOTS) && mergedCount < 4u; ++bi) {
            HidUsbStatus slot;
            if (BtHid_GetSlotStatus(bi, slot) && slot.attached != 0u) {
                const u8 pIdx = Xv_GetPlayerForSource(XV_SRC_BT, static_cast<u8>(bi));
                AppendMergedHidSlot(slot, pIdx, outStatus, mergedCount, mergedPads, mergedMask);
            }
        }
        if ((BleHogp_IsConnected() || BleHogp_IsPadReady()) && mergedCount < 4u) {
            HidUsbStatus bleSlot;
            memset(&bleSlot, 0, sizeof(bleSlot));
            bleSlot.attached    = 1u;
            bleSlot.ready       = BleHogp_IsPadReady() ? 1u : 0u;
            bleSlot.kind        = HID_KIND_GAMEPAD;
            bleSlot.brand       = HID_BRAND_MICROSOFT;
            bleSlot.model       = HID_MODEL_XBOX_SERIES;
            bleSlot.hidProtocol = HID_PROTO_XINPUT;
            bleSlot.transport   = 2u; // Bluetooth / BLE
            bleSlot.battery     = BleHogp_GetBattery();
            bleSlot.reports     = BleHogp_GetReportCount();
            BleHogp_GetPadState(bleSlot.pad);
            BleHogp_GetDisplayName(bleSlot.name);
            const u8 pIdx = Xv_GetPlayerForSource(XV_SRC_BLE, 0u);
            AppendMergedHidSlot(bleSlot, pIdx, outStatus, mergedCount, mergedPads, mergedMask);
        }
        outStatus->deviceCount  = mergedCount;
        outStatus->gamepadCount = mergedPads;
        outStatus->slotsUsed    = mergedMask;
        outStatus->reservedHid  = Xv_GetActiveMask();
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outStatus;
    return 0u;
#endif
}

// bits: 0 captura HID, 1 generico, 2 teclado/raton, 3 inyeccion, 4 panel guia
extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetHidOptions(unsigned long mask) {
#ifdef _XBOX
    __try {
        HidUsb_SetEnabled((mask & 1u) != 0u);
        HidUsb_SetGenericMode((mask & 2u) != 0u);
        HidUsb_SetKeyboardMouse((mask & 4u) != 0u);
        Kbm_SetEnabled((mask & 4u) != 0u);
        SetPadsFromManager((mask & 8u) != 0u);
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.hidEnabled       = (mask & 1u) != 0u;
            g_cfg.hidGeneric       = (mask & 2u) != 0u;
            g_cfg.hidKeyboardMouse = (mask & 4u) != 0u;
            g_cfg.hidInject        = (mask & 8u) != 0u;
            g_cfg.guideQuickPanel  = (mask & 16u) != 0u;
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        SetGuideFromManager((mask & 16u) != 0u);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)mask;
    return 0u;
#endif
}

// --- Emulacion por titulo (exceptions.ini / seen_titles.txt) ---------------
// Devuelve una linea "0xXXXXXXXX\n" por titulo. El Manager lo parsea.
extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetTitleExceptions(char* outText, unsigned long outSize) {
#ifdef _XBOX
    __try {
        if (!outText || outSize == 0u || !IsMemoryAddressValid(outText)) return 0u;
        outText[0] = '\0';
        unsigned long used = 0u;
        const bool locked = g_titleLockInit;
        if (locked) EnterCriticalSection(&g_titleLock);
        const int n = TitleGate_Count();
        for (int i = 0; i < n; ++i) {
            char line[20];
            _snprintf(line, sizeof(line), "0x%08X\n", TitleGate_GetAt(i));
            line[sizeof(line) - 1] = '\0';
            const unsigned long len = static_cast<unsigned long>(strlen(line));
            if (used + len + 1u > outSize) break;
            memcpy(outText + used, line, len);
            used += len;
        }
        outText[used] = '\0';
        if (locked) LeaveCriticalSection(&g_titleLock);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outText; (void)outSize; return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetSeenTitles(char* outText, unsigned long outSize) {
#ifdef _XBOX
    __try {
        if (!outText || outSize == 0u || !IsMemoryAddressValid(outText)) return 0u;
        outText[0] = '\0';
        unsigned long used = 0u;
        const bool locked = g_titleLockInit;
        if (locked) EnterCriticalSection(&g_titleLock);
        const int n = TitleGate_SeenCount();
        for (int i = 0; i < n; ++i) {
            char line[20];
            _snprintf(line, sizeof(line), "0x%08X\n", TitleGate_GetSeenAt(i));
            line[sizeof(line) - 1] = '\0';
            const unsigned long len = static_cast<unsigned long>(strlen(line));
            if (used + len + 1u > outSize) break;
            memcpy(outText + used, line, len);
            used += len;
        }
        outText[used] = '\0';
        if (locked) LeaveCriticalSection(&g_titleLock);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outText; (void)outSize; return 0u;
#endif
}

// excluded != 0 -> el titulo NO recibe el mando virtual Xbox 360.
extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetTitleException(unsigned long titleId, unsigned long excluded) {
#ifdef _XBOX
    __try {
        if (titleId == 0u) return 0u;
        bool changed = false;
        const bool locked = g_titleLockInit;
        if (locked) EnterCriticalSection(&g_titleLock);
        changed = TitleGate_SetExcluded(static_cast<unsigned int>(titleId), excluded != 0u);
        if (changed) TitleGate_Save();
        if (locked) LeaveCriticalSection(&g_titleLock);
        if (changed && static_cast<unsigned int>(titleId) ==
                       static_cast<unsigned int>(InterlockedCompareExchange(&g_currentTitleId, 0, 0))) {
            Xv_SetTitleEmulationAllowed(excluded == 0u);
        }
        return changed ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)titleId; (void)excluded; return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_RemoveTitleException(unsigned long titleId) {
    return AnyLink360_SetTitleException(titleId, 0u);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetCurrentTitleId() {
#ifdef _XBOX
    return static_cast<unsigned long>(InterlockedCompareExchange(&g_currentTitleId, 0, 0));
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetGuideSuppress(unsigned long suppress) {
    // El Manager activa esto mientras captura botones en el asistente de remapeo:
    // el boton Guide se captura en vez de abrir la Guia Xbox.
    Xv_SetGuideSuppress(suppress != 0u);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetConflictText(char* outText, unsigned long outSize) {
#ifdef _XBOX
    __try {
        if (!outText || outSize == 0u || !IsMemoryAddressValid(outText)) return 0u;
        _snprintf(outText, outSize - 1, "%s", Compat_GetText());
        outText[outSize - 1] = '\0';
        return Compat_HasConflict() ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outText;
    (void)outSize;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetRemap(unsigned long target, unsigned long physicalButton) {
    if (target >= REMAP_COUNT || physicalButton > 255u) return 0u;
    Remap_Set(static_cast<u8>(target), static_cast<u8>(physicalButton));
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ResetRemap() {
    Remap_Reset();
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SaveRemap() {
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetRemapAxis(unsigned long axis, unsigned long source, unsigned long invert) {
    if (axis >= REMAP_AXIS_COUNT || source > REMAP_AXIS_SRC_RT) return 0u;
    Remap_SetAxis(static_cast<u8>(axis), static_cast<u8>(source), invert != 0u);
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetSwapAB(unsigned long enabled) {
    Remap_SetSwapAB(enabled != 0u);
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetLsToDpad(unsigned long enabled) {
    Remap_SetLsToDpad(enabled != 0u);
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetLsToDpad() {
    return Remap_GetLsToDpad() ? 1u : 0u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetGuitarMode(unsigned long enabled) {
    Remap_SetGuitarMode(enabled != 0u);
    InterlockedExchange(&g_saveRemapRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetVibrationScale(unsigned long percent) {
    if (percent > 200u) percent = 200u;
    Config_SetVibrationScale(static_cast<u8>(percent));
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.vibrationScale = static_cast<u8>(percent);
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetVibrationScale() {
    return static_cast<unsigned long>(Config_GetVibrationScale());
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetImpulseTriggers(unsigned long enabled) {
    const bool on = (enabled != 0u);
    Config_SetImpulseTriggers(on);
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.impulseTriggers = on;
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetImpulseTriggers() {
    return Config_GetImpulseTriggers() ? 1u : 0u;
}

// Cuenta desde el proximo arranque. En uno de nube, el panel de la Guia sigue sin tocar
// xam@421 aunque se cambie el ajuste a mitad.
static void SetCloudMode(int mode) {
    Config_SetCloudGamingMode(mode != CLOUD_MODE_OFF ||
                              InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0);
    if (!g_cfgLockInit) return;
    EnterCriticalSection(&g_cfgLock);
    g_cfg.cloudGamingMode = (mode != CLOUD_MODE_OFF);
    g_cfg.cloudOnce = (mode == CLOUD_MODE_ONCE);
    LeaveCriticalSection(&g_cfgLock);
    InterlockedExchange(&g_saveConfigRequested, 1);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetCloudGamingMode(unsigned long enabled) {
    SetCloudMode(enabled != 0u ? CLOUD_MODE_ON : CLOUD_MODE_OFF);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetCloudGamingMode() {
    return g_cfg.cloudGamingMode ? 1u : 0u;     // lo que dice config.ini, no este arranque
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_Cloud(unsigned long op, unsigned long arg) {
    if (!g_cfgLockInit || op > ANYLINK_CLOUD_TEST || (op == ANYLINK_CLOUD_MODE && arg > CLOUD_MODE_ONCE) ||
        (op == ANYLINK_CLOUD_TEST && arg >= CLOUD_TEST_COUNT)) return 0u;
    if (op == ANYLINK_CLOUD_MODE) SetCloudMode(static_cast<int>(arg));
    EnterCriticalSection(&g_cfgLock);
    if (op == ANYLINK_CLOUD_TEST) g_cfg.cloudTest = static_cast<u8>(arg);
    const unsigned long mode = !g_cfg.cloudGamingMode ? CLOUD_MODE_OFF : (g_cfg.cloudOnce ? CLOUD_MODE_ONCE : CLOUD_MODE_ON);
    const unsigned long test = g_cfg.cloudTest;
    LeaveCriticalSection(&g_cfgLock);
    if (op == ANYLINK_CLOUD_TEST) InterlockedExchange(&g_saveConfigRequested, 1);
    return 0x80000000u | mode | (test << 2) |
           (InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0 ? 0x10u : 0u) |
           (static_cast<unsigned long>(g_bootCloudTest) << 5) |
           (InterlockedCompareExchange(&g_cloudLatchActive, 0, 0) != 0 ? 0x80u : 0u) |
           (InterlockedCompareExchange(&g_safeModeActive, 0, 0) != 0 ? 0x100u : 0u);
}

#pragma optimize("s", on)
static volatile LONG g_devBusyUntil = 0;    // el Manager descarga o copia; 0 = no
static volatile LONG g_netClose = 0;        // 1 pedido, 2 cerrado

static __forceinline unsigned int DevRestartBlock() {
    if (CloudExitFix_Session() || InterlockedCompareExchange(&g_cloudPauseState, 0, 0) != CLOUD_RUN) return DEV_BLOCK_CLOUD;
    const LONG until = InterlockedCompareExchange(&g_devBusyUntil, 0, 0);
    if (until != 0 && static_cast<LONG>(static_cast<u32>(until) - AnyLink_NowMs()) > 0) return DEV_BLOCK_UPDATE;
    return UsbBt_BootGuardReadyForEnet() ? DEV_FREE : DEV_BLOCK_BOOT;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DevRestart(unsigned long op, unsigned long arg) {
    if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 || op > ANYLINK_DEV_CLOSE) return 0u;
    const unsigned int block = DevRestartBlock();
    if (op == ANYLINK_DEV_CLOSE) {
        // En Cloud el orden de salida es otro (docs/extra/NUBE.md): no se toca nada.
        if (!g_cfg.rebootClose || block == DEV_BLOCK_CLOUD) return 0x80000001u;
        if (arg != 0u) {
            InterlockedCompareExchange(&g_netClose, 1, 0);
        }
        return 0x80000000u |
               (UsbBt_CloseForReboot(arg != 0u) && InterlockedCompareExchange(&g_netClose, 0, 0) == 2 ? 1u : 0u);
    }
    if (op == ANYLINK_DEV_BUSY) {
        const u32 ms = arg > DEV_BUSY_MAX_MS ? DEV_BUSY_MAX_MS : static_cast<u32>(arg);
        InterlockedExchange(&g_devBusyUntil, ms != 0u ? static_cast<LONG>((AnyLink_NowMs() + ms) | 1u) : 0);
    }
    if (op == ANYLINK_DEV_START && block == DEV_FREE && (arg & DK_ALL) != 0u) UsbBt_DevRestartAsk(static_cast<u32>(arg));
    return 0x80000000u | (block << 20) | UsbBt_DevRestartState();
}

// La red, en el hilo principal: es quien la cierra tambien al descargar el plugin.
static void ServiceNetClose() {
    if (CloudExitFix_Session()) UsbBt_DevRestartAsk(0u);
    if (InterlockedCompareExchange(&g_netClose, 0, 0) != 1) return;
    const u32 t0 = AnyLink_NowMs();
    if (UsbEnet_IsReadyForUsb()) UsbEnet_Shutdown();
    const u32 t1 = AnyLink_NowMs();
    WifiThread_Shutdown();
    WifiPort_Shutdown();
#if ANYLINK_WIFI_AIC
    AicWifiUsb_Shutdown();
#endif
    InterlockedExchange(&g_netClose, 2);
    LogInfo("[DEV-RESET] Red cerrada: Ethernet %u ms, Wi-Fi %u ms.",
            static_cast<unsigned>(t1 - t0), static_cast<unsigned>(AnyLink_NowMs() - t1));
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_BtDevice(unsigned long op, unsigned long arg,
                                                              struct AnyLinkBtDevice* io) {
#ifdef _XBOX
    __try {
        if (!g_btDriverPtr || !g_cfgLockInit || !io || !IsMemoryAddressValid(io) ||
            io->cbSize != sizeof(AnyLinkBtDevice)) return 0u;
        if (op == ANYLINK_BT_DISCONNECT) {
            io->mac[17] = '\0';
            u8 kind = BT_KIND_UNKNOWN;
            EnterCriticalSection(&g_cfgLock);
            for (int i = 0; i < g_cfg.savedDeviceCount; ++i) {
                if (_stricmp(g_cfg.savedDevices[i].macStr, io->mac) == 0) kind = g_cfg.savedDevices[i].kind;
            }
            LeaveCriticalSection(&g_cfgLock);
            // Al soltar unos auriculares tampoco se llama solo a otros guardados.
            if (kind == BT_KIND_AUDIO) InterlockedExchange(&g_manualAudioDisconnect, 1);
            return g_btDriverPtr->DisconnectByMac(io->mac) ? 0x100u : 0u;
        }
        if (op != ANYLINK_BT_LIST) return 0u;
        memset(io, 0, sizeof(*io));
        io->cbSize = sizeof(*io);
        io->battery = 0xFFu;
        EnterCriticalSection(&g_cfgLock);
        const unsigned long count = static_cast<unsigned long>(g_cfg.savedDeviceCount);
        if (arg < count) {
            const SavedBtDevice& d = g_cfg.savedDevices[arg];
            memcpy(io->mac, d.macStr, sizeof(io->mac));
            memcpy(io->name, d.name, sizeof(io->name));
            io->kind = (d.kind != BT_KIND_UNKNOWN) ? d.kind : ClassifyBtDeviceKind(d.classOfDevice);
            io->lastUsed = d.lastUsed;
        }
        LeaveCriticalSection(&g_cfgLock);
        if (arg < count) {
            io->link = g_btDriverPtr->GetLinkView(io->mac);
            for (u32 i = 0u; i < static_cast<u32>(BT_HID_MAX_SLOTS); ++i) {
                char mac[18];
                HidUsbStatus st;
                if (BtHid_GetSlotMac(i, mac) && _stricmp(mac, io->mac) == 0 && BtHid_GetSlotStatus(i, st)) {
                    io->battery = st.battery;
                }
            }
        }
        return 0x100u | count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)op; (void)arg; (void)io;
    return 0u;
#endif
}

#pragma optimize("", on)

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetCloudExitFixes(unsigned long enabled) {
    const bool on = (enabled != 0u);
    if (!g_cfgLockInit) return 0u;
    EnterCriticalSection(&g_cfgLock);
    g_cfg.cloudExit.all = on;
    LeaveCriticalSection(&g_cfgLock);
    InterlockedExchange(&g_cloudExitDirty, 1);
    InterlockedExchange(&g_saveConfigRequested, 1);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetCloudExitFixes() {
    return g_cfg.cloudExit.all ? 1u : 0u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetRemapExt(struct AnyLinkRemapExt* outExt) {
    if (!outExt) return 0u;
    memset(outExt, 0, sizeof(*outExt));
    outExt->magic   = 0x524D4150u; // 'RMAP'
    outExt->version = 2u;
    outExt->swapAB  = Remap_GetSwapAB() ? 1u : 0u;
    for (int i = 0; i < REMAP_AXIS_COUNT; ++i) {
        outExt->axisSource[i] = Remap_GetAxisSource(static_cast<u8>(i));
        outExt->axisInvert[i] = Remap_GetAxisInvert(static_cast<u8>(i)) ? 1u : 0u;
    }
    outExt->guitarMode = Remap_GetGuitarMode() ? 1u : 0u;
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetLanguage(unsigned long language) {
    if (language >= LANG_COUNT) return 0u;
    Lang_Set(static_cast<u8>(language));
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.language = static_cast<u8>(language);
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetTheme(unsigned long theme) {
    if (theme > 4u) return 0u;
    g_uiTheme = static_cast<u8>(theme);
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.uiTheme = static_cast<u8>(theme);
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetManagerAdvanced(unsigned long enabled) {
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.managerAdvanced = (enabled != 0u);
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

// 6.0 fase 7: ajustes de config.ini que el Manager puede cambiar sin PC.
extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ConfigFlag(unsigned long id, unsigned long value) {
    if (!g_cfgLockInit || id >= ANYLINK_FLAG_COUNT || value > ANYLINK_FLAG_QUERY) return 0u;
    EnterCriticalSection(&g_cfgLock);
    bool* field = &g_cfg.managerUpdateCheck;
    if (id == ANYLINK_FLAG_BLE_KEEPALIVE) field = &g_cfg.bleKeepalive;
    else if (id == ANYLINK_FLAG_BT_WORKER_EVENT) field = &g_cfg.btWorkerEvent;
    else if (id == ANYLINK_FLAG_SWITCH_MINIMAL_INIT) field = &g_cfg.hidSwitchMinimalInit;
    else if (id == ANYLINK_FLAG_DIAG_VERBOSE) field = &g_cfg.diagVerbose;
    else if (id == ANYLINK_FLAG_CLOUD_EXIT_SAFE) field = &g_cfg.cloudExit.safe;
    else if (id == ANYLINK_FLAG_PROFILES) field = &g_cfg.profiles;
    else if (id == ANYLINK_FLAG_PROFILE_NOTICE) field = &g_cfg.profileNotice;
    else if (id == ANYLINK_FLAG_USB_TETHER) field = &g_cfg.usbTether;
    if (value != ANYLINK_FLAG_QUERY) *field = (value != 0u);
    const bool now = *field;
    LeaveCriticalSection(&g_cfgLock);
    if (value != ANYLINK_FLAG_QUERY) {
        if (id == ANYLINK_FLAG_BLE_KEEPALIVE) Config_SetBleKeepalive(now);
        else if (id == ANYLINK_FLAG_BT_WORKER_EVENT) Config_SetBtWorkerEvent(now);
        else if (id == ANYLINK_FLAG_SWITCH_MINIMAL_INIT) Config_SetSwitchMinimalInit(now);
        else if (id == ANYLINK_FLAG_DIAG_VERBOSE) Config_SetDiagVerbose(now);
        else if (id == ANYLINK_FLAG_CLOUD_EXIT_SAFE) InterlockedExchange(&g_cloudExitDirty, 1);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 0x100u | (now ? 1u : 0u);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GuitarOption(unsigned long option, unsigned long value) {
    if (!g_cfgLockInit || option >= ANYLINK_GUITAR_OPTIONS) return 0u;
    const bool query = (value == ANYLINK_GUITAR_QUERY);
    if (!query && value > 255u) return 0u;
    EnterCriticalSection(&g_cfgLock);
    u8* field = &g_cfg.guitar.pickup;
    if (option == ANYLINK_GUITAR_SUBTYPE) field = &g_cfg.guitar.subtype;
    else if (option == ANYLINK_GUITAR_TILT_ON) field = &g_cfg.guitar.tiltOn;
    else if (option == ANYLINK_GUITAR_TILT_OFF) field = &g_cfg.guitar.tiltOff;
    if (!query) {
        *field = static_cast<u8>(value);
        Guitar_Normalize(&g_cfg.guitar);
        Config_SetGuitar(g_cfg.guitar);
    }
    const unsigned long now = *field;
    LeaveCriticalSection(&g_cfgLock);
    if (!query) InterlockedExchange(&g_saveConfigRequested, 1);
    return 0x100u | now;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SafeBoot(unsigned long op, unsigned long arg) {
    if (!g_cfgLockInit || op > ANYLINK_SAFE_BOOT_CLEAR || (op == ANYLINK_SAFE_BOOT_SET && arg > 2u)) return 0u;
    EnterCriticalSection(&g_cfgLock);
    if (op == ANYLINK_SAFE_BOOT_SET) g_cfg.safeBoot = static_cast<u8>(arg);
    const int setting = g_cfg.safeBoot;
    LeaveCriticalSection(&g_cfgLock);
    if (op == ANYLINK_SAFE_BOOT_SET) InterlockedExchange(&g_saveConfigRequested, 1);
    if (op == ANYLINK_SAFE_BOOT_CLEAR) InterlockedExchange(&g_safeBootClear, 1);
    return SafeBoot_Pack(setting);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_WifiGet(unsigned long option) {
    if (option == ANYLINK_WIFI_GET_STATE) {
#if ANYLINK_WIFI_AIC
        return 0x100u | AicWifiUsb_UiState();
#else
        return 0x100u | WifiUi_Get();
#endif
    }
    if (option == ANYLINK_WIFI_GET_TETHER) return 0x100u | UsbTether_UiState();
    if (!g_cfgLockInit || option != ANYLINK_WIFI_GET_ENABLED) return 0u;
    EnterCriticalSection(&g_cfgLock);
    const bool on = g_cfg.wifiEnabled;
    LeaveCriticalSection(&g_cfgLock);
    return 0x100u | (on ? 1u : 0u);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_NewDevice(unsigned long index, char* text, unsigned long cap) {
    return 0x100u | static_cast<unsigned long>(NewDev_Get(static_cast<int>(index), text, cap));
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_WifiInfo(struct AnyLinkWifiInfo* ioInfo) {
    if (!g_cfgLockInit || !WifiStore_Info(ioInfo)) return 0u;
    ioInfo->ui = static_cast<unsigned char>(AnyLink360_WifiGet(ANYLINK_WIFI_GET_STATE) & 0xFFu);
    memcpy(ioInfo->region, g_wifiRegion, sizeof(ioInfo->region));
    EnterCriticalSection(&g_cfgLock);
    ioInfo->enabled = g_cfg.wifiEnabled ? 1u : 0u;
    memcpy(ioInfo->country, g_cfg.wifiCountry, sizeof(ioInfo->country));
    LeaveCriticalSection(&g_cfgLock);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_WifiList(unsigned long kind, unsigned long index,
                                                              struct AnyLinkWifiNet* outNet) {
    return 0x100u | WifiStore_List(kind, index, outNet);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_WifiDo(unsigned long op, unsigned long value,
                                                            const struct AnyLinkWifiRequest* request) {
    if (op != ANYLINK_WIFI_DO_ENABLE && op != ANYLINK_WIFI_DO_COUNTRY) return 0x100u | WifiStore_Do(op, value, request);
    if (!g_cfgLockInit) return 0u;
    char cc[3] = { 0, 0, 0 };
    if (op == ANYLINK_WIFI_DO_COUNTRY) {
        if (!request) return 0x100u | ANYLINK_WIFI_R_BAD;
        if (request->country[0] != '\0') {
            for (int i = 0; i < 2; ++i) {
                cc[i] = request->country[i];
                if (cc[i] < 'A' || cc[i] > 'Z') return 0x100u | ANYLINK_WIFI_R_BAD;
            }
        }
    }
    EnterCriticalSection(&g_cfgLock);
    if (op == ANYLINK_WIFI_DO_ENABLE) g_cfg.wifiEnabled = (value != 0u);
    else memcpy(g_cfg.wifiCountry, cc, sizeof(cc));
    LeaveCriticalSection(&g_cfgLock);
    InterlockedExchange(&g_saveConfigRequested, 1);
    return 0x100u | ANYLINK_WIFI_R_OK;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetDs4Audio(unsigned long enabled) {
    const bool on = (enabled != 0u);
    HidUsb_SetDs4AudioEnabled(on);
    BtHid_SetDs4AudioEnabled(on);
    UsbAudio_SetDualSenseAudioEnabled(on);
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.ds4AudioEnabled = on;
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmEnabled(unsigned long enabled) {
    const bool on = (enabled != 0u);
    Kbm_SetEnabled(on);
    HidUsb_SetKeyboardMouse(on);
    if (g_cfgLockInit) {
        EnterCriticalSection(&g_cfgLock);
        g_cfg.hidKeyboardMouse = on;
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 1);
    }
    return 1u;
}

static void KbmStoreConfig(const KbmConfig& cfg) {
    Kbm_SetConfig(cfg);
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSensitivity(unsigned long value) {
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.mouseSensitivity = static_cast<u8>((value < 1u) ? 1u : ((value > 100u) ? 100u : value));
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmDeadzone(unsigned long value) {
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.deadzone = static_cast<u8>((value > 40u) ? 40u : value);
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmInvertY(unsigned long enabled) {
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.invertY = (enabled != 0u) ? 1u : 0u;
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmInvertX(unsigned long enabled) {
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.invertX = enabled ? 1u : 0u;
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMouseToStick(unsigned long enabled) {
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.mouseToStick = enabled ? 1u : 0u;
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMousehook(unsigned long enabled) {
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.mousehook = enabled ? 1u : 0u;
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetMousehookStatus(struct AnyLinkMousehookStatus* outStatus) {
    if (outStatus == NULL) return 0u;
    AnyLinkMousehookStatus st;
    memset(&st, 0, sizeof(st));
    st.magic = ANYLINK_MOUSEHOOK_STATUS_MAGIC;
    st.version = 2u;
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    st.enabled = cfg.mousehook ? 1u : 0u;
    st.matched = Mousehook_IsMatched() ? 1u : 0u;
    st.kbmActive = Kbm_IsActive() ? 1u : 0u;
    st.currentTitleId = static_cast<unsigned int>(InterlockedCompareExchange(&g_currentTitleId, 0, 0));
    st.loadedLines = Mousehook_LoadedLineCount();
    st.lastActiveMs = Mousehook_LastActiveMs();
    if (st.matched) {
        _snprintf(st.cameraName, sizeof(st.cameraName) - 1u, "%s", Mousehook_ActiveName());
    }
    MousehookDiag diag;
    Mousehook_GetDiag(&diag);
    st.reason = MhStatusReason(InterlockedCompareExchange(&g_safeModeActive, 0, 0) != 0,
                               InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) != 0 || g_cloudPauseState != CLOUD_RUN,
                               cfg.mousehook != 0u, Kbm_IsReady() && Kbm_IsActive(), diag.reason);
    st.rejectedWrites = diag.rejectedWrites;
    st.rejectAddr = diag.rejectAddr;
    if (st.reason == static_cast<unsigned int>(MH_OK)) {
        st.angleFlags = (diag.haveYaw ? ANYLINK_MH_HAVE_YAW : 0u) | (diag.havePitch ? ANYLINK_MH_HAVE_PITCH : 0u);
        st.yaw = diag.yaw;
        st.pitch = diag.pitch;
    }
    st.sensitivity = cfg.mhSensitivity;
    st.invertX = cfg.mhInvertX ? 1u : 0u;
    st.invertY = cfg.mhInvertY ? 1u : 0u;
    MousehookLast last;
    Mousehook_GetLast(&last);
    st.lastTitleId = last.titleId;
    st.lastReason = last.diag.reason;
    st.lastRejectedWrites = last.diag.rejectedWrites;
    st.lastAngleFlags = (last.diag.haveYaw ? ANYLINK_MH_HAVE_YAW : 0u) |
                        (last.diag.havePitch ? ANYLINK_MH_HAVE_PITCH : 0u);
    st.lastYaw = last.diag.yaw;
    st.lastPitch = last.diag.pitch;
    _snprintf(st.lastCameraName, sizeof(st.lastCameraName) - 1u, "%s", last.name);
    _snprintf(st.appsDir, sizeof(st.appsDir) - 1u, "%s", g_appsDir);
    MhStatusReply(st, outStatus);   // solo el tamano que declare quien llama
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetMousehookOption(unsigned long option, unsigned long value) {
    if (option == ANYLINK_MH_OPT_RELOAD_LINES) {
        Mousehook_RequestReload();
        return 1u;
    }
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    if (option == ANYLINK_MH_OPT_SENSITIVITY) {
        cfg.mhSensitivity = static_cast<u16>((value < 1u) ? 1u : ((value > 400u) ? 400u : value));
    } else if (option == ANYLINK_MH_OPT_INVERT_X) {
        cfg.mhInvertX = value ? 1u : 0u;
    } else if (option == ANYLINK_MH_OPT_INVERT_Y) {
        cfg.mhInvertY = value ? 1u : 0u;
    } else {
        return 0u;
    }
    KbmStoreConfig(cfg);
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmKey(unsigned long action, unsigned long keyUsage) {
    if (action >= KBM_ACTION_COUNT || keyUsage > 0xFFu) return 0u;
    Kbm_SetKey(static_cast<u8>(action), static_cast<u16>(keyUsage));
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmMouse(unsigned long action, unsigned long button) {
    if (action >= KBM_MOUSE_ACTION_COUNT) return 0u;
    Kbm_SetMouse(static_cast<u8>(action), static_cast<u8>((button > 5u) ? 5u : button));
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ResetKbm() {
    Kbm_Reset();
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetKbmProfiles(char* outText, unsigned long outSize) {
#ifdef _XBOX
    __try {
        if (!outText || outSize < 2u || !IsMemoryAddressValid(outText)) return 0u;
        return Kbm_BuildProfilesText(outText, static_cast<size_t>(outSize)) ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    if (!outText || outSize < 2u) return 0u;
    return Kbm_BuildProfilesText(outText, static_cast<size_t>(outSize)) ? 1u : 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SaveKbmProfile(unsigned long titleId, const char* name) {
    return Kbm_SaveTitleProfile(static_cast<unsigned int>(titleId), name) ? 1u : 0u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_LoadKbmProfile(unsigned long titleId) {
    return Kbm_LoadTitleProfile(static_cast<unsigned int>(titleId)) ? 1u : 0u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DeleteKbmProfile(unsigned long titleId) {
    return Kbm_DeleteTitleProfile(static_cast<unsigned int>(titleId)) ? 1u : 0u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DuplicateKbmProfile(unsigned long srcTitleId, unsigned long dstTitleId, const char* name) {
    return Kbm_DuplicateTitleProfile(static_cast<unsigned int>(srcTitleId),
                                     static_cast<unsigned int>(dstTitleId), name) ? 1u : 0u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmPreset(unsigned long preset) {
    if (preset >= KBM_PRESET_COUNT) return 0u;
    Kbm_SetPreset(static_cast<u8>(preset));
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSensitivityY(unsigned long value) {
    Kbm_SetSensitivityY(static_cast<u8>((value < 1u) ? 1u : ((value > 100u) ? 100u : value)));
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetKbmSmoothing(unsigned long value) {
    Kbm_SetSmoothing(static_cast<u8>((value > 100u) ? 100u : value));
    return 1u;
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectControllers() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 || !g_btDriverPtr) {
            return 0u;
        }
        g_btDriverPtr->DisconnectAllControllers();
        LogInfo("[HID] Solicitud IPC: desconectar todos los mandos BT.");
        ShowConsoleNotification(LT(LT_BT_DISCONNECT_PADS));
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_FactoryReset() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        if (g_btDriverPtr) {
            InterlockedExchange(&g_manualAudioDisconnect, 1);
            if (g_btDriverPtr->GetConnectionState() != 0) {
                g_btDriverPtr->DisconnectActiveDevice();
            }
            g_btDriverPtr->DisconnectAllControllers();
            g_btDriverPtr->ClearStoredLinkKey();
            g_btDriverPtr->SetAudioProfileMode(0);
            g_btDriverPtr->SetTestToneEnabled(false);
        }

        Remap_Reset();
        if (g_appsDir[0] != '\0') {
            Remap_Save(g_appsDir);
        } else {
            InterlockedExchange(&g_saveRemapRequested, 1);
        }
        Kbm_Reset();
        Periph_Reset();
        PadModes_Reset();
        PadMap_Reset();
        TitleProfile_Reset();

        AnyLinkConfig snap;
        ResetDefaultConfig(snap);
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            ResetDefaultConfig(g_cfg);
            snap = g_cfg;
            LeaveCriticalSection(&g_cfgLock);
        } else {
            g_cfg = snap;
        }
        Config_SetGuitar(snap.guitar);

        if (g_audioCapturePtr) {
            g_audioCapturePtr->SetVolumeAndMute(snap.audioVolume, snap.audioMuted);
        }
        if (g_pipelinePtr) {
            g_pipelinePtr->Configure(snap.audioVolume, snap.audioMuted,
                                     snap.micVolume, snap.micEnabled, snap.micMuted);
        }
        UsbAudio_SetOutputMode(snap.audioOutputMode);
        UsbAudio_SetVolume(snap.usbVolume);
        UsbAudio_SetMute(snap.usbMuted);
        UsbAudio_SetChannelMode(snap.usbChannelMode);
        Config_SetMicControl(snap.micVolume, snap.micEnabled, snap.micMuted);

        HidUsb_SetEnabled(snap.hidEnabled);
        HidUsb_SetGenericMode(snap.hidGeneric);
        HidUsb_SetKeyboardMouse(snap.hidKeyboardMouse);
        HidUsb_SetDs4AudioEnabled(snap.ds4AudioEnabled);
        BtHid_SetDs4AudioEnabled(snap.ds4AudioEnabled);
        UsbAudio_SetDualSenseAudioEnabled(snap.ds4AudioEnabled);
        Xv_SetSafeHooks(snap.xinputSafeHooks);
        SetPadsFromManager(snap.hidInject);
        SetGuideFromManager(snap.guideQuickPanel);
        InterlockedExchange(&g_cloudExitDirty, 1);
        Lang_Set(snap.language);
        if (g_btDriverPtr) {
            g_btDriverPtr->SetOhciRescanEnabled(snap.btOhciRescan);
            g_btDriverPtr->SetBleEnabled(snap.btBleEnabled);
            g_btDriverPtr->SetHciCommandTimeoutMs(snap.btHciCmdTimeoutMs);
        }
        g_uiTheme = snap.uiTheme;

        if (g_appsDir[0] != '\0') {
            SaveAnyLinkConfig(g_appsDir, snap);
        } else {
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        LogInfo("[CFG] Restauracion de fabrica completada (opciones + BT + mapeo).");
        ShowConsoleNotification(LT(LT_FACTORY_RESTORED));
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetStatus(struct AnyLinkIpcStatus* outStatus) {
#ifdef _XBOX
    __try {
        if (!outStatus || !IsMemoryAddressValid(outStatus)) {
            return 0u;
        }
        memset(outStatus, 0, sizeof(AnyLinkIpcStatus));
        outStatus->magic      = ANYLINK_IPC_MAGIC;
        outStatus->version    = ANYLINK_IPC_VERSION;
        outStatus->structSize = static_cast<unsigned int>(sizeof(AnyLinkIpcStatus));

        // El modulo puede estar cargado y exportar IPC aunque el daemon no haya
        // terminado de inicializar. No anunciar un estado valido hasta g_ipcReady;
        // en Modo Seguro (IPC listo, sin driver BT) si se devuelve estado vacio.
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        if (!g_btDriverPtr) {
            return 1u;
        }

        UsbBtDriver* drv = g_btDriverPtr;
        AudioCapture* cap = g_audioCapturePtr;

        BtAdapterInfo info;
        drv->GetAdapterInfo(info);
        outStatus->dongleConnected = info.usbAttached ? 1u : 0u;
        outStatus->hciReady        = (info.usbAttached && info.hciReady) ? 1u : 0u;
        outStatus->isScanning      = drv->IsScanning() ? 1u : 0u;
        outStatus->vendorId        = info.vendorId;
        outStatus->productId       = info.productId;
        outStatus->hciVersion      = info.hciVersion;
        outStatus->streamActive    = drv->IsStreamActive() ? 1u : 0u;
        outStatus->testToneActive  = drv->IsTestToneActive() ? 1u : 0u;
        outStatus->connState       = static_cast<unsigned int>(drv->GetConnectionState());

        if (info.profile.name) {
            _snprintf(outStatus->adapterName, sizeof(outStatus->adapterName) - 1, "%s", info.profile.name);
        }
        _snprintf(outStatus->hciVersionStr, sizeof(outStatus->hciVersionStr) - 1, "%s", info.hciVersionStr);
        _snprintf(outStatus->adapterMac, sizeof(outStatus->adapterMac) - 1, "%s", info.macStr);

        // Diagnostico de adaptador/firmware (IPC 4.2, Fase 0).
        outStatus->btDiagValid         = 1u;
        outStatus->btDiagDevClass      = info.devClass;
        outStatus->btDiagDevSubClass   = info.devSubClass;
        outStatus->btDiagDevProtocol   = info.devProtocol;
        outStatus->btDiagIfNum         = info.matchedInterface;
        outStatus->btDiagAltSetting    = info.matchedAltSetting;
        outStatus->btDiagMatchedBy     = info.matchedBy;
        outStatus->btDiagFirmwareState = info.firmwareState;
        outStatus->btDiagIntrAddr      = info.intrInAddr;
        outStatus->btDiagIntrInterval  = info.intrInInterval;
        outStatus->btDiagIntrMaxPkt    = info.intrInMaxPkt;
        outStatus->btDiagHasBulkIn     = info.hasBulkIn ? 1u : 0u;
        outStatus->btDiagBulkInAddr    = info.bulkInAddr;
        outStatus->btDiagBulkInMaxPkt  = info.bulkInMaxPkt;
        outStatus->btDiagHasBulkOut    = info.hasBulkOut ? 1u : 0u;
        outStatus->btDiagBulkOutAddr   = info.bulkOutAddr;
        outStatus->btDiagBulkOutMaxPkt = info.bulkOutMaxPkt;
        outStatus->btDiagPreHciVersion = info.preHciVersion;
        outStatus->btDiagPreLmpVersion = info.preLmpVersion;
        outStatus->btDiagPostHciVersion = info.postHciVersion;
        outStatus->btDiagPostLmpVersion = info.postLmpVersion;
        outStatus->btDiagHciRevision   = info.hciRevision;
        outStatus->btDiagManufacturerId = info.manufacturerId;
        outStatus->btDiagLmpSubversion = info.lmpSubversion;
        outStatus->btDiagPreHciRevision = info.preHciRevision;
        outStatus->btDiagPreManufacturerId = info.preManufacturerId;
        outStatus->btDiagPreLmpSubversion = info.preLmpSubversion;
        outStatus->btDiagPostHciRevision = info.postHciRevision;
        outStatus->btDiagPostManufacturerId = info.postManufacturerId;
        outStatus->btDiagPostLmpSubversion = info.postLmpSubversion;
        outStatus->btDiagQuirks        = info.quirks;
        outStatus->btDiagDropEvents    = info.dropEvents;
        outStatus->btDiagDropAcl       = info.dropAcl;
        outStatus->btDiagUsbErrors     = info.usbErrors;
        _snprintf(outStatus->btDiagFamily, sizeof(outStatus->btDiagFamily) - 1, "%s", info.chipsetFamily);
        _snprintf(outStatus->btDiagFirmwareFile, sizeof(outStatus->btDiagFirmwareFile) - 1, "%s", info.firmwareFile);
        _snprintf(outStatus->btDiagFirmwareConfigFile, sizeof(outStatus->btDiagFirmwareConfigFile) - 1, "%s", info.firmwareConfigFile);
        if (info.statusText[0] != '\0') {
            _snprintf(outStatus->btDiagStatusText, sizeof(outStatus->btDiagStatusText) - 1, "%s", info.statusText);
        } else if (!info.usbAttached) {
            _snprintf(outStatus->btDiagStatusText, sizeof(outStatus->btDiagStatusText) - 1, "NO ADAPTER");
        } else {
            _snprintf(outStatus->btDiagStatusText, sizeof(outStatus->btDiagStatusText) - 1,
                      info.hciReady ? "READY" : "INIT");
        }
        _snprintf(outStatus->btDiagReasonText, sizeof(outStatus->btDiagReasonText) - 1, "%s", info.reasonText);

        drv->GetConnectedTargetName(outStatus->connectedName, sizeof(outStatus->connectedName));
        drv->GetConnectedTargetMac(outStatus->connectedMac, sizeof(outStatus->connectedMac));

        u32 txSent = 0, txFail = 0, sRate = 0, bp = 0, crAvail = 0, crMax = 0;
        drv->GetStreamTelemetry(txSent, txFail, sRate, bp, crAvail, crMax);
        outStatus->a2dpPacketsSent     = txSent;
        outStatus->a2dpPacketsFailed   = txFail;
        outStatus->negotiatedSampleRate = sRate;
        outStatus->negotiatedBitpool   = bp;
        outStatus->aclCreditsAvailable = crAvail;
        outStatus->aclCreditsMax       = crMax;

        u32 usbdSt = 0;
        drv->GetLastError(usbdSt, outStatus->lastErrorText, sizeof(outStatus->lastErrorText));
        outStatus->lastUsbStatus = usbdSt;

        if (cap) {
            AudioCaptureStats st;
            cap->GetStats(st);
            outStatus->audioCaptureActive  = st.captureActive ? 1u : 0u;
            outStatus->audioCapturedFrames = st.capturedFrames;
            outStatus->audioDroppedFrames  = st.droppedFrames;
            u16 lLvl = 0, rLvl = 0;
            cap->GetLiveLevels(lLvl, rLvl);
            outStatus->levelLeft  = lLvl;
            outStatus->levelRight = rLvl;
        }

        AnyLinkConfig cfgSnap;
        memset(&cfgSnap, 0, sizeof(cfgSnap));
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            cfgSnap = g_cfg;
            LeaveCriticalSection(&g_cfgLock);
        }
        outStatus->volumePercent    = cfgSnap.audioVolume;
        outStatus->muted            = cfgSnap.audioMuted ? 1u : 0u;
        outStatus->micVolumePercent = cfgSnap.micVolume;
        outStatus->micMuted         = cfgSnap.micMuted ? 1u : 0u;
        outStatus->audioProfileMode = static_cast<unsigned char>(drv->GetAudioProfileMode() & 1);
        outStatus->hfpActive        = drv->IsHfpActive() ? 1u : 0u;
        outStatus->scoConnected     = drv->IsScoConnected() ? 1u : 0u;
        outStatus->micLevel         = UsbAudio_IsMicReady()
                                        ? UsbAudio_GetMicLevel()
                                        : drv->GetMicLevel();
        _snprintf(outStatus->lastTargetMac, sizeof(outStatus->lastTargetMac) - 1, "%s", cfgSnap.lastDeviceAddress);

        BtDiscoveredDevice disc[kMaxBtScanDevices];
        int discCount = drv->GetDiscoveredDevices(disc, kMaxBtScanDevices);
        unsigned int outIdx = 0u;

        char bleConnMac[18] = {0};
        BleHogp_GetConnectedMac(bleConnMac);

        for (int i = 0; i < discCount && outIdx < ANYLINK_IPC_MAX_DEVICES; ++i) {
            AnyLinkIpcDevice& dst = outStatus->devices[outIdx++];
            _snprintf(dst.name, sizeof(dst.name) - 1, "%s", disc[i].name);
            _snprintf(dst.macStr, sizeof(dst.macStr) - 1, "%s", disc[i].macStr);
            memcpy(dst.bdAddr, disc[i].bdAddr, 6);
            dst.classOfDevice = disc[i].classOfDevice;
            dst.rssi          = disc[i].rssi;
            dst.isAudioDevice = disc[i].isAudioDevice ? 1u : 0u;
            dst.deviceKind    = ClassifyBtDeviceKind(disc[i].classOfDevice);
            dst.isConnected   = ((outStatus->connectedMac[0] != '\0' &&
                                  outStatus->connState != BT_CONN_IDLE &&
                                  outStatus->connState != BT_CONN_FAILED &&
                                  _stricmp(outStatus->connectedMac, disc[i].macStr) == 0) ||
                                 BtHid_IsMacConnected(disc[i].macStr) ||
                                 (bleConnMac[0] != '\0' && _stricmp(bleConnMac, disc[i].macStr) == 0)) ? 1u : 0u;
            for (int sv = 0; sv < cfgSnap.savedDeviceCount; ++sv) {
                if (_stricmp(cfgSnap.savedDevices[sv].macStr, disc[i].macStr) == 0) {
                    dst.isSaved = 1u;
                    break;
                }
            }
        }

        for (int sv = 0; sv < cfgSnap.savedDeviceCount && outIdx < ANYLINK_IPC_MAX_DEVICES; ++sv) {
            bool dup = false;
            for (unsigned int e = 0u; e < outIdx; ++e) {
                if (_stricmp(outStatus->devices[e].macStr, cfgSnap.savedDevices[sv].macStr) == 0) {
                    dup = true;
                    break;
                }
            }
            if (dup) continue;

            AnyLinkIpcDevice& dst = outStatus->devices[outIdx++];
            _snprintf(dst.name, sizeof(dst.name) - 1, "%s", cfgSnap.savedDevices[sv].name);
            _snprintf(dst.macStr, sizeof(dst.macStr) - 1, "%s", cfgSnap.savedDevices[sv].macStr);
            ParseBtMacString(cfgSnap.savedDevices[sv].macStr, dst.bdAddr);
            dst.classOfDevice = cfgSnap.savedDevices[sv].classOfDevice;
            dst.rssi          = 0;
            const u8 savedKind = (cfgSnap.savedDevices[sv].kind != BT_KIND_UNKNOWN)
                ? cfgSnap.savedDevices[sv].kind
                : ClassifyBtDeviceKind(cfgSnap.savedDevices[sv].classOfDevice);
            dst.deviceKind    = savedKind;
            dst.isAudioDevice = (savedKind == BT_KIND_AUDIO) ? 1u : 0u;
            dst.isSaved       = 1u;
            dst.isConnected   = ((outStatus->connectedMac[0] != '\0' &&
                                  outStatus->connState != BT_CONN_IDLE &&
                                  outStatus->connState != BT_CONN_FAILED &&
                                  _stricmp(outStatus->connectedMac, cfgSnap.savedDevices[sv].macStr) == 0) ||
                                 BtHid_IsMacConnected(cfgSnap.savedDevices[sv].macStr) ||
                                 (bleConnMac[0] != '\0' && _stricmp(bleConnMac, cfgSnap.savedDevices[sv].macStr) == 0)) ? 1u : 0u;
        }

        outStatus->deviceCount = outIdx;
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outStatus;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_StartScan() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 || !g_btDriverPtr) {
            return 0u;
        }
        return g_btDriverPtr->StartBluetoothScan() ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_StopScan() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 || !g_btDriverPtr) {
            return 0u;
        }
        g_btDriverPtr->StopBluetoothScan();
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ConnectDevice(const char* macStr) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 ||
            !g_btDriverPtr || !macStr || !IsMemoryAddressValid(macStr)) {
            return 0u;
        }
        BtDiscoveredDevice dev;
        memset(&dev, 0, sizeof(dev));
        if (!ParseBtMacString(macStr, dev.bdAddr)) {
            return 0u;
        }
        _snprintf(dev.macStr, sizeof(dev.macStr) - 1, "%s", macStr);
        _snprintf(dev.name, sizeof(dev.name) - 1, "%s", macStr);
        dev.classOfDevice   = 0x240404u;
        dev.pageScanRepMode = 0x01u;
        dev.isAudioDevice   = true;

        bool foundInScan = false;
        BtDiscoveredDevice disc[kMaxBtScanDevices];
        int discCount = g_btDriverPtr->GetDiscoveredDevices(disc, kMaxBtScanDevices);
        for (int i = 0; i < discCount; ++i) {
            if (_stricmp(disc[i].macStr, macStr) == 0) {
                dev = disc[i];
                foundInScan = true;
                break;
            }
        }

        bool btAudioEnabled = true;
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            btAudioEnabled = g_cfg.btAudioEnabled;
            for (int sv = 0; sv < g_cfg.savedDeviceCount; ++sv) {
                if (_stricmp(g_cfg.savedDevices[sv].macStr, dev.macStr) == 0) {
                    if (g_cfg.savedDevices[sv].name[0] != '\0' && strcmp(dev.name, dev.macStr) == 0) {
                        _snprintf(dev.name, sizeof(dev.name) - 1, "%s", g_cfg.savedDevices[sv].name);
                    }
                    if (!foundInScan && g_cfg.savedDevices[sv].classOfDevice != 0u) {
                        dev.classOfDevice = g_cfg.savedDevices[sv].classOfDevice;
                        const u32 major = (dev.classOfDevice >> 8) & 0x1Fu;
                        dev.isAudioDevice = (major != 0x05u);
                    }
                    if (g_cfg.savedDevices[sv].hasLinkKey) {
                        g_btDriverPtr->SetStoredLinkKey(dev.bdAddr, g_cfg.savedDevices[sv].linkKey);
                    }
                    break;
                }
            }
            const u8 devKind = ClassifyBtDeviceKind(dev.classOfDevice);
            const bool isPeriph = ((dev.classOfDevice >> 8) & 0x1Fu) == 0x05u ||
                                  (devKind >= BT_KIND_GAMEPAD && devKind <= BT_KIND_MOUSE);
            g_btDriverPtr->SetSavedDeviceMeta(dev.bdAddr, dev.name, dev.classOfDevice, devKind);
            if (!isPeriph) {
                _snprintf(g_cfg.lastDeviceAddress, sizeof(g_cfg.lastDeviceAddress) - 1, "%s", dev.macStr);
            }
            UpsertSavedDeviceLocked(dev.macStr, dev.name, dev.classOfDevice, NULL);
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }

        // Si el audio BT esta desactivado en config.ini (bt_audio_enabled=0),
        // rechazar emparejamientos de dispositivos de audio. Los mandos HID no
        // se ven afectados.
        if (dev.isAudioDevice && !btAudioEnabled) {
            LogInfo("[BT] Audio Bluetooth desactivado (bt_audio_enabled=0); conexion de audio rechazada.");
            return 0u;
        }

        InterlockedExchange(&g_manualAudioDisconnect, 0);
        InterlockedExchange(&g_autoConnectReset, 1);
        return g_btDriverPtr->StartConnectDevice(dev) ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)macStr;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectDevice() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 || !g_btDriverPtr) {
            return 0u;
        }
        InterlockedExchange(&g_manualAudioDisconnect, 1);
        g_btDriverPtr->DisconnectActiveDevice();
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetVolume(unsigned long volumePercent) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        u8 vol = (volumePercent > 100u) ? 100u : static_cast<u8>(volumePercent);
        bool muted = false;
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.audioVolume = vol;
            muted = g_cfg.audioMuted;
            if (g_pipelinePtr) {
                g_pipelinePtr->Configure(vol, muted, g_cfg.micVolume, g_cfg.micEnabled, g_cfg.micMuted);
            }
            LeaveCriticalSection(&g_cfgLock);
        }
        if (g_audioCapturePtr) {
            g_audioCapturePtr->SetVolumeAndMute(vol, muted);
        }
        InterlockedExchange(&g_saveConfigRequested, 1);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)volumePercent;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetMute(unsigned long muted) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        bool isMuted = (muted != 0u);
        u8 vol = 40u;
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.audioMuted = isMuted;
            vol = g_cfg.audioVolume;
            if (g_pipelinePtr) {
                g_pipelinePtr->Configure(vol, isMuted, g_cfg.micVolume, g_cfg.micEnabled, g_cfg.micMuted);
            }
            LeaveCriticalSection(&g_cfgLock);
        }
        if (g_audioCapturePtr) {
            g_audioCapturePtr->SetVolumeAndMute(vol, isMuted);
        }
        InterlockedExchange(&g_saveConfigRequested, 1);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)muted;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_StartTestTone440Hz(unsigned long enable) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 || !g_btDriverPtr) {
            return 0u;
        }
        g_btDriverPtr->SetTestToneEnabled(enable != 0u);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)enable;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SaveConfig() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        InterlockedExchange(&g_saveConfigRequested, 1);
        // Escritura sincrona: el boton Guardar del Manager debe persistir
        // aunque el hilo monitor este ocupado o no haya dongle BT.
        if (!g_cfgLockInit) return 0u;
        AnyLinkConfig snap;
        EnterCriticalSection(&g_cfgLock);
        snap = g_cfg;
        LeaveCriticalSection(&g_cfgLock);
        InterlockedExchange(&g_saveConfigRequested, 0);
        InterlockedExchange(&g_cfgSaveLastChangeMs, 0);
        if (g_appsDir[0] == '\0') {
            ResolveAppsConfigDir(NULL, g_appsDir, sizeof(g_appsDir));
        }
        return SaveAnyLinkConfig(g_appsDir, snap) ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ForgetSavedDevice() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        if (g_btDriverPtr) {
            InterlockedExchange(&g_manualAudioDisconnect, 1);
            if (g_btDriverPtr->GetConnectionState() != 0) {
                g_btDriverPtr->DisconnectActiveDevice();
            }
            g_btDriverPtr->ClearStoredLinkKey();
        }
        BleHogp_SetBondDir(g_appsDir);
        BleHogp_ForgetAllBonds();
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.lastDeviceAddress[0] = '\0';
            g_cfg.savedDeviceCount = 0;
            memset(g_cfg.savedDevices, 0, sizeof(g_cfg.savedDevices));
            AnyLinkConfig snap = g_cfg;
            LeaveCriticalSection(&g_cfgLock);
            if (g_appsDir[0] == '\0') {
                ResolveAppsConfigDir(NULL, g_appsDir, sizeof(g_appsDir));
            }
            SaveAnyLinkConfig(g_appsDir, snap);
        }
        LogInfo("[BT] Dispositivo guardado y Link Key borrados por completo.");
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ForgetDeviceByMac(const char* macStr) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0 ||
            !macStr || !IsMemoryAddressValid(macStr) || macStr[0] == '\0') {
            return 0u;
        }
        if (g_btDriverPtr) {
            // Tambien un mando: antes solo se cortaba el audio y el olvidado seguia conectado.
            g_btDriverPtr->DisconnectByMac(macStr);
            u8 forgetAddr[6];
            if (ParseBtMacString(macStr, forgetAddr)) {
                g_btDriverPtr->ClearStoredLinkKeyFor(forgetAddr);
                g_btDriverPtr->ClearSavedDeviceMeta(forgetAddr);
            }
        }
        {
            u8 bleAddr[6];
            if (ParseBtMacString(macStr, bleAddr)) {
                BleHogp_SetBondDir(g_appsDir);
                BleHogp_ForgetBond(bleAddr);
            }
        }
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            int writeIdx = 0;
            for (int i = 0; i < g_cfg.savedDeviceCount; ++i) {
                if (_stricmp(g_cfg.savedDevices[i].macStr, macStr) != 0) {
                    if (writeIdx != i) {
                        g_cfg.savedDevices[writeIdx] = g_cfg.savedDevices[i];
                    }
                    ++writeIdx;
                }
            }
            for (int i = writeIdx; i < kMaxSavedBtDevices; ++i) {
                memset(&g_cfg.savedDevices[i], 0, sizeof(g_cfg.savedDevices[i]));
            }
            g_cfg.savedDeviceCount = writeIdx;
            if (_stricmp(g_cfg.lastDeviceAddress, macStr) == 0) {
                if (writeIdx > 0) {
                    _snprintf(g_cfg.lastDeviceAddress, sizeof(g_cfg.lastDeviceAddress) - 1,
                              "%s", g_cfg.savedDevices[0].macStr);
                    g_cfg.lastDeviceAddress[sizeof(g_cfg.lastDeviceAddress) - 1] = '\0';
                } else {
                    g_cfg.lastDeviceAddress[0] = '\0';
                }
            }
            AnyLinkConfig snap = g_cfg;
            LeaveCriticalSection(&g_cfgLock);
            if (g_appsDir[0] == '\0') {
                ResolveAppsConfigDir(NULL, g_appsDir, sizeof(g_appsDir));
            }
            SaveAnyLinkConfig(g_appsDir, snap);
        }
        LogInfo("[BT] Dispositivo olvidado (%s) y config.ini actualizado.", macStr);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)macStr;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetAudioProfileMode(unsigned long mode) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        u8 normalized = (mode == 1u) ? 1u : 0u;
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.audioProfileMode = normalized;
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        if (g_btDriverPtr) {
            g_btDriverPtr->SetAudioProfileMode(static_cast<int>(normalized));
        }
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)mode;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetWirelessStatus(struct AnyLinkWirelessStatus* outStatus) {
#ifdef _XBOX
    __try {
        if (!outStatus || !IsMemoryAddressValid(outStatus)) {
            return 0u;
        }
        memset(outStatus, 0, sizeof(AnyLinkWirelessStatus));
        outStatus->magic      = ANYLINK_IPC_MAGIC;
        outStatus->version    = ANYLINK_IPC_VERSION;
        outStatus->structSize = static_cast<unsigned int>(sizeof(AnyLinkWirelessStatus));

        AmpJackWirelessStatus ws;
        memset(&ws, 0, sizeof(ws));
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        AmpJack_GetWirelessStatus(ws);

        outStatus->attached = (ws.attached != 0) ? 1u : 0u;
        outStatus->ready = (ws.state == XA_LINK_READY) ? 1u : 0u;
        outStatus->state = static_cast<unsigned char>(ws.state);
        outStatus->vendorId = ws.vendorId;
        outStatus->productId = ws.productId;
        outStatus->xaState = ws.xaState;
        outStatus->lastError = ws.lastError;
        outStatus->firmwareSize = ws.firmwareSize;
        outStatus->clients = ws.clients;
        outStatus->controllerCount = (ws.clients > 4u) ? 4u : static_cast<unsigned char>(ws.clients);
        if (ws.vendorId == 0u && (ws.attached || ws.state != ANYLINK_WLS_NOT_CONNECTED)) {
            outStatus->vendorId = 0x045Eu;
        }
        memcpy(outStatus->mac, ws.mac, 6);
        if (ws.firmwareFile[0]) {
            _snprintf(outStatus->firmwareFile, sizeof(outStatus->firmwareFile) - 1u, "%s", ws.firmwareFile);
            outStatus->firmwareFile[sizeof(outStatus->firmwareFile) - 1u] = '\0';
        }
        const char* stateText = "No conectado";
        switch (outStatus->state) {
            case ANYLINK_WLS_DETECTED:   stateText = "Detectado"; break;
            case ANYLINK_WLS_FW_MISSING: stateText = "Firmware faltante"; break;
            case ANYLINK_WLS_FW_ERROR:   stateText = "Error FW"; break;
            case ANYLINK_WLS_READY:      stateText = "Listo"; break;
            default:                     stateText = "No conectado"; break;
        }
        _snprintf(outStatus->stateText, sizeof(outStatus->stateText) - 1u, "%s", stateText);
        outStatus->stateText[sizeof(outStatus->stateText) - 1u] = '\0';
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outStatus;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetUsbEnetStatus(struct AnyLinkUsbEnetStatus* outStatus) {
#ifdef _XBOX
    __try {
        if (!outStatus || !IsMemoryAddressValid(outStatus)) return 0u;
        memset(outStatus, 0, sizeof(AnyLinkUsbEnetStatus));
        outStatus->magic      = ANYLINK_IPC_MAGIC;
        outStatus->version    = ANYLINK_IPC_VERSION;
        outStatus->structSize = static_cast<unsigned int>(sizeof(AnyLinkUsbEnetStatus));
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) return 0u;

        bool configured = false;
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            configured = g_cfg.usbEthEnabled;
            LeaveCriticalSection(&g_cfgLock);
        }
        UsbEnet_SetConfigured(configured);

        UsbEnetRuntimeStatus st;
        memset(&st, 0, sizeof(st));
        UsbEnet_GetRuntimeStatus(st);
        outStatus->enabled = st.enabled;
        outStatus->configured = st.configured;
        outStatus->restartRequired = st.restartRequired;
        outStatus->attached = st.attached;
        outStatus->linkUp = st.linkUp;
        outStatus->fullDuplex = st.fullDuplex;
        outStatus->state = static_cast<unsigned char>(st.state);
        outStatus->speedMbps = st.speedMbps;
        outStatus->vendorId = st.vendorId;
        outStatus->productId = st.productId;
        outStatus->linkState = st.linkState;
        outStatus->rxBytes = st.rxBytes;
        outStatus->txBytes = st.txBytes;
        outStatus->rxPackets = st.rxPackets;
        outStatus->txPackets = st.txPackets;
        outStatus->errors = st.errors;
        outStatus->lastError = st.lastError;
        memcpy(outStatus->mac, st.mac, 6);
        _snprintf(outStatus->chipset, sizeof(outStatus->chipset) - 1u, "%s", st.chipset);
        _snprintf(outStatus->conflictFunction, sizeof(outStatus->conflictFunction) - 1u, "%s", st.conflictFunction);
        if (st.state == ANYLINK_ENET_HOOK_CONFLICT && st.conflictFunction[0]) {
            _snprintf(outStatus->stateText, sizeof(outStatus->stateText) - 1u,
                      "Conflicto de hook (%s)", st.conflictFunction);
        } else {
            _snprintf(outStatus->stateText, sizeof(outStatus->stateText) - 1u, "%s", st.stateText);
        }
        outStatus->stateText[sizeof(outStatus->stateText) - 1u] = '\0';
        outStatus->chipset[sizeof(outStatus->chipset) - 1u] = '\0';
        outStatus->conflictFunction[sizeof(outStatus->conflictFunction) - 1u] = '\0';
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outStatus;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbEthEnabled(unsigned long enabled) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) return 0u;
        const bool on = (enabled != 0u);
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.usbEthEnabled = on;
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        UsbEnet_SetConfigured(on); // se aplica en el proximo reinicio
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)enabled;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_ReloadFirmware(
    const char* hintAppsDir, char* outFoundPath, unsigned long outSize) {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) return 0u;
        if (outFoundPath && outSize > 0u) {
            if (!IsMemoryAddressValid(outFoundPath)) return 0u;
            outFoundPath[0] = '\0';
        }
        const char* safeHint = NULL;
        if (hintAppsDir && IsMemoryAddressValid(hintAppsDir) && hintAppsDir[0] != '\0') {
            safeHint = hintAppsDir;
        }
        if (!g_btDriverPtr) return 0u;
        return g_btDriverPtr->ReloadFirmware(safeHint, outFoundPath, static_cast<size_t>(outSize)) ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)hintAppsDir;
    (void)outFoundPath;
    (void)outSize;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_GetUsbAudioStatus(struct AnyLinkUsbAudioStatus* outStatus) {
#ifdef _XBOX
    __try {
        if (!outStatus || !IsMemoryAddressValid(outStatus)) {
            return 0u;
        }
        memset(outStatus, 0, sizeof(AnyLinkUsbAudioStatus));
        outStatus->magic      = ANYLINK_IPC_MAGIC;
        outStatus->version    = ANYLINK_IPC_VERSION;
        outStatus->structSize = static_cast<unsigned int>(sizeof(AnyLinkUsbAudioStatus));

        UsbAudioRuntimeStatus st;
        UsbAudio_GetStatus(st);
        outStatus->attached      = st.attached ? 1u : 0u;
        outStatus->ready         = st.ready ? 1u : 0u;
        outStatus->streaming     = st.streaming ? 1u : 0u;
        outStatus->hasMic        = st.hasMic ? 1u : 0u;
        outStatus->enabled       = st.enabled ? 1u : 0u;
        outStatus->micReady      = st.micReady ? 1u : 0u;
        outStatus->micMonitor    = UsbAudio_IsMicMonitor() ? 1u : 0u;
        outStatus->micLevel      = st.micLevel;
        outStatus->channelMode   = UsbAudio_GetChannelMode();
        outStatus->outputMode    = UsbAudio_GetOutputMode();
        outStatus->volumePercent = UsbAudio_GetVolume();
        outStatus->muted         = UsbAudio_IsMuted() ? 1u : 0u;
        outStatus->channels      = st.channels;
        outStatus->bitDepth      = st.bitDepth;
        outStatus->vendorId      = st.vid;
        outStatus->productId     = st.pid;
        outStatus->sampleRate    = st.sampleRate;
        outStatus->maxPacket     = st.maxPacket;
        outStatus->ifNum         = st.ifNum;
        outStatus->altSetting    = st.altSetting;
        outStatus->epAddr        = st.epAddr;
        outStatus->packetsSent   = st.packetsSent;
        outStatus->underruns     = st.underruns;
        outStatus->overruns      = st.overruns;
        outStatus->lastStatus    = st.lastStatus;
        _snprintf(outStatus->deviceName, sizeof(outStatus->deviceName) - 1, "%s", st.deviceName);
        _snprintf(outStatus->lastErrorText, sizeof(outStatus->lastErrorText) - 1, "%s", st.lastError);
        outStatus->deviceName[sizeof(outStatus->deviceName) - 1] = '\0';
        outStatus->lastErrorText[sizeof(outStatus->lastErrorText) - 1] = '\0';
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)outStatus;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetAudioOutputMode(unsigned long mode) {
#ifdef _XBOX
    __try {
        if (mode > 3u) return 0u;
        UsbAudio_SetOutputMode(static_cast<u8>(mode));
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.audioOutputMode = static_cast<u8>(mode);
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)mode;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbAudioVolume(unsigned long volumePercent) {
#ifdef _XBOX
    __try {
        if (volumePercent > 100u) volumePercent = 100u;
        UsbAudio_SetVolume(static_cast<u8>(volumePercent));
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.usbVolume = static_cast<u8>(volumePercent);
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)volumePercent;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbAudioMute(unsigned long muted) {
#ifdef _XBOX
    __try {
        UsbAudio_SetMute(muted != 0u);
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.usbMuted = (muted != 0u);
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)muted;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_PrepareExit() {
#ifdef _XBOX
    __try {
        if (InterlockedCompareExchange(&g_ipcReady, 0, 0) == 0) {
            return 0u;
        }
        LogInfo("[CLOUD-BC] PrepareExit (salida desde el Manager), titulo=0x%08X.",
                static_cast<unsigned>(InterlockedCompareExchange(&g_currentTitleId, 0, 0)));
        if (g_btDriverPtr) {
            g_btDriverPtr->SetTestToneEnabled(false);
            // Pause A2DP TX across title exit/load on both RGH and ABadAvatar
            // so rapid USB Bulk OUT & XAudio transitions cannot race image loading.
            g_btDriverPtr->PauseAudioForTitleExit(6000u);
        }
#if !ANYLINK_INCLUDE_USBDSEC
        // ABadAvatar + XeUnshackle: release the kernel MEC client while
        // XLaunchNewImage loads Aurora from USB (prevents black screen deadlock).
        // On RGH MEC remains registered cleanly without concurrent teardown races.
        if (g_audioCapturePtr && InterlockedCompareExchange(&g_safeModeActive, 0, 0) == 0 &&
            InterlockedCompareExchange(&g_cloudGamingModeActive, 0, 0) == 0) {
            g_audioCapturePtr->Shutdown();
            const DWORD resumeTick = AnyLink_NowMs() + 6200u;
            InterlockedExchange(&g_mecResumeAtTick, static_cast<LONG>(resumeTick ? resumeTick : 1u));
        }
        Sleep(250);
#else
        Sleep(120);
#endif
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetMicControl(unsigned long volumePercent, unsigned long muted) {
#ifdef _XBOX
    __try {
        u8 vol = (volumePercent > 100u) ? 100u : static_cast<u8>(volumePercent);
        const bool isMuted = (muted != 0u);
        bool micEnabled = true;
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.micVolume = vol;
            g_cfg.micMuted = isMuted;
            micEnabled = g_cfg.micEnabled;
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        Config_SetMicControl(vol, micEnabled, isMuted);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)volumePercent; (void)muted;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_DisconnectControllerMac(const char* macStr) {
#ifdef _XBOX
    __try {
        if (!macStr || !IsMemoryAddressValid(macStr) || macStr[0] == '\0' || !g_btDriverPtr) {
            return 0u;
        }
        return g_btDriverPtr->DisconnectByMac(macStr) ? 1u : 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)macStr;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetMicMonitor(unsigned long enabled) {
#ifdef _XBOX
    __try {
        UsbAudio_SetMicMonitor(enabled != 0u);
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)enabled;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_SetUsbChannelMode(unsigned long mode) {
#ifdef _XBOX
    __try {
        if (mode > 5u) return 0u;
        UsbAudio_SetChannelMode(static_cast<u8>(mode));
        if (g_cfgLockInit) {
            EnterCriticalSection(&g_cfgLock);
            g_cfg.usbChannelMode = static_cast<u8>(mode);
            LeaveCriticalSection(&g_cfgLock);
            InterlockedExchange(&g_saveConfigRequested, 1);
        }
        return 1u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)mode;
    return 0u;
#endif
}

extern "C" unsigned long ANYLINK_IPC_CALL AnyLink360_StartChannelTest(unsigned long msPerChannel) {
#ifdef _XBOX
    __try {
        if (UsbAudio_IsUsbRouteEnabled()) {
            UsbAudio_StartChannelTest(static_cast<u32>(msPerChannel ? msPerChannel : 600u));
            return 1u;
        }
        if (g_btDriverPtr) {
            g_btDriverPtr->StartTestTone(static_cast<u32>(msPerChannel ? msPerChannel : 600u));
            return 1u;
        }
        return 0u;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0u;
    }
#else
    (void)msPerChannel;
    return 0u;
#endif
}

#ifdef _XBOX
extern "C" BOOL WINAPI DllMain(HANDLE hModule, DWORD ulReason, LPVOID /*lpReserved*/) {
    if (ulReason == DLL_PROCESS_ATTACH) {
        HANDLE hThread = NULL;
        DWORD threadId = 0;
        ExCreateThread(
            &hThread,
            0x10000,
            &threadId,
            (PVOID)XapiThreadStartup,
            AnyLinkMonitorThread,
            hModule,
            0x02
        );
        if (hThread) {
            XSetThreadProcessor(hThread, 4);
            ResumeThread(hThread);
            CloseHandle(hThread);
        } else {
            InterlockedExchange(&g_mainDone, 1);
        }
    } else if (ulReason == DLL_PROCESS_DETACH) {
        g_running = false;
        InterlockedExchange(&g_shuttingDown, 1);
        InterlockedExchange(&g_ipcReady, 0);
        // Al volver de aqui el codigo desaparece de la memoria: hay que dar tiempo a retirar
        // los ganchos y el driver USB. Con limite, por si un hilo no responde.
        for (int i = 0; i < 100 && InterlockedCompareExchange(&g_mainDone, 0, 0) == 0; ++i) Sleep(50);
    }
    return TRUE;
}
#endif
