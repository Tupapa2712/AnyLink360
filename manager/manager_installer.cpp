// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager_installer.h"
#include "manager_https.h"
#include "manager_set.h"
#include "manager_update.h"
#include "plugin_screen.h"
#include "ui_msg.h"
#include "../src/config_merge.h"
#include "../src/lang_setting.h"
#include "../src/anylink_ipc.h"
#include "../src/build_id.h"

#include <xtl.h>
#include <winsockx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

void ManagerLog(const char* fmt, ...);

typedef struct _ANSI_STRING_INST {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} ANSI_STRING_INST;

extern "C" {
    HRESULT __stdcall ObCreateSymbolicLink(ANSI_STRING_INST* linkName, ANSI_STRING_INST* deviceName);
    VOID    __stdcall HalReturnToFirmware(DWORD dwPowerDownMode);
    LONG    __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
}

namespace {

static volatile LONG g_lockState = 0;
static CRITICAL_SECTION g_lock;
static volatile LONG g_busy = 0;
static volatile LONG g_startupUpdBusy = 0;
static AnyLinkInstallerSnapshot g_snap;
static AnyLinkInstallerOptions g_opts;
static AnyLinkStartupUpdateInfo g_startupUpd;
static char g_launch[260];
static char g_startupPath[260];
static bool g_startupNet = false;
static unsigned long g_startupVariant = 0ul;

static void EnsureLock() {
    if (InterlockedCompareExchange(&g_lockState, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        InterlockedExchange(&g_lockState, 2);
    } else {
        while (InterlockedCompareExchange(&g_lockState, 0, 0) == 1) {
            Sleep(1);
        }
    }
}

static void SetSnap(unsigned long state, unsigned long progress, const char* step, const char* msg) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    g_snap.state = state;
    g_snap.progress = progress;
    if (step) {
        _snprintf(g_snap.stepText, sizeof(g_snap.stepText) - 1u, "%s", step);
        g_snap.stepText[sizeof(g_snap.stepText) - 1u] = '\0';
    }
    if (msg) {
        _snprintf(g_snap.message, sizeof(g_snap.message) - 1u, "%s", msg);
        g_snap.message[sizeof(g_snap.message) - 1u] = '\0';
    }
    LeaveCriticalSection(&g_lock);
}

static void SetSnapFmt(unsigned long state, unsigned long progress, const char* step, const char* fmt, ...) {
    char buf[320];
    buf[0] = '\0';
    if (fmt) {
        va_list ap;
        va_start(ap, fmt);
        _vsnprintf(buf, sizeof(buf) - 1u, fmt, ap);
        va_end(ap);
        buf[sizeof(buf) - 1u] = '\0';
    }
    SetSnap(state, progress, step, buf);
}

static void MountLink(const char* name, const char* dev) {
    char linkBuf[32];
    char devBuf[64];
    _snprintf(linkBuf, sizeof(linkBuf) - 1u, "\\??\\%s", name);
    linkBuf[sizeof(linkBuf) - 1u] = '\0';
    _snprintf(devBuf, sizeof(devBuf) - 1u, "%s", dev);
    devBuf[sizeof(devBuf) - 1u] = '\0';
    ANSI_STRING_INST sLink = { static_cast<USHORT>(strlen(linkBuf)), static_cast<USHORT>(strlen(linkBuf) + 1u), linkBuf };
    ANSI_STRING_INST sDev  = { static_cast<USHORT>(strlen(devBuf)),  static_cast<USHORT>(strlen(devBuf) + 1u),  devBuf };
    ObCreateSymbolicLink(&sLink, &sDev);
}

static void EnsureAllDriveLinks() {
    MountLink("Hdd1:", "\\Device\\Harddisk0\\Partition1");
    MountLink("Hdd:",  "\\Device\\Harddisk0\\Partition1");
    MountLink("Usb0:", "\\Device\\Mass0");
    MountLink("Usb1:", "\\Device\\Mass1");
    MountLink("Usb2:", "\\Device\\Mass2");
    MountLink("Usb3:", "\\Device\\Mass3");
    MountLink("IntMu:", "\\Device\\BuiltInMuSfc");
}

static bool FileExists(const char* path);
static bool ReadTextFile(const char* path, char* out, size_t outCap);
static bool ModuleLoaded(const char* name);
static bool VerifyXex2Magic(const char* path);
static bool ParseKeyValueLine(const char* text, const char* key, char* out, size_t outCap);

static void NormalizeXexPathForCmp(const char* in, char* out, size_t outCap) {
    if (!out || outCap == 0u) return;
    out[0] = '\0';
    if (!in || !in[0]) return;
    char tmp[300];
    _snprintf(tmp, sizeof(tmp) - 1u, "%s", in);
    tmp[sizeof(tmp) - 1u] = '\0';
    for (char* p = tmp; *p; ++p) {
        if (*p == '/') *p = '\\';
    }
    const char* p = tmp;
    if (_strnicmp(p, "\\??\\", 4u) == 0) p += 4;
    if (_strnicmp(p, "Hdd:\\", 5u) == 0) {
        _snprintf(out, outCap - 1u, "Hdd1:\\%s", p + 5);
    } else if (_strnicmp(p, "Usb:\\", 5u) == 0) {
        _snprintf(out, outCap - 1u, "Usb0:\\%s", p + 5);
    } else {
        _snprintf(out, outCap - 1u, "%s", p);
    }
    out[outCap - 1u] = '\0';
}

static bool IsSafeStandaloneXexToAutoDelete(const char* candPath, const char* keepPath) {
    if (!candPath || !candPath[0]) return false;
    char normCand[300], normKeep[300];
    NormalizeXexPathForCmp(candPath, normCand, sizeof(normCand));
    NormalizeXexPathForCmp(keepPath, normKeep, sizeof(normKeep));
    if (normCand[0] == '\0') return false;
    // Nunca borrar la copia instalada, ni rutas relativas/sistema (game:/d:/flash:).
    if (_strnicmp(normCand, "game:", 5u) == 0 ||
        _strnicmp(normCand, "d:", 2u) == 0 ||
        _strnicmp(normCand, "flash:", 6u) == 0) {
        return false;
    }
    if (normKeep[0] != '\0' && _stricmp(normCand, normKeep) == 0) {
        return false;
    }
    const size_t len = strlen(normCand);
    if (len < 5u || _stricmp(normCand + len - 4u, ".xex") != 0) {
        return false;
    }
    // Nunca borrar un default.xex ya ubicado en la carpeta definitiva del Manager.
    const char* mgrTail = "\\Apps\\AnyLink 360 Manager\\default.xex";
    const size_t tailLen = strlen(mgrTail);
    if (len >= tailLen && _stricmp(normCand + len - tailLen, mgrTail) == 0) {
        return false;
    }
    return true;
}

static void CleanupDeferredStandaloneInstallerXex() {
    static const char* const kMarkers[2] = {
        "Hdd1:\\Apps\\AnyLink 360\\cleanup_xex.txt",
        "Usb0:\\Apps\\AnyLink 360\\cleanup_xex.txt"
    };
    char runningPath[260];
    runningPath[0] = '\0';
    AnyLinkUpdate_GetManagerPath(runningPath, sizeof(runningPath));

    for (int i = 0; i < 2; ++i) {
        char savedPath[300];
        savedPath[0] = '\0';
        FILE* f = fopen(kMarkers[i], "rb");
        if (!f) continue;
        const size_t n = fread(savedPath, 1u, sizeof(savedPath) - 1u, f);
        fclose(f);
        savedPath[n] = '\0';
        while (n > 0u) {
            const size_t cur = strlen(savedPath);
            if (cur == 0u) break;
            const char c = savedPath[cur - 1u];
            if (c == '\r' || c == '\n' || c == ' ' || c == '\t') savedPath[cur - 1u] = '\0';
            else break;
        }
        if (IsSafeStandaloneXexToAutoDelete(savedPath, runningPath)) {
            if (!FileExists(savedPath) || DeleteFileA(savedPath)) {
                ManagerLog("[INSTALLER] Deferred cleanup removed standalone XEX: %s", savedPath);
                DeleteFileA(kMarkers[i]);
            }
        } else if (savedPath[0] == '\0' || !FileExists(savedPath)) {
            DeleteFileA(kMarkers[i]);
        }
    }
}

static void AutoDeleteStandaloneInstallerXex(const char* curMgrPath,
                                             const char* dstMgrPath,
                                             const char* appsDir) {
    if (!IsSafeStandaloneXexToAutoDelete(curMgrPath, dstMgrPath)) return;
    if (!FileExists(dstMgrPath) || !VerifyXex2Magic(dstMgrPath)) return;

    if (DeleteFileA(curMgrPath)) {
        ManagerLog("[INSTALLER] Auto-deleted standalone installer XEX: %s", curMgrPath);
        return;
    }
    // Fallback: si el kernel retuvo el handle del XEX en ejecucion, dejar marcador
    // para que el nuevo Manager instalado lo elimine automaticamente al abrirse.
    char marker[300];
    _snprintf(marker, sizeof(marker) - 1u, "%s\\cleanup_xex.txt", appsDir);
    marker[sizeof(marker) - 1u] = '\0';
    FILE* f = fopen(marker, "wb");
    if (f) {
        fwrite(curMgrPath, 1u, strlen(curMgrPath), f);
        fflush(f);
        fclose(f);
        ManagerLog("[INSTALLER] Scheduled deferred cleanup of standalone XEX: %s", curMgrPath);
    }
}

static bool FileExists(const char* path) {
    if (!path || !path[0]) return false;
    const DWORD attrs = GetFileAttributesA(path);
    return attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0u;
}

static bool DirExists(const char* path) {
    if (!path || !path[0]) return false;
    const DWORD attrs = GetFileAttributesA(path);
    return attrs != 0xFFFFFFFFu && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0u;
}

static bool DriveWritable(const char* driveRoot) {
    if (!driveRoot || !driveRoot[0]) return false;
    char probe[128];
    _snprintf(probe, sizeof(probe) - 1u, "%s\\.__al_probe.tmp", driveRoot);
    probe[sizeof(probe) - 1u] = '\0';
    FILE* f = fopen(probe, "wb");
    if (!f) return false;
    fclose(f);
    DeleteFileA(probe);
    return true;
}

static bool VerifyXex2Magic(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    unsigned char hdr[4];
    const bool ok = (fread(hdr, 1, 4, f) == 4 &&
                     hdr[0] == 'X' && hdr[1] == 'E' && hdr[2] == 'X' && hdr[3] == '2');
    fclose(f);
    return ok;
}

static bool ReadTextFile(const char* path, char* buf, size_t cap) {
    return FileTxn_ReadText(path, buf, cap) == TXN_READ_OK;
}

static bool WriteTextFileSafe(const char* dstPath, const char* text) {
    if (!dstPath || !text) return false;
    FileTxnFs fs;
    const TxnResult r = FileTxn_WriteBuffer(fs, dstPath, text, strlen(text), true);
    if (r != TXN_OK) ManagerLog("[INSTALLER] write %s: %s", dstPath, TxnResultName(r));
    return r == TXN_OK;
}

static const char* VariantFilename(int hackType) {
    switch (hackType) {
        case ANYLINK_HACK_ABADAVATAR:   return "AnyLink360_XeUnshackle.xex";
        case ANYLINK_HACK_PEERPRESSURE: return "AnyLink360_PeerPressure.xex";
        default:                        return "AnyLink360_RGH.xex";
    }
}

// Solo sirve el de la misma compilacion que este Manager: instalar otro mezclaria versiones.
// mixed: habia uno, pero de otra.
static bool FindLocalVariantXex(int hackType, char* outPath, size_t cap, bool* mixed = NULL) {
    if (mixed) *mixed = false;
    if (outPath && cap > 0u) outPath[0] = '\0';
    const char* name = VariantFilename(hackType);
    static const char* const kDirs[] = {
        "game:",
        "game:\\payload",
        "game:\\plugins",
        "Usb0:",
        "Usb0:\\AnyLink360",
        "Hdd1:",
        "Hdd1:\\Apps\\AnyLink 360"
    };
    char cand[260];
    for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); ++i) {
        _snprintf(cand, sizeof(cand) - 1u, "%s\\%s", kDirs[i], name);
        cand[sizeof(cand) - 1u] = '\0';
        if (FileExists(cand) && VerifyXex2Magic(cand)) {
            char ver[32], build[48];
            int hack = HACK_UNKNOWN;
            if (!AnyLinkUpdate_ReadMarkers(cand, hack, ver, sizeof(ver), build, sizeof(build)) || hack != hackType ||
                strcmp(build, ANYLINK_BUILD_ID) != 0) {
                if (mixed) *mixed = true;
                continue;
            }
            if (outPath && cap > 0u) {
                _snprintf(outPath, cap - 1u, "%s", cand);
                outPath[cap - 1u] = '\0';
            }
            return true;
        }
    }
    return false;
}

