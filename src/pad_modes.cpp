// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_modes.h"
#include "anylink_emu_api.h"
#include "logger.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#define PADMODES_SYNC() __lwsync()
#pragma optimize("s", on)
#else
#include <windows.h>
#define PADMODES_SYNC() MemoryBarrier()
#endif

namespace {

// ---- Perfiles: datos ----

enum XbOut {
    XB_UP = 0, XB_DOWN, XB_LEFT, XB_RIGHT, XB_START, XB_BACK, XB_L3, XB_R3, XB_LB, XB_RB,
    XB_GUIDE, XB_A = 12, XB_B, XB_X, XB_Y, XB_LT, XB_RT, XB_NONE = 0xFF
};

struct Rule { u8 nb; u8 out; };
struct Combo { u8 a; u8 b; u8 out; };
#define RULE_END { 0xFFu, 0u }

struct Profile {
    u32 titleId;
    const char* name;
    const Rule* vertical;      // sin extension o con Nunchuk
    const Rule* horizontal;    // solo sin extension
    const Rule* classic;       // Classic, Classic Pro y Wii U Pro
    const Rule* gamecube;
    const Combo* combos;       // botones que el emulador pide y el mando no tiene
    u8 shake;                  // XbOut al agitar el mando
    u8 nunchukShake;
    u8 autoHorizontal;         // orientacion por defecto sin extension
    u8 gcTriggerMax;           // tope del gatillo sin llegar al pulsador del fondo
    u16 deadzone;              // zona muerta que resta el emulador
};

const Rule kXboxHorizontal[] = {
    { NB_WM_2, XB_A }, { NB_WM_1, XB_X }, { NB_WM_A, XB_Y }, { NB_WM_B, XB_B },
    { NB_WM_MINUS, XB_BACK }, { NB_WM_PLUS, XB_START }, { NB_WM_HOME, XB_GUIDE }, RULE_END
};
// Por posicion, como el resto de mandos de Nintendo.
const Rule kXboxClassic[] = {
    { NB_B, XB_A }, { NB_A, XB_B }, { NB_Y, XB_X }, { NB_X, XB_Y }, { NB_L, XB_LB }, { NB_R, XB_RB },
    { NB_ZL, XB_LT }, { NB_ZR, XB_RT }, { NB_MINUS, XB_BACK }, { NB_PLUS, XB_START },
    { NB_HOME, XB_GUIDE }, { NB_L3, XB_L3 }, { NB_R3, XB_R3 }, RULE_END
};

// HarissaCube: mapas por defecto de su codigo (core\hw\cx_padmap.cpp).
const Rule kHcVertical[] = {
    { NB_WM_A, XB_A }, { NB_WM_B, XB_RT }, { NB_WM_1, XB_X }, { NB_WM_2, XB_Y }, { NB_WM_MINUS, XB_L3 },
    { NB_WM_PLUS, XB_START }, { NB_WM_HOME, XB_R3 }, { NB_C, XB_LB }, { NB_Z, XB_LT }, RULE_END
};
const Rule kHcHorizontal[] = {
    { NB_WM_2, XB_A }, { NB_WM_1, XB_X }, { NB_WM_A, XB_Y }, { NB_WM_B, XB_LB }, { NB_WM_MINUS, XB_LT },
    { NB_WM_PLUS, XB_START }, { NB_WM_HOME, XB_R3 }, RULE_END
};
const Rule kHcClassic[] = {
    { NB_A, XB_B }, { NB_B, XB_A }, { NB_X, XB_Y }, { NB_Y, XB_X }, { NB_L, XB_LT }, { NB_R, XB_RT },
    { NB_ZL, XB_LB }, { NB_ZR, XB_RB }, { NB_PLUS, XB_START }, { NB_MINUS, XB_L3 }, { NB_HOME, XB_R3 },
    { NB_L3, XB_L3 }, { NB_R3, XB_R3 }, RULE_END
};
const Rule kHcGamecube[] = {
    { NB_A, XB_A }, { NB_B, XB_B }, { NB_X, XB_X }, { NB_Y, XB_Y }, { NB_Z, XB_RB },
    { NB_PLUS, XB_START }, RULE_END
};
const Combo kHcCombos[] = {
    { NB_WM_MINUS, NB_WM_PLUS, XB_BACK }, { NB_MINUS, NB_PLUS, XB_BACK }, { NB_Z, NB_PLUS, XB_BACK },
    { NB_WM_HOME, NB_WM_PLUS, XB_GUIDE }, { NB_HOME, NB_PLUS, XB_GUIDE }, { 0xFFu, 0xFFu, 0u }
};

// Para anadir un emulador basta con otra fila. El primero vale para el modo Emulador
// forzado en un titulo que no este aqui.
const Profile kProfiles[] = {
    { 0x43584231u, "HarissaCube", kHcVertical, kHcHorizontal, kHcClassic, kHcGamecube, kHcCombos,
      XB_RB, XB_B, 1u, 230u, 5000u }
};
const u32 kProfileCount = sizeof(kProfiles) / sizeof(kProfiles[0]);

// ---- Ajustes ----

struct TitleMode { u32 titleId; u8 mode; };

const char* const kOptKeys[PADOPT_COUNT] = {
    "mode", "orientation", "shake", "shake_level", "tilt", "emulator_shake", "known_base", "new_pad_notice"
};
const u8 kOptMax[PADOPT_COUNT] = { 2u, 2u, 18u, 3u, 2u, 1u, 1u, 1u };
const u8 kOptMin[PADOPT_COUNT] = { 0u, 0u, 0u, 1u, 0u, 0u, 0u, 0u };
const u8 kOptDefault[PADOPT_COUNT] = { PADMODE_AUTO, PADORI_AUTO, 0u, 2u, PADTILT_OFF, 1u, 1u, 1u };

volatile LONG g_opt[PADOPT_COUNT] = { PADMODE_AUTO, PADORI_AUTO, 0, 2, PADTILT_OFF, 1, 1, 1 };
TitleMode g_titles[PADMODES_MAX_TITLES];
int g_titleCount = 0;
volatile LONG g_title = 0;
volatile LONG g_profile = 0;    // lo leen los hilos de entrada
volatile LONG g_dirty = 0;
char g_dir[260];

#ifdef _XBOX
CRITICAL_SECTION g_lock;        // g_titles
bool g_lockInit = false;
struct Guard {
    Guard() { if (g_lockInit) EnterCriticalSection(&g_lock); }
    ~Guard() { if (g_lockInit) LeaveCriticalSection(&g_lock); }
};
#else
struct Guard { Guard() {} };
#endif

// SHAKE 12 seria el bit 11 de XInput, que no es de ningun boton.
bool ValidOpt(int i, u32 v) {
    return v >= kOptMin[i] && v <= kOptMax[i] && !(i == PADOPT_SHAKE && v == 12u);
}

u32 Opt(int i) { return static_cast<u32>(InterlockedCompareExchange(&g_opt[i], 0, 0)); }

int FindTitle(u32 titleId) {
    for (int i = 0; i < g_titleCount; ++i) if (g_titles[i].titleId == titleId) return i;
    return -1;
}

// Con el candado puesto.
void Refresh() {
    const u32 title = static_cast<u32>(g_title);
    const int t = FindTitle(title);
    const u32 mode = (t >= 0) ? g_titles[t].mode : Opt(PADOPT_MODE);
    u32 found = 0u;
    for (u32 i = 0u; i < kProfileCount; ++i) if (kProfiles[i].titleId == title) found = i + 1u;
    if (mode == PADMODE_XBOX) found = 0u;
    else if (mode == PADMODE_EMULATOR && found == 0u) found = 1u;
    if (InterlockedExchange(&g_profile, static_cast<LONG>(found)) != static_cast<LONG>(found)) {
        LogInfo("[MANDOS] Modo de los mandos de Wii y GameCube: %s.",
                found ? kProfiles[found - 1u].name : "Xbox");
    }
}

bool PutTitle(u32 titleId, u32 mode) {
    int i = FindTitle(titleId);
    if (mode == PADMODE_AUTO) {
        if (i < 0) return true;
        g_titles[i] = g_titles[--g_titleCount];
        return true;
    }
    if (i < 0) {
        if (g_titleCount >= PADMODES_MAX_TITLES) return false;
        i = g_titleCount++;
        g_titles[i].titleId = titleId;
    }
    g_titles[i].mode = static_cast<u8>(mode);
    return true;
}

void Defaults() {
    for (int i = 0; i < PADOPT_COUNT; ++i) InterlockedExchange(&g_opt[i], kOptDefault[i]);
    g_titleCount = 0;
}

void ParseLine(const char* line) {
    unsigned title = 0u, v = 0u;
    if (sscanf(line, "title.%8x=%u", &title, &v) == 2) {
        if (title != 0u && v > PADMODE_AUTO && v < PADMODE_COUNT) PutTitle(title, v);
        return;
    }
    for (int i = 0; i < PADOPT_COUNT; ++i) {
        const size_t n = strlen(kOptKeys[i]);
        if (strncmp(line, kOptKeys[i], n) == 0 && line[n] == '=') {
            const int x = atoi(line + n + 1);
            if (x >= 0 && ValidOpt(i, static_cast<u32>(x))) InterlockedExchange(&g_opt[i], x);
            return;
        }
    }
}

// ---- Traduccion ----

const u16 kDpad = 0x000Fu;

void Out(HidPadState& st, u8 out) {
    if (out <= XB_Y) st.buttons = static_cast<u16>(st.buttons | (1u << out));
    else if (out == XB_LT) st.leftTrigger = 255u;
    else if (out == XB_RT) st.rightTrigger = 255u;
}

u32 TakeCombos(const Combo* c, u32 buttons, HidPadState& st) {
    for (; c->a != 0xFFu; ++c) {
        const u32 mask = NB_BIT(c->a) | NB_BIT(c->b);
        if ((buttons & mask) == mask) {
            Out(st, c->out);
            buttons &= ~mask;
        }
    }
    return buttons;
}

void RunRules(const Rule* r, u32 buttons, HidPadState& st) {
    for (; r->nb != 0xFFu; ++r) if (buttons & NB_BIT(r->nb)) Out(st, r->out);
}

// Tumbado, con la punta a la izquierda: lo que el mando llama arriba es la izquierda.
u16 DpadOf(u32 b, bool sideways) {
    u16 out = 0u;
    if (sideways) {
        if (b & NB_BIT(NB_WM_RIGHT)) out |= 1u << XB_UP;
        if (b & NB_BIT(NB_WM_LEFT))  out |= 1u << XB_DOWN;
        if (b & NB_BIT(NB_WM_UP))    out |= 1u << XB_LEFT;
        if (b & NB_BIT(NB_WM_DOWN))  out |= 1u << XB_RIGHT;
    } else {
        out = static_cast<u16>(b & 0x0Fu);  // NB_WM_* va en el orden de XInput
    }
    return static_cast<u16>(out | ((b >> NB_UP) & 0x0Fu));
}

u8 HatOf(u16 dpad) {
    static const u8 k[16] = { 0xFFu, 0u, 4u, 0xFFu, 6u, 7u, 5u, 6u, 2u, 1u, 3u, 2u, 0xFFu, 0u, 4u, 0xFFu };
    return k[dpad & kDpad];
}

// Numeros de boton fijos de los mandos sin descriptor (RAW_* de hid_parse.cpp).
u32 RawOf(const HidPadState& st) {
    static const u8 kBit[13] = { 0xFFu, 0xFFu, 0xFFu, 0xFFu, 9u, 8u, 10u, 11u, 4u, 5u, 14u, 0xFFu, 0u };
    u32 raw = 0u;
    for (int i = 0; i < 13; ++i) if (kBit[i] != 0xFFu && (st.buttons & (1u << i))) raw |= 1u << kBit[i];
    raw |= static_cast<u32>((st.buttons >> 13) & 7u) << 1;
    if (st.leftTrigger >= 128u) raw |= 1u << 6;
    if (st.rightTrigger >= 128u) raw |= 1u << 7;
    return raw;
}

short UndoDeadzone(short v, u16 dead) {
    if (v > -600 && v < 600) return 0;
    const int a = v < 0 ? -v : v;
    const int r = dead + a * (32767 - dead) / 32767;
    return static_cast<short>(v < 0 ? -r : r);
}

void Sticks(const NativePad& n, u16 dead, HidPadState& st) {
    st.leftX = UndoDeadzone(n.lx, dead);
    st.leftY = UndoDeadzone(n.ly, dead);
    st.rightX = UndoDeadzone(n.rx, dead);
    st.rightY = UndoDeadzone(n.ry, dead);
}

void Clear(HidPadState& st) {
    const u32 raw = st.rawButtons;
    const u8 batt = st.battery;
    memset(&st, 0, sizeof(st));
    st.rawButtons = raw;
    st.battery = batt;
    st.valid = 1u;
}

// ---- Copia para la API: dos memorias por slot. El lector usa la ultima publicada, asi
// que un escritor desalojado a medias no lo detiene. ----

struct Shared {
    volatile LONG index;    // publicaciones; la valida es la (index & 1)
    NativePad copy[2];
};
const int kSources = 2;
const int kSlots = 8;
Shared g_shared[kSources][kSlots];
volatile LONG g_updates = 0;

} // namespace

