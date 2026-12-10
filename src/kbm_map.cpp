#include "kbm_map.h"

#include <stdio.h>
#include <string.h>
#include <math.h>

#ifdef _XBOX
#include <xtl.h>
#endif

// ---------------------------------------------------------------------------
// Estado global. El acceso se protege con un spinlock en consola; en host
// las pruebas son monohilo y el lock es un no-op.
// ---------------------------------------------------------------------------
static KbmConfig        g_cfg;
static HidKeyboardState g_kb;
static HidMouseState    g_ms;
static HidPadState      g_pad;

static volatile long    g_lock = 0;
static volatile int     g_initialized = 0;

static int  g_mouseAccumX = 0;
static int  g_mouseAccumY = 0;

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
static volatile int g_seenDevice = 0;
static volatile u32 g_generation = 1;

static char g_appsDir[260];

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

static u32 NowMs() {
#ifdef _XBOX
    return GetTickCount();
#else
    static u32 t = 0;
    t += 16;
    return t;
#endif
}

static const char* const kKeyNames[KBM_ACTION_COUNT] = {
    "a", "b", "x", "y", "lb", "rb", "lt", "rt",
    "back", "start", "l3", "r3", "up", "down", "left", "right", "guide"
};
static const char* const kMouseNames[KBM_MOUSE_ACTION_COUNT] = {
    "a", "b", "x", "y", "lb", "rb", "lt", "rt", "back", "start"
};

// Bits XInput (mismos valores que HidPadState/HidUsb).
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

void Kbm_ResetDefaults(KbmConfig& cfg) {
    memset(&cfg, 0, sizeof(cfg));
    cfg.enabled = 0;
    cfg.mouseSensitivity = 50;
    cfg.deadzone = 8;
    cfg.invertY = 0;

    // HID usage page 0x07. Modificadores 0xE0..0xE7.
    cfg.keyMap[KBM_A]         = 0x2Cu; // Space
    cfg.keyMap[KBM_B]         = 0xE0u; // Left Ctrl
    cfg.keyMap[KBM_X]         = 0xE1u; // Left Shift
    cfg.keyMap[KBM_Y]         = 0x08u; // E
    cfg.keyMap[KBM_LB]        = 0x14u; // Q
    cfg.keyMap[KBM_RB]        = 0x15u; // R
    cfg.keyMap[KBM_LT]        = 0x1Du; // Z
    cfg.keyMap[KBM_RT]        = 0x1Bu; // X
    cfg.keyMap[KBM_BACK]      = 0x2Bu; // Tab
    cfg.keyMap[KBM_START]     = 0x28u; // Enter
    cfg.keyMap[KBM_L3]        = 0x09u; // F
    cfg.keyMap[KBM_R3]        = 0x06u; // C
    cfg.keyMap[KBM_DPAD_UP]   = 0x52u; // Up
    cfg.keyMap[KBM_DPAD_DOWN] = 0x51u; // Down
    cfg.keyMap[KBM_DPAD_LEFT] = 0x50u; // Left
    cfg.keyMap[KBM_DPAD_RIGHT]= 0x4Fu; // Right
    cfg.keyMap[KBM_GUIDE]     = 0x3Au; // F1

    // Botones de raton: 1 izquierdo, 2 derecho, 3 central, 4/5 laterales.
    cfg.mouseMap[KBM_M_A]   = 0;
    cfg.mouseMap[KBM_M_B]   = 0;
    cfg.mouseMap[KBM_M_X]   = 5;
    cfg.mouseMap[KBM_M_Y]   = 0;
    cfg.mouseMap[KBM_M_LB]  = 4;
    cfg.mouseMap[KBM_M_RB]  = 3;
    cfg.mouseMap[KBM_M_LT]  = 2;
    cfg.mouseMap[KBM_M_RT]  = 1;
    cfg.mouseMap[KBM_M_BACK]= 0;
    cfg.mouseMap[KBM_M_START]=0;
}