static bool FindLocalFirmwareDir(char* outDir, size_t cap) {
    if (outDir && cap > 0u) outDir[0] = '\0';
    static const char* const kDirs[] = {
        "game:\\firmware",
        "game:\\payload\\firmware",
        "Usb0:\\firmware",
        "Usb0:\\Apps\\AnyLink 360\\firmware",
        "Hdd1:\\Apps\\AnyLink 360\\firmware"
    };
    char probe[260];
    for (size_t i = 0; i < sizeof(kDirs) / sizeof(kDirs[0]); ++i) {
        _snprintf(probe, sizeof(probe) - 1u, "%s\\rtl8761bu_fw.bin", kDirs[i]);
        probe[sizeof(probe) - 1u] = '\0';
        if (FileExists(probe)) {
            if (outDir && cap > 0u) {
                _snprintf(outDir, cap - 1u, "%s", kDirs[i]);
                outDir[cap - 1u] = '\0';
            }
            return true;
        }
    }
    return false;
}

static bool ParseKeyValueLine(const char* text, const char* wantKey, char* outVal, size_t outCap) {
    if (!text || !wantKey || !outVal || outCap < 2u) return false;
    outVal[0] = '\0';
    const char* p = text;
    while (*p) {
        const char* nl = strchr(p, '\n');
        const size_t len = nl ? static_cast<size_t>(nl - p) : strlen(p);
        char line[256];
        LaunchIni_TrimCopy(p, len, line, sizeof(line));
        const char* eq = strchr(line, '=');
        if (eq) {
            char k[64];
            LaunchIni_TrimCopy(line, static_cast<size_t>(eq - line), k, sizeof(k));
            if (LaunchIni_EqualsNoCase(k, wantKey)) {
                LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), outVal, outCap);
                return outVal[0] != '\0';
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return false;
}

// Ini que lee el cargador de cada hack.
static void EffectiveIniPath(int hackType, const char* driveRoot, bool usbOk, char* out, size_t cap) {
    if (hackType == ANYLINK_HACK_PEERPRESSURE) {
        // #64: pploader lee Usb:\pploader.ini y, si no existe, Hdd:\pploader.ini.
        _snprintf(out, cap - 1u, "%s", PpLoaderIni_EffectivePath(FileExists(kPpLoaderIniUsb)));
    } else if (hackType == ANYLINK_HACK_ABADAVATAR) {
        _snprintf(out, cap - 1u, "%s\\launch.ini", usbOk ? "Usb0:" : driveRoot);
    } else {
        _snprintf(out, cap - 1u, "%s\\launch.ini", driveRoot);
        out[cap - 1u] = '\0';
        // Si el unico launch.ini esta en el USB se edita ese: crear otro casi
        // vacio dejaria fuera Default= y los demas plugins.
        if (!FileExists(out) && FileExists("Usb0:\\launch.ini")) {
            _snprintf(out, cap - 1u, "Usb0:\\launch.ini");
        }
    }
    out[cap - 1u] = '\0';
}

static void FailInstall(unsigned long progress, ManagerText id, const char* detail) {
    char text[400];
    ManagerLog("[INSTALLER] ERROR %s", UiMsgLog(detail, text, sizeof(text)));
    SetSnap(ANYLINK_INSTALL_ERROR, progress, MText(MT_ERROR_WORD), MText(id));
}

static ManagerText InstallStageText(const InstallResult& r) {
    if (r.txn == TXN_RESTORE_FAILED) return MT_IERR_RESTORE;
    switch (r.stage) {
        case INSTALL_INI_UNREADABLE:
        case INSTALL_INI_TOO_BIG:    return MT_IERR_INI_READ;
        case INSTALL_SLOT_FOREIGN:   return MT_IERR_SLOT_FOREIGN;
        case INSTALL_SLOTS_FULL:     return MT_IERR_SLOTS_FULL;
        case INSTALL_XEX_SOURCE:     return MT_IERR_SOURCE;
        case INSTALL_XEX_DAMAGED:    return MT_IERR_DAMAGED;
        case INSTALL_XEX_VARIANT:    return MT_IERR_VARIANT;
        case INSTALL_XEX_WRITE:      return MT_IERR_XEX_WRITE;
        case INSTALL_INI_WRITE:      return MT_IERR_INI_WRITE;
        default:                     return MT_IERR_OTHER;
    }
}

static unsigned long HackVariant(int hackType) {
    if (hackType == ANYLINK_HACK_ABADAVATAR) return ANYLINK_BUILD_VARIANT_XE;
    if (hackType == ANYLINK_HACK_PEERPRESSURE) return ANYLINK_BUILD_VARIANT_PEERPRESSURE;
    return ANYLINK_BUILD_VARIANT_RGH;
}

static void OnSetProgress(unsigned long pct, int id, const char* data, void*) {
    char msg[200], text[320];
    UiMsgSet(msg, sizeof(msg), id, data);
    SetSnap(ANYLINK_INSTALL_WORKING, 10u + pct * 88u / 100u, id == MT_M_SET_DOWNLOADING ? "3/5" : "4/5",
            UiMsgText(msg, text, sizeof(text)));
}

// boot.lock ya no se usa; una instalacion de 5.x lo pudo dejar.
static void RemoveBootLocks(const char* appsDir) {
    char bootLock[260];
    _snprintf(bootLock, sizeof(bootLock) - 1u, "%s\\boot.lock", appsDir);
    bootLock[sizeof(bootLock) - 1u] = '\0';
    DeleteFileA(bootLock);
    DeleteFileA("Hdd1:\\Apps\\AnyLink 360\\boot.lock");
    DeleteFileA("Usb0:\\Apps\\AnyLink 360\\boot.lock");
}

static DWORD WINAPI InstallerWorkerThread(LPVOID /*param*/) {
    __try {
        EnsureAllDriveLinks();
        const AnyLinkInstallerOptions opts = g_opts;
        const char* driveRoot = (opts.driveMode == ANYLINK_DRIVE_USB0) ? "Usb0:" : "Hdd1:";
        const char* dlPrefix  = (opts.driveMode == ANYLINK_DRIVE_USB0) ? "Usb:" : "Hdd:";

        if (!DriveWritable(driveRoot)) {
            if (opts.driveMode == ANYLINK_DRIVE_HDD1 && DriveWritable("Usb0:")) {
                driveRoot = "Usb0:";
                dlPrefix  = "Usb:";
            } else {
                FailInstall(0u, MT_IERR_STORAGE, driveRoot);
                InterlockedExchange(&g_busy, 0);
                return 0;
            }
        }

        // 1) Destinos de siempre.
        SetSnap(ANYLINK_INSTALL_WORKING, 10u, "1/5", MText(MT_IMSG_START));
        char appsDir[260], mgrDir[260];
        _snprintf(appsDir,  sizeof(appsDir)  - 1u, "%s\\Apps\\AnyLink 360", driveRoot); appsDir[sizeof(appsDir) - 1u] = '\0';
        _snprintf(mgrDir,   sizeof(mgrDir)   - 1u, "%s\\Apps\\AnyLink 360 Manager", driveRoot); mgrDir[sizeof(mgrDir) - 1u] = '\0';

        // Destino canonico del plugin XEX
        char pluginDest[260];
        char dlPluginValue[260];
        if (opts.hackType == ANYLINK_HACK_PEERPRESSURE) {
            _snprintf(pluginDest, sizeof(pluginDest) - 1u, "%s\\PeerPressure\\AnyLink360.xex", driveRoot);
            _snprintf(dlPluginValue, sizeof(dlPluginValue) - 1u, "%s\\PeerPressure\\AnyLink360.xex", dlPrefix);
        } else {
            _snprintf(pluginDest, sizeof(pluginDest) - 1u, "%s\\AnyLink360.xex", driveRoot);
            _snprintf(dlPluginValue, sizeof(dlPluginValue) - 1u, "%s\\AnyLink360.xex", dlPrefix);
        }
        pluginDest[sizeof(pluginDest) - 1u] = '\0';
        dlPluginValue[sizeof(dlPluginValue) - 1u] = '\0';

        char iniPath[260];
        EffectiveIniPath(opts.hackType, driveRoot,
                         opts.hackType == ANYLINK_HACK_ABADAVATAR && DriveWritable("Usb0:"),
                         iniPath, sizeof(iniPath));
        static char s_iniIn[kInstallIniMax];

        // Reparar: si el ini ya lista AnyLink se respeta esa ruta y ese slot.
        FileTxnFs fs;
        if (opts.repair) {
            FileTxn_Recover(fs, iniPath);
            if (ReadTextFile(iniPath, s_iniIn, sizeof(s_iniIn))) {
                LaunchIniSlots slots;
                LaunchIni_ParseSlots(s_iniIn, slots);
                const int at = Install_FindAnyLink(slots);
                if (at != 0) {
                    _snprintf(dlPluginValue, sizeof(dlPluginValue) - 1u, "%s", slots.slots[at - 1].value);
                    dlPluginValue[sizeof(dlPluginValue) - 1u] = '\0';
                    Install_ManagerPath(dlPluginValue, pluginDest, sizeof(pluginDest));
                    if (opts.hackType == ANYLINK_HACK_PEERPRESSURE) PpLoaderIni_FixDrive(dlPluginValue);
                }
            }
        }

        // 2) Como quedara el ini. Todavia no se escribe nada.
        SetSnap(ANYLINK_INSTALL_WORKING, 10u, "2/5", MText(MT_IMSG_PLUGIN));
        InstallRequest rq;
        rq.xexSource = NULL;
        rq.xexDest = pluginDest;
        rq.iniPath = iniPath;
        rq.iniValue = dlPluginValue;
        // Si pploader aun no creo su ini, conservar su Plugin1 = xbdm por defecto.
        rq.xbdmValue = FileExists("Hdd1:\\PeerPressure\\xbdm.xex") ? "Hdd:\\PeerPressure\\xbdm.xex" : NULL;
        rq.variant = HackVariant(opts.hackType);
        rq.preferredSlot = opts.repair ? 0 : opts.pluginSlot;
        rq.isPpLoader = (opts.hackType == ANYLINK_HACK_PEERPRESSURE);
        rq.removeSlots = opts.repair ? 0u : opts.removeSlots;
        static char s_iniOut[kInstallIniOutMax];
        InstallResult ir;
        memset(&ir, 0, sizeof(ir));
        ir.stage = Install_PlanIni(fs, rq, s_iniOut, ir);
        if (ir.stage != INSTALL_DONE) {
            FailInstall(12u, InstallStageText(ir), iniPath);
            InterlockedExchange(&g_busy, 0);
            return 0;
        }

        // 3) El conjunto entero: plugin, Manager, firmware, imagenes, licencias y registro.
        static MsetInfo s_info;
        static MsetInstall s_set;
        ManagerSet_Scan(pluginDest, 0ul, s_info);
        memset(&s_set, 0, sizeof(s_set));
        char pluginRoot[16];
        _snprintf(pluginRoot, sizeof(pluginRoot) - 1u, "%s", pluginDest);
        pluginRoot[sizeof(pluginRoot) - 1u] = '\0';
        char* colon = strchr(pluginRoot, ':');
        if (colon) colon[1] = '\0';
        strcpy(s_set.root, colon ? pluginRoot : driveRoot);
        strcpy(s_set.plugin, pluginDest);
        s_set.hack = opts.hackType;
        s_set.iniText = s_iniOut;
        if (ir.iniChanged) strcpy(s_set.ini, iniPath);
        s_set.toCanonical = !opts.repair;
        bool mixed = false;
        const bool haveLocal = FindLocalVariantXex(opts.hackType, s_set.localXex, sizeof(s_set.localXex), &mixed);
        FindLocalFirmwareDir(s_set.localFw, sizeof(s_set.localFw));
        const bool local = opts.sourceMode == ANYLINK_SRC_LOCAL || (opts.repair && haveLocal);
        char msg[320], launch[260];
        int missing = 0, done = MSET_FAILED;
        const MsetProgress progress = { OnSetProgress, NULL };
        if (local && !haveLocal) {
            FailInstall(15u, mixed ? MT_IERR_MIXED : MT_IERR_SOURCE, VariantFilename(opts.hackType));
            InterlockedExchange(&g_busy, 0);
            return 0;
        }
        if (local) {
            const InstallStage ck = Install_CheckXex(fs, s_set.localXex, rq.variant);
            if (ck != INSTALL_DONE) {
                ir.stage = ck;
                FailInstall(15u, InstallStageText(ir), s_set.localXex);
                InterlockedExchange(&g_busy, 0);
                return 0;
            }
            s_set.source = MSET_LOCAL;
        } else {
            // La ultima publicada, salvo que sea anterior a este Manager: entonces, la suya.
            MsetOffer offer;
            s_set.source = MSET_LATEST;
            if (opts.repair || !ManagerSet_Check(s_info, MSET_LATEST, "", offer, msg, sizeof(msg)) ||
                (offer.verdict != UPD_NEWER && offer.verdict != UPD_SAME)) s_set.source = MSET_OWN;
        }
        done = ManagerSet_Install(s_info, s_set, progress, msg, sizeof(msg), launch, sizeof(launch), &missing);
        if (done == MSET_FAILED && opts.repair) {
            // Sin red ni paquete: al menos el plugin que ya hay vuelve a quedar en el ini.
            char text[400];
            ManagerLog("[INSTALLER] reparar solo el ini: %s", UiMsgLog(msg, text, sizeof(text)));
            ir = Install_Run(fs, rq);
            if (ir.stage == INSTALL_DONE) { done = MSET_DONE; missing = -1; }
        }
        ManagerLog("[INSTALLER] %s done=%d slot=%d removed=%d ini=%s iniChanged=%d xex=%s source=%d missing=0x%X",
                   opts.repair ? "repair" : "install", done, ir.slot, ir.conflictsRemoved, iniPath, ir.iniChanged ? 1 : 0,
                   pluginDest, s_set.source, static_cast<unsigned>(missing));
        if (done == MSET_FAILED) {
            char text[400];
            ManagerLog("[INSTALLER] ERROR %s", UiMsgLog(msg, text, sizeof(text)));
            SetSnap(ANYLINK_INSTALL_ERROR, 20u, MText(MT_ERROR_WORD), UiMsgText(msg, text, sizeof(text)));
            InterlockedExchange(&g_busy, 0);
            return 0;
        }
        const int chosenSlot = ir.slot;
        const int conflictsRemoved = ir.conflictsRemoved;

        if (!opts.repair && opts.hackType == ANYLINK_HACK_PEERPRESSURE) {
            // Limpiar la entrada que <= 5.3.0 dejo en la ruta que pploader no lee.
            // Solo se quita AnyLink; el archivo y lo demas se conservan (con .bak).
            static char s_scratch[kInstallIniOutMax];
            static char s_out[kInstallIniOutMax];
            if (ReadTextFile(kPpLoaderIniLegacy, s_iniIn, sizeof(s_iniIn)) &&
                LaunchIni_ContainsNoCase(s_iniIn, "AnyLink360")) {
                int removedLegacy = 0;
                if (PpLoaderIni_RemoveAnyLink(s_iniIn, s_scratch, sizeof(s_scratch),
                                              s_out, sizeof(s_out), &removedLegacy) &&
                    removedLegacy > 0) {
                    const bool okLegacy = WriteTextFileSafe(kPpLoaderIniLegacy, s_out);
                    ManagerLog("[INSTALLER] Legacy %s cleaned: removed=%d ok=%d",
                               kPpLoaderIniLegacy, removedLegacy, okLegacy ? 1 : 0);
                }
            }
        }

        SetSnap(ANYLINK_INSTALL_WORKING, 98u, "5/5", MText(MT_IMSG_FINAL));
        RemoveBootLocks(appsDir);
        ManagerSet_SyncDash();
        if (!opts.repair) {
            AnyLinkInstaller_SaveConfigPrefs(opts.lang, true, opts.enableUsbEth ? 1 : 0, driveRoot);
            AnyLinkInstaller_WriteText("hack_type", opts.hackManual ? Hack_SettingKey(opts.hackType) : "auto");
            AnyLinkInstaller_WriteText("dashboard", Dash_Key(opts.dash));
            // El Manager suelto solo se borra si la copia nueva quedo comprobada.
            char dstMgrPath[260];
            _snprintf(dstMgrPath, sizeof(dstMgrPath) - 1u, "%s\\default.xex", mgrDir);
            dstMgrPath[sizeof(dstMgrPath) - 1u] = '\0';
            if (done == MSET_DONE || done == MSET_SAME) AutoDeleteStandaloneInstallerXex(s_info.self, dstMgrPath, appsDir);
        }
        if (done == MSET_RELAUNCH) {
            // Este mismo Manager cambia: lo termina su copia temporal.
            EnsureLock();
            EnterCriticalSection(&g_lock);
            strcpy(g_launch, launch);
            LeaveCriticalSection(&g_lock);
        }

        EnsureLock();
        EnterCriticalSection(&g_lock);
        g_snap.chosenSlot = chosenSlot;
        g_snap.conflictsRemoved = conflictsRemoved;
        _snprintf(g_snap.pluginDest, sizeof(g_snap.pluginDest) - 1u, "%s", pluginDest);
        g_snap.pluginDest[sizeof(g_snap.pluginDest) - 1u] = '\0';
        _snprintf(g_snap.iniDest, sizeof(g_snap.iniDest) - 1u, "%s", iniPath);
        g_snap.iniDest[sizeof(g_snap.iniDest) - 1u] = '\0';
        LeaveCriticalSection(&g_lock);

        SetSnap(ANYLINK_INSTALL_DONE_REBOOT, 100u, "OK",
                MText(done == MSET_RELAUNCH ? MT_M_SET_RELAUNCH : missing ? MT_IDONE_MISSING : MT_IDONE));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ManagerLog("[INSTALLER] exception 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        SetSnap(ANYLINK_INSTALL_ERROR, 0u, MText(MT_ERROR_WORD), MText(MT_IERR_OTHER));
    }
    InterlockedExchange(&g_busy, 0);
    return 0;
}

static bool ModuleLoaded(const char* name) {
    HANDLE h = NULL;
    return (XexGetModuleHandle(name, &h) == 0 && h != NULL);
}

static void SetStartup(unsigned long state, const MsetOffer* offer, bool incomplete) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    g_startupUpd.state = state;
    g_startupUpd.incomplete = incomplete;
    if (offer) {
        _snprintf(g_startupUpd.remoteVersionText, sizeof(g_startupUpd.remoteVersionText) - 1u, "%s", offer->version);
        _snprintf(g_startupUpd.remoteBuildText, sizeof(g_startupUpd.remoteBuildText) - 1u, "%s", offer->build);
    }
    LeaveCriticalSection(&g_lock);
}

static DWORD WINAPI StartupUpdateCheckThread(LPVOID /*param*/) {
    __try {
        static MsetInfo s_in;
        ManagerSet_SyncDash();
        if (!g_startupNet) {
            SetStartup(ANYLINK_STARTUP_UPD_IDLE, NULL, false);
            InterlockedExchange(&g_startupUpdBusy, 0);
            return 0;
        }
        ManagerSet_Scan(g_startupPath, g_startupVariant, s_in);
        // #59: el enlace puede estar subiendo. Se espera a que lleve unos segundos y, si no llega,
        // no se comprueba; la pantalla no espera a este hilo.
        if (!ManagerSet_WaitLink(60000ul)) {
            SetStartup(ANYLINK_STARTUP_UPD_OFFLINE, NULL, false);
        } else {
            MsetOffer offer;
            char msg[320], text[400];
            if (!ManagerSet_Check(s_in, MSET_LATEST, "", offer, msg, sizeof(msg))) {
                ManagerLog("[UPDATE] al abrir: %s", UiMsgLog(msg, text, sizeof(text)));
                SetStartup(ANYLINK_STARTUP_UPD_OFFLINE, NULL, false);
            } else if (s_in.plugin[0] && offer.verdict == UPD_NEWER) {
                SetStartup(ANYLINK_STARTUP_UPD_AVAILABLE, &offer, false);
            } else if (s_in.plugin[0] && !s_in.whole &&
                       (offer.verdict == UPD_SAME || ManagerSet_Check(s_in, MSET_OWN, "", offer, msg, sizeof(msg)))) {
                SetStartup(ANYLINK_STARTUP_UPD_AVAILABLE, &offer, true);
            } else {
                SetStartup(ANYLINK_STARTUP_UPD_UP_TO_DATE, &offer, false);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        SetStartup(ANYLINK_STARTUP_UPD_OFFLINE, NULL, false);
    }
    InterlockedExchange(&g_startupUpdBusy, 0);
    return 0;
}

} // namespace

void AnyLinkInstaller_Init() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    memset(&g_snap, 0, sizeof(g_snap));
    g_snap.state = ANYLINK_INSTALL_IDLE;
    memset(&g_startupUpd, 0, sizeof(g_startupUpd));
    g_startupUpd.state = ANYLINK_STARTUP_UPD_IDLE;
    _snprintf(g_startupUpd.currentVersionText, sizeof(g_startupUpd.currentVersionText) - 1u, "%s",
              ANYLINK_RELEASE_VERSION_STR);
    g_startupUpd.currentVersionText[sizeof(g_startupUpd.currentVersionText) - 1u] = '\0';
    _snprintf(g_startupUpd.currentBuildText, sizeof(g_startupUpd.currentBuildText) - 1u, "%s",
              ANYLINK_BUILD_ID);
    g_startupUpd.currentBuildText[sizeof(g_startupUpd.currentBuildText) - 1u] = '\0';
    LeaveCriticalSection(&g_lock);
}

bool AnyLinkInstaller_TakeLaunch(char* out, size_t cap) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    const bool have = g_launch[0] != '\0' && strlen(g_launch) < cap;
    if (have) strcpy(out, g_launch);
    g_launch[0] = '\0';
    LeaveCriticalSection(&g_lock);
    return have;
}

