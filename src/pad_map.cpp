// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_map.h"
#include "hid_device_class_policy.h"
#include "logger.h"
#include "pad_modes.h"
#include "pad_types_sdl.h"
#include "remap.h"
#include "sys_mem.h"
#include "title_profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#pragma optimize("s", on)
#else
#include <windows.h>
#endif

namespace {

const u16 kTargetBits[PT_LTRIGGER] = {
    0x1000u, 0x2000u, 0x4000u, 0x8000u, 0x0010u, 0x0020u, 0x0400u, 0x0001u, 0x0002u, 0x0004u, 0x0008u,
    0x0100u, 0x0200u, 0x0040u, 0x0080u
};
// Bateria de 360: el color mas 0x0080 (parche) o 0x0200 (platillo); los platillos amarillo
// y azul llevan ademas arriba y abajo de la cruceta.
const u16 kDrumBits[PT_COUNT - PT_DRUM_RED] = {
    0x2080u, 0x8080u, 0x4080u, 0x1080u, 0x8201u, 0x4202u, 0x1200u
};

u16 TargetBits(int t) {
    if (t < PT_LTRIGGER) return kTargetBits[t];
    return t >= PT_DRUM_RED ? kDrumBits[t - PT_DRUM_RED] : static_cast<u16>(0u);
}

// ---- Evaluacion ----

struct Inputs {
    u32 raw;
    u8 hat;     // bits 0 arriba, 1 derecha, 2 abajo, 3 izquierda
    const HidAxes* axes;
};

u8 HatBits(u8 hat) {
    static const u8 k[8] = { 1u, 3u, 2u, 6u, 4u, 12u, 8u, 9u };
    return hat < 8u ? k[hat] : 0u;
}

// button N tal como lo nombran los .cfg.
u32 RawFor(const HidDeviceInfo& info, const HidPadState& st) {
    u32 raw = st.rawButtons;
    // Home y Back de la pagina Consumer: botones 31 y 30 si el mando no los tiene. Home
    // comparte el bit 14 con el boton 15, asi que donde ese boton existe se separa.
    if (info.buttonCount <= 30u) {
        if (st.consumer & 1u) raw |= 1u << 31;
        if (st.consumer & 2u) raw |= 1u << 30;
        if ((st.consumer & 1u) && info.buttonCount >= 15u) raw &= ~HID_RAW_HOME_BIT;
    }
    // Con los bits de XInput, el 14 es X y la guia ya esta en el 10.
    if (st.rawOrder == HID_RAW_ORDER_XINPUT && !(st.buttons & 0x4000u)) raw &= ~HID_RAW_HOME_BIT;
    return raw;
}

void ButtonOutput(const HidDeviceInfo& info, const HidPadState& st, int b, u16& bits, u8& lt, u8& rt) {
    static const u16 kGip[16] = { 0u, 0u, 0x0010u, 0x0020u, 0x1000u, 0x2000u, 0x4000u, 0x8000u,
                                  0x0001u, 0x0002u, 0x0004u, 0x0008u, 0x0100u, 0x0200u, 0x0040u, 0x0080u };
    if (st.rawOrder == HID_RAW_ORDER_OWN) { Hid_ButtonOutput(info, b, bits, lt, rt); return; }
    lt = rt = 0u;
    bits = b > 15 ? static_cast<u16>(0u)
                  : st.rawOrder == HID_RAW_ORDER_GIP ? kGip[b] : static_cast<u16>(1u << b);
}

// 0..32767
int Level(u8 src, const Inputs& in) {
    if (src == 0u) return 0;
    if (src <= 32u) return (in.raw & (1u << (src - 1u))) ? 32767 : 0;
    if (src < PSRC_AXIS) return (in.hat & (1u << (src & 3u))) ? 32767 : 0;
    const int axis = (src - PSRC_AXIS) >> 2;
    const int part = src & 3;
    if (axis >= HID_AXIS_COUNT || !(in.axes->mask & (1u << axis))) return 0;
    const __int64 lo = in.axes->lo[axis];
    const __int64 hi = in.axes->hi[axis];
    __int64 v = in.axes->value[axis];
    if (hi <= lo) return 0;
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    if (part == PSRC_FULL) return static_cast<int>((v - lo) * 32767 / (hi - lo));
    if (part == PSRC_FULL_INV) return static_cast<int>((hi - v) * 32767 / (hi - lo));
    // Mismo centro que ScaleCentered en hid_parse.cpp.
    const __int64 center = (lo + hi) / 2;
    const __int64 half = (hi - lo) / 2;
    if (half <= 0) return 0;
    const __int64 d = (part == PSRC_POS) ? v - center : center - v;
    if (d <= 0) return 0;
    return d >= half ? 32767 : static_cast<int>(d * 32767 / half);
}

int RuleLevel(const PadRule& r, const Inputs& in) {
    const int a = Level(r.src[0], in);
    if (r.src[1] == 0u) return a;
    const int b = Level(r.src[1], in);
    return a < b ? a : b;
}

const int kPressed = 16384;

} // namespace