void PadModes_Init(const char* appsDir) {
#ifdef _XBOX
    if (!g_lockInit) {
        InitializeCriticalSection(&g_lock);
        g_lockInit = true;
    }
#endif
    Guard guard;
    Defaults();
    InterlockedExchange(&g_dirty, 0);
    g_dir[0] = '\0';
    if (appsDir && appsDir[0]) {
        _snprintf(g_dir, sizeof(g_dir) - 1u, "%s", appsDir);
        g_dir[sizeof(g_dir) - 1u] = '\0';
        char path[300];
        _snprintf(path, sizeof(path) - 1u, "%s\\pad_modes.ini", g_dir);
        path[sizeof(path) - 1u] = '\0';
        FILE* f = fopen(path, "r");
        if (!f) {
            strcpy(strrchr(path, '.'), ".bak");
            f = fopen(path, "r");
        }
        if (f) {
            char line[96];
            while (fgets(line, sizeof(line), f)) ParseLine(line);
            fclose(f);
        }
    }
    Refresh();
}

void PadModes_Reset() {
    Guard guard;
    Defaults();
    InterlockedExchange(&g_dirty, 1);
    Refresh();
}

void PadModes_SetTitle(u32 titleId) {
    Guard guard;
    InterlockedExchange(&g_title, static_cast<LONG>(titleId));
    Refresh();
}