bool AnyLinkInstaller_IsBusy() {
    return InterlockedCompareExchange(&g_busy, 0, 0) != 0;
}

void AnyLinkInstaller_GetSnapshot(AnyLinkInstallerSnapshot& out) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    out = g_snap;
    LeaveCriticalSection(&g_lock);
}

static const char* const kCfgPaths[] = {
    "Hdd1:\\Apps\\AnyLink 360\\config.ini",
    "Usb0:\\Apps\\AnyLink 360\\config.ini",
    "IntMu:\\Apps\\AnyLink 360\\config.ini",
    "game:\\config.ini"
};

bool AnyLinkInstaller_CheckFirstRunNeeded(bool pluginActive, int* outSavedLang) {
    if (outSavedLang) *outSavedLang = -1;
    EnsureAllDriveLinks();
    CleanupDeferredStandaloneInstallerXex();

    // Si un corte dejo un reemplazo a medias, recuperar el original antes de leer.
    static const char* const kRecover[] = {
        "Hdd1:\\launch.ini", "Usb0:\\launch.ini", "Hdd1:\\pploader.ini", "Usb0:\\pploader.ini",
        "Hdd1:\\AnyLink360.xex", "Usb0:\\AnyLink360.xex",
        "Hdd1:\\PeerPressure\\AnyLink360.xex", "Usb0:\\PeerPressure\\AnyLink360.xex",
        "Hdd1:\\Apps\\AnyLink 360 Manager\\default.xex", "Usb0:\\Apps\\AnyLink 360 Manager\\default.xex"
    };
    FileTxnFs fs;
    for (size_t r = 0; r < sizeof(kRecover) / sizeof(kRecover[0]); ++r) FileTxn_Recover(fs, kRecover[r]);

    bool setupDone = false;
    static char buf[16384];
    for (size_t i = 0; i < sizeof(kCfgPaths) / sizeof(kCfgPaths[0]); ++i) {
        if (!ReadTextFile(kCfgPaths[i], buf, sizeof(buf))) continue;
        char val[64];
        if (outSavedLang && *outSavedLang < 0 &&
            ParseKeyValueLine(buf, "language", val, sizeof(val))) {
            *outSavedLang = LangSetting_Parse(val);
        }
        if (ParseKeyValueLine(buf, "setup_done", val, sizeof(val))) {
            if (strcmp(val, "1") == 0 || LaunchIni_EqualsNoCase(val, "true")) {
                setupDone = true;
            }
        }
    }
    return (!pluginActive && !setupDone);
}

