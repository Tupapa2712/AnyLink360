// SPDX-License-Identifier: GPL-3.0-or-later
#include "renderer.h"
#include "compact_ui.h"
#include "ipc_client.h"
#include "anylink_time.h"
#include "ui_audio.h"
#include "ui_msg.h"
#include "ftp_server.h"
#include "manager_update.h"
#include "manager_firmware.h"
#include "bt_status_label.h"
#include "manager_installer.h"
#include "report_qr.h"
#include "manager_speedtest.h"
#include "pad_screen.h"
#include "profile_screen.h"
#include "wizard_bt.h"
#include "wizard_wifi.h"
#include "backup_screen.h"
#include "device_screen.h"
#include "plugin_screen.h"
#include "../src/dev_restart.h"
#include "cloud_screen.h"
#include "manager_layout.h"
#include "../src/hid_parse.h"
#include "../src/gip_guitar_policy.h"
#include "../src/periph_profile.h"
#include "../src/wifi/wifi_ui_state.h"
#include "../src/wifi/wifi_frame.h"
#include "wifi_text.h"
#include "osk_view.h"
#include "../src/controller_layout.h"
#include "../src/mousehook/camera_file.h"

#include <xtl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>

#include "../src/build_id.h"

// Version del kernel para el informe de problema.
extern "C" {
    typedef struct _MGR_KRNL_VERSION { USHORT Major, Minor, Build, Qfe; } MGR_KRNL_VERSION;
    extern MGR_KRNL_VERSION* XboxKrnlVersion;
    extern volatile DWORD* XboxHardwareInfo;    // el primer campo son los Flags
}

typedef struct _ANSI_STRING_MGR {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_MGR, *PANSI_STRING_MGR;

extern "C" {
    HRESULT __stdcall ObCreateSymbolicLink(
        PANSI_STRING_MGR SymbolicLinkName,
        PANSI_STRING_MGR DeviceName
    );
    HRESULT __stdcall ObDeleteSymbolicLink(
        PANSI_STRING_MGR SymbolicLinkName
    );
}

static bool BtAdapterFirmwareMissing(const AnyLinkIpcStatus& st) {
    return ManagerBt_FirmwareMissing(st.btDiagValid != 0u, st.hciReady != 0u,
                                     st.btDiagFirmwareState, st.btDiagStatusText);
}

static BtAicFwState BtAicFirmware(const AnyLinkIpcStatus& st) {
    return ManagerBt_AicFirmware(st.btDiagValid != 0u, st.dongleConnected != 0u,
                                 st.btDiagFamily, st.btDiagStatusText);
}

// Hay algo que contar del adaptador: acoplado, o un AIC8800 sin su firmware.
static bool BtAdapterVisible(const AnyLinkIpcStatus& st) {
    return st.dongleConnected != 0u || BtAicFirmware(st) != BT_AIC_FW_NONE;
}

static const char* BtAdapterStatusLabel(const AnyLinkIpcStatus& st) {
    if (BtAicFirmware(st) == BT_AIC_FW_MISSING) {
        static char aicText[64]; // solo lo usa el hilo de la interfaz
        ManagerBt_FormatFirmwareMissing(MText(MT_BT_FW_MISSING), "AIC8800", aicText, sizeof(aicText));
        return aicText;
    }
    if (st.dongleConnected && BtAdapterFirmwareMissing(st)) {
        static char fwText[128]; // solo lo usa el hilo de la interfaz
        ManagerBt_FormatFirmwareMissing(MText(MT_BT_FW_MISSING), st.btDiagFirmwareFile,
                                        fwText, sizeof(fwText));
        return fwText;
    }
    if (st.btDiagValid && st.btDiagStatusText[0] != '\0') {
        static char stText[256];
        return UiPluginText(st.btDiagStatusText, stText, sizeof(stText));
    }
    if (!st.dongleConnected) return MText(MT_OFF);
    return st.hciReady ? MText(MT_READY) : MText(MT_INIT);
}

static bool BtAdapterStatusIsError(const AnyLinkIpcStatus& st) {
    if (BtAdapterFirmwareMissing(st) || BtAicFirmware(st) != BT_AIC_FW_NONE) return true;
    if (!st.btDiagValid || st.btDiagStatusText[0] == '\0') return false;
    if (strncmp(st.btDiagStatusText, "FIRMWARE MISSING", 16) == 0) return true;
    if (strncmp(st.btDiagStatusText, "FIRMWARE FAILED", 15) == 0) return true;
    if (strncmp(st.btDiagStatusText, "ERROR", 5) == 0) return true;
    if (strncmp(st.btDiagStatusText, "NO ADAPTER", 10) == 0) return true;
    return false;
}

static bool EnsureDriveLink(const char* driveName, const char* devPath) {
    char rootTest[32];
    _snprintf(rootTest, sizeof(rootTest) - 1, "%s\\", driveName);
    rootTest[sizeof(rootTest) - 1] = '\0';
    DWORD attrs = GetFileAttributesA(rootTest);
    if (attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
        return true;
    }
    char linkBuf[32];
    char devBuf[64];
    _snprintf(linkBuf, sizeof(linkBuf) - 1, "\\??\\%s", driveName);
    linkBuf[sizeof(linkBuf) - 1] = '\0';
    _snprintf(devBuf, sizeof(devBuf) - 1, "%s", devPath);
    devBuf[sizeof(devBuf) - 1] = '\0';
    ANSI_STRING_MGR linkStr = { (USHORT)strlen(linkBuf), (USHORT)(strlen(linkBuf) + 1), linkBuf };
    ANSI_STRING_MGR devStr  = { (USHORT)strlen(devBuf),  (USHORT)(strlen(devBuf) + 1),  devBuf };
    ObDeleteSymbolicLink(&linkStr);
    ObCreateSymbolicLink(&linkStr, &devStr);
    attrs = GetFileAttributesA(rootTest);
    if (attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u) {
        return true;
    }
    ObDeleteSymbolicLink(&linkStr);
    return false;
}

// Resuelve una ruta de launch.ini probando tal cual y, si el alias de unidad
// (Usb:\\ / Hdd:\\) no existe en este proceso, traduciendolo a Usb0:/Hdd1:.
// Devuelve true solo si el archivo existe y deja en out la ruta que hay que usar.
static bool ResolveExistingLaunchPath(const char* in, char* out, size_t outCap) {
    if (!in || !in[0] || !out || outCap < 2u) return false;
    _snprintf(out, outCap - 1u, "%s", in);
    out[outCap - 1u] = '\0';
    FILE* f = fopen(out, "rb");
    if (f) { fclose(f); return true; }

    char mapped[260];
    mapped[0] = '\0';
    if (_strnicmp(in, "Usb:\\", 5u) == 0 || _strnicmp(in, "Usb:/", 5u) == 0) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Usb0:\\%s", in + 5);
    } else if (_strnicmp(in, "Hdd:\\", 5u) == 0 || _strnicmp(in, "Hdd:/", 5u) == 0) {
        _snprintf(mapped, sizeof(mapped) - 1u, "Hdd1:\\%s", in + 5);
    }
    mapped[sizeof(mapped) - 1u] = '\0';
    if (mapped[0] != '\0') {
        FILE* g = fopen(mapped, "rb");
        if (g) {
            fclose(g);
            _snprintf(out, outCap - 1u, "%s", mapped);
            out[outCap - 1u] = '\0';
            return true;
        }
    }
    return false;
}

void ManagerLog(const char* fmt, ...) {
    if (!fmt) return;
    static char s_logPath[260] = "";
    static bool s_rotated = false;
    static volatile LONG s_busy = 0;

    // Guard de reentrancia: AnyLinkUpdate_GetManagerPath() puede registrar su
    // propia linea de log; sin este guard ManagerLog se llamaria a si mismo
    // antes de fijar s_logPath (recursion infinita / stack overflow al abrir).
    if (InterlockedCompareExchange(&s_busy, 1, 0) != 0) return;

    __try {
        if (s_logPath[0] == '\0') {
            // Crear espejos de unidad antes de resolver la carpeta del Manager
            // (las rutas normalizadas pueden usar Hdd1:/Usb0:..).
            __try {
                EnsureDriveLink("Hdd1:", "\\Device\\Harddisk0\\Partition1");
                EnsureDriveLink("Hdd:",  "\\Device\\Harddisk0\\Partition1");
                EnsureDriveLink("Usb0:", "\\Device\\Mass0");
                EnsureDriveLink("Usb1:", "\\Device\\Mass1");
                EnsureDriveLink("Usb2:", "\\Device\\Mass2");
                EnsureDriveLink("Usb3:", "\\Device\\Mass3");
                if (!EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuSfc")) {
                    EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuMmcStorage");
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
            }

            char runningPath[260];
            runningPath[0] = '\0';
            __try {
                if (!AnyLinkUpdate_GetManagerPath(runningPath, sizeof(runningPath))) {
                    runningPath[0] = '\0';
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                runningPath[0] = '\0';
            }
            if (runningPath[0] != '\0') {
                char dir[260];
                size_t n = strlen(runningPath);
                while (n > 0 && runningPath[n - 1] != '\\' && runningPath[n - 1] != '/') --n;
                if (n > 0 && n < sizeof(dir)) {
                    memcpy(dir, runningPath, n);
                    dir[n] = '\0';
                    while (n > 1 && (dir[n - 1] == '\\' || dir[n - 1] == '/')) dir[--n] = '\0';
                    char ownLog[300];
                    _snprintf(ownLog, sizeof(ownLog) - 1, "%s\\manager.log", dir);
                    ownLog[sizeof(ownLog) - 1] = '\0';
                    FILE* own = fopen(ownLog, "a");
                    if (own) {
                        fclose(own);
                        _snprintf(s_logPath, sizeof(s_logPath) - 1, "%s", ownLog);
                        s_logPath[sizeof(s_logPath) - 1] = '\0';
                    }
                }
            }
            if (s_logPath[0] == '\0') {
                // Preparar espejos de unidad solo dentro de __try.
                EnsureDriveLink("Hdd1:", "\\Device\\Harddisk0\\Partition1");
                EnsureDriveLink("Hdd:",  "\\Device\\Harddisk0\\Partition1");
                EnsureDriveLink("Usb0:", "\\Device\\Mass0");
                EnsureDriveLink("Usb1:", "\\Device\\Mass1");
                EnsureDriveLink("Usb2:", "\\Device\\Mass2");
                EnsureDriveLink("Usb3:", "\\Device\\Mass3");
                if (!EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuSfc")) {
                    EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuMmcStorage");
                }
                static const char* kDriveDirs[] = {
                    "Hdd1:\\Apps",
                    "Hdd1:\\Apps\\AnyLink 360",
                    "Hdd1:\\Apps\\AnyLink 360 Manager",
                    "Usb0:\\Apps",
                    "Usb0:\\Apps\\AnyLink 360",
                    "Usb0:\\Apps\\AnyLink 360 Manager",
                    "Usb1:\\Apps",
                    "Usb1:\\Apps\\AnyLink 360",
                    "Usb1:\\Apps\\AnyLink 360 Manager",
                    "Usb2:\\Apps",
                    "Usb2:\\Apps\\AnyLink 360",
                    "Usb3:\\Apps",
                    "Usb3:\\Apps\\AnyLink 360",
                    "IntMu:\\Apps",
                    "IntMu:\\Apps\\AnyLink 360"
                };
                for (size_t d = 0; d < sizeof(kDriveDirs) / sizeof(kDriveDirs[0]); ++d) {
                    CreateDirectoryA(kDriveDirs[d], NULL);
                }
            }
            if (s_logPath[0] == '\0') {
                static const char* kPaths[] = {
                    "game:\\manager.log",
                    "Hdd1:\\Apps\\AnyLink 360 Manager\\manager.log",
                    "Hdd1:\\Apps\\AnyLink 360\\manager.log",
                    "Usb0:\\Apps\\AnyLink 360 Manager\\manager.log",
                    "Usb0:\\Apps\\AnyLink 360\\manager.log",
                    "Usb1:\\Apps\\AnyLink 360 Manager\\manager.log",
                    "Usb1:\\Apps\\AnyLink 360\\manager.log",
                    "Usb2:\\Apps\\AnyLink 360\\manager.log",
                    "Usb3:\\Apps\\AnyLink 360\\manager.log",
                    "IntMu:\\Apps\\AnyLink 360\\manager.log"
                };
                for (size_t i = 0; s_logPath[0] == '\0' && i < sizeof(kPaths) / sizeof(kPaths[0]); ++i) {
                    FILE* probe = fopen(kPaths[i], "a");
                    if (probe) {
                        fclose(probe);
                        _snprintf(s_logPath, sizeof(s_logPath) - 1, "%s", kPaths[i]);
                        s_logPath[sizeof(s_logPath) - 1] = '\0';
                    }
                }
            }
            if (s_logPath[0] == '\0') {
                InterlockedExchange(&s_busy, 0);
                return;
            }
        }

        if (!s_rotated) {
            s_rotated = true;
            FILE* pr = fopen(s_logPath, "rb");
            if (pr) {
                fseek(pr, 0, SEEK_END);
                const long sz = ftell(pr);
                fclose(pr);
                if (sz > 131072L) {
                    char oldPath[272];
                    _snprintf(oldPath, sizeof(oldPath) - 1, "%s.old", s_logPath);
                    oldPath[sizeof(oldPath) - 1] = '\0';
                    remove(oldPath);
                    rename(s_logPath, oldPath);
                }
            }
        }

        char msg[512];
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf(msg, sizeof(msg) - 1, fmt, ap);
        va_end(ap);
        msg[sizeof(msg) - 1] = '\0';

        FILE* f = fopen(s_logPath, "a");
        if (f) {
            fprintf(f, "[%lu] %s\n", static_cast<unsigned long>(AnyLink_NowMs()), msg);
            fflush(f);
            fclose(f);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    InterlockedExchange(&s_busy, 0);
}

namespace {

enum AppScreen {
    SCREEN_HUB = 0,
    SCREEN_BLUETOOTH = 1,
    SCREEN_AUDIO = 2,
    SCREEN_DIAG = 3,
    SCREEN_CONFIG = 4,
    SCREEN_USB_AUDIO = 5,
    SCREEN_CONTROLS = 6,
    SCREEN_REMAP = 7,
    SCREEN_TESTER = 8,
    SCREEN_KBM = 9,
    SCREEN_ANALOG = 10,
SCREEN_LAYOUTS = 11,
SCREEN_EXCEPTIONS = 12,
SCREEN_UPDATE = 13,
SCREEN_FIRMWARE = 14,
SCREEN_SPEEDTEST = 15,
    SCREEN_INSTALLER = 16,
    SCREEN_MOUSEHOOK = 17,
    SCREEN_DEVREPORT = 18,
    SCREEN_PERIPH = 19,
    SCREEN_ADVSET = 20,     // ajustes avanzados de config.ini
    SCREEN_REPORT = 21,     // informe de problema con QR
    SCREEN_WIFI = 22,
    SCREEN_PADS = 23,       // mandos de Wii y GameCube, y origen del mapeo
    SCREEN_PADWIZ = 24,     // asistente de mapeo
    SCREEN_PROFILES = 25,   // perfiles por juego
    SCREEN_BTWIZ = 26,      // asistente de emparejar
    SCREEN_WIWIZ = 27,      // asistente de Wi-Fi
    SCREEN_BACKUP = 28,     // respaldo y restauracion, dentro de Configuracion
    SCREEN_CLOUD = 29,      // modo Cloud, dentro de Configuracion
    SCREEN_DEVICES = 30,    // reiniciar dispositivos, dentro de Configuracion
    SCREEN_PLUGINS = 31     // plugins de launch.ini o pploader.ini, dentro de Configuracion
};

static DWORD WithAlpha(DWORD col, DWORD a) {
    if (a > 255u) a = 255u;
    return (col & 0x00FFFFFFu) | (a << 24);
}

static bool CheckPluginFileOnDisk() {
    // Priorizar la misma unidad donde corre el Manager/plugin activo.
    char managerPath[260];
    if (AnyLinkUpdate_GetManagerPath(managerPath, sizeof(managerPath)) && managerPath[0]) {
        char drive[16];
        const char* colon = strchr(managerPath, ':');
        if (colon) {
            size_t n = static_cast<size_t>(colon - managerPath) + 1u;
            if (n >= 3u && n < sizeof(drive)) {
                memcpy(drive, managerPath, n);
                drive[n] = '\0';
                static const char* const kRel[] = {
                    "\\Plugins\\AnyLink360.xex",
                    "\\AnyLink360.xex",
                    "\\Apps\\AnyLink 360\\AnyLink360.xex",
                    "\\PeerPressure\\AnyLink360.xex",
                    "\\PeerPressure\\AnyLink360_PeerPressure.xex"
                };
                for (size_t i = 0; i < sizeof(kRel) / sizeof(kRel[0]); ++i) {
                    char p[260];
                    _snprintf(p, sizeof(p) - 1, "%s%s", drive, kRel[i]);
                    p[sizeof(p) - 1] = '\0';
                    DWORD attrs = GetFileAttributesA(p);
                    if (attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u) return true;
                }
            }
        }
    }
    static const char* kPaths[] = {
        "Hdd:\\Plugins\\AnyLink360.xex",
        "Hdd1:\\Plugins\\AnyLink360.xex",
        "Usb0:\\Plugins\\AnyLink360.xex",
        "Usb1:\\Plugins\\AnyLink360.xex",
        "Usb2:\\Plugins\\AnyLink360.xex",
        "Usb3:\\Plugins\\AnyLink360.xex",
        "Hdd:\\AnyLink360.xex",
        "Hdd1:\\AnyLink360.xex",
        "Usb0:\\AnyLink360.xex",
        "Usb1:\\AnyLink360.xex",
        "Usb2:\\AnyLink360.xex",
        "Usb3:\\AnyLink360.xex",
        "IntMu:\\Plugins\\AnyLink360.xex",
        "IntMu:\\AnyLink360.xex"
    };
    for (int i = 0; i < (int)(sizeof(kPaths) / sizeof(kPaths[0])); ++i) {
        DWORD attrs = GetFileAttributesA(kPaths[i]);
        if (attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u) {
            return true;
        }
    }
    return false;
}

static void EnsureAllDrives() {
    EnsureDriveLink("Hdd1:", "\\Device\\Harddisk0\\Partition1");
    EnsureDriveLink("Hdd:",  "\\Device\\Harddisk0\\Partition1");
    EnsureDriveLink("Usb0:", "\\Device\\Mass0");
    EnsureDriveLink("Usb1:", "\\Device\\Mass1");
    EnsureDriveLink("Usb2:", "\\Device\\Mass2");
    EnsureDriveLink("Usb3:", "\\Device\\Mass3");
    if (!EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuSfc")) {
        EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuMmcStorage");
    }
}

struct InputState {
    bool up;
    bool down;
    bool left;
    bool right;
    bool pressA;
    bool pressB;
    bool pressX;
    bool pressY;
    bool pressLB;
    bool pressRB;
    bool startHeld;
    bool backHeld;
};

DWORD g_colBgTop      = D3DCOLOR_ARGB(255, 2, 16, 4);
DWORD g_colBgBot      = D3DCOLOR_ARGB(255, 8, 43, 11);
DWORD g_colLimeTop    = D3DCOLOR_ARGB(255, 194, 238, 42);
DWORD g_colLimeBot    = D3DCOLOR_ARGB(255, 127, 181, 20);
DWORD g_colTextDark   = D3DCOLOR_ARGB(255, 13, 31, 6);
DWORD g_colTextLight  = D3DCOLOR_ARGB(255, 225, 252, 205);
DWORD g_colTextDim    = D3DCOLOR_ARGB(255, 172, 232, 162);
DWORD g_colPanelTop   = D3DCOLOR_ARGB(215, 12, 54, 18);
DWORD g_colPanelBot   = D3DCOLOR_ARGB(230, 5, 26, 9);
DWORD g_colPanelEdge  = D3DCOLOR_ARGB(220, 62, 196, 68);
DWORD g_colPanelSheen = D3DCOLOR_ARGB(70, 175, 255, 140);

// Temas del Manager: 0 verde (defecto), 1 azul, 2 rojo, 3 naranja, 4 morado.
void ApplyTheme(int theme) {
    switch (theme) {
        case 1: // azul
            g_colBgTop      = D3DCOLOR_ARGB(255, 2, 10, 28);
            g_colBgBot      = D3DCOLOR_ARGB(255, 6, 30, 62);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 90, 190, 255);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 40, 120, 225);
            g_colTextDark   = D3DCOLOR_ARGB(255, 6, 14, 28);
            g_colTextLight  = D3DCOLOR_ARGB(255, 215, 240, 255);
            g_colTextDim    = D3DCOLOR_ARGB(255, 165, 208, 245);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 10, 38, 74);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 4, 18, 38);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 70, 160, 245);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 150, 210, 255);
            break;
        case 2: // rojo
            g_colBgTop      = D3DCOLOR_ARGB(255, 26, 4, 5);
            g_colBgBot      = D3DCOLOR_ARGB(255, 58, 8, 10);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 255, 96, 82);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 200, 40, 32);
            g_colTextDark   = D3DCOLOR_ARGB(255, 30, 5, 5);
            g_colTextLight  = D3DCOLOR_ARGB(255, 255, 220, 215);
            g_colTextDim    = D3DCOLOR_ARGB(255, 248, 190, 182);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 66, 14, 14);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 30, 5, 7);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 235, 78, 64);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 255, 170, 160);
            break;
        case 3: // naranja
            g_colBgTop      = D3DCOLOR_ARGB(255, 26, 13, 2);
            g_colBgBot      = D3DCOLOR_ARGB(255, 60, 30, 6);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 255, 178, 60);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 220, 112, 20);
            g_colTextDark   = D3DCOLOR_ARGB(255, 32, 16, 2);
            g_colTextLight  = D3DCOLOR_ARGB(255, 255, 238, 210);
            g_colTextDim    = D3DCOLOR_ARGB(255, 250, 214, 170);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 68, 34, 8);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 32, 16, 4);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 245, 155, 45);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 255, 215, 150);
            break;
        case 4: // morado
            g_colBgTop      = D3DCOLOR_ARGB(255, 16, 5, 26);
            g_colBgBot      = D3DCOLOR_ARGB(255, 40, 12, 58);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 198, 120, 255);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 135, 55, 210);
            g_colTextDark   = D3DCOLOR_ARGB(255, 20, 6, 30);
            g_colTextLight  = D3DCOLOR_ARGB(255, 240, 224, 255);
            g_colTextDim    = D3DCOLOR_ARGB(255, 218, 195, 245);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 46, 16, 66);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 22, 6, 32);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 180, 100, 240);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 225, 180, 255);
            break;
        default: // verde
            g_colBgTop      = D3DCOLOR_ARGB(255, 2, 16, 4);
            g_colBgBot      = D3DCOLOR_ARGB(255, 8, 43, 11);
            g_colLimeTop    = D3DCOLOR_ARGB(255, 194, 238, 42);
            g_colLimeBot    = D3DCOLOR_ARGB(255, 127, 181, 20);
            g_colTextDark   = D3DCOLOR_ARGB(255, 13, 31, 6);
            g_colTextLight  = D3DCOLOR_ARGB(255, 225, 252, 205);
            g_colTextDim    = D3DCOLOR_ARGB(255, 172, 232, 162);
            g_colPanelTop   = D3DCOLOR_ARGB(215, 12, 54, 18);
            g_colPanelBot   = D3DCOLOR_ARGB(230, 5, 26, 9);
            g_colPanelEdge  = D3DCOLOR_ARGB(220, 62, 196, 68);
            g_colPanelSheen = D3DCOLOR_ARGB(70, 175, 255, 140);
            break;
    }
}

static float LerpF(float a, float b, float t) {
    return a + (b - a) * t;
}

static float ClampF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static float EaseOutCubic(float t) {
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}

// Suavizado exponencial independiente del framerate (estable a 30/60 fps).
static float DampF(float current, float target, float dt, float response) {
    if (dt <= 0.0f) return current;
    const float a = 1.0f - expf(-response * dt);
    return current + (target - current) * ClampF(a, 0.0f, 1.0f);
}

static DWORD LerpColorARGB(DWORD c0, DWORD c1, float t) {
    if (t <= 0.0f) return c0;
    if (t >= 1.0f) return c1;
    int a = static_cast<int>(LerpF(static_cast<float>((c0 >> 24) & 0xFF), static_cast<float>((c1 >> 24) & 0xFF), t));
    int r = static_cast<int>(LerpF(static_cast<float>((c0 >> 16) & 0xFF), static_cast<float>((c1 >> 16) & 0xFF), t));
    int g = static_cast<int>(LerpF(static_cast<float>((c0 >> 8)  & 0xFF), static_cast<float>((c1 >> 8)  & 0xFF), t));
    int b = static_cast<int>(LerpF(static_cast<float>(c0 & 0xFF),         static_cast<float>(c1 & 0xFF),         t));
    return D3DCOLOR_ARGB(a, r, g, b);
}

static const char* ConnStateToText(unsigned int st) {
    switch (st) {
        case 0: return MText(MT_STATE_IDLE);
        case 1: return MText(MT_STATE_CONNECTING_ACL);
        case 2: return MText(MT_STATE_ACL_CONNECTED);
        case 3:
        case 4: return MText(MT_STATE_OPENING_L2CAP);
        case 5:
        case 6: return MText(MT_STATE_NEGOTIATING_AVDTP);
        case 7: return MText(MT_STATUS_A2DP_ACTIVE);
        case 8: return MText(MT_STATUS_LINK_ERROR);
        case 9: return MText(MT_STATE_HFP_ACTIVE);
        default: return MText(MT_STATE_UNKNOWN);
    }
}

enum WifiPage { WIFI_PAGE_MAIN = 0, WIFI_PAGE_SAVED, WIFI_PAGE_NET };

enum WifiRow {
    WIFI_ROW_ENABLE = 0, WIFI_ROW_ADAPTER, WIFI_ROW_COUNTRY, WIFI_ROW_TETHER, WIFI_ROW_SAVED, WIFI_ROW_SCAN, WIFI_ROW_HIDDEN,
    WIFI_ROW_JOIN, WIFI_ROW_AUTO, WIFI_ROW_SECURITY, WIFI_ROW_PASS, WIFI_ROW_FORGET,
    WIFI_ROW_NET            // + posicion en la lista
};

static const int kWifiNets = 24;

// KB_OPENING y KB_OPEN: teclado de la consola. KB_OWN: el propio (osk.h).
enum KeyboardState { KB_IDLE = 0, KB_OPENING, KB_OPEN, KB_RELEASE, KB_OWN };

// Para que se pidio el texto: lo reparte KeyboardDone.
enum TextPurpose { TEXT_WIFI_SSID = 0, TEXT_WIFI_PASS, TEXT_PROFILE_NAME, TEXT_PROFILE_ID,
                   TEXT_WIZ_SSID, TEXT_WIZ_PASS, TEXT_BACKUP_PHRASE };

class ManagerApp {
public:
    ManagerApp()
        : m_ui(m_renderer),
          m_promptCount(0),
          m_promptsKept(false),
          m_aspectPref(MANAGER_ASPECT_AUTO),
          m_largeText(false),
          m_screenTrial(false),
          m_trialAspect(MANAGER_ASPECT_AUTO),
          m_trialLarge(false),
          m_trialMs(0u),
          m_videoPollMs(0u),
          m_screen(SCREEN_HUB),
          m_lastSubScreen(SCREEN_BLUETOOTH),
          m_hubIndex(0),
          m_btCursor(0),
          m_btScroll(0),
          m_btLinkCount(0),
          m_btLinkMs(0u),
          m_audioCursor(0),
          m_usbAudioCursor(0),
          m_diagScroll(0),
          m_devRepCursor(0),
          m_devRepScroll(0),
          m_devRepPollMs(0),
          m_cfgCursor(0),
          m_running(true),
          m_attached(false),
          m_timeSec(0.0f),
          m_subLerp(0.0f),
          m_listKick(0.0f),
          m_vuLeftSmooth(0.0f),
          m_vuRightSmooth(0.0f),
          m_vuMicSmooth(0.0f),
          m_vuLeftPeak(0.0f),
          m_vuRightPeak(0.0f),
          m_vuMicPeak(0.0f),
          m_vuPeakHoldL(0.0f),
          m_vuPeakHoldR(0.0f),
          m_vuPeakHoldMic(0.0f),
          m_toastTimer(0.0f),
          m_logLineCount(0),
          m_activePlayer(0),
          m_prevHidFallbackBtns(0),
          m_prevHidFallbackDir(0),
          m_dirRepeatTimer(0.0f),
          m_localVolPercent(40),
          m_localMuted(false),
          m_localToneActive(false),
          m_localMicMonitor(false),
          m_startHeld(false),
          m_backHeld(false),
          m_playerComboHold(0.0f),
          m_localProfileMode(0),
          m_localUsbVolPercent(80),
          m_localUsbMuted(false),
          m_localOutputMode(0),
          m_localChannelMode(0),
          m_controlsCursor(0),
          m_controlsScroll(0),
          m_mousehookCursor(0),
          m_mousehookScroll(0),
          m_mhPollMs(0),
          m_mhList(false),
          m_mhListCursor(0),
          m_mhListScroll(0),
          m_kbmCursor(0),
          m_kbmScroll(0),
          m_kbmWizard(0),
          m_kbmWizardStep(0),
          m_kbmKeySeq(0),
          m_kbmMouseSeq(0),
          m_kbmStepStart(0),
          m_kbmProfileCount(0),
          m_kbmTargetCount(0),
          m_kbmTargetCursor(0),
          m_localHidEnabled(false),
          m_localHidGeneric(false),
          m_localHidKbm(false),
          m_localHidInject(true),
          m_localGuidePanel(true),
          m_lang(0),
          m_theme(0),
          m_advancedMode(false),
          m_ds4Audio(false),
          m_fwPluginChecked(false),
          m_fwPluginOk(false),
          m_fwVerifyTriggered(false),
          m_fwLocalCount(0u),
          m_fwLocalHasRtl(false),
          m_vibrationScale(100),
          m_impulseTriggers(true),
          m_rb4Ok(false),
          m_cloudGamingMode(false),
          m_cloudExitFix(false),
          m_cloudRestartPending(false),
          m_cloudState(0ul),
          m_remapCursor(0),
          m_remapScroll(0),
          m_captureActive(false),
          m_captureTarget(0),
          m_captureBaseline(0),
          m_captureStart(0),
          m_guideSuppressed(false),
          m_wizardActive(false),
          m_wizardCancelHold(0.0f),
          m_wizardStep(0),
          m_wizardStepStart(0),
          m_wizardWaitRelease(false),
          m_wizardReleaseMask(0),
          m_wizardBestDelta(0),
          m_wizardBestAxis(-1),
          m_prefsSyncedFromPlugin(false),
          m_pluginFileOnDisk(false),
          m_diagLastLogged(-1),
          m_ppRefreshTick(0),
          m_cfgScroll(0),
          m_advCursor(0),
          m_qrTex(NULL),
          m_kbConsole(false),
          m_kbBroken(false),
          m_sysListener(NULL),
          m_sysUiOpened(false),
          m_qrModules(0),
          m_qrSide(-1),
          m_reportSaved(false),
          m_perfFrames(0),
          m_perfSum(0.0f),
          m_perfMax(0.0f),
          m_perfLogMs(0),
          m_vibTimer(0.0f),
          m_vibPlayer(-1),
          m_testerPlayer(0),
          m_layoutPreview(0),
          m_padWizardMs(0),
          m_padWizardBack(SCREEN_CONTROLS),
          m_gameCount(0),
          m_testerHoldB(0.0f),
          m_testerHoldX(0.0f),
          m_testerHoldY(0.0f),
          m_testerTrigX(false),
          m_testerTrigY(false),
          m_trailLCount(0),
          m_trailRCount(0),
          m_trailLHead(0),
          m_trailRHead(0),
          m_trailLastMs(0),
          m_factoryConfirmTick(0),
          m_excCursor(0),
          m_excScroll(0),
          m_titleExcCount(0),
          m_titleSeenCount(0),
          m_lsToDpad(false) {
        memset(&m_status, 0, sizeof(m_status));
        m_bridge.app = this;
        m_profileBridge.app = this;
        m_btHost.app = this;
        m_wiHost.app = this;
        m_backupHost.app = this;
        m_cloudHost.app = this;
        m_deviceHost.app = this;
        m_pluginHost.app = this;
        m_rebootMs = m_busyMs = 0u;
        m_soundsOn = true;
        m_soundVolume = UISND_VOLUME_DEFAULT;
        m_exitDash = DASH_AUTO;
        m_soundHeadset = false;
        m_padPorts = m_soundTaskMs = m_soundReady = m_soundFailed = 0u;
        memset(&m_usbStatus, 0, sizeof(m_usbStatus));
        memset(&m_hidStatus, 0, sizeof(m_hidStatus));
        memset(&m_wirelessStatus, 0, sizeof(m_wirelessStatus));
        memset(&m_usbEnetStatus, 0, sizeof(m_usbEnetStatus));
        memset(&m_remapExt, 0, sizeof(m_remapExt));
        memset(m_wizardAxisSrc, 0, sizeof(m_wizardAxisSrc));
        memset(m_wizardAxisInv, 0, sizeof(m_wizardAxisInv));
        memset(m_prevPadButtons, 0, sizeof(m_prevPadButtons));
        memset(m_prevPadDir, 0, sizeof(m_prevPadDir));
        ApplyTheme(0);
        m_pluginFileOnDisk = CheckPluginFileOnDisk();
        m_diagDetail[0] = '\0';
        memset(&m_pluginDiag, 0, sizeof(m_pluginDiag));
        memset(m_flags, 0, sizeof(m_flags));
        m_tether = 0u;
        m_safeBoot = 0u;
        m_safeBootSetting = 1;
        m_padsCursor = m_padsScroll = m_padsIndex = m_padsScope = 0;
        m_padsPollMs = 0u;
        memset(&m_padsInfo, 0, sizeof(m_padsInfo));
        m_reportText[0] = '\0';
        memset(&m_reportIn, 0, sizeof(m_reportIn));
        RefreshPluginDiag();
        memset(m_hubBarLerp, 0, sizeof(m_hubBarLerp));
        memset(m_rowLerp, 0, sizeof(m_rowLerp));
        memset(m_logLines, 0, sizeof(m_logLines));
        memset(m_titleExc, 0, sizeof(m_titleExc));
        memset(m_titleSeen, 0, sizeof(m_titleSeen));
        memset(&m_mousehookStatus, 0, sizeof(m_mousehookStatus));
        m_periphCursor = 0;
        m_periphScroll = 0;
        m_periphIndex = 0;
        m_periphScopeIndex = 0;
        m_periphCapRole = -1;
        m_periphCapPhase = 0;
        m_periphGear = 0;
        m_periphDirty = false;
        m_periphGearBase = 0;
        m_periphGearMs = 0;
        m_periphPollMs = 0;
        memset(&m_periphCap, 0, sizeof(m_periphCap));
        memset(&m_periphInfo, 0, sizeof(m_periphInfo));
        memset(&m_periphEdit, 0, sizeof(m_periphEdit));
        memset(&m_devRepInfo, 0, sizeof(m_devRepInfo));
        memset(m_devRepRows, 0, sizeof(m_devRepRows));
        memset(m_kbmProfiles, 0, sizeof(m_kbmProfiles));
        memset(m_kbmTargets, 0, sizeof(m_kbmTargets));
        m_toastText[0] = '\0';
        m_fwLocalDir[0] = '\0';
        m_fwPluginPath[0] = '\0';
        m_instStep = 0;
        m_instCursor = 0;
        m_instFromFirstRun = false;
        memset(&m_instOpts, 0, sizeof(m_instOpts));
        m_instOpts.removeSlots = 0u;
        memset(&m_instEnv, 0, sizeof(m_instEnv));
        m_instWarned = false;
        m_updCursor = 0;
        m_updTag = 0;
        m_updHack = -1;
        m_updResume = false;
        m_updNote = MT_COUNT;
        m_wifiPage = WIFI_PAGE_MAIN;
        m_wifiBack = WIFI_PAGE_MAIN;
        m_wifiCursor = 0;
        m_wifiScroll = 0;
        m_wifiMainCursor = 0;
        m_wifiPollMs = 0;
        m_wifiSeenCount = 0;
        m_wifiSavedCount = 0;
        m_wifiCountry = -1;
        m_wifiForgetMs = 0;
        m_wifiScanMs = 0;
        m_wifiScanGen = 0;
        m_wifiNotice = MT_COUNT;
        m_wifiNoticeMs = 0;
        memset(&m_wifiInfo, 0, sizeof(m_wifiInfo));
        memset(m_wifiSeen, 0, sizeof(m_wifiSeen));
        memset(m_wifiSaved, 0, sizeof(m_wifiSaved));
        memset(&m_wifiNet, 0, sizeof(m_wifiNet));
        memset(&m_wifiReq, 0, sizeof(m_wifiReq));
        memset(&m_kb, 0, sizeof(m_kb));
    }

    void Run() {
        ManagerLog("[MANAGER] Run enter");
        AnyLinkUpdate_Init();
        AnyLinkFirmware_Init();
        AnyLinkInstaller_Init();
        AnyLinkSpeedTest_Init();
        __try {
            char updateStartupMessage[320];
            updateStartupMessage[0] = '\0';
            if (!AnyLinkUpdate_ProcessStagedSelfUpdate(updateStartupMessage, sizeof(updateStartupMessage))) {
                char text[400];
                ManagerLog("[UPDATE] No se pudo aplicar la actualizacion pendiente: %s",
                           UiMsgLog(updateStartupMessage, text, sizeof(text)));
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ManagerLog("[UPDATE] Excepcion en actualizacion pendiente: 0x%08X",
                       static_cast<unsigned>(GetExceptionCode()));
        }
        {
            char mgrPath[260];
            mgrPath[0] = '\0';
            __try {
                if (!AnyLinkUpdate_GetManagerPath(mgrPath, sizeof(mgrPath))) mgrPath[0] = '\0';
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                mgrPath[0] = '\0';
            }
            ManagerLog("[MANAGER] paths manager=%s", mgrPath[0] ? mgrPath : "(unknown)");
            EnsureAllDrives();
            m_updResume = ManagerSet_HasPending(mgrPath);
        }
        ManagerLog("[MANAGER] video mode -> renderer Initialize");
        bool rendererOk = false;
        __try {
            ReadScreenSettings();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ManagerLog("[MANAGER] screen settings exception: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        }
        __try {
            rendererOk = m_renderer.Initialize();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ManagerLog("[MANAGER] renderer EXCEPTION: 0x%08X",
                       static_cast<unsigned>(GetExceptionCode()));
            rendererOk = false;
        }
        if (!rendererOk) {
            ManagerLog("[MANAGER] renderer init FAILED; returning");
            return;
        }
        ManagerLog("[MANAGER] renderer init OK %dx%d fonts/textures ready",
                   m_renderer.GetWidth(), m_renderer.GetHeight());
        __try {
            m_uiAudio.Initialize();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ManagerLog("[MANAGER] uiAudio exception: 0x%08X",
                       static_cast<unsigned>(GetExceptionCode()));
        }
        ReadSoundSettings();
        ReadExitSetting();
        ManagerLog("[MANAGER] sonidos: ui_sounds=%d ui_volume=%d listos=%d/%d wav_propios=%d", m_soundsOn ? 1 : 0, m_soundVolume,
                   m_uiAudio.Ready(), static_cast<int>(UISND_COUNT), m_uiAudio.UserFiles());

        LARGE_INTEGER freqLi, prevLi;
        freqLi.QuadPart = 0;
        prevLi.QuadPart = 0;
        QueryPerformanceFrequency(&freqLi);
        QueryPerformanceCounter(&prevLi);
        if (freqLi.QuadPart <= 0) freqLi.QuadPart = 50000000LL;

        m_attached = false;
        __try {
            m_attached = m_ipc.TryAttach() && m_ipc.PollStatus(m_status);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ManagerLog("[MANAGER] IPC exception: 0x%08X",
                       static_cast<unsigned>(GetExceptionCode()));
            m_attached = false;
        }
        ManagerLog("[MANAGER] IPC attach+ready=%d", m_attached ? 1 : 0);
        RefreshFlags();
        char safeBootWhy[256];
        if (SafeBootReason(safeBootWhy, sizeof(safeBootWhy))) ShowToast(safeBootWhy);
        if (m_attached) {
            SyncLocalFromStatus();
        } else {
            memset(&m_status, 0, sizeof(m_status));
            __try {
                int savedLang = -1;
                const bool needFirstRun = AnyLinkInstaller_CheckFirstRunNeeded(false, &savedLang);
                if (savedLang >= 0 && savedLang < ML_COUNT) {
                    m_lang = savedLang;
                    MSetLang(m_lang);
                }
                if (needFirstRun && !m_updResume) {
                    OpenInstallerWizard(true);
                }
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                ManagerLog("[MANAGER] FirstRun check exception: 0x%08X",
                           static_cast<unsigned>(GetExceptionCode()));
            }
        }

        ReadKeyboardSetting();
        m_sysListener = XNotifyCreateListener(XNOTIFY_SYSTEM);

        // Una actualizacion por terminar va antes que nada.
        if (m_updResume) OpenUpdate(ANYLINK_UPDATE_OP_RESUME);

        float ipcAccum = 0.0f;
        float attachAccum = 0.0f;

        __try {
            Ftp_Init();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ManagerLog("[MANAGER] Ftp_Init exception: 0x%08X",
                       static_cast<unsigned>(GetExceptionCode()));
        }
        bool firstFrameLogged = false;
        bool startupUpdateTriggered = false;

        while (m_running) {
            LARGE_INTEGER nowLi;
            QueryPerformanceCounter(&nowLi);
            float dt = static_cast<float>(nowLi.QuadPart - prevLi.QuadPart) / static_cast<float>(freqLi.QuadPart);
            prevLi = nowLi;
            if (dt < 0.001f) dt = 0.001f;
            if (dt > 0.05f)  dt = 0.05f;
            m_timeSec += dt;

            ipcAccum += dt;
            attachAccum += dt;
            if (!m_attached && attachAccum >= 1.0f) {
                attachAccum = 0.0f;
                m_pluginFileOnDisk = CheckPluginFileOnDisk();
                if (++m_ppRefreshTick >= 5) {   // cada ~5 s mientras no hay plugin
                    m_ppRefreshTick = 0;
                    RefreshPluginDiag();
                }
                m_attached = m_ipc.TryAttach() && m_ipc.PollStatus(m_status);
                if (m_attached) {
                    SyncLocalFromStatus();
                } else {
                    memset(&m_status, 0, sizeof(m_status));
                    m_prefsSyncedFromPlugin = false;
                }
            }
            if (m_attached && ipcAccum >= 0.05f) {
                ipcAccum = 0.0f;
                if (m_ipc.PollStatus(m_status)) {
                    SyncLocalFromStatus();
                    if (m_screen == SCREEN_BLUETOOTH && AnyLink_NowMs() - m_btLinkMs >= 250u) {
                        m_btLinkMs = AnyLink_NowMs();
                        m_btLinkCount = m_ipc.BtDevices(m_btLinks, static_cast<int>(ANYLINK_IPC_MAX_DEVICES));
                    }
                } else {
                    m_attached = false;
                    memset(&m_status, 0, sizeof(m_status));
                    m_prefsSyncedFromPlugin = false;
                }
            }

            InputState in;
            PollInput(dt, in);
            PollSystemUi();
            TickScreen();
            TickDevices();
            if (m_rebootMs != 0u) memset(&in, 0, sizeof(in));
            if (m_kb.state == KB_IDLE) HandleInput(in);     // con el teclado abierto manda la consola
            else if (m_kb.state == KB_OWN) TickOwnKeyboardSafe();
            else TickKeyboard();
            PollWifi();
            UpdatePadTester();
            UpdateTesterHolds(dt);
            m_btWiz.Tick(m_btHost);
            // Suprimir la Guia Xbox mientras se capturan botones de remapeo
            // (para que el boton Home/Guide se capture, no abra la Guia).
            {
                const bool wantSuppress = (m_screen == SCREEN_REMAP && (m_wizardActive || m_captureActive)) ||
                                          (m_screen == SCREEN_PADWIZ && m_padWizard.Running()) ||
                                          (m_screen == SCREEN_PROFILES && m_profiles.Testing()) ||
                                          (m_screen == SCREEN_BTWIZ && m_btWiz.OwnsGuide()) ||
                                          (m_screen == SCREEN_TESTER && m_padTester.OwnsGuide());
                if (wantSuppress != m_guideSuppressed) {
                    m_guideSuppressed = wantSuppress;
                    m_ipc.SetGuideSuppress(wantSuppress ? 1u : 0u);
                }
            }
            UpdateRemapCapture();
            UpdateKbmWizard();
            UpdateAnimations(dt);
            Ftp_Poll();
            TickSounds();
            // Lanzar comprobacion opcional de actualizacion DESPUES del primer frame
            // y de Ftp_Init() (XNet/WSA listos) para no retrasar ni afectar el arranque.
            if (firstFrameLogged && !startupUpdateTriggered && m_timeSec >= 1.5f &&
                !AnyLinkUpdate_IsBusy() && !AnyLinkUpdate_HasPendingLaunch()) {
                startupUpdateTriggered = true;
                unsigned long variant = 0ul;
                char path[260];
                path[0] = '\0';
                if (m_attached) {
                    m_ipc.GetPluginBuildVariant(variant);
                    m_ipc.GetPluginPath(path, sizeof(path));
                }
                AnyLinkInstaller_StartStartupUpdateCheck(path, variant);
            }
            {
                char launch[260];
                if (AnyLinkInstaller_TakeLaunch(launch, sizeof(launch))) AnyLinkUpdate_SetLaunch(launch);
            }
            if (AnyLinkUpdate_HasPendingLaunch()) {
                AnyLinkUpdate_LaunchPending();
            }
            {
                bool rendered = false;
                LARGE_INTEGER drawStart, drawEnd;
                QueryPerformanceCounter(&drawStart);
                __try {
                    Render();
                    QueryPerformanceCounter(&drawEnd);
                    TrackFrameCost(static_cast<float>(drawEnd.QuadPart - drawStart.QuadPart) * 1000.0f /
                                   static_cast<float>(freqLi.QuadPart));
                    rendered = true;
                } __except (EXCEPTION_EXECUTE_HANDLER) {
                    ManagerLog("[MANAGER] render EXCEPTION: 0x%08X",
                               static_cast<unsigned>(GetExceptionCode()));
                }
                if (!rendered) break;
                if (!firstFrameLogged) {
                    firstFrameLogged = true;
                    ManagerLog("[MANAGER] first frame");
                }
            }
        }

        ManagerLog("[MANAGER] loop exit");
        CloseKeyboard();
        if (m_screen == SCREEN_PROFILES) m_profiles.Flush(m_profileBridge);
        if (m_screen == SCREEN_BTWIZ) m_btWiz.Leave(m_btHost);
        if (m_screen == SCREEN_WIWIZ) m_wiWiz.Leave(m_wiHost);
        if (m_screen == SCREEN_BACKUP) m_backup.Leave(m_backupHost);
        BackupTask_Shutdown();
        NetProbe_Shutdown();
        if (m_sysListener) {
            CloseHandle(m_sysListener);
            m_sysListener = NULL;
        }
        AnyLinkSpeedTest_Shutdown();
        StopActiveVibration();
        if (m_guideSuppressed) {
            m_guideSuppressed = false;
            m_ipc.SetGuideSuppress(0u);
        }
        Ftp_Shutdown();
        m_uiAudio.Shutdown();
        m_padView.Release(m_renderer);
        m_renderer.ReleaseTexture(m_qrTex);
        m_renderer.Shutdown();

        // Leer Default= de launch.ini si existe, y respaldar con rutas comunes de Aurora.
        // Se recorren TODOS los launch.ini posibles y se usa el primer Default= que
        // apunte a un archivo existente (resolviendo alias Usb:\ / Hdd:\): antes se
        // tomaba el primero que apareciera aunque su destino no existiera, y se caia
        // al fallback de rutas fijas (otra copia de Aurora -> lista de juegos vacia).
        char launchDefault[260];
        launchDefault[0] = '\0';
        bool launchIniOnUsb = false;
        bool usbIniSeen = false;
        static const char* kLaunchIniPaths[] = {
            "Usb0:\\launch.ini",
            "Hdd1:\\launch.ini",
            "Hdd:\\launch.ini",
            "IntMu:\\launch.ini",
            "Usb1:\\launch.ini",
            "Usb2:\\launch.ini",
            "Usb3:\\launch.ini"
        };
        for (size_t li = 0; li < sizeof(kLaunchIniPaths) / sizeof(kLaunchIniPaths[0]) && launchDefault[0] == '\0'; ++li) {
            FILE* lf = fopen(kLaunchIniPaths[li], "rb");
            if (!lf) continue;
            if (li == 0u) usbIniSeen = true;
            char candidate[260];
            candidate[0] = '\0';
            char line[320];
            while (fgets(line, sizeof(line), lf)) {
                char* p = line;
                while (*p == ' ' || *p == '\t') ++p;
                if ((p[0] == 'D' || p[0] == 'd') &&
                    (p[1] == 'E' || p[1] == 'e') &&
                    (p[2] == 'F' || p[2] == 'f') &&
                    (p[3] == 'A' || p[3] == 'a') &&
                    (p[4] == 'U' || p[4] == 'u') &&
                    (p[5] == 'L' || p[5] == 'l') &&
                    (p[6] == 'T' || p[6] == 't')) {
                    p += 7;
                    while (*p == ' ' || *p == '\t') ++p;
                    if (*p == '=') {
                        ++p;
                        while (*p == ' ' || *p == '\t' || *p == '"') ++p;
                        char* e = p + strlen(p);
                        while (e > p && (e[-1] == '\r' || e[-1] == '\n' || e[-1] == ' ' || e[-1] == '\t' || e[-1] == '"')) --e;
                        *e = '\0';
                        if (p[0] != '\0') {
                            _snprintf(candidate, sizeof(candidate) - 1, "%s", p);
                            candidate[sizeof(candidate) - 1] = '\0';
                            break;
                        }
                    }
                }
            }
            fclose(lf);
            if (candidate[0] == '\0') continue;
            char resolved[260];
            if (ResolveExistingLaunchPath(candidate, resolved, sizeof(resolved))) {
                _snprintf(launchDefault, sizeof(launchDefault) - 1, "%s", resolved);
                launchDefault[sizeof(launchDefault) - 1] = '\0';
                launchIniOnUsb = (li == 0u);
            }
        }
        if (launchIniOnUsb == false && usbIniSeen) {
            // Aunque el Default no haya resuelto, ABadAvatar usa el USB de arranque:
            // que el fallback busque primero la Aurora de Usb0.
            launchIniOnUsb = true;
        }

        // En BadUpdate/XeUnshackle el keyword default puede dejar pantalla
        // negra. Lanzar Aurora por ruta explicita y, si no existe, usar el
        // keyword estandar.
        static const char* kDashPathsHdd[] = {
            "Hdd1:\\Aurora\\Aurora.xex",
            "Hdd:\\Aurora\\Aurora.xex",
            "Hdd1:\\Omni360\\Omni360.xex",
            "Hdd1:\\Omni360\\default.xex",
            "Hdd1:\\Apps\\Omni360\\default.xex",
            "Hdd1:\\Freestyle\\default.xex",
            "Hdd1:\\FSD\\default.xex",
            "Hdd1:\\Aurora.xex",
            "Hdd:\\Aurora.xex",
            "Hdd1:\\Aurora 0.7b\\Aurora.xex",
            "Hdd:\\Aurora 0.7b\\Aurora.xex",
            "Usb0:\\Aurora\\Aurora.xex",
            "Usb0:\\Omni360\\Omni360.xex",
            "Usb0:\\Omni360\\default.xex",
            "Usb0:\\Aurora.xex",
            "Usb1:\\Aurora\\Aurora.xex",
            "Usb0:\\Apps\\Aurora\\Aurora.xex",
            "Usb1:\\Apps\\Aurora\\Aurora.xex",
            "Usb:\\Apps\\Aurora\\Aurora.xex",
            "Hdd1:\\AuroraLaunch\\Aurora.xex",
            "Hdd:\\AuroraLaunch\\Aurora.xex",
            "Hdd1:\\Apps\\Aurora\\Aurora.xex",
            "Hdd:\\Apps\\Aurora\\Aurora.xex"
        };
        // En ABadAvatar/XeUnshackle el dashboard que el usuario usa normalmente esta en
        // el USB de arranque. Preferir Usb0 en ese caso antes que Hdd1.
        static const char* kDashPathsUsb[] = {
            "Usb0:\\Aurora\\Aurora.xex",
            "Usb0:\\Omni360\\Omni360.xex",
            "Usb0:\\Omni360\\default.xex",
            "Usb0:\\Apps\\Omni360\\default.xex",
            "Usb0:\\Freestyle\\default.xex",
            "Usb0:\\Aurora.xex",
            "Usb0:\\Aurora 0.7b\\Aurora.xex",
            "Usb0:\\Aurora 0.7b.2\\Aurora.xex",
            "Usb0:\\Apps\\Aurora\\Aurora.xex",
            "Usb0:\\AuroraLaunch\\Aurora.xex",
            "Usb1:\\Aurora\\Aurora.xex",
            "Usb1:\\AuroraLaunch\\Aurora.xex",
            "Usb:\\Apps\\Aurora\\Aurora.xex",
            "Hdd1:\\Aurora\\Aurora.xex",
            "Hdd:\\Aurora\\Aurora.xex",
            "Hdd1:\\Omni360\\Omni360.xex",
            "Hdd1:\\Omni360\\default.xex",
            "Hdd1:\\Apps\\Aurora\\Aurora.xex",
            "Hdd:\\Apps\\Aurora\\Aurora.xex",
            "Hdd1:\\AuroraLaunch\\Aurora.xex",
            "Hdd:\\AuroraLaunch\\Aurora.xex"
        };
        const char* const* kDashPaths = launchIniOnUsb ? kDashPathsUsb : kDashPathsHdd;
        const size_t kDashPathCount = launchIniOnUsb
            ? (sizeof(kDashPathsUsb) / sizeof(kDashPathsUsb[0]))
            : (sizeof(kDashPathsHdd) / sizeof(kDashPathsHdd[0]));
        m_ipc.PrepareExit();
        Sleep(150);
        // Los launch.ini de DashLaunch usan alias de unidad \\Usb:\\ y \\Hdd:\\.
        // En el proceso del Manager esos alias pueden no existir (solo se crean
        // Usb0:/Usb1:/Hdd1:), por lo que fopen() fallaba y se caia al fallback de
        // rutas fijas, pudiendo lanzar OTRA copia de Aurora (con su lista de
        // juegos vacia: "0 de 0"). Probar el path tal cual y, si no resuelve,
        // traducir el alias a la unidad real.
        char launchDefaultUse[260];
        launchDefaultUse[0] = '\0';
        if (launchDefault[0] != '\0') {
            _snprintf(launchDefaultUse, sizeof(launchDefaultUse) - 1, "%s", launchDefault);
            launchDefaultUse[sizeof(launchDefaultUse) - 1] = '\0';
            FILE* df0 = fopen(launchDefaultUse, "rb");
            if (df0) {
                fclose(df0);
            } else {
                char mapped[260];
                mapped[0] = '\0';
                if (_strnicmp(launchDefault, "Usb:\\", 5) == 0 || _strnicmp(launchDefault, "Usb:/", 5) == 0) {
                    _snprintf(mapped, sizeof(mapped) - 1, "Usb0:\\%s", launchDefault + 5);
                } else if (_strnicmp(launchDefault, "Hdd:\\", 5) == 0 ||
                           _strnicmp(launchDefault, "Hdd:/", 5) == 0) {
                    _snprintf(mapped, sizeof(mapped) - 1, "Hdd1:\\%s", launchDefault + 5);
                }
                mapped[sizeof(mapped) - 1] = '\0';
                if (mapped[0] != '\0') {
                    FILE* dm = fopen(mapped, "rb");
                    if (dm) {
                        fclose(dm);
                        _snprintf(launchDefaultUse, sizeof(launchDefaultUse) - 1, "%s", mapped);
                        launchDefaultUse[sizeof(launchDefaultUse) - 1] = '\0';
                        ManagerLog("[MANAGER] launch.ini Default alias resolved: %s -> %s",
                                   launchDefault, launchDefaultUse);
                    }
                }
            }
        }
        // Lo elegido en Ajustes manda sobre launch.ini. Si ya no esta, se sale como siempre.
        bool chosenExit = false;
        if (m_exitDash != DASH_AUTO) {
            static DashPaths found;
            ManagerSet_FindDashes(found);
            if (found.xex[m_exitDash][0] != '\0') {
                _snprintf(launchDefaultUse, sizeof(launchDefaultUse) - 1, "%s", found.xex[m_exitDash]);
                launchDefaultUse[sizeof(launchDefaultUse) - 1] = '\0';
                chosenExit = true;
            } else {
                ManagerLog("[MANAGER] exit_dashboard=%s not found; automatic", Dash_Key(m_exitDash));
            }
        }
        bool launched = false;
        if (launchDefaultUse[0] != '\0') {
            FILE* df = fopen(launchDefaultUse, "rb");
            if (df) {
                fclose(df);
                ManagerLog("[MANAGER] launching %s: %s", chosenExit ? "exit_dashboard" : "launch.ini Default", launchDefaultUse);
                Sleep(150);
                launched = true;
                XLaunchNewImage(launchDefaultUse, 0);
                ManagerLog("[MANAGER] %s launch returned; trying fallback paths", chosenExit ? "exit_dashboard" : "Default");
                launched = false;
            }
        }
        for (size_t i = 0; !launched && i < kDashPathCount; ++i) {
            FILE* f = fopen(kDashPaths[i], "rb");
            if (f) {
                fclose(f);
                ManagerLog("[MANAGER] launching dashboard: %s", kDashPaths[i]);
                Sleep(150);
                launched = true;
                XLaunchNewImage(kDashPaths[i], 0);
                ManagerLog("[MANAGER] explicit launch returned; fallback default");
                XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
                break;
            }
        }
        if (!launched) {
            ManagerLog("[MANAGER] fallback default dashboard");
            XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
        }
    }

private:
    // ---- Modo simple / avanzado -------------------------------------
    enum CtrlItemId {
        CTRL_CAPTURE = 0, CTRL_BATTERY, CTRL_VIRTUAL, CTRL_GENERIC, CTRL_KBM_CAPTURE,
        CTRL_KBM_CONFIG, CTRL_ANALOG_TEST, CTRL_TEST, CTRL_REMAP,
        CTRL_RESET_REMAP, CTRL_EXCEPTIONS, CTRL_GUIDE_PANEL, CTRL_DISCONNECT, CTRL_PERIPH, CTRL_PADS,
        CTRL_PADWIZ, CTRL_LAYOUTS, CTRL_PROFILES, CTRL_ITEM_COUNT
    };
enum CfgItemId {
    CFG_SAVE = 0, CFG_RECONNECT, CFG_FORGET, CFG_IPC, CFG_LANG,
    CFG_THEME, CFG_VIBRATION, CFG_IMPULSE, CFG_ADVANCED, CFG_DS4_AUDIO,
    CFG_USB_ETH, CFG_CLOUD_GAMING, CFG_CLOUD_EXIT_FIX, CFG_FACTORY, CFG_INSTALLER, CFG_UPDATE, CFG_FIRMWARE, CFG_EXIT,
    CFG_REPAIR, CFG_REPORT, CFG_UPDATE_CHECK, CFG_ADV_HDR, CFG_KEYBOARD, CFG_BACKUP, CFG_ASPECT, CFG_TEXT_SIZE, CFG_DEVICES, CFG_SOUNDS, CFG_SOUND_VOLUME, CFG_PLUGINS, CFG_EXIT_DASH, CFG_ITEM_COUNT
    };

    const char* WirelessStateLabel() const {
        switch (m_wirelessStatus.state) {
            case ANYLINK_WLS_DETECTED:   return MText(MT_WLS_DETECTED);
            case ANYLINK_WLS_FW_MISSING: return MText(MT_WLS_FW_MISSING);
            case ANYLINK_WLS_FW_ERROR:   return MText(MT_WLS_FW_ERROR);
            case ANYLINK_WLS_READY:      return MText(MT_READY_WORD);
            default:                     return MText(MT_NOT_CONNECTED);
        }
    }

    const char* UsbEnetStateLabel() const {
        switch (m_usbEnetStatus.state) {
            case ANYLINK_ENET_UNSUPPORTED:     return MText(MT_ENET_UNSUPPORTED);
            case ANYLINK_ENET_HOOK_CONFLICT:   return MText(MT_ENET_HOOK);
            case ANYLINK_ENET_WAITING_ADAPTER: return MText(MT_ENET_WAITING);
            case ANYLINK_ENET_INITIALIZING:    return MText(MT_ENET_INIT);
            case ANYLINK_ENET_LINK_DOWN:       return MText(MT_ENET_LINKDOWN);
            case ANYLINK_ENET_CONNECTED:       return MText(MT_ENET_CONNECTED);
            default:                           return MText(MT_ENET_DISABLED);
        }
    }

    const char* UsbEnetSpeedLabel() const {
        if (m_usbEnetStatus.speedMbps == 255u) return "1G";
        if (m_usbEnetStatus.speedMbps == 100u) return "100M";
        if (m_usbEnetStatus.speedMbps == 10u) return "10M";
        return "--";
    }

    void BuildUsbEnetBadge(char* out, size_t cap) const {
        if (!out || cap == 0u) return;
        const char* st = UsbEnetStateLabel();
        if (m_usbEnetStatus.state == ANYLINK_ENET_CONNECTED) {
            const char* chip = m_usbEnetStatus.chipset[0] ? m_usbEnetStatus.chipset
                              : (m_usbEnetStatus.vendorId ? "USB" : "--");
            _snprintf(out, cap - 1u, "USB ETH: %s %s %s", st, UsbEnetSpeedLabel(), chip);
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_HOOK_CONFLICT &&
                   m_usbEnetStatus.conflictFunction[0]) {
            _snprintf(out, cap - 1u, "USB ETH: %s (%s)", st, m_usbEnetStatus.conflictFunction);
        } else {
            _snprintf(out, cap - 1u, "USB ETH: %s", st);
        }
        out[cap - 1u] = '\0';
    }

    void BuildUsbEnetSummaryLine(char* out, size_t cap) const {
        if (!out || cap == 0u) return;
        const char* st = UsbEnetStateLabel();
        if (m_usbEnetStatus.state == ANYLINK_ENET_CONNECTED ||
            m_usbEnetStatus.state == ANYLINK_ENET_LINK_DOWN ||
            m_usbEnetStatus.state == ANYLINK_ENET_INITIALIZING) {
            _snprintf(out, cap - 1u, "USB ETH: %s | %s %s | %04X:%04X | %s",
                      st,
                      UsbEnetSpeedLabel(),
                      m_usbEnetStatus.fullDuplex ? "FULL" : "HALF", // norma Ethernet
                      static_cast<unsigned>(m_usbEnetStatus.vendorId),
                      static_cast<unsigned>(m_usbEnetStatus.productId),
                      m_usbEnetStatus.chipset[0] ? m_usbEnetStatus.chipset : "--");
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_HOOK_CONFLICT) {
            _snprintf(out, cap - 1u, "USB ETH: %s (%s)",
                      st,
                      m_usbEnetStatus.conflictFunction[0] ? m_usbEnetStatus.conflictFunction : "NIC");
        } else {
            _snprintf(out, cap - 1u, "USB ETH: %s", st);
        }
        out[cap - 1u] = '\0';
    }

    void BuildUsbEnetDetailLine(char* out, size_t cap) const {
        if (!out || cap == 0u) return;
        if (m_usbEnetStatus.state == ANYLINK_ENET_CONNECTED ||
            m_usbEnetStatus.state == ANYLINK_ENET_LINK_DOWN) {
            const unsigned rxM = m_usbEnetStatus.rxBytes / 1000000u;
            const unsigned rxK = (m_usbEnetStatus.rxBytes % 1000000u) / 100000u;
            const unsigned txM = m_usbEnetStatus.txBytes / 1000000u;
            const unsigned txK = (m_usbEnetStatus.txBytes % 1000000u) / 100000u;
            _snprintf(out, cap - 1u,
                      "MAC %02X:%02X:%02X:%02X:%02X:%02X | RX %u.%u MB | TX %u.%u MB | ERR %u",
                      m_usbEnetStatus.mac[0], m_usbEnetStatus.mac[1], m_usbEnetStatus.mac[2],
                      m_usbEnetStatus.mac[3], m_usbEnetStatus.mac[4], m_usbEnetStatus.mac[5],
                      rxM, rxK, txM, txK, static_cast<unsigned>(m_usbEnetStatus.errors));
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_HOOK_CONFLICT) {
            _snprintf(out, cap - 1u, MText(MT_ENET_D_CONFLICT),
                      m_usbEnetStatus.conflictFunction[0] ? m_usbEnetStatus.conflictFunction : "NIC");
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_UNSUPPORTED) {
            _snprintf(out, cap - 1u, "%s", MText(MT_ENET_D_UNSUPPORTED));
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_WAITING_ADAPTER) {
            _snprintf(out, cap - 1u, "%s", MText(MT_ENET_D_WAITING));
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_INITIALIZING) {
            _snprintf(out, cap - 1u, "%s", MText(MT_ENET_D_INIT));
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_LINK_DOWN) {
            _snprintf(out, cap - 1u, "%s", MText(MT_ENET_D_LINKDOWN));
        } else if (m_usbEnetStatus.restartRequired) {
            _snprintf(out, cap - 1u, "%s", MText(MT_ENET_D_RESTART));
        } else {
            _snprintf(out, cap - 1u, "%s", MText(MT_ENET_D_ENABLE));
        }
        out[cap - 1u] = '\0';
    }

    int HubItemCount() const { return m_advancedMode ? 10 : 9; }

    AppScreen HubScreenAt(int i) const {
        static const AppScreen kFull[10] = {
            SCREEN_BLUETOOTH, SCREEN_BTWIZ, SCREEN_AUDIO, SCREEN_USB_AUDIO,
            SCREEN_CONTROLS, SCREEN_WIFI, SCREEN_WIWIZ, SCREEN_DIAG, SCREEN_SPEEDTEST, SCREEN_CONFIG
        };
        static const AppScreen kSimple[9] = {
            SCREEN_BLUETOOTH, SCREEN_BTWIZ, SCREEN_AUDIO, SCREEN_USB_AUDIO,
            SCREEN_CONTROLS, SCREEN_WIFI, SCREEN_WIWIZ, SCREEN_SPEEDTEST, SCREEN_CONFIG
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 10) ? kFull[i] : SCREEN_CONFIG;
        return (i < 9) ? kSimple[i] : SCREEN_CONFIG;
    }

    const char* HubTitleAt(int i) const {
        switch (HubScreenAt(i)) {
            case SCREEN_BLUETOOTH: return MText(MT_HUB_BT);
            case SCREEN_BTWIZ:     return MText(MT_HUB_WIZ_BT);
            case SCREEN_WIWIZ:     return MText(MT_HUB_WIZ_WIFI);
            case SCREEN_AUDIO:     return MText(MT_HUB_AUDIO_BT);
            case SCREEN_USB_AUDIO: return MText(MT_HUB_AUDIO_USB);
            case SCREEN_CONTROLS:  return MText(MT_HUB_CONTROLS);
            case SCREEN_WIFI:      return MText(MT_WIFI_TITLE);
            case SCREEN_DIAG:      return MText(MT_HUB_DIAG);
            case SCREEN_SPEEDTEST: return MText(MT_SPEEDTEST);
            default:               return MText(MT_HUB_CONFIG);
        }
    }

    int CtrlItemCount() const { return m_advancedMode ? 18 : 12; }

    CtrlItemId CtrlItemAt(int i) const {
        static const CtrlItemId kFull[18] = {
            CTRL_CAPTURE, CTRL_BATTERY, CTRL_VIRTUAL, CTRL_GENERIC, CTRL_KBM_CAPTURE,
            CTRL_KBM_CONFIG, CTRL_ANALOG_TEST, CTRL_TEST, CTRL_PROFILES, CTRL_PADWIZ, CTRL_REMAP, CTRL_PADS, CTRL_PERIPH,
            CTRL_RESET_REMAP, CTRL_EXCEPTIONS, CTRL_GUIDE_PANEL, CTRL_LAYOUTS, CTRL_DISCONNECT
        };
        static const CtrlItemId kSimple[12] = {
            CTRL_KBM_CONFIG, CTRL_ANALOG_TEST, CTRL_BATTERY, CTRL_TEST, CTRL_PROFILES, CTRL_PADWIZ, CTRL_REMAP, CTRL_PADS, CTRL_PERIPH,
            CTRL_RESET_REMAP, CTRL_GUIDE_PANEL, CTRL_DISCONNECT
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 18) ? kFull[i] : CTRL_DISCONNECT;
        return (i < 12) ? kSimple[i] : CTRL_DISCONNECT;
    }

    int CfgItemCount() const { return m_advancedMode ? 31 : 26; }

    CfgItemId CfgItemAt(int i) const {
        static const CfgItemId kFull[31] = {
            CFG_INSTALLER, CFG_REPAIR, CFG_PLUGINS, CFG_DEVICES, CFG_BACKUP, CFG_REPORT, CFG_UPDATE_CHECK, CFG_ADV_HDR, CFG_SAVE, CFG_RECONNECT, CFG_FORGET, CFG_IPC,
            CFG_LANG, CFG_THEME, CFG_KEYBOARD, CFG_ASPECT, CFG_TEXT_SIZE, CFG_SOUNDS, CFG_SOUND_VOLUME, CFG_VIBRATION, CFG_IMPULSE,
            CFG_ADVANCED, CFG_DS4_AUDIO, CFG_USB_ETH, CFG_CLOUD_GAMING, CFG_CLOUD_EXIT_FIX, CFG_FACTORY,
            CFG_UPDATE, CFG_FIRMWARE, CFG_EXIT_DASH, CFG_EXIT
        };
        static const CfgItemId kSimple[26] = {
            CFG_INSTALLER, CFG_REPAIR, CFG_PLUGINS, CFG_DEVICES, CFG_BACKUP, CFG_REPORT, CFG_UPDATE_CHECK, CFG_LANG, CFG_THEME, CFG_KEYBOARD, CFG_ASPECT, CFG_TEXT_SIZE, CFG_SOUNDS, CFG_SOUND_VOLUME, CFG_VIBRATION, CFG_IMPULSE, CFG_ADVANCED,
            CFG_USB_ETH, CFG_CLOUD_GAMING, CFG_CLOUD_EXIT_FIX, CFG_SAVE, CFG_FACTORY, CFG_UPDATE, CFG_FIRMWARE, CFG_EXIT_DASH, CFG_EXIT
        };
        if (i < 0) i = 0;
        if (m_advancedMode) return (i < 31) ? kFull[i] : CFG_EXIT;
        return (i < 26) ? kSimple[i] : CFG_EXIT;
    }

    void ClampModeCursors() {
        if (m_hubIndex >= HubItemCount()) m_hubIndex = HubItemCount() - 1;
        if (m_controlsCursor >= CtrlItemCount()) {
            m_controlsCursor = CtrlItemCount() - 1;
            m_controlsScroll = 0;
        }
        if (m_cfgCursor >= CfgItemCount()) m_cfgCursor = CfgItemCount() - 1;
    }

    void ToggleAdvancedMode() {
        m_advancedMode = !m_advancedMode;
        m_ipc.SetManagerAdvanced(m_advancedMode ? 1u : 0u);
        m_ipc.SaveConfig();
        ClampModeCursors();
        ShowToast(m_advancedMode ? MText(MT_ADVANCED_ON) : MText(MT_ADVANCED_OFF));
    }

    void SyncLocalFromStatus() {
        m_localVolPercent  = m_status.volumePercent;
        m_localMuted       = (m_status.muted != 0);
        m_localToneActive  = (m_status.testToneActive != 0);
        m_localMicMonitor  = (m_usbStatus.micMonitor != 0);
        m_localProfileMode = (m_status.audioProfileMode == 1u) ? 1 : 0;

        AnyLinkUsbAudioStatus usb;
        if (m_ipc.GetUsbAudioStatus(usb)) {
            m_usbStatus = usb;
            m_localUsbVolPercent = usb.volumePercent;
            m_localUsbMuted      = (usb.muted != 0);
            m_localOutputMode    = static_cast<int>(usb.outputMode);
            m_localChannelMode   = static_cast<int>(usb.channelMode);
        }

        AnyLinkWirelessStatus wls;
        if (m_ipc.GetWirelessStatus(wls)) {
            m_wirelessStatus = wls;
        }

        AnyLinkUsbEnetStatus enet;
        if (m_ipc.GetUsbEnetStatus(enet)) {
            m_usbEnetStatus = enet;
        }

        AnyLinkHidStatus hid;
        if (m_ipc.GetHidStatus(hid)) {
            m_hidStatus = hid;
            m_localHidEnabled = (hid.options & 1u) != 0u;
            m_localHidGeneric = (hid.options & 2u) != 0u;
            m_localHidKbm     = (hid.options & 4u) != 0u;
            m_localHidInject  = (hid.options & 8u) != 0u;
            m_localGuidePanel = (hid.options & 16u) != 0u;
            if (!m_prefsSyncedFromPlugin) {
                m_prefsSyncedFromPlugin = true;
                if (hid.language < ML_COUNT) { m_lang = hid.language; MSetLang(m_lang); }
                if (hid.theme <= 4u)    { m_theme = hid.theme; ApplyTheme(m_theme); }
                m_advancedMode = (hid.managerAdvanced != 0u);
                unsigned long vibPct = 100u;
                if (m_ipc.GetVibrationScale(vibPct)) m_vibrationScale = (int)vibPct;
                bool impOn = true;
                if (m_ipc.GetImpulseTriggers(impOn)) m_impulseTriggers = impOn;
                ClampModeCursors();
            }
        }
        bool cloudOn = false;
        if (m_ipc.GetCloudGamingMode(cloudOn)) m_cloudGamingMode = cloudOn;
        m_cloudState = m_ipc.Cloud(ANYLINK_CLOUD_GET, 0ul);
        bool exitFixOn = false;
        if (m_ipc.GetCloudExitFixes(exitFixOn)) m_cloudExitFix = exitFixOn;
    }

    unsigned long CurrentHidMask() const {
        return (m_localHidEnabled ? 1u : 0u) |
               (m_localHidGeneric ? 2u : 0u) |
               (m_localHidKbm ? 4u : 0u) |
               (m_localHidInject ? 8u : 0u) |
               (m_localGuidePanel ? 16u : 0u);
    }

    // Un solo ajuste: con el plugin en marcha cambia ya sus avisos y el panel de
    // la Guia, y el lo guarda; sin plugin (o si no responde) se escribe en
    // config.ini y el plugin lo toma al arrancar.
    bool SaveLanguage() {
        if (m_attached && m_ipc.SetLanguage(static_cast<unsigned long>(m_lang)) && m_ipc.SaveConfig()) return true;
        return AnyLinkInstaller_SaveLanguage(m_lang);
    }

    void ShowToast(const char* msg) {
        if (!msg) return;
        _snprintf(m_toastText, sizeof(m_toastText) - 1, "%s", msg);
        m_toastText[sizeof(m_toastText) - 1] = '\0';
        m_toastTimer = 2.8f;
        m_uiAudio.Notice(ToastSound(msg));
    }

    // El puntero de cada texto no cambia nunca (i18n.h) y sirve para saber cual es.
    static int ToastSound(const char* msg) {
        static const ManagerText kError[] = {
            MT_FLAG_FAIL, MT_ERROR_WORD, MT_TOAST_FORGET_FAIL, MT_TOAST_FORGET_CONFIG_FAIL, MT_TOAST_CONNECT_FAIL, MT_OSK_FAIL,
            MT_FW_START_FAIL, MT_DEVREP_ERROR, MT_MH_SAVE_FAIL, MT_PADWIZ_LOST, MT_PADWIZ_SAVE_FAIL, MT_M_WRITE_FAIL,
            MT_PROF_DAMAGED, MT_PROF_FULL
        };
        static const ManagerText kWarn[] = {
            MT_UNAVAILABLE, MT_WAIT_OPERATION, MT_TOAST_PLUGIN_MISSING, MT_PLUGIN_NOT_FOUND, MT_TOAST_ADAPTER_NOT_READY,
            MT_TESTER_NO_PAD, MT_OSK_LOST, MT_OSK_GUIDE, MT_FW_PLUGIN_NO, MT_TOAST_NO_PREV, MT_NO_PROFILE, MT_REMAP_TIMEOUT,
            MT_PERIPH_NO_MOVE, MT_MH_NO_FILE, MT_MH_NO_LINES, MT_SCREEN_REVERTED, MT_TOAST_FACTORY_CONFIRM
        };
        for (size_t i = 0; i < sizeof(kError) / sizeof(kError[0]); ++i) if (msg == MText(kError[i])) return UISND_ERROR;
        for (size_t i = 0; i < sizeof(kWarn) / sizeof(kWarn[0]); ++i) if (msg == MText(kWarn[i])) return UISND_WARN;
        return UISND_NONE;
    }

    // Una vez por cuadro, con lo que ya se ha leido en este.
    void TickSounds() {
        const unsigned int now = AnyLink_NowMs();
        UiSoundFrame f;
        f.screen = m_running ? static_cast<int>(m_screen) : -1;
        f.overlay = m_kb.state != KB_IDLE || m_screenTrial || IsStartupUpdateModalVisible();
        f.online = m_attached;

        // Un mando cuenta una vez, lo de XInput o el plugin; lo que no tiene jugador, aparte.
        unsigned int ports = m_padPorts;
        f.links = 0;
        for (int i = 0; m_attached && i < 4; ++i) {
            const AnyLinkHidSlotInfo& s = m_hidStatus.slots[i];
            const unsigned int player = (s.transport >> 4) & 0x0Fu;
            if (!s.attached || !s.ready) continue;
            if (player >= 1u && player <= 4u) ports |= 1u << (player - 1u);
            else ++f.links;
        }
        for (; ports != 0u; ports &= ports - 1u) ++f.links;
        // Auricular Bluetooth: conectado con la musica (7) o la voz (9) en marcha y suelto en
        // reposo (0) o en fallo (8). Los pasos de en medio no cambian nada.
        const unsigned int audio = m_attached ? m_status.connState : 0u;
        if (audio == 7u || audio == 9u) m_soundHeadset = true;
        else if (audio == 0u || audio == 8u) m_soundHeadset = false;
        if (m_soundHeadset) ++f.links;

        f.net = UINET_UNKNOWN;
        if (m_screen == SCREEN_WIFI && m_attached && m_wifiInfo.cbSize != 0u) {
            const unsigned int ui = m_wifiInfo.ui;
            f.net = ui == WIFI_UI_CONNECTED ? UINET_UP
                  : ui == WIFI_UI_WRONG_KEY || ui == WIFI_UI_NOT_FOUND || ui == WIFI_UI_SECURITY || ui == WIFI_UI_ADAPTER_ERROR ? UINET_FAILED
                  : UINET_DOWN;
        } else if (m_screen == SCREEN_WIWIZ && m_wiWiz.Step() >= WW_CONNECT) {
            f.net = m_wiWiz.Step() != WW_RESULT ? UINET_DOWN : WifiWiz_Joined(m_wiWiz.Result()) ? UINET_UP : UINET_FAILED;
        }

        if (m_soundTaskMs == 0u || now - m_soundTaskMs >= 200u) {
            m_soundTaskMs = now | 1u;
            AnyLinkUpdateSnapshot up;
            AnyLinkFirmwareSnapshot fw;
            AnyLinkInstallerSnapshot in;
            AnyLinkSpeedTestSnapshot sp;
            AnyLinkUpdate_GetSnapshot(up);
            AnyLinkFirmware_GetSnapshot(fw);
            AnyLinkInstaller_GetSnapshot(in);
            AnyLinkSpeedTest_GetSnapshot(sp);
            const int bk = m_screen == SCREEN_BACKUP ? static_cast<int>(m_backup.Step()) : -1;
            m_soundReady = (up.state == ANYLINK_UPDATE_DONE_REBOOT ? 1u : 0u) | (fw.state == ANYLINK_FIRMWARE_DONE_REBOOT ? 2u : 0u) |
                           (in.state == ANYLINK_INSTALL_DONE_REBOOT ? 4u : 0u) | (sp.state == ANYLINK_SPEED_DONE ? 8u : 0u) |
                           (bk == BS_DONE || bk == BS_READY ? 16u : 0u);
            m_soundFailed = (up.state == ANYLINK_UPDATE_ERROR ? 1u : 0u) | (fw.state == ANYLINK_FIRMWARE_ERROR ? 2u : 0u) |
                            (in.state == ANYLINK_INSTALL_ERROR ? 4u : 0u) | (sp.state == ANYLINK_SPEED_ERROR ? 8u : 0u) |
                            (bk == BS_ERROR ? 16u : 0u) | (m_screen == SCREEN_BTWIZ && m_btWiz.Step() == BTW_HELP ? 32u : 0u);
        }
        f.ready = m_soundReady;
        f.failed = m_soundFailed;
        m_uiAudio.EndFrame(now, f, m_rebootMs != 0u);
    }

    void ReadSoundSettings() {
        m_soundsOn = AnyLinkInstaller_ReadSetting("ui_sounds", true);
        m_soundVolume = UiSound_ValidVolume(AnyLinkInstaller_ReadNumber("ui_volume", UISND_VOLUME_DEFAULT));
        m_uiAudio.SetSettings(m_soundsOn, m_soundVolume);
    }

    // Lo elegido vale ya, y el sonido de la pulsacion es la muestra. Sin guardar, hasta salir.
    void ChangeSounds(bool on, int volume) {
        const bool ok = on != m_soundsOn ? AnyLinkInstaller_WriteSetting("ui_sounds", on)
                                         : volume == m_soundVolume || AnyLinkInstaller_WriteNumber("ui_volume", volume);
        m_soundsOn = on;
        m_soundVolume = volume;
        m_uiAudio.SetSettings(on, volume);
        m_uiAudio.PlayClick();
        ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_FLAG_FAIL));
    }

    void ReadExitSetting() {
        char v[24];
        m_exitDash = AnyLinkInstaller_ReadText("exit_dashboard", v, sizeof(v)) ? Dash_ParseSetting(v) : DASH_AUTO;
        if (m_exitDash == DASH_OTHER) m_exitDash = DASH_AUTO;
    }

    // Solo se ofrecen los dashboards que estan en la consola.
    void ChangeExitDash(int dir) {
        static DashPaths found;
        ManagerSet_FindDashes(found);
        bool have[DASH_COUNT];
        for (int i = 0; i < DASH_COUNT; ++i) have[i] = found.xex[i][0] != '\0';
        const int next = Dash_NextExit(have, m_exitDash, dir);
        if (next == m_exitDash) {
            ShowToast(MText(MT_UNAVAILABLE));
            return;
        }
        const bool ok = AnyLinkInstaller_WriteText("exit_dashboard", Dash_Key(next));
        m_exitDash = next;                              // sin guardar, vale para esta salida
        m_uiAudio.PlayClick();
        ShowToast(MText(ok ? MT_TOAST_SAVED : MT_FLAG_FAIL));
    }

    void PollInput(float dt, InputState& out) {
        memset(&out, 0, sizeof(out));
        bool anyXInput = false;
        WORD anyEdge = 0;
        WORD anyBtns = 0;
        int  anyNewDir = 0;
        int  padDirs[4] = { 0, 0, 0, 0 };
        m_padPorts = 0u;

        // En el tester y en la prueba de analogicos el stick debe verse, no
        // navegar: si se usa como D-pad cambia de jugador P1..P4 al moverlo y
        // hace imposible configurar nada. Durante la captura de remapeo/wizard
        // tampoco debe desplazar la lista.
        const bool stickNavigates =
            (m_screen != SCREEN_ANALOG && m_screen != SCREEN_TESTER &&
             m_screen != SCREEN_REMAP);

        for (DWORD p = 0; p < 4u; ++p) {
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            if (XInputGetState(p, &st) == ERROR_SUCCESS) {
                anyXInput = true;
                m_padPorts |= 1u << p;
                const WORD btns = st.Gamepad.wButtons;
                anyBtns |= btns;
                int d = 0;
                if (stickNavigates) {
                    if (st.Gamepad.sThumbLY >  18000) d |= 1;
                    if (st.Gamepad.sThumbLY < -18000) d |= 2;
                    if (st.Gamepad.sThumbLX < -18000) d |= 4;
                    if (st.Gamepad.sThumbLX >  18000) d |= 8;
                }
                if (btns & XINPUT_GAMEPAD_DPAD_UP)    d |= 1;
                if (btns & XINPUT_GAMEPAD_DPAD_DOWN)  d |= 2;
                if (btns & XINPUT_GAMEPAD_DPAD_LEFT)  d |= 4;
                if (btns & XINPUT_GAMEPAD_DPAD_RIGHT) d |= 8;
                padDirs[p] = d;

                const WORD edgeP = static_cast<WORD>(btns & ~m_prevPadButtons[p]);
                const int newDirP = d & ~m_prevPadDir[p];
                m_prevPadButtons[p] = btns;
                m_prevPadDir[p] = d;

                if (edgeP != 0 || newDirP != 0) {
                    m_activePlayer = static_cast<int>(p);
                    anyEdge |= edgeP;
                    anyNewDir |= newDirP;
                }
            } else {
                m_prevPadButtons[p] = 0;
                m_prevPadDir[p] = 0;
            }
        }

        // Fallback si la inyeccion virtual esta desactivada: permite navegar el Manager desde HID directo.
        if (!anyXInput && m_hidStatus.attached && m_hidStatus.ready) {
            const WORD btns = m_hidStatus.buttons;
            anyBtns |= btns;
            int d = 0;
            if (stickNavigates) {
                if (m_hidStatus.leftY >  18000) d |= 1;
                if (m_hidStatus.leftY < -18000) d |= 2;
                if (m_hidStatus.leftX < -18000) d |= 4;
                if (m_hidStatus.leftX >  18000) d |= 8;
            }
            if (btns & XINPUT_GAMEPAD_DPAD_UP)    d |= 1;
            if (btns & XINPUT_GAMEPAD_DPAD_DOWN)  d |= 2;
            if (btns & XINPUT_GAMEPAD_DPAD_LEFT)  d |= 4;
            if (btns & XINPUT_GAMEPAD_DPAD_RIGHT) d |= 8;
            anyEdge = static_cast<WORD>(btns & ~m_prevHidFallbackBtns);
            anyNewDir = d & ~m_prevHidFallbackDir;
            m_prevHidFallbackBtns = btns;
            m_prevHidFallbackDir  = d;
            padDirs[0] = d;
        } else {
            m_prevHidFallbackBtns = 0;
            m_prevHidFallbackDir  = 0;
        }

        out.pressA = (anyEdge & XINPUT_GAMEPAD_A) != 0;
        out.pressB = (anyEdge & XINPUT_GAMEPAD_B) != 0;
        out.pressX = (anyEdge & XINPUT_GAMEPAD_X) != 0;
        out.pressY = (anyEdge & XINPUT_GAMEPAD_Y) != 0;
        out.pressLB = (anyEdge & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0;
        out.pressRB = (anyEdge & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0;
        out.startHeld = (anyBtns & XINPUT_GAMEPAD_START) != 0;
        out.backHeld  = (anyBtns & XINPUT_GAMEPAD_BACK) != 0;
        m_startHeld = out.startHeld;
        m_backHeld  = out.backHeld;

        int activeDir = (m_activePlayer >= 0 && m_activePlayer < 4) ? padDirs[m_activePlayer] : 0;
        if (activeDir == 0) {
            for (int p = 0; p < 4; ++p) {
                if (padDirs[p] != 0) { activeDir = padDirs[p]; break; }
            }
        }

        if (anyNewDir != 0) {
            out.up    = (anyNewDir & 1) != 0;
            out.down  = (anyNewDir & 2) != 0;
            out.left  = (anyNewDir & 4) != 0;
            out.right = (anyNewDir & 8) != 0;
            m_dirRepeatTimer = 0.28f;
        } else if (activeDir != 0) {
            m_dirRepeatTimer -= dt;
            if (m_dirRepeatTimer <= 0.0f) {
                m_dirRepeatTimer = 0.09f;
                out.up    = (activeDir & 1) != 0;
                out.down  = (activeDir & 2) != 0;
                out.left  = (activeDir & 4) != 0;
                out.right = (activeDir & 8) != 0;
            }
        }
    }

    int GetBtRowCount() const {
        // 0:Buscar, 1:Desconectar, 2:Olvidar guardado, 3..:Dispositivos
        return 3 + static_cast<int>(m_status.deviceCount);
    }

    const AnyLinkIpcDevice* BtDeviceAtCursor() const {
        const int at = m_btCursor - 3;
        return (at >= 0 && at < static_cast<int>(m_status.deviceCount)) ? &m_status.devices[at] : NULL;
    }

    // BT_LINK_* de ese dispositivo; con un plugin anterior, solo si esta conectado.
    unsigned int BtLinkOf(const AnyLinkIpcDevice& dev) const {
        for (int i = 0; i < m_btLinkCount; ++i) {
            if (_stricmp(m_btLinks[i].mac, dev.macStr) == 0) return m_btLinks[i].link;
        }
        return dev.isConnected != 0u ? BT_LINK_CONNECTED : 0u;
    }

    // Pide el estado global y las filas visibles de la lista de dispositivos.
    void PollDeviceReport(unsigned long op) {
        m_devRepPollMs = AnyLink_NowMs();
        AnyLinkDevReportInfo info;
        if (op == ANYLINK_DEVREP_REFRESH) m_ipc.DeviceReport(ANYLINK_DEVREP_REFRESH, 0u, info);
        m_ipc.DeviceReport(ANYLINK_DEVREP_QUERY, static_cast<unsigned long>(m_devRepScroll), m_devRepInfo);
        for (int i = 0; i < kDevRepRows; ++i) {
            m_ipc.DeviceReport(ANYLINK_DEVREP_QUERY,
                               static_cast<unsigned long>(m_devRepScroll + i), m_devRepRows[i]);
        }
    }

    void RefreshLogTail() {
        m_ipc.ReadLogTail(m_logLines, m_logLineCount);
        m_diagScroll = 0;
    }

    void ExecuteForgetCurrentOrSaved(bool useCursorRow) {
        if (useCursorRow && m_btCursor >= 3) {
            unsigned int devIdx = static_cast<unsigned int>(m_btCursor - 3);
            if (devIdx < m_status.deviceCount) {
                bool ok = m_ipc.ForgetDeviceByMac(m_status.devices[devIdx].macStr);
                m_ipc.PollStatus(m_status);
                SyncLocalFromStatus();
                ShowToast(ok ? MText(MT_TOAST_FORGOTTEN) : MText(MT_TOAST_FORGET_FAIL));
                return;
            }
        }
        bool ok = m_ipc.ForgetSavedDevice();
        m_ipc.PollStatus(m_status);
        SyncLocalFromStatus();
        ShowToast(ok ? MText(MT_TOAST_FORGOTTEN_CONFIG) : MText(MT_TOAST_FORGET_CONFIG_FAIL));
    }

    void StopActiveVibration() {
        if (m_vibPlayer >= 0 && m_vibPlayer < 4) {
            XINPUT_VIBRATION vib;
            vib.wLeftMotorSpeed = 0;
            vib.wRightMotorSpeed = 0;
            XInputSetState(static_cast<DWORD>(m_vibPlayer), &vib);
            m_vibPlayer = -1;
        }
        m_vibTimer = 0.0f;
    }

    void UpdateTesterHolds(float dt) {
        if (m_screen != SCREEN_TESTER) {
            m_testerHoldB = 0.0f;
            m_testerHoldX = 0.0f;
            m_testerHoldY = 0.0f;
            m_testerTrigX = false;
            m_testerTrigY = false;
            return;
        }

        WORD targetBtns = 0u;
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (XInputGetState(static_cast<DWORD>(m_testerPlayer), &st) == ERROR_SUCCESS) {
            targetBtns = st.Gamepad.wButtons;
        } else if (m_testerPlayer == 0 && m_hidStatus.attached && m_hidStatus.ready) {
            targetBtns = m_hidStatus.buttons;
        }

        WORD anyBtns = targetBtns;
        for (DWORD p = 0; p < 4u; ++p) {
            XINPUT_STATE pst;
            memset(&pst, 0, sizeof(pst));
            if (XInputGetState(p, &pst) == ERROR_SUCCESS) {
                anyBtns |= pst.Gamepad.wButtons;
            }
        }
        if (m_hidStatus.attached && m_hidStatus.ready) {
            anyBtns |= m_hidStatus.buttons;
        }

        if (anyBtns & XINPUT_GAMEPAD_B) {
            m_testerHoldB += dt;
            if (m_testerHoldB >= 0.55f) {
                StopActiveVibration();
                m_testerHoldB = 0.0f;
                m_uiAudio.PlayBack();
                m_screen = SCREEN_CONTROLS;
                return;
            }
        } else {
            m_testerHoldB = 0.0f;
        }

        if (targetBtns & XINPUT_GAMEPAD_Y) {
            m_testerHoldY += dt;
            if (!m_testerTrigY && m_testerHoldY >= 0.35f) {
                m_testerTrigY = true;
                m_padTester.ClearSeen();
                m_uiAudio.PlayClick();
            }
        } else {
            m_testerHoldY = 0.0f;
            m_testerTrigY = false;
        }

        if (targetBtns & XINPUT_GAMEPAD_X) {
            m_testerHoldX += dt;
            if (!m_testerTrigX && m_testerHoldX >= 0.35f) {
                m_testerTrigX = true;
                XINPUT_STATE chk;
                memset(&chk, 0, sizeof(chk));
                if (XInputGetState(static_cast<DWORD>(m_testerPlayer), &chk) == ERROR_SUCCESS) {
                    StopActiveVibration();
                    XINPUT_VIBRATION vib;
                    vib.wLeftMotorSpeed = 0xFFFF;
                    vib.wRightMotorSpeed = 0xFFFF;
                    XInputSetState(static_cast<DWORD>(m_testerPlayer), &vib);
                    m_vibTimer = 0.7f;
                    m_vibPlayer = m_testerPlayer;
                    m_uiAudio.PlayClick();
                    ShowToast(MText(MT_TESTER_VIB_TOAST));
                } else {
                    ShowToast(MText(MT_TESTER_NO_PAD));
                }
            }
        } else {
            m_testerHoldX = 0.0f;
            m_testerTrigX = false;
        }
    }

    unsigned long ActivePluginVariantForInstaller() {
        unsigned long v = 0u;
        if (m_attached) m_ipc.GetPluginBuildVariant(v);
        return v;
    }

    // No pedir "reinicia" a ciegas: decir por que AnyLink no esta activo
    // (DashLaunch, XeUnshackle y Peer Pressure) y que hacer.
    void RefreshPluginDiag() {
        AnyLinkInstaller_DiagnosePlugin(false, 0ul, m_pluginDiag);
        m_diagDetail[0] = '\0';
        if (m_pluginDiag.slot != 0) {
            _snprintf(m_diagDetail, sizeof(m_diagDetail) - 1u, "%s Plugin%d",
                      m_pluginDiag.ini, m_pluginDiag.slot);
        } else {
            _snprintf(m_diagDetail, sizeof(m_diagDetail) - 1u, "%s", m_pluginDiag.ini);
        }
        m_diagDetail[sizeof(m_diagDetail) - 1u] = '\0';
        if (m_pluginDiag.state != m_diagLastLogged) {
            m_diagLastLogged = m_pluginDiag.state;
            ManagerLog("[PLUGIN] state=%d hack=%d ini=%s slot=%d value=%s",
                       m_pluginDiag.state, m_pluginDiag.hack, m_pluginDiag.ini,
                       m_pluginDiag.slot, m_pluginDiag.value);
        }
    }

    const char* PluginOffStatusText() const {
        switch (m_pluginDiag.state) {
            case PLUGIN_NO_IPC:            return MText(MT_PS_NO_IPC);
            case PLUGIN_NOT_LISTED:        return MText(MT_PS_NOT_LISTED);
            case PLUGIN_SLOTS_BUSY:        return MText(MT_PS_SLOTS_BUSY);
            case PLUGIN_XEX_MISSING:       return MText(MT_PS_XEX_MISSING);
            case PLUGIN_LISTED_NOT_LOADED:
                return MText(m_pluginDiag.hack == ANYLINK_HACK_PEERPRESSURE
                                 ? MT_PLUGIN_PP_NOT_LOADED : MT_PS_NOT_LOADED);
            default: break;
        }
        return m_pluginFileOnDisk ? MText(MT_PLUGIN_ON_DISK) : MText(MT_PLUGIN_NOT_FOUND);
    }

    const char* PluginOffHintText() const {
        switch (m_pluginDiag.state) {
            case PLUGIN_NO_IPC:      return MText(MT_PS_NO_IPC_HINT);
            case PLUGIN_NOT_LISTED:
                return MText(m_pluginDiag.hack == ANYLINK_HACK_PEERPRESSURE
                                 ? MT_PLUGIN_MISSING_HINT_PP : MT_PS_NOT_LISTED_HINT);
            case PLUGIN_SLOTS_BUSY:  return MText(MT_PS_SLOTS_BUSY_HINT);
            case PLUGIN_XEX_MISSING: return MText(MT_PS_NOT_LISTED_HINT);
            case PLUGIN_LISTED_NOT_LOADED:
                if (m_pluginDiag.hack == ANYLINK_HACK_PEERPRESSURE) return MText(MT_PS_NOT_LOADED_PP);
                return MText(m_pluginDiag.hack == ANYLINK_HACK_ABADAVATAR
                                 ? MT_PS_NOT_LOADED_XE : MT_PS_NOT_LOADED_DL);
            default: break;
        }
        return MText(MT_PLUGIN_MISSING_HINT);
    }

    // Reparar: volver a dejar AnyLink en su slot sin tocar lo demas.
    void StartRepair() {
        if (AnyLinkFirmware_IsBusy() || AnyLinkUpdate_IsBusy() || AnyLinkSpeedTest_IsBusy() ||
            AnyLinkInstaller_IsBusy()) {
            ShowToast(MText(MT_WAIT_OPERATION));
            return;
        }
        bool highConf = false;
        const int hack = AnyLinkInstaller_DetectHack(ActivePluginVariantForInstaller(), &highConf);
        if (!highConf) {
            // Sin deteccion segura no se elige variante: que la confirme el usuario.
            OpenInstallerWizard(false);
            m_instStep = 1;
            m_instCursor = hack;
            return;
        }
        OpenInstallerWizard(false);
        m_instOpts.repair = true;
        m_instOpts.sourceMode = ANYLINK_SRC_ONLINE;
        if (AnyLinkInstaller_Start(m_instOpts)) m_instStep = 4;
    }

    static const char* FlagKey(int id) {
        static const char* const kKeys[ANYLINK_FLAG_COUNT] = {
            "manager_update_check", "ble_keepalive", "bt_worker_event",
            "hid_switch_minimal_init", "diag_verbose", "cloud_exit_safe", "profiles", "profile_notice",
            "usb_tether"
        };
        return kKeys[id];
    }

    void RefreshFlags() {
        static const bool kDefaults[ANYLINK_FLAG_COUNT] = { true, true, false, false, false, true, true, false, false };
        for (int i = 0; i < static_cast<int>(ANYLINK_FLAG_COUNT); ++i) {
            bool v = kDefaults[i];
            if (!(m_attached && m_ipc.GetConfigFlag(static_cast<unsigned long>(i), v))) {
                v = AnyLinkInstaller_ReadSetting(FlagKey(i), kDefaults[i]);
            }
            m_flags[i] = v;
        }
        ReadSafeBoot();
    }

    // Plugin conocido que choca o puede chocar: el usuario puede quitarlo del ini.
    bool InstSlotRemovable(int slot) const {
        const LaunchIniSlotInfo& si = m_instEnv.slots.slots[slot];
        return !si.isEmpty && !si.isAnyLink && si.row != NULL &&
               (si.row->action == PA_REMOVE || si.row->action == PA_WARN);
    }

    void ReadSafeBoot() {
        m_safeBoot = m_attached ? m_ipc.SafeBoot(ANYLINK_SAFE_BOOT_GET, 0u) : 0u;
        if (m_safeBoot != 0u) {
            m_safeBootSetting = static_cast<int>((m_safeBoot >> 20) & 15u);
        } else {
            m_safeBootSetting = AnyLinkInstaller_ReadNumber("safe_boot", 1);
        }
        if (m_safeBootSetting < 0 || m_safeBootSetting > 2) m_safeBootSetting = 1;
    }

    // Texto de por que este arranque es minimo; vacio si es normal o no se sabe.
    bool SafeBootReason(char* out, size_t cap) const {
        static const ManagerText kPhases[] = {
            MT_SBP_UNKNOWN, MT_SBP_SETTINGS, MT_SBP_KERNEL, MT_SBP_NETWORK, MT_SBP_AMPJACK, MT_SBP_USB,
            MT_SBP_PADS, MT_SBP_GUIDE, MT_SBP_AUDIO, MT_SBP_VOICE, MT_SBP_FIRST_SECONDS
        };
        const unsigned long phase = (m_safeBoot >> 8) & 0xFFu;
        const unsigned long why = (m_safeBoot >> 16) & 15u;
        out[0] = '\0';
        if (m_safeBoot == 0u || why == 0u) return false;
        if (why == 1u) {
            _snprintf(out, cap - 1u, MText(MT_SB_FAILED),
                      MText(phase < sizeof(kPhases) / sizeof(kPhases[0]) ? kPhases[phase] : MT_SBP_UNKNOWN));
        } else {
            _snprintf(out, cap - 1u, "%s", MText(MT_SB_FORCED));
        }
        out[cap - 1u] = '\0';
        return true;
    }

    void ChangeSafeBoot(int dir) {
        const int next = (m_safeBootSetting + dir + 3) % 3;
        const bool ok = m_safeBoot != 0u
            ? m_ipc.SafeBoot(ANYLINK_SAFE_BOOT_SET, static_cast<unsigned long>(next)) != 0u
            : AnyLinkInstaller_WriteNumber("safe_boot", next);
        if (ok) m_safeBootSetting = next;
        ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_FLAG_FAIL));
    }

    void ToggleFlag(int id) {
        const bool next = !m_flags[id];
        const bool ok = m_attached
            ? m_ipc.SetConfigFlag(static_cast<unsigned long>(id), next)
            : AnyLinkInstaller_WriteSetting(FlagKey(id), next);
        if (ok) m_flags[id] = next;
        ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_FLAG_FAIL));
    }

    void AddReportDevice(ReportInput& in, const char* kind, unsigned int vid, unsigned int pid) {
        if (vid == 0u || in.deviceCount >= kReportMaxDevices) return;
        for (int i = 0; i < in.deviceCount; ++i) {
            // Un adaptador Wi-Fi con Bluetooth sale en los dos papeles.
            if (in.devices[i].vid == vid && in.devices[i].pid == pid && strncmp(kind, "WIFI", 4u) != 0) return;
        }
        ReportDevice& d = in.devices[in.deviceCount++];
        d.kind = kind;
        d.vid = vid;
        d.pid = pid;
    }

    // Informe de problema: solo campos permitidos (ver report_builder.h). Se
    // muestra como QR y se guarda en report.txt; no se envia a ningun sitio.
    void BuildReport() {
        static char s_cfg[16384];
        static char s_log[65536];
        ReportInput& in = m_reportIn;
        memset(&in, 0, sizeof(in));
        in.build = ANYLINK_BUILD_ID;
        in.managerVersion = ANYLINK_RELEASE_VERSION_STR;
        in.kernel = XboxKrnlVersion ? XboxKrnlVersion->Build : 0u;
        in.variant = ActivePluginVariantForInstaller();
        RefreshPluginDiag();
        in.hack = m_pluginDiag.hack;
        in.pluginState = m_attached ? PLUGIN_ACTIVE : m_pluginDiag.state;
        in.hardwareKnown = XboxHardwareInfo != NULL;
        in.hardwareFlags = XboxHardwareInfo ? *XboxHardwareInfo : 0u;
        ReadSafeBoot();
        in.safeBoot = m_safeBoot;
        if (in.variant == 0ul) in.variant = static_cast<unsigned long>(in.hack + 1);
        if (m_attached) {
            m_ipc.GetPluginReleaseVersion(in.pluginVersion);
            AddReportDevice(in, "BT-DONGLE", m_status.vendorId, m_status.productId);
            AddReportDevice(in, "WLS", m_wirelessStatus.vendorId, m_wirelessStatus.productId);
            AddReportDevice(in, "ETH", m_usbEnetStatus.vendorId, m_usbEnetStatus.productId);
            // Solo el adaptador y su driver: ni la red, ni la IP, ni el pais.
            AnyLinkWifiInfo wifi;
            if (m_ipc.WifiInfo(wifi)) {
                AddReportDevice(in, Report_WifiKind(wifi.driver), wifi.vid, wifi.pid);
            }
            AddReportDevice(in, "AUDIO", m_usbStatus.vendorId, m_usbStatus.productId);
            AddReportDevice(in, "PAD", m_hidStatus.vid, m_hidStatus.pid);
            AnyLinkDevReportInfo info;
            m_ipc.DeviceReport(ANYLINK_DEVREP_REFRESH, 0u, info);
            for (unsigned long i = 0; i < 12ul; ++i) {
                if (!m_ipc.DeviceReport(ANYLINK_DEVREP_QUERY, i, info) || i >= info.count) break;
                AddReportDevice(in, info.transport == 2u ? "BT" : (info.transport == 3u ? "BLE" : "USB"),
                                info.vid, info.pid);
            }
        }
        // Los que no estan en las tablas. El detalle va en las lineas [DIAG-NEWDEV] del log.
        char fresh[220];
        for (unsigned long i = 0; m_ipc.NewDevice(i, fresh, sizeof(fresh)); ++i) {
            unsigned int vid = 0u, pid = 0u;
            if (sscanf(fresh, "%4x:%4x", &vid, &pid) == 2) AddReportDevice(in, "NEWDEV", vid, pid);
        }
        static const char* const kCfg[3] = {
            "Hdd1:\\Apps\\AnyLink 360\\config.ini",
            "Usb0:\\Apps\\AnyLink 360\\config.ini",
            "IntMu:\\Apps\\AnyLink 360\\config.ini"
        };
        int cfgAt = -1;
        for (int i = 0; i < 3 && cfgAt < 0; ++i) {
            if (FileTxn_ReadText(kCfg[i], s_cfg, sizeof(s_cfg)) == TXN_READ_OK) cfgAt = i;
        }
        in.configText = (cfgAt >= 0) ? s_cfg : NULL;
        in.logText = m_ipc.ReadLogRaw(s_log, sizeof(s_log)) ? s_log : NULL;
        const size_t len = Report_Build(in, kReportFile, m_reportText, sizeof(m_reportText));

        const char* root = (cfgAt == 1) ? "Usb0:" : "Hdd1:";
        char dir[96];
        char path[128];
        _snprintf(dir, sizeof(dir) - 1u, "%s\\Apps", root); dir[sizeof(dir) - 1u] = '\0';
        CreateDirectoryA(dir, NULL);
        _snprintf(dir, sizeof(dir) - 1u, "%s\\Apps\\AnyLink 360", root); dir[sizeof(dir) - 1u] = '\0';
        CreateDirectoryA(dir, NULL);
        _snprintf(path, sizeof(path) - 1u, "%s\\report.txt", dir); path[sizeof(path) - 1u] = '\0';
        FileTxnFs fs;
        m_reportSaved = len > 0u && FileTxn_WriteBuffer(fs, path, m_reportText, len, false) == TXN_OK;

        m_qrSide = -1;      // el codigo se hace al dibujar, con el sitio que haya
        ManagerLog("[REPORT] bytes=%u saved=%d", static_cast<unsigned>(len), m_reportSaved ? 1 : 0);
    }

    // QR de lo que quepa en side pixeles: un texel por modulo mas el margen.
    void BuildReportQr(int side) {
        m_qrSide = side;
        static char s_text[1200];
        static unsigned char s_qr[qrcodegen_BUFFER_LEN_MAX];
        static unsigned char s_tmp[qrcodegen_BUFFER_LEN_MAX];
        static unsigned char s_rgba[(177 + 8) * (177 + 8) * 4];
        m_renderer.ReleaseTexture(m_qrTex);
        m_qrModules = 0;
        const int n = m_reportIn.build ? Report_MakeQr(m_reportIn, side, s_text, sizeof(s_text), s_tmp, s_qr) : 0;
        if (n > 0) {
            const int total = n + 2 * kReportQrQuiet;
            for (int y = 0; y < total; ++y) {
                for (int x = 0; x < total; ++x) {
                    const bool dark = qrcodegen_getModule(s_qr, x - kReportQrQuiet, y - kReportQrQuiet);
                    unsigned char* px = s_rgba + (y * total + x) * 4;
                    px[0] = px[1] = px[2] = dark ? 0 : 255;
                    px[3] = 255;
                }
            }
            m_qrTex = m_renderer.CreateTextureFromRGBA(total, total, s_rgba);
            if (m_qrTex) m_qrModules = total;
        }
        ManagerLog("[REPORT] sitio=%d qr=%d bytes=%u", side, m_qrModules,
                   static_cast<unsigned>(n > 0 ? strlen(s_text) : 0u));
    }

    void RenderCompactReport() {
        CompactBox b = HandDrawn();
        b.y = CompactFlow::Paragraph(m_renderer, b.x, b.y, b.w, g_colTextLight, MText(MT_REPORT_HINT));
        const float top = CompactFlow::Paragraph(m_renderer, b.x, b.y, b.w,
                                                 m_reportSaved ? g_colLimeTop : D3DCOLOR_ARGB(255, 255, 145, 95),
                                                 MText(m_reportSaved ? MT_REPORT_SAVED : MT_REPORT_SAVE_FAIL)) + 4.0f;
        const float room = CompactFlow::Get().Box().y + b.h - top;
        const int avail = static_cast<int>(room < b.w ? room : b.w);
        if (m_qrSide != avail) BuildReportQr(avail);
        const int my = m_qrModules > 0 ? avail / m_qrModules : 0;
        if (!m_qrTex || my < 1) {
            CompactFlow::Paragraph(m_renderer, b.x, top, b.w, g_colTextLight, MText(MT_REPORT_NO_QR));
            return;
        }
        // Cada modulo, un numero entero de pixeles de la pantalla tambien a lo ancho.
        const float kx = m_renderer.GetPixelX();
        int mx = static_cast<int>(static_cast<float>(my) * kx + 0.5f);
        if (mx < 1) mx = 1;
        const float qw = static_cast<float>(mx * m_qrModules) / kx, qh = static_cast<float>(my * m_qrModules);
        m_renderer.DrawTextureSharp(m_qrTex, floorf((b.x + (b.w - qw) * 0.5f) * kx) / kx, floorf(top), qw, qh);
    }

    void RenderSubReport(float px, float py, float pw, float ph) {
        if (m_ui.Flow()) {
            RenderCompactReport();
            return;
        }
        const float u = m_renderer.GetUiScale();
        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float scale = ClampF(1.45f * u, 0.90f, 2.0f);
        float y = py + 66.0f * u;
        m_renderer.DrawTextFitted(boxX, y, boxW, scale, scale * 0.7f, g_colTextLight, MText(MT_REPORT_HINT));
        y += 24.0f * u;
        m_renderer.DrawTextFitted(boxX, y, boxW, scale, scale * 0.7f,
                                  m_reportSaved ? g_colLimeTop : D3DCOLOR_ARGB(255, 255, 145, 95),
                                  MText(m_reportSaved ? MT_REPORT_SAVED : MT_REPORT_SAVE_FAIL));
        y += 28.0f * u;
        const float availH = py + ph - 8.0f * u - y;
        const float avail = (availH < boxW) ? availH : boxW;
        if (m_qrSide != static_cast<int>(avail)) BuildReportQr(static_cast<int>(avail));
        if (!m_qrTex || m_qrModules <= 0 || avail < static_cast<float>(m_qrModules)) {
            m_renderer.DrawTextFitted(boxX, y, boxW, scale, scale * 0.7f, g_colTextLight, MText(MT_REPORT_NO_QR));
            return;
        }
        const float side = static_cast<float>(m_qrModules) *
                           static_cast<float>(static_cast<int>(avail) / m_qrModules);
        m_renderer.DrawTextureSharp(m_qrTex, boxX + (boxW - side) * 0.5f, y, side, side);
    }

    void RenderSubAdvSettings(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float scale = ClampF(1.45f * u, 0.90f, 2.0f);
        m_ui.DrawTextWrapped(boxX, py + 66.0f * u, boxW, scale, scale * 11.0f,
                                   D3DCOLOR_ARGB(255, 255, 210, 130), MText(MT_ADV_WARN), 3);
        static const ManagerText kLabels[5] = {
            MT_ADV_BLE_KEEPALIVE, MT_ADV_BT_WORKER, MT_ADV_SWITCH_INIT, MT_ADV_DIAG, MT_ADV_CLOUD_EXIT
        };
        const float rowsTop = py + 130.0f * u;
        const float rowStep = (ph - 142.0f * u) / 7.8f;
        for (int i = 0; i < 5; ++i) {
            DrawMenuRow(boxX, rowsTop + rowStep * static_cast<float>(i), boxW, rowStep * 0.84f,
                        MText(kLabels[i]), m_flags[i + 1] ? MText(MT_ON) : MText(MT_OFF),
                        m_advCursor == i, m_advCursor == i ? 1.0f : 0.0f);
        }
        DrawMenuRow(boxX, rowsTop + rowStep * 5.0f, boxW, rowStep * 0.84f, MText(MT_SB_LABEL),
                    MText(m_safeBootSetting == 0 ? MT_OFF : m_safeBootSetting == 2 ? MT_SB_ALWAYS : MT_SB_AUTO),
                    m_advCursor == 5, m_advCursor == 5 ? 1.0f : 0.0f);
        DrawMenuRow(boxX, rowsTop + rowStep * 6.0f, boxW, rowStep * 0.84f, MText(MT_SB_CLEAR), "[A]",
                    m_advCursor == 6, m_advCursor == 6 ? 1.0f : 0.0f);
        char why[256];
        if (!SafeBootReason(why, sizeof(why)) && m_safeBoot != 0u) {
            _snprintf(why, sizeof(why) - 1u, MText(MT_SB_NORMAL), static_cast<unsigned int>(m_safeBoot & 0xFFu));
            why[sizeof(why) - 1u] = '\0';
        }
        m_ui.DrawTextFitted(boxX, rowsTop + rowStep * 7.05f, boxW, scale, scale * 0.7f, g_colTextLight, why);
    }

    // --- Wi-Fi (6.0 W8). Todo lo que se ensena viene del plugin; aqui solo se elige.

    bool WifiCanScan() const {
        return m_wifiInfo.enabled && m_wifiInfo.running && m_wifiInfo.driver != 0u;
    }

    static bool SameSsid(const AnyLinkWifiNet& a, const AnyLinkWifiNet& b) {
        return a.ssidLen == b.ssidLen && memcmp(a.ssid, b.ssid, a.ssidLen <= 32u ? a.ssidLen : 32u) == 0;
    }

    void WifiNotice(ManagerText id) {
        m_wifiNotice = id;
        m_wifiNoticeMs = AnyLink_NowMs();
    }

    void OpenWifiPage(WifiPage page) {
        if (m_wifiPage == WIFI_PAGE_MAIN) m_wifiMainCursor = m_wifiCursor;
        m_wifiPage = page;
        m_wifiCursor = page == WIFI_PAGE_MAIN ? m_wifiMainCursor : 0;
        m_wifiScroll = 0;
        m_wifiCountry = -1;
        m_wifiForgetMs = 0;
        m_wifiPollMs = AnyLink_NowMs() - 1000u;
        PollWifi();
    }

    int WifiRows(int rows[WIFI_ROW_FORGET + kWifiNets]) const {
        int n = 0;
        if (m_wifiPage == WIFI_PAGE_NET) {
            if ((m_wifiNet.flags & ANYLINK_WIFI_NET_CURRENT) == 0u) rows[n++] = WIFI_ROW_JOIN;
            rows[n++] = WIFI_ROW_AUTO;
            if ((m_wifiNet.flags & ANYLINK_WIFI_NET_KEY) != 0u) {
                // Sin WPA3 en el adaptador no hay nada que elegir, salvo deshacerlo.
                if (m_wifiInfo.wpa3 || m_wifiNet.policy == 2u) rows[n++] = WIFI_ROW_SECURITY;
                rows[n++] = WIFI_ROW_PASS;
            }
            rows[n++] = WIFI_ROW_FORGET;
            return n;
        }
        if (m_wifiPage == WIFI_PAGE_MAIN) {
            rows[n++] = WIFI_ROW_ENABLE;
            if (m_wifiInfo.enabled && m_wifiInfo.running && m_wifiInfo.vid != 0u) rows[n++] = WIFI_ROW_ADAPTER;
            rows[n++] = WIFI_ROW_COUNTRY;
            rows[n++] = WIFI_ROW_TETHER;
            rows[n++] = WIFI_ROW_SAVED;
            if (!WifiCanScan()) return n;
            rows[n++] = WIFI_ROW_SCAN;
            rows[n++] = WIFI_ROW_HIDDEN;
        }
        const int nets = m_wifiPage == WIFI_PAGE_SAVED ? m_wifiSavedCount : m_wifiSeenCount;
        for (int i = 0; i < nets; ++i) rows[n++] = WIFI_ROW_NET + i;
        return n;
    }

    const AnyLinkWifiNet& WifiNetOf(int row) const {
        return m_wifiPage == WIFI_PAGE_SAVED ? m_wifiSaved[row - WIFI_ROW_NET] : m_wifiSeen[row - WIFI_ROW_NET];
    }

    // Dos veces por segundo con la pantalla abierta. El cursor sigue a su fila aunque
    // la lista cambie de orden.
    void PollWifi() {
        const DWORD now = AnyLink_NowMs();
        if (m_screen != SCREEN_WIFI || !m_attached || now - m_wifiPollMs < 500u) return;
        m_wifiPollMs = now;
        int rows[WIFI_ROW_FORGET + kWifiNets];
        int n = WifiRows(rows);
        const int was = m_wifiCursor < n ? rows[m_wifiCursor] : -1;
        AnyLinkWifiNet at;
        memset(&at, 0, sizeof(at));
        if (was >= WIFI_ROW_NET) at = WifiNetOf(was);

        m_tether = m_ipc.TetherState();
        if (!m_ipc.WifiInfo(m_wifiInfo)) memset(&m_wifiInfo, 0, sizeof(m_wifiInfo));
        m_wifiSavedCount = m_ipc.WifiList(ANYLINK_WIFI_LIST_SAVED, m_wifiSaved, kWifiNets);
        m_wifiSeenCount = m_ipc.WifiList(ANYLINK_WIFI_LIST_SEEN, m_wifiSeen, kWifiNets);
        if (m_wifiScanGen != m_wifiInfo.listGen || now - m_wifiScanMs > 20000u) m_wifiScanMs = 0;

        if (m_wifiPage == WIFI_PAGE_NET) {
            int i = 0;
            while (i < m_wifiSavedCount && !SameSsid(m_wifiSaved[i], m_wifiNet)) ++i;
            if (i < m_wifiSavedCount) m_wifiNet = m_wifiSaved[i];
            else {
                m_wifiPage = m_wifiBack;        // ya no esta guardada
                m_wifiCursor = 0;
                m_wifiScroll = 0;
                m_wifiForgetMs = 0;
            }
        }
        n = WifiRows(rows);
        for (int i = 0; i < n; ++i) {
            if (was >= WIFI_ROW_NET ? (rows[i] >= WIFI_ROW_NET && SameSsid(WifiNetOf(rows[i]), at)) : rows[i] == was) {
                m_wifiCursor = i;
                break;
            }
        }
        if (m_wifiCursor >= n) m_wifiCursor = n > 0 ? n - 1 : 0;
    }

    void WifiRequest(const AnyLinkWifiNet& net) {
        WifiText_Wipe(&m_wifiReq, sizeof(m_wifiReq));
        memcpy(m_wifiReq.ssid, net.ssid, sizeof(m_wifiReq.ssid));
        m_wifiReq.ssidLen = net.ssidLen;
        m_wifiReq.policy = net.policy;
        m_wifiReq.hidden = (net.flags & ANYLINK_WIFI_NET_HIDDEN) != 0u ? 1u : 0u;
        const bool saved = (net.flags & ANYLINK_WIFI_NET_SAVED) != 0u;
        m_wifiReq.autoConnect = !saved || (net.flags & ANYLINK_WIFI_NET_AUTO) != 0u ? 1u : 0u;
    }

    // op sobre la red de m_wifiReq (o sin red). Devuelve si salio bien; si no, avisa.
    bool WifiSend(unsigned long op, unsigned long value) {
        const unsigned int r = m_ipc.WifiDo(op, value, &m_wifiReq);
        WifiText_Wipe(&m_wifiReq, sizeof(m_wifiReq));
        m_wifiPollMs = AnyLink_NowMs() - 1000u;
        if (r == ANYLINK_WIFI_R_OK) return true;
        WifiNotice(r == ANYLINK_WIFI_R_FULL ? MT_WIFI_FULL : r == ANYLINK_WIFI_R_BAD_KEY ? MT_WIFI_BAD_PASS :
                   r == ANYLINK_WIFI_R_TRIED ? MT_WIFI_DRIVER_TRIED : MT_WIFI_FAILED);
        return false;
    }

    void WifiSaveAndJoin() {
        if (!WifiSend(ANYLINK_WIFI_DO_SAVE, 0u)) return;
        WifiNotice(MT_WIFI_JOINING);
        if (m_wifiPage != WIFI_PAGE_MAIN) OpenWifiPage(WIFI_PAGE_MAIN);
    }

    void WifiSearch() {
        if (!WifiSend(ANYLINK_WIFI_DO_SCAN, 0u)) return;
        m_wifiScanGen = m_wifiInfo.listGen;
        m_wifiScanMs = AnyLink_NowMs();
    }

    void WifiSelectNet(const AnyLinkWifiNet& net) {
        if ((net.flags & ANYLINK_WIFI_NET_SAVED) != 0u) {
            m_wifiNet = net;
            m_wifiBack = m_wifiPage;
            OpenWifiPage(WIFI_PAGE_NET);
        } else if ((net.flags & ANYLINK_WIFI_NET_USABLE) == 0u) {
            WifiNotice(WifiText_Blocked(net.block));
        } else {
            WifiRequest(net);
            if (net.security == WIFI_NET_OPEN) {
                m_wifiReq.passMode = static_cast<unsigned char>(ANYLINK_WIFI_PASS_NONE);
                WifiSaveAndJoin();
            } else {
                OpenKeyboard(true, net.security, false);
            }
        }
    }

    void HandleWifiInput(const InputState& in) {
        if (!m_ipc.HasWifi()) return;
        int rows[WIFI_ROW_FORGET + kWifiNets];
        const int n = WifiRows(rows);
        if (n == 0) return;                     // sin redes guardadas: solo queda volver
        if (m_wifiCursor >= n) m_wifiCursor = n - 1;
        if (in.up || in.down) {
            m_wifiCursor = (m_wifiCursor + (in.up ? n - 1 : 1)) % n;
            m_wifiCountry = -1;
            m_wifiForgetMs = 0;
            m_wifiNotice = MT_COUNT;
            return;
        }
        if (in.pressX && m_wifiPage == WIFI_PAGE_MAIN && WifiCanScan()) {
            WifiSearch();
            return;
        }
        const int row = rows[m_wifiCursor];
        const int step = in.left ? -1 : 1;
        const bool change = in.left || in.right || in.pressA;
        if (row >= WIFI_ROW_NET) {
            if (in.pressA) {
                const AnyLinkWifiNet net = WifiNetOf(row);      // copia: abrir la ficha refresca la lista
                WifiSelectNet(net);
            }
        } else if (row == WIFI_ROW_ENABLE && change) {
            WifiSend(ANYLINK_WIFI_DO_ENABLE, m_wifiInfo.enabled ? 0u : 1u);
        } else if (row == WIFI_ROW_ADAPTER && change) {
            const unsigned char now = m_wifiInfo.driverManual ? m_wifiInfo.driver : 0u;
            const bool several = (m_wifiInfo.driverMask & (m_wifiInfo.driverMask - 1u)) != 0u;
            if (!several && now == 0u) {
                WifiNotice(MT_WIFI_ONE_DRIVER);
            } else {
                const unsigned char next = WifiText_NextDriver(m_wifiInfo.driverMask, m_wifiInfo.driverFailed, now, step);
                if (next == now) WifiNotice(MT_WIFI_DRIVER_TRIED);
                else WifiSend(ANYLINK_WIFI_DO_DRIVER, next);
            }
        } else if (row == WIFI_ROW_COUNTRY && change) {
            const int saved = WifiText_CountryFind(m_wifiInfo.country);
            const int count = WifiText_CountryCount();
            if (!in.pressA) {
                m_wifiCountry = ((m_wifiCountry < 0 ? saved : m_wifiCountry) + step + count) % count;
            } else if (m_wifiCountry < 0) {
                m_wifiCountry = saved;          // ensena como se cambia
            } else {
                const bool other = m_wifiCountry != saved;
                WifiText_CountryAt(m_wifiCountry, m_wifiReq.country);
                m_wifiCountry = -1;
                if (other && WifiSend(ANYLINK_WIFI_DO_COUNTRY, 0u)) WifiNotice(MT_WIFI_COUNTRY_SAVED);
            }
        } else if (row == WIFI_ROW_TETHER && change) {
            ToggleFlag(ANYLINK_FLAG_USB_TETHER);
        } else if (row == WIFI_ROW_SAVED && in.pressA) {
            OpenWifiPage(WIFI_PAGE_SAVED);
        } else if (row == WIFI_ROW_SCAN && in.pressA) {
            WifiSearch();
        } else if (row == WIFI_ROW_HIDDEN && in.pressA) {
            OpenKeyboard(false, WIFI_NET_WPA2, true);
        } else if (row == WIFI_ROW_JOIN && in.pressA) {
            if (m_wifiNet.block != 0u) {
                WifiNotice(WifiText_Blocked(m_wifiNet.block));
            } else {
                WifiRequest(m_wifiNet);
                if (WifiSend(ANYLINK_WIFI_DO_JOIN, 0u)) {
                    OpenWifiPage(WIFI_PAGE_MAIN);
                }
            }
        } else if (row == WIFI_ROW_AUTO && change) {
            WifiRequest(m_wifiNet);
            WifiSend(ANYLINK_WIFI_DO_AUTO, (m_wifiNet.flags & ANYLINK_WIFI_NET_AUTO) != 0u ? 0u : 1u);
        } else if (row == WIFI_ROW_SECURITY && change) {
            const unsigned long next = m_wifiInfo.wpa3 ? (m_wifiNet.policy + (step < 0 ? 2u : 1u)) % 3u : 0u;
            WifiRequest(m_wifiNet);
            WifiSend(ANYLINK_WIFI_DO_POLICY, next);
        } else if (row == WIFI_ROW_PASS && in.pressA) {
            WifiRequest(m_wifiNet);
            OpenKeyboard(true, m_wifiNet.policy == 2u ? static_cast<unsigned char>(WIFI_NET_WPA3) : m_wifiNet.security, false);
        } else if (row == WIFI_ROW_FORGET && in.pressA) {
            const DWORD now = AnyLink_NowMs();
            if (m_wifiForgetMs == 0u || now - m_wifiForgetMs > 6000u) {
                m_wifiForgetMs = now | 1u;
                WifiNotice(MT_WIFI_FORGET_ASK);
                return;
            }
            m_wifiForgetMs = 0;
            WifiRequest(m_wifiNet);
            if (WifiSend(ANYLINK_WIFI_DO_FORGET, 0u)) {
                WifiNotice(MT_WIFI_FORGOTTEN);
                OpenWifiPage(m_wifiBack);
            }
        }
    }

    // --- Teclado: el propio (osk.h) o el de la consola, segun keyboard= de config.ini.

    void ReadKeyboardSetting() {
        char v[16];
        m_kbConsole = AnyLinkInstaller_ReadText("keyboard", v, sizeof(v)) && _stricmp(v, "console") == 0;
    }

    void ToggleKeyboardSetting() {
        const bool next = !m_kbConsole;
        const bool ok = AnyLinkInstaller_WriteText("keyboard", next ? "console" : "anylink");
        if (ok) m_kbConsole = next;
        ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_FLAG_FAIL));
    }

    // --- Forma de la imagen y tamano del texto. Se prueban en pantalla y solo se guardan
    // cuando el usuario confirma: si no contesta, o la consola se apaga, sigue lo anterior.

    static const unsigned int kScreenTrialMs = 15000u;

    void ReadScreenSettings() {
        static const char* const kAspect[MANAGER_ASPECT_COUNT] = { "auto", "4:3", "16:9" };
        char v[16];
        m_aspectPref = MANAGER_ASPECT_AUTO;
        if (AnyLinkInstaller_ReadText("screen_aspect", v, sizeof(v))) {
            for (int i = 0; i < MANAGER_ASPECT_COUNT; ++i) if (_stricmp(v, kAspect[i]) == 0) m_aspectPref = i;
        }
        m_largeText = AnyLinkInstaller_ReadText("text_size", v, sizeof(v)) && _stricmp(v, "large") == 0;
        m_renderer.SetScreenPrefs(m_aspectPref, m_largeText);
    }

    void TryScreenSetting(int aspect, bool large) {
        m_screenTrial = true;
        m_trialAspect = aspect;
        m_trialLarge = large;
        m_trialMs = AnyLink_NowMs();
        m_toastTimer = 0.0f;
        m_renderer.SetScreenPrefs(aspect, large);
    }

    void EndScreenTrial(bool keep) {
        m_screenTrial = false;
        if (!keep) {
            m_renderer.SetScreenPrefs(m_aspectPref, m_largeText);
            ShowToast(MText(MT_SCREEN_REVERTED));
            return;
        }
        static const char* const kAspect[MANAGER_ASPECT_COUNT] = { "auto", "4:3", "16:9" };
        bool ok = true;
        if (m_trialAspect != m_aspectPref) ok = AnyLinkInstaller_WriteText("screen_aspect", kAspect[m_trialAspect]);
        if (ok && m_trialLarge != m_largeText) ok = AnyLinkInstaller_WriteText("text_size", m_trialLarge ? "large" : "normal");
        m_aspectPref = m_trialAspect;       // sin guardar vale hasta salir
        m_largeText = m_trialLarge;
        ShowToast(MText(ok ? MT_TOAST_SAVED : MT_FLAG_FAIL));
    }

    // Una vez por fotograma, con cualquier pantalla o menu de la consola abiertos.
    void TickScreen() {
        const unsigned int now = AnyLink_NowMs();
        if (m_screenTrial && now - m_trialMs >= kScreenTrialMs) EndScreenTrial(false);
        if (now - m_videoPollMs < 1000u) return;
        m_videoPollMs = now;
        if (m_renderer.PollVideoMode()) m_qrSide = -1;
    }

    void RenderScreenTrial() {
        const unsigned int gone = AnyLink_NowMs() - m_trialMs;
        const unsigned int left = gone < kScreenTrialMs ? (kScreenTrialMs - gone + 999u) / 1000u : 0u;
        char what[96], when[160];
        _snprintf(what, sizeof(what) - 1u, "%s  |  %s", AspectText(m_trialAspect), MText(m_trialLarge ? MT_TEXT_LARGE : MT_TEXT_NORMAL));
        what[sizeof(what) - 1u] = '\0';
        _snprintf(when, sizeof(when) - 1u, MText(MT_SCREEN_ASK), left);
        when[sizeof(when) - 1u] = '\0';
        const CompactPrompt p[2] = {
            { 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_SCREEN_KEEP) }, { 'B', D3DCOLOR_ARGB(255, 215, 52, 42), MText(MT_CANCEL) }
        };
        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAlpha();
        m_renderer.DrawRectSolid(0.0f, 0.0f, static_cast<float>(m_renderer.GetWidth()), static_cast<float>(m_renderer.GetHeight()),
                                 D3DCOLOR_ARGB(150, 0, 8, 2));
        RenderCompactDialog(MText(MT_CFG_SCREEN_SHAPE), what, when, p, 2);
    }

    static const char* AspectText(int aspect) {
        return aspect == MANAGER_ASPECT_4X3 ? "4:3" : aspect == MANAGER_ASPECT_16X9 ? "16:9" : MText(MT_SET_AUTO);
    }

    static bool CheckWifiPass(const wchar_t* text, void* security) {
        AnyLinkWifiRequest req;
        memset(&req, 0, sizeof(req));
        const bool ok = WifiText_Password(text, *static_cast<const unsigned char*>(security), &req);
        WifiText_Wipe(&req, sizeof(req));
        return ok;
    }

    static bool CheckWifiSsid(const wchar_t* text, void*) {
        unsigned char ssid[32];
        return WifiText_WideToUtf8(text, ssid, sizeof(ssid)) > 0;
    }

    // Pide un texto. Al aceptar queda en m_kb.text y KeyboardDone lo reparte segun
    // 'purpose'. Otro campo (X4: perfiles; X6: frase del respaldo) es un valor mas en
    // TextPurpose, su caso en KeyboardDone y una llamada aqui. title y hint en UTF-8.
    void AskText(TextPurpose purpose, const OskField& field, const char* title, const char* hint) {
        WifiText_Wipe(&m_kb, sizeof(m_kb));
        m_kb.purpose = purpose;
        m_kb.field = field;
        _snprintf(m_kb.titleUtf8, sizeof(m_kb.titleUtf8) - 1u, "%s", title);
        _snprintf(m_kb.hintUtf8, sizeof(m_kb.hintUtf8) - 1u, "%s", hint);
        ReadKeyboardSetting();
        m_wifiNotice = MT_COUNT;
        if (m_kbConsole || m_kbBroken) {
            OpenConsoleKeyboard(0u);
            return;
        }
        m_osk.Open(field, m_lang);
        m_kb.lastMs = AnyLink_NowMs();
        AnyLinkHidStatus hid;
        if (m_attached && m_ipc.GetHidStatus(hid)) {   // la tecla anterior no se escribe
            m_kb.usbSeq = hid.kbmKeySeq;
            m_kb.usbKnown = true;
        }
        WifiText_Wipe(&hid, sizeof(hid));
        XINPUT_KEYSTROKE stroke;                        // lo que quedara en cola no se escribe
        for (int i = 0; i < 32; ++i) {
            if (XInputGetKeystroke(XUSER_INDEX_ANY, XINPUT_FLAG_KEYBOARD, &stroke) != ERROR_SUCCESS) break;
        }
        m_kb.state = KB_OWN;
    }

    void OpenConsoleKeyboard(DWORD delayMs) {
        WifiText_Utf8ToWide(m_kb.titleUtf8, m_kb.title, 64);
        WifiText_Utf8ToWide(m_kb.hintUtf8, m_kb.hint, 128);
        m_kb.tries = 0;
        m_kb.nextMs = AnyLink_NowMs() + delayMs;
        m_kb.state = KB_OPENING;
    }

    // password: pide la clave de m_wifiReq; si no, el nombre de una red oculta.
    void OpenKeyboard(bool password, unsigned char security, bool hidden) {
        OskField field;
        memset(&field, 0, sizeof(field));
        field.password = password;
        field.basicOnly = password;
        field.allowEmpty = password && hidden;
        field.minChars = password && security != WIFI_NET_WPA3 ? 8 : 1;
        field.maxChars = password ? 64 : 32;
        field.maxBytes = field.maxChars;
        field.check = password ? CheckWifiPass : CheckWifiSsid;
        field.ctx = &m_kb.security;
        char hint[384];
        if (password) {
            char name[33];
            WifiText_Ssid(m_wifiReq.ssid, m_wifiReq.ssidLen, name, sizeof(name));
            _snprintf(hint, sizeof(hint) - 1u, "%s: %s", name, MText(hidden ? MT_WIFI_KB_PASS_OPEN : MT_WIFI_KB_PASS_HINT));
        } else {
            _snprintf(hint, sizeof(hint) - 1u, "%s", MText(MT_WIFI_KB_SSID_HINT));
        }
        hint[sizeof(hint) - 1u] = '\0';
        AskText(password ? TEXT_WIFI_PASS : TEXT_WIFI_SSID, field, MText(password ? MT_WIFI_KB_PASS : MT_WIFI_KB_SSID), hint);
        m_kb.security = security;
        m_kb.hidden = hidden;
    }

    // --- El teclado propio. La pantalla sigue viva debajo.

    // La Guia (u otra ventana del sistema) se ha abierto desde el fotograma anterior.
    void PollSystemUi() {
        m_sysUiOpened = false;
        DWORD id = 0;
        ULONG_PTR param = 0;
        for (int i = 0; m_sysListener && i < 32 && XNotifyGetNext(m_sysListener, 0, &id, &param); ++i) {
            if (id == XN_SYS_UI && param != 0) m_sysUiOpened = true;
        }
    }

    void TickOwnKeyboardSafe() {
        __try {
            TickOwnKeyboard();
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            OwnKeyboardFailed(GetExceptionCode());
        }
    }

    void DrawOwnKeyboardSafe() {
        __try {
            OskDraw(m_renderer, m_osk, PadColors(), m_kb.titleUtf8, m_kb.hintUtf8, m_timeSec);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            OwnKeyboardFailed(GetExceptionCode());
        }
    }

    // El propio fallo: el de la consola, ahora y en lo que queda de sesion.
    void OwnKeyboardFailed(DWORD code) {
        ManagerLog("[KB] own keyboard exception 0x%08X", static_cast<unsigned>(code));
        m_kbBroken = true;
        m_osk.Close();
        if (m_kb.state != KB_OWN) return;
        ShowToast(MText(MT_OSK_FAIL));
        OpenConsoleKeyboard(250u);
    }

    void TickOwnKeyboard() {
        const DWORD now = AnyLink_NowMs();
        const unsigned int ms = static_cast<unsigned int>(now - m_kb.lastMs);
        m_kb.lastMs = now;
        if (m_sysUiOpened) {
            CloseKeyboard();
            ShowToast(MText(MT_OSK_GUIDE));
            return;
        }
        // Todos los mandos a la vez.
        OskPad pad;
        memset(&pad, 0, sizeof(pad));
        bool present = false;
        for (DWORD p = 0; p < 4u; ++p) {
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            if (XInputGetState(p, &st) != ERROR_SUCCESS) continue;
            present = true;
            pad.buttons |= st.Gamepad.wButtons;
            if (st.Gamepad.bLeftTrigger > pad.lt) pad.lt = st.Gamepad.bLeftTrigger;
            if (st.Gamepad.bRightTrigger > pad.rt) pad.rt = st.Gamepad.bRightTrigger;
            if (abs(static_cast<int>(st.Gamepad.sThumbLX)) > abs(static_cast<int>(pad.lx))) pad.lx = st.Gamepad.sThumbLX;
            if (abs(static_cast<int>(st.Gamepad.sThumbLY)) > abs(static_cast<int>(pad.ly))) pad.ly = st.Gamepad.sThumbLY;
        }
        if (!present && m_hidStatus.attached && m_hidStatus.ready) {     // sin inyeccion: el mando HID directo
            present = true;
            pad.buttons = m_hidStatus.buttons;
            pad.lt = m_hidStatus.leftTrigger;
            pad.rt = m_hidStatus.rightTrigger;
            pad.lx = m_hidStatus.leftX;
            pad.ly = m_hidStatus.leftY;
        }

        const int row = m_osk.Row(), col = m_osk.Col(), len = m_osk.Length(), page = m_osk.Page();
        OskResult result = OSK_OPEN;
        // Teclado USB que lee AnyLink. Se consulta despues de los mandos: sus teclas
        // pueden estar mapeadas a botones y entonces esos botones no cuentan.
        AnyLinkHidStatus hid;
        if (m_attached && m_ipc.GetHidStatus(hid)) {
            if (hid.keyboardConnected) present = true;
            if (!m_kb.usbKnown) {
                m_kb.usbKnown = true;
                m_kb.usbSeq = hid.kbmKeySeq;
            } else if (hid.kbmKeySeq != m_kb.usbSeq) {
                m_kb.usbSeq = hid.kbmKeySeq;
                m_kb.usbMs = now | 1u;
                result = m_osk.UsbKey(hid.kbmLastKey, hid.kbmReserved2);
            }
            if (hid.lastKey != 0) m_kb.usbMs = now | 1u;
        }
        WifiText_Wipe(&hid, sizeof(hid));                // lleva la ultima tecla
        const bool usbTyping = m_kb.usbMs != 0u && now - m_kb.usbMs < 300u;
        // Chatpad o teclado que maneja la consola.
        XINPUT_KEYSTROKE stroke;
        for (int i = 0; i < 8 && result == OSK_OPEN; ++i) {
            memset(&stroke, 0, sizeof(stroke));
            if (XInputGetKeystroke(XUSER_INDEX_ANY, XINPUT_FLAG_KEYBOARD, &stroke) != ERROR_SUCCESS) break;
            present = true;
            if (!usbTyping && (stroke.Flags & (XINPUT_KEYSTROKE_KEYDOWN | XINPUT_KEYSTROKE_REPEAT)) != 0) {
                result = m_osk.NativeKey(static_cast<wchar_t>(stroke.Unicode), stroke.VirtualKey);
            }
        }
        WifiText_Wipe(&stroke, sizeof(stroke));
        if (usbTyping) memset(&pad, 0, sizeof(pad));
        if (result == OSK_OPEN) result = m_osk.Update(pad, ms, present);

        if (result == OSK_OPEN) {
            if (m_osk.Length() != len || m_osk.Page() != page) m_uiAudio.PlayClick();
            else if (m_osk.Row() != row || m_osk.Col() != col) m_uiAudio.PlayMove();
        } else if (result == OSK_ACCEPT) {
            m_uiAudio.PlayClick();
            WifiText_Wipe(m_kb.text, sizeof(m_kb.text));
            memcpy(m_kb.text, m_osk.Text(), static_cast<size_t>(m_osk.Length()) * sizeof(wchar_t));
            m_osk.Close();
            m_kb.state = KB_RELEASE;
            m_kb.nextMs = now;
            KeyboardDone();
            if (m_kb.state == KB_RELEASE) CloseKeyboard();
        } else if (result == OSK_CONSOLE) {
            m_osk.Close();
            OpenConsoleKeyboard(250u);
        } else {
            m_uiAudio.PlayBack();
            CloseKeyboard();
            if (result == OSK_LOST) ShowToast(MText(MT_OSK_LOST));
        }
    }

    void TickKeyboard() {
        const DWORD now = AnyLink_NowMs();
        if (m_kb.state == KB_OPENING) {
            if (static_cast<LONG>(now - m_kb.nextMs) < 0) return;
            // Justo despues de cerrar otro teclado la consola lo rechaza un momento.
            // Sin sesion iniciada vale cualquier mando.
            DWORD user = static_cast<DWORD>(m_activePlayer);
            if ((m_kb.tries & 1) != 0 || XUserGetSigninState(user) == eXUserSigninState_NotSignedIn) user = XUSER_INDEX_ANY;
            memset(&m_kb.ov, 0, sizeof(m_kb.ov));
            const DWORD chars = m_kb.field.maxChars > 64 ? static_cast<DWORD>(m_kb.field.maxChars) + 1u : 65u;
            const DWORD r = XShowKeyboardUI(user, VKBD_LATIN_FULL, L"", m_kb.title, m_kb.hint, m_kb.text, chars, &m_kb.ov);
            if (r == ERROR_IO_PENDING) {
                m_kb.state = KB_OPEN;
            } else if (++m_kb.tries >= 12) {
                ManagerLog("[WIFI] keyboard error=%lu", static_cast<unsigned long>(r));
                WifiNotice(MT_WIFI_KB_FAIL);
                CloseKeyboard();
            } else {
                m_kb.nextMs = now + 250u;
            }
        } else if (m_kb.state == KB_OPEN) {
            if (!XHasOverlappedIoCompleted(&m_kb.ov)) return;
            const DWORD r = XGetOverlappedResult(&m_kb.ov, NULL, FALSE);
            const DWORD ext = XGetOverlappedExtendedError(&m_kb.ov);
            m_kb.state = KB_RELEASE;
            m_kb.nextMs = now;
            if (r == ERROR_SUCCESS && ext == ERROR_SUCCESS) {
                m_kb.text[kOskMaxText] = 0;
                KeyboardDone();
            }
            // Cancelado: no cambia nada. Si se abrio otro, sigue con ese.
            if (m_kb.state == KB_RELEASE) CloseKeyboard();
        } else {
            // El boton que cerro el teclado no debe pulsar nada aqui.
            bool held = m_prevHidFallbackBtns != 0;
            for (int p = 0; p < 4; ++p) held = held || m_prevPadButtons[p] != 0 || m_prevPadDir[p] != 0;
            if (!held || now - m_kb.nextMs > 2000u) m_kb.state = KB_IDLE;
        }
    }

    void KeyboardDone() {
        if (m_kb.purpose == TEXT_WIZ_SSID) {
            m_wiWiz.SsidTyped(m_wiHost, m_kb.text);
            return;
        }
        if (m_kb.purpose == TEXT_WIZ_PASS) {
            m_wiWiz.PassTyped(m_wiHost, m_kb.text);
            return;
        }
        if (m_kb.purpose == TEXT_BACKUP_PHRASE) {
            // La segunda vez vuelve a abrir el teclado: no se le puede dejar m_kb a medio usar.
            wchar_t phrase[sizeof(m_kb.text) / sizeof(m_kb.text[0])];
            memcpy(phrase, m_kb.text, sizeof(phrase));
            WifiText_Wipe(m_kb.text, sizeof(m_kb.text));
            m_backup.PhraseTyped(m_backupHost, phrase);
            WifiText_Wipe(phrase, sizeof(phrase));
            return;
        }
        if (m_kb.purpose == TEXT_PROFILE_NAME || m_kb.purpose == TEXT_PROFILE_ID) {
            unsigned char text[4 * kOskMaxText];
            const int len = WifiText_WideToUtf8(m_kb.text, text, sizeof(text) - 1u);
            if (len < 0) return;
            text[len] = 0u;
            m_profiles.Typed(m_profileBridge, reinterpret_cast<const char*>(text), m_kb.purpose == TEXT_PROFILE_ID);
            return;
        }
        if (m_kb.purpose == TEXT_WIFI_SSID) {
            WifiText_Wipe(&m_wifiReq, sizeof(m_wifiReq));
            const int len = WifiText_WideToUtf8(m_kb.text, m_wifiReq.ssid, sizeof(m_wifiReq.ssid));
            if (len < 0) {
                WifiNotice(MT_WIFI_BAD_SSID);
                return;
            }
            m_wifiReq.ssidLen = static_cast<unsigned char>(len);
            m_wifiReq.hidden = 1u;
            m_wifiReq.autoConnect = 1u;
            OpenKeyboard(true, WIFI_NET_WPA2, true);
            return;
        }
        if (m_kb.hidden && m_kb.text[0] == 0) {
            m_wifiReq.passMode = static_cast<unsigned char>(ANYLINK_WIFI_PASS_NONE);
        } else if (!WifiText_Password(m_kb.text, m_kb.security, &m_wifiReq)) {
            WifiNotice(MT_WIFI_BAD_PASS);
            return;
        }
        WifiSaveAndJoin();
    }

    // Borra lo escrito. Con el teclado aun abierto (al salir) se cancela antes.
    void CloseKeyboard() {
        m_osk.Close();
        if (m_kb.state == KB_IDLE) return;
        if (m_kb.state == KB_OPEN) {
            XCancelOverlapped(&m_kb.ov);
            XGetOverlappedResult(&m_kb.ov, NULL, TRUE);
        }
        WifiText_Wipe(&m_wifiReq, sizeof(m_wifiReq));
        WifiText_Wipe(&m_kb, sizeof(m_kb));
        m_kb.nextMs = AnyLink_NowMs();
        m_kb.state = KB_RELEASE;
    }

    // Que decir arriba y con que color: 0 neutro, 1 bien, 2 mal.
    ManagerText WifiStateText(int& tone) const {
        tone = 0;
        if (!m_wifiInfo.enabled) return MT_WIFI_OFF;
        if (!m_wifiInfo.running) return MT_WIFI_RESTART_ON;
        const unsigned int ui = m_wifiInfo.ui;
        if (ui == WIFI_UI_NONE && m_wifiInfo.vid == 0u) return MT_WIFI_NO_ADAPTER;
        if (ui == WIFI_UI_NONE || ui >= WIFI_UI_COUNT) return MT_WIFI_STARTING;
        if (ui == WIFI_UI_CONNECTED) tone = 1;
        if (ui == WIFI_UI_FW_MISSING || ui == WIFI_UI_FW_CORRUPT || ui == WIFI_UI_ADAPTER_ERROR || ui == WIFI_UI_WRONG_KEY ||
            ui == WIFI_UI_SECURITY || ui == WIFI_UI_FW_REPAIR || ui == WIFI_UI_NO_DRIVER || ui == WIFI_UI_LOW_MEMORY) tone = 2;
        if (ui == WIFI_UI_SECURITY) {
            for (int i = 0; i < m_wifiSavedCount; ++i) {
                if (m_wifiSaved[i].block != 0u) return WifiText_Blocked(m_wifiSaved[i].block);
            }
        }
        return static_cast<ManagerText>(MT_WIFI_STARTING + ui - WIFI_UI_STARTING);
    }

    ManagerText WifiHint(int row) const {
        if (m_wifiNotice != MT_COUNT && AnyLink_NowMs() - m_wifiNoticeMs < 8000u) return m_wifiNotice;
        if (m_wifiInfo.fileError) return MT_WIFI_FILE_ERROR;
        if (row == WIFI_ROW_COUNTRY) return MT_WIFI_COUNTRY_HINT;
        if (row == WIFI_ROW_TETHER) return WifiText_Tether(m_flags[ANYLINK_FLAG_USB_TETHER], m_tether);
        if (row == WIFI_ROW_SCAN && m_wifiInfo.ssidLen != 0u) return MT_WIFI_SCAN_HINT;
        if (m_wifiPage == WIFI_PAGE_SAVED && m_wifiSavedCount == 0) return MT_WIFI_EMPTY_SAVED;
        if (m_wifiPage == WIFI_PAGE_MAIN && WifiCanScan() && m_wifiSeenCount == 0 && m_wifiInfo.listGen != 0u &&
            m_wifiScanMs == 0u && m_wifiInfo.ui != WIFI_UI_SEARCHING) return MT_WIFI_EMPTY;
        return MT_COUNT;
    }

    void WifiRowText(int row, char left[192], char right[128]) const {
        const char* name = "";
        const char* value = MText(MT_PRESS_A);
        char tmp[128];
        tmp[0] = '\0';
        if (row >= WIFI_ROW_NET) {
            const AnyLinkWifiNet& net = WifiNetOf(row);
            char ssid[33];
            WifiText_Ssid(net.ssid, net.ssidLen, ssid, sizeof(ssid));
            // Mismas marcas que en la lista de Bluetooth: * en uso, + guardada.
            _snprintf(left, 191u, "%s%s", (net.flags & ANYLINK_WIFI_NET_CURRENT) != 0u ? "* " :
                      (net.flags & ANYLINK_WIFI_NET_SAVED) != 0u ? "+ " : "", ssid);
            left[191] = '\0';
            if (net.channel != 0u) {
                _snprintf(right, 127u, "%s %s %s", WifiText_Band(net.bands), WifiText_Security(net.security), WifiText_Bars(net.rssi));
            } else {
                _snprintf(right, 127u, "%s", (net.flags & ANYLINK_WIFI_NET_HIDDEN) != 0u ? MText(MT_WIFI_HIDDEN) : "-");
            }
            right[127] = '\0';
            return;
        }
        switch (row) {
            case WIFI_ROW_ENABLE:
                name = MText(MT_WIFI_TITLE);
                value = MText(m_wifiInfo.enabled ? MT_ON : MT_OFF);
                if (m_wifiInfo.enabled && !m_wifiInfo.running) {
                    _snprintf(tmp, sizeof(tmp) - 1u, "%s *%s*", value, MText(MT_RESTART_WORD));
                    value = tmp;
                }
                break;
            case WIFI_ROW_ADAPTER:
                _snprintf(tmp, sizeof(tmp) - 1u, "%s (%s)", WifiText_Driver(m_wifiInfo.driver),
                          MText(m_wifiInfo.driverManual ? MT_WIFI_MANUAL : MT_DEFAULT));
                tmp[sizeof(tmp) - 1u] = '\0';
                _snprintf(left, 191u, "%s %04X:%04X", MText(MT_WIFI_ADAPTER), static_cast<unsigned>(m_wifiInfo.vid),
                          static_cast<unsigned>(m_wifiInfo.pid));
                left[191] = '\0';
                _snprintf(right, 127u, "%s", tmp);
                right[127] = '\0';
                return;
            case WIFI_ROW_COUNTRY: {
                name = MText(MT_WIFI_COUNTRY);
                char cc[3];
                if (m_wifiCountry >= 0) {
                    WifiText_CountryAt(m_wifiCountry, cc);
                    _snprintf(tmp, sizeof(tmp) - 1u, "< %s > %s", cc[0] ? cc : MText(MT_DEFAULT), MText(MT_PRESS_A));
                } else if (m_wifiInfo.country[0] != '\0') {
                    _snprintf(tmp, sizeof(tmp) - 1u, "< %.2s >", m_wifiInfo.country);
                } else if (m_wifiInfo.region[0] >= 'A') {
                    _snprintf(tmp, sizeof(tmp) - 1u, "< %s (%.2s) >", MText(MT_DEFAULT), m_wifiInfo.region);
                } else {
                    _snprintf(tmp, sizeof(tmp) - 1u, "< %s >", MText(MT_DEFAULT));
                }
                value = tmp;
                break;
            }
            case WIFI_ROW_TETHER: {
                const bool on = m_flags[ANYLINK_FLAG_USB_TETHER];
                name = MText(MT_TETHER);
                value = MText(on ? MT_ON : MT_OFF);
                if (on != (m_tether != 0u)) {
                    _snprintf(tmp, sizeof(tmp) - 1u, "%s *%s*", value, MText(MT_RESTART_WORD));
                    value = tmp;
                }
                break;
            }
            case WIFI_ROW_SAVED:
                name = MText(MT_WIFI_SAVED_NETS);
                _snprintf(tmp, sizeof(tmp) - 1u, "%d", m_wifiSavedCount);
                value = tmp;
                break;
            case WIFI_ROW_SCAN:
                name = MText(MT_WIFI_SCAN);
                if (m_wifiScanMs != 0u || m_wifiInfo.ui == WIFI_UI_SEARCHING) value = MText(MT_WIFI_SCANNING);
                break;
            case WIFI_ROW_HIDDEN:   name = MText(MT_WIFI_HIDDEN); break;
            case WIFI_ROW_JOIN:     name = MText(MT_PROMPT_CONNECT); break;
            case WIFI_ROW_AUTO:
                name = MText(MT_WIFI_AUTOJOIN);
                value = MText((m_wifiNet.flags & ANYLINK_WIFI_NET_AUTO) != 0u ? MT_ON : MT_OFF);
                break;
            case WIFI_ROW_SECURITY:
                name = MText(MT_WIFI_SECURITY_ROW);
                value = m_wifiNet.policy == 2u ? "WPA3" : m_wifiNet.policy == 1u ? "WPA2" : MText(MT_DEFAULT);
                break;
            case WIFI_ROW_PASS:     name = MText(MT_WIFI_CHANGE_PASS); break;
            case WIFI_ROW_FORGET:
                name = MText(MT_WIFI_FORGET);
                if (m_wifiForgetMs != 0u && AnyLink_NowMs() - m_wifiForgetMs <= 6000u) value = MText(MT_CONFIRM_A);
                break;
        }
        tmp[sizeof(tmp) - 1u] = '\0';
        _snprintf(left, 191u, "%s", name);
        _snprintf(right, 127u, "%s", value);
        left[191] = right[127] = '\0';
    }

    void RenderSubWifi(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float boxX = px + 22.0f * u;
        const float boxW = pw - 44.0f * u;
        const float scale = ClampF(1.35f * u, 0.80f, 1.9f);
        const float lineH = m_renderer.EffectiveTextScale(scale) * 11.0f;
        const D3DCOLOR kGood = D3DCOLOR_ARGB(255, 140, 240, 130);
        const D3DCOLOR kWarn = D3DCOLOR_ARGB(255, 240, 220, 130);
        const D3DCOLOR kBad = D3DCOLOR_ARGB(255, 255, 120, 100);
        float y = py + 64.0f * u;
        if (!m_ipc.HasWifi()) {
            m_ui.DrawTextWrapped(boxX, y, boxW, scale, lineH, kWarn, MText(MT_WIFI_OLD_PLUGIN), 6);
            return;
        }
        int rows[WIFI_ROW_FORGET + kWifiNets];
        const int total = WifiRows(rows);

        // Cuatro lineas de estado y dos de aviso; el sitio no cambia con el texto.
        char line[256];
        char ssid[33];
        if (m_wifiPage == WIFI_PAGE_NET) {
            WifiText_Ssid(m_wifiNet.ssid, m_wifiNet.ssidLen, ssid, sizeof(ssid));
            m_ui.DrawTextTruncated(boxX, y, boxW, scale, g_colTextLight, ssid);
            if (m_wifiNet.channel != 0u) {
                _snprintf(line, sizeof(line) - 1u, "%s | %s | %s %s", WifiText_Security(m_wifiNet.security),
                          WifiText_Band(m_wifiNet.bands), MText(MT_WIFI_SIGNAL), WifiText_Bars(m_wifiNet.rssi));
                line[sizeof(line) - 1u] = '\0';
                m_ui.DrawTextTruncated(boxX, y + lineH, boxW, scale, g_colTextDim, line);
            }
        } else {
            int tone = 0;
            const ManagerText state = WifiStateText(tone);
            const bool up = state == MT_WIFI_CONNECTED;
            m_ui.DrawTextWrapped(boxX, y, boxW, scale, lineH, tone == 1 ? kGood : tone == 2 ? kBad : kWarn,
                                       MText(state), up ? 1 : 4);
            if (up) {
                const AnyLinkWifiInfo& w = m_wifiInfo;
                WifiText_Ssid(w.ssid, w.ssidLen, ssid, sizeof(ssid));
                m_ui.DrawTextTruncated(boxX, y + lineH, boxW, scale, g_colTextLight, ssid);
                char speed[24];
                speed[0] = '\0';
                if (w.rateMbps != 0u) _snprintf(speed, sizeof(speed) - 1u, " | %u Mbps", static_cast<unsigned>(w.rateMbps));
                speed[sizeof(speed) - 1u] = '\0';
                _snprintf(line, sizeof(line) - 1u, "%s CH %u%s | %s %d dBm", WifiText_Band(w.bands), static_cast<unsigned>(w.channel),
                          speed, WifiText_Bars(w.rssi), static_cast<int>(w.rssi));
                line[sizeof(line) - 1u] = '\0';
                m_ui.DrawTextTruncated(boxX, y + 2.0f * lineH, boxW, scale, g_colTextDim, line);
                const char* sec = w.akm == 8u ? "WPA3" : w.akm != 0u ? "WPA2" : MText(MT_WIFI_OPEN);
                if (w.ip != 0u) {
                    _snprintf(line, sizeof(line) - 1u, "IP %u.%u.%u.%u | %s", (w.ip >> 24) & 0xFFu, (w.ip >> 16) & 0xFFu,
                              (w.ip >> 8) & 0xFFu, w.ip & 0xFFu, sec);
                } else {
                    _snprintf(line, sizeof(line) - 1u, "IP: %s | %s", MText(MT_WAITING), sec);
                }
                line[sizeof(line) - 1u] = '\0';
                m_ui.DrawTextTruncated(boxX, y + 3.0f * lineH, boxW, scale, g_colTextDim, line);
            }
        }
        y += 4.0f * lineH + 3.0f * u;
        const ManagerText hint = WifiHint(m_wifiCursor < total ? rows[m_wifiCursor] : -1);
        if (hint != MT_COUNT) m_ui.DrawTextWrapped(boxX, y, boxW, scale, lineH, kWarn, MText(hint), 2);
        y += 2.0f * lineH + 5.0f * u;

        if (m_wifiCursor < m_wifiScroll) m_wifiScroll = m_wifiCursor;
        if (m_wifiCursor >= m_wifiScroll + kWifiVisible) m_wifiScroll = m_wifiCursor - kWifiVisible + 1;
        if (m_wifiScroll > total - kWifiVisible) m_wifiScroll = total - kWifiVisible;
        if (m_wifiScroll < 0) m_wifiScroll = 0;
        const float step = (py + ph - 12.0f * u - y) / static_cast<float>(kWifiVisible);
        int first = m_wifiScroll, shown = kWifiVisible;
        CompactFlow::Get().List(m_wifiCursor, total, first, shown);
        for (int v = 0; v < shown && first + v < total; ++v) {
            const int i = first + v;
            char left[192], right[128];
            WifiRowText(rows[i], left, right);
            DrawMenuRow(px + 20.0f * u, y + static_cast<float>(v) * step, pw - 40.0f * u, step * 0.86f, left, right,
                        i == m_wifiCursor, EaseOutCubic(RowLerp(v)));
        }
        const float arrow = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_wifiScroll > 0) m_ui.DrawArrow(px + pw - 22.0f * u, y - 14.0f * u, arrow, g_colLimeTop, "^");
        if (m_wifiScroll + kWifiVisible < total) {
            m_ui.DrawArrow(px + pw - 22.0f * u, py + ph - 18.0f * u, arrow, g_colLimeTop, "v");
        }
    }

    // diag_verbose=1: coste de dibujo y memoria libre cada 5 s en manager.log.
    void TrackFrameCost(float renderMs) {
        if (!m_flags[ANYLINK_FLAG_DIAG_VERBOSE]) return;
        ++m_perfFrames;
        m_perfSum += renderMs;
        if (renderMs > m_perfMax) m_perfMax = renderMs;
        const DWORD now = AnyLink_NowMs();
        if (m_perfLogMs == 0) m_perfLogMs = now;
        if (now - m_perfLogMs < 5000u) return;
        MEMORYSTATUS mem;
        GlobalMemoryStatus(&mem);
        ManagerLog("[PERF] %dx%d %s screen=%d frame_ms avg=%.2f max=%.2f draws=%lu free_kb=%lu",
                   m_renderer.GetWidth(), m_renderer.GetHeight(), m_renderer.Is4x3() ? "4:3" : "16:9",
                   static_cast<int>(m_screen), m_perfSum / static_cast<float>(m_perfFrames), m_perfMax,
                   m_renderer.GetDrawCalls(), static_cast<unsigned long>(mem.dwAvailPhys / 1024u));
        m_perfFrames = 0;
        m_perfSum = 0.0f;
        m_perfMax = 0.0f;
        m_perfLogMs = now;
    }

    void OpenInstallerWizard(bool fromFirstRun, bool startAtSlotsOnline = false) {
        if (AnyLinkFirmware_IsBusy() || AnyLinkUpdate_IsBusy() || AnyLinkSpeedTest_IsBusy()) {
            ShowToast(MText(MT_WAIT_OPERATION));
            return;
        }
        const unsigned long activeVar = ActivePluginVariantForInstaller();
        bool highConf = false;
        const int detectedHack = AnyLinkInstaller_DetectHack(activeVar, &highConf);

        m_instFromFirstRun = fromFirstRun;
        m_instOpts.lang = m_lang;
        m_instOpts.hackType = detectedHack;
        m_instOpts.driveMode = ANYLINK_DRIVE_HDD1;
        m_instOpts.pluginSlot = 0;
        m_instOpts.removeSlots = 0u;   // nunca quitar plugins ajenos sin pedirlo
        m_instOpts.repair = false;
        m_instOpts.enableUsbEth = (m_usbEnetStatus.configured != 0u);
        AnyLinkInstaller_ScanEnvironment(m_instOpts.hackType, m_instOpts.driveMode, activeVar, m_instEnv);
        if (!m_instEnv.hddAvailable && m_instEnv.usbAvailable) {
            m_instOpts.driveMode = ANYLINK_DRIVE_USB0;
            AnyLinkInstaller_ScanEnvironment(m_instOpts.hackType, m_instOpts.driveMode, activeVar, m_instEnv);
        }
        if (startAtSlotsOnline) {
            m_instOpts.sourceMode = ANYLINK_SRC_ONLINE;
            m_instStep = 3;
            m_instCursor = 2; // foco directo en Comenzar Instalacion
        } else {
            m_instOpts.sourceMode = (m_instEnv.localRghFound || m_instEnv.localXeFound || m_instEnv.localPpFound)
                ? ANYLINK_SRC_LOCAL : ANYLINK_SRC_ONLINE;
            m_instStep = 0;
            m_instCursor = m_lang;
        }
        m_instWarned = false;
        m_instOpts.dash = InstDashSetting();
        m_screen = SCREEN_INSTALLER;
        m_lastSubScreen = SCREEN_INSTALLER;
    }

    static int InstDashSetting() {
        char v[24];
        AnyLinkInstaller_ReadText("dashboard", v, sizeof(v));
        return Dash_ParseSetting(v);
    }

    // Auto, los conocidos y "otro".
    static const char* DashLabel(int kind) {
        if (kind == DASH_AUTO) return MText(MT_SET_AUTO);
        return kind == DASH_OTHER ? MText(MT_SET_OTHER) : Dash_Name(kind);
    }

    static const char* HackLabel(int kind) {
        if (kind == HACK_RGH) return "RGH/JTAG";
        if (kind == HACK_ABADAVATAR) return "XeUnshackle";
        if (kind == HACK_PEERPRESSURE) return "Peer Pressure";
        return MText(MT_UPD_UNKNOWN);
    }

    void StartUpdateFromUi() {
        if (AnyLinkFirmware_IsBusy() || AnyLinkSpeedTest_IsBusy()) {
            ShowToast(MText(MT_WAIT_OPERATION));
            return;
        }
        OpenUpdate(ANYLINK_UPDATE_OP_CHECK);
    }

    // op: AnyLinkUpdateOp. tag: version elegida; "" = la ultima.
    void OpenUpdate(int op, const char* tag = "") {
        AnyLinkUpdateRequest rq;
        memset(&rq, 0, sizeof(rq));
        rq.op = op;
        if (m_attached && m_ipc.IsAttached()) {
            m_ipc.GetPluginBuildVariant(rq.variant);
            m_ipc.GetPluginPath(rq.path, sizeof(rq.path));
        }
        _snprintf(rq.tag, sizeof(rq.tag) - 1u, "%s", tag);
        AnyLinkUpdate_Start(rq);
        m_updNote = MT_COUNT;
        m_updHack = -1;
        m_screen = SCREEN_UPDATE;
        m_lastSubScreen = SCREEN_UPDATE;
    }

    void SaveUpdateSetting(const char* key, const char* value) {
        if (AnyLinkInstaller_WriteText(key, value)) OpenUpdate(ANYLINK_UPDATE_OP_SCAN);
        else ShowToast(MText(MT_ERROR_WORD));
    }

    void HandleUpdateInput(const InputState& in) {
        if (AnyLinkUpdate_IsBusy()) return;
        AnyLinkUpdateSnapshot us;
        AnyLinkUpdate_GetSnapshot(us);
        MsetInfo info;
        AnyLinkUpdate_GetInfo(info);
        ReleaseTags tags;
        AnyLinkUpdate_GetTags(tags);
        // Segunda pantalla: solo A sigue adelante; cualquier otra cosa no cambia nada.
        if (m_updHack >= 0) {
            if (in.pressA) {
                m_uiAudio.PlayClick();
                SaveUpdateSetting("hack_type", Hack_SettingKey(m_updHack));
            } else if (in.pressB) {
                m_uiAudio.PlayBack();
                m_updHack = -1;
            }
            return;
        }
        if (us.state == ANYLINK_UPDATE_CONFIRM) {
            if (in.pressA) {
                m_uiAudio.PlayClick();
                OpenUpdate(us.confirmOp, us.confirmTag);
            } else if (in.pressB) {
                m_uiAudio.PlayBack();
                OpenUpdate(ANYLINK_UPDATE_OP_SCAN);
            }
            return;
        }
        if (us.state == ANYLINK_UPDATE_DONE_REBOOT && in.pressA && m_updCursor == 0) {
            m_uiAudio.PlayClick();
            RebootConsole();
            return;
        }
        if (in.pressB) {
            m_uiAudio.PlayBack();
            m_screen = SCREEN_CONFIG;
            m_lastSubScreen = SCREEN_CONFIG;
            return;
        }
        if (in.up || in.down) {
            m_updCursor = (m_updCursor + (in.up ? 5 : 1)) % 6;
            m_updNote = MT_COUNT;
            m_uiAudio.PlayMove();
            return;
        }
        if (!in.left && !in.right && !in.pressA) return;
        const int dir = in.left ? -1 : 1;
        m_uiAudio.PlayClick();
        if (m_updCursor == 0) {
            if (in.pressA) StartUpdateFromUi();
        } else if (m_updCursor == 1) {
            // Automatico, RGH, XE, PP.
            const int next = (info.hackSetting + 1 + dir + 4) % 4 - 1;
            const bool other = next != HACK_UNKNOWN && info.found.kind != HACK_UNKNOWN && next != info.found.kind;
            if (other) m_updHack = next;
            else SaveUpdateSetting("hack_type", Hack_SettingKey(next));
        } else if (m_updCursor == 2) {
            SaveUpdateSetting("update_channel", info.channel == UPD_CHANNEL_TEST ? "stable" : "test");
        } else if (m_updCursor == 3) {
            const int next = (info.dashSetting + dir + DASH_COUNT) % DASH_COUNT;
            SaveUpdateSetting("dashboard", Dash_Key(next));
            m_updNote = next == DASH_AUTO || Dash_HasGameData(next) ? MT_SET_DASH_AURORA : MT_SET_DASH_NONE;
        } else if (m_updCursor == 4) {
            if (tags.count == 0) { if (in.pressA) { m_updTag = 0; OpenUpdate(ANYLINK_UPDATE_OP_LIST); } }
            else if (in.pressA) OpenUpdate(ANYLINK_UPDATE_OP_CHECK, tags.tag[m_updTag % tags.count]);
            else m_updTag = (m_updTag % tags.count + dir + tags.count) % tags.count;
        } else if (in.pressA) {
            OpenUpdate(ANYLINK_UPDATE_OP_BACK_ASK);
        }
    }

    void VerifyFirmwareWithPlugin(bool showToast) {
        char pluginPath[260];
        pluginPath[0] = '\0';
        if (m_attached) {
            m_ipc.GetPluginPath(pluginPath, sizeof(pluginPath));
        }
        char fwDir[260];
        char appsDir[260];
        unsigned long localCount = 0u;
        bool hasRtl = false;
        AnyLinkFirmware_VerifyLocal(pluginPath, fwDir, sizeof(fwDir),
                                    appsDir, sizeof(appsDir),
                                    &localCount, &hasRtl);
        _snprintf(m_fwLocalDir, sizeof(m_fwLocalDir) - 1, "%s", fwDir);
        m_fwLocalDir[sizeof(m_fwLocalDir) - 1] = '\0';
        m_fwLocalCount = localCount;
        m_fwLocalHasRtl = hasRtl;
        m_fwPluginPath[0] = '\0';
        m_fwPluginChecked = true;
        m_fwPluginOk = false;

        if (m_attached) {
            m_fwPluginOk = m_ipc.ReloadFirmware(appsDir, m_fwPluginPath, sizeof(m_fwPluginPath));
            m_ipc.PollStatus(m_status);
        }
        ManagerLog("[FIRMWARE] Verificacion local dir='%s' archivos=%lu rtl8761bu=%d | plugin=%d ok=%d ruta='%s'",
                   m_fwLocalDir, m_fwLocalCount, m_fwLocalHasRtl ? 1 : 0,
                   m_attached ? 1 : 0, m_fwPluginOk ? 1 : 0, m_fwPluginPath);
        if (showToast) {
            if (!m_attached) {
                ShowToast(MText(MT_FW_LOCAL_ONLY));
            } else if (m_fwPluginOk) {
                ShowToast(MText(MT_FW_PLUGIN_OK));
            } else {
                ShowToast(MText(MT_FW_PLUGIN_NO));
            }
        }
    }

    void StartFirmwareFromUi() {
        if (AnyLinkFirmware_IsBusy() || AnyLinkUpdate_IsBusy() || AnyLinkSpeedTest_IsBusy()) {
            ShowToast(MText(MT_WAIT_OPERATION));
            return;
        }
        m_fwPluginChecked = false;
        m_fwPluginOk = false;
        m_fwVerifyTriggered = false;
        m_fwLocalDir[0] = '\0';
        m_fwPluginPath[0] = '\0';
        char pluginPath[260];
        pluginPath[0] = '\0';
        if (m_attached) {
            m_ipc.GetPluginPath(pluginPath, sizeof(pluginPath));
        }
        if (!AnyLinkFirmware_Start(pluginPath)) {
            ShowToast(MText(MT_FW_START_FAIL));
            return;
        }
        m_screen = SCREEN_FIRMWARE;
        m_lastSubScreen = SCREEN_FIRMWARE;
    }

    bool IsStartupUpdateModalVisible() const {
        if (m_screenTrial) return false;    // espera a que se conteste la prueba de pantalla
        if (m_screen == SCREEN_INSTALLER || m_screen == SCREEN_UPDATE ||
            m_screen == SCREEN_FIRMWARE || m_screen == SCREEN_TESTER ||
            m_screen == SCREEN_REMAP || m_screen == SCREEN_KBM || m_screen == SCREEN_MOUSEHOOK ||
            m_screen == SCREEN_DEVREPORT || m_screen == SCREEN_PERIPH || m_screen == SCREEN_PADS || m_screen == SCREEN_PADWIZ ||
            m_screen == SCREEN_PROFILES || m_screen == SCREEN_BTWIZ || m_screen == SCREEN_WIWIZ ||
            m_screen == SCREEN_BACKUP || m_screen == SCREEN_CLOUD || m_screen == SCREEN_DEVICES || m_screen == SCREEN_PLUGINS) {
            return false;
        }
        AnyLinkStartupUpdateInfo info;
        AnyLinkInstaller_GetStartupUpdate(info);
        return (info.state == ANYLINK_STARTUP_UPD_AVAILABLE && !info.dismissed);
    }

    void HandleInput(const InputState& in) {
        if (m_screenTrial) {
            if (in.pressA || in.pressB) {
                if (in.pressA) m_uiAudio.PlayClick();
                else m_uiAudio.PlayBack();
                EndScreenTrial(in.pressA);
            }
            return;
        }
        // Modal opcional de actualizacion disponible al inicio: [A] instalar, [B] omitir.
        if (IsStartupUpdateModalVisible()) {
            if (in.pressA) {
                m_uiAudio.PlayClick();
                AnyLinkInstaller_DismissStartupUpdate();
                StartUpdateFromUi();
                return;
            }
            if (in.pressB) {
                m_uiAudio.PlayBack();
                AnyLinkInstaller_DismissStartupUpdate();
                return;
            }
            return;
        }
        // Complete navigation lockout during Remap Wizard or single-button capture:
        // NO button (A, B, X, Y, D-Pad, LB/RB, sticks) may move menus or exit.
        // Safe exit during Wizard is START+BACK held 2.0s (handled in UpdateAnimations).
        if (m_screen == SCREEN_REMAP && (m_wizardActive || m_captureActive)) {
            return;
        }
        // KBM mapping wizard: only X skips a step and B cancels; any other
        // controller button (A/Y/Start/Back/D-Pad) stays inside the wizard.
        if (m_screen == SCREEN_KBM && m_kbmWizard) {
            if (in.pressX) {
                AdvanceKbmWizard();
            } else if (in.pressB) {
                m_kbmWizard = 0;
                ShowToast(MText(MT_WIZ_CANCELLED));
            }
            return;
        }
        if (m_screen == SCREEN_PERIPH && (m_periphCapRole >= 0 || m_periphGear != 0)) {
            UpdatePeriph(in);
            return;
        }
        if (m_screen == SCREEN_PADWIZ) {
            UpdatePadWizard(in);
            return;
        }
        if (m_screen == SCREEN_PROFILES) {
            UpdateProfiles(in);
            return;
        }
        if (m_screen == SCREEN_BTWIZ || m_screen == SCREEN_WIWIZ) {
            UpdateLinkWizard(in);
            return;
        }
        if (m_screen == SCREEN_BACKUP) {
            UpdateBackup(in);
            return;
        }
        if (m_screen == SCREEN_CLOUD) {
            UpdateCloud(in);
            return;
        }
        if (m_screen == SCREEN_DEVICES) {
            UpdateDevices(in);
            return;
        }
        if (m_screen == SCREEN_PLUGINS) {
            UpdatePlugins(in);
            return;
        }
        if (m_screen == SCREEN_LAYOUTS) {
            const int n = static_cast<int>(PAD_ART_COUNT);
            if (in.left || in.right || in.pressA) {
                const int dir = in.left ? -1 : 1;
                m_layoutPreview = (m_layoutPreview + dir + n) % n;
                m_uiAudio.PlayMove();
            } else if (in.pressB) {
                m_uiAudio.PlayBack();
                m_screen = SCREEN_CONTROLS;
            }
            return;
        }
        if (m_screen == SCREEN_ANALOG) {
            // B sale del test; antes el return temprano se comia el boton.
            if (in.pressB) {
                m_uiAudio.PlayBack();
                m_screen = SCREEN_CONTROLS;
                return;
            }
            // El jugador se cambia con START+BACK mantenidos (ver UpdateAnimations).
            return;
        }
        if (m_screen == SCREEN_TESTER) {
            // El jugador se cambia con START+BACK mantenidos (ver UpdateAnimations).
            return;
        }
        if (m_screen == SCREEN_SPEEDTEST) {
            if (in.pressB) {
                if (AnyLinkSpeedTest_IsBusy()) AnyLinkSpeedTest_Cancel();
                m_uiAudio.PlayBack();
                m_screen = SCREEN_HUB;
                m_lastSubScreen = SCREEN_HUB;
                return;
            }
            if (in.pressA && !AnyLinkSpeedTest_IsBusy()) {
                if (AnyLinkSpeedTest_Start()) m_uiAudio.PlayClick();
                else ShowToast(MText(MT_WAIT_OPERATION));
            }
            return;
        }
        if (m_screen == SCREEN_INSTALLER) {
            if (m_instStep == 4) {
                if (!AnyLinkInstaller_IsBusy()) {
                    AnyLinkInstallerSnapshot st;
                    AnyLinkInstaller_GetSnapshot(st);
                    if (st.state == ANYLINK_INSTALL_DONE_REBOOT) {
                        if (in.pressA) {
                            m_uiAudio.PlayClick();
                            RebootConsole();
                            return;
                        }
                        if (in.pressB) {
                            m_uiAudio.PlayBack();
                            m_screen = m_instFromFirstRun ? SCREEN_HUB : SCREEN_CONFIG;
                            m_lastSubScreen = m_screen;
                            return;
                        }
                    } else {
                        if (in.pressA) {
                            m_uiAudio.PlayClick();
                            AnyLinkInstaller_Start(m_instOpts);
                            return;
                        }
                        if (in.pressB) {
                            m_uiAudio.PlayBack();
                            m_instOpts.repair = false;
                            m_instStep = 3;
                            m_instCursor = 2;
                            return;
                        }
                    }
                }
                return;
            }
            if (in.up || in.down || in.left || in.right) m_uiAudio.PlayMove();
            if (m_instStep == 0) {
                // Paso 1/5: Seleccion de idioma en vivo
                if (in.up) {
                    m_instCursor = (m_instCursor + ML_COUNT - 1) % ML_COUNT;
                    m_lang = m_instCursor;
                    m_instOpts.lang = m_lang;
                    MSetLang(m_lang);
                } else if (in.down) {
                    m_instCursor = (m_instCursor + 1) % ML_COUNT;
                    m_lang = m_instCursor;
                    m_instOpts.lang = m_lang;
                    MSetLang(m_lang);
                } else if (in.pressA) {
                    m_uiAudio.PlayClick();
                    m_lang = m_instCursor;
                    m_instOpts.lang = m_lang;
                    MSetLang(m_lang);
                    SaveLanguage();
                    m_instStep = 1;
                    m_instCursor = m_instOpts.hackType;
                } else if (in.pressB) {
                    m_uiAudio.PlayBack();
                    if (m_instFromFirstRun) {
                        AnyLinkInstaller_SaveConfigPrefs(m_lang, true, -1, NULL);
                        m_screen = SCREEN_HUB;
                        m_lastSubScreen = SCREEN_HUB;
                    } else {
                        m_screen = SCREEN_CONFIG;
                        m_lastSubScreen = SCREEN_CONFIG;
                    }
                }
                return;
            }
            if (m_instStep == 1) {
                // Paso 2/5: Tipo de consola / hack
                if (in.up)   m_instCursor = (m_instCursor + 2) % 3;
                if (in.down) m_instCursor = (m_instCursor + 1) % 3;
                if (in.up || in.down) m_instWarned = false;
                if (in.pressA && InstHackDiffers() && !m_instWarned) {
                    // Distinto de lo detectado: primero se avisa, y hay que aceptar otra vez.
                    m_uiAudio.PlayClick();
                    m_instWarned = true;
                } else if (in.pressA) {
                    m_uiAudio.PlayClick();
                    m_instOpts.hackManual = InstHackDiffers() || m_instEnv.found.confidence < HACK_CONF_SURE;
                    m_instWarned = false;
                    m_instOpts.hackType = m_instCursor;
                    AnyLinkInstaller_ScanEnvironment(m_instOpts.hackType, m_instOpts.driveMode,
                                                     ActivePluginVariantForInstaller(), m_instEnv);
                    const bool hasLocal = (m_instOpts.hackType == ANYLINK_HACK_RGH && m_instEnv.localRghFound) ||
                                          (m_instOpts.hackType == ANYLINK_HACK_ABADAVATAR && m_instEnv.localXeFound) ||
                                          (m_instOpts.hackType == ANYLINK_HACK_PEERPRESSURE && m_instEnv.localPpFound);
                    m_instOpts.sourceMode = hasLocal ? ANYLINK_SRC_LOCAL : ANYLINK_SRC_ONLINE;
                    m_instStep = 2;
                    m_instCursor = 0;
                } else if (in.pressB) {
                    m_uiAudio.PlayBack();
                    m_instStep = 0;
                    m_instCursor = m_lang;
                }
                return;
            }
            if (m_instStep == 2) {
                // Paso 3/5: Origen, unidad, dashboard, USB Ethernet, Siguiente
                if (in.up)   m_instCursor = (m_instCursor + 4) % 5;
                if (in.down) m_instCursor = (m_instCursor + 1) % 5;
                if (in.left || in.right || in.pressA) {
                    if (m_instCursor == 0) {
                        m_instOpts.sourceMode = (m_instOpts.sourceMode == ANYLINK_SRC_ONLINE)
                            ? ANYLINK_SRC_LOCAL : ANYLINK_SRC_ONLINE;
                        m_uiAudio.PlayClick();
                    } else if (m_instCursor == 1) {
                        m_instOpts.driveMode = (m_instOpts.driveMode == ANYLINK_DRIVE_HDD1)
                            ? ANYLINK_DRIVE_USB0 : ANYLINK_DRIVE_HDD1;
                        m_uiAudio.PlayClick();
                    } else if (m_instCursor == 2) {
                        m_instOpts.dash = (m_instOpts.dash + (in.left ? DASH_COUNT - 1 : 1)) % DASH_COUNT;
                        m_uiAudio.PlayClick();
                    } else if (m_instCursor == 3) {
                        m_instOpts.enableUsbEth = !m_instOpts.enableUsbEth;
                        m_uiAudio.PlayClick();
                    } else if (m_instCursor == 4 && in.pressA) {
                        m_uiAudio.PlayClick();
                        AnyLinkInstaller_ScanEnvironment(m_instOpts.hackType, m_instOpts.driveMode,
                                                         ActivePluginVariantForInstaller(), m_instEnv);
                        m_instOpts.removeSlots = 0u;
                        m_instStep = 3;
                        m_instCursor = 2; // foco directo en Comenzar Instalacion
                    }
                } else if (in.pressB) {
                    m_uiAudio.PlayBack();
                    m_instStep = 1;
                    m_instCursor = m_instOpts.hackType;
                }
                return;
            }
            if (m_instStep == 3) {
                // Paso 4/5: Slots DashLaunch / pploader y lanzar instalacion
                // Cursor 0..2: controles. 3..7: slots con un plugin que se puede quitar.
                if (in.up || in.down) {
                    static const int kOrder[8] = { 3, 4, 5, 6, 7, 0, 1, 2 };
                    int at = 0;
                    while (at < 7 && kOrder[at] != m_instCursor) ++at;
                    do {
                        at = (at + (in.up ? 7 : 1)) % 8;
                    } while (kOrder[at] >= 3 && !InstSlotRemovable(kOrder[at] - 3));
                    m_instCursor = kOrder[at];
                }
                if (m_instCursor >= 3 && (in.left || in.right || in.pressA)) {
                    m_instOpts.removeSlots ^= 1u << (m_instCursor - 3);
                    m_uiAudio.PlayClick();
                } else if (m_instCursor == 0 && (in.left || in.right || in.pressA)) {
                    const int dir = in.left ? -1 : 1;
                    m_instOpts.pluginSlot = (m_instOpts.pluginSlot + dir + 6) % 6;
                    m_uiAudio.PlayClick();
                } else if (m_instCursor == 1 && (in.left || in.right || in.pressA)) {
                    unsigned int all = 0u;
                    for (int s = 0; s < 5; ++s) {
                        if (m_instEnv.slots.slots[s].isConflict) all |= 1u << s;
                    }
                    m_instOpts.removeSlots = (m_instOpts.removeSlots == 0u) ? all : 0u;
                    m_uiAudio.PlayClick();
                } else if (m_instCursor == 2 && in.pressA) {
                    m_uiAudio.PlayClick();
                    m_instOpts.lang = m_lang;
                    if (AnyLinkInstaller_Start(m_instOpts)) {
                        m_instStep = 4;
                    }
                } else if (in.pressX && m_instOpts.removeSlots != 0u) {
                    m_uiAudio.PlayClick();
                    int removed = 0;
                    char cleanedIni[260];
                    if (AnyLinkInstaller_ClearSlots(m_instOpts.hackType, m_instOpts.driveMode,
                                                            m_instOpts.removeSlots, &removed, cleanedIni, sizeof(cleanedIni))) {
                        AnyLinkInstaller_ScanEnvironment(m_instOpts.hackType, m_instOpts.driveMode,
                                                         ActivePluginVariantForInstaller(), m_instEnv);
                        m_instOpts.removeSlots = 0u;
                        if (m_instCursor >= 3) m_instCursor = 1;
                        char msg[256];
                        _snprintf(msg, sizeof(msg) - 1u, "%s (%d)", MText(MT_TOAST_SAVED), removed);
                        msg[sizeof(msg) - 1u] = '\0';
                        ShowToast(msg);
                    } else {
                        ShowToast(MText(MT_ERROR_WORD));
                    }
                } else if (in.pressB) {
                    m_uiAudio.PlayBack();
                    m_instStep = 2;
                    m_instCursor = 4;
                }
                return;
            }
            return;
        }
        if (m_screen == SCREEN_FIRMWARE) {
            if (!AnyLinkFirmware_IsBusy()) {
                if (in.pressB) {
                    m_uiAudio.PlayBack();
                    m_screen = SCREEN_CONFIG;
                    m_lastSubScreen = SCREEN_CONFIG;
                    return;
                }
                if (in.pressA) {
                    m_uiAudio.PlayClick();
                    StartFirmwareFromUi();
                    return;
                }
                if (in.pressX) {
                    m_uiAudio.PlayClick();
                    VerifyFirmwareWithPlugin(true);
                    return;
                }
            }
            return;
        }
        if (m_screen == SCREEN_UPDATE) {
            HandleUpdateInput(in);
            return;
        }

        // Sonido de cada pulsacion; TickSounds lo cambia por el de abrir o cerrar si toca.
        if (in.pressB) {
            m_uiAudio.PlayBack();
        } else if (in.pressA) {
            m_uiAudio.PlayClick();
        } else if (in.up || in.down || in.left || in.right) {
            m_uiAudio.PlayMove();
        }

        // Pequeño desplazamiento al navegar listas: da sensacion de continuidad
        // sin animar cada fila por separado.
        // (Eliminado el "kick" vertical: el panel ya no salta al moverse.)

        if (m_screen == SCREEN_HUB) {
            if (!m_attached && in.pressX) {     // lo que pide el aviso de la capsula
                m_uiAudio.PlayClick();
                StartRepair();
                return;
            }
            const int hubCount = HubItemCount();
            if (in.up)   m_hubIndex = (m_hubIndex + hubCount - 1) % hubCount;
            if (in.down) m_hubIndex = (m_hubIndex + 1) % hubCount;
            if (m_hubIndex >= hubCount) m_hubIndex = hubCount - 1;
            if (in.pressA) {
                m_screen = HubScreenAt(m_hubIndex);
                m_lastSubScreen = m_screen;
                if (m_screen == SCREEN_DIAG) {
                    RefreshLogTail();
                } else if (m_screen == SCREEN_CONTROLS) {
                    RefreshTitleLists();
                } else if (m_screen == SCREEN_SPEEDTEST) {
                    AnyLinkSpeedTest_Start();
                } else if (m_screen == SCREEN_WIFI) {
                    OpenWifiPage(WIFI_PAGE_MAIN);
                } else if (m_screen == SCREEN_BTWIZ) {
                    m_btWiz.Open(m_btHost);
                } else if (m_screen == SCREEN_WIWIZ) {
                    ReadKeyboardSetting();
                    m_wiWiz.Open(m_wiHost);
                }
            } else if (in.pressB) {
                m_running = false;
            }
            return;
        }

        if (in.pressB) {
            const bool capturing = (m_screen == SCREEN_REMAP) && (m_captureActive || m_wizardActive);
            if (!capturing) {
                if (m_screen == SCREEN_REMAP) {
                    m_captureActive = false;
                    m_wizardActive = false;
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_KBM) {
                    m_kbmWizard = 0;
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_MOUSEHOOK) {
                    if (m_mhList) CloseCameraList();
                    else m_screen = SCREEN_KBM;
                } else if (m_screen == SCREEN_DEVREPORT) {
                    m_screen = SCREEN_DIAG;
                } else if (m_screen == SCREEN_PERIPH || m_screen == SCREEN_PADS) {
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_ADVSET || m_screen == SCREEN_REPORT) {
                    m_screen = SCREEN_CONFIG;
                } else if (m_screen == SCREEN_WIFI && m_attached && m_wifiPage != WIFI_PAGE_MAIN) {
                    OpenWifiPage(m_wifiPage == WIFI_PAGE_NET ? m_wifiBack : WIFI_PAGE_MAIN);
                } else if (m_screen == SCREEN_ANALOG) {
                    m_screen = SCREEN_CONTROLS;
                } else if (m_screen == SCREEN_EXCEPTIONS) {
                    m_screen = SCREEN_CONTROLS;
                } else {
                    m_screen = SCREEN_HUB;
                }
                return;
            }
        }

        if (!m_attached && m_screen != SCREEN_CONFIG && m_screen != SCREEN_UPDATE &&
            m_screen != SCREEN_FIRMWARE && m_screen != SCREEN_SPEEDTEST && m_screen != SCREEN_INSTALLER &&
            m_screen != SCREEN_ADVSET && m_screen != SCREEN_REPORT) {
            // Sin plugin el Manager sigue siendo usable para reintentar, abrir
            // el instalador integrado ([Y]) o salir; antes B no hacia nada.
            if (in.pressY) {
                m_uiAudio.PlayClick();
                OpenInstallerWizard(false);
                return;
            }
            if (in.pressX) {
                m_uiAudio.PlayClick();
                StartRepair();
                return;
            }
            if (in.pressB) {
                if (m_screen != SCREEN_HUB) {
                    m_screen = SCREEN_HUB;
                } else {
                    ManagerLog("[MANAGER] exit requested without plugin");
                    m_running = false;
                }
                return;
            }
            if (in.pressA) {
                m_pluginFileOnDisk = CheckPluginFileOnDisk();
                RefreshPluginDiag();
                m_attached = m_ipc.TryAttach();
                if (m_attached && m_ipc.PollStatus(m_status)) {
                    SyncLocalFromStatus();
                }
                ShowToast(m_attached ? MText(MT_PLUGIN_ACTIVE) : MText(MT_PLUGIN_NOT_FOUND));
            }
            return;
        }

        if (m_screen == SCREEN_BLUETOOTH) {
            int total = GetBtRowCount();
            if (total < 3) total = 3;
            if (m_btCursor >= total) m_btCursor = total - 1;
            if (in.up   && m_btCursor > 0)         --m_btCursor;
            if (in.down && m_btCursor + 1 < total) ++m_btCursor;

            const int visible = 6;
            if (m_btCursor < m_btScroll) m_btScroll = m_btCursor;
            if (m_btCursor >= m_btScroll + visible) m_btScroll = m_btCursor - visible + 1;

            if (in.pressY) {
                ExecuteForgetCurrentOrSaved(true);
            } else if (in.pressX) {
                // Sobre un dispositivo conectado, ese; en otra fila, el audio, como siempre.
                const AnyLinkIpcDevice* at = BtDeviceAtCursor();
                if (at && (BtLinkOf(*at) & (BT_LINK_CONNECTED | BT_LINK_CONNECTING)) != 0u) {
                    m_ipc.BtDisconnect(at->macStr, at->isAudioDevice != 0u);
                } else {
                    m_ipc.DisconnectDevice();
                }
                ShowToast(MText(MT_TOAST_DISCONNECTING));
            } else if (in.pressA) {
                if (m_btCursor == 0) {
                    if (m_status.isScanning) {
                        m_ipc.StopScan();
                        ShowToast(MText(MT_TOAST_STOP_SCAN));
                    } else {
                        ShowToast(m_ipc.StartScan() ? MText(MT_TOAST_SCANNING) : MText(MT_TOAST_ADAPTER_NOT_READY));
                    }
                } else if (m_btCursor == 1) {
                    m_ipc.DisconnectDevice();
                    ShowToast(MText(MT_TOAST_DISCONNECTING_LINK));
                } else if (m_btCursor == 2) {
                    ExecuteForgetCurrentOrSaved(false);
                } else {
                    const AnyLinkIpcDevice* dev = BtDeviceAtCursor();
                    const unsigned int link = dev ? BtLinkOf(*dev) : 0u;
                    if (dev && (link & (BT_LINK_CONNECTED | BT_LINK_CONNECTING)) != 0u) {
                        m_ipc.BtDisconnect(dev->macStr, dev->isAudioDevice != 0u);
                        ShowToast(MText(MT_TOAST_DISCONNECTING));
                    } else if (dev && (link & BT_LINK_CLOSING) == 0u) {
                        const bool ok = m_ipc.ConnectDevice(dev->macStr);
                        // Un mando ya emparejado casi siempre solo vuelve si se pulsa su boton.
                        const bool hid = dev->isSaved != 0u && dev->deviceKind >= 2u;
                        ShowToast(!ok ? MText(MT_TOAST_CONNECT_FAIL)
                                      : hid ? MText(MT_BT_PRESS_PAD) : MText(MT_TOAST_CONNECTING_LINK));
                    }
                }
            }
        } else if (m_screen == SCREEN_AUDIO) {
            if (in.up)   m_audioCursor = (m_audioCursor + 4) % 5;
            if (in.down) m_audioCursor = (m_audioCursor + 1) % 5;

            if (m_audioCursor == 0) {
                int delta = 0;
                if (in.left)   delta = -5;
                if (in.right)  delta =  5;
                if (in.pressA) delta = 10;
                if (delta != 0) {
                    int next = static_cast<int>(m_localVolPercent) + delta;
                    if (in.pressA && next > 100) next = 10;
                    if (next < 0) next = 0;
                    if (next > 100) next = 100;
                    m_localVolPercent = static_cast<unsigned char>(next);
                    m_ipc.SetVolume(static_cast<unsigned long>(m_localVolPercent));
                }
            } else if (m_audioCursor == 1) {
                if (in.pressA || in.left || in.right) {
                    m_localMuted = !m_localMuted;
                    m_ipc.SetMute(m_localMuted);
                    ShowToast(m_localMuted ? MText(MT_TOAST_AUDIO_MUTED) : MText(MT_TOAST_AUDIO_UNMUTED));
                }
            } else if (m_audioCursor == 2) {
                if (in.pressA || in.left || in.right) {
                    m_localProfileMode = (m_localProfileMode == 0) ? 1 : 0;
                    m_ipc.SetAudioProfileMode(static_cast<unsigned long>(m_localProfileMode));
                    ShowToast((m_localProfileMode == 1)
                        ? MText(MT_TOAST_PROFILE_CHAT)
                        : MText(MT_TOAST_PROFILE_GAME));
                }
            } else if (m_audioCursor == 3) {
                if (in.pressA || in.left || in.right) {
                    m_localMicMonitor = !m_localMicMonitor;
                    m_ipc.SetMicMonitor(m_localMicMonitor);
                    m_ipc.SaveConfig();
                    ShowToast(MText(m_localMicMonitor ? MT_MIC_MONITOR_ON : MT_MIC_MONITOR_OFF));
                }
            } else if (m_audioCursor == 4) {
                if (in.pressA || in.left || in.right) {
                    m_localToneActive = !m_localToneActive;
                    m_ipc.SetTestTone(m_localToneActive);
                    ShowToast(m_localToneActive ? MText(MT_TOAST_TONE_ON) : MText(MT_TOAST_TONE_OFF));
                }
            }
        } else if (m_screen == SCREEN_USB_AUDIO) {
            if (in.up)   m_usbAudioCursor = (m_usbAudioCursor + 6) % 7;
            if (in.down) m_usbAudioCursor = (m_usbAudioCursor + 1) % 7;

            if (m_usbAudioCursor == 0) {
                if (in.pressA) {
                    ShowToast(MText(MT_TOAST_USB_DAC_HINT));
                }
            } else if (m_usbAudioCursor == 1) {
                if (in.pressA || in.left || in.right) {
                    m_localChannelMode = (m_localChannelMode + 1) % 6;
                    m_ipc.SetUsbChannelMode(static_cast<unsigned long>(m_localChannelMode));
                    const char* kChTxt[6] = { MText(MT_DEFAULT), MText(MT_STEREO), "3.1", "4.1", "5.1", "7.1" };
                    ShowToast(kChTxt[m_localChannelMode]);
                }
            } else if (m_usbAudioCursor == 2) {
                int delta = 0;
                if (in.left)   delta = -5;
                if (in.right)  delta =  5;
                if (in.pressA) delta = 10;
                if (delta != 0) {
                    int next = static_cast<int>(m_localUsbVolPercent) + delta;
                    if (in.pressA && next > 100) next = 10;
                    if (next < 0) next = 0;
                    if (next > 100) next = 100;
                    m_localUsbVolPercent = static_cast<unsigned char>(next);
                    m_ipc.SetUsbAudioVolume(static_cast<unsigned long>(m_localUsbVolPercent));
                }
            } else if (m_usbAudioCursor == 3) {
                if (in.pressA || in.left || in.right) {
                    m_localUsbMuted = !m_localUsbMuted;
                    m_ipc.SetUsbAudioMute(m_localUsbMuted);
                    ShowToast(m_localUsbMuted ? MText(MT_TOAST_USB_MUTED) : MText(MT_TOAST_USB_UNMUTED));
                }
            } else if (m_usbAudioCursor == 4) {
                if (in.pressA || in.left || in.right) {
                    m_localOutputMode = (m_localOutputMode + 1) % 4; // 0=Auto 1=BT 2=USB 3=Off
                    m_ipc.SetAudioOutputMode(static_cast<unsigned long>(m_localOutputMode));
                    const char* kModeTxt[4] = { MText(MT_ROUTE_AUTO_USB_BT), MText(MT_ROUTE_BT_ONLY), MText(MT_ROUTE_USB_ONLY), MText(MT_OFF) };
                    ShowToast(kModeTxt[m_localOutputMode]);
                }
            } else if (m_usbAudioCursor == 5) {
                if (in.pressA) {
                    m_ipc.StartChannelTest(600);
                    ShowToast(MText(MT_TOAST_TESTING_CHANNELS));
                }
            } else if (m_usbAudioCursor == 6) {
                if (in.pressA) {
                    m_ipc.SaveConfig();
                    ShowToast(MText(MT_TOAST_CONFIG_SAVED_BT_USB));
                }
            }
        } else if (m_screen == SCREEN_CONTROLS) {
            const int totalCtrl = CtrlItemCount();
            if (in.up   && m_controlsCursor > 0)             --m_controlsCursor;
            if (in.down && m_controlsCursor + 1 < totalCtrl) ++m_controlsCursor;
            if (m_controlsCursor < m_controlsScroll) m_controlsScroll = m_controlsCursor;
            if (m_controlsCursor >= m_controlsScroll + 7) m_controlsScroll = m_controlsCursor - 6;

            if (in.pressY && m_advancedMode) {
                ExecuteForgetCurrentOrSaved(false);
                return;
            }
            if (in.pressX) {
                m_ipc.DisconnectControllers();
                ShowToast(MText(MT_TOAST_PADS_DISCONNECTED));
                return;
            }
            if (in.pressA) {
                const CtrlItemId item = CtrlItemAt(m_controlsCursor);
                if (item == CTRL_CAPTURE) {
                    m_localHidEnabled = !m_localHidEnabled;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidEnabled ? MText(MT_TOAST_HID_ON)
                                                : MText(MT_TOAST_HID_OFF));
                } else if (item == CTRL_VIRTUAL) {
                    m_localHidInject = !m_localHidInject;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidInject ? MText(MT_TOAST_PAD_ON) : MText(MT_TOAST_PAD_OFF));
                } else if (item == CTRL_GENERIC) {
                    m_localHidGeneric = !m_localHidGeneric;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidGeneric ? MText(MT_TOAST_GENERIC_ON) : MText(MT_TOAST_GENERIC_OFF));
                } else if (item == CTRL_KBM_CAPTURE) {
                    m_localHidKbm = !m_localHidKbm;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(m_localHidKbm ? MText(MT_TOAST_KBM_ON)
                                            : MText(MT_TOAST_KBM_OFF));
                } else if (item == CTRL_GUIDE_PANEL) {
                    m_localGuidePanel = !m_localGuidePanel;
                    m_ipc.SetHidOptions(CurrentHidMask());
                    ShowToast(MText(m_localGuidePanel ? MT_GUIDE_ON : MT_GUIDE_OFF));
                } else if (item == CTRL_KBM_CONFIG) {
                    m_screen = SCREEN_KBM;
                    m_kbmCursor = 0;
                    m_kbmScroll = 0;
                    m_kbmWizard = 0;
                    RefreshKbmProfiles();
                } else if (item == CTRL_ANALOG_TEST) {
                    const int firstHid = FirstHidPlayer();
                    m_testerPlayer = (m_activePlayer >= 0 && m_activePlayer < 4)
                                     ? m_activePlayer : ((firstHid >= 0) ? firstHid : 0);
                    m_screen = SCREEN_ANALOG;
                    m_testerHoldB = 0.0f;
                    m_testerHoldX = 0.0f;
                    m_testerHoldY = 0.0f;
                } else if (item == CTRL_TEST) {
                    const int firstHid = FirstHidPlayer();
                    m_testerPlayer = (m_activePlayer >= 0 && m_activePlayer < 4)
                                     ? m_activePlayer : ((firstHid >= 0) ? firstHid : 0);
                    m_testerHoldB = 0.0f;
                    m_testerHoldX = 0.0f;
                    m_testerHoldY = 0.0f;
                    m_testerTrigX = false;
                    m_testerTrigY = false;
                    m_padTester.Open();
                    m_screen = SCREEN_TESTER;
                } else if (item == CTRL_REMAP) {
                    m_screen = SCREEN_REMAP;
                    m_remapCursor = 0;
                    m_remapScroll = 0;
                    m_captureActive = false;
                    m_wizardActive = false;
                    RefreshRemapExt();
                } else if (item == CTRL_PERIPH) {
                    OpenPeriph();
                } else if (item == CTRL_PADS) {
                    OpenPads();
                } else if (item == CTRL_PADWIZ) {
                    RefreshTitleLists();
                    m_padWizard.Open(m_bridge);
                    m_padWizardMs = AnyLink_NowMs();
                    m_padWizardBack = SCREEN_CONTROLS;
                    m_screen = SCREEN_PADWIZ;
                } else if (item == CTRL_PROFILES) {
                    OpenProfiles();
                } else if (item == CTRL_LAYOUTS) {
                    m_layoutPreview = 0;
                    m_screen = SCREEN_LAYOUTS;
                } else if (item == CTRL_RESET_REMAP) {
                    ResetRemapAndExt();
                } else if (item == CTRL_EXCEPTIONS) {
                    m_screen = SCREEN_EXCEPTIONS;
                    m_excCursor = 0;
                    m_excScroll = 0;
                    RefreshTitleLists();
                } else if (item == CTRL_DISCONNECT) {
                    m_ipc.DisconnectControllers();
                    ShowToast(MText(MT_TOAST_PADS_DISCONNECTED));
                }
            }
        } else if (m_screen == SCREEN_KBM) {
            const int total = 18;
            const int visible = 7;
            if (in.up && m_kbmCursor > 0) --m_kbmCursor;
            if (in.down && m_kbmCursor + 1 < total) ++m_kbmCursor;
            if (m_kbmCursor < m_kbmScroll) m_kbmScroll = m_kbmCursor;
            if (m_kbmCursor >= m_kbmScroll + visible) m_kbmScroll = m_kbmCursor - (visible - 1);

            if (m_kbmCursor == 1 && (in.left || in.right || in.pressA)) {
                int p = static_cast<int>(m_hidStatus.kbmPreset) + (in.left ? -1 : 1);
                if (p < 0 || p > 2) p = (in.left ? 2 : 0);
                m_ipc.SetKbmPreset(static_cast<unsigned long>(p));
                m_hidStatus.kbmPreset = static_cast<unsigned char>(p);
                ShowToast(KbmPresetNameUi(static_cast<unsigned int>(p)));
            } else if (m_kbmCursor == 2 && (in.left || in.right || in.pressA)) {
                int v = static_cast<int>(m_hidStatus.kbmSensitivity) + (in.left ? -5 : 5);
                if (v < 1) v = 1;
                if (v > 100) v = 100;
                m_ipc.SetKbmSensitivity(static_cast<unsigned long>(v));
                m_hidStatus.kbmSensitivity = static_cast<unsigned char>(v);
            } else if (m_kbmCursor == 3 && (in.left || in.right || in.pressA)) {
                int v = static_cast<int>(m_hidStatus.kbmSensitivityY) + (in.left ? -5 : 5);
                if (v < 1) v = 1;
                if (v > 100) v = 100;
                m_ipc.SetKbmSensitivityY(static_cast<unsigned long>(v));
                m_hidStatus.kbmSensitivityY = static_cast<unsigned char>(v);
            } else if (m_kbmCursor == 4 && (in.left || in.right || in.pressA)) {
                int v = static_cast<int>(m_hidStatus.kbmDeadzone) + (in.left ? -1 : 1);
                if (v < 0) v = 0;
                if (v > 40) v = 40;
                m_ipc.SetKbmDeadzone(static_cast<unsigned long>(v));
                m_hidStatus.kbmDeadzone = static_cast<unsigned char>(v);
            } else if (m_kbmCursor == 5 && (in.left || in.right || in.pressA)) {
                int v = static_cast<int>(m_hidStatus.kbmSmoothing) + (in.left ? -5 : 5);
                if (v < 0) v = 0;
                if (v > 100) v = 100;
                m_ipc.SetKbmSmoothing(static_cast<unsigned long>(v));
                m_hidStatus.kbmSmoothing = static_cast<unsigned char>(v);
            } else if (m_kbmCursor == 7 && (in.left || in.right || in.pressA)) {
                if (m_kbmTargetCount > 0) {
                    m_kbmTargetCursor += in.left ? -1 : 1;
                    if (m_kbmTargetCursor < 0) m_kbmTargetCursor = m_kbmTargetCount - 1;
                    if (m_kbmTargetCursor >= m_kbmTargetCount) m_kbmTargetCursor = 0;
                } else {
                    RefreshKbmProfiles();
                }
            } else if (in.pressA) {
                if (m_kbmCursor == 0) {
                    const bool on = (m_hidStatus.kbmEnabled == 0);
                    m_ipc.SetKbmEnabled(on ? 1u : 0u);
                    m_hidStatus.kbmEnabled = on ? 1u : 0u;
                    ShowToast(on ? MText(MT_KBM_MAP_ON) : MText(MT_KBM_MAP_OFF));
                } else if (m_kbmCursor == 6) {
                    const bool on = (m_hidStatus.kbmInvertY == 0);
                    m_ipc.SetKbmInvertY(on ? 1u : 0u);
                    m_hidStatus.kbmInvertY = on ? 1u : 0u;
                    ShowToast(MText(MT_TOAST_SAVED));
                } else if (m_kbmCursor == 8) {
                    unsigned int tid = KbmTargetTitleId();
                    if (tid == 0u) { RefreshKbmProfiles(); tid = KbmTargetTitleId(); }
                    if (tid != 0u) {
                        const bool ok = m_ipc.SaveKbmProfile(static_cast<unsigned long>(tid), "");
                        ShowToast(ok ? MText(MT_PROFILE_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
                        RefreshKbmProfiles();
                    }
                } else if (m_kbmCursor == 9) {
                    unsigned int tid = KbmTargetTitleId();
                    const bool ok = (tid != 0u) && m_ipc.LoadKbmProfile(static_cast<unsigned long>(tid));
                    ShowToast(MText(ok ? MT_PROFILE_LOADED : MT_NO_PROFILE));
                    RefreshKbmProfiles();
                    if (ok && m_ipc.GetHidStatus(m_hidStatus)) { }
                } else if (m_kbmCursor == 10) {
                    unsigned int tid = KbmTargetTitleId();
                    const bool ok = (tid != 0u) && m_ipc.DeleteKbmProfile(static_cast<unsigned long>(tid));
                    ShowToast(MText(ok ? MT_PROFILE_DELETED : MT_NO_PROFILE));
                    RefreshKbmProfiles();
                } else if (m_kbmCursor == 11) {
                    StartKbmWizard(false);
                } else if (m_kbmCursor == 12) {
                    StartKbmWizard(true);
                } else if (m_kbmCursor == 13) {
                    m_ipc.ResetKbm();
                    m_hidStatus.kbmEnabled = 0;
                    m_hidStatus.kbmSensitivity = 50;
                    m_hidStatus.kbmSensitivityY = 50;
                    m_hidStatus.kbmDeadzone = 8;
                    m_hidStatus.kbmSmoothing = 35;
                    m_hidStatus.kbmInvertY = 0;
                    if (m_hidStatus.kbmReserved & ANYLINK_KBM_EXTRA_PRESENT)
                        m_hidStatus.kbmReserved = ANYLINK_KBM_EXTRA_PRESENT | ANYLINK_KBM_MOUSE_TO_STICK;
                    m_hidStatus.kbmPreset = 0;
                    ShowToast(MText(MT_TOAST_RESET));
                    RefreshKbmProfiles();
                } else if (m_kbmCursor == 14) {
                    if (!(m_hidStatus.kbmReserved & ANYLINK_KBM_EXTRA_PRESENT) ||
                        !m_ipc.SupportsKbmMouseOptions()) {
                        ShowToast(MText(MT_UNAVAILABLE));
                    } else {
                        const bool on = (m_hidStatus.kbmReserved & ANYLINK_KBM_INVERT_X) == 0;
                        if (m_ipc.SetKbmInvertX(on ? 1u : 0u)) {
                            if (on) m_hidStatus.kbmReserved |= ANYLINK_KBM_INVERT_X;
                            else m_hidStatus.kbmReserved &= ~ANYLINK_KBM_INVERT_X;
                            ShowToast(MText(MT_TOAST_SAVED));
                        } else ShowToast(MText(MT_UNAVAILABLE));
                    }
                } else if (m_kbmCursor == 15) {
                    if (!(m_hidStatus.kbmReserved & ANYLINK_KBM_EXTRA_PRESENT) ||
                        !m_ipc.SupportsKbmMouseOptions()) {
                        ShowToast(MText(MT_UNAVAILABLE));
                    } else {
                        const bool on = (m_hidStatus.kbmReserved & ANYLINK_KBM_MOUSE_TO_STICK) == 0;
                        if (m_ipc.SetKbmMouseToStick(on ? 1u : 0u)) {
                            if (on) m_hidStatus.kbmReserved |= ANYLINK_KBM_MOUSE_TO_STICK;
                            else m_hidStatus.kbmReserved &= ~ANYLINK_KBM_MOUSE_TO_STICK;
                            ShowToast(MText(MT_TOAST_SAVED));
                        } else ShowToast(MText(MT_UNAVAILABLE));
                    }
                } else if (m_kbmCursor == 16) {
                    m_mousehookCursor = 0;
                    m_mousehookScroll = 0;
                    m_mhList = false;
                    PollMousehook();
                    m_screen = SCREEN_MOUSEHOOK;
                } else if (m_kbmCursor == 17) {
                    m_screen = SCREEN_CONTROLS;
                }
            }
        } else if (m_screen == SCREEN_MOUSEHOOK) {
            UpdateMousehook(in);
        } else if (m_screen == SCREEN_PERIPH) {
            UpdatePeriph(in);
        } else if (m_screen == SCREEN_PADS) {
            UpdatePads(in);
        } else if (m_screen == SCREEN_REMAP) {
            if (m_wizardActive) {
                // Ningun boton navega, cancela ni salta durante el asistente:
                // A/B/X/Y/Start/Back/D-Pad se capturan como paso. El unico
                // avance automatico es el timeout de 8 s si no hay input.
                return;
            }

            const int total = kRemapRows;

            if (!m_captureActive) {
                if (in.up && m_remapCursor > 0) --m_remapCursor;
                if (in.down && m_remapCursor + 1 < total) ++m_remapCursor;
                if (m_remapCursor < m_remapScroll) m_remapScroll = m_remapCursor;
                if (m_remapCursor >= m_remapScroll + 7) m_remapScroll = m_remapCursor - 6;

                if (m_remapCursor >= kRemapRowRb4 && m_remapCursor < kRemapRowReset) {
                    ChangeRb4Option(in);
                } else if (in.pressY) {
                    if (m_remapCursor >= 3 && m_remapCursor <= 19) {
                        // Y sobre un destino = omitirlo/desactivarlo (255).
                        const int ti = m_remapCursor - 3;
                        m_ipc.SetRemap(static_cast<unsigned long>(ti), 255u);
                        m_hidStatus.remap[ti] = 255u;
                        ShowToast(MText(MT_REMAP_TARGET_OFF));
                    } else {
                        StartWizard();
                    }
                } else if (in.pressX) {
                    if (m_remapCursor >= 3 && m_remapCursor <= 19) {
                        // X sobre un destino = resetear SOLO ese control a AUTO.
                        const int ti = m_remapCursor - 3;
                        m_ipc.SetRemap(static_cast<unsigned long>(ti), 0u);
                        m_hidStatus.remap[ti] = 0u;
                        ShowToast(MText(MT_REMAP_TARGET_AUTO));
                    } else {
                        ResetRemapAndExt();
                    }
                } else if (m_remapCursor == kRemapRowReset) {
                    if (in.pressA) ResetRemapAndExt();
                } else if (m_remapCursor == 0) {
                    if (in.pressA) StartWizard();
                } else if (m_remapCursor == 1) {
                    if (in.pressA) {
                        const bool next = (m_remapExt.swapAB == 0u);
                        m_ipc.SetSwapAB(next ? 1u : 0u);
                        m_remapExt.swapAB = next ? 1u : 0u;
                        ShowToast(next ? MText(MT_TOAST_SWAP_AB_ON) : MText(MT_TOAST_SWAP_AB_OFF));
                    }
                } else if (m_remapCursor == 2) {
                    if (in.pressA) {
                        const bool next = !m_lsToDpad;
                        m_ipc.SetLsToDpad(next ? 1u : 0u);
                        m_lsToDpad = next;
                        ShowToast(next ? MText(MT_TOAST_LS_DPAD_ON) : MText(MT_TOAST_LS_DPAD_OFF));
                    }
                } else if (m_remapCursor == 20) {
                    if (in.pressA) {
                        const bool next = (m_remapExt.guitarMode == 0u);
                        m_ipc.SetGuitarMode(next ? 1u : 0u);
                        m_remapExt.guitarMode = next ? 1u : 0u;
                        ShowToast(MText(next ? MT_GUITAR_ON : MT_GUITAR_OFF));
                    }
                } else {
                    const int ti = m_remapCursor - 3;
                    if (in.pressA) {
                        m_captureActive = true;
                        m_captureTarget = ti;
                        m_captureBaseline = m_hidStatus.rawButtons;
                        m_captureStart = AnyLink_NowMs();
                        ShowToast(MText(MT_REMAP_WAIT));
                    }
                }
            }
        } else if (m_screen == SCREEN_EXCEPTIONS) {
            const int total = m_titleExcCount + m_titleSeenCount;
            if (in.up && m_excCursor > 0) --m_excCursor;
            if (in.down && m_excCursor + 1 < total) ++m_excCursor;
            if (m_excCursor < m_excScroll) m_excScroll = m_excCursor;
            if (m_excCursor >= m_excScroll + 7) m_excScroll = m_excCursor - 6;

            if (in.pressA) {
                if (m_excCursor < m_titleExcCount) {
                    // Excepcion existente: A la elimina (vuelve a emular).
                    const unsigned long id = m_titleExc[m_excCursor];
                    m_ipc.RemoveTitleException(id);
                    RefreshTitleLists();
                    ShowToast(MText(MT_EXC_REMOVED));
                } else {
                    const int si = m_excCursor - m_titleExcCount;
                    if (si >= 0 && si < m_titleSeenCount) {
                        const unsigned long id = m_titleSeen[si];
                        m_ipc.SetTitleException(id, 1u);
                        RefreshTitleLists();
                        ShowToast(MText(MT_EXC_ADDED));
                    }
                }
            } else if (in.pressX) {
                if (m_excCursor < m_titleExcCount) {
                    const unsigned long id = m_titleExc[m_excCursor];
                    m_ipc.RemoveTitleException(id);
                    RefreshTitleLists();
                    ShowToast(MText(MT_EXC_REMOVED));
                }
            } else if (in.pressY) {
                RefreshTitleLists();
                ShowToast(MText(MT_LIST_UPDATED));
            }
        } else if (m_screen == SCREEN_DIAG) {
            if (in.pressX || in.pressA) {
                RefreshLogTail();
                ShowToast(MText(MT_TOAST_LOG_UPDATED));
            }
            if (in.up   && m_diagScroll > 0) --m_diagScroll;
            if (in.down && m_diagScroll + 1 < m_logLineCount) ++m_diagScroll;
            if (in.pressY) {
                m_screen = SCREEN_DEVREPORT;
                m_devRepCursor = 0;
                m_devRepScroll = 0;
                PollDeviceReport(ANYLINK_DEVREP_REFRESH);
            }
        } else if (m_screen == SCREEN_DEVREPORT) {
            if (AnyLink_NowMs() - m_devRepPollMs >= 500u) PollDeviceReport(ANYLINK_DEVREP_QUERY);
            const int total = static_cast<int>(m_devRepInfo.count);
            const bool busy = (m_devRepInfo.state == 1u || m_devRepInfo.state == 2u);
            if (in.up && m_devRepCursor > 0) --m_devRepCursor;
            if (in.down && m_devRepCursor + 1 < total) ++m_devRepCursor;
            if (m_devRepCursor >= total) m_devRepCursor = total > 0 ? total - 1 : 0;
            if (m_devRepCursor < m_devRepScroll) m_devRepScroll = m_devRepCursor;
            if (m_devRepCursor >= m_devRepScroll + kDevRepRows) m_devRepScroll = m_devRepCursor - kDevRepRows + 1;
            // Con una captura en marcha se ignoran A e Y: el mando que se esta
            // informando puede ser el mismo que mueve el Manager.
            if (!busy && in.pressA && total > 0) {
                AnyLinkDevReportInfo info;
                if (!m_ipc.DeviceReport(ANYLINK_DEVREP_START,
                                        static_cast<unsigned long>(m_devRepCursor), info)) {
                    ShowToast(MText(info.magic ? MT_DEVREP_ERROR : MT_UNAVAILABLE));
                }
                PollDeviceReport(ANYLINK_DEVREP_QUERY);
            } else if (!busy && in.pressY) {
                m_devRepCursor = 0;
                m_devRepScroll = 0;
                PollDeviceReport(ANYLINK_DEVREP_REFRESH);
            }
        } else if (m_screen == SCREEN_WIFI) {
            HandleWifiInput(in);
        } else if (m_screen == SCREEN_ADVSET) {
            if (in.up)   m_advCursor = (m_advCursor + 6) % 7;
            if (in.down) m_advCursor = (m_advCursor + 1) % 7;
            if (m_advCursor < 5) {
                if (in.left || in.right || in.pressA) ToggleFlag(ANYLINK_FLAG_BLE_KEEPALIVE + m_advCursor);
            } else if (m_advCursor == 5) {
                if (in.left || in.right || in.pressA) ChangeSafeBoot(in.left ? -1 : 1);
            } else if (in.pressA) {
                const bool ok = m_safeBoot != 0u && m_ipc.SafeBoot(ANYLINK_SAFE_BOOT_CLEAR, 0u) != 0u;
                ShowToast(MText(ok ? MT_SB_CLEARED : MT_UNAVAILABLE));
            }
        } else if (m_screen == SCREEN_REPORT) {
            if (in.pressA) BuildReport();
        } else if (m_screen == SCREEN_CONFIG) {
            const int cfgCount = CfgItemCount();
            if (in.up)   { m_cfgCursor = (m_cfgCursor + cfgCount - 1) % cfgCount; m_factoryConfirmTick = 0; }
            if (in.down) { m_cfgCursor = (m_cfgCursor + 1) % cfgCount; m_factoryConfirmTick = 0; }

            const CfgItemId item = CfgItemAt(m_cfgCursor);
            if (item == CFG_LANG && (in.left || in.right || in.pressA)) {
                int dir = (in.left) ? -1 : 1;
                m_lang = (m_lang + dir + ML_COUNT) % ML_COUNT;
                MSetLang(m_lang);
                const bool ok = SaveLanguage();
                ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
            } else if (item == CFG_KEYBOARD && (in.left || in.right || in.pressA)) {
                ToggleKeyboardSetting();
            } else if (item == CFG_ASPECT && (in.left || in.right || in.pressA)) {
                TryScreenSetting((m_aspectPref + (in.left ? MANAGER_ASPECT_COUNT - 1 : 1)) % MANAGER_ASPECT_COUNT, m_largeText);
            } else if (item == CFG_TEXT_SIZE && (in.left || in.right || in.pressA)) {
                TryScreenSetting(m_aspectPref, !m_largeText);
            } else if (item == CFG_SOUNDS && (in.left || in.right || in.pressA)) {
                ChangeSounds(!m_soundsOn, m_soundVolume);
            } else if (item == CFG_SOUND_VOLUME && (in.left || in.right || in.pressA)) {
                ChangeSounds(m_soundsOn, UiSound_StepVolume(m_soundVolume, in.left ? -1 : 1));
            } else if (item == CFG_EXIT_DASH && (in.left || in.right || in.pressA)) {
                ChangeExitDash(in.left ? -1 : 1);
            } else if (item == CFG_THEME && (in.left || in.right || in.pressA)) {
                int dir = (in.left) ? -1 : 1;
                m_theme = (m_theme + dir + 5) % 5;
                ApplyTheme(m_theme);
                m_ipc.SetTheme(static_cast<unsigned long>(m_theme));
                const bool ok = m_ipc.SaveConfig();
                ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
            } else if (item == CFG_VIBRATION && (in.left || in.right || in.pressA)) {
                // Ajuste de vibracion en pasos del 10 % (0..100) para todos los mandos.
                int step = (in.left) ? -10 : 10;
                m_vibrationScale += step;
                if (m_vibrationScale < 0) m_vibrationScale = 0;
                if (m_vibrationScale > 100) m_vibrationScale = 100;
                m_ipc.SetVibrationScale(static_cast<unsigned long>(m_vibrationScale));
                const bool ok = m_ipc.SaveConfig();
                ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
            } else if (item == CFG_IMPULSE && (in.left || in.right || in.pressA || in.pressX)) {
                // Gatillos de impulso de los mandos Xbox One / Series (GIP).
                m_impulseTriggers = !m_impulseTriggers;
                m_ipc.SetImpulseTriggers(m_impulseTriggers ? 1u : 0u);
                const bool ok = m_ipc.SaveConfig();
                ShowToast(ok ? MText(MT_TOAST_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
            } else if (item == CFG_ADVANCED && (in.left || in.right || in.pressA || in.pressX)) {
                ToggleAdvancedMode();
            } else if (item == CFG_DS4_AUDIO && (in.left || in.right || in.pressA || in.pressX)) {
                m_ds4Audio = !m_ds4Audio;
                m_ipc.SetDs4Audio(m_ds4Audio ? 1u : 0u);
                ShowToast(m_ds4Audio
                    ? MText(MT_DS4_ON)
                    : MText(MT_DS4_OFF));
            } else if (item == CFG_USB_ETH && (in.left || in.right || in.pressA || in.pressX)) {
                const bool newVal = (m_usbEnetStatus.configured == 0u);
                if (m_ipc.SetUsbEthEnabled(newVal)) {
                    m_usbEnetStatus.configured = newVal ? 1u : 0u;
                    m_usbEnetStatus.restartRequired =
                        (m_usbEnetStatus.configured != m_usbEnetStatus.enabled) ? 1u : 0u;
                    m_ipc.SaveConfig();
                    ShowToast(MText(MT_RESTART_USBETH));
                } else {
                    ShowToast(MText(MT_TOAST_PLUGIN_MISSING));
                }
            } else if (item == CFG_CLOUD_GAMING && (in.pressA || in.pressX) && m_cloudScreen.Open(m_cloudHost)) {
                m_screen = SCREEN_CLOUD;
                m_lastSubScreen = SCREEN_CLOUD;
            } else if (item == CFG_CLOUD_GAMING && m_cloudState != 0ul) {
                // Con las tres opciones se cambia dentro, donde se explican.
            } else if (item == CFG_CLOUD_GAMING && (in.left || in.right || in.pressA || in.pressX)) {
                const bool newVal = !m_cloudGamingMode;
                if (m_ipc.SetCloudGamingMode(newVal ? 1u : 0u)) {
                    m_cloudGamingMode = newVal;
                    m_cloudRestartPending = true;
                    m_ipc.SaveConfig();
                    ShowToast(newVal ? MText(MT_CLOUD_MODE_ON) : MText(MT_CLOUD_MODE_OFF));
                } else {
                    ShowToast(MText(MT_TOAST_PLUGIN_MISSING));
                }
            } else if (item == CFG_CLOUD_EXIT_FIX && (in.left || in.right || in.pressA || in.pressX)) {
                const bool newVal = !m_cloudExitFix;
                if (m_ipc.SetCloudExitFixes(newVal ? 1u : 0u)) {
                    m_cloudExitFix = newVal;
                    m_ipc.SaveConfig();
                    ShowToast(MText(MT_TOAST_CONFIG_SAVED));
                } else {
                    ShowToast(MText(MT_TOAST_PLUGIN_MISSING));
                }
            } else if (item == CFG_INSTALLER && in.pressA) {
                OpenInstallerWizard(false);
            } else if (item == CFG_REPAIR && in.pressA) {
                StartRepair();
            } else if (item == CFG_DEVICES && in.pressA) {
                if (m_devices.Open(m_deviceHost)) {
                    m_screen = SCREEN_DEVICES;
                    m_lastSubScreen = SCREEN_DEVICES;
                } else {
                    ShowToast(MText(MT_TOAST_PLUGIN_MISSING));
                }
            } else if (item == CFG_PLUGINS && in.pressA) {
                if (AnyLinkFirmware_IsBusy() || AnyLinkUpdate_IsBusy() || AnyLinkInstaller_IsBusy()) {
                    ShowToast(MText(MT_WAIT_OPERATION));
                } else {
                    m_plugins.Open(m_pluginHost);
                    m_screen = SCREEN_PLUGINS;
                    m_lastSubScreen = SCREEN_PLUGINS;
                }
            } else if (item == CFG_BACKUP && in.pressA) {
                m_screen = SCREEN_BACKUP;
                m_lastSubScreen = SCREEN_BACKUP;
                m_backup.Open(m_backupHost);
            } else if (item == CFG_REPORT && in.pressA) {
                BuildReport();
                m_screen = SCREEN_REPORT;
                m_lastSubScreen = SCREEN_REPORT;
            } else if (item == CFG_UPDATE_CHECK && (in.left || in.right || in.pressA)) {
                ToggleFlag(ANYLINK_FLAG_MANAGER_UPDATE_CHECK);
            } else if (item == CFG_ADV_HDR && in.pressA) {
                RefreshFlags();
                m_advCursor = 0;
                m_screen = SCREEN_ADVSET;
                m_lastSubScreen = SCREEN_ADVSET;
            } else if (item == CFG_UPDATE && in.pressA) {
                StartUpdateFromUi();
            } else if (item == CFG_FIRMWARE && in.pressA) {
                StartFirmwareFromUi();
            } else if (in.pressA) {
                if (item == CFG_SAVE) {
                    const bool ok = m_ipc.SaveConfig();
                    m_ipc.SaveRemap();
                    ShowToast(ok ? MText(MT_TOAST_CONFIG_SAVED) : MText(MT_TOAST_PLUGIN_MISSING));
                } else if (item == CFG_RECONNECT) {
                    if (m_status.lastTargetMac[0] != '\0') {
                        m_ipc.ConnectDevice(m_status.lastTargetMac);
                        ShowToast(MText(MT_TOAST_RECONNECTING));
                    } else {
                        ShowToast(MText(MT_TOAST_NO_PREV));
                    }
                } else if (item == CFG_FORGET) {
                    ExecuteForgetCurrentOrSaved(false);
                } else if (item == CFG_IPC) {
                    m_attached = m_ipc.TryAttach();
                    ShowToast(m_attached ? MText(MT_TOAST_IPC_ACTIVE) : MText(MT_TOAST_PLUGIN_MISSING));
                } else if (item == CFG_FACTORY) {
                    const DWORD now = AnyLink_NowMs();
                    if (m_factoryConfirmTick == 0 || (now - m_factoryConfirmTick) > 4000u) {
                        m_factoryConfirmTick = now;
                        ShowToast(MText(MT_TOAST_FACTORY_CONFIRM));
                    } else {
                        m_factoryConfirmTick = 0;
                        if (m_ipc.FactoryReset()) {
                            m_lang = 0;
                            MSetLang(0);
                            m_theme = 0;
                            ApplyTheme(0);
                            m_advancedMode = false;
                            m_localVolPercent = 80;
                            m_localMuted = false;
                            m_localProfileMode = 0;
                            m_localToneActive = false;
                            m_localMicMonitor = false;
                            m_localOutputMode = 0;
                            m_localUsbVolPercent = 100;
                            m_localUsbMuted = false;
                            m_localChannelMode = 0;
                            m_localHidEnabled = true;
                            m_localHidGeneric = false;
                            m_localHidKbm = false;
                            m_localHidInject = true;
                            m_localGuidePanel = true;
                            memset(m_hidStatus.remap, 0, sizeof(m_hidStatus.remap));
                            AnyLinkUsbEnetStatus enetAfterReset;
                            if (m_ipc.GetUsbEnetStatus(enetAfterReset)) m_usbEnetStatus = enetAfterReset;
                            ClampModeCursors();
                            ShowToast(MText(MT_TOAST_FACTORY_DONE));
                        } else {
                            ShowToast(MText(MT_PLUGIN_NOT_FOUND));
                        }
                    }
                } else if (item == CFG_EXIT) {
                    m_ipc.SaveConfig();
                    m_ipc.SaveRemap();
                    m_running = false;
                }
            }
        }
    }

    void UpdateVuChannel(float rawVal, float dt, float& smoothVal, float& peakVal, float& holdTimer) {
        smoothVal = DampF(smoothVal, rawVal, dt, 18.0f);
        if (rawVal >= peakVal) {
            peakVal = rawVal;
            holdTimer = 0.65f;
        } else {
            holdTimer -= dt;
            if (holdTimer <= 0.0f) {
                peakVal = DampF(peakVal, rawVal, dt, 6.0f);
            }
        }
    }

    void UpdateAnimations(float dt) {
        float targetSub = (m_screen == SCREEN_HUB) ? 0.0f : 1.0f;
        m_subLerp = DampF(m_subLerp, targetSub, dt, 11.0f);

        for (int i = 0; i < static_cast<int>(sizeof(m_hubBarLerp) / sizeof(m_hubBarLerp[0])); ++i) {
            float t = (m_screen == SCREEN_HUB && m_hubIndex == i) ? 1.0f : 0.0f;
            m_hubBarLerp[i] = DampF(m_hubBarLerp[i], t, dt, 11.0f);
        }

        int activeRow = -1;
        if (m_screen == SCREEN_BLUETOOTH)      activeRow = m_btCursor - m_btScroll;
        else if (m_screen == SCREEN_AUDIO)     activeRow = m_audioCursor;
        else if (m_screen == SCREEN_USB_AUDIO) activeRow = m_usbAudioCursor;
        else if (m_screen == SCREEN_CONTROLS)  activeRow = m_controlsCursor - m_controlsScroll;
        else if (m_screen == SCREEN_REMAP)     activeRow = m_remapCursor - m_remapScroll;
        else if (m_screen == SCREEN_EXCEPTIONS) activeRow = m_excCursor - m_excScroll;
        else if (m_screen == SCREEN_MOUSEHOOK) activeRow = m_mousehookCursor - m_mousehookScroll;
        else if (m_screen == SCREEN_PERIPH)     activeRow = m_periphCursor - m_periphScroll;
        else if (m_screen == SCREEN_PADS)       activeRow = m_padsCursor - m_padsScroll;
        else if (m_screen == SCREEN_CONFIG)    activeRow = m_cfgCursor;
        else if (m_screen == SCREEN_WIFI)      activeRow = m_wifiCursor - m_wifiScroll;
        for (int i = 0; i < CFG_ITEM_COUNT; ++i) {
            const float t = (i == activeRow) ? 1.0f : 0.0f;
            m_rowLerp[i] = DampF(m_rowLerp[i], t, dt, 16.0f);
        }

        m_listKick = DampF(m_listKick, 0.0f, dt, 14.0f);

        float rawL   = ClampF(static_cast<float>(m_status.levelLeft)  / 32767.0f, 0.0f, 1.0f);
        float rawR   = ClampF(static_cast<float>(m_status.levelRight) / 32767.0f, 0.0f, 1.0f);
        float rawMic = ClampF(static_cast<float>(m_status.micLevel)   / 32767.0f, 0.0f, 1.0f);

        UpdateVuChannel(rawL,   dt, m_vuLeftSmooth,  m_vuLeftPeak,  m_vuPeakHoldL);
        UpdateVuChannel(rawR,   dt, m_vuRightSmooth, m_vuRightPeak, m_vuPeakHoldR);
        UpdateVuChannel(rawMic, dt, m_vuMicSmooth,   m_vuMicPeak,   m_vuPeakHoldMic);

        // Safe Wizard cancel: hold START+BACK for 2.0s on any controller.
        if (m_screen == SCREEN_REMAP && m_wizardActive) {
            const bool hidStartBack = ((m_hidStatus.buttons & (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK)) ==
                                       (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK));
            if ((m_startHeld && m_backHeld) || hidStartBack) {
                m_wizardCancelHold += dt;
                if (m_wizardCancelHold >= 2.0f) {
                    m_wizardCancelHold = 0.0f;
                    m_wizardActive = false;
                    m_wizardWaitRelease = false;
                    m_captureActive = false;
                    m_uiAudio.PlayBack();
                    ShowToast(MText(MT_WIZ_CANCELLED));
                }
            } else {
                m_wizardCancelHold = 0.0f;
            }
        } else {
            m_wizardCancelHold = 0.0f;
        }

        // START+BACK mantenidos 1 s: unico gesto que cambia P1..P4.
        if (m_screen == SCREEN_ANALOG || m_screen == SCREEN_TESTER) {
            if (m_startHeld && m_backHeld) {
                m_playerComboHold += dt;
                if (m_playerComboHold >= 1.0f) {
                    m_playerComboHold = 0.0f;
                    m_testerPlayer = (m_testerPlayer + 1) % 4;
                    m_uiAudio.PlayMove();
                }
            } else {
                m_playerComboHold = 0.0f;
            }
        } else {
            m_playerComboHold = 0.0f;
        }

        if (m_toastTimer > 0.0f) {
            m_toastTimer -= dt;
            if (m_toastTimer < 0.0f) m_toastTimer = 0.0f;
        }

        if (m_vibTimer > 0.0f) {
            m_vibTimer -= dt;
            if (m_vibTimer <= 0.0f) {
                StopActiveVibration();
            }
        }
    }

    float ScreenXToWorldX(float screenX, float fovYRad, float camDist) const {
        const float W = static_cast<float>(m_renderer.GetWidth());
        const float aspect = m_renderer.GetAspect();
        const float ndcX = (screenX / W) * 2.0f - 1.0f;
        return ndcX * aspect * tanf(fovYRad * 0.5f) * camDist;
    }

    void RenderBackground() {
        const float W = static_cast<float>(m_renderer.GetWidth());
        const float H = static_cast<float>(m_renderer.GetHeight());

        m_renderer.SetOrtho2D();
        m_renderer.SetDepthTest(false);
        m_renderer.SetBlendAlpha();
        m_renderer.DrawRectGrad(0.0f, 0.0f, W, H, g_colBgTop, g_colBgBot);

        const int stepY = (H < 540.0f) ? 4 : 6;
        for (int y = 0; y < static_cast<int>(H); y += stepY) {
            m_renderer.DrawLine2D(0.0f, static_cast<float>(y), W, static_cast<float>(y),
                                  D3DCOLOR_ARGB(14, 0, 0, 0), D3DCOLOR_ARGB(14, 0, 0, 0));
        }

        m_renderer.SetPerspective3D(0.78f, m_renderer.GetAspect(), 0.1f, 50.0f, 0.0f, 0.0f, -7.2f, 0.0f, 0.0f, 0.0f);
        m_renderer.SetBlendAdditive();
        m_renderer.DrawWireframeSphereGrid(
            0.0f, 0.0f, 2.2f, 5.2f,
            m_timeSec * 0.11f,
            0.22f + sinf(m_timeSec * 0.17f) * 0.08f,
            WithAlpha(g_colPanelEdge, 62u),
            WithAlpha(g_colPanelEdge, 30u)
        );
        m_renderer.DrawOrbitalRing3D(
            -0.4f, 0.2f, 1.5f, 3.3f, 0.08f,
            0.9f, m_timeSec * 0.28f, 0.35f,
            WithAlpha(g_colPanelEdge, 70u),
            WithAlpha(g_colBgBot, 0u)
        );
        m_renderer.DrawOrbitalRing3D(
            0.8f, -0.3f, 1.8f, 2.6f, 0.06f,
            -0.6f, -m_timeSec * 0.21f, -0.25f,
            WithAlpha(g_colLimeTop, 55u),
            WithAlpha(g_colBgBot, 0u)
        );
    }

    // --- Prompts alineados a la derecha sin solaparse ---
    float PromptWidth(const char* label, float u) const {
        const float rCirc = 12.0f * u;
        const float labelScale = 1.90f * u;
        return rCirc + 7.0f * u + m_renderer.MeasureTextWidth(label, labelScale);
    }

    void KeepPrompt(char btn, D3DCOLOR col, const char* label) {
        if (m_promptCount >= 5) return;
        m_prompts[m_promptCount].btn = btn;
        m_prompts[m_promptCount].col = col;
        m_prompts[m_promptCount++].label = label;
    }

    void DrawPromptRight(float& rightX, float y, char btn, D3DCOLOR col, const char* label, float u) {
        if (m_promptsKept) {        // la compacta los reparte luego en las lineas que hagan falta
            KeepPrompt(btn, col, label);
            return;
        }
        const float w = PromptWidth(label, u);
        const float x = rightX - w;
        m_renderer.DrawButtonPrompt(x, y, btn, col, label, u);
        rightX = x - 22.0f * u;
    }

    void BuildWirelessBadge(char* out, size_t cap) const {
        if (m_wirelessStatus.vendorId != 0u) {
            _snprintf(out, cap - 1u, "XBOX WLS: %s (%04X:%04X)", WirelessStateLabel(),
                      static_cast<unsigned>(m_wirelessStatus.vendorId), static_cast<unsigned>(m_wirelessStatus.productId));
        } else {
            _snprintf(out, cap - 1u, "XBOX WLS: %s (045E:02FE/02E6)", WirelessStateLabel());
        }
        out[cap - 1u] = '\0';
    }

    void BuildHubCaption(char* out, size_t cap) const {
        if (!m_attached) {
            _snprintf(out, cap - 1u, "%s", PluginOffStatusText());
        } else if (!BtAdapterVisible(m_status)) {
            if (m_advancedMode) {
                _snprintf(out, cap - 1u, "DONGLE BT: %s | XAUDIO: %s",
                          MText(MT_OFF),
                          m_status.audioCaptureActive ? MText(MT_ACTIVE) : MText(MT_OFF));
            } else {
                _snprintf(out, cap - 1u, "BLUETOOTH: %s | AUDIO: %s",
                          MText(MT_OFF), MText(MT_WAITING));
            }
        } else {
            if (m_advancedMode) {
                _snprintf(out, cap - 1u, "DONGLE: %s (%s) | %s",
                          BtAdapterStatusLabel(m_status),
                          m_status.adapterMac[0] ? m_status.adapterMac : "00:00:00:00:00:00",
                          (m_status.streamActive || m_status.scoConnected) ? m_status.connectedName : ConnStateToText(m_status.connState));
            } else {
                const char* btState = BtAdapterVisible(m_status)
                    ? BtAdapterStatusLabel(m_status)
                    : MText(MT_OFF);
                const char* audioState = (m_status.streamActive || m_status.scoConnected)
                    ? MText(MT_CONNECTED) : MText(MT_WAITING);
                _snprintf(out, cap - 1u, "BLUETOOTH: %s | AUDIO: %s",
                          btState, audioState);
            }
        }
        out[cap - 1u] = '\0';
    }

    // Lo que se dibuja a mano en la compacta (hueco ya sin titulo ni pie).
    CompactBox HandDrawn() {
        const CompactBox b = CompactFlow::Get().Box();
        CompactFlow::Get().End();
        return b;
    }

    void RenderCompactHub(float alpha) {
        CompactFlow& flow = CompactFlow::Get();
        const PadSkin skin = PadColors();
        const float u = m_renderer.GetUiScale(), x = m_renderer.GetSafeMarginX() - (1.0f - alpha) * 150.0f * u;
        const float w = m_renderer.GetWidth() - 2.0f * m_renderer.GetSafeMarginX();
        const float s = m_renderer.GetBodyScale(), bottom = m_renderer.GetHeight() - m_renderer.GetSafeMarginY();
        float y = m_renderer.GetSafeMarginY();
        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAlpha();
        m_renderer.DrawTextFitted(x, y, w, s * 1.6f, s, g_colLimeTop, "ANYLINK 360 MANAGER");
        y += 8.0f * m_renderer.EffectiveTextScale(s * 1.6f) + 4.0f * u;
        y = CompactFlow::Paragraph(m_renderer, x, y, w, g_colTextDim, MText(MT_HUB_SUBTITLE)) + 4.0f * u;

        const CompactPrompt prompts[2] = {
            { 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_SELECT) }, { 'B', D3DCOLOR_ARGB(255, 215, 52, 42), MText(MT_EXIT) }
        };
        const float footH = CompactFlow::Prompts(m_renderer, prompts, 2, x, bottom, w, true);
        CompactBox box;
        box.x = x;
        box.y = y;
        box.w = w;
        box.h = bottom - footH - 6.0f * u - y;
        flow.Begin(-1, box);
        for (int i = 0; i < HubItemCount(); ++i) flow.Row(HubTitleAt(i), NULL, i == m_hubIndex);

        const D3DCOLOR kOk = D3DCOLOR_ARGB(255, 90, 250, 100), kWait = D3DCOLOR_ARGB(255, 240, 220, 120),
                       kBad = D3DCOLOR_ARGB(255, 255, 80, 60), kIdle = D3DCOLOR_ARGB(255, 140, 190, 170);
        flow.Status(m_attached ? kOk : kBad, m_attached ? g_colTextLight : D3DCOLOR_ARGB(255, 255, 200, 120),
                    m_attached ? MText(MT_PLUGIN_ACTIVE) : PluginOffStatusText());
        char line[256];
        if (m_attached) {
            BuildHubCaption(line, sizeof(line));
            flow.Status(BtAdapterVisible(m_status) ? kOk : kIdle, g_colTextLight, line);
        }
        BuildWirelessBadge(line, sizeof(line));
        const unsigned int wls = m_wirelessStatus.state;
        flow.Status(wls == ANYLINK_WLS_READY ? kOk : wls == ANYLINK_WLS_DETECTED ? kWait
                    : wls == ANYLINK_WLS_FW_MISSING || wls == ANYLINK_WLS_FW_ERROR ? kBad : kIdle, g_colTextLight, line);
        BuildUsbEnetBadge(line, sizeof(line));
        const unsigned int eth = m_usbEnetStatus.state;
        flow.Status(eth == ANYLINK_ENET_CONNECTED ? kOk : eth == ANYLINK_ENET_HOOK_CONFLICT || eth == ANYLINK_ENET_UNSUPPORTED ? kBad
                    : eth == ANYLINK_ENET_WAITING_ADAPTER || eth == ANYLINK_ENET_INITIALIZING || eth == ANYLINK_ENET_LINK_DOWN ? kWait
                    : kIdle, g_colTextLight, line);
        flow.Draw(m_renderer, skin, m_timeSec);
    }

    void RenderHubLayer(float alpha) {
        if (alpha <= 0.02f) return;
        if (m_renderer.Compact()) {
            if (alpha > 0.5f) RenderCompactHub(alpha);
            return;
        }
        DWORD aByte = static_cast<DWORD>(alpha * 255.0f);

        const float W = static_cast<float>(m_renderer.GetWidth());
        const float H = static_cast<float>(m_renderer.GetHeight());
        const float safeL = m_renderer.GetSafeMarginX();
        const float safeT = m_renderer.GetSafeMarginY();
        const float safeW = W - 2.0f * safeL;
        const float safeH = H - 2.0f * safeT;
        const float u     = m_renderer.GetUiScale();
        const bool  is4x3 = m_renderer.Is4x3();

        float slideX = (1.0f - alpha) * (-75.0f * u);
        float orbFracX = is4x3 ? 0.20f : 0.22f;
        float orbX = safeL + safeW * orbFracX + slideX;
        float orbY = safeT + safeH * 0.44f;
        float pulse = 0.88f + 0.12f * sinf(m_timeSec * 2.8f);
        float orbScale = u * (is4x3 ? 0.86f : 1.0f);

        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAdditive();
        m_renderer.DrawCircleGlow(orbX, orbY, 240.0f * orbScale * pulse, WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 115.0f)));
        m_renderer.DrawCircleGlow(orbX, orbY, 160.0f * orbScale * pulse, WithAlpha(g_colLimeBot, static_cast<DWORD>(alpha * 185.0f)));
        m_renderer.DrawCircleGlow(orbX, orbY,  84.0f * orbScale * pulse, WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 235.0f)));

        // Posición 3D exacta del centro del orbe para 4:3 y 16:9
        m_renderer.SetPerspective3D(0.75f, m_renderer.GetAspect(), 0.1f, 30.0f, 0.0f, 0.0f, -6.5f, 0.0f, 0.0f, 0.0f);
        float orbWorldX = ScreenXToWorldX(orbX, 0.75f, 6.5f);
        float orbWorldScale = is4x3 ? 0.82f : 1.0f;
        m_renderer.DrawOrbitalRing3D(orbWorldX, 0.15f, 0.0f, 1.45f * orbWorldScale, 0.08f, 0.55f, m_timeSec * 0.9f, 0.2f,
                                     WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 200.0f)),
                                     WithAlpha(g_colPanelEdge, 0u));
        m_renderer.DrawOrbitalRing3D(orbWorldX, 0.15f, 0.0f, 1.15f * orbWorldScale, 0.06f, -0.7f, -m_timeSec * 1.1f, 0.4f,
                                     WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 170.0f)),
                                     WithAlpha(g_colBgBot, 0u));
        m_renderer.DrawXboxCenterX3D(orbWorldX, 0.15f, 0.0f, 0.82f * orbWorldScale, m_timeSec * 0.75f,
                                     WithAlpha(g_colTextLight, static_cast<DWORD>(alpha * 230.0f)));

        m_renderer.SetOrtho2D();
        const int hubCount = HubItemCount();

        float menuLeft  = safeL + safeW * (is4x3 ? 0.42f : 0.44f);
        float menuW     = safeL + safeW - menuLeft;
        const float footerY = safeT + safeH - 46.0f * u;
        const float badgeH  = 30.0f * u;
        const float badgeY  = footerY - badgeH - 8.0f * u;
        const ManagerHubBars bars = Manager_HubBars(safeT, safeH, u, badgeY, hubCount, m_advancedMode);
        const float barsTop = bars.top, barH = bars.height, barGap = bars.gap;
        float nodeGap   = menuLeft - (orbX + 70.0f * orbScale);
        float arcMidX   = menuLeft - (nodeGap * 0.36f);

        m_renderer.SetBlendAlpha();
        float titleScale = ClampF(3.3f * u, 1.6f, 4.8f);
        float subScale   = ClampF(1.65f * u, 0.95f, 2.5f);
        m_renderer.DrawTextTruncated(menuLeft - slideX * 0.4f, safeT + 6.0f * u, menuW, titleScale,
                                     WithAlpha(g_colLimeTop, aByte), "ANYLINK 360 MANAGER");
        m_renderer.DrawTextTruncated(menuLeft - slideX * 0.4f, safeT + 6.0f * u + titleScale * 10.5f, menuW, subScale,
                                     WithAlpha(g_colTextDim, aByte), MText(MT_HUB_SUBTITLE));

        for (int i = 0; i < hubCount; ++i) {
            float sel = EaseOutCubic(m_hubBarLerp[i]);
            float curveOffset = (i >= 1 && i <= 4) ? (22.0f * u) : 0.0f;
            float nx = arcMidX + curveOffset + slideX * 0.35f;
            float by = barsTop + static_cast<float>(i) * (barH + barGap);
            float ny = by + barH * 0.5f;
            float bx = menuLeft + sel * (14.0f * u) - slideX;
            float bw = menuW - sel * (14.0f * u);

            DWORD filCol = LerpColorARGB(WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 110.0f)),
                                         WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 240.0f)), sel);
            m_renderer.DrawLine2D(orbX + 58.0f * orbScale, orbY, nx, ny, filCol, filCol);
            m_renderer.DrawLine2D(nx, ny, bx, ny, filCol, filCol);

            m_renderer.SetBlendAdditive();
            m_renderer.DrawCircleGlow(nx, ny, (19.0f + sel * 12.0f) * u, filCol);
            m_renderer.SetBlendAlpha();
            D3DCOLOR nodeCore = LerpColorARGB(WithAlpha(g_colPanelEdge, aByte), WithAlpha(g_colLimeTop, aByte), sel);
            m_renderer.DrawCircleSolid(nx, ny, (8.0f + sel * 2.5f) * u, nodeCore, WithAlpha(g_colPanelBot, aByte), 16);

            DWORD topC = LerpColorARGB(g_colPanelTop, g_colLimeTop, sel);
            DWORD botC = LerpColorARGB(g_colPanelBot, g_colLimeBot, sel);
            DWORD brdC = LerpColorARGB(g_colPanelEdge, WithAlpha(g_colTextLight, 255u), sel);
            DWORD txtC = LerpColorARGB(g_colTextLight, g_colTextDark, sel);
            topC = (topC & 0x00FFFFFFu) | (static_cast<DWORD>((topC >> 24) * alpha) << 24);
            botC = (botC & 0x00FFFFFFu) | (static_cast<DWORD>((botC >> 24) * alpha) << 24);
            brdC = (brdC & 0x00FFFFFFu) | (static_cast<DWORD>((brdC >> 24) * alpha) << 24);
            txtC = (txtC & 0x00FFFFFFu) | (aByte << 24);

            m_renderer.DrawBeveledPanel(bx, by, bw, barH, 16.0f * u, 16.0f * u, topC, botC, brdC, g_colPanelSheen);
            float labelScale = ClampF(2.55f * u, 1.25f, 3.6f);
            m_renderer.DrawTextFitted(bx + 26.0f * u,
                                      by + (barH - m_renderer.EffectiveTextScale(labelScale) * 8.0f) * 0.5f,
                                      bw - 40.0f * u, labelScale, labelScale * 0.72f, txtC,
                                      HubTitleAt(i), TEXT_ALIGN_LEFT, sel < 0.5f);
        }

        // Indicador destacado VERDE / ROJO de estado del plugin AnyLink360.xex sobre la barra inferior
        float capW    = safeW * (is4x3 ? 0.56f : 0.62f);
        float capH    = 44.0f * u;

        const float badgeGap = 8.0f * u;
        const float plugW = safeW * (is4x3 ? 0.29f : 0.31f);
        float wlsW = safeW * (is4x3 ? 0.30f : 0.30f);
        float ethW = safeW - plugW - wlsW - 2.0f * badgeGap;
        if (ethW < safeW * 0.24f) {
            ethW = safeW * 0.24f;
            wlsW = safeW - plugW - ethW - 2.0f * badgeGap;
            if (wlsW < safeW * 0.20f) wlsW = safeW * 0.20f;
        }
        DWORD plugTop = m_attached ? D3DCOLOR_ARGB(aByte, 18, 120, 34)  : D3DCOLOR_ARGB(aByte, 168, 22, 22);
        DWORD plugBot = m_attached ? D3DCOLOR_ARGB(aByte, 9, 64, 18)    : D3DCOLOR_ARGB(aByte, 88, 10, 10);
        DWORD plugBrd = m_attached ? D3DCOLOR_ARGB(aByte, 85, 255, 95)  : D3DCOLOR_ARGB(aByte, 255, 75, 65);
        DWORD plugDot = m_attached ? D3DCOLOR_ARGB(aByte, 95, 255, 100) : D3DCOLOR_ARGB(aByte, 255, 60, 50);
        DWORD plugTxt = m_attached ? D3DCOLOR_ARGB(aByte, 220, 255, 210) : D3DCOLOR_ARGB(aByte, 255, 230, 215);
        const char* plugMsg = m_attached
            ? MText(MT_PLUGIN_ACTIVE)
            : PluginOffStatusText();
        m_renderer.DrawBeveledPanel(safeL, badgeY, plugW, badgeH, 8.0f * u, 8.0f * u,
                                    plugTop, plugBot, plugBrd, D3DCOLOR_ARGB(70, 255, 255, 255));
        m_renderer.DrawCircleSolid(safeL + 15.0f * u, badgeY + badgeH * 0.5f, 5.5f * u,
                                   plugDot, plugBot, 14);
        float badgeScale = ClampF(1.38f * u, 0.82f, 1.95f);
        m_renderer.DrawTextFitted(safeL + 28.0f * u, badgeY + (badgeH - m_renderer.EffectiveTextScale(badgeScale) * 8.0f) * 0.5f,
                               plugW - 34.0f * u, badgeScale, badgeScale * 0.60f, plugTxt, plugMsg);

        // Indicador del Xbox Wireless Adapter (045E:02FE / 04E6:02E6 -> 045E)
        if (alpha > 0.5f) {
            const float wlsX = safeL + plugW + badgeGap;
            char wlsBuf[192];
            BuildWirelessBadge(wlsBuf, sizeof(wlsBuf));
            DWORD wTop = D3DCOLOR_ARGB(aByte, 14, 48, 20);
            DWORD wBot = D3DCOLOR_ARGB(aByte, 7, 26, 11);
            DWORD wBrd = D3DCOLOR_ARGB(aByte, 62, 196, 68);
            DWORD wDot = D3DCOLOR_ARGB(aByte, 200, 220, 130);
            DWORD wTxt = D3DCOLOR_ARGB(aByte, 215, 245, 205);
            if (m_wirelessStatus.state == ANYLINK_WLS_READY) {
                wDot = D3DCOLOR_ARGB(aByte, 90, 250, 100);
                wBrd = D3DCOLOR_ARGB(aByte, 85, 255, 95);
            } else if (m_wirelessStatus.state == ANYLINK_WLS_FW_MISSING ||
                       m_wirelessStatus.state == ANYLINK_WLS_FW_ERROR) {
                wTop = D3DCOLOR_ARGB(aByte, 92, 30, 14);
                wBot = D3DCOLOR_ARGB(aByte, 46, 12, 7);
                wBrd = D3DCOLOR_ARGB(aByte, 255, 110, 75);
                wDot = D3DCOLOR_ARGB(aByte, 255, 80, 60);
                wTxt = D3DCOLOR_ARGB(aByte, 255, 225, 205);
            } else if (m_wirelessStatus.state == ANYLINK_WLS_DETECTED) {
                wDot = D3DCOLOR_ARGB(aByte, 240, 220, 120);
                wBrd = D3DCOLOR_ARGB(aByte, 190, 190, 70);
            }
            m_renderer.DrawBeveledPanel(wlsX, badgeY, wlsW, badgeH, 8.0f * u, 8.0f * u,
                                        wTop, wBot, wBrd, D3DCOLOR_ARGB(50, 255, 255, 255));
            m_renderer.DrawCircleSolid(wlsX + 15.0f * u, badgeY + badgeH * 0.5f, 5.5f * u,
                                       wDot, wBot, 14);
            m_renderer.DrawTextFitted(wlsX + 28.0f * u,
                                      badgeY + (badgeH - m_renderer.EffectiveTextScale(badgeScale) * 8.0f) * 0.5f,
                                      wlsW - 34.0f * u, badgeScale, badgeScale * 0.60f, wTxt, wlsBuf);

            // Indicador de USB Ethernet (Fase E2)
            const float ethX = wlsX + wlsW + badgeGap;
            char ethBuf[96];
            BuildUsbEnetBadge(ethBuf, sizeof(ethBuf));
            DWORD eTop = D3DCOLOR_ARGB(aByte, 10, 32, 46);
            DWORD eBot = D3DCOLOR_ARGB(aByte, 5, 16, 24);
            DWORD eBrd = D3DCOLOR_ARGB(aByte, 70, 150, 200);
            DWORD eDot = D3DCOLOR_ARGB(aByte, 140, 190, 220);
            DWORD eTxt = D3DCOLOR_ARGB(aByte, 205, 230, 245);
            if (m_usbEnetStatus.state == ANYLINK_ENET_CONNECTED) {
                eTop = D3DCOLOR_ARGB(aByte, 14, 48, 20);
                eBot = D3DCOLOR_ARGB(aByte, 7, 26, 11);
                eBrd = D3DCOLOR_ARGB(aByte, 85, 255, 95);
                eDot = D3DCOLOR_ARGB(aByte, 90, 250, 100);
                eTxt = D3DCOLOR_ARGB(aByte, 215, 245, 205);
            } else if (m_usbEnetStatus.state == ANYLINK_ENET_HOOK_CONFLICT ||
                       m_usbEnetStatus.state == ANYLINK_ENET_UNSUPPORTED) {
                eTop = D3DCOLOR_ARGB(aByte, 92, 30, 14);
                eBot = D3DCOLOR_ARGB(aByte, 46, 12, 7);
                eBrd = D3DCOLOR_ARGB(aByte, 255, 110, 75);
                eDot = D3DCOLOR_ARGB(aByte, 255, 80, 60);
                eTxt = D3DCOLOR_ARGB(aByte, 255, 225, 205);
            } else if (m_usbEnetStatus.state == ANYLINK_ENET_WAITING_ADAPTER ||
                       m_usbEnetStatus.state == ANYLINK_ENET_INITIALIZING ||
                       m_usbEnetStatus.state == ANYLINK_ENET_LINK_DOWN) {
                eDot = D3DCOLOR_ARGB(aByte, 240, 220, 120);
                eBrd = D3DCOLOR_ARGB(aByte, 190, 190, 70);
            }
            m_renderer.DrawBeveledPanel(ethX, badgeY, ethW, badgeH, 8.0f * u, 8.0f * u,
                                        eTop, eBot, eBrd, D3DCOLOR_ARGB(50, 255, 255, 255));
            m_renderer.DrawCircleSolid(ethX + 15.0f * u, badgeY + badgeH * 0.5f, 5.5f * u,
                                       eDot, eBot, 14);
            m_renderer.DrawTextFitted(ethX + 28.0f * u,
                                      badgeY + (badgeH - m_renderer.EffectiveTextScale(badgeScale) * 8.0f) * 0.5f,
                                      ethW - 34.0f * u, badgeScale, badgeScale * 0.55f, eTxt, ethBuf);
        }

        // Cápsula de estado inferior dentro del safe margin + prompts sin colisión
        m_renderer.DrawBeveledPanel(safeL, footerY, capW, capH, 12.0f * u, 12.0f * u,
                                    g_colPanelTop, g_colPanelBot,
                                    m_attached ? g_colPanelEdge : plugBrd, g_colPanelSheen);
        char capBuf[256];
        BuildHubCaption(capBuf, sizeof(capBuf));
        float capScale = ClampF(1.7f * u, 0.95f, 2.3f);
        m_renderer.DrawCircleSolid(safeL + 17.0f * u, footerY + capH * 0.5f, 6.0f * u,
                                   m_attached ? D3DCOLOR_ARGB(255, 70, 230, 70) : D3DCOLOR_ARGB(255, 235, 45, 35),
                                   m_attached ? D3DCOLOR_ARGB(255, 20, 100, 25) : D3DCOLOR_ARGB(255, 100, 15, 10), 14);
        m_renderer.DrawTextFitted(safeL + 34.0f * u, footerY + (capH - m_renderer.EffectiveTextScale(capScale) * 8.0f) * 0.5f,
                                     capW - 50.0f * u, capScale, capScale * 0.74f,
                                     m_attached ? WithAlpha(g_colTextLight, aByte) : D3DCOLOR_ARGB(aByte, 255, 200, 120),
                                     capBuf);

        float promptY = footerY + capH * 0.5f;
        float promptRight = safeL + safeW;
        DrawPromptRight(promptRight, promptY, 'B', D3DCOLOR_ARGB(255, 215, 52, 42), MText(MT_EXIT), u);
        DrawPromptRight(promptRight, promptY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_SELECT), u);
    }

    void RenderSubmenuLayer(float alpha) {
        AppScreen activeSub = (m_screen != SCREEN_HUB) ? m_screen : m_lastSubScreen;
        // El dibujo del mando solo ocupa memoria mientras se ve.
        if (alpha <= 0.02f || (activeSub != SCREEN_TESTER && activeSub != SCREEN_REMAP &&
                               activeSub != SCREEN_LAYOUTS && activeSub != SCREEN_PADWIZ &&
                               activeSub != SCREEN_PROFILES && activeSub != SCREEN_BTWIZ)) {
            m_padView.Release(m_renderer);
        }
        if (alpha <= 0.02f) return;
        DWORD aByte = static_cast<DWORD>(alpha * 255.0f);

        if (m_renderer.Compact()) {
            if (alpha > 0.5f) RenderCompactSubmenu(activeSub, alpha);
            return;
        }

        const float W = static_cast<float>(m_renderer.GetWidth());
        const float H = static_cast<float>(m_renderer.GetHeight());
        const float safeL = m_renderer.GetSafeMarginX();
        const float safeT = m_renderer.GetSafeMarginY();
        const float safeW = W - 2.0f * safeL;
        const float safeH = H - 2.0f * safeT;
        const float u     = m_renderer.GetUiScale();
        const bool  is4x3 = m_renderer.Is4x3();

        // Dos columnas: izquierda 33% y derecha 64.5%. En 4:3 y SD manda RenderCompactSubmenu.
        const bool fullWidthSub = (activeSub == SCREEN_INSTALLER || activeSub == SCREEN_TESTER || activeSub == SCREEN_PADWIZ ||
                                   activeSub == SCREEN_PROFILES || activeSub == SCREEN_BTWIZ || activeSub == SCREEN_WIWIZ ||
                                   activeSub == SCREEN_BACKUP || activeSub == SCREEN_CLOUD ||
                                   activeSub == SCREEN_DEVICES || activeSub == SCREEN_PLUGINS);
        float leftFrac = is4x3 ? 0.28f : 0.33f;
        float gapW     = safeW * 0.025f;
        float leftColW = safeW * leftFrac;
        float rightColW = safeW - leftColW - gapW;
        float leftCenterX = safeL + leftColW * 0.5f;

        float contentH = safeH - 54.0f * u;
        float px = (fullWidthSub ? safeL : (safeL + leftColW + gapW)) + (1.0f - alpha) * (95.0f * u);
        float py = safeT;
        float pw = fullWidthSub ? safeW : rightColW;
        float ph = contentH;

        if (!fullWidthSub) {
        // Icono 3D animado centrado exactamente en la columna izquierda
        m_renderer.SetPerspective3D(0.75f, m_renderer.GetAspect(), 0.1f, 30.0f, 0.0f, 0.0f, -6.5f, 0.0f, 0.0f, 0.0f);
        m_renderer.SetBlendAdditive();
        float lx = ScreenXToWorldX(leftCenterX, 0.75f, 6.5f);
        float ly = 0.55f;
        float iconScale = is4x3 ? 0.74f : 0.96f;
        m_renderer.DrawOrbitalRing3D(lx, ly, 0.0f, 1.30f * iconScale, 0.07f, 0.7f, m_timeSec * 0.85f, 0.1f,
                                     WithAlpha(g_colLimeTop, static_cast<DWORD>(alpha * 190.0f)),
                                     WithAlpha(g_colPanelEdge, 0u));
        m_renderer.DrawOrbitalRing3D(lx, ly, 0.0f, 1.00f * iconScale, 0.055f, -0.6f, -m_timeSec * 1.15f, -0.3f,
                                     WithAlpha(g_colPanelEdge, static_cast<DWORD>(alpha * 165.0f)),
                                     WithAlpha(g_colBgBot, 0u));

        if (activeSub == SCREEN_BLUETOOTH) {
            m_renderer.DrawBluetoothIcon3D(lx, ly, 0.0f, 0.70f * iconScale, m_timeSec * 0.9f, fmodf(m_timeSec * 0.8f, 1.0f),
                                           m_status.isScanning != 0);
        } else if (activeSub == SCREEN_AUDIO || activeSub == SCREEN_USB_AUDIO) {
            m_renderer.DrawAudioVisualizerIcon3D(lx, ly, 0.0f, 0.72f * iconScale, m_timeSec * 0.8f, m_vuLeftSmooth, m_vuRightSmooth);
        } else if (activeSub == SCREEN_CONTROLS || activeSub == SCREEN_REMAP || activeSub == SCREEN_TESTER || activeSub == SCREEN_KBM || activeSub == SCREEN_ANALOG || activeSub == SCREEN_LAYOUTS || activeSub == SCREEN_EXCEPTIONS || activeSub == SCREEN_PERIPH || activeSub == SCREEN_PADS || activeSub == SCREEN_PADWIZ || activeSub == SCREEN_PROFILES) {
            m_renderer.DrawXboxCenterX3D(lx, ly, 0.0f, 0.72f * iconScale, m_timeSec * 0.75f,
                                         WithAlpha(g_colTextLight, static_cast<DWORD>(alpha * 235.0f)));
        } else if (activeSub == SCREEN_DIAG || activeSub == SCREEN_DEVREPORT) {
            m_renderer.DrawDiagCubeIcon3D(lx, ly, 0.0f, 0.65f * iconScale, m_timeSec * 0.55f, m_timeSec * 0.85f);
        } else {
            m_renderer.DrawSettingsGearIcon3D(lx, ly, 0.0f, 0.72f * iconScale, m_timeSec * 0.7f, sinf(m_timeSec * 0.6f) * 0.45f);
        }

        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAlpha();

        // Cápsula inferior izquierda en la columna izquierda con indicador VERDE/ROJO del plugin
        float capY = py + ph - 122.0f * u;
        float capH = 122.0f * u;
        DWORD capEdge = m_attached ? D3DCOLOR_ARGB(235, 75, 225, 85) : D3DCOLOR_ARGB(245, 255, 70, 60);
        DWORD capTopC = m_attached ? g_colPanelTop : D3DCOLOR_ARGB(225, 90, 14, 14);
        DWORD capBotC = m_attached ? g_colPanelBot : D3DCOLOR_ARGB(235, 45, 6, 6);
        m_renderer.DrawBeveledPanel(safeL, capY, leftColW, capH, 14.0f * u, 14.0f * u,
                                    capTopC, capBotC, capEdge, g_colPanelSheen);
        char line1[128], line2[128], line3[128];
        if (!m_attached) {
            _snprintf(line1, 127, "%s", PluginOffStatusText());
            _snprintf(line2, 127, "%s", PluginOffHintText());
            _snprintf(line3, 127, "%s", m_diagDetail);
        } else {
            _snprintf(line1, 127, "PLUGIN: %s", MText(MT_ACTIVE));
            _snprintf(line2, 127, "%s: %s",
                      m_advancedMode ? "DONGLE" : "BLUETOOTH",
                      BtAdapterVisible(m_status) ? BtAdapterStatusLabel(m_status) : MText(MT_OFF));
            _snprintf(line3, 127, "%s | VOL %u%%",
                      m_advancedMode ? ((m_localProfileMode == 1) ? "HFP+MIC" : "A2DP")
                                     : ((m_localProfileMode == 1) ? "CHAT" : "A2DP"),
                      static_cast<unsigned>(m_localVolPercent));
        }
        line1[127] = line2[127] = line3[127] = '\0';
        m_renderer.DrawCircleSolid(safeL + 16.0f * u, capY + 24.0f * u, 5.5f * u,
                                   m_attached ? D3DCOLOR_ARGB(255, 80, 245, 90) : D3DCOLOR_ARGB(255, 255, 60, 50),
                                   capBotC, 12);
        float capTextScale = ClampF(1.55f * u, 0.85f, 2.1f);
        float capMaxW = leftColW - 38.0f * u;
        m_renderer.DrawTextFitted(safeL + 28.0f * u, capY + 18.0f * u, capMaxW, capTextScale, capTextScale * 0.72f,
                               m_attached ? D3DCOLOR_ARGB(255, 130, 255, 120) : D3DCOLOR_ARGB(255, 255, 140, 120), line1);
        m_renderer.DrawTextTruncated(safeL + 12.0f * u, capY + 48.0f * u, leftColW - 24.0f * u, capTextScale * 0.92f, g_colTextLight, line2);
        m_renderer.DrawTextTruncated(safeL + 12.0f * u, capY + 78.0f * u, leftColW - 24.0f * u, capTextScale * 0.92f, g_colTextDim, line3);
        } else {
            m_renderer.SetOrtho2D();
            m_renderer.SetBlendAlpha();
        }

        // Panel derecho estilo SETTINGS Xbox Clásica
        m_renderer.DrawBeveledPanel(px, py, pw, ph, 22.0f * u, 22.0f * u,
                                    g_colPanelTop, g_colPanelBot, g_colPanelEdge, g_colPanelSheen);

        const char* title = SubTitle(activeSub);
        float hdrScale = ClampF(2.75f * u, 1.45f, 3.8f);
        float hdrY = py + 18.0f * u;
        float divY = py + 54.0f * u;
        m_renderer.DrawTextFitted(px + 28.0f * u, hdrY, pw - 90.0f * u,
                               hdrScale, ClampF(1.35f * u, 0.90f, 1.80f),
                               g_colLimeTop, title, TEXT_ALIGN_LEFT);
        m_renderer.DrawLine2D(px + 20.0f * u, divY, px + pw - 85.0f * u, divY, g_colPanelEdge, g_colPanelEdge);
        m_renderer.DrawLine2D(px + pw - 85.0f * u, divY, px + pw - 52.0f * u, divY - 14.0f * u, g_colPanelEdge, g_colPanelEdge);
        m_renderer.DrawLine2D(px + pw - 52.0f * u, divY - 14.0f * u, px + pw - 18.0f * u, divY - 14.0f * u, g_colPanelEdge, g_colPanelEdge);

        const CompactBox box = { px + 20.0f * u, py + 62.0f * u, pw - 40.0f * u, ph - 74.0f * u };
        RenderSubContent(activeSub, px, py, pw, ph, box, aByte);
        RenderSubFooter(activeSub, safeL, safeW, safeT + safeH - 18.0f * u);
    }

    void RenderCompactSubmenu(AppScreen activeSub, float alpha) {
        const PadSkin skin = PadColors();
        const float u = m_renderer.GetUiScale(), x = m_renderer.GetSafeMarginX();
        const float w = m_renderer.GetWidth() - 2.0f * x, bottom = m_renderer.GetHeight() - m_renderer.GetSafeMarginY();
        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAlpha();
        m_promptCount = 0;
        m_promptsKept = true;
        RenderSubFooter(activeSub, x, w, 0.0f);
        m_promptsKept = false;
        const float footH = CompactFlow::Prompts(m_renderer, m_prompts, m_promptCount, x, bottom, w, true);
        const CompactBox box = CompactFlow::Page(m_renderer, skin, SubTitle(activeSub),
                                                 m_attached ? D3DCOLOR_ARGB(255, 80, 245, 90) : D3DCOLOR_ARGB(255, 255, 60, 50),
                                                 (1.0f - alpha) * 150.0f * u, footH);
        CompactFlow& flow = CompactFlow::Get();
        flow.Begin(static_cast<int>(activeSub), box);
        RenderSubContent(activeSub, box.x, box.y, box.w, box.h, box, 255u);
        if (flow.On()) flow.Draw(m_renderer, skin, m_timeSec);
    }

    const char* SubTitle(AppScreen activeSub) const {
        const char* title = MText(MT_HUB_BT);
        if (activeSub == SCREEN_AUDIO)          title = MText(MT_HUB_AUDIO_BT);
        else if (activeSub == SCREEN_USB_AUDIO) title = MText(MT_HUB_AUDIO_USB);
        else if (activeSub == SCREEN_CONTROLS)  title = MText(MT_HUB_CONTROLS);
        else if (activeSub == SCREEN_REMAP)     title = MText(MT_REMAP_TITLE);
        else if (activeSub == SCREEN_TESTER)    title = MText(MT_TESTER_TITLE);
        else if (activeSub == SCREEN_KBM)       title = MText(MT_KBM_TITLE);
        else if (activeSub == SCREEN_MOUSEHOOK) title = MText(MT_KBM_MOUSEHOOK);
        else if (activeSub == SCREEN_ANALOG)    title = MText(MT_ANALOG_TITLE);
        else if (activeSub == SCREEN_LAYOUTS)   title = MText(MT_LAYOUTS_TITLE);
        else if (activeSub == SCREEN_EXCEPTIONS) title = MText(MT_EXC_TITLE);
        else if (activeSub == SCREEN_DIAG)      title = MText(MT_HUB_DIAG);
        else if (activeSub == SCREEN_CONFIG)    title = MText(MT_HUB_CONFIG);
        else if (activeSub == SCREEN_DEVREPORT) title = MText(MT_DEVREP_TITLE);
        else if (activeSub == SCREEN_PERIPH)    title = MText(MT_PERIPH_TITLE);
        else if (activeSub == SCREEN_PADS)      title = MText(MT_PADS_TITLE);
        else if (activeSub == SCREEN_PADWIZ)    title = MText(MT_PADWIZ_TITLE);
        else if (activeSub == SCREEN_PROFILES)  title = MText(MT_PROF_TITLE);
        else if (activeSub == SCREEN_BTWIZ)     title = MText(MT_HUB_WIZ_BT);
        else if (activeSub == SCREEN_WIWIZ)     title = MText(MT_HUB_WIZ_WIFI);
        else if (activeSub == SCREEN_BACKUP)    title = MText(MT_BK_TITLE);
        else if (activeSub == SCREEN_CLOUD)     title = MText(MT_CLOUD_MODE_LABEL);
        else if (activeSub == SCREEN_DEVICES)   title = MText(MT_DV_TITLE);
        else if (activeSub == SCREEN_PLUGINS)   title = MText(MT_PL_TITLE);
        else if (activeSub == SCREEN_ADVSET)    title = MText(MT_CFG_ADV_HDR);
        else if (activeSub == SCREEN_REPORT)    title = MText(MT_REPORT_TITLE);
        else if (activeSub == SCREEN_WIFI)      title = MText(m_wifiPage == WIFI_PAGE_SAVED ? MT_WIFI_SAVED_NETS : MT_WIFI_TITLE);
        else if (activeSub == SCREEN_UPDATE)    title = MText(MT_UPDATE_TITLE);
        else if (activeSub == SCREEN_FIRMWARE)  title = "FIRMWARE";
        else if (activeSub == SCREEN_SPEEDTEST) title = MText(MT_SPEEDTEST);
        else if (activeSub == SCREEN_INSTALLER) title = MText(MT_INST_TITLE);
        return title;
    }

    // box: hueco de las pantallas que se dibujan solas.
    void RenderSubContent(AppScreen activeSub, float px, float py, float pw, float ph, const CompactBox& box, DWORD aByte) {
        const float u = m_renderer.GetUiScale();
        if (!m_attached && activeSub != SCREEN_TESTER &&
            activeSub != SCREEN_ADVSET && activeSub != SCREEN_REPORT &&
            activeSub != SCREEN_CONFIG && activeSub != SCREEN_UPDATE &&
            activeSub != SCREEN_FIRMWARE && activeSub != SCREEN_SPEEDTEST &&
            activeSub != SCREEN_INSTALLER && activeSub != SCREEN_BTWIZ && activeSub != SCREEN_WIWIZ &&
            activeSub != SCREEN_BACKUP) {
            float msgScale = ClampF(1.75f * u, 0.95f, 2.3f);
            float msgMaxW = pw - 56.0f * u;
            m_ui.DrawBeveledPanel(px + 24.0f * u, py + 95.0f * u, pw - 48.0f * u, 128.0f * u,
                                        10.0f * u, 10.0f * u, D3DCOLOR_ARGB(230, 145, 20, 20), D3DCOLOR_ARGB(240, 72, 8, 8),
                                        D3DCOLOR_ARGB(255, 255, 75, 65), D3DCOLOR_ARGB(50, 255, 180, 180));
            m_ui.DrawTextFitted(px + 40.0f * u, py + 112.0f * u, msgMaxW - 32.0f * u, msgScale, msgScale * 0.72f,
                                   D3DCOLOR_ARGB(aByte, 255, 225, 180),
                                   PluginOffStatusText());
            m_ui.DrawTextFitted(px + 40.0f * u, py + 148.0f * u, msgMaxW - 32.0f * u, msgScale * 0.88f, msgScale * 0.65f,
                                   g_colTextLight, PluginOffHintText());
            m_ui.DrawTextFitted(px + 40.0f * u, py + 182.0f * u, msgMaxW - 32.0f * u, msgScale * 0.85f, msgScale * 0.65f,
                                   D3DCOLOR_ARGB(255, 255, 200, 160), MText(MT_PLUGIN_RETRY_HINT));
        } else if (activeSub == SCREEN_BLUETOOTH) {
            RenderSubBluetooth(px, py, pw, ph);
        } else if (activeSub == SCREEN_AUDIO) {
            RenderSubAudio(px, py, pw, ph);
        } else if (activeSub == SCREEN_USB_AUDIO) {
            RenderSubUsbAudio(px, py, pw, ph);
        } else if (activeSub == SCREEN_CONTROLS) {
            RenderSubControls(px, py, pw, ph);
        } else if (activeSub == SCREEN_REMAP) {
            RenderSubRemap(px, py, pw, ph);
        } else if (activeSub == SCREEN_TESTER) {
            RenderSubTester(px, py, pw, ph);
        } else if (activeSub == SCREEN_KBM) {
            RenderSubKbm(px, py, pw, ph);
        } else if (activeSub == SCREEN_MOUSEHOOK) {
            RenderSubMousehook(px, py, pw, ph);
        } else if (activeSub == SCREEN_ANALOG) {
            RenderSubAnalog(px, py, pw, ph);
        } else if (activeSub == SCREEN_LAYOUTS) {
            RenderSubLayouts(px, py, pw, ph);
        } else if (activeSub == SCREEN_EXCEPTIONS) {
            RenderSubExceptions(px, py, pw, ph);
        } else if (activeSub == SCREEN_DIAG) {
            RenderSubDiag(px, py, pw, ph);
        } else if (activeSub == SCREEN_DEVREPORT) {
            RenderSubDeviceReport(px, py, pw, ph);
        } else if (activeSub == SCREEN_PERIPH) {
            RenderSubPeriph(px, py, pw, ph);
        } else if (activeSub == SCREEN_PADS) {
            RenderSubPads(px, py, pw, ph);
        } else if (activeSub == SCREEN_PADWIZ) {
            m_padWizard.Draw(m_renderer, m_padView, PadColors(), m_bridge, box.x, box.y, box.w, box.h, m_timeSec);
        } else if (activeSub == SCREEN_PROFILES) {
            m_profiles.Draw(m_renderer, m_padView, PadColors(), m_profileBridge, box.x, box.y, box.w, box.h, m_timeSec);
        } else if (activeSub == SCREEN_BTWIZ) {
            m_btWiz.Draw(m_renderer, m_padView, PadColors(), m_btHost, box.x, box.y, box.w, box.h, m_timeSec);
        } else if (activeSub == SCREEN_WIWIZ) {
            m_wiWiz.Draw(m_renderer, PadColors(), m_wiHost, box.x, box.y, box.w, box.h);
        } else if (activeSub == SCREEN_BACKUP) {
            m_backup.Draw(m_renderer, PadColors(), box.x, box.y, box.w, box.h);
        } else if (activeSub == SCREEN_CLOUD) {
            m_cloudScreen.Draw(m_renderer, PadColors(), box.x, box.y, box.w, box.h);
        } else if (activeSub == SCREEN_DEVICES) {
            m_devices.Draw(m_renderer, PadColors(), box.x, box.y, box.w, box.h);
        } else if (activeSub == SCREEN_PLUGINS) {
            m_plugins.Draw(m_renderer, PadColors(), box.x, box.y, box.w, box.h);
        } else if (activeSub == SCREEN_ADVSET) {
            RenderSubAdvSettings(px, py, pw, ph);
        } else if (activeSub == SCREEN_REPORT) {
            RenderSubReport(px, py, pw, ph);
        } else if (activeSub == SCREEN_WIFI) {
            RenderSubWifi(px, py, pw, ph);
        } else if (activeSub == SCREEN_UPDATE) {
            RenderSubUpdate(px, py, pw, ph);
        } else if (activeSub == SCREEN_FIRMWARE) {
            RenderSubFirmware(px, py, pw, ph);
        } else if (activeSub == SCREEN_SPEEDTEST) {
            RenderSubSpeedTest(px, py, pw, ph);
        } else if (activeSub == SCREEN_INSTALLER) {
            RenderSubInstaller(px, py, pw, ph);
        } else {
            RenderSubConfig(px, py, pw, ph);
        }
    }

    void RenderSubFooter(AppScreen activeSub, float safeL, float safeW, float footerY) {
        const float u = m_renderer.GetUiScale();
        // Botones contextuales, alineados a la derecha
        const bool padWizRun = (activeSub == SCREEN_PADWIZ && m_padWizard.Running()) ||
                               (activeSub == SCREEN_PROFILES && m_profiles.Testing()) ||
                               (activeSub == SCREEN_BTWIZ && m_btWiz.Testing());
        const bool linkWiz = activeSub == SCREEN_BTWIZ || activeSub == SCREEN_WIWIZ || activeSub == SCREEN_BACKUP ||
                             activeSub == SCREEN_CLOUD || activeSub == SCREEN_DEVICES || activeSub == SCREEN_PLUGINS;
        if (activeSub != SCREEN_TESTER && !padWizRun &&
            !(activeSub == SCREEN_UPDATE && AnyLinkUpdate_IsBusy()) &&
            !(activeSub == SCREEN_FIRMWARE && AnyLinkFirmware_IsBusy()) &&
            !(activeSub == SCREEN_INSTALLER && AnyLinkInstaller_IsBusy())) {
            const char* backLabel = MText(MT_PROMPT_BACK);
            if (linkWiz) backLabel = MText(WizardPrompt(activeSub, 'B'));
            if (activeSub == SCREEN_SPEEDTEST && AnyLinkSpeedTest_IsBusy())
                backLabel = MText(MT_CANCEL);
            else if (activeSub == SCREEN_INSTALLER && m_instStep == 0 && m_instFromFirstRun)
                backLabel = MText(MT_INST_SKIP);
            else if (activeSub == SCREEN_INSTALLER && m_instStep == 4)
                backLabel = MText(MT_INST_OPEN_MGR);
            if (m_promptsKept) KeepPrompt('B', D3DCOLOR_ARGB(255, 215, 52, 42), backLabel);
            else m_renderer.DrawButtonPrompt(safeL + 16.0f * u, footerY, 'B', D3DCOLOR_ARGB(255, 215, 52, 42), backLabel, u);
        }
        float promptRight = safeL + safeW;
        if (linkWiz) {
            if (!padWizRun) {
                static const char kBtn[3] = { 'A', 'X', 'Y' };
                const D3DCOLOR col[3] = { D3DCOLOR_ARGB(255, 85, 210, 48), D3DCOLOR_ARGB(255, 45, 130, 230),
                                          D3DCOLOR_ARGB(255, 225, 190, 38) };
                for (int i = 0; i < 3; ++i) {
                    const ManagerText t = WizardPrompt(activeSub, kBtn[i]);
                    if (t == MT_COUNT) continue;
                    DrawPromptRight(promptRight, footerY, kBtn[i], col[i], MText(t), u);
                    promptRight -= 10.0f * u;       // el circulo sobresale por la izquierda
                }
            }
        } else if (activeSub == SCREEN_BLUETOOTH && m_attached) {
            const AnyLinkIpcDevice* at = BtDeviceAtCursor();
            if (!at || (BtLinkOf(*at) & (BT_LINK_CONNECTED | BT_LINK_CONNECTING)) == 0u) {
                DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CONNECT), u);
            }
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_DISCONNECT), u);
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_PROMPT_FORGET), u);
        } else if (activeSub == SCREEN_DIAG && m_attached) {
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_DIAG_REFRESH), u);
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_DEVREP_TITLE), u);
        } else if (activeSub == SCREEN_DEVREPORT && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_DEVREP_GENERATE), u);
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_MH_REFRESH), u);
        } else if (activeSub == SCREEN_CONTROLS && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_DISC_PADS), u);
            if (m_advancedMode) {
                DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_PROMPT_FORGET), u);
            }
        } else if (activeSub == SCREEN_REMAP && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CAPTURE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_RESET), u);
        } else if (activeSub == SCREEN_KBM && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_RESET), u);
        } else if (activeSub == SCREEN_MOUSEHOOK && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_MH_REFRESH), u);
        } else if (activeSub == SCREEN_PERIPH && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_PROMPT_RESET), u);
        } else if (activeSub == SCREEN_PADS && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
        } else if (activeSub == SCREEN_PROFILES && m_attached) {
            static const char kBtn[3] = { 'A', 'X', 'Y' };
            static const D3DCOLOR kCol[3] = { D3DCOLOR_ARGB(255, 85, 210, 48), D3DCOLOR_ARGB(255, 45, 130, 230), D3DCOLOR_ARGB(255, 225, 190, 38) };
            for (int i = 0; i < 3; ++i) {
                const ManagerText t = m_profiles.Prompt(kBtn[i]);
                if (t != MT_COUNT) DrawPromptRight(promptRight, footerY, kBtn[i], kCol[i], MText(t), u);
            }
        } else if (activeSub == SCREEN_WIFI && m_attached) {
            if (m_ipc.HasWifi()) {
                DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_SELECT), u);
                if (m_wifiPage == WIFI_PAGE_MAIN && WifiCanScan()) {
                    DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_REFRESH), u);
                }
            }
        } else if (activeSub == SCREEN_LAYOUTS) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_CHANGE), u);
        } else if (activeSub == SCREEN_EXCEPTIONS && m_attached) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_EXC_TOGGLE), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230), MText(MT_REMOVE), u);
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38), MText(MT_REFRESH), u);
        } else if (activeSub == SCREEN_UPDATE) {
            if (!AnyLinkUpdate_IsBusy()) {
                AnyLinkUpdateSnapshot us;
                AnyLinkUpdate_GetSnapshot(us);
                DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48),
                                MText(us.state == ANYLINK_UPDATE_CONFIRM || m_updHack >= 0 ? MT_SET_ACCEPT
                                      : us.state == ANYLINK_UPDATE_DONE_REBOOT && m_updCursor == 0 ? MT_INST_REBOOT
                                      : m_updCursor == 0 ? MT_CHECK : MT_PROMPT_SELECT), u);
            }
        } else if (activeSub == SCREEN_FIRMWARE) {
            if (!AnyLinkFirmware_IsBusy()) {
                DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230),
                                MText(MT_VERIFY_PLUGIN), u);
                DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48),
                                MText(MT_INSTALL_PACK), u);
            }
        } else if (activeSub == SCREEN_SPEEDTEST) {
            if (!AnyLinkSpeedTest_IsBusy()) {
                AnyLinkSpeedTestSnapshot sp;
                AnyLinkSpeedTest_GetSnapshot(sp);
                const bool retry = (sp.state == ANYLINK_SPEED_DONE ||
                                    sp.state == ANYLINK_SPEED_ERROR ||
                                    sp.state == ANYLINK_SPEED_CANCELLED);
                DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48),
                                retry ? MText(MT_RETRY)
                                      : MText(MT_START), u);
            }
        } else if (activeSub == SCREEN_INSTALLER) {
            if (!AnyLinkInstaller_IsBusy()) {
                if (m_instStep == 4) {
                    AnyLinkInstallerSnapshot st;
                    AnyLinkInstaller_GetSnapshot(st);
                    DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48),
                                    st.state == ANYLINK_INSTALL_DONE_REBOOT
                                        ? MText(MT_INST_REBOOT)
                                        : MText(MT_INST_RETRY), u);
                } else {
                    DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48),
                                    MText(MT_PROMPT_SELECT), u);
                    if (m_instStep == 3 && m_instOpts.removeSlots != 0u) {
                        DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230),
                                        MText(MT_INST_RM_CONFLICTS), u);
                    }
                }
            }
        } else if (!m_attached && activeSub != SCREEN_CONFIG && activeSub != SCREEN_TESTER &&
                   activeSub != SCREEN_ADVSET && activeSub != SCREEN_REPORT) {
            DrawPromptRight(promptRight, footerY, 'Y', D3DCOLOR_ARGB(255, 225, 190, 38),
                            MText(MT_INST_MENU_ITEM), u);
            DrawPromptRight(promptRight, footerY, 'X', D3DCOLOR_ARGB(255, 45, 130, 230),
                            MText(MT_REPAIR), u);
        } else if (activeSub != SCREEN_TESTER && !padWizRun && (m_attached || activeSub == SCREEN_ADVSET ||
                                                  activeSub == SCREEN_REPORT)) {
            DrawPromptRight(promptRight, footerY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_PROMPT_SELECT), u);
        }
    }

    float RowLerp(int row) const { return row < CFG_ITEM_COUNT ? m_rowLerp[row] : 0.0f; }

    // Fila con reparto dinamico: el badge derecho se mide y el texto izquierdo
    // recibe el resto. Usa DrawTextFit para reducir escala antes que recortar.
    void DrawMenuRow(float x, float y, float width, float height, const char* leftText, const char* rightBadge, bool selected, float animT = 1.0f) {
        if (m_ui.Flow()) {
            CompactFlow::Get().Row(leftText, rightBadge, selected);
            return;
        }
        const float u = m_renderer.GetUiScale();
        const float e = ClampF(animT, 0.0f, 1.0f);
        if (selected) {
            const float inset = (1.0f - e) * 10.0f * u;
            // Pulso muy sutil del borde para que la seleccion se sienta viva.
            const DWORD pulseA = static_cast<DWORD>(ClampF(222.0f + 28.0f * sinf(m_timeSec * 3.2f), 200.0f, 255.0f));
            m_renderer.DrawBeveledPanel(x + inset, y, width - inset, height, 8.0f * u, 8.0f * u, g_colLimeTop, g_colLimeBot,
                                        D3DCOLOR_ARGB(pulseA, 235, 255, 165), D3DCOLOR_ARGB(80, 255, 255, 220));
        } else {
            // Borde y contraste definidos tambien en filas no seleccionadas.
            m_renderer.DrawBeveledPanel(x, y, width, height, 6.0f * u, 6.0f * u,
                                        D3DCOLOR_ARGB(118, 6, 27, 10), D3DCOLOR_ARGB(148, 3, 16, 6),
                                        WithAlpha(g_colPanelEdge, 100u), WithAlpha(g_colPanelSheen, 36u));
        }

        const float pad = (14.0f * u < 8.0f) ? 8.0f : (14.0f * u);
        const float gapPx = (18.0f * u < 16.0f) ? 16.0f : (18.0f * u);
        const float usableW = width - 2.0f * pad;

        const float leftScale  = ClampF(1.75f * u, 0.92f, 2.4f);
        const float rightScale = ClampF(1.60f * u, 0.88f, 2.2f);

        // Medir el badge derecho y reservar solo lo que necesita (max 52%).
        float rightMaxW = 0.0f;
        if (rightBadge && rightBadge[0] != '\0') {
            rightMaxW = m_renderer.MeasureTextWidth(rightBadge, rightScale);
            const float capRight = usableW * 0.52f;
            if (rightMaxW > capRight) rightMaxW = capRight;
        }
        float leftMaxW = usableW - rightMaxW - ((rightMaxW > 0.0f) ? gapPx : 0.0f);
        if (leftMaxW < usableW * 0.30f) leftMaxW = usableW * 0.30f;

        const D3DCOLOR tc = selected ? g_colTextDark : g_colTextLight;
        const D3DCOLOR rc = selected ? g_colTextDark : g_colLimeTop;
        const float textOff = (1.0f - e) * 4.0f * u;

        m_renderer.DrawTextFitted(
            x + pad + textOff,
            y + (height - m_renderer.EffectiveTextScale(leftScale) * 8.0f) * 0.5f,
            leftMaxW, leftScale, leftScale * 0.72f, tc, leftText, TEXT_ALIGN_LEFT, !selected
        );
        if (rightBadge && rightBadge[0] != '\0') {
            m_renderer.DrawTextFitted(
                x + width - pad,
                y + (height - m_renderer.EffectiveTextScale(rightScale) * 8.0f) * 0.5f,
                rightMaxW, rightScale, rightScale * 0.80f, rc, rightBadge, TEXT_ALIGN_RIGHT, !selected
            );
        }

        if (selected) {
            // Indicador izquierdo que crece con la animacion.
            const float indH = height * 0.62f * e;
            m_renderer.DrawRectSolid(x + 3.0f * u, y + (height - indH) * 0.5f, 3.0f * u, indH,
                                     D3DCOLOR_ARGB(200, 20, 70, 12));
        } else {
            const DWORD sepCol = WithAlpha(g_colPanelEdge, 80u);
            m_renderer.DrawLine2D(x + 8.0f * u, y + height, x + width - 46.0f * u, y + height, sepCol, sepCol);
            m_renderer.DrawLine2D(x + width - 46.0f * u, y + height, x + width - 30.0f * u, y + height - 6.0f * u, sepCol, sepCol);
        }
    }

    void RenderSubBluetooth(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        char infoLine[192];
        _snprintf(infoLine, sizeof(infoLine) - 1, MText(MT_ADAPTER_FORMAT),
                  m_status.adapterMac[0] ? m_status.adapterMac : "N/A",
                  m_status.hciVersionStr[0] ? m_status.hciVersionStr : "-",
                  static_cast<unsigned>(m_status.vendorId),
                  static_cast<unsigned>(m_status.productId));
        infoLine[sizeof(infoLine) - 1] = '\0';
        float infoScale = ClampF(1.45f * u, 0.85f, 2.0f);
        m_ui.DrawTextTruncated(px + 22.0f * u, py + 62.0f * u, pw - 44.0f * u, infoScale, g_colTextDim, infoLine);

        // Estado claro de adaptador/firmware (Fase 0): FIRMWARE MISSING/FAILED,
        // NO ADAPTER, INIT: motivo o READY.
        char diagLine[400];
        const BtAicFwState aicFw = BtAicFirmware(m_status);
        if (aicFw != BT_AIC_FW_NONE) {
            ManagerBt_FormatAicFirmware(MText(aicFw == BT_AIC_FW_MISSING ? MT_BT_FW_AIC_MISSING :
                                              aicFw == BT_AIC_FW_CORRUPT ? MT_BT_FW_AIC_CORRUPT
                                                                         : MT_BT_FW_AIC_FAILED),
                                        m_status.btDiagFirmwareFile, diagLine, sizeof(diagLine));
        } else if (BtAdapterFirmwareMissing(m_status)) {
            ManagerBt_FormatFirmwareMissing(MText(MT_BT_FW_MISSING), m_status.btDiagFirmwareFile,
                                            diagLine, sizeof(diagLine));
            const size_t used = strlen(diagLine);
            _snprintf(diagLine + used, sizeof(diagLine) - used - 1u, " | %s", MText(MT_BTR_COPY));
        } else if (m_status.btDiagValid && m_status.btDiagStatusText[0] != '\0') {
            UiPluginText(m_status.btDiagStatusText, diagLine, sizeof(diagLine));
            if (m_status.btDiagMatchedBy == 3u) {
                const size_t u1 = strlen(diagLine);
                if (u1 + 13 < sizeof(diagLine)) {
                    _snprintf(diagLine + u1, sizeof(diagLine) - u1 - 1, " [dongle.ini]");
                }
            } else if (m_status.btDiagMatchedBy == 2u) {
                const size_t u1 = strlen(diagLine);
                if (u1 + 12 < sizeof(diagLine)) {
                    _snprintf(diagLine + u1, sizeof(diagLine) - u1 - 1, " [allowlist]");
                }
            }
            if (m_status.btDiagReasonText[0] != '\0' && !m_status.hciReady) {
                const size_t used = strlen(diagLine);
                if (used + 3 < sizeof(diagLine)) {
                    char reason[256];
                    _snprintf(diagLine + used, sizeof(diagLine) - used - 1, " | %s",
                              UiPluginText(m_status.btDiagReasonText, reason, sizeof(reason)));
                }
            }
        } else {
            diagLine[0] = '\0';
        }
        diagLine[sizeof(diagLine) - 1] = '\0';
        if (diagLine[0] != '\0') {
            const DWORD diagCol = BtAdapterStatusIsError(m_status)
                ? D3DCOLOR_ARGB(255, 255, 120, 100)
                : (m_status.hciReady ? D3DCOLOR_ARGB(255, 140, 240, 130) : D3DCOLOR_ARGB(255, 240, 220, 130));
            float diagScale = ClampF(1.2f * u, 0.72f, 1.7f);
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 79.0f * u, pw - 44.0f * u, diagScale, diagCol, diagLine);
        }

        // Wi-Fi del mismo adaptador: una linea mas, solo si hay algo que contar.
        float extra = 0.0f;
        const unsigned int wifi = m_ipc.WifiState();
        if (wifi >= WIFI_UI_STARTING && wifi < WIFI_UI_COUNT) {
            const bool bad = wifi == WIFI_UI_FW_MISSING || wifi == WIFI_UI_FW_CORRUPT || wifi == WIFI_UI_ADAPTER_ERROR ||
                             wifi == WIFI_UI_WRONG_KEY || wifi == WIFI_UI_SECURITY || wifi == WIFI_UI_FW_REPAIR ||
                             wifi == WIFI_UI_NO_DRIVER || wifi == WIFI_UI_LOW_MEMORY;
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 96.0f * u, pw - 44.0f * u, ClampF(1.2f * u, 0.72f, 1.7f),
                bad ? D3DCOLOR_ARGB(255, 255, 120, 100) :
                wifi == WIFI_UI_CONNECTED ? D3DCOLOR_ARGB(255, 140, 240, 130) : D3DCOLOR_ARGB(255, 240, 220, 130),
                MText(static_cast<ManagerText>(MT_WIFI_STARTING + wifi - WIFI_UI_STARTING)));
            extra = 17.0f * u;
        }

        const int total = GetBtRowCount();
        const int visible = 6;
        float areaTop = py + 102.0f * u + extra;
        float areaH   = ph - 118.0f * u - extra;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH    = rowStep * 0.86f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        int first = m_btScroll, shown = visible;
        CompactFlow::Get().List(m_btCursor, total, first, shown);
        for (int v = 0; v < shown; ++v) {
            int idx = first + v;
            if (idx >= total) break;
            bool sel = (idx == m_btCursor);
            float rowY = areaTop + static_cast<float>(v) * rowStep;
            if (idx == 0) {
                DrawMenuRow(rowX, rowY, rowW, rowH,
                            m_status.isScanning ? MText(MT_BT_STOP_SCAN) : MText(MT_BT_SCAN),
                            m_status.isScanning ? MText(MT_BT_SCANNING) : MText(MT_PRESS_A), sel, EaseOutCubic(RowLerp(v)));
            } else if (idx == 1) {
                DrawMenuRow(rowX, rowY, rowW, rowH,
                            MText(MT_BT_DISCONNECT),
                            (m_status.connectedMac[0] && m_status.connState != 0) ? m_status.connectedMac : MText(MT_NONE), sel, EaseOutCubic(RowLerp(v)));
            } else if (idx == 2) {
                DrawMenuRow(rowX, rowY, rowW, rowH,
                            MText(MT_BT_FORGET),
                            m_status.lastTargetMac[0] ? m_status.lastTargetMac : MText(MT_NONE), sel, EaseOutCubic(RowLerp(v)));
            } else {
                const AnyLinkIpcDevice& dev = m_status.devices[idx - 3];
                char left[128], right[24];
                const char* tag = "";
                if (dev.deviceKind == 2) tag = MText(MT_TAG_PAD);
                else if (dev.deviceKind == 3) tag = MText(MT_TAG_KEYBOARD);
                else if (dev.deviceKind == 4) tag = MText(MT_TAG_MOUSE);
                else if (dev.isAudioDevice) tag = MText(MT_TAG_AUDIO);
                // El estado va como prefijo en el texto izquierdo para no recortar la MAC.
                _snprintf(left, sizeof(left) - 1, "%s%s%s%s",
                          dev.isConnected ? "* " : (dev.isSaved ? "+ " : ""),
                          tag, tag[0] && !dev.isAudioDevice ? " " : "", dev.name);
                left[sizeof(left) - 1] = '\0';
                const unsigned int link = BtLinkOf(dev);
                _snprintf(right, sizeof(right) - 1, "%s",
                          (link & BT_LINK_CLOSING) ? MText(MT_BT_ST_CLOSING)
                          : (link & BT_LINK_CONNECTED) ? dev.macStr
                          : (link & BT_LINK_CONNECTING) ? MText(MT_BT_ST_CONNECTING)
                          : (link & BT_LINK_FAILED) ? MText(MT_BT_ST_FAILED) : dev.macStr);
                right[sizeof(right) - 1] = '\0';
                DrawMenuRow(rowX, rowY, rowW, rowH, left, right, sel, EaseOutCubic(RowLerp(v)));
            }
        }

        float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_btScroll > 0) {
            m_ui.DrawArrow(px + pw - 22.0f * u, areaTop - 16.0f * u, arrowScale, g_colLimeTop, "^");
        }
        if (m_btScroll + visible < total) {
            m_ui.DrawArrow(px + pw - 22.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");
        }
    }

    void DrawVuMeterBar(float x, float y, float w, float h, const char* label, float level, float peakHold, D3DCOLOR tintCol) {
        if (m_ui.Flow()) {
            CompactFlow::Get().Meter(label, level, peakHold, tintCol);
            return;
        }
        const float u = m_renderer.GetUiScale();
        float lblScale = ClampF(1.55f * u, 0.90f, 2.1f);
        // Ancho real de la etiqueta (antes 42*u fijo recortaba "OUT L"/"OUT R"/"MIC*").
        float lblW = m_renderer.MeasureTextWidth(label, lblScale) + 4.0f * u;
        if (lblW < 18.0f * u) lblW = 18.0f * u;
        m_renderer.DrawText(x, y + (h - lblScale * 8.0f) * 0.5f, lblScale, tintCol, label);

        float bx = x + lblW;
        float bw = w - lblW;
        m_renderer.DrawRectSolid(bx, y, bw, h, D3DCOLOR_ARGB(200, 4, 18, 6));

        const int segs = 24;
        float gap = (2.5f * u < 1.5f) ? 1.5f : (2.5f * u);
        float segW = (bw - static_cast<float>(segs - 1) * gap) / static_cast<float>(segs);
        for (int s = 0; s < segs; ++s) {
            float frac = static_cast<float>(s + 1) / static_cast<float>(segs);
            bool lit = (level >= frac - 0.02f);
            bool isPeak = (fabsf(peakHold - frac) < (1.0f / static_cast<float>(segs)));
            DWORD col = D3DCOLOR_ARGB(90, 16, 48, 20);
            if (lit || isPeak) {
                if (frac > 0.84f)      col = D3DCOLOR_ARGB(255, 235, 65, 45);
                else if (frac > 0.62f) col = tintCol;
                else                   col = D3DCOLOR_ARGB(255, 58, 215, 78);
            }
            m_renderer.DrawRectSolid(bx + static_cast<float>(s) * (segW + gap), y + 2.0f, segW, h - 4.0f, col);
        }
    }

    void RenderSubAudio(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float innerX = px + 22.0f * u;
        float innerW = pw - 44.0f * u;
        float lblScale = ClampF(1.45f * u, 0.85f, 2.0f);
        float vuH = ClampF(18.0f * u, 11.0f, 24.0f);

        m_ui.DrawTextTruncated(innerX, py + 62.0f * u, innerW, lblScale, g_colTextDim,
                                     MText(MT_AUDIO_HDR));
        DrawVuMeterBar(innerX, py + 84.0f * u,  innerW, vuH, MText(MT_VU_OUT_L), m_vuLeftSmooth,  m_vuLeftPeak,  g_colLimeTop);
        DrawVuMeterBar(innerX, py + 106.0f * u, innerW, vuH, MText(MT_VU_OUT_R), m_vuRightSmooth, m_vuRightPeak, g_colLimeTop);

        char micTag[64];
        _snprintf(micTag, sizeof(micTag) - 1u, "%s %s", MText(MT_MIC_TAG), m_usbStatus.micReady ? "USB" : "BT");
        micTag[sizeof(micTag) - 1u] = '\0';
        if (!m_usbStatus.micReady && !m_status.scoConnected) {
            _snprintf(micTag, sizeof(micTag) - 1u, "%s", MText(MT_MIC_TAG_TEST));
        }
        DrawVuMeterBar(innerX, py + 132.0f * u, innerW, vuH, micTag, m_vuMicSmooth, m_vuMicPeak,
                       D3DCOLOR_ARGB(255, 95, 235, 255));

        char volTxt[64];
        _snprintf(volTxt, 31, "< %u%% >", static_cast<unsigned>(m_localVolPercent));
        volTxt[31] = '\0';

        const char* profBadge = (m_localProfileMode == 1)
            ? "< HFP/MIC >"
            : "< A2DP >";

        float rowsTop = py + 166.0f * u;
        float rowsH   = ph - 178.0f * u;
        float rowStep = rowsH / 5.0f;
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        DrawMenuRow(rowX, rowsTop + rowStep * 0.0f, rowW, rowH, MText(MT_AUDIO_VOL), volTxt, m_audioCursor == 0, EaseOutCubic(m_rowLerp[0]));
        // Barra gráfica de volumen pegada debajo de la fila 0
        float barY = rowsTop + rowH + 2.0f;
        m_ui.DrawRectSolid(rowX + 12.0f * u, barY, rowW - 24.0f * u, 4.0f * u, D3DCOLOR_ARGB(180, 6, 28, 10));
        float fillW = ((rowW - 24.0f * u) * static_cast<float>(m_localVolPercent)) / 100.0f;
        m_ui.DrawRectGrad(rowX + 12.0f * u, barY, fillW, 4.0f * u, g_colLimeTop, g_colLimeBot);

        DrawMenuRow(rowX, rowsTop + rowStep * 1.0f, rowW, rowH,
                    MText(MT_AUDIO_MUTE), m_localMuted ? MText(MT_ENABLED) : MText(MT_DISABLED), m_audioCursor == 1, EaseOutCubic(m_rowLerp[1]));
        DrawMenuRow(rowX, rowsTop + rowStep * 2.0f, rowW, rowH,
                    MText(MT_AUDIO_PROFILE), profBadge, m_audioCursor == 2, EaseOutCubic(m_rowLerp[2]));
        DrawMenuRow(rowX, rowsTop + rowStep * 3.0f, rowW, rowH,
                    MText(MT_MIC_MONITOR), m_localMicMonitor ? MText(MT_ON) : MText(MT_OFF),
                    m_audioCursor == 3, EaseOutCubic(m_rowLerp[3]));
        DrawMenuRow(rowX, rowsTop + rowStep * 4.0f, rowW, rowH,
                    MText(MT_AUDIO_TONE), m_localToneActive ? MText(MT_ACTIVE) : MText(MT_OFF), m_audioCursor == 4, EaseOutCubic(m_rowLerp[4]));
    }

    void RenderSubUsbAudio(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float innerX = px + 22.0f * u;
        float innerW = pw - 44.0f * u;
        float lblScale = ClampF(1.45f * u, 0.85f, 2.0f);

        char devLine[192];
        if (!m_usbStatus.enabled) {
            _snprintf(devLine, sizeof(devLine) - 1, MText(MT_USB_AUDIO_DISABLED));
        } else if (m_usbStatus.attached && m_usbStatus.ready) {
            _snprintf(devLine, sizeof(devLine) - 1, "%04X:%04X  %u HZ  %u CH  %u-BIT",
                      static_cast<unsigned>(m_usbStatus.vendorId),
                      static_cast<unsigned>(m_usbStatus.productId),
                      static_cast<unsigned>(m_usbStatus.sampleRate),
                      static_cast<unsigned>(m_usbStatus.channels),
                      static_cast<unsigned>(m_usbStatus.bitDepth));
        } else if (m_usbStatus.attached) {
            _snprintf(devLine, sizeof(devLine) - 1, MText(MT_DEV_INIT_FORMAT),
                      static_cast<unsigned>(m_usbStatus.vendorId),
                      static_cast<unsigned>(m_usbStatus.productId));
        } else {
            _snprintf(devLine, sizeof(devLine) - 1, MText(MT_DEV_NOT_DETECTED));
        }
        devLine[sizeof(devLine) - 1] = '\0';
        m_ui.DrawTextFitted(innerX, py + 62.0f * u, innerW, lblScale, lblScale * 0.78f, g_colTextDim, devLine);

        char volTxt[64];
        _snprintf(volTxt, 31, "< %u%% >", static_cast<unsigned>(m_localUsbVolPercent));
        volTxt[31] = '\0';

        const char* kModeTxt[4] = { MText(MT_ROUTE_AUTO_USB_BT), MText(MT_ROUTE_BT_ONLY), MText(MT_ROUTE_USB_ONLY), MText(MT_OFF) };
        const char* kChTxt[6] = { MText(MT_DEFAULT), MText(MT_STEREO), "3.1", "4.1", "5.1", "7.1" };
        int mode = (m_localOutputMode >= 0 && m_localOutputMode < 4) ? m_localOutputMode : 0;
        int chMode = (m_localChannelMode >= 0 && m_localChannelMode < 6) ? m_localChannelMode : 0;

        float rowsTop = py + 92.0f * u;
        float rowsH   = ph - 108.0f * u;
        float rowStep = rowsH / 7.0f;
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        DrawMenuRow(rowX, rowsTop + rowStep * 0.0f, rowW, rowH,
                    MText(MT_USB_DEVICE), m_usbStatus.enabled ? (m_usbStatus.ready ? MText(MT_READY) : (m_usbStatus.attached ? MText(MT_INIT) : MText(MT_OFF))) : MText(MT_OFF),
                    m_usbAudioCursor == 0, EaseOutCubic(m_rowLerp[0]));
        DrawMenuRow(rowX, rowsTop + rowStep * 1.0f, rowW, rowH,
                    MText(MT_USB_CHANNELS), kChTxt[chMode], m_usbAudioCursor == 1, EaseOutCubic(m_rowLerp[1]));
        DrawMenuRow(rowX, rowsTop + rowStep * 2.0f, rowW, rowH,
                    MText(MT_USB_VOL), volTxt, m_usbAudioCursor == 2, EaseOutCubic(m_rowLerp[2]));
        DrawMenuRow(rowX, rowsTop + rowStep * 3.0f, rowW, rowH,
                    MText(MT_USB_MUTE), m_localUsbMuted ? MText(MT_ENABLED) : MText(MT_DISABLED),
                    m_usbAudioCursor == 3, EaseOutCubic(m_rowLerp[3]));
        DrawMenuRow(rowX, rowsTop + rowStep * 4.0f, rowW, rowH,
                    MText(MT_USB_OUTPUT), kModeTxt[mode], m_usbAudioCursor == 4, EaseOutCubic(m_rowLerp[4]));
        DrawMenuRow(rowX, rowsTop + rowStep * 5.0f, rowW, rowH,
                    MText(MT_USB_TEST), MText(MT_PRESS_A), m_usbAudioCursor == 5, EaseOutCubic(m_rowLerp[5]));
        DrawMenuRow(rowX, rowsTop + rowStep * 6.0f, rowW, rowH,
                    MText(MT_AUDIO_SAVE), MText(MT_PRESS_A), m_usbAudioCursor == 6, EaseOutCubic(m_rowLerp[6]));
    }

    void RenderSubSpeedTest(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        AnyLinkSpeedTestSnapshot sp;
        AnyLinkSpeedTest_GetSnapshot(sp);
        char msgText[512];

        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float boxY = py + 64.0f * u;
        const float boxH = (py + ph - 4.0f * u) - boxY;
        if (boxH < 40.0f && !m_ui.Flow()) return;

        m_ui.DrawBeveledPanel(boxX, boxY, boxW, boxH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(205, 6, 30, 10), D3DCOLOR_ARGB(225, 3, 18, 6),
                                    g_colPanelEdge, g_colPanelSheen);

        const float tx = boxX + 16.0f * u;
        const float tw = boxW - 32.0f * u;
        const float pad = 10.0f * u;

        // Encabezado + servidor
        float y = boxY + pad;
        const float headScale = ClampF(1.55f * u, 0.90f, 2.15f);
        m_ui.DrawTextFitted(tx, y, tw, headScale, headScale * 0.74f,
                                  g_colLimeTop, MText(MT_SPD_HEADER));
        y += 24.0f * u;
        char srvBuf[256];
        _snprintf(srvBuf, sizeof(srvBuf) - 1u, "%s: %s",
                  MText(MT_SPD_SERVER), sp.server[0] ? sp.server : "--");
        srvBuf[sizeof(srvBuf) - 1u] = '\0';
        const float smallScale = ClampF(1.28f * u, 0.82f, 1.80f);
        m_ui.DrawTextFitted(tx, y, tw, smallScale, smallScale * 0.78f,
                                  g_colTextDim, srvBuf);
        y += 22.0f * u;

        // Estado real del enlace USB Ethernet (Fase E2), visible tambien en 4:3.
        {
            const float stripH = 42.0f * u;
            char ethLine1[160];
            char ethLine2[192];
            BuildUsbEnetSummaryLine(ethLine1, sizeof(ethLine1));
            BuildUsbEnetDetailLine(ethLine2, sizeof(ethLine2));
            DWORD stripEdge = D3DCOLOR_ARGB(200, 70, 120, 160);
            DWORD stripText = D3DCOLOR_ARGB(230, 205, 230, 245);
            DWORD detailText = g_colTextDim;
            if (m_usbEnetStatus.state == ANYLINK_ENET_CONNECTED) {
                stripEdge = D3DCOLOR_ARGB(220, 85, 225, 95);
                stripText = D3DCOLOR_ARGB(255, 190, 255, 180);
                detailText = D3DCOLOR_ARGB(230, 180, 225, 185);
            } else if (m_usbEnetStatus.state == ANYLINK_ENET_HOOK_CONFLICT) {
                stripEdge = D3DCOLOR_ARGB(230, 255, 100, 75);
                stripText = D3DCOLOR_ARGB(255, 255, 190, 160);
                detailText = D3DCOLOR_ARGB(255, 255, 210, 170);
            } else if (m_usbEnetStatus.state == ANYLINK_ENET_UNSUPPORTED) {
                stripEdge = D3DCOLOR_ARGB(220, 235, 150, 80);
                stripText = D3DCOLOR_ARGB(255, 255, 205, 150);
            } else if (m_usbEnetStatus.state == ANYLINK_ENET_WAITING_ADAPTER ||
                       m_usbEnetStatus.state == ANYLINK_ENET_INITIALIZING ||
                       m_usbEnetStatus.state == ANYLINK_ENET_LINK_DOWN) {
                stripEdge = D3DCOLOR_ARGB(220, 200, 185, 70);
                stripText = D3DCOLOR_ARGB(255, 240, 225, 140);
            }
            m_ui.DrawBeveledPanel(tx, y, tw, stripH, 6.0f * u, 6.0f * u,
                                        D3DCOLOR_ARGB(205, 6, 22, 32), D3DCOLOR_ARGB(225, 3, 12, 18),
                                        stripEdge, D3DCOLOR_ARGB(40, 255, 255, 255));
            m_ui.DrawTextFitted(tx + 10.0f * u, y + 5.0f * u, tw - 20.0f * u,
                                      smallScale, smallScale * 0.68f, stripText, ethLine1);
            m_ui.DrawTextFitted(tx + 10.0f * u, y + 22.0f * u, tw - 20.0f * u,
                                      smallScale * 0.92f, smallScale * 0.62f, detailText, ethLine2);
            y += stripH + 8.0f * u;
        }

        // Tarjetas de metricas: 2 columnas medidas dinamicamente (4:3 / 16:9)
        const float gap = 12.0f * u;
        const float cardW = (tw - gap) * 0.5f;
        const float cardH = ClampF(boxH * 0.25f, 66.0f * u, 136.0f * u);
        const float cardY = y;

        char pingVal[40];
        if (sp.pingSamplesDone > 0ul) {
            _snprintf(pingVal, sizeof(pingVal) - 1u, "%lu ms", sp.pingMs);
        } else {
            _snprintf(pingVal, sizeof(pingVal) - 1u, "-- ms");
        }
        pingVal[sizeof(pingVal) - 1u] = '\0';

        char dlVal[48];
        if (sp.downloadMbpsX100 > 0ul && sp.state == ANYLINK_SPEED_DONE) {
            _snprintf(dlVal, sizeof(dlVal) - 1u, "%lu.%02lu Mbps",
                      sp.downloadMbpsX100 / 100ul, sp.downloadMbpsX100 % 100ul);
        } else if (sp.state == ANYLINK_SPEED_DOWNLOAD) {
            _snprintf(dlVal, sizeof(dlVal) - 1u, "... Mbps");
        } else {
            _snprintf(dlVal, sizeof(dlVal) - 1u, "-- Mbps");
        }
        dlVal[sizeof(dlVal) - 1u] = '\0';

        for (int card = 0; card < 2; ++card) {
            if (m_ui.Flow()) {
                char both[128];
                _snprintf(both, sizeof(both) - 1u, "%s: %s", MText(card == 0 ? MT_SPD_PING : MT_SPD_DOWNLOAD), card == 0 ? pingVal : dlVal);
                both[sizeof(both) - 1u] = '\0';
                CompactFlow::Get().Row(both, NULL, (card == 0 && sp.state == ANYLINK_SPEED_PING) ||
                                                   (card == 1 && sp.state == ANYLINK_SPEED_DOWNLOAD));
                continue;
            }
            const float cx = tx + static_cast<float>(card) * (cardW + gap);
            const bool active = (card == 0 && sp.state == ANYLINK_SPEED_PING) ||
                                (card == 1 && sp.state == ANYLINK_SPEED_DOWNLOAD);
            const DWORD topC = active ? D3DCOLOR_ARGB(235, 24, 74, 28) : D3DCOLOR_ARGB(210, 8, 34, 12);
            const DWORD botC = active ? D3DCOLOR_ARGB(235, 12, 46, 16) : D3DCOLOR_ARGB(225, 4, 20, 8);
            const DWORD edge = active ? g_colLimeTop : g_colPanelEdge;
            m_ui.DrawBeveledPanel(cx, cardY, cardW, cardH, 8.0f * u, 8.0f * u,
                                        topC, botC, edge, g_colPanelSheen);
            const char* lbl = (card == 0) ? MText(MT_SPD_PING)
                                          : MText(MT_SPD_DOWNLOAD);
            const char* val = (card == 0) ? pingVal : dlVal;
            const float lblScale = ClampF(1.22f * u, 0.82f, 1.70f);
            const float valScale = ClampF(2.55f * u, 1.35f, 3.40f);
            const float innerX = cx + 12.0f * u;
            const float innerW = cardW - 24.0f * u;
            m_ui.DrawTextFitted(innerX, cardY + 10.0f * u, innerW,
                                      lblScale, lblScale * 0.78f, g_colTextDim, lbl);
            const float valY = cardY + cardH - 20.0f * u - valScale * 8.0f;
            m_ui.DrawTextFitted(innerX, valY, innerW, valScale, valScale * 0.62f,
                                      active ? g_colTextLight : g_colLimeTop, val);
        }
        y = cardY + cardH + 12.0f * u;

        // Barra de progreso
        const float barH = 14.0f * u;
        m_ui.DrawRectSolid(tx, y, tw, barH, D3DCOLOR_ARGB(255, 12, 38, 18));
        unsigned long pct = sp.progress;
        if (pct > 100ul) pct = 100ul;
        if (sp.state == ANYLINK_SPEED_DONE) pct = 100ul;
        const float fillW = tw * static_cast<float>(pct) / 100.0f;
        if (fillW > 0.0f) {
            DWORD fillCol = D3DCOLOR_ARGB(255, 80, 215, 70);
            if (sp.state == ANYLINK_SPEED_ERROR) fillCol = D3DCOLOR_ARGB(255, 220, 65, 45);
            else if (sp.state == ANYLINK_SPEED_CANCELLED) fillCol = D3DCOLOR_ARGB(255, 190, 150, 45);
            m_ui.DrawRectSolid(tx, y, fillW, barH, fillCol);
        }
        m_ui.FlowBar(pct, sp.state == ANYLINK_SPEED_ERROR ? D3DCOLOR_ARGB(255, 220, 65, 45)
                          : sp.state == ANYLINK_SPEED_CANCELLED ? D3DCOLOR_ARGB(255, 190, 150, 45) : D3DCOLOR_ARGB(255, 80, 215, 70));
        y += barH + 10.0f * u;

        // Estado + mensaje (con ajuste de linea, sin solapamientos)
        const char* stateTxt = "";
        DWORD stateCol = g_colTextLight;
        if (sp.state == ANYLINK_SPEED_PING) {
            stateTxt = MText(MT_SPD_MEAS_PING);
            stateCol = g_colLimeTop;
        } else if (sp.state == ANYLINK_SPEED_DOWNLOAD) {
            stateTxt = MText(MT_SPD_MEAS_DL);
            stateCol = g_colLimeTop;
        } else if (sp.state == ANYLINK_SPEED_DONE) {
            stateTxt = MText(MT_SPD_COMPLETED);
            stateCol = g_colLimeTop;
        } else if (sp.state == ANYLINK_SPEED_CANCELLED) {
            stateTxt = MText(MT_SPD_CANCELLED);
            stateCol = D3DCOLOR_ARGB(255, 240, 210, 110);
        } else if (sp.state == ANYLINK_SPEED_ERROR) {
            stateTxt = MText(MT_ERROR_WORD);
            stateCol = D3DCOLOR_ARGB(255, 255, 110, 90);
        } else {
            stateTxt = MText(MT_READY_WORD);
            stateCol = g_colTextLight;
        }
        const float stateScale = ClampF(1.55f * u, 0.90f, 2.15f);
        m_ui.DrawTextFitted(tx, y, tw, stateScale, stateScale * 0.76f, stateCol, stateTxt);
        y += 24.0f * u;

        char info[384];
        if (sp.state == ANYLINK_SPEED_PING && sp.pingSamplesTotal > 0ul) {
            _snprintf(info, sizeof(info) - 1u, "%s %lu/%lu | %s %lu ms",
                      MText(MT_SPD_SAMPLES), sp.pingSamplesDone, sp.pingSamplesTotal,
                      MText(MT_SPD_LAST), sp.pingLastMs);
        } else if (sp.state == ANYLINK_SPEED_DOWNLOAD && sp.downloadTotal > 0ull) {
            _snprintf(info, sizeof(info) - 1u, "%s %.1f / %.1f MB | %s %lu%%",
                      MText(MT_SPD_DOWNLOADED),
                      static_cast<double>(sp.downloadBytes) / 1000000.0,
                      static_cast<double>(sp.downloadTotal) / 1000000.0,
                      MText(MT_PROGRESS), pct);
        } else if (sp.state == ANYLINK_SPEED_DONE && sp.pingSamplesDone > 0ul) {
            _snprintf(info, sizeof(info) - 1u,
                      "%s: min %lu / max %lu ms | %s: %lu ms",
                      MText(MT_SPD_PING), sp.pingMinMs, sp.pingMaxMs,
                      MText(MT_SPD_AVERAGE), sp.pingMs);
        } else {
            info[0] = '\0';
        }
        info[sizeof(info) - 1u] = '\0';
        if (info[0]) {
            m_ui.DrawTextFitted(tx, y, tw, smallScale, smallScale * 0.78f,
                                      g_colTextDim, info);
            y += 20.0f * u;
        }

        const float msgTop = y;
        const float msgAvail = (boxY + boxH - pad) - msgTop;
        if (msgAvail > 16.0f * u || m_ui.Flow()) {
            const int maxLines = (msgAvail >= 66.0f * u) ? 3 : ((msgAvail >= 44.0f * u) ? 2 : 1);
            const float lineH = smallScale * 11.0f;
            m_ui.DrawTextWrapped(tx, msgTop, tw, smallScale, lineH,
                                       sp.state == ANYLINK_SPEED_ERROR ? D3DCOLOR_ARGB(255, 255, 150, 130)
                                                                       : g_colTextLight,
                                       sp.message[0] ? UiMsgText(sp.message, msgText, sizeof(msgText)) : MText(MT_SPD_PRESS_A),
                                       maxLines);
        }
    }

    void RenderSubDiag(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        char m1[384], m2[112], m3[320], m4[512], m5[320], m6[384], errText[256];
        _snprintf(m1, sizeof(m1) - 1, "XAUDIO: %s | FRAMES:%u DROP:%u | MIC:%u (%s)",
                  m_status.audioCaptureActive ? MText(MT_ON) : MText(MT_OFF),
                  static_cast<unsigned>(m_status.audioCapturedFrames),
                  static_cast<unsigned>(m_status.audioDroppedFrames),
                  static_cast<unsigned>(m_status.micLevel),
                  m_status.scoConnected ? "SCO" : (m_status.hfpActive ? "HFP" : MText(MT_OFF)));
        _snprintf(m2, sizeof(m2) - 1, "A2DP TX:%u ERR:%u | %uHZ BP:%u | CRED:%u/%u",
                  static_cast<unsigned>(m_status.a2dpPacketsSent),
                  static_cast<unsigned>(m_status.a2dpPacketsFailed),
                  static_cast<unsigned>(m_status.negotiatedSampleRate),
                  static_cast<unsigned>(m_status.negotiatedBitpool),
                  static_cast<unsigned>(m_status.aclCreditsAvailable),
                  static_cast<unsigned>(m_status.aclCreditsMax));
        _snprintf(m3, sizeof(m3) - 1, "USB:0x%08X | %s",
                  static_cast<unsigned>(m_status.lastUsbStatus),
                  m_status.lastErrorText[0] ? UiPluginText(m_status.lastErrorText, errText, sizeof(errText))
                                            : MText(MT_NO_ERRORS));
        if (m_wirelessStatus.vendorId != 0u || m_wirelessStatus.state != 0u) {
            _snprintf(m4, sizeof(m4) - 1, "XBOX WIRELESS: %s (%04X:%04X) FW:%s",
                      WirelessStateLabel(),
                      static_cast<unsigned>(m_wirelessStatus.vendorId),
                      static_cast<unsigned>(m_wirelessStatus.productId),
                      m_wirelessStatus.firmwareFile[0] ? m_wirelessStatus.firmwareFile : "--");
        } else {
            _snprintf(m4, sizeof(m4) - 1, "XBOX WIRELESS: %s (045E:02FE/02E6) FW:%s",
                      WirelessStateLabel(),
                      m_wirelessStatus.firmwareFile[0] ? m_wirelessStatus.firmwareFile : "--");
        }
        m4[127] = '\0';
        m1[111] = m2[111] = m3[111] = '\0';
        BuildUsbEnetSummaryLine(m5, sizeof(m5));
        BuildUsbEnetDetailLine(m6, sizeof(m6));

        float boxX = px + 20.0f * u;
        float boxW = pw - 40.0f * u;
        float statsY = py + 64.0f * u;
        float statsH = 154.0f * u;
        m_ui.DrawBeveledPanel(boxX, statsY, boxW, statsH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(195, 6, 30, 10), D3DCOLOR_ARGB(215, 3, 18, 6),
                                    g_colPanelEdge, g_colPanelSheen);

        float statScale = ClampF(1.42f * u, 0.85f, 1.95f);
        float statMaxW  = boxW - 24.0f * u;
        float statStep  = (statsH - 16.0f * u) / 6.0f;
        m_ui.DrawTextTruncated(boxX + 12.0f * u, statsY + 8.0f * u, statMaxW, statScale, g_colTextLight, m1);
        m_ui.DrawTextTruncated(boxX + 12.0f * u, statsY + 8.0f * u + statStep, statMaxW, statScale, g_colLimeTop, m2);
        m_ui.DrawTextTruncated(boxX + 12.0f * u, statsY + 8.0f * u + statStep * 2.0f, statMaxW, statScale,
                                     (m_status.lastUsbStatus != 0u) ? D3DCOLOR_ARGB(255, 255, 190, 85) : g_colTextDim, m3);
        DWORD wlsCol = g_colTextDim;
        if (m_wirelessStatus.state == ANYLINK_WLS_READY) wlsCol = D3DCOLOR_ARGB(255, 140, 240, 130);
        else if (m_wirelessStatus.state == ANYLINK_WLS_FW_MISSING ||
                 m_wirelessStatus.state == ANYLINK_WLS_FW_ERROR) wlsCol = D3DCOLOR_ARGB(255, 255, 150, 110);
        else if (m_wirelessStatus.state == ANYLINK_WLS_DETECTED) wlsCol = D3DCOLOR_ARGB(255, 240, 220, 130);
        m_ui.DrawTextTruncated(boxX + 12.0f * u, statsY + 8.0f * u + statStep * 3.0f, statMaxW, statScale, wlsCol, m4);

        DWORD ethCol = g_colTextDim;
        DWORD ethDetailCol = g_colTextDim;
        if (m_usbEnetStatus.state == ANYLINK_ENET_CONNECTED) {
            ethCol = D3DCOLOR_ARGB(255, 140, 240, 130);
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_HOOK_CONFLICT) {
            ethCol = D3DCOLOR_ARGB(255, 255, 130, 100);
            ethDetailCol = D3DCOLOR_ARGB(255, 255, 190, 150);
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_UNSUPPORTED) {
            ethCol = D3DCOLOR_ARGB(255, 255, 170, 110);
        } else if (m_usbEnetStatus.state == ANYLINK_ENET_WAITING_ADAPTER ||
                   m_usbEnetStatus.state == ANYLINK_ENET_INITIALIZING ||
                   m_usbEnetStatus.state == ANYLINK_ENET_LINK_DOWN) {
            ethCol = D3DCOLOR_ARGB(255, 240, 220, 130);
        }
        m_ui.DrawTextTruncated(boxX + 12.0f * u, statsY + 8.0f * u + statStep * 4.0f, statMaxW, statScale, ethCol, m5);
        m_ui.DrawTextTruncated(boxX + 12.0f * u, statsY + 8.0f * u + statStep * 5.0f, statMaxW, statScale, ethDetailCol, m6);

        float lblY = statsY + statsH + 10.0f * u;
        m_ui.DrawTextTruncated(boxX + 4.0f * u, lblY, boxW, ClampF(1.50f * u, 0.88f, 2.0f),
                                     g_colLimeTop, MText(MT_DIAG_LOG_HDR));

        float logBoxY = lblY + 22.0f * u;
        float logBoxH = (py + ph - 14.0f * u) - logBoxY;
        m_ui.DrawBeveledPanel(boxX, logBoxY, boxW, logBoxH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(210, 3, 14, 5), D3DCOLOR_ARGB(230, 2, 10, 3),
                                    g_colPanelEdge, D3DCOLOR_ARGB(20, 120, 255, 120));

        float logInnerW = boxW - 24.0f * u;
        float logScale  = ClampF(1.30f * u, 0.85f, 1.85f);
        float lineStep  = (logBoxH - 18.0f * u) / 9.0f;
        float ly        = logBoxY + 10.0f * u;

        if (m_logLineCount <= 0) {
            m_ui.DrawTextTruncated(boxX + 12.0f * u, ly, logInnerW, logScale, g_colTextDim,
                                         MText(MT_LOG_NOT_FOUND));
        } else {
            for (int i = 0; i < 9; ++i) {
                int idx = m_diagScroll + i;
                if (idx >= m_logLineCount) break;
                m_ui.DrawTextTruncated(boxX + 12.0f * u, ly, logInnerW, logScale, g_colTextLight, m_logLines[idx]);
                ly += lineStep;
            }
        }
    }

    void RenderSubDeviceReport(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float areaTop = py + 68.0f * u;
        const float statusH = 108.0f * u;
        const float rowStep = (ph - 82.0f * u - statusH) / static_cast<float>(kDevRepRows);
        const float scale = ClampF(1.45f * u, 0.85f, 2.0f);
        const int total = static_cast<int>(m_devRepInfo.count);

        if (m_devRepInfo.magic != ANYLINK_IPC_MAGIC) {
            m_ui.DrawTextFitted(boxX, areaTop, boxW, scale, scale * 0.6f, g_colTextDim, MText(MT_UNAVAILABLE));
            return;
        }
        if (total <= 0) {
            m_ui.DrawTextFitted(boxX, areaTop, boxW, scale, scale * 0.6f, g_colTextDim, MText(MT_DEVREP_EMPTY));
        }
        CompactFlow::Get().SetList(m_devRepScroll, total);
        for (int i = 0; i < kDevRepRows; ++i) {
            const int idx = m_devRepScroll + i;
            if (idx >= total) break;
            const AnyLinkDevReportInfo& e = m_devRepRows[i];
            char row[128];
            _snprintf(row, sizeof(row) - 1u, "%s %04X:%04X  %s",
                      e.transport == 2u ? "BT" : (e.transport == 3u ? "BLE" : "USB"),
                      e.vid, e.pid, e.name);
            row[sizeof(row) - 1u] = '\0';
            DrawMenuRow(boxX, areaTop + rowStep * static_cast<float>(i), boxW, rowStep * 0.84f, row,
                        e.claimed ? "" : MText(MT_DEVREP_UNUSED), idx == m_devRepCursor);
        }

        const float statusY = py + ph - statusH - 8.0f * u;
        m_ui.DrawBeveledPanel(boxX, statusY, boxW, statusH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(210, 3, 14, 5), D3DCOLOR_ARGB(230, 2, 10, 3),
                                    g_colPanelEdge, D3DCOLOR_ARGB(20, 120, 255, 120));
        char line[256];
        line[0] = '\0';
        switch (m_devRepInfo.state) {
            case 1u: _snprintf(line, sizeof(line) - 1u, "%s %u/64", MText(MT_DEVREP_CAPTURING), m_devRepInfo.captured); break;
            case 2u: _snprintf(line, sizeof(line) - 1u, "%s", MText(MT_DEVREP_WRITING)); break;
            case 3u: _snprintf(line, sizeof(line) - 1u, "%s: %s", MText(MT_DEVREP_SAVED), m_devRepInfo.fileName); break;
            case 4u: _snprintf(line, sizeof(line) - 1u, "%s", MText(MT_DEVREP_ERROR)); break;
            default: break;
        }
        line[sizeof(line) - 1u] = '\0';
        const float innerW = boxW - 24.0f * u;
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 12.0f * u, innerW, scale, scale * 0.6f, g_colLimeTop, line);
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 44.0f * u, innerW, scale * 0.9f, scale * 0.5f,
                                  g_colTextLight, MText(MT_DEVREP_HINT));
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 76.0f * u, innerW, scale * 0.85f, scale * 0.5f,
                                  g_colTextDim, "Apps\\AnyLink 360\\device_report_VVVV_PPPP.txt");
    }

    void RenderSubUpdate(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        AnyLinkUpdateSnapshot us;
        AnyLinkUpdate_GetSnapshot(us);
        MsetInfo info;
        AnyLinkUpdate_GetInfo(info);
        ReleaseTags tags;
        AnyLinkUpdate_GetTags(tags);
        const bool busy = AnyLinkUpdate_IsBusy();
        const float boxX = px + ClampF(16.0f * u, 10.0f, 24.0f);
        const float boxW = pw - 2.0f * (boxX - px);
        const float topY = py + ClampF(62.0f * u, 40.0f, 76.0f);
        const float bodySc = ClampF(1.60f * u, 1.05f, 2.05f);
        const float minSc = ClampF(1.15f * u, 0.88f, 1.50f);
        const float hdrH = ClampF(28.0f * u, 18.0f, 36.0f);
        const float bodyY = topY + hdrH;
        const float bodyH = (py + ph - ClampF(14.0f * u, 8.0f, 18.0f)) - bodyY;
        char line[420], text[512], msg[320], signals[200];

        _snprintf(line, sizeof(line) - 1u, "v%s%s%s  |  %s", info.version[0] ? info.version : ANYLINK_RELEASE_VERSION_STR,
                  us.latestVersionText[0] ? "   GITHUB: v" : "", us.latestVersionText,
                  info.plugin[0] ? info.plugin : "----");
        line[sizeof(line) - 1u] = '\0';
        m_ui.DrawTextFitted(boxX + 4.0f * u, topY, boxW - 8.0f * u, bodySc, minSc, g_colLimeTop, line);

        char hack[96], dash[96], older[64], back[48];
        _snprintf(hack, sizeof(hack) - 1u, "%s%s%s%s",
                  info.hackSetting == HACK_UNKNOWN ? MText(MT_SET_AUTO) : HackLabel(info.hackSetting),
                  info.hackSetting == HACK_UNKNOWN ? " (" : "",
                  info.hackSetting == HACK_UNKNOWN ? HackLabel(info.choice.kind) : "",
                  info.hackSetting == HACK_UNKNOWN ? ")" : "");
        hack[sizeof(hack) - 1u] = '\0';
        if (info.dashSetting == DASH_AUTO && info.dash != DASH_AUTO) {
            _snprintf(dash, sizeof(dash) - 1u, "%s (%s)", MText(MT_SET_AUTO), DashLabel(info.dash));
        } else {
            _snprintf(dash, sizeof(dash) - 1u, "%s", DashLabel(info.dashSetting));
        }
        dash[sizeof(dash) - 1u] = '\0';
        _snprintf(older, sizeof(older) - 1u, "%s", tags.count ? tags.tag[m_updTag % tags.count] : "...");
        older[sizeof(older) - 1u] = '\0';
        _snprintf(back, sizeof(back) - 1u, "%s%s", info.backVersion[0] ? "v" : "----", info.backVersion);
        back[sizeof(back) - 1u] = '\0';
        const char* const labels[6] = {
            MText(MT_SET_ROW_ALL), MText(MT_SET_ROW_HACK), MText(MT_SET_ROW_CHANNEL),
            MText(MT_SET_ROW_DASH), MText(MT_SET_ROW_OLDER), MText(MT_SET_ROW_BACK)
        };
        const char* const badges[6] = {
            "GITHUB", hack, MText(info.channel == UPD_CHANNEL_TEST ? MT_SET_TEST : MT_SET_STABLE), dash, older, back
        };
        const float listH = bodyH * 0.56f;
        const float rStep = listH / 6.0f;
        const bool modal = busy || m_updHack >= 0 || us.state == ANYLINK_UPDATE_CONFIRM;
        for (int i = 0; i < 6; ++i) {
            const bool sel = !modal && m_updCursor == i;
            DrawMenuRow(boxX, bodyY + rStep * static_cast<float>(i), boxW, rStep * 0.86f, labels[i], badges[i], sel, sel ? 1.0f : 0.0f);
        }

        const float infoY = bodyY + listH + ClampF(4.0f * u, 2.0f, 8.0f);
        const float infoH = bodyY + bodyH - infoY;
        m_ui.DrawBeveledPanel(boxX, infoY, boxW, infoH, 8.0f * u, 8.0f * u,
                                    D3DCOLOR_ARGB(205, 6, 30, 10), D3DCOLOR_ARGB(225, 3, 18, 6),
                                    g_colPanelEdge, g_colPanelSheen);
        const float tx = boxX + 14.0f * u;
        const float tw = boxW - 28.0f * u;
        const float footH = ClampF(24.0f * u, 14.0f, 30.0f);
        const float barH = ClampF(10.0f * u, 6.0f, 14.0f);
        const float footY = infoY + infoH - footH;
        ManagerSet_SignalText(info.found.signals, signals, sizeof(signals));

        D3DCOLOR col = g_colTextLight;
        const char* shown;
        if (m_updHack >= 0) {
            UiMsgSet(msg, sizeof(msg), MT_SET_HACK_WARN, HackLabel(info.found.kind), signals, HackLabel(m_updHack));
            shown = UiMsgText(msg, text, sizeof(text));
            col = D3DCOLOR_ARGB(255, 255, 225, 110);
        } else if (m_updNote != MT_COUNT && !busy) {
            shown = MText(static_cast<ManagerText>(m_updNote));
        } else {
            shown = us.message[0] ? UiMsgText(us.message, text, sizeof(text)) : MText(MT_UPD_READY);
            if (us.state == ANYLINK_UPDATE_ERROR) col = D3DCOLOR_ARGB(255, 255, 110, 90);
            else if (us.state == ANYLINK_UPDATE_UP_TO_DATE) col = g_colLimeTop;
            else if (us.state == ANYLINK_UPDATE_READY || us.state == ANYLINK_UPDATE_DONE_REBOOT ||
                     us.state == ANYLINK_UPDATE_CONFIRM) col = D3DCOLOR_ARGB(255, 255, 225, 110);
        }
        const float msgSc = bodySc * 0.90f;
        m_ui.DrawTextWrapped(tx, infoY + 7.0f * u, tw, msgSc, msgSc * 10.5f, col, shown, 5);

        if (busy) {
            m_ui.FlowBar(us.progress, D3DCOLOR_ARGB(255, 80, 215, 70));
            m_ui.DrawRectSolid(tx, footY + 2.0f * u, tw, barH, D3DCOLOR_ARGB(255, 12, 38, 18));
            const float fillW = tw * static_cast<float>(us.progress % 101u) / 100.0f;
            if (fillW > 0.0f) m_ui.DrawRectSolid(tx, footY + 2.0f * u, fillW, barH, D3DCOLOR_ARGB(255, 80, 215, 70));
        } else if (m_updHack < 0 && info.self[0]) {
            UiMsgSet(msg, sizeof(msg), MT_SET_FOUND, HackLabel(info.found.kind), signals);
            m_ui.DrawTextFitted(tx, footY, tw, bodySc * 0.85f, minSc * 0.9f, g_colTextDim,
                                      UiMsgText(msg, text, sizeof(text)));
        }
    }

    bool InstHackDiffers() const {
        return m_instEnv.found.kind != HACK_UNKNOWN && m_instEnv.found.kind != m_instCursor;
    }

    void RenderSubInstaller(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float padX = ClampF(16.0f * u, 10.0f, 24.0f);
        const float boxX = px + padX;
        const float boxW = pw - 2.0f * padX;
        const float topY = py + ClampF(62.0f * u, 40.0f, 76.0f);
        // Escalas minimas legibles incluso en 640x480 4:3 (u=0.50).
        const float titleSc = ClampF(1.85f * u, 1.15f, 2.35f);
        const float bodySc  = ClampF(1.60f * u, 1.05f, 2.05f);
        const float minSc   = ClampF(1.15f * u, 0.88f, 1.50f);

        const char* stepTitle = MText(MT_INST_STEP_LANG);
        if (m_instStep == 1) stepTitle = MText(MT_INST_STEP_HACK);
        else if (m_instStep == 2) stepTitle = MText(MT_INST_STEP_OPTS);
        else if (m_instStep == 3) stepTitle = MText(MT_INST_STEP_SLOTS);
        else if (m_instStep == 4) stepTitle = MText(MT_INST_STEP_RUN);

        m_ui.DrawTextFitted(boxX + 4.0f * u, topY, boxW - 8.0f * u,
                                  titleSc, minSc, g_colLimeTop, stepTitle);

        const float stepHdrH = ClampF(30.0f * u, 20.0f, 38.0f);
        const float bodyY = topY + stepHdrH;
        const float bodyH = (py + ph - ClampF(14.0f * u, 8.0f, 18.0f)) - bodyY;

        if (m_instStep == 0) {
            const float hintH = ClampF(26.0f * u, 18.0f, 32.0f);
            m_ui.DrawTextFitted(boxX + 4.0f * u, bodyY, boxW - 8.0f * u,
                                      bodySc * 0.92f, minSc, g_colTextDim, MText(MT_INST_LANG_HINT));
            const float rTop = bodyY + hintH;
            const float availH = bodyH - hintH;
            const float rStep = availH / static_cast<float>(ML_COUNT);
            const float rH = rStep * 0.84f;
            for (int i = 0; i < ML_COUNT; ++i) {
                char badge[48];
                _snprintf(badge, sizeof(badge) - 1u, "[%s]", MLangCode(i));
                badge[sizeof(badge) - 1u] = '\0';
                DrawMenuRow(boxX, rTop + rStep * static_cast<float>(i), boxW, rH,
                            MLangName(i), badge, m_instCursor == i, m_instCursor == i ? 1.0f : 0.0f);
            }
        } else if (m_instStep == 1) {
            const char* labels[3] = {
                MText(MT_INST_HACK_RGH),
                MText(MT_INST_HACK_XE),
                MText(MT_INST_HACK_PP)
            };
            const char* defaultBadges[3] = { "RGH/JTAG", "Usb0:", "pploader" };
            const float listH = bodyH * 0.58f;
            const float rStep = listH / 3.0f;
            const float rH = rStep * 0.82f;
            for (int i = 0; i < 3; ++i) {
                char badge[128];
                if (m_instEnv.found.kind == i) {
                    _snprintf(badge, sizeof(badge) - 1u, "[%s]", MText(MT_INST_DETECTED_TAG));
                } else {
                    _snprintf(badge, sizeof(badge) - 1u, "%s", defaultBadges[i]);
                }
                badge[sizeof(badge) - 1u] = '\0';
                DrawMenuRow(boxX, bodyY + rStep * static_cast<float>(i), boxW, rH,
                            labels[i], badge, m_instCursor == i, m_instCursor == i ? 1.0f : 0.0f);
            }
            const float infoY = bodyY + listH + ClampF(8.0f * u, 5.0f, 12.0f);
            const float infoH = (bodyY + bodyH) - infoY;
            m_ui.DrawBeveledPanel(boxX, infoY, boxW, infoH, 8.0f * u, 8.0f * u,
                                        D3DCOLOR_ARGB(200, 8, 34, 14), D3DCOLOR_ARGB(220, 4, 20, 8),
                                        g_colPanelEdge, g_colPanelSheen);
            const char* tip = (m_instCursor == ANYLINK_HACK_ABADAVATAR)
                ? MText(MT_INST_TIP_XE)
                : ((m_instCursor == ANYLINK_HACK_PEERPRESSURE)
                    ? MText(MT_INST_TIP_PP)
                    : MText(MT_INST_TIP_RGH));
            char warn[320], warnText[512], signals[200];
            if (InstHackDiffers()) {
                ManagerSet_SignalText(m_instEnv.found.signals, signals, sizeof(signals));
                UiMsgSet(warn, sizeof(warn), MT_SET_HACK_WARN, HackLabel(m_instEnv.found.kind), signals, HackLabel(m_instCursor));
                tip = UiMsgText(warn, warnText, sizeof(warnText));
            }
            const bool warned = m_instWarned && InstHackDiffers();
            m_ui.DrawTextWrapped(boxX + 12.0f * u, infoY + ClampF(10.0f * u, 6.0f, 14.0f),
                                       boxW - 24.0f * u, bodySc * 0.92f, bodySc * 1.25f,
                                       InstHackDiffers() ? D3DCOLOR_ARGB(255, 255, 225, 110) : g_colTextLight, tip,
                                       InstHackDiffers() ? 5 : 3);
            if (warned) {
                m_ui.DrawTextFitted(boxX + 12.0f * u, infoY + infoH - ClampF(26.0f * u, 18.0f, 30.0f),
                                          boxW - 24.0f * u, bodySc * 0.95f, minSc,
                                          D3DCOLOR_ARGB(255, 255, 110, 90), MText(MT_SET_AGAIN));
            } else if (m_instEnv.oldAnyLinkFound && !InstHackDiffers()) {
                m_ui.DrawTextFitted(boxX + 12.0f * u, infoY + infoH - ClampF(26.0f * u, 18.0f, 30.0f),
                                          boxW - 24.0f * u, bodySc * 0.88f, minSc,
                                          D3DCOLOR_ARGB(255, 130, 225, 255), MText(MT_INST_OLD_FOUND));
            }
        } else if (m_instStep == 2) {
            const bool hasLocal = (m_instOpts.hackType == ANYLINK_HACK_RGH && m_instEnv.localRghFound) ||
                                  (m_instOpts.hackType == ANYLINK_HACK_ABADAVATAR && m_instEnv.localXeFound) ||
                                  (m_instOpts.hackType == ANYLINK_HACK_PEERPRESSURE && m_instEnv.localPpFound);
            char srcBadge[128];
            if (m_instOpts.sourceMode == ANYLINK_SRC_ONLINE) {
                _snprintf(srcBadge, sizeof(srcBadge) - 1u, "%s", MText(MT_INST_SRC_ONLINE));
            } else {
                _snprintf(srcBadge, sizeof(srcBadge) - 1u, "%s (%s)", MText(MT_INST_SRC_LOCAL),
                          hasLocal ? "OK" : "--");
            }
            srcBadge[sizeof(srcBadge) - 1u] = '\0';

            char drvBadge[48];
            _snprintf(drvBadge, sizeof(drvBadge) - 1u, "%s (%s)",
                      m_instOpts.driveMode == ANYLINK_DRIVE_HDD1 ? "Hdd1:" : "Usb0:",
                      (m_instOpts.driveMode == ANYLINK_DRIVE_HDD1 ? m_instEnv.hddAvailable : m_instEnv.usbAvailable)
                          ? "OK" : "N/A");
            drvBadge[sizeof(drvBadge) - 1u] = '\0';

            const char* labels[5] = {
                MText(MT_INST_SRC),
                MText(MT_INST_DRIVE),
                MText(MT_SET_ROW_DASH),
                MText(MT_INST_USB_ETH),
                MText(MT_INST_NEXT)
            };
            const char* badges[5] = {
                srcBadge,
                drvBadge,
                DashLabel(m_instOpts.dash),
                m_instOpts.enableUsbEth ? MText(MT_ON) : MText(MT_OFF),
                "[A] ->"
            };
            const float rStep = bodyH / 5.0f;
            const float rH = rStep * 0.82f;
            for (int i = 0; i < 5; ++i) {
                DrawMenuRow(boxX, bodyY + rStep * static_cast<float>(i), boxW, rH,
                            labels[i], badges[i], m_instCursor == i, m_instCursor == i ? 1.0f : 0.0f);
            }
        } else if (m_instStep == 3) {
            // Vista previa proporcional de launch.ini / pploader.ini (56% arriba, 44% controles abajo)
            const float gapMid = ClampF(8.0f * u, 5.0f, 12.0f);
            const float prevH = bodyH * 0.56f;
            const float ctrlAreaH = bodyH - prevH - gapMid;
            m_ui.DrawBeveledPanel(boxX, bodyY, boxW, prevH, 8.0f * u, 8.0f * u,
                                        D3DCOLOR_ARGB(205, 6, 28, 10), D3DCOLOR_ARGB(225, 3, 16, 6),
                                        g_colPanelEdge, g_colPanelSheen);
            const float innerPad = ClampF(8.0f * u, 5.0f, 12.0f);
            const float lineSlotH = (prevH - 2.0f * innerPad) / 7.0f; // 1 header + 5 slots + 1 aviso
            const float slotSc = ClampF(lineSlotH / 12.5f, 0.92f, 1.75f);
            const float slotMinSc = ClampF(slotSc * 0.78f, 0.80f, 1.35f);

            char hdr[280];
            if (m_instEnv.slots.hasDefault) {
                const char* base = m_instEnv.slots.defaultPath;
                const char* sep1 = strrchr(base, '\\');
                const char* sep2 = strrchr(base, '/');
                const char* sep = (sep1 && sep2) ? (sep1 > sep2 ? sep1 : sep2) : (sep1 ? sep1 : sep2);
                if (sep && sep[1] != '\0') base = sep + 1;
                _snprintf(hdr, sizeof(hdr) - 1u, "INI: %s  [Default=%s]", m_instEnv.iniPath, base);
            } else {
                _snprintf(hdr, sizeof(hdr) - 1u, "INI: %s", m_instEnv.iniPath);
            }
            hdr[sizeof(hdr) - 1u] = '\0';
            m_ui.DrawTextFitted(boxX + 10.0f * u, bodyY + innerPad, boxW - 20.0f * u,
                                      slotSc, slotMinSc, g_colLimeTop, hdr);

            // #64: pploader.ini usa [Plugins] / Plugin1..5 como launch.ini; se
            // muestran los mismos 5 slots (thermal-manager, xbdm... visibles).
            {
                for (int s = 0; s < 5; ++s) {
                    const LaunchIniSlotInfo& si = m_instEnv.slots.slots[s];
                    char line[440];
                    D3DCOLOR col = g_colTextLight;
                    if (si.isEmpty) {
                        _snprintf(line, sizeof(line) - 1u, "plugin%d = (%s)", s + 1, MText(MT_INST_SLOT_FREE));
                        col = D3DCOLOR_ARGB(255, 115, 245, 115);
                    } else if (si.isAnyLink) {
                        _snprintf(line, sizeof(line) - 1u, "plugin%d = %s [ANYLINK]", s + 1, si.value);
                        col = D3DCOLOR_ARGB(255, 110, 205, 255);
                    } else if (si.row) {
                        static const ManagerText kWhat[4] = {
                            MT_INST_SLOT_CONFLICT, MT_INST_SLOT_WARN, MT_INST_SLOT_YIELD, MT_INST_SLOT_OK
                        };
                        const char* box = !InstSlotRemovable(s) ? "" :
                                          (m_instOpts.removeSlots & (1u << s)) != 0u ? "[X] " : "[  ] ";
                        _snprintf(line, sizeof(line) - 1u, "%splugin%d = %s [%s: %s]", box,
                                  s + 1, si.value, MText(kWhat[si.row->action & 3]), si.row->label);
                        col = si.isConflict ? D3DCOLOR_ARGB(255, 255, 125, 105)
                            : si.row->action == PA_WARN ? D3DCOLOR_ARGB(255, 255, 210, 130) : g_colTextLight;
                    } else {
                        _snprintf(line, sizeof(line) - 1u, "plugin%d = %s", s + 1, si.value);
                        col = g_colTextDim;
                    }
                    line[sizeof(line) - 1u] = '\0';
                    if (m_ui.Flow()) {
                        CompactFlow::Get().Row(line, NULL, m_instCursor == s + 3, col);
                        continue;
                    }
                    const float rowY = bodyY + innerPad + lineSlotH * static_cast<float>(s + 1);
                    if (si.isConflict) {
                        m_ui.DrawRectSolid(boxX + 6.0f * u, rowY - 1.0f,
                                                 boxW - 12.0f * u, lineSlotH - 1.0f,
                                                 D3DCOLOR_ARGB(145, 145, 18, 18));
                        m_ui.DrawLine2D(boxX + 8.0f * u, rowY + lineSlotH - 2.0f,
                                              boxX + boxW - 8.0f * u, rowY + lineSlotH - 2.0f,
                                              D3DCOLOR_ARGB(255, 255, 72, 62),
                                              D3DCOLOR_ARGB(255, 255, 72, 62));
                    }
                    if (m_instCursor == s + 3) {
                        m_ui.DrawRectSolid(boxX + 6.0f * u, rowY - 1.0f, boxW - 12.0f * u, lineSlotH - 1.0f,
                                                 D3DCOLOR_ARGB(120, 120, 230, 90));
                    }
                    m_ui.DrawTextFitted(boxX + 10.0f * u, rowY + 1.0f,
                                              boxW - 20.0f * u, slotSc, slotMinSc, col, line);
                }
            }
            const float noteY = bodyY + innerPad + lineSlotH * 6.05f;
            if (m_instEnv.totalConflicts > 0) {
                m_ui.DrawTextFitted(boxX + 10.0f * u, noteY, boxW - 20.0f * u,
                                          slotSc * 0.95f, slotMinSc, D3DCOLOR_ARGB(255, 255, 165, 115),
                                          MText(MT_INST_CONFLICTS_FOUND));
            } else if (m_instEnv.usbIniHidesHdd) {
                m_ui.DrawTextFitted(boxX + 10.0f * u, noteY, boxW - 20.0f * u,
                                          slotSc * 0.95f, slotMinSc, D3DCOLOR_ARGB(255, 255, 210, 130),
                                          MText(MT_INST_USB_INI));
            } else if (m_instEnv.oldAnyLinkFound) {
                m_ui.DrawTextFitted(boxX + 10.0f * u, noteY, boxW - 20.0f * u,
                                          slotSc * 0.95f, slotMinSc, D3DCOLOR_ARGB(255, 130, 225, 255),
                                          MText(MT_INST_OLD_FOUND));
            }

            char slotBadge[80];
            if (m_instOpts.hackType == ANYLINK_HACK_PEERPRESSURE) {
                _snprintf(slotBadge, sizeof(slotBadge) - 1u, "pploader.ini");
            } else if (m_instOpts.pluginSlot == 0) {
                _snprintf(slotBadge, sizeof(slotBadge) - 1u, "%s", MText(MT_INST_SLOT_AUTO));
            } else {
                _snprintf(slotBadge, sizeof(slotBadge) - 1u, "plugin%d", m_instOpts.pluginSlot);
            }
            slotBadge[sizeof(slotBadge) - 1u] = '\0';

            int chosen = 0;
            for (int s = 0; s < 5; ++s) chosen += static_cast<int>((m_instOpts.removeSlots >> s) & 1u);
            char removeBadge[16];
            _snprintf(removeBadge, sizeof(removeBadge) - 1u, "%d", chosen);
            removeBadge[sizeof(removeBadge) - 1u] = '\0';

            const float ctrlY = bodyY + prevH + gapMid;
            const float rStep = ctrlAreaH / 3.0f;
            const float rH = rStep * 0.84f;
            DrawMenuRow(boxX, ctrlY, boxW, rH, MText(MT_INST_SLOT_LABEL), slotBadge,
                        m_instCursor == 0, m_instCursor == 0 ? 1.0f : 0.0f);
            DrawMenuRow(boxX, ctrlY + rStep, boxW, rH, MText(MT_INST_RM_CONFLICTS),
                        removeBadge,
                        m_instCursor == 1, m_instCursor == 1 ? 1.0f : 0.0f);
            DrawMenuRow(boxX, ctrlY + rStep * 2.0f, boxW, rH, MText(MT_INST_START_BTN), "[A]",
                        m_instCursor == 2, m_instCursor == 2 ? 1.0f : 0.0f);
        } else {
            // Paso 5/5: Progreso y resumen final proporcional
            AnyLinkInstallerSnapshot st;
            AnyLinkInstaller_GetSnapshot(st);
            m_ui.DrawBeveledPanel(boxX, bodyY, boxW, bodyH, 10.0f * u, 10.0f * u,
                                        D3DCOLOR_ARGB(205, 6, 30, 10), D3DCOLOR_ARGB(225, 3, 18, 6),
                                        g_colPanelEdge, g_colPanelSheen);
            const float tx = boxX + ClampF(16.0f * u, 10.0f, 22.0f);
            const float tw = boxW - ClampF(32.0f * u, 20.0f, 44.0f);
            float y = bodyY + bodyH * 0.06f;

            m_ui.DrawTextFitted(tx, y, tw, titleSc, minSc, g_colLimeTop,
                                      st.state == ANYLINK_INSTALL_ERROR ? MText(MT_ERROR_WORD) : st.stepText);
            y += bodyH * 0.14f;
            D3DCOLOR msgCol = g_colTextLight;
            if (st.state == ANYLINK_INSTALL_ERROR) msgCol = D3DCOLOR_ARGB(255, 255, 110, 90);
            else if (st.state == ANYLINK_INSTALL_DONE_REBOOT) msgCol = D3DCOLOR_ARGB(255, 130, 255, 130);
            m_ui.DrawTextWrapped(tx, y, tw, bodySc, bodySc * 11.0f, msgCol, st.message, 4);
            y = bodyY + bodyH * 0.56f;

            const float pctW = ClampF(78.0f * u, 52.0f, 96.0f);
            const float barW = tw - pctW - 8.0f;
            const float barH = ClampF(16.0f * u, 12.0f, 20.0f);
            m_ui.DrawRectSolid(tx, y, barW, barH, D3DCOLOR_ARGB(255, 12, 38, 18));
            m_ui.FlowBar(st.progress, st.state == ANYLINK_INSTALL_ERROR ? D3DCOLOR_ARGB(255, 220, 65, 45) : D3DCOLOR_ARGB(255, 80, 215, 70));
            const float fillW = barW * static_cast<float>(st.progress % 101u) / 100.0f;
            if (fillW > 0.0f) {
                m_ui.DrawRectSolid(tx, y, fillW, barH,
                                         st.state == ANYLINK_INSTALL_ERROR
                                             ? D3DCOLOR_ARGB(255, 220, 65, 45)
                                             : D3DCOLOR_ARGB(255, 80, 215, 70));
            }
            char pctBuf[24];
            _snprintf(pctBuf, sizeof(pctBuf) - 1u, "%lu%%", st.progress);
            pctBuf[sizeof(pctBuf) - 1u] = '\0';
            m_ui.DrawTextFitted(tx + barW + 8.0f, y - 1.0f, pctW, bodySc, minSc, g_colTextLight, pctBuf);
            y = bodyY + bodyH * 0.72f;

            if (st.pluginDest[0] != '\0') {
                char p1[300], p2[300];
                _snprintf(p1, sizeof(p1) - 1u, "PLUGIN: %s", st.pluginDest); p1[sizeof(p1) - 1u] = '\0';
                _snprintf(p2, sizeof(p2) - 1u, "INI: %s (-%d)",
                          st.iniDest, st.conflictsRemoved);
                p2[sizeof(p2) - 1u] = '\0';
                m_ui.DrawTextFitted(tx, y, tw, bodySc * 0.90f, minSc, g_colTextDim, p1);
                m_ui.DrawTextFitted(tx, y + bodyH * 0.12f, tw, bodySc * 0.90f, minSc, g_colTextDim, p2);
            }
        }
    }

    void RenderSubFirmware(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        AnyLinkFirmwareSnapshot fs;
        AnyLinkFirmware_GetSnapshot(fs);
        char msgText[512];
        if (fs.state == ANYLINK_FIRMWARE_DONE_REBOOT && !m_fwVerifyTriggered) {
            m_fwVerifyTriggered = true;
            VerifyFirmwareWithPlugin(false);
        }

        char l1[400], l2[440], l3[600], l4[160], l5[600];
        _snprintf(l1, sizeof(l1) - 1, "%s", MText(MT_FWS_SOURCE));
        if (fs.versionText[0]) {
            _snprintf(l2, sizeof(l2) - 1, "PACK: v%s | %s: %lu",
                      fs.versionText, MText(MT_FWS_FILES), fs.fileCount);
        } else if (m_fwPluginChecked) {
            _snprintf(l2, sizeof(l2) - 1, "LOCAL %s: %lu | rtl8761bu=%s",
                      MText(MT_FWS_FILES), m_fwLocalCount, m_fwLocalHasRtl ? "OK" : MText(MT_FWS_MISSING));
        } else {
            _snprintf(l2, sizeof(l2) - 1, "PACK: ---- | %s: ----", MText(MT_FWS_FILES));
        }
        const char* showDir = fs.firmwareDir[0] ? fs.firmwareDir
            : (m_fwLocalDir[0] ? m_fwLocalDir : "Apps\\AnyLink 360\\firmware");
        _snprintf(l3, sizeof(l3) - 1, "%s: %s", MText(MT_FWS_PATH), showDir);
        _snprintf(l4, sizeof(l4) - 1, "%s: %lu%%", MText(MT_PROGRESS), fs.progress);
        if (m_fwPluginChecked) {
            if (!m_attached) {
                _snprintf(l5, sizeof(l5) - 1, "%s", MText(MT_FWS_NOT_ACTIVE));
            } else if (m_fwPluginOk) {
                _snprintf(l5, sizeof(l5) - 1, "%s -> %s", MText(MT_FWS_DETECTED),
                          m_fwPluginPath[0] ? m_fwPluginPath : showDir);
            } else if (_stricmp(m_fwPluginPath, "sin adaptador") == 0) {
                _snprintf(l5, sizeof(l5) - 1, "%s", MText(MT_FWS_NO_ADAPTER));
            } else {
                _snprintf(l5, sizeof(l5) - 1, "%s (fwState=%u)", MText(MT_FWS_NOT_DETECTED),
                          static_cast<unsigned>(m_status.btDiagFirmwareState));
            }
        } else {
            _snprintf(l5, sizeof(l5) - 1, "%s", MText(MT_FWS_PRESS_X));
        }
        l1[sizeof(l1) - 1] = l2[sizeof(l2) - 1] = l3[sizeof(l3) - 1] = '\0';
        l4[sizeof(l4) - 1] = l5[sizeof(l5) - 1] = '\0';

        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float boxY = py + 64.0f * u;
        const float boxH = ph - 78.0f * u;
        m_ui.DrawBeveledPanel(boxX, boxY, boxW, boxH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(205, 6, 30, 10), D3DCOLOR_ARGB(225, 3, 18, 6),
                                    g_colPanelEdge, g_colPanelSheen);

        const float tx = boxX + 16.0f * u;
        const float tw = boxW - 32.0f * u;
        const float scale = ClampF(1.50f * u, 0.88f, 2.05f);
        float y = boxY + 12.0f * u;
        m_ui.DrawTextTruncated(tx, y, tw, scale, g_colTextLight, l1); y += 26.0f * u;
        m_ui.DrawTextTruncated(tx, y, tw, scale, g_colLimeTop, l2); y += 26.0f * u;
        m_ui.DrawTextTruncated(tx, y, tw, scale * 0.85f, g_colTextLight, l3); y += 26.0f * u;
        const D3DCOLOR plugCol = (!m_fwPluginChecked) ? g_colTextDim
            : (m_fwPluginOk ? D3DCOLOR_ARGB(255, 110, 245, 110) : D3DCOLOR_ARGB(255, 255, 145, 95));
        m_ui.DrawTextTruncated(tx, y, tw, scale * 0.85f, plugCol, l5); y += 28.0f * u;

        D3DCOLOR statusCol = g_colTextLight;
        if (fs.state == ANYLINK_FIRMWARE_ERROR) statusCol = D3DCOLOR_ARGB(255, 255, 110, 90);
        else if (fs.state == ANYLINK_FIRMWARE_DONE_REBOOT) statusCol = D3DCOLOR_ARGB(255, 255, 225, 110);

        m_ui.DrawTextWrapped(tx, y, tw, scale * 0.94f, scale * 10.5f, statusCol,
                                   fs.message[0] ? UiMsgText(fs.message, msgText, sizeof(msgText)) : MText(MT_FWS_PRESS_A),
                                   3);
        y += 86.0f * u;

        const float barX = tx;
        const float barY = y;
        const float barW = tw - 92.0f * u;
        const float barH = 14.0f * u;
        m_ui.DrawRectSolid(barX, barY, barW, barH, D3DCOLOR_ARGB(255, 12, 38, 18));
        m_ui.FlowBar(fs.progress, fs.state == ANYLINK_FIRMWARE_ERROR ? D3DCOLOR_ARGB(255, 220, 65, 45) : D3DCOLOR_ARGB(255, 80, 215, 70));
        float fillW = barW * static_cast<float>(fs.progress % 101u) / 100.0f;
        if (fillW > 0.0f) {
            m_ui.DrawRectSolid(barX, barY, fillW, barH,
                                     fs.state == ANYLINK_FIRMWARE_ERROR
                                         ? D3DCOLOR_ARGB(255, 220, 65, 45)
                                         : D3DCOLOR_ARGB(255, 80, 215, 70));
        }
        m_ui.DrawTextTruncated(barX + barW + 10.0f * u, barY - 2.0f * u, 82.0f * u,
                                     scale, g_colTextLight, l4);
        y += 32.0f * u;
        m_ui.DrawTextWrapped(tx, y, tw, scale * 0.76f, scale * 9.0f, g_colTextDim,
                                   MText(MT_FWS_REDIST),
                                   2);
    }

    void RenderSubConfig(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const int cfgCount = CfgItemCount();
        // Como mucho 11 filas a la vez para que se lean a 480p.
        const int rowCount = (cfgCount > 11) ? 11 : cfgCount;
        if (m_cfgCursor < m_cfgScroll) m_cfgScroll = m_cfgCursor;
        if (m_cfgCursor >= m_cfgScroll + rowCount) m_cfgScroll = m_cfgCursor - rowCount + 1;
        if (m_cfgScroll > cfgCount - rowCount) m_cfgScroll = cfgCount - rowCount;
        if (m_cfgScroll < 0) m_cfgScroll = 0;
        float rowsTop = py + 72.0f * u;
        float rowsH   = ph - 90.0f * u;
        float rowStep = rowsH / static_cast<float>(rowCount);
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        const char* themeNames[5] = {
            MText(MT_THEME_GREEN),
            MText(MT_THEME_BLUE),
            MText(MT_THEME_RED),
            MText(MT_THEME_ORANGE),
            MText(MT_THEME_PURPLE)
        };
        char langTxt[64];
        _snprintf(langTxt, sizeof(langTxt) - 1, "%s (%s)", MLangName(m_lang), MLangCode(m_lang));
        langTxt[sizeof(langTxt) - 1] = '\0';

        const bool confirmPending = (m_factoryConfirmTick != 0u) && ((AnyLink_NowMs() - m_factoryConfirmTick) < 4000u);
        const char* advancedTxt = m_advancedMode ? MText(MT_ON) : MText(MT_OFF);

        int first = m_cfgScroll, shown = rowCount;
        CompactFlow::Get().List(m_cfgCursor, cfgCount, first, shown);
        for (int v = first; v < first + shown; ++v) {
            const CfgItemId item = CfgItemAt(v);
            const char* label = "";
            const char* badge = "";
            switch (item) {
                case CFG_SAVE:
                    label = MText(MT_CFG_SAVE);
                    badge = MText(MT_CFG_SAVE_HINT);
                    break;
                case CFG_RECONNECT:
                    label = MText(MT_CFG_RECONNECT);
                    badge = m_status.lastTargetMac[0] ? m_status.lastTargetMac : MText(MT_NONE);
                    break;
                case CFG_FORGET:
                    label = MText(MT_CFG_FORGET);
                    badge = m_status.lastTargetMac[0] ? "[LINK KEY]" : MText(MT_NONE);
                    break;
                case CFG_IPC:
                    label = MText(MT_CFG_IPC);
                    badge = m_attached ? "IPC v3.1 OK" : MText(MT_OFF);
                    break;
                case CFG_LANG:
                    label = MText(MT_LANGUAGE);
                    badge = langTxt;
                    break;
                case CFG_KEYBOARD:
                    label = MText(MT_CFG_KEYBOARD);
                    badge = MText(m_kbConsole ? MT_OSK_SYSTEM : MT_OSK_OWN);
                    break;
                case CFG_ASPECT:
                    label = MText(MT_CFG_SCREEN_SHAPE);
                    badge = AspectText(m_aspectPref);
                    break;
                case CFG_TEXT_SIZE:
                    label = MText(MT_CFG_TEXT_SIZE);
                    badge = MText(m_largeText ? MT_TEXT_LARGE : MT_TEXT_NORMAL);
                    break;
                case CFG_SOUNDS:
                    label = MText(MT_CFG_SOUNDS);
                    badge = m_soundsOn ? MText(MT_ON) : MText(MT_OFF);
                    break;
                case CFG_SOUND_VOLUME: {
                    label = MText(MT_CFG_SOUND_VOLUME);
                    static char soundTxt[32];
                    _snprintf(soundTxt, sizeof(soundTxt) - 1, "%d%%", m_soundVolume);
                    soundTxt[sizeof(soundTxt) - 1] = '\0';
                    badge = soundTxt;
                    break;
                }
                case CFG_THEME:
                    label = MText(MT_THEME);
                    badge = themeNames[m_theme % 5];
                    break;
                case CFG_VIBRATION: {
                    label = MText(MT_VIBRATION);
                    static char vibTxt[32];
                    _snprintf(vibTxt, sizeof(vibTxt) - 1, "%d%%", m_vibrationScale);
                    vibTxt[sizeof(vibTxt) - 1] = '\0';
                    badge = vibTxt;
                    break;
                }
                case CFG_IMPULSE:
                    label = MText(MT_IMPULSE);
                    badge = m_impulseTriggers ? MText(MT_ON) : MText(MT_OFF);
                    break;
                case CFG_ADVANCED:
                    label = MText(MT_ADVANCED_MODE);
                    badge = advancedTxt;
                    break;
                case CFG_DS4_AUDIO:
                    label = MText(MT_DS4_AUDIO);
                    badge = m_ds4Audio ? MText(MT_ON) : MText(MT_OFF);
                    break;
                case CFG_USB_ETH: {
                    label = "USB ETHERNET (17559)";
                    static char ethBadge[80];
                    const char* stateTxt = (m_usbEnetStatus.configured != 0u) ? MText(MT_ON) : MText(MT_OFF);
                    if (m_usbEnetStatus.restartRequired != 0u) {
                        _snprintf(ethBadge, sizeof(ethBadge) - 1u, "%s *%s*",
                                  stateTxt, MText(MT_RESTART_WORD));
                    } else {
                        _snprintf(ethBadge, sizeof(ethBadge) - 1u, "%s", stateTxt);
                    }
                    ethBadge[sizeof(ethBadge) - 1u] = '\0';
                    badge = ethBadge;
                    break;
                }
                case CFG_CLOUD_GAMING:
                    label = MText(MT_CLOUD_MODE_LABEL);
                    badge = m_cloudState != 0ul ? MText(CloudScreen::ModeText(m_cloudState)) : m_cloudRestartPending
                        ? MText(MT_CLOUD_MODE_RESTART)
                        : (m_cloudGamingMode ? MText(MT_ON) : MText(MT_OFF));
                    break;
                case CFG_CLOUD_EXIT_FIX:
                    label = MText(MT_CLOUD_EXIT_FIX_LABEL);
                    badge = m_cloudExitFix ? MText(MT_ON) : MText(MT_OFF);
                    break;
                case CFG_FACTORY:
                    label = MText(MT_CFG_FACTORY_RESET);
                    badge = confirmPending ? MText(MT_CONFIRM_A) : MText(MT_ALL_BT);
                    break;
                case CFG_INSTALLER:
                    label = MText(MT_INST_MENU_ITEM);
                    {
                        static char wizardBadge[32];
                        _snprintf(wizardBadge, sizeof(wizardBadge) - 1u, "v%s",
                                  ANYLINK_RELEASE_VERSION_STR);
                        wizardBadge[sizeof(wizardBadge) - 1u] = '\0';
                        badge = wizardBadge;
                    }
                    break;
                case CFG_UPDATE: {
                    label = MText(MT_CFG_UPDATE);
                    AnyLinkUpdateSnapshot us;
                    AnyLinkUpdate_GetSnapshot(us);
                    static char updBadge[64];
                    if (us.state == ANYLINK_UPDATE_CHECKING ||
                        us.state == ANYLINK_UPDATE_DOWNLOADING ||
                        us.state == ANYLINK_UPDATE_VERIFYING ||
                        us.state == ANYLINK_UPDATE_INSTALLING) {
                        _snprintf(updBadge, sizeof(updBadge) - 1, "%lu%%", us.progress);
                    } else if (us.state == ANYLINK_UPDATE_READY) {
                        _snprintf(updBadge, sizeof(updBadge) - 1, "%s", MText(MT_RESTARTING));
                    } else if (us.state == ANYLINK_UPDATE_DONE_REBOOT) {
                        _snprintf(updBadge, sizeof(updBadge) - 1, "%s", MText(MT_RESTART_WORD));
                    } else if (us.state == ANYLINK_UPDATE_ERROR) {
                        _snprintf(updBadge, sizeof(updBadge) - 1, "%s", MText(MT_ERROR_WORD));
                    } else if (us.state == ANYLINK_UPDATE_UP_TO_DATE) {
                        _snprintf(updBadge, sizeof(updBadge) - 1, "OK");
                    } else {
                        _snprintf(updBadge, sizeof(updBadge) - 1, "GITHUB");
                    }
                    updBadge[sizeof(updBadge) - 1] = '\0';
                    badge = updBadge;
                    break;
                }
                case CFG_FIRMWARE: {
                    label = MText(MT_CFG_FIRMWARE);
                    AnyLinkFirmwareSnapshot fw;
                    AnyLinkFirmware_GetSnapshot(fw);
                    static char fwBadge[64];
                    if (fw.state == ANYLINK_FIRMWARE_CHECKING ||
                        fw.state == ANYLINK_FIRMWARE_DOWNLOADING ||
                        fw.state == ANYLINK_FIRMWARE_VERIFYING ||
                        fw.state == ANYLINK_FIRMWARE_INSTALLING) {
                        _snprintf(fwBadge, sizeof(fwBadge) - 1, "%lu%%", fw.progress);
                    } else if (fw.state == ANYLINK_FIRMWARE_DONE_REBOOT) {
                        _snprintf(fwBadge, sizeof(fwBadge) - 1, "%s", MText(MT_RESTART_WORD));
                    } else if (fw.state == ANYLINK_FIRMWARE_ERROR) {
                        _snprintf(fwBadge, sizeof(fwBadge) - 1, "%s", MText(MT_ERROR_WORD));
                    } else if (fw.versionText[0]) {
                        _snprintf(fwBadge, sizeof(fwBadge) - 1, "v%s", fw.versionText);
                    } else {
                        _snprintf(fwBadge, sizeof(fwBadge) - 1, "GITHUB");
                    }
                    fwBadge[sizeof(fwBadge) - 1] = '\0';
                    badge = fwBadge;
                    break;
                }
                case CFG_REPAIR:
                    label = MText(MT_CFG_REPAIR);
                    badge = MText(MT_PRESS_A);
                    break;
                case CFG_DEVICES:
                    label = MText(MT_DV_TITLE);
                    badge = MText(MT_PRESS_A);
                    break;
                case CFG_PLUGINS:
                    label = MText(MT_PL_TITLE);
                    badge = MText(MT_PRESS_A);
                    break;
                case CFG_BACKUP:
                    label = MText(MT_BK_TITLE);
                    badge = MText(MT_PRESS_A);
                    break;
                case CFG_REPORT:
                    label = MText(MT_REPORT_TITLE);
                    badge = MText(MT_PRESS_A);
                    break;
                case CFG_UPDATE_CHECK:
                    label = MText(MT_CFG_UPDATE_CHECK);
                    badge = m_flags[ANYLINK_FLAG_MANAGER_UPDATE_CHECK] ? MText(MT_ON) : MText(MT_OFF);
                    break;
                case CFG_ADV_HDR:
                    label = MText(MT_CFG_ADV_HDR);
                    badge = MText(MT_PRESS_A);
                    break;
                case CFG_EXIT_DASH:
                    label = MText(MT_CFG_EXIT_DASH);
                    badge = DashLabel(m_exitDash);
                    break;
                case CFG_EXIT:
                    label = MText(MT_CFG_EXIT);
                    badge = MText(MT_PRESS_A);
                    break;
            }
            DrawMenuRow(rowX, rowsTop + rowStep * static_cast<float>(v - first), rowW, rowH,
                        label, badge, m_cfgCursor == v, EaseOutCubic(m_rowLerp[v]));
        }
    }
    const char* RemapNameForLayout(int t, PadDiagramLayout layout) const {
        static const char* const kXbox[17] = {
            NULL, NULL, NULL, NULL,
            "START", "BACK", "L3", "R3", "LB", "RB", "A", "B", "X", "Y",
            "GUIDE", "LT", "RT"
        };
        static const char* const kPlay[17] = {
            NULL, NULL, NULL, NULL,
            "OPTIONS", "SHARE", "L3", "R3", "L1", "R1", "CROSS", "CIRCLE",
            "SQUARE", "TRIANGLE", "PS", "L2", "R2"
        };
        static const char* const kSwitch[17] = {
            NULL, NULL, NULL, NULL,
            "+", "-", "L3", "R3", "L", "R", "A", "B", "X", "Y",
            "HOME", "ZL", "ZR"
        };
        static const char* const kGameCube[17] = {
            NULL, NULL, NULL, NULL,
            "START", "-", "L3", "R3", "L", "Z", "A", "B", "X", "Y",
            "-", "L-ANALOG", "R-ANALOG"
        };
        static const char* const kWiiRemote[17] = {
            NULL, NULL, NULL, NULL,
            "+", "-", "-", "-", "C (Nunchuk)", "Z (Nunchuk)",
            "A", "B", "1", "2", "HOME", "-", "-"
        };
        static const ManagerText kDpad[4] = { MT_DPAD_UP, MT_DPAD_DOWN, MT_DPAD_LEFT, MT_DPAD_RIGHT };
        if (t < 0 || t >= 17) return "?";
        if (t < 4) return MText(kDpad[t]);
        switch (layout) {
            case PAD_LAYOUT_PLAYSTATION:
            case PAD_LAYOUT_PLAYSTATION4:
            case PAD_LAYOUT_PLAYSTATION5:
                return kPlay[t];
            case PAD_LAYOUT_SWITCH:
            case PAD_LAYOUT_NINTENDO_CLASSIC:
                return kSwitch[t];
            case PAD_LAYOUT_GAMECUBE:
                return kGameCube[t];
            case PAD_LAYOUT_WIIMOTE:
                return kWiiRemote[t];
            default:
                return kXbox[t];
        }
    }

    const char* RemapName(int t) const {
        return RemapNameForLayout(t, LayoutFromSlot(FirstControllerSlot()));
    }

    static const char* KbmActionName(int a) {
        const char* const kNames[17] = {
            "A", "B", "X", "Y", "LB", "RB", "LT", "RT", "BACK", "START", "L3", "R3",
            MText(MT_DIR_UP), MText(MT_DIR_DOWN), MText(MT_DIR_LEFT), MText(MT_DIR_RIGHT), MText(MT_GUIDE_BTN)
        };
        return (a >= 0 && a < 17) ? kNames[a] : "?";
    }

    static const char* KbmKeyName(unsigned int usage) {
        static char buf[14];
        switch (usage) {
            case 0x00: return "---";
            case 0xE0: return "LCTRL";
            case 0xE1: return "LSHIFT";
            case 0xE2: return "LALT";
            case 0xE3: return "LGUI";
            case 0xE4: return "RCTRL";
            case 0xE5: return "RSHIFT";
            case 0xE6: return "RALT";
            case 0xE7: return "RGUI";
            case 0x28: return "ENTER";
            case 0x29: return "ESC";
            case 0x2A: return "BKSP";
            case 0x2B: return "TAB";
            case 0x2C: return MText(MT_KEY_SPACE);
            case 0x4F: return MText(MT_DIR_RIGHT);
            case 0x50: return MText(MT_DIR_LEFT);
            case 0x51: return MText(MT_DIR_DOWN);
            case 0x52: return MText(MT_DIR_UP);
            default: break;
        }
        if (usage >= 0x04u && usage <= 0x1Du) {
            buf[0] = static_cast<char>('A' + (usage - 0x04u));
            buf[1] = '\0';
            return buf;
        }
        if (usage >= 0x1Eu && usage <= 0x26u) {
            buf[0] = static_cast<char>('1' + (usage - 0x1Eu));
            buf[1] = '\0';
            return buf;
        }
        if (usage == 0x27u) return "0";
        if (usage >= 0x3Au && usage <= 0x45u) {
            _snprintf(buf, sizeof(buf) - 1, "F%u", usage - 0x3Au + 1u);
            buf[sizeof(buf) - 1] = '\0';
            return buf;
        }
        _snprintf(buf, sizeof(buf) - 1, "K%02X", usage);
        buf[sizeof(buf) - 1] = '\0';
        return buf;
    }

    static const char* KbmPresetNameUi(unsigned int p) {
        switch (p) {
            case 0u: return "Xenia Default";
            case 1u: return MText(MT_PRESET_SHOOTER);
            case 2u: return MText(MT_PRESET_CLASSIC);
            default: return MText(MT_PRESET_CUSTOM);
        }
    }

    unsigned int KbmTargetTitleId() const {
        if (m_kbmTargetCount <= 0 || m_kbmTargetCursor < 0 ||
            m_kbmTargetCursor >= m_kbmTargetCount) return 0u;
        return m_kbmTargets[m_kbmTargetCursor];
    }

    const char* KbmProfileNameFor(unsigned int titleId) const {
        for (int i = 0; i < m_kbmProfileCount; ++i) {
            if (m_kbmProfiles[i].titleId == titleId) return m_kbmProfiles[i].name;
        }
        return NULL;
    }

    void RefreshKbmProfiles() {
        const unsigned int prevTarget = KbmTargetTitleId();
        m_kbmProfileCount = 0;
        m_kbmTargetCount = 0;
        char text[2048];
        if (m_ipc.GetKbmProfiles(text, sizeof(text))) {
            const char* p = text;
            while (*p && m_kbmProfileCount < kKbmProfileUiMax) {
                const char* eol = strchr(p, '\n');
                const size_t len = eol ? static_cast<size_t>(eol - p) : strlen(p);
                char line[128];
                size_t n = (len < sizeof(line) - 1u) ? len : sizeof(line) - 1u;
                memcpy(line, p, n); line[n] = '\0';
                unsigned int id = 0, preset = 0;
                char name[24];
                name[0] = '\0';
                if (sscanf(line, "0x%x|%23[^|]|%u", &id, name, &preset) >= 2 && id != 0u) {
                    KbmProfileUi& pr = m_kbmProfiles[m_kbmProfileCount++];
                    pr.titleId = id;
                    pr.preset = preset;
                    _snprintf(pr.name, sizeof(pr.name) - 1u, "%s", name);
                    pr.name[sizeof(pr.name) - 1u] = '\0';
                }
                if (!eol) break;
                p = eol + 1;
            }
        }
        auto addTarget = [&](unsigned int id) {
            if (id == 0u) return;
            for (int i = 0; i < m_kbmTargetCount; ++i) if (m_kbmTargets[i] == id) return;
            if (m_kbmTargetCount < kKbmTargetMax) m_kbmTargets[m_kbmTargetCount++] = id;
        };
        unsigned long current = 0;
        if (m_ipc.GetCurrentTitleId(current)) addTarget(static_cast<unsigned int>(current));
        addTarget(m_hidStatus.kbmActiveTitleId);
        for (int i = 0; i < m_kbmProfileCount; ++i) addTarget(m_kbmProfiles[i].titleId);
        if (strlen(text) > 0u) {
            // GetSeenTitles reutiliza el buffer de texto.
        }
        if (m_ipc.GetSeenTitles(text, sizeof(text))) {
            const char* p = text;
            while (*p) {
                const char* eol = strchr(p, '\n');
                const size_t len = eol ? static_cast<size_t>(eol - p) : strlen(p);
                char line[32];
                size_t n = (len < sizeof(line) - 1u) ? len : sizeof(line) - 1u;
                memcpy(line, p, n); line[n] = '\0';
                unsigned int id = 0;
                if (sscanf(line, "0x%x", &id) == 1) addTarget(id);
                if (!eol) break;
                p = eol + 1;
            }
        }
        if (m_kbmTargetCount == 0) {
            m_kbmTargetCursor = 0;
            return;
        }
        int found = 0;
        for (int i = 0; i < m_kbmTargetCount; ++i) {
            if (m_kbmTargets[i] == prevTarget) { found = i; break; }
        }
        m_kbmTargetCursor = found;
    }

    void StartKbmWizard(bool mouse) {
        m_kbmWizard = mouse ? 2 : 1;
        m_kbmWizardStep = 0;
        m_kbmKeySeq = m_hidStatus.kbmKeySeq;
        m_kbmMouseSeq = m_hidStatus.kbmMouseSeq;
        m_kbmStepStart = AnyLink_NowMs();
        ShowToast(MText(mouse ? MT_KBM_PRESS_MOUSE : MT_KBM_PRESS_KEY));
    }

    void AdvanceKbmWizard() {
        const int total = (m_kbmWizard == 2) ? 12 : 17;
        ++m_kbmWizardStep;
        if (m_kbmWizardStep >= total) {
            m_kbmWizard = 0;
            ShowToast(MText(MT_WIZ_DONE));
            return;
        }
        m_kbmKeySeq = m_hidStatus.kbmKeySeq;
        m_kbmMouseSeq = m_hidStatus.kbmMouseSeq;
        m_kbmStepStart = AnyLink_NowMs();
    }

    void UpdateKbmWizard() {
        if (!m_kbmWizard) return;
        if (AnyLink_NowMs() - m_kbmStepStart > 8000u) {
            AdvanceKbmWizard();
            return;
        }
        if (m_kbmWizard == 1) {
            if (m_hidStatus.kbmKeySeq != m_kbmKeySeq) {
                const unsigned int key = m_hidStatus.kbmLastKey;
                if (key != 0u) {
                    m_ipc.SetKbmKey(static_cast<unsigned long>(m_kbmWizardStep), key);
                    AdvanceKbmWizard();
                } else {
                    m_kbmKeySeq = m_hidStatus.kbmKeySeq;
                }
            }
        } else {
            if (m_hidStatus.kbmMouseSeq != m_kbmMouseSeq) {
                const unsigned int btn = m_hidStatus.kbmLastMouse;
                if (btn != 0u) {
                    m_ipc.SetKbmMouse(static_cast<unsigned long>(m_kbmWizardStep), btn);
                    AdvanceKbmWizard();
                } else {
                    m_kbmMouseSeq = m_hidStatus.kbmMouseSeq;
                }
            }
        }
    }

    // ---------------------------------------------------------------- Mousehook
    enum MousehookRow {
        MHROW_ENABLE = 0, MHROW_SENS, MHROW_INVERT_X, MHROW_INVERT_Y, MHROW_TITLE, MHROW_CAMERA,
        MHROW_STATUS, MHROW_ANGLES, MHROW_REJECTED, MHROW_LAST_GAME, MHROW_LAST_ANGLES, MHROW_KBM,
        MHROW_LINES, MHROW_LAST_USE, MHROW_FILE, MHROW_IMPORT_USB, MHROW_IMPORT_HDD, MHROW_REFRESH,
        MHROW_BACK, MHROW_COUNT
    };
    static const int kMousehookVisible = 6;

    bool MousehookOk() const {
        return m_mousehookStatus.magic == ANYLINK_MOUSEHOOK_STATUS_MAGIC;
    }
    // Plugin de la fase 5 o posterior.
    bool MousehookExtended() const {
        return MousehookOk() && m_mousehookStatus.structSize >= sizeof(AnyLinkMousehookStatus);
    }

    // ---------------- Fase 6: volantes, guitarras, baterias y pedales ----------------
    enum PeriphRow {
        PROW_DEVICE = 0, PROW_TYPE, PROW_SCOPE, PROW_STEER, PROW_ACCEL, PROW_BRAKE, PROW_CLUTCH,
        PROW_CLUTCH_OUT, PROW_DEADZONE, PROW_SENS, PROW_GEAR_UP, PROW_GEAR_DOWN, PROW_SAVE,
        PROW_DELETE, PROW_COUNT
    };
    static const int kPeriphVisible = 7;

    void OpenPeriph() {
        m_screen = SCREEN_PERIPH;
        m_periphCursor = 0;
        m_periphScroll = 0;
        m_periphIndex = 0;
        m_periphScopeIndex = 0;
        m_periphCapRole = -1;
        m_periphGear = 0;
        m_periphDirty = false;
        RefreshTitleLists();
        PollPeriph();
    }

    // 0 = todos los juegos; el resto, los titulos que el plugin ha visto.
    unsigned long PeriphScope() const {
        if (m_periphScopeIndex <= 0 || m_periphScopeIndex > m_titleSeenCount) return 0u;
        return m_titleSeen[m_periphScopeIndex - 1];
    }

    void PollPeriph() {
        m_periphPollMs = AnyLink_NowMs();
        const unsigned short vid = m_periphEdit.vid, pid = m_periphEdit.pid;
        const unsigned int scope = static_cast<unsigned int>(PeriphScope());
        if (!m_ipc.QueryPeriph(static_cast<unsigned long>(m_periphIndex), scope, m_periphInfo)) return;
        if (m_periphIndex > 0 && m_periphIndex >= static_cast<int>(m_periphInfo.count)) {
            m_periphIndex = 0;
            return;
        }
        // Cambiar "guardar para" no descarta lo editado sin guardar.
        const bool changed = m_periphInfo.profile.vid != vid || m_periphInfo.profile.pid != pid;
        if (changed || !m_periphDirty) {
            m_periphEdit = m_periphInfo.profile;
            m_periphDirty = false;
        }
        if (changed) {
            m_periphCapRole = -1;
            m_periphGear = 0;
        }
    }

    bool PeriphReady() const {
        return m_periphInfo.magic == ANYLINK_PERIPH_MAGIC && m_periphInfo.count != 0u;
    }

    void UpdatePeriphCapture(const InputState& in) {
        if (AnyLink_NowMs() - m_periphPollMs >= 30u) PollPeriph();
        if (m_periphCapRole < 0 || !PeriphReady()) { m_periphCapRole = -1; return; }
        if (in.pressB) {
            m_periphCapRole = -1;
            ShowToast(MText(MT_WIZ_CANCELLED));
            return;
        }
        if (m_periphCapPhase == 1) PeriphCapture_Sample(m_periphCap, m_periphInfo.axisMask, m_periphInfo.axisValue);
        if (!in.pressA) return;
        if (m_periphCapPhase == 0) {
            PeriphCapture_Begin(m_periphCap, m_periphInfo.axisMask, m_periphInfo.axisValue,
                                m_periphInfo.axisLo, m_periphInfo.axisHi);
            m_periphCapPhase = 1;
            return;
        }
        AnyLinkPeriphAxis axis;
        memset(&axis, 0, sizeof(axis));
        if (PeriphCapture_Finish(m_periphCap, m_periphCapRole == ANYLINK_PERIPH_STEER, axis)) {
            m_periphEdit.axis[m_periphCapRole] = axis;
            m_periphDirty = true;
        } else {
            ShowToast(MText(MT_PERIPH_NO_MOVE));
        }
        m_periphCapRole = -1;
    }

    // Espera un boton fisico nuevo para subir (1) o bajar (2) marcha.
    void UpdatePeriphGear(const InputState& in) {
        if (AnyLink_NowMs() - m_periphPollMs >= 30u) PollPeriph();
        if (m_periphGear == 0) return;
        if (in.pressB || AnyLink_NowMs() - m_periphGearMs > 8000u || !PeriphReady()) {
            m_periphGear = 0;
            ShowToast(MText(MT_WIZ_CANCELLED));
            return;
        }
        const unsigned int pressed = m_periphInfo.rawButtons & ~m_periphGearBase;
        m_periphGearBase &= m_periphInfo.rawButtons;   // uno soltado vuelve a contar
        for (int bit = 0; bit < 32; ++bit) {
            if (!(pressed & (1u << bit))) continue;
            if (m_periphGear == 1) m_periphEdit.gearUp = static_cast<unsigned char>(bit + 1);
            else m_periphEdit.gearDown = static_cast<unsigned char>(bit + 1);
            m_periphDirty = true;
            m_periphGear = 0;
            return;
        }
    }

    void UpdatePeriph(const InputState& in) {
        if (m_periphCapRole >= 0) { UpdatePeriphCapture(in); return; }
        if (m_periphGear != 0) { UpdatePeriphGear(in); return; }
        if (AnyLink_NowMs() - m_periphPollMs >= 250u) PollPeriph();
        MoveListCursor(in, PROW_COUNT, kPeriphVisible, m_periphCursor, m_periphScroll);
        if (!PeriphReady()) return;
        const int step = in.left ? -1 : ((in.right || in.pressA) ? 1 : 0);
        AnyLinkPeriphProfile& p = m_periphEdit;
        const int role = m_periphCursor - PROW_STEER;

        if (m_periphCursor == PROW_DEVICE && step != 0) {
            const int n = static_cast<int>(m_periphInfo.count);
            m_periphIndex = (m_periphIndex + step + n) % n;
            m_periphDirty = false;
            PollPeriph();
        } else if (m_periphCursor == PROW_TYPE && step != 0) {
            const int n = HID_CLASS_COUNT + 1;
            p.cls = static_cast<unsigned char>((p.cls + step + n) % n);
            m_periphDirty = true;
        } else if (m_periphCursor == PROW_SCOPE && step != 0) {
            const int n = m_titleSeenCount + 1;
            m_periphScopeIndex = (m_periphScopeIndex + step + n) % n;
            PollPeriph();
        } else if (role >= 0 && role < ANYLINK_PERIPH_ROLES) {
            if (in.pressA) {
                m_periphCapRole = role;
                m_periphCapPhase = 0;
            } else if (in.pressX) {
                memset(&p.axis[role], 0, sizeof(p.axis[role]));
                m_periphDirty = true;
            }
        } else if (m_periphCursor == PROW_CLUTCH_OUT && step != 0) {
            p.clutchOut = static_cast<unsigned char>((p.clutchOut + step + 4) % 4);
            m_periphDirty = true;
        } else if (m_periphCursor == PROW_DEADZONE && step != 0) {
            const int v = static_cast<int>(p.deadzone) + step * (in.pressA ? 5 : 1);
            p.deadzone = static_cast<unsigned char>(v > PERIPH_DEADZONE_MAX ? 0 : (v < 0 ? 0 : v));
            m_periphDirty = true;
        } else if (m_periphCursor == PROW_SENS && step != 0) {
            int v = static_cast<int>(p.sensitivity) + step * (in.pressA ? 25 : 5);
            if (v > PERIPH_SENS_MAX) v = in.pressA ? PERIPH_SENS_MIN : PERIPH_SENS_MAX;
            if (v < PERIPH_SENS_MIN) v = PERIPH_SENS_MIN;
            p.sensitivity = static_cast<unsigned short>(v);
            m_periphDirty = true;
        } else if (m_periphCursor == PROW_GEAR_UP || m_periphCursor == PROW_GEAR_DOWN) {
            if (in.pressA) {
                m_periphGear = (m_periphCursor == PROW_GEAR_UP) ? 1 : 2;
                m_periphGearBase = m_periphInfo.rawButtons;
                m_periphGearMs = AnyLink_NowMs();
            } else if (in.pressX) {
                if (m_periphCursor == PROW_GEAR_UP) p.gearUp = 0;
                else p.gearDown = 0;
                m_periphDirty = true;
            }
        } else if (m_periphCursor == PROW_SAVE && in.pressA) {
            p.titleId = static_cast<unsigned int>(PeriphScope());
            if (m_ipc.ChangePeriph(ANYLINK_PERIPH_SET, p)) {
                m_periphDirty = false;
                ShowToast(MText(MT_TOAST_SAVED));
                PollPeriph();
            } else ShowToast(MText(MT_UNAVAILABLE));
        } else if (m_periphCursor == PROW_DELETE && in.pressA) {
            p.titleId = static_cast<unsigned int>(PeriphScope());
            if (m_ipc.ChangePeriph(ANYLINK_PERIPH_DELETE, p)) {
                m_periphDirty = false;
                ShowToast(MText(MT_PERIPH_DELETED));
                PollPeriph();
            } else ShowToast(MText(MT_UNAVAILABLE));
        }
    }

    static const char* PeriphAxisName(int axis) {
        const char* const kNames[HID_AXIS_COUNT] = {
            "X", "Y", "Z", "Rx", "Ry", "Rz", MText(MT_AXIS_SLIDER), MText(MT_AXIS_DIAL),
            MText(MT_PERIPH_STEER), MText(MT_PERIPH_ACCEL), MText(MT_PERIPH_BRAKE), MText(MT_PERIPH_CLUTCH)
        };
        return (axis >= 0 && axis < HID_AXIS_COUNT) ? kNames[axis] : "?";
    }

    static const char* PeriphClassName(unsigned int cls) {
        static const ManagerText kIds[HID_CLASS_COUNT] = {
            MT_PERIPH_GAMEPAD, MT_PERIPH_GUITAR, MT_PERIPH_DRUMS, MT_PERIPH_WHEEL, MT_PERIPH_PEDALS
        };
        return MText(kIds[cls < HID_CLASS_COUNT ? cls : 0]);
    }

    void RenderSubPeriph(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float areaTop = py + 68.0f * u;
        const float statusH = 108.0f * u;
        const float rowStep = (ph - 82.0f * u - statusH) / static_cast<float>(kPeriphVisible);
        const float scale = ClampF(1.45f * u, 0.85f, 2.0f);

        if (m_periphInfo.magic != ANYLINK_PERIPH_MAGIC) {
            m_ui.DrawTextFitted(boxX, areaTop, boxW, scale, scale * 0.6f, g_colTextDim, MText(MT_UNAVAILABLE));
            return;
        }
        if (m_periphInfo.count == 0u) {
            m_ui.DrawTextFitted(boxX, areaTop, boxW, scale, scale * 0.6f, g_colTextDim, MText(MT_PERIPH_NO_DEVICE));
            return;
        }
        const AnyLinkPeriphProfile& p = m_periphEdit;
        static const ManagerText kLabels[PROW_COUNT] = {
            MT_PERIPH_DEVICE, MT_PERIPH_TYPE, MT_PERIPH_SCOPE, MT_PERIPH_STEER, MT_PERIPH_ACCEL,
            MT_PERIPH_BRAKE, MT_PERIPH_CLUTCH, MT_PERIPH_CLUTCH_OUT, MT_PERIPH_DEADZONE, MT_PERIPH_SENS,
            MT_PERIPH_GEAR_UP, MT_PERIPH_GEAR_DOWN, MT_PERIPH_SAVE, MT_PERIPH_DELETE
        };
        int first = m_periphScroll, shown = kPeriphVisible;
        CompactFlow::Get().List(m_periphCursor, PROW_COUNT, first, shown);
        for (int i = 0; i < shown; ++i) {
            const int idx = first + i;
            if (idx >= PROW_COUNT) break;
            char badge[128];
            badge[0] = '\0';
            const int role = idx - PROW_STEER;
            if (idx == PROW_DEVICE) {
                _snprintf(badge, sizeof(badge) - 1, "%s %04X:%04X (%d/%u)",
                          m_periphInfo.transport == 2u ? "BT" : "USB", m_periphInfo.vid, m_periphInfo.pid,
                          m_periphIndex + 1, m_periphInfo.count);
            } else if (idx == PROW_TYPE) {
                if (p.cls == PERIPH_CLASS_AUTO) {
                    _snprintf(badge, sizeof(badge) - 1, "%s: %s", MText(MT_DEFAULT),
                              PeriphClassName(m_periphInfo.detectedClass));
                } else {
                    _snprintf(badge, sizeof(badge) - 1, "%s", PeriphClassName(p.cls - 1u));
                }
            } else if (idx == PROW_SCOPE) {
                if (PeriphScope() == 0u) _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PERIPH_ALL_GAMES));
                else _snprintf(badge, sizeof(badge) - 1, "0x%08X", static_cast<unsigned>(PeriphScope()));
            } else if (role >= 0 && role < ANYLINK_PERIPH_ROLES) {
                const AnyLinkPeriphAxis& a = p.axis[role];
                if (a.src == 0u) _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_DEFAULT));
                else _snprintf(badge, sizeof(badge) - 1, "%s  %d / %d / %d", PeriphAxisName(a.src - 1),
                               a.minV, a.center, a.maxV);
            } else if (idx == PROW_CLUTCH_OUT) {
                static const char* const kOut[4] = { "", "LY", "RX", "RY" };
                _snprintf(badge, sizeof(badge) - 1, "%s", p.clutchOut == 0u || p.clutchOut > 3u
                              ? MText(MT_NONE) : kOut[p.clutchOut]);
            } else if (idx == PROW_DEADZONE) {
                _snprintf(badge, sizeof(badge) - 1, "%u%%", static_cast<unsigned>(p.deadzone));
            } else if (idx == PROW_SENS) {
                _snprintf(badge, sizeof(badge) - 1, "%u%%", static_cast<unsigned>(p.sensitivity));
            } else if (idx == PROW_GEAR_UP || idx == PROW_GEAR_DOWN) {
                const unsigned b = (idx == PROW_GEAR_UP) ? p.gearUp : p.gearDown;
                if (b == 0u) _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_NONE));
                else _snprintf(badge, sizeof(badge) - 1, "B%u", b);
            } else if (idx == PROW_SAVE && m_periphDirty) {
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PERIPH_UNSAVED));
            }
            badge[sizeof(badge) - 1] = '\0';
            DrawMenuRow(boxX, areaTop + rowStep * static_cast<float>(i), boxW, rowStep * 0.84f,
                        MText(kLabels[idx]), badge, idx == m_periphCursor, EaseOutCubic(RowLerp(i)));
        }

        // Panel inferior: instruccion del paso y ejes en vivo.
        const float statusY = py + ph - statusH - 8.0f * u;
        m_ui.DrawBeveledPanel(boxX, statusY, boxW, statusH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(210, 3, 14, 5), D3DCOLOR_ARGB(230, 2, 10, 3),
                                    g_colPanelEdge, D3DCOLOR_ARGB(20, 120, 255, 120));
        const float innerW = boxW - 24.0f * u;
        const char* prompt = "";
        if (m_periphCapRole >= 0) {
            prompt = MText(m_periphCapPhase == 0 ? MT_PERIPH_REST
                           : (m_periphCapRole == ANYLINK_PERIPH_STEER ? MT_PERIPH_MOVE_STEER : MT_PERIPH_MOVE_PEDAL));
        } else if (m_periphGear != 0) {
            prompt = MText(MT_REMAP_WAIT);
        }
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 12.0f * u, innerW, scale, scale * 0.5f, g_colLimeTop, prompt);
        char line[512];
        int len = 0;
        line[0] = '\0';
        for (int a = 0; a < HID_AXIS_COUNT && len < static_cast<int>(sizeof(line)) - 24; ++a) {
            if (!(m_periphInfo.axisMask & (1u << a))) continue;
            len += _snprintf(line + len, sizeof(line) - 1 - len, "%s=%d  ", PeriphAxisName(a), m_periphInfo.axisValue[a]);
        }
        line[sizeof(line) - 1] = '\0';
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 48.0f * u, innerW, scale, scale * 0.5f, g_colTextLight, line);
        _snprintf(line, sizeof(line) - 1, "BTN %08X  %s", m_periphInfo.rawButtons,
                  PeriphClassName(m_periphInfo.effectiveClass));
        line[sizeof(line) - 1] = '\0';
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 78.0f * u, innerW, scale, scale * 0.5f, g_colTextDim, line);
    }

    // ---------------- Mandos de Wii y GameCube, y origen del mapeo de cada mando ----------------
    enum PadsRow {
        DROW_DEVICE = 0, DROW_SOURCE, DROW_RESET, DROW_SCOPE, DROW_MODE, DROW_ORIENT, DROW_SHAKE,
        DROW_SHAKE_LEVEL, DROW_TILT, DROW_EMU_SHAKE, DROW_BASE, DROW_NOTICE, DROW_COUNT
    };
    static const int kPadsVisible = 7;

    void OpenPads() {
        m_screen = SCREEN_PADS;
        m_padsCursor = 0;
        m_padsScroll = 0;
        m_padsIndex = 0;
        m_padsScope = 0;
        RefreshTitleLists();
        PollPads();
    }

    unsigned long PadsTitle() const {
        if (m_padsScope <= 0 || m_padsScope > m_titleSeenCount) return 0u;
        return m_titleSeen[m_padsScope - 1];
    }

    void PollPads() {
        m_padsPollMs = AnyLink_NowMs();
        m_ipc.QueryPad(static_cast<unsigned long>(m_padsIndex), PadsTitle(), m_padsInfo);
        if (m_padsIndex > 0 && m_padsIndex >= static_cast<int>(m_padsInfo.count)) {
            m_padsIndex = 0;
            m_ipc.QueryPad(0u, PadsTitle(), m_padsInfo);
        }
    }

    // Opcion del plugin (PadOption) que cambia cada fila; -1 = ninguna.
    static int PadsOption(int row) {
        static const signed char k[DROW_COUNT] = { -1, -1, -1, -1, 0, 1, 2, 3, 4, 5, 6, 7 };
        return k[row];
    }

    void SetPadsValue(unsigned long op, unsigned long arg, unsigned int value) {
        m_padsInfo.value = value;
        if (!m_ipc.PadMapOp(op, arg, m_padsInfo)) ShowToast(MText(MT_UNAVAILABLE));
        PollPads();
    }

    void UpdatePads(const InputState& in) {
        if (AnyLink_NowMs() - m_padsPollMs >= 250u) PollPads();
        MoveListCursor(in, DROW_COUNT, kPadsVisible, m_padsCursor, m_padsScroll);
        if (m_padsInfo.magic != ANYLINK_PADMAP_MAGIC) return;
        const int step = in.left ? -1 : ((in.right || in.pressA) ? 1 : 0);
        if (step == 0) return;
        const int opt = PadsOption(m_padsCursor);
        if (m_padsCursor == DROW_DEVICE) {
            const int n = static_cast<int>(m_padsInfo.count);
            if (n > 0) m_padsIndex = (m_padsIndex + step + n) % n;
            PollPads();
        } else if (m_padsCursor == DROW_RESET) {
            if (!in.pressA || m_padsInfo.hasFile == 0u) return;
            if (m_ipc.PadMapOp(ANYLINK_PADMAP_RESET, static_cast<unsigned long>(m_padsIndex), m_padsInfo)) {
                ShowToast(MText(MT_PADS_RESET_DONE));
            } else ShowToast(MText(MT_UNAVAILABLE));
            PollPads();
        } else if (m_padsCursor == DROW_SCOPE) {
            const int n = m_titleSeenCount + 1;
            m_padsScope = (m_padsScope + step + n) % n;
            PollPads();
        } else if (m_padsCursor == DROW_MODE && PadsTitle() != 0u) {
            SetPadsValue(ANYLINK_PADMAP_SET_TITLE_MODE, PadsTitle(), (m_padsInfo.titleMode + step + 3u) % 3u);
        } else if (opt >= 0) {
            static const unsigned char kCount[ANYLINK_PADMAP_OPTIONS] = { 3, 3, 19, 4, 3, 2, 2, 2 };
            const unsigned int n = kCount[opt];
            unsigned int v = (m_padsInfo.option[opt] + step + n) % n;
            if (opt == 2 && v == 12u) v += step;                // no hay boton 12
            if (opt == 3 && v == 0u) v = step > 0 ? 1u : 3u;    // la fuerza va de 1 a 3
            SetPadsValue(ANYLINK_PADMAP_SET_OPTION, static_cast<unsigned long>(opt), v);
        }
    }

    static const char* PadsKindName(const AnyLinkPadMapInfo& p) {
        static const char* const kExt[7] = { "Wii Remote", "Wii Remote", "Wii Remote + Nunchuk", "Wii Remote + Classic",
                                             "Wii Remote + Classic Pro", "Wii U Pro", "Wii Remote + ?" };
        if (p.nativeKind == 1u) return kExt[p.nativeExt < 7u ? p.nativeExt : 0u];
        if (p.nativeKind == 2u) return "Wii U Pro";
        return p.nativeKind == 3u ? "GameCube" : "";
    }

    const char* PadsBadge(int row, char* out, size_t cap) const {
        const AnyLinkPadMapInfo& p = m_padsInfo;
        const int opt = PadsOption(row);
        const unsigned int v = opt >= 0 ? p.option[opt] : 0u;
        out[0] = '\0';
        switch (row) {
            case DROW_DEVICE: {
                static const char* const kBus[4] = { "?", "USB", "BT", "BLE" };
                if (p.count == 0u) return MText(MT_PERIPH_NO_DEVICE);
                _snprintf(out, cap - 1u, "%s %04X:%04X (%d/%u)", kBus[p.transport & 3u], p.vid, p.pid,
                          m_padsIndex + 1, p.count);
                break;
            }
            case DROW_SOURCE: {
                static const ManagerText kSrc[4] = { MT_PADS_SRC_PARSER, MT_PADS_SRC_BASE, MT_PADS_SRC_USER, MT_PADS_SRC_GAME };
                return p.count == 0u ? "-" : MText(kSrc[p.source & 3u]);
            }
            case DROW_RESET:
                return p.hasFile ? MText(MT_PRESS_A) : "-";
            case DROW_SCOPE:
                if (PadsTitle() == 0u) return MText(MT_PERIPH_ALL_GAMES);
                _snprintf(out, cap - 1u, "0x%08X", static_cast<unsigned>(PadsTitle()));
                break;
            case DROW_MODE: {
                const unsigned int m = PadsTitle() ? p.titleMode : v;
                return m == 1u ? "XBOX" : MText(m == 2u ? MT_PADS_EMULATOR : MT_DEFAULT);
            }
            case DROW_ORIENT:
                return MText(v == 1u ? MT_PADS_VERTICAL : v == 2u ? MT_PADS_HORIZONTAL : MT_DEFAULT);
            case DROW_SHAKE: {
                static const ManagerText kDir[4] = { MT_DPAD_UP, MT_DPAD_DOWN, MT_DPAD_LEFT, MT_DPAD_RIGHT };
                static const char* const kBtn[19] = { "", "", "", "", "", "START", "BACK", "L3", "R3",
                    "LB", "RB", "GUIDE", "", "A", "B", "X", "Y", "LT", "RT" };
                if (v == 0u || v > 18u) return MText(MT_OFF);
                return v <= 4u ? MText(kDir[v - 1u]) : kBtn[v];
            }
            case DROW_SHAKE_LEVEL:
                _snprintf(out, cap - 1u, "%u / 3", v);
                break;
            case DROW_TILT:
                return MText(v == 2u ? MT_PADS_INVERTED : v == 1u ? MT_ON : MT_OFF);
            default:
                return MText(v ? MT_ON : MT_OFF);
        }
        out[cap - 1u] = '\0';
        return out;
    }

    void RenderSubPads(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float boxX = px + 20.0f * u;
        const float boxW = pw - 40.0f * u;
        const float areaTop = py + 68.0f * u;
        const float statusH = 84.0f * u;
        const float rowStep = (ph - 82.0f * u - statusH) / static_cast<float>(kPadsVisible);
        const float scale = ClampF(1.45f * u, 0.85f, 2.0f);
        if (m_padsInfo.magic != ANYLINK_PADMAP_MAGIC) {
            m_ui.DrawTextFitted(boxX, areaTop, boxW, scale, scale * 0.6f, g_colTextDim, MText(MT_UNAVAILABLE));
            return;
        }
        static const ManagerText kLabels[DROW_COUNT] = {
            MT_PERIPH_DEVICE, MT_PADS_SOURCE, MT_PADS_RESET, MT_PERIPH_SCOPE, MT_PADS_MODE, MT_PADS_ORIENT,
            MT_PADS_SHAKE, MT_PADS_SHAKE_LEVEL, MT_PADS_TILT, MT_PADS_EMU_SHAKE, MT_PADS_BASE, MT_PADS_NOTICE
        };
        int first = m_padsScroll, shown = kPadsVisible;
        CompactFlow::Get().List(m_padsCursor, DROW_COUNT, first, shown);
        for (int i = 0; i < shown; ++i) {
            const int idx = first + i;
            if (idx >= DROW_COUNT) break;
            char badge[128];
            DrawMenuRow(boxX, areaTop + rowStep * static_cast<float>(i), boxW, rowStep * 0.84f,
                        MText(kLabels[idx]), PadsBadge(idx, badge, sizeof(badge)), idx == m_padsCursor,
                        EaseOutCubic(RowLerp(i)));
        }
        const float statusY = py + ph - statusH - 8.0f * u;
        m_ui.DrawBeveledPanel(boxX, statusY, boxW, statusH, 10.0f * u, 10.0f * u,
                                    D3DCOLOR_ARGB(210, 3, 14, 5), D3DCOLOR_ARGB(230, 2, 10, 3),
                                    g_colPanelEdge, D3DCOLOR_ARGB(20, 120, 255, 120));
        const float innerW = boxW - 24.0f * u;
        char line[128];
        int len = _snprintf(line, sizeof(line) - 1, "%s", PadsKindName(m_padsInfo));
        if (len > 0 && m_padsInfo.battery <= 100u) {
            _snprintf(line + len, sizeof(line) - 1 - len, "   %s %u%%", MText(MT_CTRL_BATTERY), m_padsInfo.battery);
        }
        line[sizeof(line) - 1] = '\0';
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 12.0f * u, innerW, scale, scale * 0.5f, g_colTextLight, line);
        const bool motion = m_padsCursor >= DROW_SHAKE && m_padsCursor <= DROW_EMU_SHAKE;
        const bool mode = m_padsCursor == DROW_SCOPE || m_padsCursor == DROW_MODE;
        const char* hint = motion ? MText(MT_PADS_HINT_MOTION) : mode ? MText(MT_PADS_HINT_MODE) : "";
        m_ui.DrawTextFitted(boxX + 12.0f * u, statusY + 48.0f * u, innerW, scale, scale * 0.5f, g_colLimeTop, hint);
    }

    void PollMousehook() {
        m_mhPollMs = AnyLink_NowMs();
        if (!m_ipc.GetMousehookStatus(m_mousehookStatus)) {
            memset(&m_mousehookStatus, 0, sizeof(m_mousehookStatus));
        }
        m_mousehookStatus.cameraName[sizeof(m_mousehookStatus.cameraName) - 1] = '\0';
        m_mousehookStatus.lastCameraName[sizeof(m_mousehookStatus.lastCameraName) - 1] = '\0';
        m_mousehookStatus.appsDir[sizeof(m_mousehookStatus.appsDir) - 1] = '\0';
    }

    static void MoveListCursor(const InputState& in, int total, int visible, int& cursor, int& scroll) {
        if (in.up && cursor > 0) --cursor;
        if (in.down && cursor + 1 < total) ++cursor;
        if (cursor >= total) cursor = total > 0 ? total - 1 : 0;
        if (cursor < scroll) scroll = cursor;
        if (cursor >= scroll + visible) scroll = cursor - (visible - 1);
    }

    bool CameraFilePath(char* out, size_t cap) {
        if (!MousehookExtended() || m_mousehookStatus.appsDir[0] == '\0') return false;
        EnsureDriveLink("Hdd1:", "\\Device\\Harddisk0\\Partition1");
        EnsureDriveLink("Hdd:",  "\\Device\\Harddisk0\\Partition1");
        EnsureDriveLink("Usb0:", "\\Device\\Mass0");
        EnsureDriveLink("Usb1:", "\\Device\\Mass1");
        EnsureDriveLink("Usb2:", "\\Device\\Mass2");
        if (!EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuSfc")) {
            EnsureDriveLink("IntMu:", "\\Device\\BuiltInMuMmcStorage");
        }
        _snprintf(out, cap - 1, "%s\\camera_addresses.txt", m_mousehookStatus.appsDir);
        out[cap - 1] = '\0';
        return true;
    }

    void ReloadPluginLines() {
        m_ipc.SetMousehookOption(ANYLINK_MH_OPT_RELOAD_LINES, 0u);
    }

    void CloseCameraList() {
        m_mhList = false;
        m_mhText.clear();
        m_mhEntries.clear();
    }

    void OpenCameraList() {
        char path[160];
        if (!CameraFilePath(path, sizeof(path))) { ShowToast(MText(MT_UNAVAILABLE)); return; }
        const int r = CamFileRead(path, &m_mhText);
        if (r <= 0) { ShowToast(MText(r == 0 ? MT_MH_NO_FILE : MT_UNAVAILABLE)); return; }
        CamFileList(m_mhText, &m_mhEntries);
        if (m_mhEntries.empty()) { ShowToast(MText(MT_MH_NO_LINES)); return; }
        m_mhList = true;
        m_mhListCursor = 0;
        m_mhListScroll = 0;
    }

    void ToggleCameraLine() {
        char path[160];
        if (m_mhListCursor >= static_cast<int>(m_mhEntries.size()) || !CameraFilePath(path, sizeof(path))) return;
        std::string text = m_mhText;
        if (!CamFileToggle(&text, m_mhEntries[m_mhListCursor].line) || !CamFileSave(path, text)) {
            ShowToast(MText(MT_MH_SAVE_FAIL));
            return;
        }
        m_mhText = text;
        CamFileList(m_mhText, &m_mhEntries);
        ReloadPluginLines();
        ShowToast(MText(MT_TOAST_SAVED));
    }

    void ImportCameraFile(const char* source) {
        char path[160];
        if (!CameraFilePath(path, sizeof(path))) { ShowToast(MText(MT_UNAVAILABLE)); return; }
        std::string add, dest;
        const int got = CamFileRead(source, &add);
        if (got <= 0) { ShowToast(MText(got == 0 ? MT_MH_NO_FILE : MT_UNAVAILABLE)); return; }
        if (CamFileRead(path, &dest) < 0) { ShowToast(MText(MT_MH_SAVE_FAIL)); return; }
        const CamFileImportResult res = CamFileImport(&dest, add);
        if (res.added != 0u) {
            if (!CamFileSave(path, dest)) { ShowToast(MText(MT_MH_SAVE_FAIL)); return; }
            ReloadPluginLines();
        }
        char msg[192];
        _snprintf(msg, sizeof(msg) - 1, MText(MT_MH_IMPORTED), res.added, res.invalid, res.repeated, res.noRoom);
        msg[sizeof(msg) - 1] = '\0';
        ShowToast(msg);
    }

    void UpdateMousehook(const InputState& in) {
        // En vivo, como mucho 4 veces por segundo.
        if (AnyLink_NowMs() - m_mhPollMs >= 250u) PollMousehook();
        if (m_mhList) {
            MoveListCursor(in, static_cast<int>(m_mhEntries.size()), kMousehookVisible, m_mhListCursor, m_mhListScroll);
            if (in.pressA) ToggleCameraLine();
            else if (in.pressX) OpenCameraList();   // releer el archivo
            return;
        }
        MoveListCursor(in, MHROW_COUNT, kMousehookVisible, m_mousehookCursor, m_mousehookScroll);
        const AnyLinkMousehookStatus& st = m_mousehookStatus;
        if (in.pressX) {
            PollMousehook();
            ShowToast(MText(MT_MH_REFRESHED));
            return;
        }
        if (m_mousehookCursor == MHROW_SENS) {
            if (!(in.left || in.right || in.pressA)) return;
            if (!MousehookExtended()) { ShowToast(MText(MT_UNAVAILABLE)); return; }
            // Izquierda/derecha de 5 en 5; A salta de 50 en 50 y da la vuelta.
            int v = static_cast<int>(st.sensitivity) + (in.left ? -5 : (in.right ? 5 : 50));
            if (in.pressA && v > 400) v = 25;
            if (v < 1) v = 1;
            if (v > 400) v = 400;
            if (m_ipc.SetMousehookOption(ANYLINK_MH_OPT_SENSITIVITY, static_cast<unsigned long>(v))) PollMousehook();
            else ShowToast(MText(MT_UNAVAILABLE));
            return;
        }
        if (!in.pressA) return;
        if (m_mousehookCursor == MHROW_ENABLE) {
            if (!MousehookOk()) { ShowToast(MText(MT_UNAVAILABLE)); return; }
            if (m_ipc.SetKbmMousehook(st.enabled == 0 ? 1u : 0u)) {
                ShowToast(MText(MT_TOAST_SAVED));
                PollMousehook();
            } else ShowToast(MText(MT_UNAVAILABLE));
        } else if (m_mousehookCursor == MHROW_INVERT_X || m_mousehookCursor == MHROW_INVERT_Y) {
            const bool x = m_mousehookCursor == MHROW_INVERT_X;
            if (MousehookExtended() &&
                m_ipc.SetMousehookOption(x ? ANYLINK_MH_OPT_INVERT_X : ANYLINK_MH_OPT_INVERT_Y,
                                         (x ? st.invertX : st.invertY) == 0 ? 1u : 0u)) {
                ShowToast(MText(MT_TOAST_SAVED));
                PollMousehook();
            } else ShowToast(MText(MT_UNAVAILABLE));
        } else if (m_mousehookCursor == MHROW_FILE) {
            OpenCameraList();
        } else if (m_mousehookCursor == MHROW_IMPORT_USB) {
            ImportCameraFile("Usb0:\\camera_addresses.txt");
        } else if (m_mousehookCursor == MHROW_IMPORT_HDD) {
            ImportCameraFile("Hdd1:\\camera_addresses.txt");
        } else if (m_mousehookCursor == MHROW_REFRESH) {
            PollMousehook();
            ShowToast(MText(MT_MH_REFRESHED));
        } else if (m_mousehookCursor == MHROW_BACK) {
            m_screen = SCREEN_KBM;
            m_kbmCursor = 16;
            m_kbmScroll = 12;
        }
    }

    // Texto del motivo (MhReason). Los de direccion, puntero, valor y escritura
    // van con su numero, el mismo que sale en el log.
    static void MousehookReasonText(unsigned int reason, char* out, size_t cap) {
        ManagerText id = MT_MHR_WRITE;
        bool number = true;
        switch (reason) {
            case MH_OK:             id = MT_MHR_OK; number = false; break;
            case MH_NO_TITLE:       id = MT_MHR_NO_TITLE; number = false; break;
            case MH_NO_LINE:        id = MT_MHR_NO_LINE; number = false; break;
            case MH_OTHER_BUILD:    id = MT_MHR_OTHER_BUILD; number = false; break;
            case MH_KBM_INACTIVE:   id = MT_MHR_KBM_OFF; number = false; break;
            case MH_CLOUD:          id = MT_MHR_CLOUD; number = false; break;
            case MH_SAFE_MODE:      id = MT_MHR_SAFE; number = false; break;
            case MH_DISABLED:       id = MT_OFF; number = false; break;
            case MH_IDENTITY:       id = MT_MHR_IDENTITY; break;
            case MH_BAD_LINE:       id = MT_MHR_BAD_LINE; break;
            case MH_UNALIGNED:
            case MH_RANGE:
            case MH_PROTECTED:
            case MH_PHYSICAL_FIXED:
            case MH_PAGE_INVALID:
            case MH_PAGE_PROTECT:   id = MT_MHR_ADDRESS; break;
            case MH_POINTER_NULL:
            case MH_UNSTABLE:
            case MH_FLAKY:          id = MT_MHR_POINTER; break;
            case MH_VALUE:
            case MH_NEW_VALUE:      id = MT_MHR_VALUE; break;
            default: break;
        }
        if (number) _snprintf(out, cap - 1, "%s (%u)", MText(id), reason);
        else _snprintf(out, cap - 1, "%s", MText(id));
        out[cap - 1] = '\0';
    }

    static void MousehookAnglesText(unsigned int flags, float yaw, float pitch, char* out, size_t cap) {
        char y[24], p[24];
        _snprintf(y, sizeof(y) - 1, "%.2f", yaw);
        _snprintf(p, sizeof(p) - 1, "%.2f", pitch);
        y[sizeof(y) - 1] = '\0';
        p[sizeof(p) - 1] = '\0';
        _snprintf(out, cap - 1, "%s / %s", (flags & ANYLINK_MH_HAVE_YAW) ? y : "---",
                  (flags & ANYLINK_MH_HAVE_PITCH) ? p : "---");
        out[cap - 1] = '\0';
    }

    void RenderSubMousehook(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const int visible = kMousehookVisible;
        const int total = m_mhList ? static_cast<int>(m_mhEntries.size()) : MHROW_COUNT;
        const int scroll = m_mhList ? m_mhListScroll : m_mousehookScroll;
        const int cursor = m_mhList ? m_mhListCursor : m_mousehookCursor;
        const AnyLinkMousehookStatus& st = m_mousehookStatus;
        const bool ok = MousehookOk();
        const bool ext = MousehookExtended();
        float areaTop = py + 86.0f * u;
        float areaH = ph - 132.0f * u;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH = rowStep * 0.82f;
        float rowX = px + 20.0f * u;
        float rowW = pw - 40.0f * u;

        int first = scroll, shown = visible;
        CompactFlow::Get().List(cursor, total, first, shown);
        for (int v = 0; v < shown; ++v) {
            const int idx = first + v;
            if (idx >= total) break;
            const char* label = "";
            char line[96];
            char badge[192];
            line[0] = '\0';
            badge[0] = '\0';
            if (m_mhList) {
                const CamFileEntry& e = m_mhEntries[idx];
                _snprintf(line, sizeof(line) - 1, "%08X  %s", e.cam.titleId, e.cam.name);
                line[sizeof(line) - 1] = '\0';
                label = line;
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(e.enabled ? MT_ON : MT_OFF));
            } else if (idx == MHROW_ENABLE) {
                label = MText(MT_KBM_MOUSEHOOK);
                _snprintf(badge, sizeof(badge) - 1, "%s", ok
                    ? MText(st.enabled ? MT_ON : MT_OFF) : MText(MT_UNAVAILABLE));
            } else if (idx == MHROW_SENS) {
                label = MText(MT_MH_SENS);
                if (ext) _snprintf(badge, sizeof(badge) - 1, "< %u%% >", st.sensitivity);
                else _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_UNAVAILABLE));
            } else if (idx == MHROW_INVERT_X || idx == MHROW_INVERT_Y) {
                const bool x = idx == MHROW_INVERT_X;
                label = MText(x ? MT_MH_INVERT_X : MT_MH_INVERT_Y);
                _snprintf(badge, sizeof(badge) - 1, "%s", ext
                    ? MText((x ? st.invertX : st.invertY) ? MT_ON : MT_OFF) : MText(MT_UNAVAILABLE));
            } else if (idx == MHROW_TITLE) {
                label = MText(MT_MH_TITLE_ID);
                if (ok) _snprintf(badge, sizeof(badge) - 1, "0x%08X", st.currentTitleId);
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_CAMERA) {
                label = MText(MT_MH_CAMERA);
                if (ok && st.matched) _snprintf(badge, sizeof(badge) - 1, "%s", st.cameraName[0] ? st.cameraName : MText(MT_MH_CAMERA_MATCHED));
                else if (ok) _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_MH_NO_CAMERA));
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_STATUS) {
                label = MText(MT_MH_STATUS);
                if (ext) MousehookReasonText(st.reason, badge, sizeof(badge));
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_ANGLES) {
                label = MText(MT_MH_ANGLES);
                if (ext) MousehookAnglesText(st.angleFlags, st.yaw, st.pitch, badge, sizeof(badge));
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_REJECTED) {
                label = MText(MT_MH_REJECTED);
                if (ext && st.rejectAddr) _snprintf(badge, sizeof(badge) - 1, "%u (%08X)", st.rejectedWrites, st.rejectAddr);
                else if (ext) _snprintf(badge, sizeof(badge) - 1, "%u", st.rejectedWrites);
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_LAST_GAME) {
                label = MText(MT_MH_LAST_GAME);
                if (ext && st.lastTitleId) {
                    char why[80];
                    MousehookReasonText(st.lastReason, why, sizeof(why));
                    _snprintf(badge, sizeof(badge) - 1, "%08X %s  x%u", st.lastTitleId,
                              st.lastReason == static_cast<unsigned int>(MH_OK) ? st.lastCameraName : why,
                              st.lastRejectedWrites);
                } else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_LAST_ANGLES) {
                label = MText(MT_MH_LAST_ANGLES);
                if (ext && st.lastTitleId) MousehookAnglesText(st.lastAngleFlags, st.lastYaw, st.lastPitch, badge, sizeof(badge));
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_KBM) {
                label = MText(MT_MH_KBM_INPUT);
                _snprintf(badge, sizeof(badge) - 1, "%s", ok
                    ? MText(st.kbmActive ? MT_ACTIVE : MT_OFF) : "---");
            } else if (idx == MHROW_LINES) {
                label = MText(MT_MH_CAMERA_LINES);
                if (ok) _snprintf(badge, sizeof(badge) - 1, "%u", st.loadedLines);
                else _snprintf(badge, sizeof(badge) - 1, "---");
            } else if (idx == MHROW_LAST_USE) {
                label = MText(MT_MH_LAST_USE);
                bool live = false;
                if (ok && st.lastActiveMs != 0u) {
                    const unsigned int age = AnyLink_NowMs() - st.lastActiveMs;
                    live = age < 1500u;
                }
                _snprintf(badge, sizeof(badge) - 1, "%s", live ? MText(MT_ACTIVE) : MText(MT_WAITING));
            } else if (idx == MHROW_FILE || idx == MHROW_IMPORT_USB || idx == MHROW_IMPORT_HDD) {
                label = MText(idx == MHROW_FILE ? MT_MH_FILE
                              : (idx == MHROW_IMPORT_USB ? MT_MH_IMPORT_USB : MT_MH_IMPORT_HDD));
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(ext ? MT_PRESS_A : MT_UNAVAILABLE));
            } else if (idx == MHROW_REFRESH) {
                label = MText(MT_MH_REFRESH);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else {
                label = MText(MT_PROMPT_BACK);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            }
            badge[sizeof(badge) - 1] = '\0';
            DrawMenuRow(rowX, areaTop + rowStep * v, rowW, rowH,
                        label, badge, idx == cursor, EaseOutCubic(RowLerp(v)));
        }
        if (scroll > 0)
            m_ui.DrawArrow(px + pw - 26.0f * u, areaTop - 14.0f * u, ClampF(1.35f * u, 0.85f, 1.9f), g_colLimeTop, "^");
        if (scroll + visible < total)
            m_ui.DrawArrow(px + pw - 26.0f * u, py + ph - 52.0f * u, ClampF(1.35f * u, 0.85f, 1.9f), g_colLimeTop, "v");
    }

    void RenderSubKbm(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float hintScale = ClampF(1.35f * u, 0.85f, 1.9f);

        if (m_kbmWizard) {
            const int total = (m_kbmWizard == 2) ? 12 : 17;
            char line[256];
            _snprintf(line, sizeof(line) - 1, "%s  %d/%d", MText(MT_KBM_TITLE),
                      m_kbmWizardStep + 1, total);
            line[sizeof(line) - 1] = '\0';
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 40.0f * u, pw - 44.0f * u,
                                         ClampF(1.7f * u, 1.0f, 2.3f), g_colTextDim, line);

            _snprintf(line, sizeof(line) - 1, "%s: %s", KbmActionName(m_kbmWizardStep),
                      (m_kbmWizard == 2) ? MText(MT_KBM_PRESS_MOUSE) : MText(MT_KBM_PRESS_KEY));
            line[sizeof(line) - 1] = '\0';
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 105.0f * u, pw - 44.0f * u,
                                         ClampF(2.1f * u, 1.15f, 2.9f), g_colLimeTop, line);

            const unsigned int elapsed = AnyLink_NowMs() - m_kbmStepStart;
            const unsigned int remain = (elapsed < 8000u) ? ((8000u - elapsed) + 999u) / 1000u : 0u;
            _snprintf(line, sizeof(line) - 1, MText(MT_WIZ_SECONDS), remain);
            line[sizeof(line) - 1] = '\0';
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 175.0f * u, pw - 44.0f * u,
                                         hintScale, g_colTextDim, line);
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 210.0f * u, pw - 44.0f * u,
                                         hintScale, g_colTextDim, MText(MT_WIZ_SKIP_NOW));
            return;
        }

        const int total = 18;
        const int visible = 7;
        float areaTop = py + 86.0f * u;
        float areaH   = ph - 132.0f * u;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH    = rowStep * 0.82f;
        float rowX    = px + 20.0f * u;
        float rowW    = pw - 40.0f * u;

        const unsigned int targetId = KbmTargetTitleId();
        const char* profName = (targetId != 0u) ? KbmProfileNameFor(targetId) : NULL;

        int first = m_kbmScroll, shown = visible;
        CompactFlow::Get().List(m_kbmCursor, total, first, shown);
        for (int v = 0; v < shown; ++v) {
            const int idx = first + v;
            if (idx >= total) break;
            const bool sel = (idx == m_kbmCursor);
            const char* label = "";
            char badge[96];
            badge[0] = '\0';
            if (idx == 0) {
                label = MText(MT_KBM_ENABLE);
                _snprintf(badge, sizeof(badge) - 1, "%s", m_hidStatus.kbmEnabled ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 1) {
                label = MText(MT_KBM_PRESET);
                _snprintf(badge, sizeof(badge) - 1, "%s", KbmPresetNameUi(m_hidStatus.kbmPreset));
            } else if (idx == 2) {
                static char axisX[64];
                _snprintf(axisX, sizeof(axisX) - 1u, MText(MT_KBM_MOUSE_AXIS), "X");
                label = axisX;
                _snprintf(badge, sizeof(badge) - 1, "%u", static_cast<unsigned>(m_hidStatus.kbmSensitivity));
            } else if (idx == 3) {
                static char axisY[64];
                _snprintf(axisY, sizeof(axisY) - 1u, MText(MT_KBM_MOUSE_AXIS), "Y");
                label = axisY;
                _snprintf(badge, sizeof(badge) - 1, "%u", static_cast<unsigned>(m_hidStatus.kbmSensitivityY));
            } else if (idx == 4) {
                label = MText(MT_KBM_DEAD);
                _snprintf(badge, sizeof(badge) - 1, "%u", static_cast<unsigned>(m_hidStatus.kbmDeadzone));
            } else if (idx == 5) {
                label = MText(MT_KBM_SMOOTHING);
                _snprintf(badge, sizeof(badge) - 1, "%u", static_cast<unsigned>(m_hidStatus.kbmSmoothing));
            } else if (idx == 6) {
                label = MText(MT_KBM_INVERT);
                _snprintf(badge, sizeof(badge) - 1, "%s", m_hidStatus.kbmInvertY ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 7) {
                label = MText(MT_KBM_PROFILE_ID);
                if (targetId != 0u) {
                    _snprintf(badge, sizeof(badge) - 1, "%08X %s", targetId,
                              profName ? profName : (m_kbmProfileCount ? "" : MText(MT_KBM_NEW)));
                } else {
                    _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_NONE));
                }
            } else if (idx == 8) {
                label = MText(MT_KBM_SAVE_PROFILE);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 9) {
                label = MText(MT_KBM_LOAD_PROFILE);
                _snprintf(badge, sizeof(badge) - 1, "%s", profName ? MText(MT_PRESS_A) : "---");
            } else if (idx == 10) {
                label = MText(MT_KBM_DELETE_PROFILE);
                _snprintf(badge, sizeof(badge) - 1, "%s", profName ? MText(MT_PRESS_A) : "---");
            } else if (idx == 11) {
                label = MText(MT_KBM_REMAP_KEYS);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 12) {
                label = MText(MT_KBM_REMAP_MOUSE);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 13) {
                label = MText(MT_KBM_RESET);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 14 || idx == 15) {
                label = MText(idx == 14 ? MT_KBM_INVERT_X : MT_KBM_MOUSE_TO_STICK);
                const unsigned char flag = idx == 14 ? ANYLINK_KBM_INVERT_X : ANYLINK_KBM_MOUSE_TO_STICK;
                const bool available = (m_hidStatus.kbmReserved & ANYLINK_KBM_EXTRA_PRESENT) != 0 &&
                                       m_ipc.SupportsKbmMouseOptions();
                _snprintf(badge, sizeof(badge) - 1, "%s", available
                    ? MText((m_hidStatus.kbmReserved & flag) ? MT_ON : MT_OFF)
                    : MText(MT_UNAVAILABLE));
            } else if (idx == 16) {
                label = MText(MT_KBM_MOUSEHOOK);
                const bool available = (m_hidStatus.kbmReserved & ANYLINK_KBM_EXTRA_PRESENT) != 0 &&
                                       m_ipc.SupportsKbmMousehook();
                _snprintf(badge, sizeof(badge) - 1, "%s", available
                    ? MText((m_hidStatus.kbmReserved & ANYLINK_KBM_MOUSEHOOK) ? MT_ON : MT_OFF)
                    : MText(MT_UNAVAILABLE));
            } else {
                label = MText(MT_PROMPT_BACK);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            }
            badge[sizeof(badge) - 1] = '\0';
            DrawMenuRow(rowX, areaTop + rowStep * v, rowW, rowH,
                        label, badge, sel, EaseOutCubic(RowLerp(v)));
        }

        if (m_kbmScroll > 0)
            m_ui.DrawArrow(px + pw - 26.0f * u, areaTop - 14.0f * u, hintScale, g_colLimeTop, "^");
        if (m_kbmScroll + visible < total)
            m_ui.DrawArrow(px + pw - 26.0f * u, py + ph - 52.0f * u, hintScale, g_colLimeTop, "v");

        char sum[384];
        if (m_kbmCursor == 7) {
            _snprintf(sum, sizeof(sum) - 1, "TITLE 0x%08X  %s%s  [%d/%d]",
                      targetId,
                      profName ? profName : MText(MT_KBM_NO_PROFILE),
                      profName ? "" : "",
                      m_kbmTargetCount ? (m_kbmTargetCursor + 1) : 0,
                      m_kbmTargetCount);
        } else {
            _snprintf(sum, sizeof(sum) - 1, "%s | X %u Y %u | DZ %u | SM %u | %s",
                      KbmPresetNameUi(m_hidStatus.kbmPreset),
                      static_cast<unsigned>(m_hidStatus.kbmSensitivity),
                      static_cast<unsigned>(m_hidStatus.kbmSensitivityY),
                      static_cast<unsigned>(m_hidStatus.kbmDeadzone),
                      static_cast<unsigned>(m_hidStatus.kbmSmoothing),
                      m_hidStatus.kbmInvertY ? MText(MT_KBM_Y_INVERTED) : MText(MT_KBM_Y_NORMAL));
        }
        sum[sizeof(sum) - 1] = '\0';
        m_ui.DrawTextTruncated(px + 22.0f * u, py + ph - 26.0f * u, pw - 44.0f * u,
                                     hintScale, g_colTextDim, sum);
    }

    void UpdateRemapCapture() {
        if (m_wizardActive) {
            UpdateWizard();
            return;
        }
        if (!m_captureActive) return;
        if (AnyLink_NowMs() - m_captureStart > 5000u) {
            m_captureActive = false;
            ShowToast(MText(MT_REMAP_TIMEOUT));
            return;
        }
        const unsigned int now = m_hidStatus.rawButtons;
        const unsigned int pressed = now & ~m_captureBaseline;
        if (pressed == 0u) return;
        int bit = 0;
        while (bit < 32 && (pressed & (1u << bit)) == 0u) ++bit;
        if (bit >= 32) return;
        const unsigned char phys = static_cast<unsigned char>(bit + 1);
        m_ipc.SetRemap(static_cast<unsigned long>(m_captureTarget), phys);
        m_hidStatus.remap[m_captureTarget] = phys;
        m_captureActive = false;
        char msg[192];
        _snprintf(msg, sizeof(msg) - 1, "%s: %s = B%u", MText(MT_REMAP_DONE),
                  RemapName(m_captureTarget), static_cast<unsigned>(phys));
        msg[sizeof(msg) - 1] = '\0';
        ShowToast(msg);
    }

    // ------------------- Asistente guiado (RetroBat style) -------------------
    static const int kWizardButtonSteps = 17;
    static const int kWizardAxisSteps   = 4;
    static const int kWizardTotalSteps  = kWizardButtonSteps + kWizardAxisSteps;

    void RefreshRemapExt() {
        m_ipc.GetRemapExt(m_remapExt);
        bool lsDpad = false;
        if (m_ipc.GetLsToDpad(lsDpad)) m_lsToDpad = lsDpad;
        RefreshRb4Options();
    }

    // Filas de Remapear: 0 asistente, 1 A/B, 2 LS->D-Pad, 3..19 botones,
    // 20 modo guitarra, 21..24 guitarra Rock Band 4 (ANYLINK_GUITAR_*), 25 reset.
    static const int kRemapRowRb4   = 21;
    static const int kRemapRowReset = 25;
    static const int kRemapRows     = 26;

    void RefreshRb4Options() {
        m_rb4Ok = true;
        for (unsigned int i = 0u; i < ANYLINK_GUITAR_OPTIONS; ++i) {
            m_rb4[i] = ANYLINK_GUITAR_QUERY;
            if (!m_ipc.GuitarOption(i, m_rb4[i])) m_rb4Ok = false;
        }
    }

    // Izquierda/derecha/A cambian; X vuelve al valor por defecto.
    void ChangeRb4Option(const InputState& in) {
        const int step = in.left ? -1 : ((in.right || in.pressA) ? 1 : 0);
        if (step == 0 && !in.pressX) return;
        if (!m_rb4Ok) { ShowToast(MText(MT_UNAVAILABLE)); return; }
        GuitarConfig def;
        Guitar_Defaults(&def);
        const unsigned long opt = static_cast<unsigned long>(m_remapCursor - kRemapRowRb4);
        unsigned long v = m_rb4[opt];
        if (opt == ANYLINK_GUITAR_PICKUP) {
            v = in.pressX ? def.pickup : (v + 3u + step) % 3u;
        } else if (opt == ANYLINK_GUITAR_SUBTYPE) {
            static const unsigned char kNext[3] = { 0u, 6u, 7u };
            const int cur = (v == 6u) ? 1 : ((v == 7u) ? 2 : 0);
            v = in.pressX ? def.subtype : kNext[(cur + 3 + step) % 3];
        } else {
            const int hi = (opt == ANYLINK_GUITAR_TILT_ON) ? 252 : static_cast<int>(m_rb4[ANYLINK_GUITAR_TILT_ON]) - 1;
            const int lo = (opt == ANYLINK_GUITAR_TILT_ON) ? static_cast<int>(m_rb4[ANYLINK_GUITAR_TILT_OFF]) + 1 : 1;
            const int n = static_cast<int>(v) + step * 4;
            v = static_cast<unsigned long>(n > hi ? hi : (n < lo ? lo : n));
            if (in.pressX) v = (opt == ANYLINK_GUITAR_TILT_ON) ? def.tiltOn : def.tiltOff;
        }
        const bool ok = m_ipc.GuitarOption(opt, v);
        RefreshRb4Options();
        ShowToast(MText(ok ? MT_TOAST_SAVED : MT_UNAVAILABLE));
    }

    void Rb4OptionText(int opt, char* out, size_t cap) const {
        const unsigned long v = m_rb4[opt];
        const char* text = NULL;
        if (!m_rb4Ok) text = "-";
        else if (opt == static_cast<int>(ANYLINK_GUITAR_PICKUP))
            text = (v == GUITAR_PICKUP_LT) ? "LT" : ((v == GUITAR_PICKUP_OFF) ? MText(MT_OFF) : MText(MT_DEFAULT));
        else if (opt == static_cast<int>(ANYLINK_GUITAR_SUBTYPE))
            text = (v == 6u) ? "ROCK BAND (6)" : ((v == 7u) ? "GUITAR HERO (7)" : MText(MT_DEFAULT));
        if (text) _snprintf(out, cap - 1, "%s", text);
        else _snprintf(out, cap - 1, "%lu", v);
        out[cap - 1] = '\0';
    }

    void ResetRemapAndExt() {
        m_ipc.ResetRemap();
        m_ipc.SaveRemap();
        memset(m_hidStatus.remap, 0, sizeof(m_hidStatus.remap));
        m_remapExt.swapAB = 0;
        m_remapExt.guitarMode = 0;
        m_lsToDpad = false;
        memset(m_remapExt.axisSource, 0, sizeof(m_remapExt.axisSource));
        memset(m_remapExt.axisInvert, 0, sizeof(m_remapExt.axisInvert));
        ShowToast(MText(MT_TOAST_RESET));
    }

    void CaptureWizardBaseline() {
        m_captureBaseline       = m_hidStatus.rawButtons;
        m_wizardBaseline[0]     = m_hidStatus.leftX;
        m_wizardBaseline[1]     = m_hidStatus.leftY;
        m_wizardBaseline[2]     = m_hidStatus.rightX;
        m_wizardBaseline[3]     = m_hidStatus.rightY;
        m_wizardBaseline[4]     = m_hidStatus.leftTrigger;
        m_wizardBaseline[5]     = m_hidStatus.rightTrigger;
        m_wizardBestDelta       = 0;
        m_wizardBestAxis        = -1;
        m_wizardStepStart       = AnyLink_NowMs();
    }

    void StartWizard() {
        m_wizardActive      = true;
        m_wizardCancelHold  = 0.0f;
        m_wizardStep        = 0;
        m_captureActive   = false;
        m_wizardWaitRelease = true;
        m_wizardReleaseMask = m_hidStatus.rawButtons;
        // Partir de ejes AUTO para que la captura no se componga con un
        // remapeo de ejes anterior (evita swaps/inversiones acumulados).
        for (int ax = 0; ax < 4; ++ax) {
            m_ipc.SetRemapAxis(static_cast<unsigned long>(ax), 0u, 0u);
            m_remapExt.axisSource[ax] = 0u;
            m_remapExt.axisInvert[ax] = 0u;
            m_wizardAxisSrc[ax] = 0u;
            m_wizardAxisInv[ax] = 0u;
        }
        CaptureWizardBaseline();
        ShowToast(MText(MT_WIZ_START));
    }

    void AdvanceWizard() {
        ++m_wizardStep;
        if (m_wizardStep >= kWizardTotalSteps) {
            m_wizardActive = false;
            m_wizardWaitRelease = false;
            // Aplicar los 4 ejes de una vez: durante la captura se mantienen
            // en AUTO para que un paso no oculte el eje del siguiente.
            for (int ax = 0; ax < 4; ++ax) {
                if (m_wizardAxisSrc[ax] != 0u) {
                    m_ipc.SetRemapAxis(static_cast<unsigned long>(ax),
                                       static_cast<unsigned long>(m_wizardAxisSrc[ax]),
                                       m_wizardAxisInv[ax] != 0u ? 1u : 0u);
                    m_remapExt.axisSource[ax] = m_wizardAxisSrc[ax];
                    m_remapExt.axisInvert[ax] = m_wizardAxisInv[ax];
                }
            }
            m_ipc.SaveRemap();
            RefreshRemapExt();
            ShowToast(MText(MT_WIZ_DONE));
            return;
        }
        // Esperar a que el usuario suelte el boton capturado antes de armar
        // el siguiente paso. Asi el A/B/Y que abrio o confirmo el asistente
        // no se captura por error como D-Pad arriba.
        m_wizardWaitRelease = true;
        m_wizardReleaseMask = m_hidStatus.rawButtons;
        m_wizardStepStart   = AnyLink_NowMs();
    }

    void SkipWizardStep() {
        ShowToast(MText(MT_WIZ_SKIP));
        AdvanceWizard();
    }

    void UpdateWizard() {
        // No capturar nada hasta que el usuario suelte todos los botones que
        // venian del menu (A para entrar, B/Y del paso anterior...). Esto era
        // lo que hacia que D-Pad ARRIBA se capturara solo y no se pidiera.
        if (m_wizardWaitRelease) {
            if ((m_hidStatus.rawButtons & m_wizardReleaseMask) != 0u) {
                m_wizardStepStart = AnyLink_NowMs();
                return;
            }
            CaptureWizardBaseline();
            m_wizardWaitRelease = false;
            m_wizardReleaseMask = 0u;
            return;
        }
        if (AnyLink_NowMs() - m_wizardStepStart > 8000u) {
            SkipWizardStep();
            return;
        }

        if (m_wizardStep < kWizardButtonSteps) {
            // Support BOTH analog triggers (0..255 axis) and digital trigger buttons
            // for LT (step 15) and RT (step 16) so DS4/DualSense/Xbox/GameSir work smoothly.
            if (m_wizardStep == 15 &&
                static_cast<int>(m_hidStatus.leftTrigger) >= 120 && m_wizardBaseline[4] < 60) {
                m_ipc.SetRemap(15u, 0u); // AUTO analog trigger
                m_hidStatus.remap[15] = 0u;
                AdvanceWizard();
                return;
            }
            if (m_wizardStep == 16 &&
                static_cast<int>(m_hidStatus.rightTrigger) >= 120 && m_wizardBaseline[5] < 60) {
                m_ipc.SetRemap(16u, 0u); // AUTO analog trigger
                m_hidStatus.remap[16] = 0u;
                AdvanceWizard();
                return;
            }
            const unsigned int pressed = m_hidStatus.rawButtons & ~m_captureBaseline;
            if (pressed == 0u) return;
            int bit = 0;
            while (bit < 32 && (pressed & (1u << bit)) == 0u) ++bit;
            if (bit >= 32) return;
            const unsigned char phys = static_cast<unsigned char>(bit + 1);
            m_ipc.SetRemap(static_cast<unsigned long>(m_wizardStep), phys);
            m_hidStatus.remap[m_wizardStep] = phys;
            AdvanceWizard();
            return;
        }

        // Pasos de eje: LX derecha, LY arriba, RX derecha, RY arriba.
        const int axisStep = m_wizardStep - kWizardButtonSteps; // 0..3
        const int deltas[6] = {
            static_cast<int>(m_hidStatus.leftX)        - m_wizardBaseline[0],
            static_cast<int>(m_hidStatus.leftY)        - m_wizardBaseline[1],
            static_cast<int>(m_hidStatus.rightX)       - m_wizardBaseline[2],
            static_cast<int>(m_hidStatus.rightY)       - m_wizardBaseline[3],
            (static_cast<int>(m_hidStatus.leftTrigger)  - m_wizardBaseline[4]) * 256,
            (static_cast<int>(m_hidStatus.rightTrigger) - m_wizardBaseline[5]) * 256
        };
        for (int i = 0; i < 6; ++i) {
            int d = deltas[i];
            if (d < 0) d = -d;
            if (d > 12000 && d > m_wizardBestDelta) {
                m_wizardBestDelta = d;
                m_wizardBestAxis  = i;
            }
        }

        // Preferir el eje que el asistente pide (LX/LY/RX/RY) si se ha movido
        // lo suficiente. Asi una captura diagonal no guarda LX para el paso LY.
        bool used[6] = { false, false, false, false, false, false };
        for (int s = 0; s < axisStep; ++s) {
            const int src = static_cast<int>(m_wizardAxisSrc[s]);
            if (src >= 1 && src <= 6) used[src - 1] = true;
        }
        int chosen = -1;
        int chosenAbs = 0;
        int promptAbs = deltas[axisStep];
        if (promptAbs < 0) promptAbs = -promptAbs;
        if (promptAbs > 12000 && !used[axisStep]) {
            chosen = axisStep;
            chosenAbs = promptAbs;
        } else {
            for (int i = 0; i < 6; ++i) {
                if (used[i]) continue;
                int d = deltas[i];
                if (d < 0) d = -d;
                if (d > 12000 && d > chosenAbs) {
                    chosen = i;
                    chosenAbs = d;
                }
            }
        }
        if (chosen < 0) return;
        m_wizardBestAxis = chosen;
        m_wizardBestDelta = chosenAbs;

        const int source = chosen + 1; // 1 LX .. 6 RT
        const bool invert = (deltas[chosen] < 0);
        if (axisStep < 4) {
            m_wizardAxisSrc[axisStep] = static_cast<unsigned char>(source);
            m_wizardAxisInv[axisStep] = invert ? 1u : 0u;
        }
        AdvanceWizard();
    }

    const char* WizardStepPrompt(int step) {
        if (step < kWizardButtonSteps) {
            static char s_prompt[128];
            _snprintf(s_prompt, sizeof(s_prompt) - 1, "%s", RemapName(step));
            s_prompt[sizeof(s_prompt) - 1] = '\0';
            return s_prompt;
        }
        switch (step - kWizardButtonSteps) {
            case 0: return MText(MT_AXIS_LX);
            case 1: return MText(MT_AXIS_LY);
            case 2: return MText(MT_AXIS_RX);
            case 3: return MText(MT_AXIS_RY);
            default: return "?";
        }
    }

    void DrawRemapControllerPanel(float x, float y, float w, float h, int highlight) {
        const float u = m_renderer.GetUiScale();
        const AnyLinkHidSlotInfo* slot = FirstControllerSlot();
        const PadArtId art = m_padTester.Art();
        const float top = y + 6.0f * u;

        // highlight: 0..16 boton del remapeo, 17..20 eje (LX, LY, RX, RY), -1 ninguno.
        static const unsigned char kTarget[21] = {
            PT_UP, PT_DOWN, PT_LEFT, PT_RIGHT, PT_START, PT_SELECT, PT_LTHUMB, PT_RTHUMB, PT_LSHOULDER, PT_RSHOULDER,
            PT_A, PT_B, PT_X, PT_Y, PT_HOTKEY, PT_LTRIGGER, PT_RTRIGGER, PT_LS_RIGHT, PT_LS_UP, PT_RS_RIGHT, PT_RS_UP
        };
        PadMark mark;
        mark.dx = mark.dy = 0;
        mark.ctl = highlight >= 0 && highlight < 21 ? PadArt_ControlForTarget(art, kTarget[highlight], mark.dx, mark.dy) : -1;
        if (m_ui.Flow()) {
            const CompactBox b = CompactFlow::Get().Picture(0.34f);
            m_padView.Draw(m_renderer, art, b.x, b.y, b.w, b.h, m_padTester.Drawn(), mark.ctl >= 0 ? &mark : NULL, m_timeSec);
        } else {
            m_padView.Draw(m_renderer, art, x, top + 18.0f * u, w, h - 30.0f * u, m_padTester.Drawn(),
                           mark.ctl >= 0 ? &mark : NULL, m_timeSec);
        }

        char buf[192];
        if (m_advancedMode) {
            _snprintf(buf, sizeof(buf) - 1, "LAYOUT: %s   %s   %04X:%04X",
                      PadScreen_ArtTitle(art),
                      slot ? ((((slot->transport & 0x0Fu) == 2u) ? "BT" : "USB")) : "XINPUT",
                      slot ? static_cast<unsigned>(slot->vid) : 0u,
                      slot ? static_cast<unsigned>(slot->pid) : 0u);
        } else {
            _snprintf(buf, sizeof(buf) - 1, "LAYOUT: %s   %s",
                      PadScreen_ArtTitle(art),
                      slot ? ((((slot->transport & 0x0Fu) == 2u) ? "BT" : "USB")) : "XINPUT");
        }
        buf[sizeof(buf) - 1] = '\0';
        m_ui.DrawTextTruncated(x, top, w, ClampF(1.10f * u, 0.70f, 1.55f),
                                     g_colTextDim, buf, TEXT_ALIGN_CENTER);
    }

    void RenderSubRemap(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        float hintScale = ClampF(1.35f * u, 0.85f, 1.9f);

        // Lista a la izquierda, mando grafico a la derecha.
        const float contentTop = py + 92.0f * u;
        const float contentH   = ph - 112.0f * u;
        const float contentW   = pw - 40.0f * u;
        const float gap        = 14.0f * u;
        const float listW      = contentW * 0.56f;
        const float diagX      = px + 20.0f * u + listW + gap;
        const float diagW      = contentW - listW - gap;

        if (m_wizardActive) {
            char line[256];
            _snprintf(line, sizeof(line) - 1, "%s  %d/%d", MText(MT_REMAP_WIZARD),
                      m_wizardStep + 1, kWizardTotalSteps);
            line[sizeof(line) - 1] = '\0';
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 40.0f * u, listW,
                                         ClampF(1.7f * u, 1.0f, 2.3f), g_colTextDim, line);

            m_ui.DrawTextTruncated(px + 22.0f * u, py + 100.0f * u, listW,
                                         ClampF(2.2f * u, 1.2f, 3.0f), g_colLimeTop,
                                         WizardStepPrompt(m_wizardStep));

            const unsigned int elapsed = AnyLink_NowMs() - m_wizardStepStart;
            const unsigned int remain = (elapsed < 8000u) ? ((8000u - elapsed) + 999u) / 1000u : 0u;
            _snprintf(line, sizeof(line) - 1, MText(MT_WIZ_SECONDS), remain);
            line[sizeof(line) - 1] = '\0';
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 170.0f * u, listW,
                                         hintScale, g_colTextDim, line);
            m_ui.DrawTextTruncated(px + 22.0f * u, py + 215.0f * u, listW,
                                         ClampF(1.15f * u, 0.72f, 1.6f), g_colTextDim,
                                         MText(MT_WIZ_HOLD_CANCEL));

            DrawRemapControllerPanel(diagX, contentTop, diagW, contentH, m_wizardStep);
            return;
        }

        m_ui.DrawTextTruncated(px + 22.0f * u, py + 62.0f * u, listW, hintScale, g_colTextDim,
                                     m_captureActive ? MText(MT_REMAP_WAIT) : MText(MT_REMAP_HINT));

        const int total = kRemapRows;
        const int visible = 7;
        float areaTop = contentTop;
        float areaH   = contentH;
        float rowStep = areaH / static_cast<float>(visible);
        float rowH    = rowStep * 0.84f;
        float rowX    = px + 20.0f * u;
        float rowW    = listW;

        int first = m_remapScroll, shown = visible;
        CompactFlow::Get().List(m_remapCursor, total, first, shown);
        for (int v = 0; v < shown; ++v) {
            int idx = first + v;
            if (idx >= total) break;
            const bool sel = (idx == m_remapCursor);
            char badge[64];
            const char* label = "?";
            if (idx == 0) {
                label = MText(MT_REMAP_WIZARD);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else if (idx == 1) {
                label = MText(MT_REMAP_SWAP_AB);
                _snprintf(badge, sizeof(badge) - 1, "%s",
                          (m_remapExt.swapAB != 0u) ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 2) {
                label = MText(MT_REMAP_LS_TO_DPAD);
                _snprintf(badge, sizeof(badge) - 1, "%s",
                          m_lsToDpad ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx == 20) {
                label = MText(MT_GUITAR_LABEL);
                _snprintf(badge, sizeof(badge) - 1, "%s",
                          (m_remapExt.guitarMode != 0u) ? MText(MT_ON) : MText(MT_OFF));
            } else if (idx >= kRemapRowRb4 && idx < kRemapRowReset) {
                const int opt = idx - kRemapRowRb4;
                label = MText(static_cast<ManagerText>(MT_RB4_PICKUP + opt));
                Rb4OptionText(opt, badge, sizeof(badge));
            } else if (idx == kRemapRowReset) {
                label = MText(MT_REMAP_RESET);
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_PRESS_A));
            } else {
                const int ti = idx - 3;
                if (ti >= 0 && ti < 17) {
                    label = RemapName(ti);
                    unsigned char p = m_hidStatus.remap[ti];
                    if (p == 0u) _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_DEFAULT));
                    else if (p == 255u) _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_OFF));
                    else _snprintf(badge, sizeof(badge) - 1, "B%u", static_cast<unsigned>(p));
                } else {
                    _snprintf(badge, sizeof(badge) - 1, "?");
                }
            }
            badge[sizeof(badge) - 1] = '\0';
            DrawMenuRow(rowX, areaTop + rowStep * v, rowW, rowH,
                        label, badge, sel, EaseOutCubic(RowLerp(v)));
        }

        float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_remapScroll > 0) m_ui.DrawArrow(px + 20.0f * u + listW - 10.0f * u, areaTop - 16.0f * u, arrowScale, g_colLimeTop, "^");
        if (m_remapScroll + visible < total) m_ui.DrawArrow(px + 20.0f * u + listW - 10.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");

        int hl = -1;
        if (m_captureActive) hl = m_captureTarget;
        else if (m_remapCursor >= 3 && m_remapCursor <= 19) hl = m_remapCursor - 3;
        DrawRemapControllerPanel(diagX, contentTop, diagW, contentH, hl);
    }
    // Iconos 2D de dispositivo (trazo simple, sin texturas externas).
    void DrawDeviceGlyph(int kind, float x, float y, float s, DWORD col) {
        m_renderer.SetBlendAlpha();
        if (kind == 1) { // mando
            m_renderer.DrawRectSolid(x, y + s * 0.22f, s, s * 0.56f, col);
            m_renderer.DrawCircleSolid(x + s * 0.26f, y + s * 0.50f, s * 0.13f, col, col, 10);
            m_renderer.DrawCircleSolid(x + s * 0.74f, y + s * 0.50f, s * 0.13f, col, col, 10);
            m_renderer.DrawRectSolid(x + s * 0.40f, y + s * 0.36f, s * 0.20f, s * 0.05f, col);
            m_renderer.DrawRectSolid(x + s * 0.475f, y + s * 0.285f, s * 0.05f, s * 0.20f, col);
        } else if (kind == 2) { // teclado
            m_renderer.DrawRectSolid(x, y + s * 0.30f, s, s * 0.44f, col);
            for (int r = 0; r < 2; ++r) {
                for (int c = 0; c < 3; ++c) {
                    m_renderer.DrawRectSolid(x + s * (0.10f + c * 0.28f), y + s * (0.40f + r * 0.15f),
                                             s * 0.16f, s * 0.06f, D3DCOLOR_ARGB(255, 10, 40, 12));
                }
            }
        } else if (kind == 3) { // raton
            m_renderer.DrawRectSolid(x + s * 0.20f, y + s * 0.14f, s * 0.60f, s * 0.72f, col);
            m_renderer.DrawRectSolid(x + s * 0.475f, y + s * 0.20f, s * 0.05f, s * 0.18f,
                                     D3DCOLOR_ARGB(255, 10, 40, 12));
        } else if (kind == 9) { // audio (auriculares)
            m_renderer.DrawCircleSolid(x + s * 0.5f, y + s * 0.45f, s * 0.34f, col, col, 14);
            m_renderer.DrawCircleSolid(x + s * 0.5f, y + s * 0.45f, s * 0.24f,
                                       D3DCOLOR_ARGB(255, 8, 34, 10), D3DCOLOR_ARGB(255, 8, 34, 10), 14);
            m_renderer.DrawRectSolid(x + s * 0.10f, y + s * 0.42f, s * 0.16f, s * 0.40f, col);
            m_renderer.DrawRectSolid(x + s * 0.74f, y + s * 0.42f, s * 0.16f, s * 0.40f, col);
        } else {
            m_renderer.DrawRectSolid(x + s * 0.18f, y + s * 0.18f, s * 0.64f, s * 0.64f, col);
        }
    }

    const char* LivePadText(char* buf, int size) const {
        const int p = (m_activePlayer >= 0 && m_activePlayer < 4) ? m_activePlayer : 0;
        XINPUT_STATE xst;
        memset(&xst, 0, sizeof(xst));
        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        bool hasData = false;
        int labelP = p + 1;

        if (XInputGetState(static_cast<DWORD>(p), &xst) == ERROR_SUCCESS) {
            btns = xst.Gamepad.wButtons;
            lt   = xst.Gamepad.bLeftTrigger;
            rt   = xst.Gamepad.bRightTrigger;
            lx   = xst.Gamepad.sThumbLX;
            ly   = xst.Gamepad.sThumbLY;
            rx   = xst.Gamepad.sThumbRX;
            ry   = xst.Gamepad.sThumbRY;
            hasData = true;
        } else if (m_hidStatus.attached && m_hidStatus.ready) {
            btns = m_hidStatus.buttons;
            lt   = m_hidStatus.leftTrigger;
            rt   = m_hidStatus.rightTrigger;
            lx   = m_hidStatus.leftX;
            ly   = m_hidStatus.leftY;
            rx   = m_hidStatus.rightX;
            ry   = m_hidStatus.rightY;
            hasData = true;
        }

        if (!hasData) {
            _snprintf(buf, size - 1, m_hidStatus.attached ? MText(MT_STATE_STARTING) : MText(MT_PAD_NONE));
            buf[size - 1] = '\0';
            return buf;
        }

        char tmp[480];
        tmp[0] = '\0';
        if (btns & 0x1000) strcat(tmp, "A ");
        if (btns & 0x2000) strcat(tmp, "B ");
        if (btns & 0x4000) strcat(tmp, "X ");
        if (btns & 0x8000) strcat(tmp, "Y ");
        if (btns & 0x0100) strcat(tmp, "LB ");
        if (btns & 0x0200) strcat(tmp, "RB ");
        if (btns & 0x0010) strcat(tmp, "START ");
        if (btns & 0x0020) strcat(tmp, "BACK ");
        if (btns & 0x0001) { strcat(tmp, MText(MT_DIR_UP)); strcat(tmp, " "); }
        if (btns & 0x0002) { strcat(tmp, MText(MT_DIR_DOWN)); strcat(tmp, " "); }
        if (btns & 0x0004) { strcat(tmp, MText(MT_DIR_LEFT)); strcat(tmp, " "); }
        if (btns & 0x0008) { strcat(tmp, MText(MT_DIR_RIGHT)); strcat(tmp, " "); }
        if (tmp[0] == '\0') {
            if (lt > 10 || rt > 10) {
                _snprintf(tmp, sizeof(tmp) - 1, "LT%u RT%u", static_cast<unsigned>(lt), static_cast<unsigned>(rt));
            } else if (lx > 9000 || lx < -9000 || ly > 9000 || ly < -9000) {
                _snprintf(tmp, sizeof(tmp) - 1, "L %d,%d", static_cast<int>(lx), static_cast<int>(ly));
            } else if (rx > 9000 || rx < -9000 || ry > 9000 || ry < -9000) {
                _snprintf(tmp, sizeof(tmp) - 1, "R %d,%d", static_cast<int>(rx), static_cast<int>(ry));
            } else {
                _snprintf(tmp, sizeof(tmp) - 1, "%s", MText(MT_STATE_NEUTRAL));
            }
        }
        tmp[sizeof(tmp) - 1] = '\0';
        _snprintf(buf, size - 1, "P%d: %s", labelP, tmp);
        buf[size - 1] = '\0';
        return buf;
    }

    // Parsea líneas "0xXXXXXXXX" (una por titulo) a un array.
    static int ParseTitleIds(const char* text, unsigned long* out, int maxCount) {
        int n = 0;
        if (!text || !out || maxCount <= 0) return 0;
        const char* p = text;
        while (*p && n < maxCount) {
            const char* hex = strstr(p, "0x");
            if (!hex) hex = strstr(p, "0X");
            if (!hex) break;
            char* end = NULL;
            const unsigned long v = strtoul(hex, &end, 16);
            if (!end || end == hex) break;
            if (v != 0u) out[n++] = v;
            p = end;
        }
        return n;
    }

    // Lee excepciones y titulos vistos del plugin. Los titulos vistos que ya
    // estan excluidos no se duplican en la lista inferior.
    void RefreshTitleLists() {
        char buf[1200];
        m_titleExcCount = 0;
        m_titleSeenCount = 0;

        if (m_ipc.GetTitleExceptions(buf, sizeof(buf))) {
            m_titleExcCount = ParseTitleIds(buf, m_titleExc, TITLE_EXC_MAX);
        }

        if (m_ipc.GetSeenTitles(buf, sizeof(buf))) {
            unsigned long seen[TITLE_SEEN_MAX];
            const int seenN = ParseTitleIds(buf, seen, TITLE_SEEN_MAX);
            for (int i = 0; i < seenN; ++i) {
                if (seen[i] == 0u) continue;
                bool dup = false;
                for (int e = 0; e < m_titleExcCount && !dup; ++e) {
                    if (m_titleExc[e] == seen[i]) dup = true;
                }
                for (int s = 0; s < m_titleSeenCount && !dup; ++s) {
                    if (m_titleSeen[s] == seen[i]) dup = true;
                }
                if (!dup) m_titleSeen[m_titleSeenCount++] = seen[i];
            }
        }

        const int total = m_titleExcCount + m_titleSeenCount;
        if (m_excCursor >= total) m_excCursor = (total > 0) ? (total - 1) : 0;
        if (m_excCursor < 0) m_excCursor = 0;
        if (m_excScroll > m_excCursor) m_excScroll = m_excCursor;
        if (m_excScroll < 0) m_excScroll = 0;
    }

    void RenderSubExceptions(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const float rowX  = px + 20.0f * u;
        const float rowW  = pw - 40.0f * u;
        const float rowsTop = py + 104.0f * u;
        const float areaH   = ph - 126.0f * u;
        const int   visible = 7;
        const float rowStep = areaH / static_cast<float>(visible);
        const float rowH    = rowStep * 0.86f;

        m_ui.DrawTextTruncated(px + 22.0f * u, py + 58.0f * u, pw - 44.0f * u,
                                     ClampF(1.22f * u, 0.78f, 1.65f), g_colTextDim, MText(MT_EXC_HINT));

        m_ui.DrawTextTruncated(rowX, py + 84.0f * u, rowW,
                                     ClampF(1.18f * u, 0.76f, 1.55f), g_colLimeTop,
                                     MText(MT_EXC_HEADER));

        const int total = m_titleExcCount + m_titleSeenCount;
        if (total == 0) {
            m_ui.DrawTextTruncated(px + 22.0f * u, rowsTop, pw - 44.0f * u,
                                         ClampF(1.45f * u, 0.85f, 1.95f), g_colTextLight,
                                         MText(MT_EXC_EMPTY));
            return;
        }

        int first = m_excScroll, shown = visible;
        CompactFlow::Get().List(m_excCursor, total, first, shown);
        for (int v = 0; v < shown; ++v) {
            const int idx = first + v;
            if (idx >= total) break;

            char label[48];
            char badge[56];
            if (idx < m_titleExcCount) {
                _snprintf(label, sizeof(label) - 1, "0x%08X", static_cast<unsigned>(m_titleExc[idx]));
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_EMU_OFF));
            } else {
                const int si = idx - m_titleExcCount;
                _snprintf(label, sizeof(label) - 1, "0x%08X", static_cast<unsigned>(m_titleSeen[si]));
                _snprintf(badge, sizeof(badge) - 1, "%s", MText(MT_EXC_SEEN));
            }
            label[sizeof(label) - 1] = '\0';
            badge[sizeof(badge) - 1] = '\0';

            DrawMenuRow(rowX, rowsTop + rowStep * static_cast<float>(v), rowW, rowH,
                        label, badge, (m_excCursor == idx), EaseOutCubic(RowLerp(v)));
        }

        const float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_excScroll > 0) {
            m_ui.DrawArrow(px + pw - 22.0f * u, rowsTop - 14.0f * u, arrowScale, g_colLimeTop, "^");
        }
        if (m_excScroll + visible < total) {
            m_ui.DrawArrow(px + pw - 22.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");
        }
    }

    void RenderSubControls(float px, float py, float pw, float ph) {
        const float u = m_renderer.GetUiScale();
        const AnyLinkHidStatus& h = m_hidStatus;

        // Icono + linea de estado del dispositivo.
        const int glyphKind = (h.attached && h.kind != 0) ? static_cast<int>(h.kind) : 0;
        if (!m_ui.Flow()) DrawDeviceGlyph(glyphKind, px + 22.0f * u, py + 58.0f * u, 20.0f * u,
                        h.attached ? D3DCOLOR_ARGB(255, 194, 238, 42) : D3DCOLOR_ARGB(160, 120, 180, 120));

        char info[256];
        if (!m_localHidEnabled) {
            _snprintf(info, sizeof(info) - 1, "%s", MText(MT_CAPTURE_OFF));
        } else if (h.attached) {
            const char* bus = ((h.transport & 0x0Fu) == 2u) ? "BT" : "USB";
            if (m_advancedMode) {
                if (h.deviceCount > 1u) {
                    _snprintf(info, sizeof(info) - 1, MText(MT_DEVICES_FORMAT),
                              h.name[0] ? h.name : "HID", bus, ProtocolShort(h.hidProtocol),
                              static_cast<unsigned>(h.vid), static_cast<unsigned>(h.pid),
                              static_cast<unsigned>(h.deviceCount));
                } else {
                    _snprintf(info, sizeof(info) - 1, "%s [%s] | %s | %04X:%04X | %s",
                              h.name[0] ? h.name : "HID", bus, ProtocolShort(h.hidProtocol),
                              static_cast<unsigned>(h.vid), static_cast<unsigned>(h.pid),
                              h.ready ? MText(MT_READY) : MText(MT_INIT));
                }
            } else if (h.deviceCount > 1u) {
                _snprintf(info, sizeof(info) - 1, "%s (%s) +%u",
                          h.name[0] ? h.name : "HID", bus,
                          static_cast<unsigned>(h.deviceCount - 1u));
            } else {
                _snprintf(info, sizeof(info) - 1, "%s (%s) - %s",
                          h.name[0] ? h.name : "HID", bus,
                          h.ready ? MText(MT_READY) : MText(MT_INIT));
            }
        } else {
            _snprintf(info, sizeof(info) - 1, "%s",
                      m_advancedMode ? MText(MT_NO_HID) : MText(MT_CONNECT_PAD_HINT));
        }
        info[sizeof(info) - 1] = '\0';
        float infoScale = ClampF(1.38f * u, 0.85f, 1.9f);
        m_ui.DrawTextTruncated(px + 50.0f * u, py + 62.0f * u, pw - 74.0f * u, infoScale, g_colTextDim, info);

        // Barra de jugadores P1 / P2 / P3 / P4 con distincion USB/BT/Nativo y jugador activo.
        const float stripY = py + 86.0f * u;
        const float stripH = 30.0f * u;
        const float rowX   = px + 20.0f * u;
        const float rowW   = pw - 40.0f * u;
        const float gap    = 6.0f * u;
        const float pillW  = (rowW - gap * 3.0f) * 0.25f;
        const float pillScale = ClampF(1.18f * u, 1.0f, 1.75f);
        char players[320];      // la barra, en una linea para la maqueta compacta
        players[0] = '\0';

        for (int p = 0; p < 4; ++p) {
            const AnyLinkHidSlotInfo* match = NULL;
            for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
                const unsigned char pAssign = static_cast<unsigned char>((h.slots[si].transport >> 4) & 0x0Fu);
                if (pAssign == static_cast<unsigned char>(p + 1)) {
                    match = &h.slots[si];
                    break;
                }
            }
            XINPUT_STATE pSt;
            memset(&pSt, 0, sizeof(pSt));
            const bool xConnected = (XInputGetState(static_cast<DWORD>(p), &pSt) == ERROR_SUCCESS);
            const bool isCtrlUi   = (p == m_activePlayer);

            char pillTxt[80];
            if (match) {
                char shortName[14];
                _snprintf(shortName, sizeof(shortName) - 1, "%s", match->name[0] ? match->name : "HID");
                shortName[13] = '\0';
                // Formato corto: el nombre completo se ve en la linea de estado.
                // Aqui prima la legibilidad en 480i.
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d %s",
                          isCtrlUi ? "*" : "", p + 1, shortName);
            } else if (xConnected) {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d 360", isCtrlUi ? "*" : "", p + 1);
            } else {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "P%d %s", p + 1, MText(MT_FREE));
            }
            pillTxt[sizeof(pillTxt) - 1] = '\0';
            if (m_ui.Flow()) {
                strncat(players, p ? "  |  " : "", sizeof(players) - strlen(players) - 1u);
                strncat(players, pillTxt, sizeof(players) - strlen(players) - 1u);
                if (p == 3) CompactFlow::Get().Text(g_colTextLight, players);
                continue;
            }

            const float pillX = rowX + static_cast<float>(p) * (pillW + gap);
            const bool occupied = (match != NULL || xConnected);
            const D3DCOLOR bgTop = isCtrlUi ? g_colLimeTop : (occupied ? D3DCOLOR_ARGB(220, 22, 68, 28) : D3DCOLOR_ARGB(170, 10, 26, 14));
            const D3DCOLOR bgBot = isCtrlUi ? g_colLimeBot : (occupied ? D3DCOLOR_ARGB(220, 12, 40, 16) : D3DCOLOR_ARGB(170, 6, 16, 8));
            const D3DCOLOR edge  = isCtrlUi ? D3DCOLOR_ARGB(255, 240, 255, 175) : g_colPanelEdge;
            const D3DCOLOR tCol  = isCtrlUi ? g_colTextDark : (occupied ? g_colTextLight : g_colTextDim);

            m_ui.DrawBeveledPanel(pillX, stripY, pillW, stripH, 4.0f * u, 4.0f * u,
                                        bgTop, bgBot, edge, g_colPanelSheen);
            const float pillTextY = stripY + (stripH - 8.0f * pillScale) * 0.5f;
            m_ui.DrawTextTruncated(pillX + 6.0f * u, pillTextY, pillW - 12.0f * u,
                                         pillScale, tCol, pillTxt);
        }

        // Bateria / conexion.
        char battTxt[96];
        if (!h.attached) {
            _snprintf(battTxt, sizeof(battTxt) - 1, "%s", MText(MT_NO_REPORT));
        } else if (h.battery == 0xFF) {
            _snprintf(battTxt, sizeof(battTxt) - 1, "%s (%s)", MText(MT_NO_REPORT),
                      ((h.transport & 0x0Fu) == 2u) ? "BT" : "USB");
        } else {
            _snprintf(battTxt, sizeof(battTxt) - 1, "%u%%", static_cast<unsigned>(h.battery));
        }
        battTxt[sizeof(battTxt) - 1] = '\0';

        char injectTxt[80];
        if (!h.injectAvailable) {
            _snprintf(injectTxt, sizeof(injectTxt) - 1, "%s", MText(MT_UNAVAILABLE));
        } else if (h.injectActive) {
            char list[24];
            list[0] = '\0';
            const unsigned char mask = (h.reservedHid != 0u) ? h.reservedHid
                : ((h.injectUser < 4u) ? static_cast<unsigned char>(1u << h.injectUser) : 0u);
            for (int p = 0; p < 4; ++p) {
                if (mask & (1u << p)) {
                    char tag[6];
                    _snprintf(tag, sizeof(tag) - 1, "%sP%d", list[0] ? " " : "", p + 1);
                    tag[5] = '\0';
                    strncat(list, tag, sizeof(list) - strlen(list) - 1);
                }
            }
            if (list[0] != '\0') _snprintf(injectTxt, sizeof(injectTxt) - 1, "%s: %s", MText(MT_ACTIVE), list);
            else _snprintf(injectTxt, sizeof(injectTxt) - 1, "P%u", static_cast<unsigned>(h.injectUser) + 1u);
        } else {
            _snprintf(injectTxt, sizeof(injectTxt) - 1, m_localHidInject ? MText(MT_WAITING) : MText(MT_OFF));
        }
        injectTxt[sizeof(injectTxt) - 1] = '\0';

        char liveTxt[96];
        LivePadText(liveTxt, sizeof(liveTxt));

        char kbmTxt[96];
        if (!m_localHidKbm) _snprintf(kbmTxt, sizeof(kbmTxt) - 1, "%s", MText(MT_OFF));
        else if (h.keyboardConnected || h.mouseConnected) {
            _snprintf(kbmTxt, sizeof(kbmTxt) - 1, "K:%02X M:%u", static_cast<unsigned>(h.lastKey),
                      static_cast<unsigned>(h.mouseButtons));
        } else _snprintf(kbmTxt, sizeof(kbmTxt) - 1, "%s", MText(MT_ON));
        kbmTxt[sizeof(kbmTxt) - 1] = '\0';

        const int totalCtrl = CtrlItemCount();
        const int visibleCtrl = 7;
        float rowsTop = py + 124.0f * u;
        float areaH   = ph - (h.conflicts ? 168.0f : 146.0f) * u;
        float rowStep = areaH / static_cast<float>(visibleCtrl);
        float rowH    = rowStep * 0.84f;

        char excBadge[64];
        _snprintf(excBadge, sizeof(excBadge) - 1, MText(MT_EXC_COUNT), static_cast<unsigned>(m_titleExcCount));
        excBadge[sizeof(excBadge) - 1] = '\0';

        const char* ctrlLabels[CTRL_ITEM_COUNT] = {
            MText(MT_CTRL_CAPTURE),
            MText(MT_CTRL_BATTERY),
            MText(MT_CTRL_VIRTUAL),
            MText(MT_CTRL_GENERIC),
            MText(MT_CTRL_KBM),
            MText(MT_KBM_TITLE),
            MText(MT_ANALOG_TITLE),
            MText(MT_CTRL_TEST),
            MText(MT_CTRL_REMAP),
            MText(MT_CTRL_RESET_REMAP),
            MText(MT_EXC_TITLE),
            MText(MT_GUIDE_PANEL),
            MText(MT_CTRL_DISCONNECT_PADS),
            MText(MT_PERIPH_TITLE),
            MText(MT_PADS_TITLE),
            MText(MT_PADWIZ_TITLE),
            MText(MT_LAYOUTS_TITLE),
            MText(MT_PROF_TITLE)
        };
        const char* ctrlBadges[CTRL_ITEM_COUNT] = {
            m_localHidEnabled ? MText(MT_ENABLED) : MText(MT_DISABLED),
            battTxt,
            injectTxt,
            m_localHidGeneric ? MText(MT_ON) : MText(MT_OFF),
            kbmTxt,
            m_hidStatus.kbmEnabled ? MText(MT_ON) : MText(MT_OFF),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            excBadge,
            m_localGuidePanel ? MText(MT_ON) : MText(MT_OFF),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            MText(MT_PRESS_A),
            m_flags[ANYLINK_FLAG_PROFILES] ? MText(MT_ON) : MText(MT_OFF)
        };

        int first = m_controlsScroll, shown = visibleCtrl;
        CompactFlow::Get().List(m_controlsCursor, totalCtrl, first, shown);
        for (int v = 0; v < shown; ++v) {
            const int idx = first + v;
            if (idx >= totalCtrl) break;
            const CtrlItemId item = CtrlItemAt(idx);
            DrawMenuRow(rowX, rowsTop + rowStep * static_cast<float>(v), rowW, rowH,
                        ctrlLabels[item], ctrlBadges[item], m_controlsCursor == idx,
                        EaseOutCubic(RowLerp(v)));
        }

        float arrowScale = ClampF(1.7f * u, 1.0f, 2.3f);
        if (m_controlsScroll > 0) {
            m_ui.DrawArrow(px + pw - 22.0f * u, rowsTop - 14.0f * u, arrowScale, g_colLimeTop, "^");
        }
        if (m_controlsScroll + visibleCtrl < totalCtrl) {
            m_ui.DrawArrow(px + pw - 22.0f * u, py + ph - 22.0f * u, arrowScale, g_colLimeTop, "v");
        }

        if (h.conflicts) {
            char conflict[512];
            m_ui.DrawTextTruncated(px + 22.0f * u, py + ph - 26.0f * u, pw - 44.0f * u,
                                         ClampF(1.25f * u, 0.8f, 1.8f),
                                         D3DCOLOR_ARGB(255, 255, 190, 70),
                                         UiPluginText(h.conflictText, conflict, sizeof(conflict)));
        }
    }

    // Identificacion compartida con los tests host (VID/PID + marca/modelo).
    static PadDiagramLayout LayoutFromSlot(const AnyLinkHidSlotInfo* s) {
        if (!s) return PAD_LAYOUT_XBOX; // XInput nativo (Xbox 360)
        return ControllerLayout_FromDevice(s->vid, s->pid,
                                           static_cast<u8>(s->brand),
                                           static_cast<u8>(s->model),
                                           static_cast<u8>(s->protocol));
    }

    static const char* PadLayoutName(PadDiagramLayout l) {
        return ControllerLayout_Name(l);
    }

    const AnyLinkHidSlotInfo* FindSlotForPlayer(int p) const {
        const AnyLinkHidStatus& h = m_hidStatus;
        for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
            const unsigned char pAssign = static_cast<unsigned char>((h.slots[si].transport >> 4) & 0x0Fu);
            if (pAssign == static_cast<unsigned char>(p + 1)) return &h.slots[si];
        }
        return NULL;
    }

    const AnyLinkHidSlotInfo* FirstControllerSlot() const {
        const AnyLinkHidStatus& h = m_hidStatus;
        for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
            if (h.slots[si].attached) return &h.slots[si];
        }
        return NULL;
    }

    // Primer jugador asignado a un mando HID (BT/USB). Devuelve -1 si no hay.
    int FirstHidPlayer() const {
        const AnyLinkHidStatus& h = m_hidStatus;
        for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
            if (!h.slots[si].attached) continue;
            const int p = static_cast<int>((h.slots[si].transport >> 4) & 0x0Fu) - 1;
            if (p >= 0 && p < 4) return p;
        }
        return -1;
    }

    // Lo que el probador y el asistente necesitan del Manager.
    class PadBridge : public PadHost {
    public:
        ManagerApp* app;
        PadBridge() : app(NULL) { memset(m_sub, 0, sizeof(m_sub)); memset(m_subMs, 0, sizeof(m_subMs)); }
        virtual bool QueryPad(int index, u32 titleId, AnyLinkPadMapInfo& out) {
            return app->m_attached && app->m_ipc.QueryPad(static_cast<unsigned long>(index), titleId, out);
        }
        virtual bool PadOp(u32 op, u32 arg, AnyLinkPadMapInfo& io) {
            return app->m_attached && app->m_ipc.PadMapOp(op, arg, io);
        }
        virtual bool ReadPlayer(int player, PadArtState& st, PadArtDevice& dev) {
            WORD btns = 0u;
            const AnyLinkHidSlotInfo* slot = app->FindSlotForPlayer(player);
            if (!slot && player == 0) {
                // Sin nadie en el puerto 1, GetLivePad da el primer mando del plugin: vale si aun
                // no tiene jugador; si es el de otro, aqui no hay nadie.
                XINPUT_STATE x;
                if (XInputGetState(0u, &x) != ERROR_SUCCESS) {
                    slot = app->FirstControllerSlot();
                    const int owner = slot ? static_cast<int>((slot->transport >> 4) & 0x0Fu) : 0;
                    if (!slot || (owner >= 1 && owner <= 4)) return false;
                }
            }
            if (!app->GetLivePad(player, btns, st.lt, st.rt, st.lx, st.ly, st.rx, st.ry)) return false;
            st.buttons = btns;
            if (slot) {
                dev.vid = slot->vid;
                dev.pid = slot->pid;
                dev.brand = slot->brand;
                dev.model = slot->model;
                dev.protocol = slot->protocol;
            } else {
                dev.vid = 0x045Eu;          // mando de 360 de la consola: el subtipo dice cual
                dev.pid = 0x028Eu;
                dev.xinputSubtype = Subtype(player);
            }
            return true;
        }
        virtual bool NewDevice(char* out, int cap) {
            // El ultimo que se enchufo.
            char text[220];
            unsigned long n = 0;
            while (app->m_ipc.NewDevice(n, text, sizeof(text))) ++n;
            return n != 0ul && app->m_ipc.NewDevice(n - 1ul, out, static_cast<unsigned long>(cap));
        }
        virtual const char* PlayerName(int player) {
            const AnyLinkHidSlotInfo* slot = app->FindSlotForPlayer(player);
            return slot ? slot->name : "";
        }
        virtual unsigned NowMs() { return AnyLink_NowMs(); }
        virtual void Toast(const char* text) { app->ShowToast(text); }
        virtual int TitleCount() { return app->m_titleSeenCount; }
        virtual u32 TitleAt(int i) { return app->m_titleSeen[i]; }
        virtual bool SaveExport(const char* file, const char* text, int len, char* shown, int cap) {
            FILE* f = fopen("Hdd1:\\Apps\\AnyLink 360\\config.ini", "rb");
            FILE* g = f ? NULL : fopen("Usb0:\\Apps\\AnyLink 360\\config.ini", "rb");
            const char* root = g ? "Usb0:" : "Hdd1:";
            if (f) fclose(f);
            if (g) fclose(g);
            static const char* const kDir[3] = { "\\Apps", "\\Apps\\AnyLink 360", "\\Apps\\AnyLink 360\\export" };
            char path[128];
            for (int i = 0; i < 3; ++i) {
                _snprintf(path, sizeof(path) - 1u, "%s%s", root, kDir[i]);
                path[sizeof(path) - 1u] = '\0';
                CreateDirectoryA(path, NULL);
            }
            _snprintf(shown, static_cast<size_t>(cap - 1), "%s%s\\%s", root, kDir[2], file);
            shown[cap - 1] = '\0';
            FileTxnFs fs;
            const bool ok = FileTxn_WriteBuffer(fs, shown, text, static_cast<size_t>(len), false) == TXN_OK;
            ManagerLog("[MANDOS] exportar %s ok=%d", shown, ok ? 1 : 0);
            return ok;
        }

    private:
        unsigned char Subtype(int player) {
            const unsigned now = AnyLink_NowMs();
            if (m_subMs[player] == 0u || now - m_subMs[player] >= 1000u) {
                XINPUT_CAPABILITIES caps;
                memset(&caps, 0, sizeof(caps));
                m_sub[player] = XInputGetCapabilities(static_cast<DWORD>(player), 0u, &caps) == ERROR_SUCCESS ? caps.SubType : 0u;
                m_subMs[player] = now | 1u;
            }
            return m_sub[player];
        }
        unsigned char m_sub[4];
        unsigned m_subMs[4];
    };
    friend class PadBridge;

    static PadSkin PadColors() {
        const PadSkin k = { g_colLimeTop, g_colLimeBot, g_colTextDark, g_colTextLight, g_colTextDim,
                            g_colPanelTop, g_colPanelBot, g_colPanelEdge, g_colPanelSheen };
        return k;
    }

    // Mando que se mira en el probador, en la prueba de sticks y en el remapeo.
    void UpdatePadTester() {
        if (m_screen != SCREEN_TESTER && m_screen != SCREEN_ANALOG && m_screen != SCREEN_REMAP) return;
        int player = m_testerPlayer;
        if (m_screen == SCREEN_REMAP) {
            player = FirstHidPlayer();
            if (player < 0) player = m_activePlayer >= 0 && m_activePlayer < 4 ? m_activePlayer : 0;
        }
        m_padTester.Update(m_bridge, player);
    }

    void UpdatePadWizard(const InputState& in) {
        const unsigned int now = AnyLink_NowMs();
        const unsigned int dt = now - m_padWizardMs;
        m_padWizardMs = now;
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (!m_padWizard.Running()) {
            if (k.up || k.down) m_uiAudio.PlayMove();
            else if (k.a || k.left || k.right) m_uiAudio.PlayClick();
        }
        if (!m_padWizard.Update(m_bridge, k, dt > 100u ? 100u : dt)) {
            m_uiAudio.PlayBack();
            m_screen = m_padWizardBack;
            if (m_screen == SCREEN_PROFILES) m_profiles.Resume(m_profileBridge);
        }
    }

    // --- Asistentes de emparejar y de Wi-Fi

    class BtWizBridge : public BtWizHost {
    public:
        ManagerApp* app;
        BtWizBridge() : app(NULL) {}
        virtual bool Status(AnyLinkIpcStatus& out) { return app->m_attached && app->m_ipc.PollStatus(out); }
        virtual bool Scan(bool start) { return app->m_attached && (start ? app->m_ipc.StartScan() : app->m_ipc.StopScan()); }
        virtual bool Connect(const char* mac) { return app->m_attached && app->m_ipc.ConnectDevice(mac); }
        virtual void Disconnect(const char* mac) { if (app->m_attached) app->m_ipc.BtDisconnect(mac, false); }
        virtual void DisconnectAudio() { if (app->m_attached) app->m_ipc.DisconnectDevice(); }
        virtual bool Forget(const char* mac) { return app->m_attached && app->m_ipc.ForgetDeviceByMac(mac); }
        virtual void Save() { if (app->m_attached) app->m_ipc.SaveConfig(); }
        virtual PadHost& Pads() { return app->m_bridge; }
        virtual unsigned Held() {
            unsigned held = 0u;
            bool any = false;
            for (DWORD p = 0; p < 4u; ++p) {
                XINPUT_STATE st;
                memset(&st, 0, sizeof(st));
                if (XInputGetState(p, &st) != ERROR_SUCCESS) continue;
                any = true;
                held |= st.Gamepad.wButtons;
            }
            if (!any && app->m_hidStatus.attached && app->m_hidStatus.ready) held |= app->m_hidStatus.buttons;
            return held;
        }
        virtual unsigned NowMs() { return AnyLink_NowMs(); }
    };
    friend class BtWizBridge;

    class WifiWizBridge : public WifiWizHost {
    public:
        ManagerApp* app;
        WifiWizBridge() : app(NULL) {}
        virtual bool HasWifi() { return app->m_ipc.HasWifi(); }
        virtual bool Attached() { return app->m_attached; }
        virtual bool Info(AnyLinkWifiInfo& out) { return app->m_ipc.WifiInfo(out); }
        virtual int List(unsigned long kind, AnyLinkWifiNet* out, int cap) {
            return static_cast<int>(app->m_ipc.WifiList(kind, out, cap));
        }
        virtual unsigned Do(unsigned long op, unsigned long value, const AnyLinkWifiRequest* req) {
            return app->m_ipc.WifiDo(op, value, req);
        }
        virtual bool ConsoleHasAddress() {
            XNADDR a;
            memset(&a, 0, sizeof(a));
            const DWORD r = XNetGetTitleXnAddr(&a);
            if (r == XNET_GET_XNADDR_PENDING || (r & XNET_GET_XNADDR_NONE) != 0u) return false;
            const unsigned char first = a.ina.S_un.S_un_b.s_b1, second = a.ina.S_un.S_un_b.s_b2;
            return first != 0u && !(first == 169u && second == 254u);
        }
        virtual bool PreferWifi() {
            char v[16];
            return AnyLinkInstaller_ReadText("net_prefer", v, sizeof(v)) && _stricmp(v, "wifi") == 0;
        }
        virtual void AskSsid() {
            app->OpenKeyboard(false, WIFI_NET_WPA2, true);
            app->m_kb.purpose = TEXT_WIZ_SSID;
        }
        virtual void AskPassword(const AnyLinkWifiRequest& net, unsigned char security) {
            app->m_wifiReq = net;       // para el nombre de la red en el teclado
            app->OpenKeyboard(true, security, net.hidden != 0u);
            app->m_kb.purpose = TEXT_WIZ_PASS;
        }
        virtual bool ProbeStart() { return NetProbe_Start(); }
        virtual void ProbeCancel() { NetProbe_Cancel(); }
        virtual NetProbeResult ProbeState() { return NetProbe_State(); }
        virtual void Reboot() { app->RebootConsole(); }
        virtual void OpenWifiScreen() {
            app->m_wiWiz.Leave(*this);
            app->m_screen = SCREEN_WIFI;
            app->m_lastSubScreen = SCREEN_WIFI;
            app->OpenWifiPage(WIFI_PAGE_MAIN);
        }
        virtual unsigned NowMs() { return AnyLink_NowMs(); }
    };
    friend class WifiWizBridge;

    void UpdateLinkWizard(const InputState& in) {
        const bool bt = m_screen == SCREEN_BTWIZ;
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (!bt || !m_btWiz.Testing()) {
            if (k.up || k.down) m_uiAudio.PlayMove();
            else if (k.a || k.x || k.y) m_uiAudio.PlayClick();
            else if (k.b) m_uiAudio.PlayBack();
        }
        if (bt) {
            if (!m_btWiz.Update(m_btHost, k)) {
                m_btWiz.Leave(m_btHost);
                m_screen = SCREEN_HUB;
            }
        } else if (!m_wiWiz.Update(m_wiHost, k)) {
            m_wiWiz.Leave(m_wiHost);
            m_screen = SCREEN_HUB;
        }
    }

    ManagerText WizardPrompt(int screen, char button) const {
        return screen == SCREEN_BTWIZ ? m_btWiz.Prompt(button) : screen == SCREEN_WIWIZ ? m_wiWiz.Prompt(button)
             : screen == SCREEN_CLOUD ? m_cloudScreen.Prompt(button)
             : screen == SCREEN_DEVICES ? m_devices.Prompt(button)
             : screen == SCREEN_PLUGINS ? m_plugins.Prompt(button) : m_backup.Prompt(button);
    }

    // --- Respaldo y restauracion

    class BackupBridge : public BackupHost {
    public:
        ManagerApp* app;
        BackupBridge() : app(NULL) {}
        virtual bool Start(const BackupRequest& rq) {
            BackupRequest full = rq;
            full.appsDir = app->m_appsDir;
            if (app->m_attached) full.adapterMac = app->m_status.adapterMac;
            return BackupTask_Start(full);
        }
        virtual void Cancel() { BackupTask_Cancel(); }
        virtual bool Busy(unsigned& pct) { return BackupTask_Busy(pct); }
        virtual const BackupReply& Reply() { return BackupTask_Reply(); }
        virtual void Close() { BackupTask_Close(); }
        virtual void AskPhrase(ManagerText title) {
            OskField field;
            memset(&field, 0, sizeof(field));
            field.password = true;
            field.minChars = kBackupPhraseMin;
            field.maxChars = 63;
            field.maxBytes = 252;
            app->AskText(TEXT_BACKUP_PHRASE, field, MText(title), MText(MT_BK_PHRASE_HINT));
        }
        virtual void Reboot() { app->RebootConsole(); }
    };
    friend class BackupBridge;

    void UpdateBackup(const InputState& in) {
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (k.up || k.down) m_uiAudio.PlayMove();
        else if (k.a || k.x) m_uiAudio.PlayClick();
        else if (k.b) m_uiAudio.PlayBack();
        if (!m_backup.Update(m_backupHost, k)) {
            m_backup.Leave(m_backupHost);
            m_screen = SCREEN_CONFIG;
            m_lastSubScreen = SCREEN_CONFIG;
        }
    }

    // --- Modo Cloud

    class CloudBridge : public CloudHost {
    public:
        ManagerApp* app;
        CloudBridge() : app(NULL) {}
        virtual unsigned long Cloud(unsigned long op, unsigned long arg) {
            const unsigned long state = app->m_ipc.Cloud(op, arg);
            if (op != ANYLINK_CLOUD_GET && state != 0ul) app->m_ipc.SaveConfig();
            app->m_cloudState = state;
            return state;
        }
        virtual void Reboot() { app->RebootConsole(); }
        virtual void Failed() { app->ShowToast(MText(MT_TOAST_PLUGIN_MISSING)); }
    };
    friend class CloudBridge;

    void UpdateCloud(const InputState& in) {
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (k.up || k.down) m_uiAudio.PlayMove();
        else if (k.a || k.x || k.left || k.right) m_uiAudio.PlayClick();
        else if (k.b) m_uiAudio.PlayBack();
        if (!m_cloudScreen.Update(m_cloudHost, k)) {
            m_screen = SCREEN_CONFIG;
            m_lastSubScreen = SCREEN_CONFIG;
        }
    }

    // --- Reiniciar dispositivos

    class DeviceBridge : public DeviceHost {
    public:
        ManagerApp* app;
        DeviceBridge() : app(NULL) {}
        virtual unsigned long Restart(unsigned long op, unsigned long arg) { return app->m_ipc.DevRestart(op, arg); }
        virtual unsigned PadKinds() {
            AnyLinkHidStatus hid;
            memset(&hid, 0, sizeof(hid));
            if (!app->m_ipc.GetHidStatus(hid)) return 0u;
            unsigned kinds = 0u;
            for (int i = 0; i < 4; ++i) {
                const unsigned char t = hid.slots[i].transport;
                if (!hid.slots[i].attached || (t >> 4) != app->m_activePlayer + 1) continue;
                if ((t & 15u) != 2u) kinds |= 1u << DK_HID;
                if ((t & 15u) != 1u) kinds |= 1u << DK_BT;
            }
            return kinds;
        }
    };
    friend class DeviceBridge;

    void UpdateDevices(const InputState& in) {
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (k.up || k.down) m_uiAudio.PlayMove();
        else if (k.a) m_uiAudio.PlayClick();
        else if (k.b) m_uiAudio.PlayBack();
        if (!m_devices.Update(m_deviceHost, k)) {
            m_screen = SCREEN_CONFIG;
            m_lastSubScreen = SCREEN_CONFIG;
        }
    }

    // --- Plugins de la consola

    class PluginBridge : public PluginHost {
    public:
        ManagerApp* app;
        PluginBridge() : app(NULL) {}
        virtual void Load(PluginView& v, int at) { AnyLinkInstaller_LoadPlugins(app->ActivePluginVariantForInstaller(), v, at); }
        virtual PluginSlotsResult Change(const PluginSource& ini, const PluginEntry& what, int* slot) {
            const int r = AnyLinkInstaller_ChangePlugin(ini, what, slot);
            if (r == PSLOT_OK) app->ShowToast(MText(MT_TOAST_SAVED));
            return static_cast<PluginSlotsResult>(r);
        }
        virtual void Reboot() { app->RebootConsole(); }
    };
    friend class PluginBridge;

    void UpdatePlugins(const InputState& in) {
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (k.up || k.down || k.left || k.right) m_uiAudio.PlayMove();
        else if (k.a || k.x) m_uiAudio.PlayClick();
        else if (k.b) m_uiAudio.PlayBack();
        if (!m_plugins.Update(m_pluginHost, k)) {
            m_screen = SCREEN_CONFIG;
            m_lastSubScreen = SCREEN_CONFIG;
        }
    }

    // Antes de reiniciar, el plugin suelta los enlaces y para la red. La consola se reinicia
    // siempre: al terminar, al vencer el plazo o si el plugin no contesta.
    void RebootConsole() {
        if (m_rebootMs != 0u) return;
        const unsigned long s = m_ipc.DevRestart(ANYLINK_DEV_CLOSE, 1ul);
        if (s == 0ul || (s & 1ul) != 0ul) {
            AnyLinkInstaller_RebootConsole();
            return;
        }
        m_rebootMs = AnyLink_NowMs();
        if (m_rebootMs == 0u) m_rebootMs = 0xFFFFFFFFu;
        ShowToast(MText(MT_DV_CLOSING));
    }

    void TickDevices() {
        const unsigned now = AnyLink_NowMs();
        if (m_rebootMs != 0u) {
            const unsigned long s = m_ipc.DevRestart(ANYLINK_DEV_CLOSE, 0ul);
            const unsigned ms = now - m_rebootMs;
            if (s != 0ul && (s & 1ul) == 0ul && ms < DEV_CLOSE_WAIT_MS) return;
            ManagerLog("[Reinicio] dispositivos %s en %u ms", (s & 1ul) != 0ul ? "cerrados" : "sin cerrar del todo", ms);
            m_rebootMs = 0u;
            AnyLinkInstaller_RebootConsole();
            return;
        }
        // Con una descarga o una copia en marcha, tampoco desde el panel de la Guia.
        unsigned pct = 0u;
        const bool busy = AnyLinkUpdate_IsBusy() || AnyLinkInstaller_IsBusy() || AnyLinkFirmware_IsBusy() || BackupTask_Busy(pct);
        if (busy ? (m_busyMs != 0u && now - m_busyMs < 3000u) : m_busyMs == 0u) return;
        m_ipc.DevRestart(ANYLINK_DEV_BUSY, busy ? 10000ul : 0ul);
        m_busyMs = !busy ? 0u : now != 0u ? now : 0xFFFFFFFFu;
    }

    // --- Perfiles por juego

    class ProfileBridge : public ProfileHost {
    public:
        ManagerApp* app;
        ProfileBridge() : app(NULL) {}
        virtual PadHost& Pads() { return app->m_bridge; }
        virtual const char* Dir() { return app->m_appsDir; }
        virtual bool Flag(bool notice) { return app->m_flags[notice ? ANYLINK_FLAG_PROFILE_NOTICE : ANYLINK_FLAG_PROFILES]; }
        virtual void ToggleFlag(bool notice) { app->ToggleFlag(notice ? ANYLINK_FLAG_PROFILE_NOTICE : ANYLINK_FLAG_PROFILES); }
        virtual int GameCount() { return app->m_gameCount; }
        virtual u32 GameAt(int i) { return static_cast<u32>(app->m_games[i]); }
        virtual const char* GameName(u32 title) {
            // El nombre que se le puso en los perfiles de teclado y raton, si no es el generico.
            for (int i = 0; i < app->m_kbmProfileCount; ++i) {
                const KbmProfileUi& p = app->m_kbmProfiles[i];
                char generic[16];
                _snprintf(generic, sizeof(generic) - 1u, "%08X", static_cast<unsigned>(title));
                generic[sizeof(generic) - 1u] = '\0';
                if (p.titleId == title) return strstr(p.name, generic) ? "" : p.name;
            }
            return "";
        }
        virtual void Ask(bool id, const char* now) {
            OskField field;
            memset(&field, 0, sizeof(field));
            field.basicOnly = id;
            field.minChars = id ? 8 : 1;
            field.maxChars = id ? 10 : 30;      // "0x4D5307E6"; un nombre que quepa en la lista
            field.maxBytes = id ? 10 : 39;
            char hint[256];
            _snprintf(hint, sizeof(hint) - 1u, "%s%s%s", now, now[0] ? ". " : "", MText(id ? MT_PROF_ID_HINT : MT_PROF_NAME_HINT));
            hint[sizeof(hint) - 1u] = '\0';
            app->AskText(id ? TEXT_PROFILE_ID : TEXT_PROFILE_NAME, field, MText(id ? MT_PROF_TYPE_ID : MT_PROF_NAME), hint);
        }
        virtual bool LastKey(unsigned& seq, unsigned& usage) {
            seq = app->m_hidStatus.kbmKeySeq;
            usage = app->m_hidStatus.kbmLastKey;
            return app->m_attached;
        }
        virtual const char* KeyName(unsigned usage) { return KbmKeyName(usage); }
        virtual void OpenWizard(u32 title) {
            app->RefreshTitleLists();
            int at = 0;
            while (at < app->m_titleSeenCount && app->m_titleSeen[at] != title) ++at;
            if (at == app->m_titleSeenCount) {      // aun no visto o en las excepciones
                if (at == TITLE_SEEN_MAX) --at; else ++app->m_titleSeenCount;
                app->m_titleSeen[at] = title;
            }
            app->m_padWizard.Open(app->m_bridge, title);
            app->m_padWizardMs = AnyLink_NowMs();
            app->m_padWizardBack = SCREEN_PROFILES;
            app->m_screen = SCREEN_PADWIZ;
        }
    };
    friend class ProfileBridge;

    // La misma eleccion que hace el plugin (ResolveAppsConfigDir): la unidad desde la que se
    // cargo y, si no se sabe, la primera con AnyLink.
    void FindAppsDir() {
        static const struct { const char* in; const char* drive; } kFrom[] = {
            { "Mass3", "Usb3:" }, { "Usb3:", "Usb3:" }, { "Mass2", "Usb2:" }, { "Usb2:", "Usb2:" },
            { "Mass1", "Usb1:" }, { "Usb1:", "Usb1:" }, { "Mass0", "Usb0:" }, { "Usb0:", "Usb0:" },
            { "Harddisk0", "Hdd1:" }, { "Hdd1:", "Hdd1:" }, { "Hdd:", "Hdd1:" }, { "BuiltInMu", "IntMu:" }, { "IntMu:", "IntMu:" }
        };
        static const char* const kTry[6] = { "Hdd1:", "Usb0:", "Usb1:", "Usb2:", "Usb3:", "IntMu:" };
        AnyLinkInstaller_MountDrives();
        char path[260];
        path[0] = '\0';
        const char* drive = NULL;
        if (m_attached) m_ipc.GetPluginPath(path, sizeof(path));
        for (int i = 0; path[0] && !drive && i < static_cast<int>(sizeof(kFrom) / sizeof(kFrom[0])); ++i) {
            if (strstr(path, kFrom[i].in)) drive = kFrom[i].drive;
        }
        for (int i = 0; !drive && i < 6; ++i) {
            _snprintf(m_appsDir, sizeof(m_appsDir) - 1u, "%s\\Apps\\AnyLink 360", kTry[i]);
            if (GetFileAttributesA(m_appsDir) != 0xFFFFFFFFu) drive = kTry[i];
        }
        _snprintf(m_appsDir, sizeof(m_appsDir) - 1u, "%s\\Apps\\AnyLink 360", drive ? drive : "Hdd1:");
        m_appsDir[sizeof(m_appsDir) - 1u] = '\0';
    }

    // Juegos vistos, el ultimo abierto primero. Este Manager no cuenta.
    void RefreshGames() {
        char buf[1200];
        unsigned long ids[TITLE_EXC_MAX + TITLE_SEEN_MAX];
        int n = 0;
        m_gameCount = 0;
        if (m_ipc.GetTitleExceptions(buf, sizeof(buf))) n = ParseTitleIds(buf, ids, TITLE_EXC_MAX);
        if (m_ipc.GetSeenTitles(buf, sizeof(buf))) n += ParseTitleIds(buf, ids + n, TITLE_SEEN_MAX);
        unsigned long self = 0ul;
        m_ipc.GetCurrentTitleId(self);
        while (n-- > 0) {
            bool dup = ids[n] == self;
            for (int i = 0; i < m_gameCount && !dup; ++i) dup = m_games[i] == ids[n];
            if (!dup) m_games[m_gameCount++] = ids[n];
        }
    }

    void OpenProfiles() {
        RefreshFlags();
        RefreshKbmProfiles();
        RefreshGames();
        FindAppsDir();
        m_profiles.Open(m_profileBridge);
        m_screen = SCREEN_PROFILES;
    }

    void UpdateProfiles(const InputState& in) {
        const PadKeys k = { in.up, in.down, in.left, in.right, in.pressA, in.pressB, in.pressX, in.pressY };
        if (!m_profiles.Testing()) {
            if (k.up || k.down) m_uiAudio.PlayMove();
            else if (k.a || k.left || k.right || k.x || k.y) m_uiAudio.PlayClick();
            else if (k.b) m_uiAudio.PlayBack();
        }
        if (!m_profiles.Update(m_profileBridge, k)) m_screen = SCREEN_CONTROLS;
    }

    // Estado en vivo del jugador: XInput si responde; si no, el slot HID del
    // plugin (permite ver P1..P4 aunque XInput no tenga ese puerto).
    bool GetLivePad(int player, WORD& btns, BYTE& lt, BYTE& rt,
                    short& lx, short& ly, short& rx, short& ry) const {
        XINPUT_STATE st;
        memset(&st, 0, sizeof(st));
        if (XInputGetState(static_cast<DWORD>(player), &st) == ERROR_SUCCESS) {
            btns = st.Gamepad.wButtons;
            lt   = st.Gamepad.bLeftTrigger;
            rt   = st.Gamepad.bRightTrigger;
            lx   = st.Gamepad.sThumbLX;
            ly   = st.Gamepad.sThumbLY;
            rx   = st.Gamepad.sThumbRX;
            ry   = st.Gamepad.sThumbRY;
            return true;
        }
        const AnyLinkHidSlotInfo* slot = FindSlotForPlayer(player);
        if (!slot && player == 0) slot = FirstControllerSlot();
        if (slot && slot->attached &&
            (slot->kind == HID_KIND_GAMEPAD || slot->kind == HID_KIND_MULTI)) {
            btns = slot->buttons;
            lt   = slot->leftTrigger;
            rt   = slot->rightTrigger;
            lx   = slot->leftX;
            ly   = slot->leftY;
            rx   = slot->rightX;
            ry   = slot->rightY;
            return true;
        }
        return false;
    }

    // Destino de remapeo asociado a una mascara de boton facial.
    static int FaceTargetFromMask(WORD mask) {
        if (mask == XINPUT_GAMEPAD_A) return 10;
        if (mask == XINPUT_GAMEPAD_B) return 11;
        if (mask == XINPUT_GAMEPAD_X) return 12;
        if (mask == XINPUT_GAMEPAD_Y) return 13;
        return -1;
    }

    void DrawControllerStick(float cx, float cy, float r, short sx, short sy, bool clicked, float deadzone) {
        // Sombra y base concava con aro y cruz de referencia.
        m_renderer.DrawEllipseSolid(cx, cy + r * 0.10f, r * 1.10f, r * 1.10f,
                                    D3DCOLOR_ARGB(110, 0, 0, 0), D3DCOLOR_ARGB(0, 0, 0, 0), 22);
        m_renderer.DrawEllipseSolid(cx, cy, r, r, D3DCOLOR_ARGB(255, 3, 9, 5), g_colPanelEdge, 24);
        m_renderer.DrawEllipseSolid(cx, cy, r * 0.90f, r * 0.90f,
                                    clicked ? D3DCOLOR_ARGB(255, 18, 52, 20) : D3DCOLOR_ARGB(255, 9, 24, 12),
                                    clicked ? g_colLimeBot : D3DCOLOR_ARGB(255, 20, 44, 24), 24);
        m_renderer.DrawLine2D(cx - r * 0.74f, cy, cx + r * 0.74f, cy,
                              WithAlpha(g_colTextDim, 60u), WithAlpha(g_colTextDim, 60u));
        m_renderer.DrawLine2D(cx, cy - r * 0.74f, cx, cy + r * 0.74f,
                              WithAlpha(g_colTextDim, 60u), WithAlpha(g_colTextDim, 60u));
        const float dz = r * 0.68f * deadzone;
        if (dz > 0.0f) m_renderer.DrawCircleSolid(cx, cy, dz, D3DCOLOR_ARGB(0, 0, 0, 0),
                                   D3DCOLOR_ARGB(80, 255, 210, 90), 20);

        float nx = ClampF(static_cast<float>(sx) / 32767.0f, -1.0f, 1.0f);
        float ny = ClampF(static_cast<float>(sy) / 32767.0f, -1.0f, 1.0f);
        const float mag = sqrtf(nx * nx + ny * ny);
        if (mag > 1.0f) { nx /= mag; ny /= mag; }
        const float px = cx + nx * r * 0.64f;
        const float py = cy - ny * r * 0.64f;

        m_renderer.DrawCircleGlow(px, py, r * 0.48f,
                                  clicked ? D3DCOLOR_ARGB(130, 235, 255, 190)
                                          : D3DCOLOR_ARGB(55, 150, 240, 120));
        m_renderer.DrawEllipseSolid(px, py, r * 0.33f, r * 0.31f,
                                    clicked ? D3DCOLOR_ARGB(255, 246, 255, 228) : g_colLimeTop,
                                    g_colTextDark, 22);
        m_renderer.DrawEllipseSolid(px, py, r * 0.33f, r * 0.31f,
                                    D3DCOLOR_ARGB(0, 0, 0, 0),
                                    WithAlpha(g_colTextLight, clicked ? 220u : 150u), 22);
        m_renderer.DrawEllipseSolid(px - r * 0.05f, py - r * 0.08f, r * 0.17f, r * 0.10f,
                                    WithAlpha(g_colTextLight, 150u), WithAlpha(g_colTextLight, 0u), 16);
    }

    unsigned PlayersInUse() const {
        unsigned used = 0u;
        for (int p = 0; p < 4; ++p) {
            XINPUT_STATE st;
            if (FindSlotForPlayer(p) || XInputGetState(static_cast<DWORD>(p), &st) == ERROR_SUCCESS) used |= 1u << p;
        }
        return used;
    }

    // Barra de lo que falta para que la pulsacion larga del probador haga efecto.
    float TesterHold(D3DCOLOR& col) const {
        if (m_testerHoldB > 0.02f) {
            col = D3DCOLOR_ARGB(255, 235, 65, 55);
            return ClampF(m_testerHoldB / 0.55f, 0.0f, 1.0f);
        }
        if (m_testerHoldX > 0.02f && !m_testerTrigX) {
            col = D3DCOLOR_ARGB(255, 75, 175, 255);
            return ClampF(m_testerHoldX / 0.35f, 0.0f, 1.0f);
        }
        if (m_testerHoldY > 0.02f && !m_testerTrigY) {
            col = D3DCOLOR_ARGB(255, 255, 225, 55);
            return ClampF(m_testerHoldY / 0.35f, 0.0f, 1.0f);
        }
        col = g_colLimeTop;
        return 0.0f;
    }

    void RenderCompactTester() {
        const CompactBox b = HandDrawn();
        const float step = CompactFlow::Step(m_renderer), bottom = b.y + b.h;
        const float top = CompactFlow::Players(m_renderer, PadColors(), b.x, b.y, b.w, m_testerPlayer, PlayersInUse());
        char hint[320];
        _snprintf(hint, sizeof(hint) - 1u, "%s   START+BACK 1s: P1-P4", MText(MT_TESTER_HOLD_HINT));
        hint[sizeof(hint) - 1u] = '\0';
        const float footH = step * static_cast<float>(CompactFlow::Lines(m_renderer, b.w, hint));
        CompactFlow::Paragraph(m_renderer, b.x, bottom - footH, b.w, g_colTextDim, hint);
        const AnyLinkHidSlotInfo* slot = FindSlotForPlayer(m_testerPlayer);
        m_padTester.Draw(m_renderer, m_padView, PadColors(), m_testerPlayer, m_padTester.Online(), slot ? slot->name : "",
                         b.x, top, b.w, bottom - footH - 4.0f - top, m_timeSec);
        D3DCOLOR col;
        const float held = TesterHold(col);
        if (held > 0.0f) m_renderer.DrawRectSolid(b.x, bottom, b.w * held, 4.0f, col);
    }

    void RenderSubTester(float px, float py, float pw, float ph) {
        if (m_ui.Flow()) {
            RenderCompactTester();
            return;
        }
        const float u = m_renderer.GetUiScale();
        const AnyLinkHidStatus& h = m_hidStatus;
        const float rowX = px + 20.0f * u;
        const float rowW = pw - 40.0f * u;

        // Barra superior P1..P4 con jugador seleccionado en tester
        const float stripY = py + 60.0f * u;
        const float stripH = 24.0f * u;
        const float gap    = 6.0f * u;
        const float pillW  = (rowW - gap * 3.0f) * 0.25f;
        const float pillScale = ClampF(1.12f * u, 0.72f, 1.6f);

        for (int p = 0; p < 4; ++p) {
            const AnyLinkHidSlotInfo* match = NULL;
            for (unsigned int si = 0u; si < 4u && si < h.deviceCount; ++si) {
                const unsigned char pAssign = static_cast<unsigned char>((h.slots[si].transport >> 4) & 0x0Fu);
                if (pAssign == static_cast<unsigned char>(p + 1)) {
                    match = &h.slots[si];
                    break;
                }
            }
            XINPUT_STATE pSt;
            memset(&pSt, 0, sizeof(pSt));
            const bool xConn = (XInputGetState(static_cast<DWORD>(p), &pSt) == ERROR_SUCCESS);
            const bool selP  = (p == m_testerPlayer);
            char pillTxt[80];
            if (match) {
                const char* bus = ((match->transport & 0x0Fu) == 2u) ? "BT" : "USB";
                char sn[12];
                _snprintf(sn, sizeof(sn) - 1, "%s", match->name[0] ? match->name : "HID");
                sn[11] = '\0';
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d:%s(%s)", selP ? ">" : "", p + 1, sn, bus);
            } else if (xConn) {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d:XBOX 360", selP ? ">" : "", p + 1);
            } else {
                _snprintf(pillTxt, sizeof(pillTxt) - 1, "%sP%d:%s", selP ? ">" : "", p + 1, MText(MT_FREE));
            }
            pillTxt[sizeof(pillTxt) - 1] = '\0';
            const float pillX = rowX + static_cast<float>(p) * (pillW + gap);
            const D3DCOLOR bTop = selP ? g_colLimeTop : (xConn ? D3DCOLOR_ARGB(220, 22, 68, 28) : D3DCOLOR_ARGB(170, 10, 26, 14));
            const D3DCOLOR bBot = selP ? g_colLimeBot : (xConn ? D3DCOLOR_ARGB(220, 12, 40, 16) : D3DCOLOR_ARGB(170, 6, 16, 8));
            const D3DCOLOR edg  = selP ? D3DCOLOR_ARGB(255, 245, 255, 190) : g_colPanelEdge;
            const D3DCOLOR tCol = selP ? g_colTextDark : (xConn ? g_colTextLight : g_colTextDim);
            m_renderer.DrawBeveledPanel(pillX, stripY, pillW, stripH, 4.0f * u, 4.0f * u, bTop, bBot, edg, g_colPanelSheen);
            m_renderer.DrawTextTruncated(pillX + 6.0f * u, stripY + 6.0f * u, pillW - 12.0f * u, pillScale, tCol, pillTxt);
        }

        const AnyLinkHidSlotInfo* slot = FindSlotForPlayer(m_testerPlayer);
        const float top = stripY + stripH + 8.0f * u;
        m_padTester.Draw(m_renderer, m_padView, PadColors(), m_testerPlayer, m_padTester.Online(),
                         slot ? slot->name : "", rowX, top, rowW, py + ph - 48.0f * u - top, m_timeSec);

        const float hintS = ClampF(1.30f * u, 0.78f, 1.75f);
        m_renderer.DrawTextFitted(px + pw * 0.5f, py + ph - 40.0f * u, rowW, hintS, 0.70f * u,
                                  g_colLimeTop, MText(MT_TESTER_HOLD_HINT), TEXT_ALIGN_CENTER);
        m_renderer.DrawTextFitted(px + pw * 0.5f, py + ph - 22.0f * u, rowW, hintS, 0.70f * u,
                                  g_colTextDim, "START+BACK 1s: P1-P4", TEXT_ALIGN_CENTER);

        D3DCOLOR progCol;
        const float progFrac = TesterHold(progCol);
        if (progFrac > 0.0f) {
            m_renderer.DrawRectSolid(rowX, py + ph - 8.0f * u, rowW * progFrac, 4.0f * u, progCol);
        }
    }

    void DrawDashedCircle(float cx, float cy, float r, D3DCOLOR col, int segments, float phase) {
        for (int i = 0; i < segments; i += 2) {
            const float a0 = phase + (6.28318530718f * static_cast<float>(i)) / static_cast<float>(segments);
            const float a1 = phase + (6.28318530718f * static_cast<float>(i + 1)) / static_cast<float>(segments);
            m_renderer.DrawLine2D(cx + cosf(a0) * r, cy + sinf(a0) * r,
                                  cx + cosf(a1) * r, cy + sinf(a1) * r, col, col);
        }
    }

    void DrawAnalogTrail(float cx, float cy, float r,
                         const short* xs, const short* ys, int count, int head) {
        if (count < 2) return;
        for (int i = 1; i < count; ++i) {
            int i0 = head - count + i - 1;
            int i1 = head - count + i;
            while (i0 < 0) i0 += kAnalogTrailMax;
            while (i1 < 0) i1 += kAnalogTrailMax;
            i0 %= kAnalogTrailMax;
            i1 %= kAnalogTrailMax;
            const float x0 = cx + (static_cast<float>(xs[i0]) / 32767.0f) * r * 0.68f;
            const float y0 = cy - (static_cast<float>(ys[i0]) / 32767.0f) * r * 0.68f;
            const float x1 = cx + (static_cast<float>(xs[i1]) / 32767.0f) * r * 0.68f;
            const float y1 = cy - (static_cast<float>(ys[i1]) / 32767.0f) * r * 0.68f;
            const DWORD a = static_cast<DWORD>(35 + (190 * i) / count);
            const D3DCOLOR col = D3DCOLOR_ARGB(a, 150, 245, 90);
            m_renderer.DrawLine2D(x0, y0, x1, y1, col, col);
        }
    }

    void RenderCompactLayouts() {
        CompactBox b = HandDrawn();
        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        GetLivePad(m_activePlayer >= 0 && m_activePlayer < 4 ? m_activePlayer : 0, btns, lt, rt, lx, ly, rx, ry);
        const PadArtId art = static_cast<PadArtId>(m_layoutPreview);
        char buf[256];
        _snprintf(buf, sizeof(buf) - 1u, "%s   [%d/%d]", PadScreen_ArtTitle(art), m_layoutPreview + 1, static_cast<int>(PAD_ART_COUNT));
        buf[sizeof(buf) - 1u] = '\0';
        const float top = CompactFlow::Paragraph(m_renderer, b.x + b.w * 0.5f, b.y, b.w, g_colLimeTop, buf, TEXT_ALIGN_CENTER);
        const char* hint = MText(MT_LAYOUTS_HINT);
        const float footH = CompactFlow::Step(m_renderer) * static_cast<float>(CompactFlow::Lines(m_renderer, b.w, hint));
        const float bottom = b.y + b.h - footH;
        CompactFlow::Paragraph(m_renderer, b.x + b.w * 0.5f, bottom, b.w, g_colTextDim, hint, TEXT_ALIGN_CENTER);
        PadArtState st;
        memset(&st, 0, sizeof(st));
        st.buttons = btns;
        st.lt = lt;
        st.rt = rt;
        st.lx = lx;
        st.ly = ly;
        st.rx = rx;
        st.ry = ry;
        m_padView.Draw(m_renderer, art, b.x, top + 4.0f, b.w, bottom - top - 8.0f, st, NULL, m_timeSec);
    }

    void RenderSubLayouts(float px, float py, float pw, float ph) {
        if (m_ui.Flow()) {
            RenderCompactLayouts();
            return;
        }
        const float u = m_renderer.GetUiScale();
        const float rowX = px + 20.0f * u;
        const float rowW = pw - 40.0f * u;
        const float centerX = px + pw * 0.5f;

        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        GetLivePad(m_activePlayer >= 0 && m_activePlayer < 4 ? m_activePlayer : 0, btns, lt, rt, lx, ly, rx, ry);
        const PadArtId art = static_cast<PadArtId>(m_layoutPreview);
        const float cardX = px + 14.0f * u;
        const float cardY = py + 78.0f * u;
        const float cardW = pw - 28.0f * u;
        const float cardH = ph - 136.0f * u;
        m_renderer.DrawBeveledPanel(cardX, cardY, cardW, cardH, 12.0f * u, 12.0f * u,
                                    D3DCOLOR_ARGB(120, 4, 18, 8), D3DCOLOR_ARGB(165, 2, 10, 4),
                                    WithAlpha(g_colPanelEdge, 150u), g_colPanelSheen);

        PadArtState st;
        memset(&st, 0, sizeof(st));
        st.buttons = btns;
        st.lt = lt;
        st.rt = rt;
        st.lx = lx;
        st.ly = ly;
        st.rx = rx;
        st.ry = ry;
        m_padView.Draw(m_renderer, art, cardX + 8.0f * u, cardY + 8.0f * u, cardW - 16.0f * u, cardH - 16.0f * u,
                       st, NULL, m_timeSec);
        char buf[256];
        _snprintf(buf, sizeof(buf) - 1, "%s   [%d/%d]", PadScreen_ArtTitle(art),
                  m_layoutPreview + 1, static_cast<int>(PAD_ART_COUNT));
        buf[sizeof(buf) - 1] = '\0';
        m_renderer.DrawTextFitted(centerX, py + 58.0f * u, rowW,
                               ClampF(1.55f * u, 0.90f, 2.10f), 0.72f * u,
                               g_colLimeTop, buf, TEXT_ALIGN_CENTER);

        m_renderer.DrawTextFitted(centerX, py + ph - 26.0f * u, rowW,
                               ClampF(1.20f * u, 0.75f, 1.65f), 0.68f * u,
                               g_colLimeTop, MText(MT_LAYOUTS_HINT), TEXT_ALIGN_CENTER);
    }

    void AddAnalogTrail(short lx, short ly, short rx, short ry) {
        const unsigned int nowMs = AnyLink_NowMs();
        if (nowMs - m_trailLastMs >= 40u) {
            m_trailLastMs = nowMs;
            m_trailLX[m_trailLHead] = lx;
            m_trailLY[m_trailLHead] = ly;
            m_trailRX[m_trailRHead] = rx;
            m_trailRY[m_trailRHead] = ry;
            m_trailLHead = (m_trailLHead + 1) % kAnalogTrailMax;
            m_trailRHead = (m_trailRHead + 1) % kAnalogTrailMax;
            if (m_trailLCount < kAnalogTrailMax) ++m_trailLCount;
            if (m_trailRCount < kAnalogTrailMax) ++m_trailRCount;
        }
    }

    void RenderCompactAnalog() {
        const CompactBox b = HandDrawn();
        WORD btns = 0u;
        BYTE trig[2] = { 0u, 0u };
        short lx = 0, ly = 0, rx = 0, ry = 0;
        const bool online = GetLivePad(m_testerPlayer, btns, trig[0], trig[1], lx, ly, rx, ry);
        AddAnalogTrail(lx, ly, rx, ry);
        const float s = m_renderer.GetBodyScale(), step = CompactFlow::Step(m_renderer);
        const float glyph = 8.0f * m_renderer.EffectiveTextScale(s), bottom = b.y + b.h;
        float y = CompactFlow::Players(m_renderer, PadColors(), b.x, b.y, b.w, m_testerPlayer, PlayersInUse());
        char hint[440];
        _snprintf(hint, sizeof(hint) - 1u, "%s   START+BACK 1s: P1-P4", MText(MT_ANALOG_FOLLOW));
        hint[sizeof(hint) - 1u] = '\0';
        const float footH = step * static_cast<float>(CompactFlow::Lines(m_renderer, b.w, hint));
        CompactFlow::Paragraph(m_renderer, b.x, bottom - footH, b.w, g_colTextDim, hint);
        if (!online) {
            char none[128];
            _snprintf(none, sizeof(none) - 1u, "P%d: %s", m_testerPlayer + 1, MText(MT_TESTER_NO_PAD));
            none[sizeof(none) - 1u] = '\0';
            y = CompactFlow::Paragraph(m_renderer, b.x, y, b.w, D3DCOLOR_ARGB(255, 255, 175, 110), none);
        }
        // Cada stick con lo suyo debajo: nombre, valores, zona muerta y gatillo.
        const float colW = b.w * 0.5f - 6.0f;
        const float textH = step * 6.0f;
        float r = (bottom - footH - y - textH - 6.0f) * 0.5f;
        if (r > colW * 0.42f) r = colW * 0.42f;
        if (r < 12.0f) r = 12.0f;
        const float ga = m_timeSec * 1.7f, gx = cosf(ga) * r * 0.60f, gy = sinf(ga) * r * 0.60f;
        float barY = 0.0f;              // los dos gatillos a la misma altura, bajo el texto mas largo
        for (int i = 0; i < 2; ++i) {
            const float left = b.x + static_cast<float>(i) * (b.w * 0.5f + 6.0f), cx = left + colW * 0.5f;
            const short sx = i ? rx : lx, sy = i ? ry : ly;
            const float dz = static_cast<float>(m_padTester.DeadZone(i)) / 100.0f;
            const float mag = sqrtf(static_cast<float>(sx) * sx + static_cast<float>(sy) * sy);
            const bool inside = mag < dz * 32767.0f;
            float ty = CompactFlow::Paragraph(m_renderer, cx, y, colW, g_colLimeTop, MText(i ? MT_ANALOG_RIGHT : MT_ANALOG_LEFT), TEXT_ALIGN_CENTER);
            const float cy = ty + r + 2.0f;
            DrawControllerStick(cx, cy, r, sx, sy, false, dz);
            DrawAnalogTrail(cx, cy, r, i ? m_trailRX : m_trailLX, i ? m_trailRY : m_trailLY, i ? m_trailRCount : m_trailLCount,
                            i ? m_trailRHead : m_trailLHead);
            if (dz > 0.0f) DrawDashedCircle(cx, cy, r * 0.68f * dz, D3DCOLOR_ARGB(200, 255, 205, 70), 24, 0.0f);
            m_renderer.DrawCircleGlow(cx + gx, cy + gy, r * 0.09f, g_colLimeTop);
            m_renderer.DrawCircleSolid(cx + gx, cy + gy, r * 0.030f + 1.0f, g_colLimeTop, g_colTextDark, 12);
            ty = cy + r + 4.0f;
            char line[160];
            _snprintf(line, sizeof(line) - 1u, "X %d  Y %d", static_cast<int>(sx), static_cast<int>(sy));
            line[sizeof(line) - 1u] = '\0';
            ty = CompactFlow::Paragraph(m_renderer, cx, ty, colW, g_colTextLight, line, TEXT_ALIGN_CENTER);
            _snprintf(line, sizeof(line) - 1u, "R %u%% %s %s %d%%", static_cast<unsigned>((mag * 100.0f) / 32767.0f),
                      MText(inside ? MT_ANALOG_INSIDE : MT_ANALOG_OUTSIDE), MText(MT_ANALOG_DZ), m_padTester.DeadZone(i));
            line[sizeof(line) - 1u] = '\0';
            ty = CompactFlow::Paragraph(m_renderer, cx, ty, colW, inside ? g_colTextDim : g_colLimeTop, line, TEXT_ALIGN_CENTER);
            if (ty > barY) barY = ty;
        }
        for (int i = 0; i < 2; ++i) {
            const float left = b.x + static_cast<float>(i) * (b.w * 0.5f + 6.0f);
            char line[32];
            const float adv = m_renderer.TextAdvance(s), barX = left + adv * 7.0f, barW = colW - adv * 7.0f;
            _snprintf(line, sizeof(line) - 1u, "%s %u", i ? "RT" : "LT", static_cast<unsigned>(trig[i]));
            m_renderer.DrawText(left, barY + (step - glyph) * 0.65f, s, trig[i] > 8u ? g_colLimeTop : g_colTextDim, line);
            m_renderer.DrawRectSolid(barX, barY + step * 0.25f, barW, step * 0.55f, D3DCOLOR_ARGB(255, 12, 38, 18));
            if (trig[i] > 0u) {
                m_renderer.DrawRectGrad(barX, barY + step * 0.25f, barW * static_cast<float>(trig[i]) / 255.0f, step * 0.55f, g_colLimeTop, g_colLimeBot);
            }
        }
    }

    void RenderSubAnalog(float px, float py, float pw, float ph) {
        if (m_ui.Flow()) {
            RenderCompactAnalog();
            return;
        }
        const float u = m_renderer.GetUiScale();
        WORD btns = 0u;
        BYTE lt = 0u, rt = 0u;
        short lx = 0, ly = 0, rx = 0, ry = 0;
        const bool online = GetLivePad(m_testerPlayer, btns, lt, rt, lx, ly, rx, ry);

        AddAnalogTrail(lx, ly, rx, ry);

        const float rowX = px + 20.0f * u;
        const float rowW = pw - 40.0f * u;

        // P1..P4
        const float stripY = py + 58.0f * u;
        const float stripH = 22.0f * u;
        const float gap = 6.0f * u;
        const float pillW = (rowW - gap * 3.0f) * 0.25f;
        const float pillScale = ClampF(1.08f * u, 0.70f, 1.55f);
        for (int p = 0; p < 4; ++p) {
            const AnyLinkHidSlotInfo* match = FindSlotForPlayer(p);
            XINPUT_STATE st;
            memset(&st, 0, sizeof(st));
            const bool xc = (XInputGetState(static_cast<DWORD>(p), &st) == ERROR_SUCCESS);
            const bool sel = (p == m_testerPlayer);
            char txt[36];
            if (match) {
                _snprintf(txt, sizeof(txt) - 1, "P%d:%s", p + 1,
                          match->name[0] ? match->name : "HID");
            } else if (xc) {
                _snprintf(txt, sizeof(txt) - 1, "P%d:XBOX", p + 1);
            } else {
                _snprintf(txt, sizeof(txt) - 1, "P%d", p + 1);
            }
            txt[sizeof(txt) - 1] = '\0';
            const float pillX = rowX + static_cast<float>(p) * (pillW + gap);
            const bool occ = (match != NULL || xc);
            m_renderer.DrawBeveledPanel(pillX, stripY, pillW, stripH, 4.0f * u, 4.0f * u,
                                        sel ? g_colLimeTop : (occ ? D3DCOLOR_ARGB(220, 22, 68, 28) : D3DCOLOR_ARGB(170, 10, 26, 14)),
                                        sel ? g_colLimeBot : (occ ? D3DCOLOR_ARGB(220, 12, 40, 16) : D3DCOLOR_ARGB(170, 6, 16, 8)),
                                        sel ? D3DCOLOR_ARGB(255, 245, 255, 190) : g_colPanelEdge,
                                        g_colPanelSheen);
            m_renderer.DrawTextTruncated(pillX + 6.0f * u, stripY + 6.0f * u, pillW - 12.0f * u,
                                         pillScale, sel ? g_colTextDark : (occ ? g_colTextLight : g_colTextDim), txt);
        }

        const float lblS = ClampF(1.55f * u, 0.95f, 2.1f);
        const float numS = ClampF(1.30f * u, 0.82f, 1.80f);
        const float cy = py + ph * 0.44f;
        float r = pw * 0.145f;
        const float maxR = ph * 0.21f;
        if (r > maxR) r = maxR;
        const float cxL = px + pw * 0.30f;
        const float cxR = px + pw * 0.70f;

        // La del mapeo del mando. Sin ella, AnyLink no aplica ninguna: la pone cada juego.
        const float dzL = static_cast<float>(m_padTester.DeadZone(0)) / 100.0f;
        const float dzR = static_cast<float>(m_padTester.DeadZone(1)) / 100.0f;
        DrawControllerStick(cxL, cy, r, lx, ly, false, dzL);
        DrawControllerStick(cxR, cy, r, rx, ry, false, dzR);

        DrawAnalogTrail(cxL, cy, r, m_trailLX, m_trailLY, m_trailLCount, m_trailLHead);
        DrawAnalogTrail(cxR, cy, r, m_trailRX, m_trailRY, m_trailRCount, m_trailRHead);

        if (dzL > 0.0f) DrawDashedCircle(cxL, cy, r * 0.68f * dzL, D3DCOLOR_ARGB(200, 255, 205, 70), 24, 0.0f);
        if (dzR > 0.0f) DrawDashedCircle(cxR, cy, r * 0.68f * dzR, D3DCOLOR_ARGB(200, 255, 205, 70), 24, 0.0f);

        // Punto guia circular.
        const float ga = m_timeSec * 1.7f;
        const float gr = r * 0.60f;
        const float gx = cosf(ga) * gr;
        const float gy = sinf(ga) * gr;
        m_renderer.DrawCircleGlow(cxL + gx, cy + gy, r * 0.09f, g_colLimeTop);
        m_renderer.DrawCircleSolid(cxL + gx, cy + gy, r * 0.030f, g_colLimeTop, g_colTextDark, 12);
        m_renderer.DrawCircleGlow(cxR + gx, cy + gy, r * 0.09f, g_colLimeTop);
        m_renderer.DrawCircleSolid(cxR + gx, cy + gy, r * 0.030f, g_colLimeTop, g_colTextDark, 12);

        m_renderer.DrawText(cxL, cy - r - 20.0f * u, lblS, g_colLimeTop,
                            MText(MT_ANALOG_LEFT), TEXT_ALIGN_CENTER, false);
        m_renderer.DrawText(cxR, cy - r - 20.0f * u, lblS, g_colLimeTop,
                            MText(MT_ANALOG_RIGHT), TEXT_ALIGN_CENTER, false);

        char num[80];
        _snprintf(num, sizeof(num) - 1, "X %d   Y %d", static_cast<int>(lx), static_cast<int>(ly));
        num[sizeof(num) - 1] = '\0';
        m_renderer.DrawText(cxL, cy + r + 8.0f * u, numS, g_colTextLight, num, TEXT_ALIGN_CENTER, false);
        _snprintf(num, sizeof(num) - 1, "X %d   Y %d", static_cast<int>(rx), static_cast<int>(ry));
        num[sizeof(num) - 1] = '\0';
        m_renderer.DrawText(cxR, cy + r + 8.0f * u, numS, g_colTextLight, num, TEXT_ALIGN_CENTER, false);

        const float magL = sqrtf(static_cast<float>(lx) * lx + static_cast<float>(ly) * ly);
        const float magR = sqrtf(static_cast<float>(rx) * rx + static_cast<float>(ry) * ry);
        const bool inL = (magL < dzL * 32767.0f);
        const bool inR = (magR < dzR * 32767.0f);
        char dz[192];
        _snprintf(dz, sizeof(dz) - 1, "R %u%%   %s %d%%   %s",
                  static_cast<unsigned>((magL * 100.0f) / 32767.0f),
                  MText(MT_ANALOG_DZ), m_padTester.DeadZone(0), inL ? MText(MT_ANALOG_INSIDE) : MText(MT_ANALOG_OUTSIDE));
        dz[sizeof(dz) - 1] = '\0';
        m_renderer.DrawText(cxL, cy + r + 24.0f * u, numS * 0.85f,
                            inL ? g_colTextDim : g_colLimeTop, dz, TEXT_ALIGN_CENTER, false);
        _snprintf(dz, sizeof(dz) - 1, "R %u%%   %s %d%%   %s",
                  static_cast<unsigned>((magR * 100.0f) / 32767.0f),
                  MText(MT_ANALOG_DZ), m_padTester.DeadZone(1), inR ? MText(MT_ANALOG_INSIDE) : MText(MT_ANALOG_OUTSIDE));
        dz[sizeof(dz) - 1] = '\0';
        m_renderer.DrawText(cxR, cy + r + 24.0f * u, numS * 0.85f,
                            inR ? g_colTextDim : g_colLimeTop, dz, TEXT_ALIGN_CENTER, false);

        // Gatillos
        const float trY = cy + r + 46.0f * u;
        const float trW = pw * 0.34f;
        const float trH = 12.0f * u;
        const float trLX = px + pw * 0.14f;
        const float trRX = px + pw * 0.52f;
        m_renderer.DrawBeveledPanel(trLX, trY, trW, trH, 4.0f * u, 4.0f * u,
                                    D3DCOLOR_ARGB(220, 10, 26, 14), D3DCOLOR_ARGB(230, 5, 14, 7),
                                    g_colPanelEdge, g_colPanelSheen);
        if (lt > 0u) {
            m_renderer.DrawRectGrad(trLX + 2.0f, trY + 2.0f,
                                    ((trW - 4.0f) * static_cast<float>(lt)) / 255.0f, trH - 4.0f,
                                    g_colLimeTop, g_colLimeBot);
        }
        m_renderer.DrawBeveledPanel(trRX, trY, trW, trH, 4.0f * u, 4.0f * u,
                                    D3DCOLOR_ARGB(220, 10, 26, 14), D3DCOLOR_ARGB(230, 5, 14, 7),
                                    g_colPanelEdge, g_colPanelSheen);
        if (rt > 0u) {
            m_renderer.DrawRectGrad(trRX + 2.0f, trY + 2.0f,
                                    ((trW - 4.0f) * static_cast<float>(rt)) / 255.0f, trH - 4.0f,
                                    g_colLimeTop, g_colLimeBot);
        }
        char trTxt[64];
        _snprintf(trTxt, sizeof(trTxt) - 1, "LT %u", static_cast<unsigned>(lt));
        trTxt[sizeof(trTxt) - 1] = '\0';
        m_renderer.DrawText(trLX + trW * 0.5f, trY + trH + 4.0f * u, numS,
                            (lt > 8u) ? g_colLimeTop : g_colTextDim, trTxt, TEXT_ALIGN_CENTER, false);
        _snprintf(trTxt, sizeof(trTxt) - 1, "RT %u", static_cast<unsigned>(rt));
        trTxt[sizeof(trTxt) - 1] = '\0';
        m_renderer.DrawText(trRX + trW * 0.5f, trY + trH + 4.0f * u, numS,
                            (rt > 8u) ? g_colLimeTop : g_colTextDim, trTxt, TEXT_ALIGN_CENTER, false);

        char sum[256];
        if (!online) {
            _snprintf(sum, sizeof(sum) - 1, "P%d: %s", m_testerPlayer + 1, MText(MT_TESTER_NO_PAD));
        } else {
            _snprintf(sum, sizeof(sum) - 1,
                      "P%d  LX:%d LY:%d  RX:%d RY:%d  LT:%u RT:%u",
                      m_testerPlayer + 1,
                      static_cast<int>(lx), static_cast<int>(ly),
                      static_cast<int>(rx), static_cast<int>(ry),
                      static_cast<unsigned>(lt), static_cast<unsigned>(rt));
        }
        sum[sizeof(sum) - 1] = '\0';
        m_renderer.DrawTextFitted(rowX, py + ph - 48.0f * u, rowW, ClampF(1.30f * u, 0.78f, 1.80f), 0.70f * u,
                               online ? g_colTextLight : D3DCOLOR_ARGB(255, 255, 175, 110),
                               sum, TEXT_ALIGN_CENTER);
        char hintBuf[440];
        _snprintf(hintBuf, sizeof(hintBuf) - 1, "%s   |   START+BACK 1s: P1-P4", MText(MT_ANALOG_FOLLOW));
        hintBuf[sizeof(hintBuf) - 1] = '\0';
        m_renderer.DrawTextFitted(rowX, py + ph - 26.0f * u, rowW, ClampF(1.20f * u, 0.75f, 1.65f), 0.68f * u,
                               g_colLimeTop, hintBuf, TEXT_ALIGN_CENTER);
    }
    static const char* HidKindShort(unsigned char kind) {
        switch (kind) {
            case 1: return MText(MT_TAG_PAD);
            case 2: return MText(MT_TAG_KEYBOARD);
            case 3: return MText(MT_TAG_MOUSE);
            case 5: return MText(MT_TAG_COMPOSITE);
            case 4: return "HID";
            default: return "HID";
        }
    }

    static const char* ProtocolShort(unsigned char protocol) {
        switch (protocol) {
            case 1: return "PS3";
            case 2: return "PS4";
            case 3: return "PS5";
            case 4: return "SWITCH";
            case 5: return "DIRECTINPUT";
            case 6: return "ANDROID";
            case 7: return "XINPUT";
            case 8: return "GIP";
            default: return "HID";
        }
    }

    // Ventana con titulo, una linea destacada, texto y botones, del alto que haga falta.
    void RenderCompactDialog(const char* title, const char* strong, const char* bodyText, const CompactPrompt* prompts, int count) {
        const float u = m_renderer.GetUiScale(), pad = 14.0f * u, step = CompactFlow::Step(m_renderer);
        const float x = m_renderer.GetSafeMarginX(), w = m_renderer.GetWidth() - 2.0f * x, in = w - 2.0f * pad;
        const float footH = CompactFlow::Prompts(m_renderer, prompts, count, 0.0f, 0.0f, in, false);
        const int lines = CompactFlow::Lines(m_renderer, in, title) + CompactFlow::Lines(m_renderer, in, strong) +
                          CompactFlow::Lines(m_renderer, in, bodyText);
        const float h = 2.0f * pad + step * (static_cast<float>(lines) + 1.4f) + footH;
        float y = (m_renderer.GetHeight() - h) * 0.5f;
        m_renderer.DrawBeveledPanel(x, y, w, h, 12.0f * u, 12.0f * u, g_colPanelTop | 0xFF000000u, g_colPanelBot | 0xFF000000u,
                                    g_colLimeTop, g_colPanelSheen);
        CompactFlow::Prompts(m_renderer, prompts, count, x + pad, y + h - pad * 0.6f, in, true);
        y = CompactFlow::Paragraph(m_renderer, x + pad, y + pad, in, g_colLimeTop, title) + step * 0.3f;
        y = CompactFlow::Paragraph(m_renderer, x + pad, y, in, D3DCOLOR_ARGB(255, 255, 240, 140), strong) + step * 0.3f;
        CompactFlow::Paragraph(m_renderer, x + pad, y, in, g_colTextLight, bodyText);
    }

    // Aviso en las lineas que haga falta, arriba.
    void RenderCompactToast() {
        const float u = m_renderer.GetUiScale(), pad = 9.0f * u;
        const float w = m_renderer.GetWidth() - 2.0f * m_renderer.GetSafeMarginX(), x = m_renderer.GetSafeMarginX();
        const float h = CompactFlow::Step(m_renderer) * static_cast<float>(CompactFlow::Lines(m_renderer, w - 2.0f * pad, m_toastText)) + 1.4f * pad;
        const float y = m_renderer.GetSafeMarginY();
        m_renderer.SetOrtho2D();
        m_renderer.SetBlendAlpha();
        m_renderer.DrawBeveledPanel(x, y, w, h, 8.0f * u, 8.0f * u, g_colLimeTop | 0xFF000000u, g_colLimeBot | 0xFF000000u,
                                    D3DCOLOR_ARGB(255, 240, 255, 175), g_colPanelSheen);
        CompactFlow::Paragraph(m_renderer, x + w * 0.5f, y + pad * 0.7f, w - 2.0f * pad, g_colTextDark | 0xFF000000u, m_toastText, TEXT_ALIGN_CENTER);
    }

    void Render() {
        if (m_renderer.Lost()) {        // sin imagen hasta que TickScreen la recupere
            Sleep(15);
            return;
        }
        m_renderer.BeginFrame();
        RenderBackground();
        RenderHubLayer(1.0f - m_subLerp);
        RenderSubmenuLayer(m_subLerp);

        if (IsStartupUpdateModalVisible()) {
            AnyLinkStartupUpdateInfo info;
            AnyLinkInstaller_GetStartupUpdate(info);
            const float W = static_cast<float>(m_renderer.GetWidth());
            const float H = static_cast<float>(m_renderer.GetHeight());
            const float u = m_renderer.GetUiScale();
            m_renderer.SetOrtho2D();
            m_renderer.SetBlendAlpha();
            m_renderer.DrawRectSolid(0.0f, 0.0f, W, H, D3DCOLOR_ARGB(m_renderer.Compact() ? 225 : 165, 0, 8, 2));
            char verLine[96];
            const char* localRev = strrchr(info.currentBuildText, '+');
            const char* remoteRev = strrchr(info.remoteBuildText, '+');
            localRev = localRev ? (localRev + 1) : info.currentBuildText;
            remoteRev = remoteRev ? (remoteRev + 1) : info.remoteBuildText;
            if (info.currentBuildText[0] && info.remoteBuildText[0] && info.remoteBuildText[0] != '?') {
                _snprintf(verLine, sizeof(verLine) - 1u, "v%s (%s)  ->  v%s (%s)",
                          info.currentVersionText, localRev,
                          info.remoteVersionText, remoteRev);
            } else {
                _snprintf(verLine, sizeof(verLine) - 1u, "v%s  ->  v%s",
                          info.currentVersionText, info.remoteVersionText);
            }
            verLine[sizeof(verLine) - 1u] = '\0';
            if (m_renderer.Compact()) {
                const CompactPrompt p[2] = {
                    { 'A', D3DCOLOR_ARGB(255, 85, 210, 48), MText(MT_INST_UPD_NOW) }, { 'B', D3DCOLOR_ARGB(255, 215, 52, 42), MText(MT_INST_UPD_SKIP) }
                };
                RenderCompactDialog(MText(info.incomplete ? MT_SET_FIX_TITLE : MT_INST_UPD_TITLE), verLine,
                                    MText(info.incomplete ? MT_SET_FIX_BODY : MT_INST_UPD_BODY), p, 2);
                m_renderer.EndFrame();
                return;
            }
            const float mw = ClampF(W * 0.62f, 440.0f, 760.0f);
            const float mh = 230.0f * u;
            const float mx = (W - mw) * 0.5f;
            const float my = (H - mh) * 0.5f;
            m_renderer.DrawBeveledPanel(mx, my, mw, mh, 12.0f * u, 12.0f * u,
                                        g_colPanelTop, g_colPanelBot,
                                        g_colLimeTop, g_colPanelSheen);
            const float sc = ClampF(1.85f * u, 1.05f, 2.35f);
            m_renderer.DrawTextFitted(W * 0.5f, my + 20.0f * u, mw - 40.0f * u, sc, sc * 0.75f,
                                      g_colLimeTop, MText(info.incomplete ? MT_SET_FIX_TITLE : MT_INST_UPD_TITLE), TEXT_ALIGN_CENTER);
            m_renderer.DrawTextFitted(W * 0.5f, my + 62.0f * u, mw - 40.0f * u, sc * 0.95f, sc * 0.75f,
                                      D3DCOLOR_ARGB(255, 255, 240, 140), verLine, TEXT_ALIGN_CENTER);
            m_renderer.DrawTextWrapped(mx + 26.0f * u, my + 102.0f * u, mw - 52.0f * u,
                                       sc * 0.80f, sc * 1.0f, g_colTextLight, MText(info.incomplete ? MT_SET_FIX_BODY : MT_INST_UPD_BODY), 3);
            const float btnY = my + mh - 36.0f * u;
            m_renderer.DrawButtonPrompt(mx + 28.0f * u, btnY, 'A', D3DCOLOR_ARGB(255, 85, 210, 48),
                                        MText(MT_INST_UPD_NOW), u);
            float rightX = mx + mw - 24.0f * u;
            DrawPromptRight(rightX, btnY, 'B', D3DCOLOR_ARGB(255, 215, 52, 42),
                            MText(MT_INST_UPD_SKIP), u);
        }

        if (m_kb.state == KB_OWN) DrawOwnKeyboardSafe();

        if (m_screenTrial) RenderScreenTrial();

        if (m_toastTimer > 0.0f && m_toastText[0] != '\0' && m_renderer.Compact()) {
            RenderCompactToast();
        } else if (m_toastTimer > 0.0f && m_toastText[0] != '\0') {
            const float W = static_cast<float>(m_renderer.GetWidth());
            const float u = m_renderer.GetUiScale();
            float tw = ClampF(W * 0.56f, 320.0f, 760.0f);
            float th = 34.0f * u;
            float tx = (W - tw) * 0.5f;
            // Fade-in 0.15 s y fade-out 0.45 s con leve deslizamiento.
            float ta = 1.0f;
            const float elapsed = 2.8f - m_toastTimer;
            if (elapsed < 0.15f) ta = elapsed / 0.15f;
            if (m_toastTimer < 0.45f) ta = m_toastTimer / 0.45f;
            ta = ClampF(ta, 0.0f, 1.0f);
            const DWORD ab = static_cast<DWORD>(ta * 255.0f);
            float ty = 12.0f * u + (1.0f - ta) * 6.0f * u;
            float ts = ClampF(1.65f * u, 0.95f, 2.2f);
            m_renderer.SetOrtho2D();
            m_renderer.SetBlendAlpha();
            m_renderer.DrawBeveledPanel(tx, ty, tw, th, 8.0f * u, 8.0f * u,
                                        WithAlpha(g_colLimeTop, ab), WithAlpha(g_colLimeBot, ab),
                                        WithAlpha(D3DCOLOR_ARGB(255, 240, 255, 175), ab),
                                        WithAlpha(g_colPanelSheen, ab));
            m_renderer.DrawTextFitted(W * 0.5f, ty + (th - ts * 8.0f) * 0.5f, tw - 24.0f * u,
                                   ts, ClampF(1.10f * u, 0.70f, 1.55f),
                                   WithAlpha(g_colTextDark, ab), m_toastText, TEXT_ALIGN_CENTER, false);
        }

        m_renderer.EndFrame();
    }

    XboxClassicRenderer m_renderer;
    ScreenCanvas        m_ui;               // m_renderer, o la lista de la maqueta compacta
    CompactPrompt       m_prompts[5];
    int                 m_promptCount;
    bool                m_promptsKept;
    int                 m_aspectPref;       // screen_aspect
    bool                m_largeText;        // text_size=large
    bool                m_screenTrial;      // en pantalla, a falta de confirmar
    int                 m_trialAspect;
    bool                m_trialLarge;
    unsigned int        m_trialMs;
    unsigned int        m_videoPollMs;
    AnyLinkIpcClient    m_ipc;
    AnyLinkIpcStatus    m_status;
    AnyLinkUsbAudioStatus m_usbStatus;
    AnyLinkHidStatus    m_hidStatus;
    AnyLinkWirelessStatus m_wirelessStatus;
    AnyLinkUsbEnetStatus  m_usbEnetStatus;
    UiAudio             m_uiAudio;
    bool                m_soundsOn;         // ui_sounds
    int                 m_soundVolume;      // ui_volume, de 10 a 100
    int                 m_exitDash;         // exit_dashboard (DashKind); DASH_AUTO = launch.ini y rutas de siempre
    bool                m_soundHeadset;     // auricular Bluetooth conectado
    unsigned int        m_padPorts;         // mandos en XInput, un bit cada uno
    unsigned int        m_soundTaskMs;
    unsigned int        m_soundReady;       // tareas largas: ver UiSoundFrame
    unsigned int        m_soundFailed;

    // Pantalla Wi-Fi. La clave solo pasa por m_kb.text y m_wifiReq, que se borran al usarse.
    static const int kWifiVisible = 8;
    WifiPage     m_wifiPage;
    WifiPage     m_wifiBack;            // a donde vuelve la ficha de una red
    int          m_wifiCursor;
    int          m_wifiScroll;
    int          m_wifiMainCursor;
    DWORD        m_wifiPollMs;
    AnyLinkWifiInfo m_wifiInfo;
    AnyLinkWifiNet  m_wifiSeen[kWifiNets];
    AnyLinkWifiNet  m_wifiSaved[kWifiNets];
    int          m_wifiSeenCount;
    int          m_wifiSavedCount;
    AnyLinkWifiNet  m_wifiNet;          // la de la ficha
    AnyLinkWifiRequest m_wifiReq;       // la que se esta anadiendo
    int          m_wifiCountry;         // eleccion sin guardar; -1, ninguna
    DWORD        m_wifiForgetMs;
    DWORD        m_wifiScanMs;
    unsigned int m_wifiScanGen;
    ManagerText  m_wifiNotice;          // MT_COUNT: ninguno
    DWORD        m_wifiNoticeMs;
    Osk          m_osk;
    bool         m_kbConsole;           // keyboard=console
    bool         m_kbBroken;            // el propio fallo en esta sesion
    HANDLE       m_sysListener;         // avisos del sistema: la Guia abierta
    bool         m_sysUiOpened;
    struct Keyboard {                   // la consola escribe aqui mientras esta abierto
        KeyboardState state;
        TextPurpose   purpose;
        OskField      field;
        char          titleUtf8[96];
        char          hintUtf8[384];
        DWORD         lastMs;           // fotograma anterior del teclado propio
        unsigned int  usbSeq;           // ultima tecla USB vista
        bool          usbKnown;         // usbSeq ya se ha leido
        DWORD         usbMs;            // cuando; 0 = ninguna
        bool          hidden;
        unsigned char security;
        int           tries;
        DWORD         nextMs;
        XOVERLAPPED   ov;
        WCHAR         title[64];
        WCHAR         hint[128];
        WCHAR         text[kOskMaxText + 1];
    } m_kb;

    AppScreen m_screen;
    AppScreen m_lastSubScreen;
    int       m_hubIndex;
    int       m_btCursor;
    int       m_btScroll;
    AnyLinkBtDevice m_btLinks[ANYLINK_IPC_MAX_DEVICES];   // estado de los guardados
    int           m_btLinkCount;
    unsigned int  m_btLinkMs;
    int       m_audioCursor;
    int       m_usbAudioCursor;
    int       m_diagScroll;
    static const int kDevRepRows = 6;
    int       m_devRepCursor;
    int       m_devRepScroll;
    unsigned long m_devRepPollMs;
    AnyLinkDevReportInfo m_devRepInfo;
    AnyLinkDevReportInfo m_devRepRows[kDevRepRows];
    int       m_cfgCursor;
    int       m_controlsCursor;
    int       m_controlsScroll;
    AnyLinkMousehookStatus m_mousehookStatus;
    int       m_periphCursor;
    int       m_periphScroll;
    int       m_periphIndex;
    int       m_periphScopeIndex;
    int       m_periphCapRole;     // -1 = sin calibrar
    int       m_periphCapPhase;    // 0 reposo, 1 recorrido
    int       m_periphGear;        // 0, 1 subir, 2 bajar
    bool      m_periphDirty;
    unsigned int  m_periphGearBase;
    unsigned long m_periphGearMs;
    unsigned long m_periphPollMs;
    PeriphCapture m_periphCap;
    AnyLinkPeriphInfo    m_periphInfo;
    AnyLinkPeriphProfile m_periphEdit;
    int       m_padsCursor;
    int       m_padsScroll;
    int       m_padsIndex;
    int       m_padsScope;                    // 0 = todos los juegos
    unsigned long m_padsPollMs;
    AnyLinkPadMapInfo m_padsInfo;
    int       m_mousehookCursor;
    int       m_mousehookScroll;
    unsigned int m_mhPollMs;
    bool      m_mhList;                       // lista de camera_addresses.txt
    int       m_mhListCursor;
    int       m_mhListScroll;
    std::string m_mhText;
    std::vector<CamFileEntry> m_mhEntries;
    int       m_kbmCursor;
    int       m_kbmScroll;
    int       m_kbmWizard;
    int       m_kbmWizardStep;
    unsigned int m_kbmKeySeq;
    unsigned int m_kbmMouseSeq;
    unsigned int m_kbmStepStart;
    struct KbmProfileUi {
        unsigned int titleId;
        char         name[24];
        unsigned int preset;
    };
    static const int kKbmProfileUiMax = 16;
    static const int kKbmTargetMax = 20;
    KbmProfileUi m_kbmProfiles[kKbmProfileUiMax];
    int          m_kbmProfileCount;
    unsigned int m_kbmTargets[kKbmTargetMax];
    int          m_kbmTargetCount;
    int          m_kbmTargetCursor;
    int       m_remapCursor;
    int       m_remapScroll;
    bool      m_captureActive;
    int       m_captureTarget;
    unsigned int m_captureBaseline;
    unsigned int m_captureStart;

    // Asistente guiado (botones + ejes) y configuracion extendida.
    bool      m_wizardActive;
    float     m_wizardCancelHold;
    bool      m_wizardWaitRelease;
    unsigned int m_wizardReleaseMask;
    int       m_wizardStep;
    unsigned int m_wizardStepStart;
    int       m_wizardBaseline[6];   // LX, LY, RX, RY, LT, RT
    int       m_wizardBestDelta;
    int       m_wizardBestAxis;
    unsigned char m_wizardAxisSrc[4];
    unsigned char m_wizardAxisInv[4];
    AnyLinkRemapExt m_remapExt;
    bool m_lsToDpad;
    bool m_guideSuppressed;
    // Emulacion por titulo.
    static const int TITLE_EXC_MAX = 32;
    static const int TITLE_SEEN_MAX = 64;
    unsigned long m_titleExc[TITLE_EXC_MAX];
    unsigned long m_titleSeen[TITLE_SEEN_MAX];
    int       m_titleExcCount;
    int       m_titleSeenCount;
    int       m_excCursor;
    int       m_excScroll;
    DWORD     m_factoryConfirmTick;
    int       m_lang;
    int       m_theme;
    bool      m_advancedMode;
    bool      m_ds4Audio;
    bool      m_fwPluginChecked;
    bool      m_fwPluginOk;
    bool      m_fwVerifyTriggered;
    unsigned long m_fwLocalCount;
    bool      m_fwLocalHasRtl;
    char      m_fwLocalDir[260];
    char      m_fwPluginPath[260];
    int       m_instStep;
    int       m_instCursor;
    bool      m_instFromFirstRun;
    AnyLinkInstallerOptions m_instOpts;
    AnyLinkInstallerEnv     m_instEnv;
    bool      m_instWarned;      // variante distinta de la detectada, avisada una vez
    int       m_updCursor;
    int       m_updTag;          // version anterior elegida
    int       m_updHack;         // HackKind a la espera de la segunda confirmacion; -1 = ninguna
    int       m_updNote;         // aviso de la ultima opcion cambiada; MT_COUNT = ninguno
    bool      m_updResume;       // al abrir habia una actualizacion por terminar
    int       m_vibrationScale;
    bool      m_impulseTriggers;
    unsigned long m_rb4[ANYLINK_GUITAR_OPTIONS]; // guitarra Rock Band 4
    bool      m_rb4Ok;
    bool      m_cloudGamingMode;
    bool      m_cloudExitFix;
    bool      m_cloudRestartPending;
    unsigned long m_cloudState;         // AnyLink360_Cloud; 0: plugin anterior
    bool      m_running;
    bool      m_attached;

    float m_timeSec;
    float m_subLerp;
    float m_listKick;
    float m_hubBarLerp[10];
    float m_rowLerp[CFG_ITEM_COUNT];
    float m_vuLeftSmooth;
    float m_vuRightSmooth;
    float m_vuMicSmooth;
    float m_vuLeftPeak;
    float m_vuRightPeak;
    float m_vuMicPeak;
    float m_vuPeakHoldL;
    float m_vuPeakHoldR;
    float m_vuPeakHoldMic;

    float m_toastTimer;
    char  m_toastText[256];

    char  m_logLines[10][120];
    int   m_logLineCount;

    WORD  m_prevPadButtons[4];
    int   m_prevPadDir[4];
    int   m_activePlayer;
    WORD  m_prevHidFallbackBtns;
    int   m_prevHidFallbackDir;
    float m_dirRepeatTimer;

    unsigned char m_localVolPercent;
    bool          m_localMuted;
    bool          m_localToneActive;
    bool          m_localMicMonitor;
    bool          m_startHeld;
    bool          m_backHeld;
    float         m_playerComboHold;
    int           m_localProfileMode;
    unsigned char m_localUsbVolPercent;
    bool          m_localUsbMuted;
    int           m_localOutputMode;
    int           m_localChannelMode;
    bool          m_localHidEnabled;
    bool          m_localHidGeneric;
    bool          m_localHidKbm;
    bool          m_localHidInject;
    bool          m_localGuidePanel;
    bool          m_prefsSyncedFromPlugin;
    bool          m_pluginFileOnDisk;
    AnyLinkPluginDiag m_pluginDiag;   // por que no esta activo (6.0 fase 7)
    int           m_diagLastLogged;
    int           m_ppRefreshTick;
    char          m_diagDetail[96];
    bool          m_flags[ANYLINK_FLAG_COUNT];  // ANYLINK_FLAG_*
    unsigned int  m_tether;                     // TetherUiState
    unsigned long m_safeBoot;         // ANYLINK_ORD_SAFE_BOOT, 0 si no hay plugin
    int           m_safeBootSetting;  // safe_boot de config.ini
    int           m_cfgScroll;
    int           m_advCursor;
    IDirect3DTexture9* m_qrTex;
    int           m_qrModules;        // lado del QR con su margen
    int           m_qrSide;           // sitio para el que se hizo; -1 = por hacer
    ReportInput   m_reportIn;         // lo ultimo recogido; sus textos son estaticos
    char          m_reportText[4001];
    bool          m_reportSaved;
    unsigned long m_perfFrames;
    float         m_perfSum;
    float         m_perfMax;
    DWORD         m_perfLogMs;
    float         m_vibTimer;
    int           m_vibPlayer;
    int           m_testerPlayer;
    int           m_layoutPreview;
    PadBridge     m_bridge;
    PadView       m_padView;
    PadTester     m_padTester;
    PadWizardScreen m_padWizard;
    unsigned int  m_padWizardMs;
    AppScreen     m_padWizardBack;      // de donde se abrio
    ProfileBridge m_profileBridge;
    BtWizBridge   m_btHost;
    WifiWizBridge m_wiHost;
    BtWizard      m_btWiz;
    WifiWizard    m_wiWiz;
    BackupBridge  m_backupHost;
    BackupScreen  m_backup;
    CloudBridge   m_cloudHost;
    CloudScreen   m_cloudScreen;
    DeviceBridge  m_deviceHost;
    DeviceScreen  m_devices;
    PluginBridge  m_pluginHost;
    PluginScreen  m_plugins;
    unsigned      m_rebootMs;       // cerrando los dispositivos para reiniciar; 0 = no
    unsigned      m_busyMs;         // ultimo aviso al plugin de que se esta copiando; 0 = no
    ProfileScreen m_profiles;
    unsigned long m_games[TITLE_EXC_MAX + TITLE_SEEN_MAX];
    int           m_gameCount;
    char          m_appsDir[64];        // la carpeta de AnyLink que usa el plugin
    float         m_testerHoldB;
    float         m_testerHoldX;
    float         m_testerHoldY;
    bool          m_testerTrigX;
    bool          m_testerTrigY;
    static const int kAnalogTrailMax = 48;
    short         m_trailLX[kAnalogTrailMax];
    short         m_trailLY[kAnalogTrailMax];
    short         m_trailRX[kAnalogTrailMax];
    short         m_trailRY[kAnalogTrailMax];
    int           m_trailLCount;
    int           m_trailRCount;
    int           m_trailLHead;
    int           m_trailRHead;
    unsigned int  m_trailLastMs;
};

} // namespace

static void RunManagerInstance() {
    ManagerApp* app = new ManagerApp();
    if (app) {
        app->Run();
        delete app;
    }
}

void __cdecl main() {
    ManagerLog("[MANAGER] main enter");
    __try {
        RunManagerInstance();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ManagerLog("[MANAGER] main EXCEPTION: 0x%08X",
                   static_cast<unsigned>(GetExceptionCode()));
    }
    ManagerLog("[MANAGER] main exit");
}