void PadMap_AxesFromPad(const HidPadState& st, HidAxes& out) {
    // Como en HID: la Y crece hacia abajo.
    const int v[6] = { st.leftX, -static_cast<int>(st.leftY), st.rightX, -static_cast<int>(st.rightY),
                       st.leftTrigger, st.rightTrigger };
    memset(&out, 0, sizeof(out));
    out.mask = 0x3Fu;
    for (int i = 0; i < 6; ++i) {
        out.value[i] = v[i];
        out.lo[i] = i < 4 ? -32767 : 0;
        out.hi[i] = i < 4 ? 32767 : 255;
    }
}

void PadMap_Eval(const PadMap& m, const HidDeviceInfo& info, const HidAxes& axes, HidPadState& st) {
    Inputs in;
    in.raw = RawFor(info, st);
    in.hat = HatBits(st.hat);
    in.axes = &axes;

    int level[PT_COUNT];
    bool named[PT_COUNT];
    memset(level, 0, sizeof(level));
    memset(named, 0, sizeof(named));

    // Primero las combinaciones: mientras una esta pulsada, sus botones no cuentan solos.
    u32 usedRaw = 0u;
    u8 usedHat = 0u;
    for (int i = 0; i < m.count; ++i) {
        const PadRule& r = m.rule[i];
        if (r.src[1] == 0u) continue;
        const int v = RuleLevel(r, in);
        named[r.target] = true;
        if (v > level[r.target]) level[r.target] = v;
        if (v < kPressed) continue;
        for (int k = 0; k < 2; ++k) {
            if (r.src[k] <= 32u) usedRaw |= 1u << (r.src[k] - 1u);
            else if (r.src[k] < PSRC_AXIS) usedHat = static_cast<u8>(usedHat | (1u << (r.src[k] & 3u)));
        }
    }
    in.raw &= ~usedRaw;
    in.hat = static_cast<u8>(in.hat & ~usedHat);
    for (int i = 0; i < m.count; ++i) {
        const PadRule& r = m.rule[i];
        if (r.src[1] != 0u) continue;
        named[r.target] = true;
        const int v = Level(r.src[0], in);
        if (v > level[r.target]) level[r.target] = v;
    }

    // Lo que el parser ya habia puesto por los botones de una combinacion.
    for (int b = 0; b < 32 && usedRaw != 0u; ++b) {
        if (!(usedRaw & (1u << b))) continue;
        u16 bits; u8 lt, rt;
        ButtonOutput(info, st, b, bits, lt, rt);
        st.buttons = static_cast<u16>(st.buttons & ~bits);
        if (lt) st.leftTrigger = 0u;
        if (rt) st.rightTrigger = 0u;
    }
    static const u8 kHatOut[4] = { PT_UP, PT_RIGHT, PT_DOWN, PT_LEFT };
    for (int h = 0; h < 4; ++h) {
        if (usedHat & (1u << h)) st.buttons = static_cast<u16>(st.buttons & ~kTargetBits[kHatOut[h]]);
    }

    // Primero se sueltan todos y luego se pulsan: varias entradas pueden dar el mismo bit.
    u16 off = 0u, on = 0u;
    for (int t = 0; t < PT_COUNT; ++t) {
        if (!named[t] && !m.complete) continue;
        const u16 bits = TargetBits(t);
        off = static_cast<u16>(off | bits);
        if (level[t] >= kPressed) on = static_cast<u16>(on | bits);
        if (t == PT_LTRIGGER) st.leftTrigger = static_cast<u8>(level[t] >> 7);
        if (t == PT_RTRIGGER) st.rightTrigger = static_cast<u8>(level[t] >> 7);
    }
    st.buttons = static_cast<u16>((st.buttons & ~off) | on);
    short* const axis[4] = { &st.leftX, &st.leftY, &st.rightX, &st.rightY };
    static const u8 kNeg[4] = { PT_LS_LEFT, PT_LS_DOWN, PT_RS_LEFT, PT_RS_DOWN };
    static const u8 kPos[4] = { PT_LS_RIGHT, PT_LS_UP, PT_RS_RIGHT, PT_RS_UP };
    for (int a = 0; a < 4; ++a) {
        if (named[kNeg[a]] || named[kPos[a]] || m.complete) {
            *axis[a] = static_cast<short>(level[kPos[a]] - level[kNeg[a]]);
        }
    }
    PadMap_Shape(m, st);
    if (named[PT_WHAMMY]) st.rightX = static_cast<short>(level[PT_WHAMMY] * 65535 / 32767 - 32768);
}

// ---- Base conocida ----