static const size_t kMgrConfigMax = 16384u;

// Cambia las claves de 'generated' en <root>\Apps\AnyLink 360\config.ini sin
// tocar el resto.
static bool WriteConfigKeys(const char* cfgPath, const char* generated) {
    char* oldText = static_cast<char*>(malloc(kMgrConfigMax));
    char* merged = static_cast<char*>(malloc(kMgrConfigMax));
    char pending[280];
    bool ok = false;
    if (oldText && merged && FileTxn_Sidecar(cfgPath, ".new", pending, sizeof(pending))) {
        TxnReadResult rd = FileTxn_ReadText(pending, oldText, kMgrConfigMax);
        if (rd != TXN_READ_OK || !ConfigMerge_IsComplete(oldText)) {
            rd = FileTxn_ReadText(cfgPath, oldText, kMgrConfigMax);
        }
        if ((rd == TXN_READ_OK || rd == TXN_READ_MISSING) &&
            ConfigMerge_Build(oldText, generated, NULL, merged, kMgrConfigMax)) {
            FileTxnFs fs;
            ok = FileTxn_WriteConfig(fs, cfgPath, merged, strlen(merged));
        }
    }
    free(oldText);
    free(merged);
    ManagerLog("[CFG] write %s ok=%d", cfgPath, ok ? 1 : 0);
    return ok;
}

