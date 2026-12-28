// SPDX-License-Identifier: GPL-3.0-or-later
#include "compat.h"
#include "logger.h"
#include "sys_mem.h"
#include "lang.h"
#include "config_store.h"
#include "plugin_table.h"
#include "xbox_hooks.h"
#include "cloud_compat_policy.h"
#include "xinput_virtual.h"
#include "guide_panel.h"
#include "common/dash_detect.h"

// 0 = variante XeUnshackle, que trae el parche USB y AnyLink no lo escribe.
#ifndef ANYLINK_INCLUDE_USBDSEC
#define ANYLINK_INCLUDE_USBDSEC 1
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
extern "C" {
    BOOLEAN __stdcall MmIsAddressValid(PVOID VirtualAddress);
    DWORD   __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);

    typedef struct _ANSI_STRING_COMPAT {
        USHORT Length;
        USHORT MaximumLength;
        PCHAR  Buffer;
    } ANSI_STRING_COMPAT, *PANSI_STRING_COMPAT;

    typedef struct _OBJECT_ATTRIBUTES_COMPAT {
        HANDLE RootDirectory;
        PANSI_STRING_COMPAT ObjectName;
        ULONG Attributes;
    } OBJECT_ATTRIBUTES_COMPAT, *POBJECT_ATTRIBUTES_COMPAT;

    typedef struct _IO_STATUS_BLOCK_COMPAT {
        union {
            LONG Status;
            PVOID Pointer;
        };
        ULONG_PTR Information;
    } IO_STATUS_BLOCK_COMPAT, *PIO_STATUS_BLOCK_COMPAT;

    LONG __stdcall NtCreateFile(
        PHANDLE FileHandle,
        ACCESS_MASK DesiredAccess,
        POBJECT_ATTRIBUTES_COMPAT ObjectAttributes,
        PIO_STATUS_BLOCK_COMPAT IoStatusBlock,
        PLARGE_INTEGER AllocationSize,
        ULONG FileAttributes,
        ULONG ShareAccess,
        ULONG CreateDisposition,
        ULONG CreateOptions);
    LONG __stdcall NtReadFile(
        HANDLE FileHandle, HANDLE Event, PVOID ApcRoutine, PVOID ApcContext,
        PIO_STATUS_BLOCK_COMPAT IoStatusBlock, PVOID Buffer, ULONG Length,
        PLARGE_INTEGER ByteOffset);
    LONG __stdcall NtClose(HANDLE Handle);
    HRESULT __stdcall ObCreateSymbolicLink(PANSI_STRING_COMPAT SymbolicLinkName, PANSI_STRING_COMPAT DeviceName);
}
#endif

namespace {

char g_text[192] = "";
bool g_hasConflict = false;
#ifdef _XBOX
volatile LONG g_usbdSecActive = 0;
#else
bool g_usbdSecActive = false;
#endif
bool g_foreignHid = false;
bool g_scanned = false;
volatile bool g_notified = false;
char g_activeDrive[16] = "";

struct IniDrive {
    const char* name;
    const char* dev0;
    const char* dev1;
};

static const IniDrive kIniDrives[] = {
    { "Hdd1:", "\\Device\\Harddisk0\\Partition1", NULL },
    { "Hdd:",  "\\Device\\Harddisk0\\Partition1", NULL },
    { "Usb0:", "\\Device\\Mass0", NULL },
    { "Usb1:", "\\Device\\Mass1", NULL },
    { "Usb2:", "\\Device\\Mass2", NULL },
    { "Usb3:", "\\Device\\Mass3", NULL },
    { "IntMu:", "\\Device\\BuiltInMuSfc", "\\Device\\BuiltInMuMmcStorage" }
};

static const int kIniDriveCount = static_cast<int>(sizeof(kIniDrives) / sizeof(kIniDrives[0]));

static const char* CompatIniFileName() {
#if defined(ANYLINK_PEERPRESSURE) && ANYLINK_PEERPRESSURE
    return "pploader.ini";
#else
    return "launch.ini";
#endif
}

int  g_dashKind = DASH_AUTO;  // el que abre la consola segun el ini; DASH_AUTO: no lo dice
char g_guidePlugin[48] = ""; // plugin de la Guia de la tabla que esta cargado
char g_padPlugin[48] = "";   // y uno de mandos
char g_selfFile[64] = "";    // nombre de archivo de AnyLink: pudo renombrarse (bt360.xex)

const char* FileOf(const char* path) {
    const char* base = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '\\' || *p == '/' || *p == ':') base = p + 1;
    }
    return base;
}