bool Kbm_Load(const char* appsDir, KbmConfig& cfg) {
    Kbm_ResetDefaults(cfg);
    if (!appsDir || !appsDir[0]) return false;

    char path[300];
    _snprintf(path, sizeof(path) - 1, "%s\\kbm.ini", appsDir);
    path[sizeof(path) - 1] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return false;

    char line[160];
    while (fgets(line, sizeof(line), f)) {
        int val = 0;
        if (sscanf(line, "enabled=%d", &val) == 1) cfg.enabled = (val != 0);
        else if (sscanf(line, "mouse_sensitivity=%d", &val) == 1) {
            cfg.mouseSensitivity = (u8)((val < 1) ? 1 : ((val > 100) ? 100 : val));
        } else if (sscanf(line, "deadzone=%d", &val) == 1) {
            cfg.deadzone = (u8)((val < 0) ? 0 : ((val > 40) ? 40 : val));
        } else if (sscanf(line, "invert_y=%d", &val) == 1) {
            cfg.invertY = (val != 0);
        } else {
            bool matched = false;
            for (int i = 0; i < KBM_ACTION_COUNT && !matched; ++i) {
                char prefix[32];
                _snprintf(prefix, sizeof(prefix) - 1, "key_%s=", kKeyNames[i]);
                prefix[sizeof(prefix) - 1] = '\0';
                const size_t plen = strlen(prefix);
                if (strncmp(line, prefix, plen) == 0 &&
                    sscanf(line + plen, "%d", &val) == 1) {
                    cfg.keyMap[i] = (u16)((val < 0) ? 0 : ((val > 0xFF) ? 0xFF : val));
                    matched = true;
                }
            }
            for (int i = 0; i < KBM_MOUSE_ACTION_COUNT && !matched; ++i) {
                char prefix[32];
                _snprintf(prefix, sizeof(prefix) - 1, "mouse_%s=", kMouseNames[i]);
                prefix[sizeof(prefix) - 1] = '\0';
                const size_t plen = strlen(prefix);
                if (strncmp(line, prefix, plen) == 0 &&
                    sscanf(line + plen, "%d", &val) == 1) {
                    cfg.mouseMap[i] = (u8)((val < 0) ? 0 : ((val > 5) ? 5 : val));
                    matched = true;
                }
            }
        }
    }
    fclose(f);
    return true;
}

bool Kbm_Save(const char* appsDir, const KbmConfig& cfg) {
    if (!appsDir || !appsDir[0]) return false;
    char path[300];
    _snprintf(path, sizeof(path) - 1, "%s\\kbm.ini", appsDir);
    path[sizeof(path) - 1] = '\0';
    FILE* f = fopen(path, "wb");
    if (!f) return false;

    fprintf(f, "enabled=%d\n", cfg.enabled ? 1 : 0);
    fprintf(f, "mouse_sensitivity=%u\n", (unsigned)cfg.mouseSensitivity);
    fprintf(f, "deadzone=%u\n", (unsigned)cfg.deadzone);
    fprintf(f, "invert_y=%d\n", cfg.invertY ? 1 : 0);
    for (int i = 0; i < KBM_ACTION_COUNT; ++i) {
        fprintf(f, "key_%s=%u\n", kKeyNames[i], (unsigned)cfg.keyMap[i]);
    }
    for (int i = 0; i < KBM_MOUSE_ACTION_COUNT; ++i) {
        fprintf(f, "mouse_%s=%u\n", kMouseNames[i], (unsigned)cfg.mouseMap[i]);
    }
    fclose(f);
    return true;
}

bool Kbm_Init(const char* appsDir) {
    if (appsDir && appsDir[0]) {
        _snprintf(g_appsDir, sizeof(g_appsDir) - 1, "%s", appsDir);
        g_appsDir[sizeof(g_appsDir) - 1] = '\0';
    }
    KbmLock();
    const bool loaded = Kbm_Load(g_appsDir, g_cfg);
    if (!loaded) {
        Kbm_ResetDefaults(g_cfg);
        Kbm_Save(g_appsDir, g_cfg);
    }
    memset(&g_kb, 0, sizeof(g_kb));
    memset(&g_ms, 0, sizeof(g_ms));
    memset(&g_pad, 0, sizeof(g_pad));
    g_mouseAccumX = g_mouseAccumY = 0;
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
    return loaded;
}

void Kbm_SetConfig(const KbmConfig& cfg) {
    KbmLock();
    g_cfg = cfg;
    ++g_generation;
    KbmUnlock();
    if (g_appsDir[0]) Kbm_Save(g_appsDir, cfg);
}