// Ruta del config.ini que existe (o la del disco interno/USB si no hay ninguno).
static const char* ActiveConfigPath() {
    for (int i = 0; i < 3; ++i) {
        if (FileExists(kCfgPaths[i])) return kCfgPaths[i];
    }
    return DriveWritable("Hdd1:") ? kCfgPaths[0] : kCfgPaths[1];
}

bool AnyLinkInstaller_SaveConfigPrefs(int lang, bool setupDone, int usbEthEnabled, const char* driveRoot) {
    EnsureAllDriveLinks();
    // Sin unidad pedida, la del config.ini en uso: otro nuevo en Hdd1 taparia
    // los ajustes de una instalacion en USB.
    char activeRoot[16];
    _snprintf(activeRoot, sizeof(activeRoot) - 1u, "%s", ActiveConfigPath());
    activeRoot[sizeof(activeRoot) - 1u] = '\0';
    char* colon = strchr(activeRoot, ':');
    if (colon) colon[1] = '\0';
    const char* root = (driveRoot && driveRoot[0]) ? driveRoot : activeRoot;
    char appsRoot[260], appsDir[260], cfgPath[260];
    _snprintf(appsRoot, sizeof(appsRoot) - 1u, "%s\\Apps", root); appsRoot[sizeof(appsRoot) - 1u] = '\0';
    _snprintf(appsDir,  sizeof(appsDir)  - 1u, "%s\\Apps\\AnyLink 360", root); appsDir[sizeof(appsDir) - 1u] = '\0';
    _snprintf(cfgPath,  sizeof(cfgPath)  - 1u, "%s\\config.ini", appsDir); cfgPath[sizeof(cfgPath) - 1u] = '\0';
    CreateDirectoryA(appsRoot, NULL);
    CreateDirectoryA(appsDir, NULL);

    char gen[128];
    size_t pos = 0u;
    gen[0] = '\0';
    // Siempre el numero: los plugins hasta la 6.0 W8 no entienden el codigo.
    char langLine[12];
    LangSetting_FormatLine(lang, langLine);
    LaunchIni_AppendStr(gen, sizeof(gen), pos, langLine);
    if (setupDone) LaunchIni_AppendStr(gen, sizeof(gen), pos, "setup_done=1\n");
    if (usbEthEnabled >= 0) {
        LaunchIni_AppendStr(gen, sizeof(gen), pos,
                            usbEthEnabled ? "usb_eth_enabled=1\n" : "usb_eth_enabled=0\n");
    }
    return WriteConfigKeys(cfgPath, gen);
}

