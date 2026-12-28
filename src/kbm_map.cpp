// SPDX-License-Identifier: GPL-3.0-or-later
#include "kbm_map.h"
#include "anylink_time.h"
#include "sys_mem.h"
#include "title_profile.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef _XBOX
#include <xtl.h>
#endif

struct KbmStoredProfile {
    unsigned int titleId;
    char         name[KBM_PROFILE_NAME_LEN];
    KbmConfig    cfg;
};

static KbmConfig        g_cfg;
static KbmConfig        g_defaultCfg;
static KbmStoredProfile g_profiles[KBM_MAX_PROFILES];
static int              g_profileCount = 0;
static unsigned int     g_activeTitleId = 0;

// Lo que fija el perfil del juego (title_profile.h): byte a byte sobre g_cfg.
struct KbmOverlay {
    KbmConfig cfg;
    KbmConfig mask;
    u8        curve;     // 0 = la de siempre
};
static KbmOverlay* g_over = NULL;

static HidKeyboardState g_kb;
static HidMouseState    g_ms;
static HidPadState      g_pad;

static volatile long    g_lock = 0;
static volatile int     g_initialized = 0;
static bool             g_cloudMode = false;
static bool             g_cloudSession = false;

static int  g_mouseAccumX = 0;
static int  g_mouseAccumY = 0;
static int  g_wheelAccum = 0;
static float g_velX = 0.0f;
static float g_velY = 0.0f;

static u8   g_prevKeys[6];
static u8   g_prevKeyCount = 0;
static u16  g_prevModifiers = 0;
static u16  g_prevMouseButtons = 0;

static u8   g_lastKey = 0;
static u8   g_lastMouseButton = 0;
static u32  g_lastKeySeq = 0;
static u32  g_lastMouseSeq = 0;

static volatile u32 g_activeMs = 0;
static volatile int g_active = 0;
static bool g_mouseMovementCaptured = false;
static volatile int g_seenDevice = 0;
static volatile u32 g_generation = 1;

static char g_appsDir[260];

static const int kKbmTextCap = 12288;

// Buffer para leer y escribir los .ini; solo se usa desde hilos que tocan el
// disco. Se pide una vez y ya no se suelta. NULL si no hubo memoria: entonces no
// se vuelve a pedir, para no guardar encima de un archivo que no se pudo leer.
static char* KbmTextBuf() {
    static char* volatile s_buf = NULL;
    static volatile long s_failed = 0;
#ifdef _XBOX
    if (s_buf == NULL && s_failed == 0) {
        char* p = static_cast<char*>(SysMem_Alloc(kKbmTextCap));
        if (!p) InterlockedExchange(&s_failed, 1);
        else if (InterlockedCompareExchangePointer(reinterpret_cast<PVOID volatile*>(&s_buf), p, NULL) != NULL) SysMem_Free(p);
    }
#else
    if (s_buf == NULL && s_failed == 0) {
        s_buf = static_cast<char*>(SysMem_Alloc(kKbmTextCap));
        if (s_buf == NULL) s_failed = 1;
    }
#endif
    return s_buf;
}

static void KbmLock() {
#ifdef _XBOX
    while (InterlockedCompareExchange(&g_lock, 1, 0) != 0) {}
#endif
}
static void KbmUnlock() {
#ifdef _XBOX
    InterlockedExchange(&g_lock, 0);
#endif
}

static volatile long g_padSeq = 0;

static void PublishPad(const HidPadState& p) {
#ifdef _XBOX
    InterlockedIncrement(&g_padSeq);
#else
    ++g_padSeq;
#endif
    memcpy(&g_pad, &p, sizeof(g_pad));
#ifdef _XBOX
    InterlockedIncrement(&g_padSeq);
#else
    ++g_padSeq;
#endif
}

static void ReadPadSnapshot(HidPadState& out) {
#ifdef _XBOX
    for (int i = 0; i < 8; ++i) {
        const long s1 = InterlockedCompareExchange(&g_padSeq, 0, 0);
        if ((s1 & 1) != 0) continue;
        memcpy(&out, &g_pad, sizeof(out));
        const long s2 = InterlockedCompareExchange(&g_padSeq, 0, 0);
        if (s1 == s2) return;
    }
#endif
    memcpy(&out, &g_pad, sizeof(out));
}

static u32 NowMs() {
#ifdef _XBOX
    return AnyLink_NowMs();
#else
    static u32 t = 0;
    t += 16;
    return t;
#endif
}

static void ResetMotionStateLocked() {
    g_mouseAccumX = 0;
    g_mouseAccumY = 0;
    g_wheelAccum = 0;
    g_velX = 0.0f;
    g_velY = 0.0f;
}

static void PublishZeroPadLocked() {
    HidPadState zeroPad;
    memset(&zeroPad, 0, sizeof(zeroPad));
    zeroPad.battery = 0xFFu;
    PublishPad(zeroPad);
}

// ---------------------------------------------------------------------------
// Archivos de texto: NT primero en consola, fallback fopen. En host solo fopen.
// ---------------------------------------------------------------------------
#ifdef _XBOX
typedef struct _KBM_ANSI_STRING {
    USHORT Length;
    USHORT MaximumLength;
    PCHAR  Buffer;
} KBM_ANSI_STRING, *PKBM_ANSI_STRING;

typedef struct _KBM_OBJECT_ATTRIBUTES {
    HANDLE RootDirectory;
    PKBM_ANSI_STRING ObjectName;
    ULONG Attributes;
} KBM_OBJECT_ATTRIBUTES, *PKBM_OBJECT_ATTRIBUTES;

typedef struct _KBM_IO_STATUS_BLOCK {
    union { LONG Status; PVOID Pointer; };
    ULONG_PTR Information;
} KBM_IO_STATUS_BLOCK, *PKBM_IO_STATUS_BLOCK;

extern "C" {
    LONG __stdcall NtCreateFile(PHANDLE, ACCESS_MASK, PKBM_OBJECT_ATTRIBUTES,
                                PKBM_IO_STATUS_BLOCK, PLARGE_INTEGER, ULONG,
                                ULONG, ULONG, ULONG);
    LONG __stdcall NtReadFile(HANDLE, HANDLE, PVOID, PVOID, PKBM_IO_STATUS_BLOCK,
                              PVOID, ULONG, PLARGE_INTEGER);
    LONG __stdcall NtWriteFile(HANDLE, HANDLE, PVOID, PVOID, PKBM_IO_STATUS_BLOCK,
                               PVOID, ULONG, PLARGE_INTEGER);
    LONG __stdcall NtClose(HANDLE);
}

static bool MapKbmPathToNt(const char* raw, char* out, size_t outSize) {
    if (!raw || !raw[0] || !out || outSize < 8u) return false;
    if (strncmp(raw, "\\Device\\", 8) == 0 || strncmp(raw, "\\\\Device\\", 9) == 0) {
        const char* p = raw + ((raw[0] == '\\' && raw[1] == '\\') ? 1 : 0);
        _snprintf(out, outSize, "%s", p);
        out[outSize - 1u] = '\0';
        return true;
    }
    static const struct { const char* prefix; const char* dev; } kMap[] = {
        { "Hdd1:", "\\Device\\Harddisk0\\Partition1" },
        { "Hdd:",  "\\Device\\Harddisk0\\Partition1" },
        { "Usb0:", "\\Device\\Mass0" },
        { "Usb1:", "\\Device\\Mass1" },
        { "Usb2:", "\\Device\\Mass2" },
        { "Usb3:", "\\Device\\Mass3" },
        { "IntMu:", "\\Device\\BuiltInMuMmcStorage" }
    };
    for (unsigned i = 0; i < sizeof(kMap) / sizeof(kMap[0]); ++i) {
        const size_t plen = strlen(kMap[i].prefix);
        if (strncmp(raw, kMap[i].prefix, plen) == 0) {
            const char* rest = raw + plen;
            while (*rest == '\\') ++rest;
            _snprintf(out, outSize, "%s\\%s", kMap[i].dev, rest);
            out[outSize - 1u] = '\0';
            return true;
        }
    }
    return false;
}

