#include "compat.h"
#include "logger.h"
#include "lang.h"
#include "xbox_hooks.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
extern "C" {
    BOOLEAN __stdcall MmIsAddressValid(PVOID VirtualAddress);
}
#endif

namespace {

char g_text[192] = "";
bool g_hasConflict = false;
bool g_usbdSecActive = false;
bool g_foreignHid = false;
bool g_scanned = false;
volatile bool g_notified = false;

bool ContainsNoCase(const char* haystack, const char* needle) {
    if (!haystack || !needle || !needle[0]) return false;
    const size_t n = strlen(needle);
    for (const char* p = haystack; *p; ++p) {
        size_t i = 0;
        while (i < n && p[i]) {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
            if (a != b) break;
            ++i;
        }
        if (i == n) return true;
    }
    return false;
}

// Un driver HID ajeno compite de verdad por las interfaces. UsbdSecPatch no:
// es un parche de autenticacion del kernel. hiddriver360 es el caso real.
bool IsForeignHidToken(const char* line) {
    // NOTA: "bt360" era el nombre previo del propio plugin AnyLink360, por lo
    // que NO debe marcarse como driver HID ajeno (causaba un falso conflicto al
    // renombrar el plugin a bt360.xex). Solo se marcan drivers HID de terceros.
    return ContainsNoCase(line, "hiddriver") ||
           ContainsNoCase(line, "hid_filter") ||
           ContainsNoCase(line, "hidfilter") ||
           ContainsNoCase(line, "usbhid") ||
           ContainsNoCase(line, "xboxhid");
}

bool ScanLaunchIni(const char* path, char* otherPlugin, int otherSize) {
    FILE* f = fopen(path, "r");
    if (!f) return false;
    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), f)) {
        char* trim = line;
        while (*trim == ' ' || *trim == '\t') ++trim;
        if (*trim == '\0' || *trim == ';' || *trim == '#' || *trim == '\r' || *trim == '\n') continue;
        if (!IsForeignHidToken(trim)) continue;
        // Quedarse con el nombre del plugin (ultimo tramo tras '\' o '/').
        char* base = line;
        for (char* p = line; *p; ++p) {
            if (*p == '\\' || *p == '/') base = p + 1;
        }
        char* nl = strchr(base, '\r');
        if (!nl) nl = strchr(base, '\n');
        if (nl) *nl = '\0';
        // Recortar espacios finales.
        size_t len = strlen(base);
        while (len > 0 && (base[len - 1] == ' ' || base[len - 1] == '\t')) {
            base[--len] = '\0';
        }
        if (base[0] != '\0') {
            _snprintf(otherPlugin, otherSize - 1, "%s", base);
            otherPlugin[otherSize - 1] = '\0';
            found = true;
        }
    }
    fclose(f);
    return found;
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

} // namespace

bool Compat_Scan() {
    if (g_scanned) return g_hasConflict;
    g_scanned = true;
    g_text[0] = '\0';
    g_hasConflict = false;
    g_foreignHid = false;
    g_usbdSecActive = false;

    // 1) Parche integrado de XeUnshackle: informativo, compatible.
    g_usbdSecActive = UsbdSecPatchActive();

    // 2) Driver HID ajeno declarado en launch.ini (se comprueba SIEMPRE,
    //    aunque el parche integrado este activo: antes se saltaba por error).
    //    No se sondean modulos del kernel: en ABadAvatar es innecesario y
    //    preferimos no tocar nada que no sea estrictamente de lectura.
    char iniPlugin[64];
    iniPlugin[0] = '\0';
    bool iniFound = false;
    const char* iniCandidates[6] = {
        "Hdd:\\launch.ini",
        "Usb0:\\launch.ini",
        "Usb1:\\launch.ini",
        "Usb2:\\launch.ini",
        "Usb3:\\launch.ini",
        "IntMu:\\launch.ini"
    };
    for (int i = 0; i < 6 && !iniFound; ++i) {
        iniFound = ScanLaunchIni(iniCandidates[i], iniPlugin, sizeof(iniPlugin));
    }

    g_foreignHid = iniFound;
    if (g_foreignHid) {
        g_hasConflict = true;
        _snprintf(g_text, sizeof(g_text) - 1,
                  "Conflicting HID driver active: %s. Remove it from launch.ini and reboot.", iniPlugin);
        g_text[sizeof(g_text) - 1] = '\0';
    } else if (g_usbdSecActive) {
        _snprintf(g_text, sizeof(g_text) - 1,
                  "XeUnshackle: built-in UsbdSecPatch active (compatible).");
        g_text[sizeof(g_text) - 1] = '\0';
    } else {
        _snprintf(g_text, sizeof(g_text) - 1, "No conflicting HID drivers detected.");
        g_text[sizeof(g_text) - 1] = '\0';
    }

    LogInfo("[COMPAT] authPatch=%d foreignHid=%d ini=%s",
            g_usbdSecActive ? 1 : 0, g_foreignHid ? 1 : 0,
            iniFound ? iniPlugin : "-");
    if (g_hasConflict) {
        LogInfo("[COMPAT] %s", g_text);
    } else if (g_usbdSecActive) {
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

bool Compat_IsUsbdSecPatchActive() {
    return g_usbdSecActive;
}

const char* Compat_GetText() {
    return g_text;
}

void Compat_NotifyOnce() {
    // Solo avisar si hay un driver HID ajeno real. El parche integrado de
    // XeUnshackle es compatible y no debe generar ningun aviso al arrancar.
    if (!g_hasConflict || g_notified) return;
    g_notified = true;
    ShowConsoleNotification(LT(LT_CONFLICT));
}