int AnyLinkInstaller_ReadNumber(const char* key, int defaultValue) {
    EnsureAllDriveLinks();
    static char s_cfg[kMgrConfigMax];
    char val[16];
    if (!ReadTextFile(ActiveConfigPath(), s_cfg, sizeof(s_cfg)) ||
        !ParseKeyValueLine(s_cfg, key, val, sizeof(val))) {
        return defaultValue;
    }
    return atoi(val);
}

bool AnyLinkInstaller_WriteNumber(const char* key, int value) {
    EnsureAllDriveLinks();
    char gen[96];
    _snprintf(gen, sizeof(gen) - 1u, "%s=%d\n", key, value);
    gen[sizeof(gen) - 1u] = '\0';
    return WriteConfigKeys(ActiveConfigPath(), gen);
}

void AnyLinkInstaller_MountDrives() { EnsureAllDriveLinks(); }

bool AnyLinkInstaller_ReadText(const char* key, char* out, size_t cap) {
    out[0] = '\0';
    EnsureAllDriveLinks();
    // Lo llaman varios hilos: su propio bufer.
    char* cfg = static_cast<char*>(malloc(kMgrConfigMax));
    const bool ok = cfg && ReadTextFile(ActiveConfigPath(), cfg, kMgrConfigMax) && ParseKeyValueLine(cfg, key, out, cap);
    free(cfg);
    return ok;
}

bool AnyLinkInstaller_WriteText(const char* key, const char* value) {
    EnsureAllDriveLinks();
    char gen[260];
    _snprintf(gen, sizeof(gen) - 1u, "%s=%s\n", key, value);
    gen[sizeof(gen) - 1u] = '\0';
    return WriteConfigKeys(ActiveConfigPath(), gen);
}

bool AnyLinkInstaller_ReadSetting(const char* key, bool defaultValue) {
    return AnyLinkInstaller_ReadNumber(key, defaultValue ? 1 : 0) != 0;
}

bool AnyLinkInstaller_WriteSetting(const char* key, bool value) {
    return AnyLinkInstaller_WriteNumber(key, value ? 1 : 0);
}

bool AnyLinkInstaller_SaveLanguage(int lang) {
    return AnyLinkInstaller_SaveConfigPrefs(lang, false, -1, NULL);
}

void AnyLinkInstaller_DiagnosePlugin(bool ipcOk, unsigned long activeVariant, AnyLinkPluginDiag& out) {
    memset(&out, 0, sizeof(out));
    EnsureAllDriveLinks();
    out.hack = AnyLinkInstaller_DetectHack(activeVariant, &out.hackConfident);
    static PluginStateInput in;
    memset(&in, 0, sizeof(in));
    for (int i = 0; i < 5; ++i) in.slots.slots[i].isEmpty = true;
    in.ipcOk = ipcOk;
    in.moduleLoaded = ModuleLoaded("AnyLink360.xex") || ModuleLoaded("AnyLink360_RGH.xex") ||
                      ModuleLoaded("AnyLink360_XeUnshackle.xex") || ModuleLoaded("AnyLink360_PeerPressure.xex");
    const bool hddOk = DriveWritable("Hdd1:");
    EffectiveIniPath(out.hack, hddOk ? "Hdd1:" : "Usb0:",
                     out.hack == ANYLINK_HACK_ABADAVATAR && DriveWritable("Usb0:"),
                     out.ini, sizeof(out.ini));
    static char s_ini[kInstallIniMax];
    if (ReadTextFile(out.ini, s_ini, sizeof(s_ini))) {
        LaunchIni_ParseSlots(s_ini, in.slots);
        out.slot = Install_FindAnyLink(in.slots);
        if (out.slot != 0) {
            _snprintf(out.value, sizeof(out.value) - 1u, "%s", in.slots.slots[out.slot - 1].value);
            out.value[sizeof(out.value) - 1u] = '\0';
            char path[260];
            Install_ManagerPath(out.value, path, sizeof(path));
            in.xexExists = FileExists(path);
        }
    }
    out.state = PluginState_Diagnose(in);
}