void Kbm_GetConfig(KbmConfig& cfg) {
    KbmLock();
    cfg = g_cfg;
    KbmUnlock();
}

void Kbm_SetEnabled(bool enabled) {
    KbmLock();
    g_cfg.enabled = enabled ? 1 : 0;
    if (!enabled) {
        g_seenDevice = 0;
        g_active = 0;
    }
    ++g_generation;
    KbmConfig snap = g_cfg;
    KbmUnlock();
    if (g_appsDir[0]) Kbm_Save(g_appsDir, snap);
}

bool Kbm_IsEnabled() {
    KbmLock();
    const bool en = (g_cfg.enabled != 0);
    KbmUnlock();
    return en;
}

void Kbm_SetKey(u8 action, u16 keyUsage) {
    if (action >= KBM_ACTION_COUNT) return;
    KbmLock();
    g_cfg.keyMap[action] = keyUsage;
    ++g_generation;
    KbmConfig snap = g_cfg;
    KbmUnlock();
    if (g_appsDir[0]) Kbm_Save(g_appsDir, snap);
}

void Kbm_SetMouse(u8 action, u8 button) {
    if (action >= KBM_MOUSE_ACTION_COUNT) return;
    KbmLock();
    g_cfg.mouseMap[action] = (button > 5) ? 5 : button;
    ++g_generation;
    KbmConfig snap = g_cfg;
    KbmUnlock();
    if (g_appsDir[0]) Kbm_Save(g_appsDir, snap);
}

void Kbm_Reset() {
    KbmLock();
    Kbm_ResetDefaults(g_cfg);
    memset(&g_kb, 0, sizeof(g_kb));
    memset(&g_ms, 0, sizeof(g_ms));
    memset(&g_pad, 0, sizeof(g_pad));
    g_mouseAccumX = g_mouseAccumY = 0;
    g_prevKeyCount = 0;
    g_prevModifiers = 0;
    g_prevMouseButtons = 0;
    g_lastKey = g_lastMouseButton = 0;
    ++g_generation;
    g_active = 0;
    g_seenDevice = 0;
    KbmConfig snap = g_cfg;
    KbmUnlock();
    if (g_appsDir[0]) Kbm_Save(g_appsDir, snap);
}