static void KbmEnsureNtDir(const char* dir) {
    if (!dir || !dir[0]) return;
    __try {
        char buf[260];
        _snprintf(buf, sizeof(buf) - 1u, "%s", dir);
        buf[sizeof(buf) - 1u] = '\0';
        KBM_ANSI_STRING nm = { (USHORT)strlen(buf), (USHORT)(strlen(buf) + 1u), buf };
        KBM_OBJECT_ATTRIBUTES oa = { NULL, &nm, 0x40u };
        KBM_IO_STATUS_BLOCK ios;
        memset(&ios, 0, sizeof(ios));
        HANDLE h = NULL;
        LONG st = NtCreateFile(&h, 0x00100001u, &oa, &ios, NULL,
                               FILE_ATTRIBUTE_DIRECTORY, 3u, 3u, 0x21u);
        if (st == 0 && h != NULL) NtClose(h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

static int BuildKbmDirs(const char* appsDir, char dirs[][260], int maxDirs) {
    int n = 0;
    char mapped[260];
    if (appsDir && appsDir[0] && MapKbmPathToNt(appsDir, mapped, sizeof(mapped)) && n < maxDirs) {
        _snprintf(dirs[n], 260, "%s", mapped);
        dirs[n][259] = '\0';
        ++n;
    }
    static const char* const roots[] = {
        "\\Device\\Harddisk0\\Partition1\\Apps\\AnyLink 360",
        "\\Device\\Mass0\\Apps\\AnyLink 360",
        "\\Device\\Mass1\\Apps\\AnyLink 360",
        "\\Device\\Mass2\\Apps\\AnyLink 360",
        "\\Device\\Mass3\\Apps\\AnyLink 360",
        "\\Device\\BuiltInMuSfc\\Apps\\AnyLink 360",
        "\\Device\\BuiltInMuMmcStorage\\Apps\\AnyLink 360"
    };
    for (unsigned i = 0; i < sizeof(roots) / sizeof(roots[0]) && n < maxDirs; ++i) {
        bool dup = false;
        for (int j = 0; j < n; ++j) {
            if (strcmp(dirs[j], roots[i]) == 0) { dup = true; break; }
        }
        if (!dup) {
            _snprintf(dirs[n], 260, "%s", roots[i]);
            dirs[n][259] = '\0';
            ++n;
        }
    }
    return n;
}

static bool KbmReadTextNt(const char* appsDir, const char* fileName, char* buf, size_t cap, size_t& outLen) {
    if (!fileName || !buf || cap < 2u) return false;
    char dirs[8][260];
    const int n = BuildKbmDirs(appsDir, dirs, 8);
    for (int i = 0; i < n; ++i) {
        char path[320];
        _snprintf(path, sizeof(path) - 1u, "%s\\%s", dirs[i], fileName);
        path[sizeof(path) - 1u] = '\0';
        __try {
            KBM_ANSI_STRING nm = { (USHORT)strlen(path), (USHORT)(strlen(path) + 1u), path };
            KBM_OBJECT_ATTRIBUTES oa = { NULL, &nm, 0x40u };
            KBM_IO_STATUS_BLOCK ios;
            memset(&ios, 0, sizeof(ios));
            HANDLE h = NULL;
            LONG st = NtCreateFile(&h, 0x00100001u, &oa, &ios, NULL,
                                   FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   1u, 0x20u);
            if (st == 0 && h != NULL) {
                LARGE_INTEGER off;
                off.QuadPart = 0;
                ULONG total = 0;
                while (total + 1u < static_cast<ULONG>(cap)) {
                    memset(&ios, 0, sizeof(ios));
                    ULONG want = static_cast<ULONG>(cap - 1u) - total;
                    LONG rst = NtReadFile(h, NULL, NULL, NULL, &ios, buf + total, want, &off);
                    if (rst != 0 || ios.Information == 0) break;
                    total += static_cast<ULONG>(ios.Information);
                    if (ios.Information < want) break;
                }
                NtClose(h);
                buf[total] = '\0';
                outLen = total;
                return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}

static bool KbmWriteTextNt(const char* appsDir, const char* fileName, const char* data, size_t len) {
    if (!fileName || !data || len == 0u) return false;
    char dirs[8][260];
    const int n = BuildKbmDirs(appsDir, dirs, 8);
    for (int i = 0; i < n; ++i) {
        KbmEnsureNtDir(dirs[i]);
        char path[320];
        _snprintf(path, sizeof(path) - 1u, "%s\\%s", dirs[i], fileName);
        path[sizeof(path) - 1u] = '\0';
        __try {
            KBM_ANSI_STRING nm = { (USHORT)strlen(path), (USHORT)(strlen(path) + 1u), path };
            KBM_OBJECT_ATTRIBUTES oa = { NULL, &nm, 0x40u };
            KBM_IO_STATUS_BLOCK ios;
            memset(&ios, 0, sizeof(ios));
            HANDLE h = NULL;
            LONG st = NtCreateFile(&h, 0x00100002u, &oa, &ios, NULL,
                                   FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   5u, 0x20u);
            if (st == 0 && h != NULL) {
                LARGE_INTEGER off;
                off.QuadPart = 0;
                memset(&ios, 0, sizeof(ios));
                LONG wst = NtWriteFile(h, NULL, NULL, NULL, &ios,
                                       const_cast<char*>(data), static_cast<ULONG>(len), &off);
                NtClose(h);
                if (wst == 0) return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return false;
}
#endif

static bool KbmReadText(const char* appsDir, const char* fileName, char* buf, size_t cap, size_t& outLen) {
    outLen = 0;
    if (!buf || cap < 2u) return false;
    buf[0] = '\0';
#ifdef _XBOX
    if (KbmReadTextNt(appsDir, fileName, buf, cap, outLen)) return outLen > 0u;
#endif
    if (!appsDir || !appsDir[0]) return false;
    char path[320];
    _snprintf(path, sizeof(path) - 1u, "%s\\%s", appsDir, fileName);
    path[sizeof(path) - 1u] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    outLen = fread(buf, 1u, cap - 1u, f);
    fclose(f);
    buf[outLen] = '\0';
    return outLen > 0u;
}

static bool KbmWriteText(const char* appsDir, const char* fileName, const char* data, size_t len) {
    if (!appsDir || !appsDir[0] || !data) return false;
#ifdef _XBOX
    if (KbmWriteTextNt(appsDir, fileName, data, len)) return true;
#endif
    char path[320];
    _snprintf(path, sizeof(path) - 1u, "%s\\%s", appsDir, fileName);
    path[sizeof(path) - 1u] = '\0';
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    const bool ok = (fwrite(data, 1u, len, f) == len);
    fclose(f);
    return ok;
}

// ---------------------------------------------------------------------------
// Nombres de acciones / teclas y presets.
// ---------------------------------------------------------------------------
static const char* const kKeyNames[KBM_ACTION_COUNT] = {
    "a", "b", "x", "y", "lb", "rb", "lt", "rt",
    "back", "start", "l3", "r3", "up", "down", "left", "right", "guide"
};
static const char* const kMouseNames[KBM_MOUSE_ACTION_COUNT] = {
    "a", "b", "x", "y", "lb", "rb", "lt", "rt", "back", "start", "l3", "r3"
};

const char* Kbm_PresetName(u8 preset) {
    switch (preset) {
        case KBM_PRESET_XENIA:   return "Xenia Default";
        case KBM_PRESET_SHOOTER: return "Shooter";
        case KBM_PRESET_CLASSIC: return "Classic";
        default:                 return "Custom";
    }
}

const char* Kbm_KeyName(u16 usage) {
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
        case 0x2C: return "SPACE";
        case 0x4A: return "HOME";
        case 0x4F: return "RIGHT";
        case 0x50: return "LEFT";
        case 0x51: return "DOWN";
        case 0x52: return "UP";
        default: break;
    }
    static char buf[14];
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
        _snprintf(buf, sizeof(buf) - 1u, "F%u", static_cast<unsigned>(usage - 0x3Au + 1u));
        buf[sizeof(buf) - 1u] = '\0';
        return buf;
    }
    _snprintf(buf, sizeof(buf) - 1u, "K%02X", static_cast<unsigned>(usage));
    buf[sizeof(buf) - 1u] = '\0';
    return buf;
}

static u16 ActionMask(u8 action) {
    switch (action) {
        case KBM_A:         return 0x1000u;
        case KBM_B:         return 0x2000u;
        case KBM_X:         return 0x4000u;
        case KBM_Y:         return 0x8000u;
        case KBM_LB:        return 0x0100u;
        case KBM_RB:        return 0x0200u;
        case KBM_BACK:      return 0x0020u;
        case KBM_START:     return 0x0010u;
        case KBM_L3:        return 0x0040u;
        case KBM_R3:        return 0x0080u;
        case KBM_DPAD_UP:   return 0x0001u;
        case KBM_DPAD_DOWN: return 0x0002u;
        case KBM_DPAD_LEFT: return 0x0004u;
        case KBM_DPAD_RIGHT:return 0x0008u;
        case KBM_GUIDE:     return 0x0400u;
        default:            return 0u;
    }
}

static void ResetMapping(KbmConfig& cfg) {
    memset(cfg.keyMap, 0, sizeof(cfg.keyMap));
    memset(cfg.keyAltMap, 0, sizeof(cfg.keyAltMap));
    memset(cfg.mouseMap, 0, sizeof(cfg.mouseMap));
    cfg.mouseSensitivity = 50;
    cfg.mouseSensitivityY = 50;
    cfg.deadzone = 8;
    cfg.smoothing = 35;
    cfg.invertY = 0;
    cfg.invertX = 0;
    cfg.mouseToStick = 1;
    cfg.basePreset = KBM_PRESET_XENIA;
    // Los ajustes del direct aim sobreviven a un preset; 0 = sin inicializar.
    if (cfg.mhSensitivity == 0u) cfg.mhSensitivity = 100u;
}

void Kbm_ApplyPreset(KbmConfig& cfg, u8 preset) {
    const u8 keepEnabled = cfg.enabled;
    ResetMapping(cfg);
    cfg.enabled = keepEnabled;
    if (preset >= KBM_PRESET_COUNT) preset = KBM_PRESET_XENIA;
    cfg.basePreset = preset;

    // Base comun: flechas / 1-4 = D-Pad, Tab = Back, Enter/Esc = Start,
    // Home = Guia, Shift = L3, V/R3, clic izquierdo = RT, derecho = LT.
    cfg.keyMap[KBM_DPAD_UP]    = 0x52u; // Up
    cfg.keyMap[KBM_DPAD_DOWN]  = 0x51u; // Down
    cfg.keyMap[KBM_DPAD_LEFT]  = 0x50u; // Left
    cfg.keyMap[KBM_DPAD_RIGHT] = 0x4Fu; // Right
    cfg.keyAltMap[KBM_DPAD_LEFT]  = 0x1Eu; // 1
    cfg.keyAltMap[KBM_DPAD_DOWN]  = 0x1Fu; // 2
    cfg.keyAltMap[KBM_DPAD_RIGHT] = 0x20u; // 3
    cfg.keyAltMap[KBM_DPAD_UP]    = 0x21u; // 4
    cfg.keyMap[KBM_BACK]       = 0x2Bu; // Tab
    cfg.keyMap[KBM_START]      = 0x28u; // Enter
    cfg.keyAltMap[KBM_START]   = 0x29u; // Esc
    cfg.keyMap[KBM_GUIDE]      = 0x4Au; // Home
    cfg.keyMap[KBM_L3]         = 0xE1u; // Left Shift
    cfg.keyMap[KBM_R3]         = 0x19u; // V
    cfg.mouseMap[KBM_M_LT]     = 2;     // Right click
    cfg.mouseMap[KBM_M_RT]     = 1;     // Left click
    cfg.mouseMap[KBM_M_L3]     = 0;
    cfg.mouseMap[KBM_M_R3]     = 3;     // Middle click

    // Botones comunes.
    cfg.keyMap[KBM_A]    = 0x2Cu; // Space
    cfg.keyMap[KBM_B]    = 0xE0u; // Left Ctrl
    cfg.keyAltMap[KBM_B] = 0x06u; // C
    cfg.keyMap[KBM_X]    = 0x15u; // R
    cfg.keyMap[KBM_Y]    = 0x09u; // F
    cfg.keyMap[KBM_LB]   = 0x14u; // Q
    cfg.keyMap[KBM_RB]   = 0x08u; // E

    if (preset == KBM_PRESET_XENIA) {
        cfg.mouseSensitivity = 50;
        cfg.mouseSensitivityY = 50;
        cfg.deadzone = 8;
        cfg.smoothing = 35;
        cfg.invertY = 0;
    } else if (preset == KBM_PRESET_SHOOTER) {
        cfg.mouseSensitivity = 62;
        cfg.mouseSensitivityY = 48;
        cfg.deadzone = 6;
        cfg.smoothing = 18;
        cfg.invertY = 0;
    } else {
        cfg.mouseSensitivity = 42;
        cfg.mouseSensitivityY = 42;
        cfg.deadzone = 10;
        cfg.smoothing = 50;
        cfg.invertY = 0;
    }
}

void Kbm_ResetDefaults(KbmConfig& cfg) {
    memset(&cfg, 0, sizeof(cfg));
    cfg.enabled = 0;
    Kbm_ApplyPreset(cfg, KBM_PRESET_XENIA);
    cfg.enabled = 0;
}

// ---------------------------------------------------------------------------
// Parseo/escritura de configuracion y perfiles.
// ---------------------------------------------------------------------------
static int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool ParseTitleSection(const char* line, unsigned int& outId) {
    const char* p = line;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p != '[') return false;
    ++p;
    while (*p == ' ' || *p == '\t') ++p;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    unsigned int v = 0;
    int digits = 0;
    while (*p && *p != ']' && HexVal(*p) >= 0) {
        v = (v << 4) | static_cast<unsigned>(HexVal(*p));
        ++p; ++digits;
    }
    if (digits == 0) return false;
    outId = v;
    return true;
}

static void CopyNameSanitized(char* dst, size_t cap, const char* src) {
    if (!dst || cap == 0u) return;
    size_t n = 0;
    if (src) {
        while (*src && n + 1u < cap) {
            char c = *src++;
            if (c == '\r' || c == '\n' || c == '|' || c == '[' || c == ']') c = ' ';
            dst[n++] = c;
        }
    }
    while (n > 0u && dst[n - 1u] == ' ') --n;
    dst[n] = '\0';
}

static void ApplyConfigLine(KbmConfig& cfg, const char* line) {
    int val = 0;
    if (sscanf(line, "enabled=%d", &val) == 1) { cfg.enabled = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "mouse_sensitivity_x=%d", &val) == 1) {
        cfg.mouseSensitivity = (u8)((val < 1) ? 1 : ((val > 100) ? 100 : val));
        return;
    }
    if (sscanf(line, "mouse_sensitivity_y=%d", &val) == 1) {
        cfg.mouseSensitivityY = (u8)((val < 1) ? 1 : ((val > 100) ? 100 : val));
        return;
    }
    if (sscanf(line, "mouse_sensitivity=%d", &val) == 1) {
        cfg.mouseSensitivity = (u8)((val < 1) ? 1 : ((val > 100) ? 100 : val));
        cfg.mouseSensitivityY = cfg.mouseSensitivity;
        return;
    }
    if (sscanf(line, "deadzone=%d", &val) == 1) {
        cfg.deadzone = (u8)((val < 0) ? 0 : ((val > 40) ? 40 : val));
        return;
    }
    if (sscanf(line, "smoothing=%d", &val) == 1) {
        cfg.smoothing = (u8)((val < 0) ? 0 : ((val > 100) ? 100 : val));
        return;
    }
    if (sscanf(line, "invert_y=%d", &val) == 1) { cfg.invertY = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "invert_x=%d", &val) == 1) { cfg.invertX = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "mouse_to_stick=%d", &val) == 1) { cfg.mouseToStick = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "mousehook=%d", &val) == 1) { cfg.mousehook = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "mh_sensitivity=%d", &val) == 1) {
        cfg.mhSensitivity = (u16)((val < 1) ? 1 : ((val > 400) ? 400 : val));
        return;
    }
    if (sscanf(line, "mh_invert_x=%d", &val) == 1) { cfg.mhInvertX = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "mh_invert_y=%d", &val) == 1) { cfg.mhInvertY = (val != 0) ? 1u : 0u; return; }
    if (sscanf(line, "preset=%d", &val) == 1) {
        cfg.basePreset = (u8)((val < 0 || val >= KBM_PRESET_COUNT) ? KBM_PRESET_CUSTOM : val);
        return;
    }
    for (int i = 0; i < KBM_ACTION_COUNT; ++i) {
        char prefix[32];
        _snprintf(prefix, sizeof(prefix) - 1u, "key_%s=", kKeyNames[i]);
        prefix[sizeof(prefix) - 1u] = '\0';
        size_t plen = strlen(prefix);
        if (strncmp(line, prefix, plen) == 0 && sscanf(line + plen, "%d", &val) == 1) {
            cfg.keyMap[i] = (u16)((val < 0) ? 0 : ((val > 0xFF) ? 0xFF : val));
            return;
        }
        _snprintf(prefix, sizeof(prefix) - 1u, "key2_%s=", kKeyNames[i]);
        prefix[sizeof(prefix) - 1u] = '\0';
        plen = strlen(prefix);
        if (strncmp(line, prefix, plen) == 0 && sscanf(line + plen, "%d", &val) == 1) {
            cfg.keyAltMap[i] = (u16)((val < 0) ? 0 : ((val > 0xFF) ? 0xFF : val));
            return;
        }
    }
    for (int i = 0; i < KBM_MOUSE_ACTION_COUNT; ++i) {
        char prefix[32];
        _snprintf(prefix, sizeof(prefix) - 1u, "mouse_%s=", kMouseNames[i]);
        prefix[sizeof(prefix) - 1u] = '\0';
        const size_t plen = strlen(prefix);
        if (strncmp(line, prefix, plen) == 0 && sscanf(line + plen, "%d", &val) == 1) {
            cfg.mouseMap[i] = (u8)((val < 0) ? 0 : ((val > 5) ? 5 : val));
            return;
        }
    }
}