int AnyLinkInstaller_DetectHack(unsigned long activePluginVariant, bool* outHighConfidence) {
    EnsureAllDriveLinks();
    const HackResult found = Hack_Detect(ManagerSet_HackSignals(activePluginVariant));
    char value[16];
    AnyLinkInstaller_ReadText("hack_type", value, sizeof(value));
    const HackChoice c = Hack_Choose(found, Hack_ParseSetting(value));
    if (outHighConfidence) *outHighConfidence = !c.ask;
    if (c.kind != HACK_UNKNOWN) return c.kind;
    return found.kind != HACK_UNKNOWN ? found.kind : ANYLINK_HACK_RGH;
}

void AnyLinkInstaller_ScanEnvironment(int hackType, int driveMode, unsigned long activePluginVariant, AnyLinkInstallerEnv& out) {
    memset(&out, 0, sizeof(out));
    for (int i = 0; i < 5; ++i) out.slots.slots[i].isEmpty = true;
    EnsureAllDriveLinks();

    out.found = Hack_Detect(ManagerSet_HackSignals(activePluginVariant));
    out.detectedHack = AnyLinkInstaller_DetectHack(activePluginVariant, &out.detectedHackConfident);
    out.hddAvailable = DriveWritable("Hdd1:");
    out.usbAvailable = DriveWritable("Usb0:");
    out.localRghFound = FindLocalVariantXex(ANYLINK_HACK_RGH, NULL, 0u);
    out.localXeFound  = FindLocalVariantXex(ANYLINK_HACK_ABADAVATAR, NULL, 0u);
    out.localPpFound  = FindLocalVariantXex(ANYLINK_HACK_PEERPRESSURE, NULL, 0u);
    out.localFwFound  = FindLocalFirmwareDir(NULL, 0u);

    // Detectar versiones anteriores de AnyLink instaladas en consola.
    static const char* const kOldPaths[] = {
        "Hdd1:\\AnyLink360.xex",
        "Hdd1:\\PeerPressure\\AnyLink360.xex",
        "Usb0:\\AnyLink360.xex",
        "Hdd1:\\Plugins\\AnyLink360.xex"
    };
    for (size_t i = 0; i < sizeof(kOldPaths) / sizeof(kOldPaths[0]); ++i) {
        if (FileExists(kOldPaths[i])) {
            out.oldAnyLinkFound = true;
            _snprintf(out.oldAnyLinkPath, sizeof(out.oldAnyLinkPath) - 1u, "%s", kOldPaths[i]);
            out.oldAnyLinkPath[sizeof(out.oldAnyLinkPath) - 1u] = '\0';
            break;
        }
    }

    const char* driveRoot = (driveMode == ANYLINK_DRIVE_USB0 || !out.hddAvailable) ? "Usb0:" : "Hdd1:";
    EffectiveIniPath(hackType, driveRoot, out.usbAvailable, out.iniPath, sizeof(out.iniPath));
    out.usbIniHidesHdd = hackType == ANYLINK_HACK_PEERPRESSURE &&
                         FileExists(kPpLoaderIniUsb) && FileExists(kPpLoaderIniHdd);

    static char s_scanBuf[16384];
    if (ReadTextFile(out.iniPath, s_scanBuf, sizeof(s_scanBuf))) {
        // pploader.ini usa el mismo formato [Plugins] / PluginN que launch.ini.
        LaunchIni_ParseSlots(s_scanBuf, out.slots);
        int used = 0;
        for (int i = 0; i < 5; ++i) {
            LaunchIniSlotInfo& slot = out.slots.slots[i];
            if (!slot.isEmpty) ++used;
            if (!slot.isEmpty && !slot.isAnyLink) {
                // Archivo renombrado: mirar el nombre que lleva dentro (AnyLink se llamo bt360.xex).
                char path[kIniValueCap + 8u], inner[64];
                Install_ManagerPath(slot.value, path, sizeof(path));
                if (Xex_InternalName(path, inner, sizeof(inner))) {
                    if (LaunchIni_IsAnyLinkPlugin(inner)) slot.row = NULL;
                    else if (!slot.row) slot.row = PluginTable_Lookup(inner);
                    slot.isConflict = slot.row != NULL && slot.row->action == PA_REMOVE;
                }
            }
            if (slot.isConflict) ++out.totalConflicts;
        }
        out.pploaderLineCount = used; // compat: ahora cuenta slots usados
    }
}

void AnyLinkInstaller_StartStartupUpdateCheck(const char* pluginPath, unsigned long pluginVariant) {
    // #59: manager_update_check=0 en cualquier config.ini evita la conexion.
    EnsureAllDriveLinks();
    static char s_cfg[8192];
    bool net = true;
    for (size_t i = 0; net && i < sizeof(kCfgPaths) / sizeof(kCfgPaths[0]); ++i) {
        if (ReadTextFile(kCfgPaths[i], s_cfg, sizeof(s_cfg)) && !ManagerUpdateCheck_Enabled(s_cfg)) {
            ManagerLog("[UPDATE] manager_update_check=0 (%s): no se buscan actualizaciones al abrir.", kCfgPaths[i]);
            net = false;
        }
    }
    if (InterlockedCompareExchange(&g_startupUpdBusy, 1, 0) != 0) return;
    g_startupNet = net;
    _snprintf(g_startupPath, sizeof(g_startupPath) - 1u, "%s", pluginPath ? pluginPath : "");
    g_startupPath[sizeof(g_startupPath) - 1u] = '\0';
    g_startupVariant = pluginVariant;
    EnsureLock();
    EnterCriticalSection(&g_lock);
    g_startupUpd.state = ANYLINK_STARTUP_UPD_CHECKING;
    g_startupUpd.dismissed = false;
    LeaveCriticalSection(&g_lock);

    DWORD tid = 0u;
    HANDLE h = CreateThread(NULL, 256u * 1024u, StartupUpdateCheckThread, NULL, CREATE_SUSPENDED, &tid);
    if (!h) {
        InterlockedExchange(&g_startupUpdBusy, 0);
        EnsureLock();
        EnterCriticalSection(&g_lock);
        g_startupUpd.state = ANYLINK_STARTUP_UPD_OFFLINE;
        LeaveCriticalSection(&g_lock);
        return;
    }
    XSetThreadProcessor(h, 4);                         // el dibujo va en el 0 y el USB de red en el 2
    ResumeThread(h);
    CloseHandle(h);
}

void AnyLinkInstaller_GetStartupUpdate(AnyLinkStartupUpdateInfo& out) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    out = g_startupUpd;
    LeaveCriticalSection(&g_lock);
}

void AnyLinkInstaller_DismissStartupUpdate() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    g_startupUpd.dismissed = true;
    LeaveCriticalSection(&g_lock);
}