static bool KeyDown(const HidKeyboardState& kb, u16 usage) {
    if (usage == 0u) return false;
    if (usage >= 0xE0u && usage <= 0xE7u) {
        if ((kb.modifiers & (u16)(1u << (usage - 0xE0u))) != 0u) return true;
        // Algunos descriptores exponen el modificador tambien como tecla.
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
    const bool wasActive = (g_active != 0);
    g_kb = kb;
    // Detectar una tecla nueva para el asistente de remapeo.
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
    (void)wasActive;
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
    g_active = 1;
    g_seenDevice = 1;
    g_activeMs = NowMs();
    KbmUnlock();
}

void Kbm_Tick(float dtMs) {
    KbmLock();
    if (!g_cfg.enabled) {
        memset(&g_pad, 0, sizeof(g_pad));
        KbmUnlock();
        return;
    }

    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    pad.battery = 0xFFu;
    pad.valid = 1u;

    // Botones/gatillos/cruceta por acciones.
    for (int i = 0; i < KBM_ACTION_COUNT; ++i) {
        const bool kOn = KeyDown(g_kb, g_cfg.keyMap[i]);
        bool mOn = false;
        switch (i) {
            case KBM_A:   mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_A]); break;
            case KBM_B:   mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_B]); break;
            case KBM_X:   mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_X]); break;
            case KBM_Y:   mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_Y]); break;
            case KBM_LB:  mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_LB]); break;
            case KBM_RB:  mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_RB]); break;
            case KBM_LT:  mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_LT]); break;
            case KBM_RT:  mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_RT]); break;
            case KBM_BACK:mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_BACK]); break;
            case KBM_START:mOn = MouseDown(g_ms, g_cfg.mouseMap[KBM_M_START]); break;
            default: break;
        }
        if (!kOn && !mOn) continue;
        if (i == KBM_LT) pad.leftTrigger = 255u;
        else if (i == KBM_RT) pad.rightTrigger = 255u;
        else pad.buttons |= ActionMask((u8)i);
    }

    // Stick izquierdo con WASD.
    const bool w = KeyDown(g_kb, 0x1Au);
    const bool s = KeyDown(g_kb, 0x16u);
    const bool a = KeyDown(g_kb, 0x04u);
    const bool d = KeyDown(g_kb, 0x07u);
    int lx = (d ? 1 : 0) - (a ? 1 : 0);
    int ly = (w ? 1 : 0) - (s ? 1 : 0);
    pad.leftX = (short)(lx * 32767);
    pad.leftY = (short)(ly * 32767);

    // Stick derecho con el raton.
    const float sens = (g_cfg.mouseSensitivity < 1) ? 1.0f : (float)g_cfg.mouseSensitivity;
    const float factor = 180.0f * (sens / 50.0f);
    float rx = (float)g_mouseAccumX * factor;
    float ry = (float)g_mouseAccumY * factor;
    if (rx > 32767.0f) rx = 32767.0f;
    if (rx < -32767.0f) rx = -32767.0f;
    if (ry > 32767.0f) ry = 32767.0f;
    if (ry < -32767.0f) ry = -32767.0f;
    if (g_cfg.invertY) ry = -ry;
    const int dz = (int)g_cfg.deadzone * 300;
    pad.rightX = (short)((fabsf(rx) < (float)dz) ? 0.0f : rx);
    pad.rightY = (short)((fabsf(ry) < (float)dz) ? 0.0f : ry);

    // Decaimiento del raton (la palanca vuelve al centro).
    float decay = 0.72f;
    if (dtMs > 0.0f) {
        decay = powf(0.5f, dtMs / 45.0f);
        if (decay < 0.05f) decay = 0.05f;
        if (decay > 0.98f) decay = 0.98f;
    }
    g_mouseAccumX = (int)((float)g_mouseAccumX * decay);
    g_mouseAccumY = (int)((float)g_mouseAccumY * decay);

    g_pad = pad;
    KbmUnlock();
}

bool Kbm_GetPadState(HidPadState& out) {
    KbmLock();
    out = g_pad;
    const bool ready = (g_cfg.enabled != 0) && (g_pad.valid != 0);
    KbmUnlock();
    return ready;
}

bool Kbm_IsActive() {
    KbmLock();
    bool active = (g_active != 0);
#ifdef _XBOX
    if (active && (NowMs() - g_activeMs) > 5000u) active = false;
#endif
    KbmUnlock();
    return active;
}

bool Kbm_IsReady() {
    KbmLock();
    const bool ready = (g_cfg.enabled != 0) && (g_seenDevice != 0);
    KbmUnlock();
    return ready;
}

u8 Kbm_GetLastKey() {
    KbmLock();
    const u8 v = g_lastKey;
    KbmUnlock();
    return v;
}
u8 Kbm_GetLastMouseButton() {
    KbmLock();
    const u8 v = g_lastMouseButton;
    KbmUnlock();
    return v;
}
u32 Kbm_GetLastKeySeq() {
    KbmLock();
    const u32 v = g_lastKeySeq;
    KbmUnlock();
    return v;
}
u32 Kbm_GetLastMouseSeq() {
    KbmLock();
    const u32 v = g_lastMouseSeq;
    KbmUnlock();
    return v;
}
u32 Kbm_GetGeneration() {
    KbmLock();
    const u32 v = g_generation;
    KbmUnlock();
    return v;
}

// ---------------------------------------------------------------------------
// Boot protocol: teclados/ratones que no exponen descriptor util.
// ---------------------------------------------------------------------------
bool Hid_DecodeKeyboardBoot(const u8* report, u16 len, HidKeyboardState& kb) {
    if (!report || len < 8u) return false;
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
    if (!report || len < 3u) return false;
    memset(&ms, 0, sizeof(ms));
    ms.buttons = report[0];
    ms.deltaX = (short)(signed char)report[1];
    ms.deltaY = (short)(signed char)report[2];
    ms.wheel = (len >= 4u) ? (short)(signed char)report[3] : 0;
    ms.valid = 1;
    return true;
}