u32 PadModes_GetTitle() { return static_cast<u32>(InterlockedCompareExchange(&g_title, 0, 0)); }

u32 PadModes_GetOption(int opt) { return (opt >= 0 && opt < PADOPT_COUNT) ? Opt(opt) : 0u; }

bool PadModes_SetOption(int opt, u32 value) {
    if (opt < 0 || opt >= PADOPT_COUNT || !ValidOpt(opt, value)) return false;
    Guard guard;
    if (InterlockedExchange(&g_opt[opt], static_cast<LONG>(value)) != static_cast<LONG>(value)) {
        InterlockedExchange(&g_dirty, 1);
        Refresh();
    }
    return true;
}

u32 PadModes_GetTitleMode(u32 titleId) {
    Guard guard;
    const int i = FindTitle(titleId);
    return i >= 0 ? g_titles[i].mode : static_cast<u32>(PADMODE_AUTO);
}

bool PadModes_SetTitleMode(u32 titleId, u32 mode) {
    if (titleId == 0u || mode >= PADMODE_COUNT) return false;
    Guard guard;
    if (!PutTitle(titleId, mode)) return false;
    InterlockedExchange(&g_dirty, 1);
    Refresh();
    return true;
}

bool PadModes_ConsumeDirty() { return InterlockedExchange(&g_dirty, 0) != 0; }