// Compite por los mismos dispositivos USB; lo demas solo se anota.
bool TakesUsbDevices(const PluginRow& row) {
    return row.action == PA_REMOVE && (row.touches & (PT_USB | PT_BT)) != 0;
}

void LogKnown(const char* where, const char* file, const PluginRow& row) {
    static const char* const kWhat[] = {
        "choca con AnyLink; quitalo desde el Manager",
        "puede chocar con AnyLink",
        "AnyLink mira sus ganchos y cede si no puede compartirlos",
        "compatible"
    };
    LogInfo("[COMPAT] %s: %s (%s): %s.", where, file, row.label, kWhat[row.action & 3]);
}

void SetConflict(const char* plugin) {
    g_foreignHid = true;
    g_hasConflict = true;
    _snprintf(g_text, sizeof(g_text) - 1,
              "Conflicting HID driver active: %s. Remove it from %s and reboot.", plugin, CompatIniFileName());
    g_text[sizeof(g_text) - 1] = '\0';
}

// Solo las claves plugin1..plugin5, que son las que leen DashLaunch y pploader.
bool ScanIniText(char* text, char* otherPlugin, int otherSize) {
    bool found = false;
    char* cursor = text;
    while (cursor && *cursor) {
        char* line = cursor;
        cursor = strchr(line, '\n');
        if (cursor) *cursor++ = '\0';
        while (*line == ' ' || *line == '\t') ++line;
        if (_strnicmp(line, "plugin", 6) != 0 || line[6] < '1' || line[6] > '5') continue;
        char* value = line + 7;
        while (*value == ' ' || *value == '\t') ++value;
        if (*value != '=') continue;
        ++value;
        while (*value == ' ' || *value == '\t') ++value;
        size_t len = strlen(value);
        while (len > 0 && static_cast<unsigned char>(value[len - 1]) <= ' ') value[--len] = '\0';
        const char* file = FileOf(value);
        if (g_selfFile[0] != '\0' && _stricmp(file, g_selfFile) == 0) continue;
        const PluginRow* row = PluginTable_Lookup(value);
        if (!row) continue;
        LogKnown(CompatIniFileName(), file, *row);
        if (!found && TakesUsbDevices(*row)) {
            _snprintf(otherPlugin, otherSize - 1, "%s", file);
            otherPlugin[otherSize - 1] = '\0';
            found = true;
        }
    }
    return found;
}

void NotePlugin(char* out, size_t cap, const char* file) {
    if (out[0]) return;
    _snprintf(out, cap - 1u, "%s", file);
    out[cap - 1u] = '\0';
}

void OnModule(const char* file, const char* internalName, u32, u32) {
    const PluginRow* row = PluginTable_Lookup(file);
    if (!row) row = PluginTable_Lookup(internalName);
    if (!row) return;
    LogKnown("cargado", file, *row);
    if (row->touches & PT_GUIDE) NotePlugin(g_guidePlugin, sizeof(g_guidePlugin), file);
    if (row->touches & PT_PAD) NotePlugin(g_padPlugin, sizeof(g_padPlugin), file);
    if (!g_hasConflict && TakesUsbDevices(*row)) SetConflict(file);
}