bool AnyLinkInstaller_ClearSlots(int hackType, int driveMode, unsigned int slotMask,
                                         int* outRemoved, char* outIniPath, size_t iniCap) {
    if (outRemoved) *outRemoved = 0;
    if (outIniPath && iniCap > 0u) outIniPath[0] = '\0';
    EnsureAllDriveLinks();

    const bool hddOk = DriveWritable("Hdd1:");
    const bool usbOk = DriveWritable("Usb0:");
    const char* driveRoot = (driveMode == ANYLINK_DRIVE_USB0 || !hddOk) ? "Usb0:" : "Hdd1:";
    char iniPath[260];
    EffectiveIniPath(hackType, driveRoot, usbOk, iniPath, sizeof(iniPath));
    if (outIniPath && iniCap > 0u) {
        _snprintf(outIniPath, iniCap - 1u, "%s", iniPath);
        outIniPath[iniCap - 1u] = '\0';
    }

    static char s_in[16384];
    static char s_out[18432];
    if (!ReadTextFile(iniPath, s_in, sizeof(s_in))) return false;

    int removed = 0;
    if (!LaunchIni_ClearSlots(s_in, slotMask, s_out, sizeof(s_out), &removed)) return false;
    if (outRemoved) *outRemoved = removed;
    if (removed == 0) return true;
    const bool ok = WriteTextFileSafe(iniPath, s_out);
    ManagerLog("[INSTALLER] ClearSlots %s: slots=0x%02X removed=%d ok=%d", iniPath, slotMask, removed, ok ? 1 : 0);
    return ok;
}

// Da letra a la unidad de ese ini. Las que no estan puestas dejan un enlace que no abre nada.
static void MountSource(const PluginSource& s) {
    if (!s.device) return;
    char link[16];
    _snprintf(link, sizeof(link) - 1u, "%s", s.path);
    link[sizeof(link) - 1u] = '\0';
    char* colon = strchr(link, ':');
    if (!colon) return;
    colon[1] = '\0';
    MountLink(link, s.device);
}

// Ruta que ve el Manager para lo que lista un ini. known = false: unidad que no se mira. "Usb:"
// es el primer USB que haya, no siempre el 0.
static bool ListedFile(const char* value, char* out, size_t cap, bool& known) {
    Install_ManagerPath(value, out, cap);
    known = _strnicmp(out, "Hdd1:", 5u) == 0 || (_strnicmp(out, "Usb", 3u) == 0 && out[3] >= '0' && out[3] <= '3' && out[4] == ':');
    if (!known) return false;
    if (FileExists(out)) return true;
    if (_strnicmp(value, "Usb:", 4u) == 0) {
        for (char d = '1'; d <= '2'; ++d) {
            out[3] = d;
            if (FileExists(out)) return true;
        }
        out[3] = '0';
    }
    return false;
}

void AnyLinkInstaller_LoadPlugins(unsigned long activeVariant, PluginView& v, int at) {
    memset(&v, 0, sizeof(v));
    EnsureAllDriveLinks();
    const int hack = AnyLinkInstaller_DetectHack(activeVariant, NULL);
    unsigned int found = 0u;
    for (int i = 0; i < kPluginSourceCount; ++i) {
        MountSource(kPluginSources[i]);
        if (FileExists(kPluginSources[i].path)) found |= 1u << i;
    }
    // DashLaunch se queda en memoria y pploader no: si esta, es el quien manda, diga lo que diga
    // la deteccion. Los del otro cargador se ensenan detras.
    const bool dash = ModuleLoaded("launch.xex");
    v.files = PluginSources_Order(found, !dash && hack == ANYLINK_HACK_PEERPRESSURE, v.order);
    v.rerun = hack == ANYLINK_HACK_ABADAVATAR;
    if (v.files == 0) {
        ManagerLog("[PLUGINS] sin launch.ini ni pploader.ini (hack=%d)", hack);
        return;
    }
    v.at = at >= 0 && at < v.files ? at : 0;
    const PluginSource& src = kPluginSources[v.order[v.at]];
    char* text = static_cast<char*>(malloc(kPpLoaderIniMax));
    FileTxnFs fs;
    v.readable = text && (src.readOnly ? ReadTextFile(src.path, text, kPpLoaderIniMax) && !LaunchIni_IsUtf16(text)
                                       : PluginSlots_Read(fs, src.path, text) == PSLOT_OK);
    if (v.readable) v.count = PluginSlots_List(text, v.entry);
    free(text);
    ManagerLog("[PLUGINS] %s %d/%d hack=%d dashlaunch=%d leido=%d", src.show, v.at + 1, v.files, hack, dash ? 1 : 0, v.readable ? 1 : 0);
    for (int i = 0; i < v.count; ++i) {
        const char* value = v.entry[i].value;
        if (!value[0]) continue;
        char path[kIniValueCap + 8u], inner[64];
        bool known = false;
        const bool there = ListedFile(value, path, sizeof(path), known);
        const char* file = value;
        for (const char* p = value; *p; ++p) if (*p == '\\' || *p == '/' || *p == ':') file = p + 1;
        v.self[i] = LaunchIni_IsAnyLinkPlugin(value);
        v.row[i] = v.self[i] ? NULL : PluginTable_Lookup(value);
        if (there && !v.self[i] && Xex_InternalName(path, inner, sizeof(inner))) {
            // Archivo renombrado: vale el nombre que lleva dentro.
            if (LaunchIni_IsAnyLinkPlugin(inner)) { v.self[i] = true; v.row[i] = NULL; }
            else if (!v.row[i]) v.row[i] = PluginTable_Lookup(inner);
        }
        // Solo se dice "cargado" si se ve en memoria: algunos hacen su parche y se descargan.
        v.badge[i] = static_cast<unsigned char>(file[0] && ModuleLoaded(file) ? PLB_LOADED : known && !there ? PLB_MISSING : PLB_NONE);
        ManagerLog("[PLUGINS]   plugin%d%s = %s%s", v.entry[i].slot, v.entry[i].off ? " (desactivado)" : "", value,
                   v.badge[i] == PLB_LOADED ? " [cargado]" : v.badge[i] == PLB_MISSING ? " [no esta el archivo]" : "");
    }
}

int AnyLinkInstaller_ChangePlugin(const PluginSource& ini, const PluginEntry& what, int* slot) {
    int used = 0;
    PluginSlotsResult r = PSLOT_WRITE;
    if (!ini.readOnly) {
        EnsureAllDriveLinks();
        MountSource(ini);
        FileTxnFs fs;
        r = PluginSlots_Apply(fs, ini.path, what, &used);
    }
    ManagerLog("[PLUGINS] %s: %s plugin%d = %s (slot %d) resultado=%d", ini.show, what.off ? "reactivar" : "desactivar",
               what.slot, what.value, used, static_cast<int>(r));
    if (slot) *slot = used;
    return r;
}

bool AnyLinkInstaller_Start(const AnyLinkInstallerOptions& opts) {
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) return false;
    g_opts = opts;
    EnsureLock();
    EnterCriticalSection(&g_lock);
    memset(&g_snap, 0, sizeof(g_snap));
    g_snap.state = ANYLINK_INSTALL_WORKING;
    g_snap.progress = 5u;
    _snprintf(g_snap.stepText, sizeof(g_snap.stepText) - 1u, "0/5");
    _snprintf(g_snap.message, sizeof(g_snap.message) - 1u, "%s", MText(MT_IMSG_START));
    LeaveCriticalSection(&g_lock);

    DWORD tid = 0u;
    HANDLE h = CreateThread(NULL, 256u * 1024u, InstallerWorkerThread, NULL, CREATE_SUSPENDED, &tid);
    if (!h) {
        InterlockedExchange(&g_busy, 0);
        SetSnap(ANYLINK_INSTALL_ERROR, 0u, MText(MT_ERROR_WORD), MText(MT_IERR_OTHER));
        return false;
    }
    XSetThreadProcessor(h, 4);                         // el dibujo va en el 0 y el USB de red en el 2
    ResumeThread(h);
    CloseHandle(h);
    return true;
}

void AnyLinkInstaller_RebootConsole() {
    // 3 = HalRebootQuiesceRoutine (reinicio caliente seguro estandar en Xbox 360).
    HalReturnToFirmware(3u);
}