bool PadModes_Save() {
    if (!g_dir[0]) return false;
    TitleMode titles[PADMODES_MAX_TITLES];
    int count;
    {
        Guard guard;
        count = g_titleCount;
        memcpy(titles, g_titles, sizeof(titles));
    }
    char ini[300], tmp[300], bak[300];
    _snprintf(ini, sizeof(ini) - 1u, "%s\\pad_modes.ini", g_dir); ini[sizeof(ini) - 1u] = '\0';
    _snprintf(tmp, sizeof(tmp) - 1u, "%s\\pad_modes.tmp", g_dir); tmp[sizeof(tmp) - 1u] = '\0';
    _snprintf(bak, sizeof(bak) - 1u, "%s\\pad_modes.bak", g_dir); bak[sizeof(bak) - 1u] = '\0';
    FILE* f = fopen(tmp, "w");
    if (!f) return false;
    bool ok = true;
    for (int i = 0; i < PADOPT_COUNT; ++i) {
        ok = fprintf(f, "%s=%u\n", kOptKeys[i], static_cast<unsigned>(Opt(i))) > 0 && ok;
    }
    for (int i = 0; i < count; ++i) {
        ok = fprintf(f, "title.%08X=%u\n", static_cast<unsigned>(titles[i].titleId),
                     static_cast<unsigned>(titles[i].mode)) > 0 && ok;
    }
    ok = (fclose(f) == 0) && ok;
    if (!ok) return false;
    remove(bak);
    rename(ini, bak);
    return rename(tmp, ini) == 0;
}