#ifdef _XBOX
static bool ReadIniNtPath(const char* ntPath, char* outBuf, int cap, int* outLen) {
    if (!ntPath || !outBuf || cap <= 1) return false;
    bool ok = false;
    __try {
        char path[260];
        _snprintf(path, sizeof(path), "%s", ntPath);
        path[sizeof(path) - 1] = '\0';
        ANSI_STRING_COMPAT objName = { static_cast<USHORT>(strlen(path)),
                                       static_cast<USHORT>(strlen(path) + 1u), path };
        OBJECT_ATTRIBUTES_COMPAT objAttr = { NULL, &objName, 0x40u };
        IO_STATUS_BLOCK_COMPAT ios;
        memset(&ios, 0, sizeof(ios));
        HANDLE hFile = NULL;
        // FILE_READ_DATA | SYNCHRONIZE, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT
        LONG st = NtCreateFile(&hFile, 0x00100001u, &objAttr, &ios, NULL,
                               FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               1u, 0x20u);
        if (st == 0 && hFile != NULL) {
            LARGE_INTEGER off;
            off.HighPart = 0;
            off.LowPart = 0;
            memset(&ios, 0, sizeof(ios));
            LONG rst = NtReadFile(hFile, NULL, NULL, NULL, &ios, outBuf,
                                  static_cast<ULONG>(cap - 1), &off);
            // STATUS_END_OF_FILE = 0xC0000011; un archivo vacio es valido.
            if (rst == 0 || rst == static_cast<LONG>(0xC0000011)) {
                int len = (rst == 0) ? static_cast<int>(ios.Information) : 0;
                if (len < 0) len = 0;
                if (len >= cap) len = cap - 1;
                outBuf[len] = '\0';
                if (outLen) *outLen = len;
                ok = true;
            }
            NtClose(hFile);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    return ok;
}

static void EnsureDriveLetterAlias(const char* driveName, const char* devicePath) {
    if (!driveName || !devicePath) return;
    __try {
        char linkBuf[32];
        char sysBuf[40];
        char devBuf[64];
        _snprintf(linkBuf, sizeof(linkBuf), "\\??\\%s", driveName);
        _snprintf(sysBuf, sizeof(sysBuf), "\\System??\\%s", driveName);
        _snprintf(devBuf, sizeof(devBuf), "%s", devicePath);
        ANSI_STRING_COMPAT linkStr = { static_cast<USHORT>(strlen(linkBuf)),
                                       static_cast<USHORT>(strlen(linkBuf) + 1u), linkBuf };
        ANSI_STRING_COMPAT sysStr = { static_cast<USHORT>(strlen(sysBuf)),
                                      static_cast<USHORT>(strlen(sysBuf) + 1u), sysBuf };
        ANSI_STRING_COMPAT devStr = { static_cast<USHORT>(strlen(devBuf)),
                                      static_cast<USHORT>(strlen(devBuf) + 1u), devBuf };
        ObCreateSymbolicLink(&linkStr, &devStr);
        ObCreateSymbolicLink(&sysStr, &devStr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
#endif

static bool LoadIniFromDrive(const char* driveName, const IniDrive& drive, const char* fileName,
                             char* outBuf, int cap, int* outLen) {
    if (outLen) *outLen = 0;
    if (outBuf && cap > 0) outBuf[0] = '\0';
#ifdef _XBOX
    // 1) Ruta con letra de unidad (creando el alias si falta).
    const char* devs[2] = { drive.dev0, drive.dev1 };
    for (int d = 0; d < 2; ++d) {
        if (!devs[d]) continue;
        EnsureDriveLetterAlias(driveName, devs[d]);
        char aliasPath[260];
        _snprintf(aliasPath, sizeof(aliasPath), "%s\\%s", driveName, fileName);
        aliasPath[sizeof(aliasPath) - 1] = '\0';
        FILE* f = fopen(aliasPath, "rb");
        if (f) {
            const size_t got = fread(outBuf, 1u, static_cast<size_t>(cap - 1), f);
            fclose(f);
            outBuf[got] = '\0';
            if (outLen) *outLen = static_cast<int>(got);
            return true;
        }
    }
    // 2) Ruta NT nativa (\Device\...) como fallback en arranque temprano.
    for (int d = 0; d < 2; ++d) {
        if (!devs[d]) continue;
        char ntPath[260];
        _snprintf(ntPath, sizeof(ntPath), "%s\\%s", devs[d], fileName);
        ntPath[sizeof(ntPath) - 1] = '\0';
        if (ReadIniNtPath(ntPath, outBuf, cap, outLen)) {
            return true;
        }
    }
#else
    (void)driveName; (void)drive;
    FILE* f = fopen(fileName, "rb");
    if (f) {
        const size_t got = fread(outBuf, 1u, static_cast<size_t>(cap - 1), f);
        fclose(f);
        outBuf[got] = '\0';
        if (outLen) *outLen = static_cast<int>(got);
        return true;
    }
#endif
    return false;
}

bool UsbdSecPatchActive() {
#ifdef _XBOX
    __try {
        void* p = ResolveModuleExport("xboxkrnl.exe", 745u); // UsbdIsDeviceAuthenticated
        if (!p || !MmIsAddressValid(p)) return false;
        const u32* code = reinterpret_cast<const u32*>(p);
        // Parche tipico: li r3,1 ; blr
        return (code[0] == 0x38600001u && code[1] == 0x4E800020u);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#else
    return false;
#endif
}

// Modulo que contiene una direccion. El recorrido no lleva contexto: solo hilo principal.
u32  g_findAddress = 0u;
char g_findName[48] = "";
void FindOwner(const char* file, const char*, u32 base, u32 size) {
    if (g_findAddress - base < size) NotePlugin(g_findName, sizeof(g_findName), file);
}

// Estado de un grupo de ganchos y, si hay otro plugin por medio, cual.
int ShareOf(void* self, const HookUse* uses, int count, char* owner, size_t cap) {
    HookShare top = { HOOK_FREE, 0u };
    for (int i = 0; i < count; ++i) {
        const HookShare s = HookUse_Describe(uses[i]);
        if (HookShare_Rank(s.state) > HookShare_Rank(top.state)) top = s;
    }
    owner[0] = '\0';
    if (top.state <= HOOK_OURS) return top.state;
    g_findAddress = top.jump;
    g_findName[0] = '\0';
    if (top.jump) ForEachLoadedModule(self, FindOwner);
    _snprintf(owner, cap - 1u, "%s", g_findName[0] ? g_findName : "un plugin sin identificar");
    owner[cap - 1u] = '\0';
    return top.state;
}

int FindDriveIndexByName(const char* name) {
    if (!name || !name[0]) return -1;
    for (int i = 0; i < kIniDriveCount; ++i) {
        if (_stricmp(kIniDrives[i].name, name) == 0) return i;
    }
    return -1;
}

} // namespace

void Compat_SetActiveDir(const char* appsDir) {
    g_activeDrive[0] = '\0';
    if (!appsDir || !appsDir[0]) return;
    if (strncmp(appsDir, "Hdd1:", 5) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Hdd1:");
    else if (strncmp(appsDir, "Hdd:", 4) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Hdd:");
    else if (strncmp(appsDir, "Usb0:", 5) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb0:");
    else if (strncmp(appsDir, "Usb1:", 5) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb1:");
    else if (strncmp(appsDir, "Usb2:", 5) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb2:");
    else if (strncmp(appsDir, "Usb3:", 5) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb3:");
    else if (strncmp(appsDir, "IntMu:", 6) == 0) _snprintf(g_activeDrive, sizeof(g_activeDrive), "IntMu:");
    else if (strstr(appsDir, "Harddisk0") != NULL) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Hdd1:");
    else if (strstr(appsDir, "Mass3") != NULL) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb3:");
    else if (strstr(appsDir, "Mass2") != NULL) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb2:");
    else if (strstr(appsDir, "Mass1") != NULL) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb1:");
    else if (strstr(appsDir, "Mass0") != NULL) _snprintf(g_activeDrive, sizeof(g_activeDrive), "Usb0:");
    else if (strstr(appsDir, "BuiltInMu") != NULL) _snprintf(g_activeDrive, sizeof(g_activeDrive), "IntMu:");
    g_activeDrive[sizeof(g_activeDrive) - 1] = '\0';
}

bool Compat_Scan(void* self) {
    if (g_scanned) return g_hasConflict;
    char path[260];
    if (ExtractPluginLoadPath(self, path, sizeof(path))) {
        _snprintf(g_selfFile, sizeof(g_selfFile) - 1, "%s", FileOf(path));
        g_selfFile[sizeof(g_selfFile) - 1] = '\0';
    }
    g_scanned = true;
    g_text[0] = '\0';
    g_hasConflict = false;
    g_foreignHid = false;
    Compat_SetUsbdSecPatchActive(false);

    // 1) Parche integrado de XeUnshackle: informativo, compatible.
    const bool secActive = UsbdSecPatchActive();
    Compat_SetUsbdSecPatchActive(secActive);

    // 2) Driver HID ajeno declarado en launch.ini (o pploader.ini en la variante
    //    Peer Pressure). Se comprueba la unidad activa primero y luego todas las
    //    unidades estándar, con letra de unidad y fallback NT nativo.
    char iniPlugin[64];
    iniPlugin[0] = '\0';
    const char* iniFileName = CompatIniFileName();
    const int activeIdx = FindDriveIndexByName(g_activeDrive);
    char iniSource[96] = "-";
    bool iniRead = false;

    // Solo se usa al arrancar: reservarlo aqui quita 32 KB de la imagen.
    const int kIniBufBytes = 32768;
    char* iniBuf = static_cast<char*>(SysMem_Alloc(kIniBufBytes + sizeof(DashList)));
    if (!iniBuf) LogError("[COMPAT] Sin memoria para leer %s.", iniFileName);
    for (int pass = 0; iniBuf && pass < kIniDriveCount && !iniRead; ++pass) {
        int idx = pass;
        if (pass == 0 && activeIdx >= 0) {
            idx = activeIdx;
        } else if (activeIdx >= 0) {
            if (pass <= activeIdx) idx = pass - 1;
            if (idx < 0 || idx == activeIdx) continue;
        }
        if (idx < 0 || idx >= kIniDriveCount) continue;
        const IniDrive& drv = kIniDrives[idx];
        int len = 0;
        if (LoadIniFromDrive(drv.name, drv, iniFileName, iniBuf, kIniBufBytes, &len)) {
            iniRead = true;
            _snprintf(iniSource, sizeof(iniSource), "%s\\%s", drv.name, iniFileName);
            iniSource[sizeof(iniSource) - 1] = '\0';
            DashList& dashes = *reinterpret_cast<DashList*>(iniBuf + kIniBufBytes);
            dashes.count = 0;
            Dash_ScanIni(iniBuf, dashes);           // antes: ScanIniText parte las lineas
            for (int d = 0; d < dashes.count; ++d) if (dashes.e[d].isDefault) g_dashKind = dashes.e[d].kind;
            if (ScanIniText(iniBuf, iniPlugin, sizeof(iniPlugin))) SetConflict(iniPlugin);
        }
    }
    SysMem_Free(iniBuf);

    if (g_foreignHid) {
        // El texto ya lo puso SetConflict.
    } else if (secActive) {
        _snprintf(g_text, sizeof(g_text) - 1,
                  "XeUnshackle: built-in UsbdSecPatch active (compatible).");
        g_text[sizeof(g_text) - 1] = '\0';
    } else {
        _snprintf(g_text, sizeof(g_text) - 1, "No conflicting HID drivers detected.");
        g_text[sizeof(g_text) - 1] = '\0';
    }

    LogInfo("[COMPAT] authPatch=%d foreignHid=%d ini=%s",
            secActive ? 1 : 0, g_foreignHid ? 1 : 0, iniSource);
    if (g_hasConflict) {
        LogInfo("[COMPAT] %s", g_text);
    } else if (secActive) {
        LogInfo("[COMPAT] XeUnshackle/UsbdSecPatch integrado: compatible "
                "(XInput nativo para mandos Xbox; HID/BT para el resto).");
    } else {
        LogInfo("[COMPAT] Sin conflictos conocidos.");
    }
    return g_hasConflict;
}

bool Compat_HasConflict() {
    return g_hasConflict;
}

bool Compat_HasForeignHidDriver() {
    return g_foreignHid;
}

bool Compat_IsModuleLoaded(const char* moduleName) {
#ifdef _XBOX
    if (!moduleName || moduleName[0] == '\0') return false;
    HANDLE h = NULL;
    return (XexGetModuleHandle(moduleName, &h) >= 0 && h != NULL);
#else
    (void)moduleName;
    return false;
#endif
}

bool Compat_IsUsbdSecPatchActive() {
#ifdef _XBOX
    return InterlockedCompareExchange(&g_usbdSecActive, 0, 0) != 0;
#else
    return g_usbdSecActive;
#endif
}

void Compat_SetUsbdSecPatchActive(bool active) {
#ifdef _XBOX
    InterlockedExchange(&g_usbdSecActive, active ? 1 : 0);
#else
    g_usbdSecActive = active;
#endif
}

const char* Compat_GetText() {
    return g_text;
}

unsigned int Compat_CloudModules() {
    unsigned int mask = 0u;
    for (int i = 0; i < 3; ++i) if (Compat_IsModuleLoaded(kCloudModules[i])) mask |= 1u << i;
    return mask;
}

void Compat_LogSharing(void* self, unsigned int bootTitleId) {
    HookUse uses[5];
    char guideOwner[48], padOwner[48];
    int iat = 0;
    const int guideUses = GuidePanel_HookUses(uses, 5, &iat);
    const int guide = ShareOf(self, uses, guideUses, guideOwner, sizeof(guideOwner));
    const int padUses = Xv_HookUses(uses, 5);
    const int pads = ShareOf(self, uses, padUses, padOwner, sizeof(padOwner));
    const char* const dash = Dash_Name(g_dashKind);
    LogInfo("[DASH] inicio=0x%08X %s=%s; Guia: %s %s (hud %d/2, plugin de la Guia: %s); mandos: %s %s (otro plugin: %s).",
            bootTitleId, CompatIniFileName(), dash[0] ? dash : (g_dashKind == DASH_OTHER ? "otro" : "sin dato"),
            guideUses ? HookShare_Text(guide) : "apagada", guideOwner, iat, g_guidePlugin[0] ? g_guidePlugin : "no",
            padUses ? HookShare_Text(pads) : "apagados", padOwner, g_padPlugin[0] ? g_padPlugin : "no");
    // El panel vive con uno solo de sus ganchos: solo se avisa si no le queda ninguno.
    if (guideUses != 0 && guide == HOOK_CEDED && !GuidePanel_HasHooks()) ShowConsoleNotification(LT(LT_YIELD_GUIDE));
    if (padUses != 0 && !Xv_IsAvailable() && pads == HOOK_CEDED) ShowConsoleNotification(LT(LT_YIELD_PADS));
}

void Compat_NotifyOnce() {
    // Solo avisar si hay un driver HID ajeno real. El parche integrado de
    // XeUnshackle es compatible y no debe generar ningun aviso al arrancar.
    if (!g_hasConflict || g_notified) return;
    g_notified = true;
    ShowConsoleNotification(LT(LT_CONFLICT));
}

void Compat_ScanModules(void* self) {
    if (!ForEachLoadedModule(self, OnModule)) {
        LogInfo("[COMPAT] No se pudo recorrer la lista de modulos cargados.");
    }
    Compat_NotifyOnce();
#if !ANYLINK_INCLUDE_USBDSEC
    // A estas alturas XeUnshackle ya tuvo tiempo de parchear.
    const bool active = UsbdSecPatchActive();
    Compat_SetUsbdSecPatchActive(active);
    if (!active) {
        LogError("[COMPAT] El parche USB de XeUnshackle no esta activo: la consola puede rechazar "
                 "mandos y adaptadores no oficiales. AnyLink no lo escribe en esta variante.");
        if (!g_hasConflict) {
            _snprintf(g_text, sizeof(g_text) - 1,
                      "XeUnshackle USB patch is not active. Run XeUnshackle again.");
            g_text[sizeof(g_text) - 1] = '\0';
        }
        ShowConsoleNotification(LT(LT_SEC_MISSING));
    }
#endif
}