static int AppendConfigText(char* out, size_t cap, size_t pos, const KbmConfig& cfg, bool withEnabled) {
    char line[96];
    if (withEnabled) {
        _snprintf(line, sizeof(line), "enabled=%d\n", cfg.enabled ? 1 : 0);
        size_t n = strlen(line); if (pos + n < cap) { memcpy(out + pos, line, n); pos += n; }
    }
#define KBM_APPEND(fmt, val) do { \
        _snprintf(line, sizeof(line), fmt, static_cast<unsigned>(val)); \
        size_t n_ = strlen(line); \
        if (pos + n_ < cap) { memcpy(out + pos, line, n_); pos += n_; } \
    } while (0)
    KBM_APPEND("mouse_sensitivity_x=%u\n", cfg.mouseSensitivity);
    KBM_APPEND("mouse_sensitivity_y=%u\n", cfg.mouseSensitivityY);
    KBM_APPEND("deadzone=%u\n", cfg.deadzone);
    KBM_APPEND("smoothing=%u\n", cfg.smoothing);
    KBM_APPEND("invert_y=%u\n", cfg.invertY);
    KBM_APPEND("invert_x=%u\n", cfg.invertX);
    KBM_APPEND("mouse_to_stick=%u\n", cfg.mouseToStick);
    KBM_APPEND("mousehook=%u\n", cfg.mousehook);
    KBM_APPEND("mh_sensitivity=%u\n", cfg.mhSensitivity);
    KBM_APPEND("mh_invert_x=%u\n", cfg.mhInvertX);
    KBM_APPEND("mh_invert_y=%u\n", cfg.mhInvertY);
    KBM_APPEND("preset=%u\n", cfg.basePreset);
    for (int i = 0; i < KBM_ACTION_COUNT; ++i) {
        _snprintf(line, sizeof(line), "key_%s=%u\n", kKeyNames[i], (unsigned)cfg.keyMap[i]);
        size_t n = strlen(line); if (pos + n < cap) { memcpy(out + pos, line, n); pos += n; }
        if (cfg.keyAltMap[i] != 0u) {
            _snprintf(line, sizeof(line), "key2_%s=%u\n", kKeyNames[i], (unsigned)cfg.keyAltMap[i]);
            n = strlen(line); if (pos + n < cap) { memcpy(out + pos, line, n); pos += n; }
        }
    }
    for (int i = 0; i < KBM_MOUSE_ACTION_COUNT; ++i) {
        _snprintf(line, sizeof(line), "mouse_%s=%u\n", kMouseNames[i], (unsigned)cfg.mouseMap[i]);
        size_t n = strlen(line); if (pos + n < cap) { memcpy(out + pos, line, n); pos += n; }
    }