bool PadBase_Eligible(const HidDeviceInfo& info, u8& axisMask) {
    axisMask = 0u;
    HidProfile prof;
    if (info.kind != HID_KIND_GAMEPAD || info.family != HID_FAMILY_GENERIC || info.fieldCount == 0u) return false;
    if (info.protocol != HID_PROTO_GENERIC || info.vid == 0u) return false;
    // Los que AnyLink ya conoce, por perfil, por la tabla de SDL o por un orden propio.
    if (Hid_LookupProfile(info.vid, info.pid, prof) || PadType_Lookup(info.vid, info.pid) != PADT_UNKNOWN) return false;
    if (info.vid == 0x0079u || info.vid == 0x0810u) return false;
    if (HidClass_Detect(info) != HID_CLASS_GAMEPAD) return false;

    int reportId = -1, hats = 0;
    u32 buttons = 0u;
    for (int i = 0; i < info.fieldCount && i < HID_MAX_FIELDS; ++i) {
        const HidField& f = info.fields[i];
        if (f.reportType != 0u || (f.flags & HID_FIELD_CONSTANT)) continue;
        if (f.usagePage >= 0xFF00u) continue;       // DirectInput no lo enumera como control
        if (f.flags & (HID_FIELD_RELATIVE | HID_FIELD_ARRAY)) return false;
        if (reportId >= 0 && reportId != f.reportId) return false;
        reportId = f.reportId;
        if (f.usagePage == 0x09u) {
            if (f.usage < 1u || f.usage > 32u || (buttons & (1u << (f.usage - 1u)))) return false;
            buttons |= 1u << (f.usage - 1u);
        } else if (f.usagePage == 0x01u && f.usage >= 0x30u && f.usage <= 0x36u) {
            const u8 bit = static_cast<u8>(1u << (f.usage - 0x30u));
            if (axisMask & bit) return false;       // dos ejes iguales: orden incierto
            axisMask = static_cast<u8>(axisMask | bit);
        } else if (f.usagePage == 0x01u && f.usage == 0x39u) {
            if (++hats > 1) return false;
        } else {
            return false;
        }
    }
    // Boton n de SDL = usage n+1 solo si no hay huecos.
    return buttons != 0u && (buttons & (buttons + 1u)) == 0u;
}