u32 PadModes_ActiveProfile() { return static_cast<u32>(InterlockedCompareExchange(&g_profile, 0, 0)); }

const char* PadModes_ProfileName(u32 profile) {
    return (profile >= 1u && profile <= kProfileCount) ? kProfiles[profile - 1u].name : "";
}

u32 PadModes_ProfileTitle(u32 profile) {
    return (profile >= 1u && profile <= kProfileCount) ? kProfiles[profile - 1u].titleId : 0u;
}

bool PadModes_ApplyWii(const NativePad& n, WiiMotion& m, u32 now, HidPadState& st) {
    const u32 active = PadModes_ActiveProfile();
    const Profile* p = active ? &kProfiles[active - 1u] : NULL;
    const bool classic = n.kind == NATIVE_WIIU_PRO || n.ext == WII_EXT_CLASSIC || n.ext == WII_EXT_CLASSIC_PRO;
    const bool bare = n.kind == NATIVE_WII && (n.ext == WII_EXT_NONE || n.ext == WII_EXT_OTHER);
    const u32 ori = Opt(PADOPT_ORIENTATION);
    const bool sideways = bare && (ori == PADORI_HORIZONTAL ||
                                   (ori == PADORI_AUTO && p != NULL && p->autoHorizontal != 0u));

    // En modo Xbox, el mando de pie y el Nunchuk salen como siempre.
    if (classic || sideways) {
        HidPadState x;
        memset(&x, 0, sizeof(x));
        x.buttons = DpadOf(n.buttons, sideways);
        x.hat = HatOf(x.buttons);
        if (classic) {
            RunRules(kXboxClassic, n.buttons, x);
            x.leftX = n.lx; x.leftY = n.ly; x.rightX = n.rx; x.rightY = n.ry;
            if (n.kind == NATIVE_WII) { // los botones del propio mando siguen valiendo
                x.buttons = static_cast<u16>(x.buttons | (st.buttons & ~kDpad));
            }
        } else {
            RunRules(kXboxHorizontal, n.buttons, x);
            x.leftX = static_cast<short>((x.buttons & 4u) ? -30000 : (x.buttons & 8u) ? 30000 : 0);
            x.leftY = static_cast<short>((x.buttons & 2u) ? -30000 : (x.buttons & 1u) ? 30000 : 0);
        }
        x.rawButtons = RawOf(x);
        x.battery = st.battery;
        x.valid = 1u;
        st = x;
    }

    if (p) {
        Clear(st);
        const u32 b = TakeCombos(p->combos, n.buttons, st);
        const Rule* rules = classic ? p->classic : sideways ? p->horizontal : p->vertical;
        st.buttons = static_cast<u16>(st.buttons | DpadOf(b, sideways));
        st.hat = HatOf(st.buttons);
        RunRules(rules, b, st);
        if (classic) {
            // Gatillo analogico del Classic, por debajo del pulsador del fondo.
            if (st.leftTrigger == 0u) st.leftTrigger = (n.lt > p->gcTriggerMax) ? p->gcTriggerMax : n.lt;
            if (st.rightTrigger == 0u) st.rightTrigger = (n.rt > p->gcTriggerMax) ? p->gcTriggerMax : n.rt;
        }
        Sticks(n, p->deadzone, st);
    }

    if (n.flags & NATIVE_HAS_ACCEL) {
        const int level = static_cast<int>(Opt(PADOPT_SHAKE_LEVEL));
        const u32 user = Opt(PADOPT_SHAKE);
        u8 out = user ? static_cast<u8>(user - 1u) : static_cast<u8>(XB_NONE);
        u8 out2 = out;
        if (p) {
            const bool on = Opt(PADOPT_EMU_SHAKE) != 0u && !classic;
            out = on ? p->shake : static_cast<u8>(XB_NONE);
            out2 = on ? p->nunchukShake : static_cast<u8>(XB_NONE);
        }
        if (out != XB_NONE && WiiMotion_Shake(m, 0, n.accelMg, level, now)) Out(st, out);
        if (out2 != XB_NONE && (n.flags & NATIVE_HAS_EXT_ACCEL) &&
            WiiMotion_Shake(m, 1, n.extAccelMg, level, now)) Out(st, out2);

        const u32 tilt = Opt(PADOPT_TILT);
        if (tilt != PADTILT_OFF && !classic) {
            short x = 0, y = 0;
            WiiMotion_Tilt(m, n.accelMg, sideways, tilt == PADTILT_INVERTED, x, y);
            if (p) { st.rightX = x; st.rightY = y; }                // puntero del emulador
            else if (n.ext == WII_EXT_NUNCHUK) { st.rightX = x; st.rightY = y; }
            else if (x != 0 || y != 0) { st.leftX = x; st.leftY = y; }
        }
    }
    return p != NULL;
}