#undef KBM_APPEND
    return static_cast<int>(pos);
}

// Un archivo anterior a mh_invert_y conserva lo que hacia: seguir a invert_y.
static const u8 kMhInvertYMissing = 0xFFu;
static void ResolveMhInvertY(KbmConfig& cfg) {
    if (cfg.mhInvertY == kMhInvertYMissing) cfg.mhInvertY = cfg.invertY;
}

static void ParseIniText(const char* text, KbmConfig& cfg) {
    if (!text) return;
    Kbm_ResetDefaults(cfg);
    cfg.mhInvertY = kMhInvertYMissing;
    const char* p = text;
    while (*p) {
        const char* eol = strchr(p, '\n');
        const size_t len = eol ? static_cast<size_t>(eol - p) : strlen(p);
        char line[192];
        size_t n = (len < sizeof(line) - 1u) ? len : sizeof(line) - 1u;
        memcpy(line, p, n); line[n] = '\0';
        while (n > 0u && (line[n - 1u] == '\r' || line[n - 1u] == ' ' || line[n - 1u] == '\t')) line[--n] = '\0';
        if (line[0] != '#' && line[0] != ';' && line[0] != '[' && line[0] != '\0') {
            ApplyConfigLine(cfg, line);
        }
        if (!eol) break;
        p = eol + 1;
    }
    ResolveMhInvertY(cfg);
}

static void ParseProfilesText(const char* text) {
    g_profileCount = 0;
    if (!text) return;
    const char* p = text;
    int current = -1;
    while (*p) {
        const char* eol = strchr(p, '\n');
        const size_t len = eol ? static_cast<size_t>(eol - p) : strlen(p);
        char line[192];
        size_t n = (len < sizeof(line) - 1u) ? len : sizeof(line) - 1u;
        memcpy(line, p, n); line[n] = '\0';
        while (n > 0u && (line[n - 1u] == '\r' || line[n - 1u] == ' ' || line[n - 1u] == '\t')) line[--n] = '\0';
        if (line[0] == '[') {
            current = -1;
            unsigned int id = 0;
            if (ParseTitleSection(line, id) && id != 0u) {
                int existing = -1;
                for (int i = 0; i < g_profileCount; ++i) {
                    if (g_profiles[i].titleId == id) { existing = i; break; }
                }
                if (existing >= 0) current = existing;
                else if (g_profileCount < KBM_MAX_PROFILES) {
                    current = g_profileCount++;
                    memset(&g_profiles[current], 0, sizeof(g_profiles[current]));
                    g_profiles[current].titleId = id;
                    Kbm_ApplyPreset(g_profiles[current].cfg, KBM_PRESET_XENIA);
                    g_profiles[current].cfg.enabled = 0;
                    g_profiles[current].cfg.mhInvertY = kMhInvertYMissing;
                    _snprintf(g_profiles[current].name, sizeof(g_profiles[current].name) - 1u, "Title %08X", id);
                }
            }
        } else if (current >= 0 && line[0] && line[0] != '#' && line[0] != ';') {
            if (strncmp(line, "name=", 5) == 0) {
                CopyNameSanitized(g_profiles[current].name, sizeof(g_profiles[current].name), line + 5);
            } else {
                ApplyConfigLine(g_profiles[current].cfg, line);
            }
        }
        if (!eol) break;
        p = eol + 1;
    }
    for (int i = 0; i < g_profileCount; ++i) ResolveMhInvertY(g_profiles[i].cfg);
}