namespace {

u32 Crc32(u32 crc, const u8* p, size_t n) {
    crc = ~crc;
    while (n--) {
        crc ^= *p++;
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

u32 Be32(const u8* p) {
    return (static_cast<u32>(p[0]) << 24) | (static_cast<u32>(p[1]) << 16) | (static_cast<u32>(p[2]) << 8) | p[3];
}

bool Add(PadMap& m, int target, u8 a, u8 b) {
    if (m.count >= PADMAP_MAX_RULES) return false;
    PadRule& r = m.rule[m.count++];
    r.target = static_cast<u8>(target);
    r.src[0] = a;
    r.src[1] = b;
    return true;
}

} // namespace

bool PadBase_Convert(const u8* rec, int buttons, bool hasHat, u8 axisMask, PadMap& out) {
    memset(&out, 0, sizeof(out));
    u8 order[8];
    int axes = 0;
    for (int i = 0; i < 7; ++i) if (axisMask & (1u << i)) order[axes++] = static_cast<u8>(i);
    for (int t = 0; t < PADBASE_RECORD - 5; ++t) {
        u8 s = rec[4 + t];
        if (s == 0u) continue;
        if (s <= 32u) {
            if (s > buttons) return false;
        } else if (s >= PSRC_HAT && s < PSRC_HAT + 4u) {
            if (!hasHat) return false;
        } else if (s >= PSRC_AXIS) {
            const int k = (s - PSRC_AXIS) >> 2;
            if (k >= axes) return false;
            s = static_cast<u8>(PSRC_AXIS + order[k] * 4 + (s & 3u));
        } else {
            return false;
        }
        Add(out, t, s, 0u);
    }
    out.complete = 1u;
    return out.count != 0u;
}

// Cabecera: "APDB", version, tamano de registro, cantidad (16 bits), CRC32 de los
// registros. Todo en big-endian. Los registros van por VID:PID.
PadBaseResult PadBase_Find(const char* path, u16 vid, u16 pid, int buttons, bool hasHat, u8 axisMask,
                           PadMap& out) {
    memset(&out, 0, sizeof(out));
    FILE* f = fopen(path, "rb");
    if (!f) return PADBASE_ABSENT;
    u8 h[12];
    u8 buf[PADBASE_RECORD * 32];
    u8 found[PADBASE_RECORD];
    bool have = false;
    bool good = fread(h, 1u, sizeof(h), f) == sizeof(h) && memcmp(h, "APDB", 4u) == 0 &&
                h[4] == 1u && h[5] == PADBASE_RECORD;
    u32 left = good ? ((static_cast<u32>(h[6]) << 8) | h[7]) : 0u;
    u32 crc = 0u;
    while (good && left != 0u) {
        const u32 n = left > 32u ? 32u : left;
        if (fread(buf, PADBASE_RECORD, n, f) != n) { good = false; break; }
        crc = Crc32(crc, buf, n * PADBASE_RECORD);
        for (u32 i = 0u; i < n; ++i) {
            const u8* r = buf + i * PADBASE_RECORD;
            if (((r[0] << 8) | r[1]) == vid && ((r[2] << 8) | r[3]) == pid) {
                memcpy(found, r, sizeof(found));
                have = true;
            }
        }
        left -= n;
    }
    if (good && (crc != Be32(h + 8) || fgetc(f) != EOF)) good = false;
    fclose(f);
    if (!good) return PADBASE_BAD;
    if (!have) return PADBASE_UNKNOWN_PAD;
    if (PadBase_Convert(found, buttons, hasHat, axisMask, out)) return PADBASE_OK;
    memset(&out, 0, sizeof(out));
    return PADBASE_NO_FIT;
}

// ---- Estado del plugin ----

namespace {

struct Slot {
    u8 used;
    u8 pending;         // el hilo principal tiene que buscar su mapeo
    u8 source;          // ANYLINK_PADMAP_*
    u8 active;          // hay algo que aplicar
    u8 family, fieldCount, buttons, hasHat;
    u8 eligible, axisMask;
    u8 fileKind;        // 0 ninguno, 1 mando, 2 mando y transporte, 3 con distintivo
    u16 vid, pid, tag;
    u32 gen;
    HidAxes axes;
    PadMap map;
};

const int kSeenMax = 128;

struct State {
    Slot slot[PADMAP_SOURCES][PADMAP_SLOTS];
    u32 seen[kSeenMax];
    int seenCount;
    u32 events;         // mandos nuevos con mapeo automatico
    u16 eventVid, eventPid;
    u32 titleId;
    u32 profile;
    u32 knownBase;
    int watch;          // (origen-1)*8+slot del mando que mira el Manager; -1 ninguno
    u32 watchTick;
    AnyLinkPadLive live;
    char dir[260];
    char text[PADMAP_TEXT_MAX + 1];     // solo con el candado de archivos
};

State* g_st = NULL;
volatile LONG g_active = 0;
CRITICAL_SECTION g_lock;    // slots: hilos de entrada
CRITICAL_SECTION g_files;   // archivos y text: hilo principal e IPC
bool g_lockInit = false;

struct Guard {
    CRITICAL_SECTION* c;
    explicit Guard(CRITICAL_SECTION& x) : c(&x) { EnterCriticalSection(c); }
    ~Guard() { LeaveCriticalSection(c); }
};

const char* const kTransport[PADMAP_SOURCES] = { "usb", "bt", "ble" };

void FilePath(char* out, size_t cap, int s, const Slot& p, int kind, const char* ext) {
    int n = _snprintf(out, cap - 1u, "%s\\mappings\\%04X_%04X", g_st->dir,
                      static_cast<unsigned>(p.vid), static_cast<unsigned>(p.pid));
    if (n > 0 && kind >= 2) n += _snprintf(out + n, cap - 1u - n, "_%s", kTransport[s]);
    if (n > 0 && kind >= 3) n += _snprintf(out + n, cap - 1u - n, "_%04X", static_cast<unsigned>(p.tag));
    if (n > 0) _snprintf(out + n, cap - 1u - n, "%s", ext);
    out[cap - 1u] = '\0';
}

// Lee un archivo de texto en g_st->text. -1 = no existe o no cabe.
int ReadText(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    const size_t n = fread(g_st->text, 1u, PADMAP_TEXT_MAX + 1u, f);
    fclose(f);
    if (n > PADMAP_TEXT_MAX) return -1;
    g_st->text[n] = '\0';
    return static_cast<int>(n);
}

int ReadUserFile(int s, const Slot& p, int& kind) {
    char path[340];
    // Sin VID (algunos Bluetooth) solo vale el archivo de ese mando.
    for (kind = p.tag ? 3 : 2; kind >= (p.vid ? 1 : 3); --kind) {
        FilePath(path, sizeof(path), s, p, kind, ".cfg");
        int n = ReadText(path);
        if (n < 0) {        // corte entre borrar y renombrar
            FilePath(path, sizeof(path), s, p, kind, ".bak");
            n = ReadText(path);
        }
        if (n >= 0) return n;
    }
    kind = 0;
    return -1;
}

bool NativeNintendo(const Slot& p) {
    return p.family == HID_FAMILY_WII_REMOTE || p.family == HID_FAMILY_GAMECUBE;
}

void LoadSeen() {
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\mappings\\seen.txt", g_st->dir);
    path[sizeof(path) - 1u] = '\0';
    g_st->seenCount = 0;
    if (ReadText(path) <= 0) return;
    const char* p = g_st->text;
    while (*p && g_st->seenCount < kSeenMax) {
        char* e;
        const u32 v = strtoul(p, &e, 16);
        if (e == p) break;
        g_st->seen[g_st->seenCount++] = v;
        p = e;
    }
}

void MakeDir() {
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\mappings", g_st->dir);
    path[sizeof(path) - 1u] = '\0';
    CreateDirectoryA(path, NULL);
}

// true la primera vez que se ve este modelo.
bool MarkSeen(u32 key) {
    for (int i = 0; i < g_st->seenCount; ++i) if (g_st->seen[i] == key) return false;
    if (g_st->seenCount >= kSeenMax) return false;
    g_st->seen[g_st->seenCount++] = key;
    MakeDir();
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\mappings\\seen.txt", g_st->dir);
    path[sizeof(path) - 1u] = '\0';
    FILE* f = fopen(path, "a");
    if (f) {
        fprintf(f, "%08X\n", static_cast<unsigned>(key));
        fclose(f);
    }
    return true;
}

bool WriteText(int s, const Slot& p, int kind, const char* text, u32 len) {
    char path[340], tmp[340], bak[340];
    MakeDir();
    FilePath(path, sizeof(path), s, p, kind, ".cfg");
    FilePath(tmp, sizeof(tmp), s, p, kind, ".tmp");
    FilePath(bak, sizeof(bak), s, p, kind, ".bak");
    FILE* f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(text, 1u, len, f) == len;
    ok = (fflush(f) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { remove(tmp); return false; }
    remove(bak);
    rename(path, bak);
    if (rename(tmp, path) != 0) { rename(bak, path); return false; }
    remove(bak);
    return true;
}

// only: 0 = los tres alcances.
void DeleteFiles(int s, const Slot& p, int only) {
    static const char* const kExt[3] = { ".cfg", ".bak", ".tmp" };
    char path[340];
    for (int kind = 1; kind <= 3; ++kind) {
        if ((kind == 3 && p.tag == 0u) || (only != 0 && kind != only)) continue;
        for (int e = 0; e < 3; ++e) {
            FilePath(path, sizeof(path), s, p, kind, kExt[e]);
            remove(path);
        }
    }
}

void Reload(Slot& p) {
    p.pending = 1u;
    ++p.gen;
}

} // namespace

void PadMap_Init(const char* appsDir) {
    if (!g_lockInit) {
        InitializeCriticalSection(&g_lock);
        InitializeCriticalSection(&g_files);
        g_lockInit = true;
    }
    if (!g_st) {
        State* s = static_cast<State*>(SysMem_Alloc(sizeof(State)));
        if (!s) return;     // sin memoria: el parser de siempre
        memset(s, 0, sizeof(*s));
        s->watch = -1;
        g_st = s;
    }
    Guard files(g_files);
    _snprintf(g_st->dir, sizeof(g_st->dir) - 1u, "%s", appsDir ? appsDir : "");
    g_st->dir[sizeof(g_st->dir) - 1u] = '\0';
    if (g_st->dir[0]) LoadSeen();
    {
        Guard guard(g_lock);
        for (int s = 0; s < PADMAP_SOURCES; ++s) for (int i = 0; i < PADMAP_SLOTS; ++i) Reload(g_st->slot[s][i]);
    }
    InterlockedExchange(&g_active, g_st->dir[0] ? 1 : 0);
}

namespace {

const u32 kWatchMs = 2000u;     // sin preguntas durante este tiempo se deja de guardar

void LivePad(const HidDeviceInfo& info, const HidPadState& st, const HidAxes& axes, bool fromDescriptor) {
    AnyLinkPadLive& v = g_st->live;
    ++v.reports;
    v.rawButtons = RawFor(info, st);
    v.hat = HatBits(st.hat);
    v.axisMask = axes.mask;
    memcpy(v.axisValue, axes.value, sizeof(v.axisValue));
    memcpy(v.axisLo, axes.lo, sizeof(v.axisLo));
    memcpy(v.axisHi, axes.hi, sizeof(v.axisHi));
    v.rawAxes = fromDescriptor ? 1u : 0u;
    v.buttonCount = info.buttonCount;
    v.brand = info.brand;
    v.model = info.model;
    v.protocol = info.protocol;
    v.family = info.family;
    v.hidClass = HidClass_Detect(info);
}

// Los sticks con el mapeo pero sin zona muerta, curva ni sentido, y esos ajustes aparte: con
// eso el Manager ensena como quedaria un perfil que los cambie.
void LiveBare(const PadMap& map, const HidDeviceInfo& info, const HidAxes& axes, HidPadState st) {
    PadMap m = map;
    AnyLinkPadLive& v = g_st->live;
    for (int i = 0; i < 2; ++i) {
        v.shape[i] = m.deadzone[i];
        v.shape[2 + i] = m.curve[i];
        m.deadzone[i] = m.curve[i] = 0u;
    }
    v.shape[4] = m.invert;
    m.invert = 0u;
    PadMap_Eval(m, info, axes, st);
    v.bare[0] = st.leftX;
    v.bare[1] = st.leftY;
    v.bare[2] = st.rightX;
    v.bare[3] = st.rightY;
}

void LiveMapped(const HidPadState& st) {
    AnyLinkPadLive& v = g_st->live;
    v.mappedButtons = st.buttons;
    v.leftTrigger = st.leftTrigger;
    v.rightTrigger = st.rightTrigger;
    v.leftX = st.leftX;
    v.leftY = st.leftY;
    v.rightX = st.rightX;
    v.rightY = st.rightY;
}

} // namespace

u16 PadMap_MacTag(const u8 mac[6]) {
    u32 any = 0u;
    for (int i = 0; i < 6; ++i) any |= mac[i];
    if (any == 0u) return 0u;
    const u32 c = Crc32(0u, mac, 6u);
    const u16 t = static_cast<u16>((c >> 16) ^ c);
    return t ? t : 1u;
}

void PadMap_Apply(u8 source, u32 index, u16 tag, const HidDeviceInfo& info, const u8* rep, u16 len,
                  HidPadState& st, const PadTweaks* over) {
    if (InterlockedCompareExchange(&g_active, 0, 0) == 0) return;
    if (source < 1u || source > PADMAP_SOURCES || index >= PADMAP_SLOTS || !st.valid) return;
    Guard guard(g_lock);
    Slot& p = g_st->slot[source - 1u][index];
    if (!p.used || p.vid != info.vid || p.pid != info.pid || p.tag != tag || p.family != info.family ||
        p.fieldCount != info.fieldCount) {
        const u32 gen = p.gen;
        memset(&p, 0, sizeof(p));
        p.gen = gen;
        p.used = 1u;
        p.vid = info.vid;
        p.pid = info.pid;
        p.tag = tag;
        p.family = info.family;
        p.fieldCount = info.fieldCount;
        p.buttons = info.buttonCount;
        p.eligible = PadBase_Eligible(info, p.axisMask) ? 1u : 0u;
        for (int i = 0; i < info.fieldCount && i < HID_MAX_FIELDS; ++i) {
            const HidField& f = info.fields[i];
            if (f.reportType == 0u && f.usagePage == 0x01u && (f.usage == 0x39u || (f.usage >= 0x90u && f.usage <= 0x93u))) p.hasHat = 1u;
        }
        Reload(p);
    }
    const bool watched = g_st->watch == static_cast<int>((source - 1u) * PADMAP_SLOTS + index) &&
                         GetTickCount() - g_st->watchTick < kWatchMs;
    if (!p.active && !watched && !over) return;
    // Por BLE el mapa del mando no siempre es el que se uso para leerlo.
    if (source != 3u && p.family == HID_FAMILY_GENERIC && p.fieldCount != 0u) Hid_ReadAxes(info, rep, len, p.axes);
    HidAxes own;
    const HidAxes* axes = &p.axes;
    if (p.axes.mask == 0u) {
        PadMap_AxesFromPad(st, own);
        axes = &own;
    }
    if (watched) {
        LivePad(info, st, *axes, axes == &p.axes);
        LiveBare(p.map, info, *axes, st);
    }
    if (p.active || over) {
        PadMap m = p.map;       // vacio si no hay mapeo
        if (over) TitleProfile_ShapeMap(*over, m);
        PadMap_Eval(m, info, *axes, st);
    }
    if (watched) LiveMapped(st);
}

bool PadMap_Tick(char name[24]) {
    if (InterlockedCompareExchange(&g_active, 0, 0) == 0) return false;
    const u32 title = PadModes_GetTitle();
    const u32 profile = PadModes_ActiveProfile();
    // Quien ya arreglo su mando con el remapeo de siempre no recibe otro mapeo por debajo.
    const u32 base = Remap_IsCustom() ? 0u : PadModes_GetOption(PADOPT_KNOWN_BASE);
    bool notice = false;
    Guard files(g_files);
    {
        Guard guard(g_lock);
        const bool titleNew = title != g_st->titleId;
        const bool modeNew = profile != g_st->profile;
        const bool baseNew = base != g_st->knownBase;
        g_st->titleId = title;
        g_st->profile = profile;
        g_st->knownBase = base;
        for (int s = 0; s < PADMAP_SOURCES; ++s) {
            for (int i = 0; i < PADMAP_SLOTS; ++i) {
                Slot& p = g_st->slot[s][i];
                if (p.used && ((p.fileKind != 0u && (titleNew || (modeNew && NativeNintendo(p)))) ||
                               (baseNew && p.eligible))) Reload(p);
            }
        }
    }
    for (int s = 0; s < PADMAP_SOURCES; ++s) {
        for (int i = 0; i < PADMAP_SLOTS; ++i) {
            Slot& live = g_st->slot[s][i];
            Slot p;
            {
                Guard guard(g_lock);
                if (!live.used || !live.pending) continue;
                p = live;
            }
            PadMap map;
            memset(&map, 0, sizeof(map));
            u8 source = ANYLINK_PADMAP_PARSER;
            int kind = 0;
            const int n = ReadUserFile(s, p, kind);
            if (n >= 0) {
                // En modo Emulador manda su perfil; del usuario solo cuenta lo de ese juego.
                const int errors = PadMap_Parse(g_st->text, static_cast<u32>(n), title,
                                                profile != 0u && NativeNintendo(p), map);
                if (errors != 0) {
                    LogError("[MAPEO] %04X:%04X: %d lineas de su archivo no se entienden; se ignoran.",
                             static_cast<unsigned>(p.vid), static_cast<unsigned>(p.pid), errors);
                }
                if (!PadMap_IsEmpty(map)) source = map.title ? ANYLINK_PADMAP_USER_TITLE : ANYLINK_PADMAP_USER;
            }
            if (source == ANYLINK_PADMAP_PARSER && p.eligible && base != 0u) {
                char path[300];
                _snprintf(path, sizeof(path) - 1u, "%s\\pads.db", g_st->dir);
                path[sizeof(path) - 1u] = '\0';
                const PadBaseResult r = PadBase_Find(path, p.vid, p.pid, p.buttons, p.hasHat != 0u, p.axisMask, map);
                if (r == PADBASE_OK) source = ANYLINK_PADMAP_BASE;
                else if (r == PADBASE_BAD) LogError("[MAPEO] pads.db danado o de otra version; no se usa.");
            }
            {
                Guard guard(g_lock);
                if (live.gen != p.gen) continue;    // cambio mientras se leia: otra vuelta
                live.map = map;
                live.source = source;
                live.fileKind = static_cast<u8>(kind);
                live.active = source != ANYLINK_PADMAP_PARSER ? 1u : 0u;
                live.pending = 0u;
            }
            static const char* const kNames[4] = { "parser", "base conocida", "usuario", "usuario, este juego" };
            LogInfo("[MAPEO] %s %d %04X:%04X: %s.", kTransport[s], i, static_cast<unsigned>(p.vid),
                    static_cast<unsigned>(p.pid), kNames[source]);
            const bool fresh = p.vid != 0u && MarkSeen((static_cast<u32>(p.vid) << 16) | p.pid);
            if (fresh && source == ANYLINK_PADMAP_BASE) {
                ++g_st->events;
                g_st->eventVid = p.vid;
                g_st->eventPid = p.pid;
                if (PadModes_GetOption(PADOPT_NOTICE) != 0u) {
                    _snprintf(name, 23u, "%04X:%04X", static_cast<unsigned>(p.vid), static_cast<unsigned>(p.pid));
                    name[23] = '\0';
                    notice = true;
                }
            }
        }
    }
    return notice;
}

void PadMap_Reset() {
    if (!g_st || !g_st->dir[0]) return;
    Guard files(g_files);
    char path[340];
    _snprintf(path, sizeof(path) - 1u, "%s\\mappings\\*", g_st->dir);
    path[sizeof(path) - 1u] = '\0';
    WIN32_FIND_DATAA fd;
    const HANDLE h = FindFirstFileA(path, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const char* dot = strrchr(fd.cFileName, '.');
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !dot) continue;
            if (strcmp(dot, ".cfg") != 0 && strcmp(dot, ".bak") != 0 && strcmp(dot, ".tmp") != 0) continue;
            _snprintf(path, sizeof(path) - 1u, "%s\\mappings\\%s", g_st->dir, fd.cFileName);
            path[sizeof(path) - 1u] = '\0';
            remove(path);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    Guard guard(g_lock);
    for (int s = 0; s < PADMAP_SOURCES; ++s) for (int i = 0; i < PADMAP_SLOTS; ++i) Reload(g_st->slot[s][i]);
}

u32 PadMap_Ipc(u32 op, u32 arg, const u8 playerOf[24], AnyLinkPadMapInfo* io) {
    if (!io || io->magic != ANYLINK_PADMAP_REQUEST_MAGIC || io->structSize < sizeof(AnyLinkPadMapInfo)) return 0u;
    if (op == ANYLINK_PADMAP_SET_OPTION) return PadModes_SetOption(static_cast<int>(arg), io->value) ? 1u : 0u;
    if (op == ANYLINK_PADMAP_SET_TITLE_MODE) return PadModes_SetTitleMode(arg, io->value) ? 1u : 0u;
    if (op > ANYLINK_PADMAP_WRITE && op != ANYLINK_PADMAP_LIVE) return 0u;

    int count = 0, s = 0, i = 0;
    Slot p;
    memset(&p, 0, sizeof(p));
    if (g_st) {
        Guard guard(g_lock);
        for (int n = 0; n < PADMAP_SOURCES * PADMAP_SLOTS; ++n) {
            const Slot& q = g_st->slot[n / PADMAP_SLOTS][n % PADMAP_SLOTS];
            if (!q.used || playerOf[n] == 0xFFu) continue;
            if (count++ == static_cast<int>(arg)) {
                p = q;
                s = n / PADMAP_SLOTS;
                i = n % PADMAP_SLOTS;
            }
        }
    }

    if (op == ANYLINK_PADMAP_QUERY) {
        const u32 askTitle = io->value;
        memset(io, 0, sizeof(*io));
        io->magic = ANYLINK_PADMAP_MAGIC;
        io->structSize = static_cast<unsigned int>(sizeof(*io));
        io->count = static_cast<unsigned int>(count);
        for (int o = 0; o < PADOPT_COUNT && o < ANYLINK_PADMAP_OPTIONS; ++o) io->option[o] = PadModes_GetOption(o);
        io->titleId = PadModes_GetTitle();
        io->titleMode = PadModes_GetTitleMode(askTitle ? askTitle : io->titleId);
        const u32 profile = PadModes_ActiveProfile();
        io->profile = profile;
        strncpy(io->profileName, PadModes_ProfileName(profile), sizeof(io->profileName) - 1u);
        if (g_st) {
            io->newPads = g_st->events;
            io->newVid = g_st->eventVid;
            io->newPid = g_st->eventPid;
        }
        if (p.used) {
            NativePad n;
            io->vid = p.vid;
            io->pid = p.pid;
            io->transport = static_cast<unsigned int>(s + 1);
            io->slot = static_cast<unsigned int>(i);
            io->player = playerOf[s * PADMAP_SLOTS + i];
            io->tag = p.tag;
            io->source = p.source;
            io->hasFile = p.fileKind;
            if (s < 2 && PadModes_ReadNative(static_cast<u8>(s + 1), static_cast<u32>(i), n)) {
                io->nativeKind = n.kind;
                io->nativeExt = n.ext;
                io->battery = n.battery;
            } else {
                io->battery = 0xFFu;
            }
        }
        return 1u;
    }

    if (!p.used || !g_st) return 0u;
    if (op == ANYLINK_PADMAP_LIVE) {
        AnyLinkPadLive v;
        {
            Guard guard(g_lock);
            const int at = s * PADMAP_SLOTS + i;
            const u32 now = GetTickCount();
            if (g_st->watch != at || now - g_st->watchTick >= kWatchMs) memset(&g_st->live, 0, sizeof(g_st->live));
            g_st->watch = at;
            g_st->watchTick = now;
            v = g_st->live;
        }
        NativePad n;
        v.magic = ANYLINK_PADLIVE_MAGIC;
        v.structSize = static_cast<unsigned int>(sizeof(v));
        v.hasHat = p.hasHat;
        if (s < 2 && PadModes_ReadNative(static_cast<u8>(s + 1), static_cast<u32>(i), n)) v.nativeButtons = n.buttons;
        memcpy(io->text, &v, sizeof(v));
        io->textLen = static_cast<unsigned int>(sizeof(v));
        return 1u;
    }
    if (!g_st->dir[0]) return 0u;
    Guard files(g_files);
    if (op == ANYLINK_PADMAP_READ) {
        int kind = 0;
        const int n = ReadUserFile(s, p, kind);
        if (n < 0 || n >= static_cast<int>(sizeof(io->text))) return 0u;
        memcpy(io->text, g_st->text, static_cast<size_t>(n) + 1u);
        io->textLen = static_cast<unsigned int>(n);
        io->value = static_cast<unsigned int>(kind);
        return 1u;
    }
    if (op == ANYLINK_PADMAP_WRITE) {
        // value: 1 todos los de este modelo, 2 solo por este transporte, 3 solo este mando.
        PadMap check;
        const u32 len = io->textLen;
        const int kind = static_cast<int>(io->value);
        if (len >= sizeof(io->text) || kind < 1 || kind > 3 || (kind == 3 && p.tag == 0u) || (kind < 3 && p.vid == 0u)) return 0u;
        if (PadMap_Parse(io->text, len, io->titleId, false, check) != 0) return 0u;
        if (len == 0u) DeleteFiles(s, p, kind);
        else if (!WriteText(s, p, kind, io->text, len)) return 0u;
    } else {
        DeleteFiles(s, p, 0);
    }
    Guard guard(g_lock);
    for (int k = 0; k < PADMAP_SOURCES; ++k) {
        for (int j = 0; j < PADMAP_SLOTS; ++j) {
            Slot& q = g_st->slot[k][j];
            if (q.used && q.vid == p.vid && q.pid == p.pid) Reload(q);
        }
    }
    return 1u;
}