bool PadModes_ApplyGc(const NativePad& n, HidPadState& st) {
    const u32 active = PadModes_ActiveProfile();
    if (active == 0u) return false;
    const Profile& p = kProfiles[active - 1u];
    Clear(st);
    const u32 b = TakeCombos(p.combos, n.buttons, st);
    st.buttons = static_cast<u16>(st.buttons | DpadOf(b & ~0x0Fu, false));
    st.hat = HatOf(st.buttons);
    RunRules(p.gamecube, b, st);
    st.leftTrigger = (n.lt > p.gcTriggerMax) ? p.gcTriggerMax : n.lt;
    st.rightTrigger = (n.rt > p.gcTriggerMax) ? p.gcTriggerMax : n.rt;
    if (n.buttons & NB_BIT(NB_L)) st.leftTrigger = 255u;
    if (n.buttons & NB_BIT(NB_R)) st.rightTrigger = 255u;
    Sticks(n, p.deadzone, st);
    return true;
}

void PadModes_Publish(u8 source, u32 slot, const NativePad& n) {
    if (source < 1u || source > kSources || slot >= kSlots) return;
    Shared& s = g_shared[source - 1u][slot];
    const LONG next = s.index + 1;
    s.copy[next & 1] = n;
    PADMODES_SYNC();
    InterlockedExchange(&s.index, next);
    PADMODES_SYNC();    // la siguiente copia no puede adelantarse a este indice
    InterlockedIncrement(&g_updates);
}

void PadModes_Clear(u8 source, u32 slot) {
    NativePad n;
    memset(&n, 0, sizeof(n));
    PadModes_Publish(source, slot, n);
}

bool PadModes_ReadNative(u8 source, u32 slot, NativePad& out) {
    memset(&out, 0, sizeof(out));
    if (source < 1u || source > kSources || slot >= kSlots) return false;
    const Shared& s = g_shared[source - 1u][slot];
    for (int i = 0; i < 16; ++i) {
        const LONG at = s.index;
        PADMODES_SYNC();
        out = s.copy[at & 1];
        PADMODES_SYNC();
        if (s.index == at) return out.kind != NATIVE_NONE;
    }
    memset(&out, 0, sizeof(out));
    return false;
}

u32 PadModes_FillApi(AnyLinkEmuPads* out, u32 size, const u8 playerOf[2][8]) {
    if (!out || size < sizeof(AnyLinkEmuPads) || size > 0x1000u) return 0u;
    if (out->structSize < sizeof(AnyLinkEmuPads) || out->version == 0u) return 0u;
    AnyLinkEmuPads t;
    memset(&t, 0, sizeof(t));
    t.magic = ANYLINK_EMU_MAGIC;
    t.structSize = static_cast<unsigned int>(sizeof(t));
    t.version = ANYLINK_EMU_VERSION;
    t.updates = static_cast<unsigned int>(InterlockedCompareExchange(&g_updates, 0, 0));
    for (int s = 0; s < kSources; ++s) {
        for (int i = 0; i < kSlots; ++i) {
            const u8 pl = playerOf[s][i];
            NativePad n;
            if (pl >= ANYLINK_EMU_PLAYERS || t.pad[pl].kind != 0u ||
                !PadModes_ReadNative(static_cast<u8>(s + 1), static_cast<u32>(i), n)) continue;
            AnyLinkEmuPad& d = t.pad[pl];
            d.kind = n.kind;
            d.ext = n.ext;
            d.flags = n.flags;
            d.buttons = n.buttons;
            d.lx = n.lx; d.ly = n.ly; d.rx = n.rx; d.ry = n.ry;
            d.lt = n.lt; d.rt = n.rt;
            d.battery = n.battery;
            memcpy(d.accelRaw, n.accelRaw, sizeof(d.accelRaw));
            memcpy(d.extAccelRaw, n.extAccelRaw, sizeof(d.extAccelRaw));
            memcpy(d.accelMg, n.accelMg, sizeof(d.accelMg));
            memcpy(d.extAccelMg, n.extAccelMg, sizeof(d.extAccelMg));
        }
    }
    memcpy(out, &t, sizeof(t));
    return 1u;
}