static void SaveProfilesFromSnapshot(const KbmStoredProfile* arr, int count) {
    char* out = KbmTextBuf();
    if (!out) return;
    const size_t cap = static_cast<size_t>(kKbmTextCap);
    size_t pos = 0;
    const char* hdr = "# AnyLink 360 - perfiles KBM por TitleID\n";
    size_t n = strlen(hdr);
    if (n < cap) { memcpy(out, hdr, n); pos = n; }
    for (int i = 0; i < count && pos + 2 < cap; ++i) {
        char section[80];
        _snprintf(section, sizeof(section), "\n[0x%08X]\nname=%s\n", arr[i].titleId, arr[i].name);
        n = strlen(section);
        if (pos + n >= cap) break;
        memcpy(out + pos, section, n); pos += n;
        const int newPos = AppendConfigText(out, cap - 2u, pos, arr[i].cfg, false);
        if (newPos > static_cast<int>(pos)) pos = static_cast<size_t>(newPos);
    }
    if (pos < cap) { out[pos++] = '\n'; out[pos] = '\0'; }
    if (g_appsDir[0]) KbmWriteText(g_appsDir, "kbm_profiles.ini", out, pos);
}

static void SaveDefaultSnapshot(const KbmConfig& cfg) {
    char* text = KbmTextBuf();
    if (!g_appsDir[0] || !text) return;
    const int len = AppendConfigText(text, static_cast<size_t>(kKbmTextCap), 0, cfg, true);
    KbmWriteText(g_appsDir, "kbm.ini", text, static_cast<size_t>(len));
}

static void SaveProfilesLockedCopy() {
    KbmStoredProfile copy[KBM_MAX_PROFILES];
    int count;
    KbmLock();
    count = g_profileCount;
    memcpy(copy, g_profiles, sizeof(copy));
    KbmUnlock();
    SaveProfilesFromSnapshot(copy, count);
}

// ---------------------------------------------------------------------------
// API publica
// ---------------------------------------------------------------------------
bool Kbm_Load(const char* appsDir, KbmConfig& cfg) {
    Kbm_ResetDefaults(cfg);
    if (!appsDir || !appsDir[0]) return false;
    size_t len = 0;
    char* text = KbmTextBuf();
    if (!text || !KbmReadText(appsDir, "kbm.ini", text, static_cast<size_t>(kKbmTextCap), len)) return false;
    ParseIniText(text, cfg);
    return true;
}

bool Kbm_Save(const char* appsDir, const KbmConfig& cfg) {
    char* text = KbmTextBuf();
    if (!appsDir || !appsDir[0] || !text) return false;
    const int len = AppendConfigText(text, static_cast<size_t>(kKbmTextCap), 0, cfg, true);
    return KbmWriteText(appsDir, "kbm.ini", text, static_cast<size_t>(len));
}

static int FindProfileIndex(unsigned int titleId) {
    for (int i = 0; i < g_profileCount; ++i) {
        if (g_profiles[i].titleId == titleId) return i;
    }
    return -1;
}

static void PersistActiveState() {
    KbmConfig defSnap;
    KbmStoredProfile copy[KBM_MAX_PROFILES];
    int count = 0;
    bool saveDefault = false;
    KbmLock();
    int idx = (g_activeTitleId != 0u) ? FindProfileIndex(g_activeTitleId) : -1;
    if (idx >= 0) {
        g_profiles[idx].cfg = g_cfg;
        g_profiles[idx].cfg.enabled = 0;
        count = g_profileCount;
        memcpy(copy, g_profiles, sizeof(copy));
    } else {
        g_defaultCfg = g_cfg;
        defSnap = g_defaultCfg;
        saveDefault = true;
    }
    KbmUnlock();
    if (saveDefault) SaveDefaultSnapshot(defSnap);
    else SaveProfilesFromSnapshot(copy, count);
}

static void PersistProfilesOnly() {
    SaveProfilesLockedCopy();
}

bool Kbm_Init(const char* appsDir) {
    if (appsDir && appsDir[0]) {
        _snprintf(g_appsDir, sizeof(g_appsDir) - 1u, "%s", appsDir);
        g_appsDir[sizeof(g_appsDir) - 1u] = '\0';
    }
    KbmConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    const bool loaded = Kbm_Load(g_appsDir, cfg);
    if (!loaded) {
        Kbm_ResetDefaults(cfg);
        Kbm_Save(g_appsDir, cfg);
    }
    size_t plen = 0;
    bool haveProfiles = false;
    char* text = KbmTextBuf();
    if (g_appsDir[0] && text) {
        haveProfiles = KbmReadText(g_appsDir, "kbm_profiles.ini", text, static_cast<size_t>(kKbmTextCap), plen);
    }
    KbmStoredProfile parsed[KBM_MAX_PROFILES];
    int parsedCount = 0;
    memset(parsed, 0, sizeof(parsed));
    if (haveProfiles) {
        KbmLock();
        g_profileCount = 0;
        memset(g_profiles, 0, sizeof(g_profiles));
        ParseProfilesText(text);
        parsedCount = g_profileCount;
        memcpy(parsed, g_profiles, sizeof(parsed));
        KbmUnlock();
    }
    KbmLock();
    g_defaultCfg = cfg;
    g_cfg = cfg;
    g_activeTitleId = 0;
    g_profileCount = parsedCount;
    memcpy(g_profiles, parsed, sizeof(g_profiles));
    memset(&g_kb, 0, sizeof(g_kb));
    memset(&g_ms, 0, sizeof(g_ms));
    PublishZeroPadLocked();
    ResetMotionStateLocked();
    g_prevKeyCount = 0;
    g_prevModifiers = 0;
    g_prevMouseButtons = 0;
    g_lastKey = g_lastMouseButton = 0;
    g_lastKeySeq = g_lastMouseSeq = 0;
    g_active = 0;
    g_activeMs = 0;
    g_seenDevice = 0;
    g_initialized = 1;
    ++g_generation;
    KbmUnlock();
    return true;
}

void Kbm_SetConfig(const KbmConfig& cfg) {
    KbmConfig clean = cfg;
    if (clean.mouseSensitivity < 1) clean.mouseSensitivity = 1;
    if (clean.mouseSensitivity > 100) clean.mouseSensitivity = 100;
    if (clean.mouseSensitivityY < 1) clean.mouseSensitivityY = 1;
    if (clean.mouseSensitivityY > 100) clean.mouseSensitivityY = 100;
    if (clean.deadzone > 40) clean.deadzone = 40;
    if (clean.smoothing > 100) clean.smoothing = 100;
    clean.invertX = clean.invertX ? 1u : 0u;
    clean.mouseToStick = clean.mouseToStick ? 1u : 0u;
    clean.mousehook = clean.mousehook ? 1u : 0u;
    if (clean.mhSensitivity == 0u) clean.mhSensitivity = 100u;
    if (clean.mhSensitivity > 400u) clean.mhSensitivity = 400u;
    clean.mhInvertX = clean.mhInvertX ? 1u : 0u;
    clean.mhInvertY = clean.mhInvertY ? 1u : 0u;
    if (clean.basePreset >= KBM_PRESET_COUNT) clean.basePreset = KBM_PRESET_CUSTOM;
    KbmLock();
    clean.enabled = g_cfg.enabled;
    g_cfg = clean;
    ResetMotionStateLocked();
    PublishZeroPadLocked();
    ++g_generation;
    KbmUnlock();
    PersistActiveState();
}

void Kbm_GetConfig(KbmConfig& cfg) {
    KbmLock();
    cfg = g_cfg;
    KbmUnlock();
}

static KbmConfig EffectiveLocked() {
    KbmConfig c = g_cfg;
    if (g_over) {
        u8* const out = reinterpret_cast<u8*>(&c);
        const u8* const v = reinterpret_cast<const u8*>(&g_over->cfg);
        const u8* const m = reinterpret_cast<const u8*>(&g_over->mask);
        for (size_t i = 0u; i < sizeof(c); ++i) out[i] = static_cast<u8>((out[i] & ~m[i]) | (v[i] & m[i]));
    }
    return c;
}

void Kbm_GetEffectiveConfig(KbmConfig& cfg) {
    KbmLock();
    cfg = EffectiveLocked();
    KbmUnlock();
}

void Kbm_SetTitleOverlay(const TitleProfile* p) {
    KbmOverlay* next = NULL;
    if (p && p->hasKbm) next = static_cast<KbmOverlay*>(SysMem_Alloc(sizeof(KbmOverlay)));
    if (next) {
        next->cfg = p->kbm;
        next->mask = p->kbmMask;
        next->curve = p->mouseCurve;
    }
    KbmLock();
    KbmOverlay* const old = g_over;
    g_over = next;
    ResetMotionStateLocked();
    KbmUnlock();
    SysMem_Free(old);
}

void Kbm_SetCloudMode(bool active) {
    KbmLock();
    g_cloudMode = active;
    KbmUnlock();
}

void Kbm_SetCloudSession(bool active) {
    KbmLock();
    g_cloudSession = active;
    KbmUnlock();
}

void Kbm_SetEnabled(bool enabled) {
    KbmConfig snap;
    KbmLock();
    g_cfg.enabled = enabled ? 1u : 0u;
    g_defaultCfg.enabled = g_cfg.enabled;
    if (!enabled) {
        g_seenDevice = 0;
        g_active = 0;
        ResetMotionStateLocked();
        PublishZeroPadLocked();
    }
    ++g_generation;
    snap = g_defaultCfg;
    KbmUnlock();
    SaveDefaultSnapshot(snap);
}

bool Kbm_IsEnabled() {
    return (g_cfg.enabled != 0);
}

void Kbm_SetKey(u8 action, u16 keyUsage) {
    if (action >= KBM_ACTION_COUNT) return;
    KbmLock();
    g_cfg.keyMap[action] = (keyUsage > 0xFFu) ? 0xFFu : keyUsage;
    g_cfg.basePreset = KBM_PRESET_CUSTOM;
    ++g_generation;
    KbmUnlock();
    PersistActiveState();
}

void Kbm_SetMouse(u8 action, u8 button) {
    if (action >= KBM_MOUSE_ACTION_COUNT) return;
    KbmLock();
    g_cfg.mouseMap[action] = (button > 5u) ? 5u : button;
    g_cfg.basePreset = KBM_PRESET_CUSTOM;
    ++g_generation;
    KbmUnlock();
    PersistActiveState();
}

void Kbm_SetSensitivityY(u8 value) {
    if (value < 1) value = 1;
    if (value > 100) value = 100;
    KbmLock();
    g_cfg.mouseSensitivityY = value;
    ++g_generation;
    KbmUnlock();
    PersistActiveState();
}

void Kbm_SetSmoothing(u8 value) {
    if (value > 100) value = 100;
    KbmLock();
    g_cfg.smoothing = value;
    ++g_generation;
    KbmUnlock();
    PersistActiveState();
}

void Kbm_SetPreset(u8 preset) {
    KbmConfig cfg;
    KbmLock();
    cfg = g_cfg;
    KbmUnlock();
    if (preset >= KBM_PRESET_COUNT) preset = KBM_PRESET_XENIA;
    Kbm_ApplyPreset(cfg, preset);
    cfg.enabled = Kbm_IsEnabled() ? 1u : 0u;
    Kbm_SetConfig(cfg);
}

void Kbm_Reset() {
    KbmConfig cfg;
    Kbm_ResetDefaults(cfg);
    KbmLock();
    const u8 keepEnabled = g_cfg.enabled;
    cfg.enabled = keepEnabled;
    g_cfg = cfg;
    g_defaultCfg = cfg;
    g_defaultCfg.enabled = keepEnabled;
    g_activeTitleId = 0;
    memset(&g_kb, 0, sizeof(g_kb));
    memset(&g_ms, 0, sizeof(g_ms));
    PublishZeroPadLocked();
    ResetMotionStateLocked();
    g_prevKeyCount = 0;
    g_prevModifiers = 0;
    g_prevMouseButtons = 0;
    g_lastKey = g_lastMouseButton = 0;
    ++g_generation;
    g_active = 0;
    g_seenDevice = 0;
    KbmConfig defSnap = g_defaultCfg;
    KbmUnlock();
    SaveDefaultSnapshot(defSnap);
}

unsigned int Kbm_GetActiveTitleId() {
    KbmLock();
    const unsigned int id = g_activeTitleId;
    KbmUnlock();
    return id;
}

void Kbm_OnTitleChanged(unsigned int titleId) {
    KbmLock();
    g_activeTitleId = titleId;
    if (titleId != 0u) {
        int idx = FindProfileIndex(titleId);
        if (idx >= 0) {
            const u8 en = g_defaultCfg.enabled;
            g_cfg = g_profiles[idx].cfg;
            g_cfg.enabled = en;
        } else {
            g_cfg = g_defaultCfg;
        }
    } else {
        g_cfg = g_defaultCfg;
    }
    ResetMotionStateLocked();
    PublishZeroPadLocked();
    ++g_generation;
    KbmUnlock();
}

bool Kbm_SaveTitleProfile(unsigned int titleId, const char* name) {
    if (titleId == 0u) return false;
    KbmLock();
    int idx = FindProfileIndex(titleId);
    if (idx < 0) {
        if (g_profileCount >= KBM_MAX_PROFILES) { KbmUnlock(); return false; }
        idx = g_profileCount++;
        memset(&g_profiles[idx], 0, sizeof(g_profiles[idx]));
        g_profiles[idx].titleId = titleId;
    }
    KbmConfig snap = g_cfg;
    snap.enabled = 0;
    g_profiles[idx].cfg = snap;
    if (name && name[0]) CopyNameSanitized(g_profiles[idx].name, sizeof(g_profiles[idx].name), name);
    else if (g_profiles[idx].name[0] == '\0') {
        _snprintf(g_profiles[idx].name, sizeof(g_profiles[idx].name) - 1u, "Title %08X", titleId);
    }
    ++g_generation;
    KbmUnlock();
    PersistProfilesOnly();
    return true;
}

bool Kbm_LoadTitleProfile(unsigned int titleId) {
    if (titleId == 0u) return false;
    KbmLock();
    int idx = FindProfileIndex(titleId);
    if (idx < 0) { KbmUnlock(); return false; }
    const u8 en = g_defaultCfg.enabled;
    g_activeTitleId = titleId;
    g_cfg = g_profiles[idx].cfg;
    g_cfg.enabled = en;
    ResetMotionStateLocked();
    PublishZeroPadLocked();
    ++g_generation;
    KbmUnlock();
    return true;
}

bool Kbm_DeleteTitleProfile(unsigned int titleId) {
    if (titleId == 0u) return false;
    KbmLock();
    int idx = FindProfileIndex(titleId);
    if (idx < 0) { KbmUnlock(); return false; }
    for (int i = idx; i + 1 < g_profileCount; ++i) g_profiles[i] = g_profiles[i + 1];
    --g_profileCount;
    memset(&g_profiles[g_profileCount], 0, sizeof(g_profiles[g_profileCount]));
    ++g_generation;
    KbmUnlock();
    PersistProfilesOnly();
    return true;
}

bool Kbm_DuplicateTitleProfile(unsigned int srcTitleId, unsigned int dstTitleId, const char* name) {
    if (srcTitleId == 0u || dstTitleId == 0u || srcTitleId == dstTitleId) return false;
    KbmLock();
    int src = FindProfileIndex(srcTitleId);
    if (src < 0) { KbmUnlock(); return false; }
    int dst = FindProfileIndex(dstTitleId);
    if (dst < 0) {
        if (g_profileCount >= KBM_MAX_PROFILES) { KbmUnlock(); return false; }
        dst = g_profileCount++;
        memset(&g_profiles[dst], 0, sizeof(g_profiles[dst]));
        g_profiles[dst].titleId = dstTitleId;
    }
    g_profiles[dst].cfg = g_profiles[src].cfg;
    if (name && name[0]) CopyNameSanitized(g_profiles[dst].name, sizeof(g_profiles[dst].name), name);
    else {
        _snprintf(g_profiles[dst].name, sizeof(g_profiles[dst].name) - 1u, "%s copy", g_profiles[src].name);
    }
    ++g_generation;
    KbmUnlock();
    PersistProfilesOnly();
    return true;
}

unsigned int Kbm_GetProfileCount() {
    KbmLock();
    const unsigned int n = static_cast<unsigned int>(g_profileCount);
    KbmUnlock();
    return n;
}

bool Kbm_GetProfileAt(unsigned int index, KbmProfileSummary& out) {
    KbmLock();
    if (index >= static_cast<unsigned int>(g_profileCount)) { KbmUnlock(); return false; }
    memset(&out, 0, sizeof(out));
    out.titleId = g_profiles[index].titleId;
    out.preset = g_profiles[index].cfg.basePreset;
    CopyNameSanitized(out.name, sizeof(out.name), g_profiles[index].name);
    KbmUnlock();
    return true;
}

bool Kbm_GetProfileSummary(unsigned int titleId, KbmProfileSummary& out) {
    KbmLock();
    int idx = FindProfileIndex(titleId);
    if (idx < 0) { KbmUnlock(); return false; }
    memset(&out, 0, sizeof(out));
    out.titleId = g_profiles[idx].titleId;
    out.preset = g_profiles[idx].cfg.basePreset;
    CopyNameSanitized(out.name, sizeof(out.name), g_profiles[idx].name);
    KbmUnlock();
    return true;
}

bool Kbm_BuildProfilesText(char* out, size_t outSize) {
    if (!out || outSize < 2u) return false;
    out[0] = '\0';
    KbmProfileSummary list[KBM_MAX_PROFILES];
    unsigned int count = 0;
    KbmLock();
    count = static_cast<unsigned int>(g_profileCount);
    for (unsigned int i = 0; i < count; ++i) {
        list[i].titleId = g_profiles[i].titleId;
        list[i].preset = g_profiles[i].cfg.basePreset;
        CopyNameSanitized(list[i].name, sizeof(list[i].name), g_profiles[i].name);
    }
    KbmUnlock();
    size_t pos = 0;
    for (unsigned int i = 0; i < count; ++i) {
        char line[96];
        _snprintf(line, sizeof(line), "0x%08X|%s|%u\n", list[i].titleId, list[i].name, (unsigned)list[i].preset);
        const size_t n = strlen(line);
        if (pos + n + 1u >= outSize) break;
        memcpy(out + pos, line, n); pos += n;
    }
    out[pos] = '\0';
    return true;
}

// ---------------------------------------------------------------------------
// Entrada y conversion
// ---------------------------------------------------------------------------
static bool KeyDown(const HidKeyboardState& kb, u16 usage) {
    if (usage == 0u) return false;
    if (usage >= 0xE0u && usage <= 0xE7u) {
        if ((kb.modifiers & (u16)(1u << (usage - 0xE0u))) != 0u) return true;
    }
    for (u32 i = 0; i < kb.keyCount && i < 6u; ++i) {
        if (kb.keys[i] == (u8)usage) return true;
    }
    return false;
}

static bool MouseDown(const HidMouseState& ms, u8 button) {
    if (button == 0u || button > 5u) return false;
    return (ms.buttons & (u16)(1u << (button - 1u))) != 0u;
}

void Kbm_UpdateKeyboard(const HidKeyboardState& kb) {
    KbmLock();
    g_kb = kb;
    u8 newKey = 0;
    for (u32 i = 0; i < kb.keyCount && i < 6u; ++i) {
        const u8 k = kb.keys[i];
        if (k == 0u) continue;
        bool seen = false;
        for (u32 p = 0; p < g_prevKeyCount && p < 6u; ++p) {
            if (g_prevKeys[p] == k) { seen = true; break; }
        }
        if (!seen) { newKey = k; break; }
    }
    if (newKey == 0u) {
        const u16 changed = (u16)(kb.modifiers & ~g_prevModifiers);
        for (int b = 0; b < 8; ++b) {
            if (changed & (1u << b)) { newKey = (u8)(0xE0 + b); break; }
        }
    }
    if (newKey != 0u) {
        g_lastKey = newKey;
        ++g_lastKeySeq;
    }
    for (u32 i = 0; i < 6u; ++i) g_prevKeys[i] = kb.keys[i];
    g_prevKeyCount = (kb.keyCount > 6u) ? 6u : kb.keyCount;
    g_prevModifiers = kb.modifiers;
    g_active = 1;
    g_seenDevice = 1;
    g_activeMs = NowMs();
    KbmUnlock();
}

void Kbm_UpdateMouse(const HidMouseState& ms) {
    KbmLock();
    g_ms = ms;
    const u16 changed = (u16)(ms.buttons & ~g_prevMouseButtons);
    if (changed != 0u) {
        for (int b = 0; b < 5; ++b) {
            if (changed & (1u << b)) {
                g_lastMouseButton = (u8)(b + 1);
                ++g_lastMouseSeq;
                break;
            }
        }
    }
    g_prevMouseButtons = ms.buttons;
    g_mouseAccumX += ms.deltaX;
    g_mouseAccumY += ms.deltaY;
    if (g_mouseAccumX > 32767) g_mouseAccumX = 32767;
    if (g_mouseAccumX < -32767) g_mouseAccumX = -32767;
    if (g_mouseAccumY > 32767) g_mouseAccumY = 32767;
    if (g_mouseAccumY < -32767) g_mouseAccumY = -32767;
    g_wheelAccum += ms.wheel;
    if (g_wheelAccum > 8) g_wheelAccum = 8;
    if (g_wheelAccum < -8) g_wheelAccum = -8;
    g_active = 1;
    g_seenDevice = 1;
    g_activeMs = NowMs();
    KbmUnlock();
}

void Kbm_NotifyDeviceAttached() {
    KbmLock();
    g_seenDevice = 1;
    HidPadState pad;
    ReadPadSnapshot(pad);
    pad.valid = 1u;
    PublishPad(pad);
    ++g_generation;
    KbmUnlock();
}

static float ClampF(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static short ShapeRightAxis(float v, float outMin, float power) {
    const float a = fabsf(v);
    const float inMin = 120.0f; // umbral anti-ruido; por encima salta al minimo de salida
    if (a < inMin || a <= 0.0f) return 0;
    float norm = (a - inMin) / (32767.0f - inMin);
    if (norm < 0.0f) norm = 0.0f;
    if (norm > 1.0f) norm = 1.0f;
    const float curved = powf(norm, power);
    float out = outMin + curved * (32767.0f - outMin);
    if (out > 32767.0f) out = 32767.0f;
    return static_cast<short>(v < 0.0f ? -out : out);
}

void Kbm_Tick(float dtMs) {
    (void)dtMs;
    KbmConfig cfg;
    HidKeyboardState kb;
    HidMouseState ms;
    int accumX, accumY, wheel;
    float velX, velY;
    KbmLock();
    if (!g_cfg.enabled) {
        ResetMotionStateLocked();
        PublishZeroPadLocked();
        KbmUnlock();
        return;
    }
    cfg = EffectiveLocked();
    const float power = g_over && g_over->curve ? static_cast<float>(g_over->curve) / 100.0f : 0.80f;
    if (g_cloudMode || g_cloudSession) {
        cfg.invertX = 0;
        cfg.mouseToStick = 1;
    }
    kb = g_kb;
    ms = g_ms;
    accumX = g_mouseAccumX;
    accumY = g_mouseAccumY;
    wheel = g_wheelAccum;
    velX = g_velX;
    velY = g_velY;
    if (g_mouseMovementCaptured) { accumX = 0; accumY = 0; velX = 0.0f; velY = 0.0f; }
    g_mouseAccumX = 0;
    g_mouseAccumY = 0;
    g_wheelAccum = 0;
    KbmUnlock();

    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    pad.battery = 0xFFu;
    pad.valid = 1u;

    for (int i = 0; i < KBM_ACTION_COUNT; ++i) {
        const bool kOn = KeyDown(kb, cfg.keyMap[i]) || KeyDown(kb, cfg.keyAltMap[i]);
        bool mOn = false;
        switch (i) {
            case KBM_A:   mOn = MouseDown(ms, cfg.mouseMap[KBM_M_A]); break;
            case KBM_B:   mOn = MouseDown(ms, cfg.mouseMap[KBM_M_B]); break;
            case KBM_X:   mOn = MouseDown(ms, cfg.mouseMap[KBM_M_X]); break;
            case KBM_Y:   mOn = MouseDown(ms, cfg.mouseMap[KBM_M_Y]); break;
            case KBM_LB:  mOn = MouseDown(ms, cfg.mouseMap[KBM_M_LB]) || (wheel > 0); break;
            case KBM_RB:  mOn = MouseDown(ms, cfg.mouseMap[KBM_M_RB]) || (wheel < 0); break;
            case KBM_LT:  mOn = MouseDown(ms, cfg.mouseMap[KBM_M_LT]); break;
            case KBM_RT:  mOn = MouseDown(ms, cfg.mouseMap[KBM_M_RT]); break;
            case KBM_BACK:mOn = MouseDown(ms, cfg.mouseMap[KBM_M_BACK]); break;
            case KBM_START:mOn = MouseDown(ms, cfg.mouseMap[KBM_M_START]); break;
            case KBM_L3:  mOn = MouseDown(ms, cfg.mouseMap[KBM_M_L3]); break;
            case KBM_R3:  mOn = MouseDown(ms, cfg.mouseMap[KBM_M_R3]); break;
            default: break;
        }
        if (!kOn && !mOn) continue;
        if (i == KBM_LT) pad.leftTrigger = 255u;
        else if (i == KBM_RT) pad.rightTrigger = 255u;
        else pad.buttons |= ActionMask((u8)i);
    }

    // Stick izquierdo: WASD fijo, diagonal normalizada.
    const bool w = KeyDown(kb, 0x1Au);
    const bool s = KeyDown(kb, 0x16u);
    const bool a = KeyDown(kb, 0x04u);
    const bool d = KeyDown(kb, 0x07u);
    const int lx = (d ? 1 : 0) - (a ? 1 : 0);
    const int ly = (w ? 1 : 0) - (s ? 1 : 0);
    if (lx != 0 && ly != 0) {
        pad.leftX = static_cast<short>(lx * 23170);
        pad.leftY = static_cast<short>(ly * 23170);
    } else {
        pad.leftX = static_cast<short>(lx * 32767);
        pad.leftY = static_cast<short>(ly * 32767);
    }

    // Stick derecho: mouse con sensibilidad X/Y independiente, suavizado,
    // deadzone minima de salida y retorno limpio a 0 al detener el raton.
    const float sensX = (cfg.mouseSensitivity < 1) ? 1.0f : static_cast<float>(cfg.mouseSensitivity);
    const float sensY = (cfg.mouseSensitivityY < 1) ? 1.0f : static_cast<float>(cfg.mouseSensitivityY);
    float tx = static_cast<float>(accumX) * 520.0f * (sensX / 50.0f);
    float ty = static_cast<float>(accumY) * 520.0f * (sensY / 50.0f);
    if (cfg.invertX) tx = -tx;
    if (cfg.invertY) ty = -ty;
    if (!cfg.mouseToStick) {
        tx = ty = 0.0f;
        velX = velY = 0.0f;
    }
    tx = ClampF(tx, -32767.0f, 32767.0f);
    ty = ClampF(ty, -32767.0f, 32767.0f);

    float smooth = static_cast<float>(cfg.smoothing) / 100.0f;
    smooth = ClampF(smooth, 0.0f, 1.0f);
    const float beta = 0.85f - 0.70f * smooth;
    velX = velX * (1.0f - beta) + tx * beta;
    velY = velY * (1.0f - beta) + ty * beta;
    if (accumX == 0 && velX > -120.0f && velX < 120.0f) velX = 0.0f;
    if (accumY == 0 && velY > -120.0f && velY < 120.0f) velY = 0.0f;
    velX = ClampF(velX, -32767.0f, 32767.0f);
    velY = ClampF(velY, -32767.0f, 32767.0f);

    float outMin = 7000.0f + static_cast<float>(cfg.deadzone) * 300.0f;
    if (outMin > 18000.0f) outMin = 18000.0f;
    pad.rightX = ShapeRightAxis(velX, outMin, power);
    pad.rightY = ShapeRightAxis(velY, outMin, power);

    pad.hat = 0xFFu;
    const bool du = (pad.buttons & 0x0001u) != 0;
    const bool dd = (pad.buttons & 0x0002u) != 0;
    const bool dl = (pad.buttons & 0x0004u) != 0;
    const bool dr = (pad.buttons & 0x0008u) != 0;
    if (du && dl) pad.hat = 7;
    else if (du && dr) pad.hat = 1;
    else if (dd && dl) pad.hat = 5;
    else if (dd && dr) pad.hat = 3;
    else if (du) pad.hat = 0;
    else if (dr) pad.hat = 2;
    else if (dd) pad.hat = 4;
    else if (dl) pad.hat = 6;

    TitleProfile_Direct(TPROF_KBM, 0u, 0u, 0u, 0u, pad);

    KbmLock();
    g_velX = velX;
    g_velY = velY;
    PublishPad(pad);
    KbmUnlock();
}

bool Kbm_GetPadState(HidPadState& out) {
    ReadPadSnapshot(out);
    return (g_cfg.enabled != 0) && (out.valid != 0);
}

bool Kbm_GetMouseHookDelta(int& dx, int& dy) {
    bool ok = false;
    KbmLock();
    dx = g_mouseAccumX;
    dy = g_mouseAccumY;
    ok = (g_cfg.enabled != 0) && (EffectiveLocked().mousehook != 0) && !(g_cloudMode || g_cloudSession);
    KbmUnlock();
    return ok;
}

void Kbm_SetMouseMovementCaptured(bool captured) {
    g_mouseMovementCaptured = captured;
}

bool Kbm_IsActive() {
    bool active = (g_active != 0);
#ifdef _XBOX
    if (active && (NowMs() - g_activeMs) > 5000u) active = false;
#endif
    return active;
}

bool Kbm_IsReady() {
    return (g_cfg.enabled != 0) && (g_seenDevice != 0);
}

u8 Kbm_GetLastKey() { KbmLock(); const u8 v = g_lastKey; KbmUnlock(); return v; }
u8 Kbm_GetLastMouseButton() { KbmLock(); const u8 v = g_lastMouseButton; KbmUnlock(); return v; }
u8 Kbm_GetModifiers() { KbmLock(); const u8 v = (u8)g_prevModifiers; KbmUnlock(); return v; }
u32 Kbm_GetLastKeySeq() { KbmLock(); const u32 v = g_lastKeySeq; KbmUnlock(); return v; }
u32 Kbm_GetLastMouseSeq() { KbmLock(); const u32 v = g_lastMouseSeq; KbmUnlock(); return v; }
u32 Kbm_GetGeneration() { KbmLock(); const u32 v = g_generation; KbmUnlock(); return v; }

// ---------------------------------------------------------------------------
// Boot protocol
// ---------------------------------------------------------------------------
bool Hid_DecodeKeyboardBoot(const u8* report, u16 len, HidKeyboardState& kb) {
    if (!report || len != 8u) return false;
    memset(&kb, 0, sizeof(kb));
    kb.modifiers = report[0];
    int n = 0;
    for (int i = 2; i < 8; ++i) {
        const u8 k = report[i];
        if (k == 0u) continue;
        if (n < 6) kb.keys[n++] = k;
    }
    kb.keyCount = (u8)n;
    kb.lastKey = (n > 0) ? kb.keys[0] : 0u;
    kb.valid = 1;
    return true;
}

bool Hid_DecodeMouseBoot(const u8* report, u16 len, HidMouseState& ms) {
    if (!report || len < 3u || len > 5u) return false;
    memset(&ms, 0, sizeof(ms));
    ms.buttons = report[0];
    ms.deltaX = (short)(signed char)report[1];
    ms.deltaY = (short)(-(int)(signed char)report[2]);
    ms.wheel = (len >= 4u) ? (short)(signed char)report[3] : 0;
    ms.valid = 1;
    return true;
}
