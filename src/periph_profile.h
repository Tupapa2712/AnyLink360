// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ---------------------------------------------------------------------------
// Fase 6: calibracion y mapeo de volantes, pedales, guitarras y baterias.
// Logica pura (sin XDK): la usan el plugin, el Manager y las pruebas host.
// ---------------------------------------------------------------------------

#include <stdio.h>
#include <string.h>

#include "anylink_ipc.h"
#include "hid_device_class_policy.h"

static const int PERIPH_MAX_PROFILES = 32;
static const u8 PERIPH_CLASS_AUTO = 0u;       // cls: 1..5 = HidDevClass + 1
static const u8 PERIPH_CLUTCH_NONE = 0u;      // 1 = LY, 2 = RX, 3 = RY
static const int PERIPH_DEADZONE_MAX = 50;    // %
static const int PERIPH_SENS_MIN = 25;        // %
static const int PERIPH_SENS_MAX = 300;       // %

static inline void Periph_ProfileDefaults(AnyLinkPeriphProfile& p) {
    memset(&p, 0, sizeof(p));
    p.sensitivity = 100u;
}

static inline void Periph_ProfileSanitize(AnyLinkPeriphProfile& p) {
    if (p.cls > HID_CLASS_COUNT) p.cls = PERIPH_CLASS_AUTO;
    if (p.clutchOut > 3u) p.clutchOut = PERIPH_CLUTCH_NONE;
    if (p.deadzone > PERIPH_DEADZONE_MAX) p.deadzone = PERIPH_DEADZONE_MAX;
    if (p.sensitivity < PERIPH_SENS_MIN || p.sensitivity > PERIPH_SENS_MAX) p.sensitivity = 100u;
    if (p.gearUp > 32u) p.gearUp = 0u;
    if (p.gearDown > 32u) p.gearDown = 0u;
    for (int r = 0; r < ANYLINK_PERIPH_ROLES; ++r) {
        AnyLinkPeriphAxis& a = p.axis[r];
        bool ok = a.src >= 1u && a.src <= HID_AXIS_COUNT && a.minV != a.maxV;
        if (ok && r == ANYLINK_PERIPH_STEER) ok = a.minV < a.center && a.center < a.maxV;
        if (!ok) memset(&a, 0, sizeof(a));
    }
}

static inline int Periph_Find(const AnyLinkPeriphProfile* t, int count, u16 vid, u16 pid, u32 titleId) {
    for (int i = 0; i < count; ++i) {
        if (t[i].vid == vid && t[i].pid == pid && t[i].titleId == titleId) return i;
    }
    return -1;
}

// Perfil del juego actual; si no hay, el general del dispositivo (titleId 0).
static inline int Periph_FindActive(const AnyLinkPeriphProfile* t, int count, u16 vid, u16 pid, u32 titleId) {
    const int i = (titleId != 0u) ? Periph_Find(t, count, vid, pid, titleId) : -1;
    return (i >= 0) ? i : Periph_Find(t, count, vid, pid, 0u);
}

static inline bool Periph_Upsert(AnyLinkPeriphProfile* t, int& count, const AnyLinkPeriphProfile& in) {
    AnyLinkPeriphProfile p = in;
    Periph_ProfileSanitize(p);
    if (p.vid == 0u && p.pid == 0u) return false;
    int i = Periph_Find(t, count, p.vid, p.pid, p.titleId);
    if (i < 0) {
        if (count >= PERIPH_MAX_PROFILES) return false;
        i = count++;
    }
    t[i] = p;
    return true;
}

static inline bool Periph_Remove(AnyLinkPeriphProfile* t, int& count, u16 vid, u16 pid, u32 titleId) {
    const int i = Periph_Find(t, count, vid, pid, titleId);
    if (i < 0) return false;
    for (int j = i; j + 1 < count; ++j) t[j] = t[j + 1];
    --count;
    return true;
}

static inline u8 Periph_EffectiveClass(u8 detected, const AnyLinkPeriphProfile* p) {
    if (p && p->cls >= 1u && p->cls <= HID_CLASS_COUNT) return static_cast<u8>(p->cls - 1u);
    return detected;
}

// ---- texto de periph.ini ----

static inline int Periph_FormatLine(const AnyLinkPeriphProfile& p, char* out, int cap) {
    const AnyLinkPeriphAxis* a = p.axis;
    const int n = _snprintf(out, cap - 1,
        "p=%04X,%04X,%08X,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%u,%d,%d,%d,%u,%d,%d,%d,%u,%d,%d,%d\n",
        static_cast<unsigned>(p.vid), static_cast<unsigned>(p.pid), static_cast<unsigned>(p.titleId),
        static_cast<unsigned>(p.cls), static_cast<unsigned>(p.clutchOut),
        static_cast<unsigned>(p.deadzone), static_cast<unsigned>(p.sensitivity),
        static_cast<unsigned>(p.gearUp), static_cast<unsigned>(p.gearDown),
        static_cast<unsigned>(a[0].src), a[0].minV, a[0].center, a[0].maxV,
        static_cast<unsigned>(a[1].src), a[1].minV, a[1].center, a[1].maxV,
        static_cast<unsigned>(a[2].src), a[2].minV, a[2].center, a[2].maxV,
        static_cast<unsigned>(a[3].src), a[3].minV, a[3].center, a[3].maxV);
    out[cap - 1] = '\0';
    return n;
}

static inline bool Periph_ParseLine(const char* line, AnyLinkPeriphProfile& out) {
    unsigned vid = 0, pid = 0, title = 0, v[6], src[4];
    int mn[4], ct[4], mx[4];
    if (!line || sscanf(line,
            "p=%x,%x,%x,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%u,%d,%d,%d,%u,%d,%d,%d,%u,%d,%d,%d",
            &vid, &pid, &title, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5],
            &src[0], &mn[0], &ct[0], &mx[0], &src[1], &mn[1], &ct[1], &mx[1],
            &src[2], &mn[2], &ct[2], &mx[2], &src[3], &mn[3], &ct[3], &mx[3]) != 25) {
        return false;
    }
    if (vid > 0xFFFFu || pid > 0xFFFFu) return false;
    Periph_ProfileDefaults(out);
    out.vid = static_cast<unsigned short>(vid);
    out.pid = static_cast<unsigned short>(pid);
    out.titleId = title;
    out.cls = static_cast<unsigned char>(v[0] > 255u ? 0u : v[0]);
    out.clutchOut = static_cast<unsigned char>(v[1] > 255u ? 0u : v[1]);
    out.deadzone = static_cast<unsigned char>(v[2] > 255u ? 255u : v[2]);
    out.sensitivity = static_cast<unsigned short>(v[3] > 0xFFFFu ? 100u : v[3]);
    out.gearUp = static_cast<unsigned char>(v[4] > 255u ? 0u : v[4]);
    out.gearDown = static_cast<unsigned char>(v[5] > 255u ? 0u : v[5]);
    for (int r = 0; r < ANYLINK_PERIPH_ROLES; ++r) {
        out.axis[r].src = static_cast<unsigned char>(src[r] > 255u ? 0u : src[r]);
        out.axis[r].minV = mn[r];
        out.axis[r].center = ct[r];
        out.axis[r].maxV = mx[r];
    }
    Periph_ProfileSanitize(out);
    return true;
}

// ---- escalado ----

// Volante: min/centro/max, zona muerta alrededor del centro y sensibilidad.
static inline short Periph_ScaleSteer(int v, int lo, int center, int hi, int deadzone, int sens) {
    if (lo >= center || center >= hi) return 0;
    const bool right = v >= center;
    double t = right ? static_cast<double>(v - center) / (hi - center)
                     : static_cast<double>(center - v) / (center - lo);
    const double dz = deadzone / 100.0;
    if (t <= dz) return 0;
    t = (t - dz) / (1.0 - dz) * (sens / 100.0);
    if (t > 1.0) t = 1.0;
    return static_cast<short>(right ? t * 32767.0 : -t * 32767.0);
}

// Pedal: rest = suelto, full = a fondo (full < rest si esta invertido).
static inline u8 Periph_ScalePedal(int v, int rest, int full, int deadzone) {
    if (rest == full) return 0;
    double t = static_cast<double>(v - rest) / (full - rest);
    const double dz = deadzone / 100.0;
    if (t <= dz) return 0;
    t = (t - dz) / (1.0 - dz);
    if (t > 1.0) t = 1.0;
    return static_cast<u8>(t * 255.0 + 0.5);
}

static inline bool Periph_HasAxis(const HidAxes& ax, int a) {
    return a >= 0 && a < HID_AXIS_COUNT && (ax.mask & (1u << a)) != 0u;
}

// Ajusta el estado ya decodificado segun la clase y el perfil (p puede ser
// NULL). Un GAMEPAD no se toca nunca.
static inline void Periph_ApplyToPad(u8 cls, const AnyLinkPeriphProfile* p, const HidAxes& ax,
                                     HidPadState& pad) {
    if (cls == HID_CLASS_GUITAR) {
        // Igual que el modo guitarra global: stick izquierdo anulado.
        pad.leftX = 0;
        pad.leftY = 0;
        return;
    }
    if (cls != HID_CLASS_WHEEL && cls != HID_CLASS_PEDALS) return;

    bool custom = false;
    if (p) {
        for (int r = 0; r < ANYLINK_PERIPH_ROLES; ++r) custom = custom || p->axis[r].src != 0u;
    }
    if (custom) {
        // Los ejes sin calibrar que el decodificador mandaba a un stick sobran.
        pad.leftY = 0;
        pad.rightX = 0;
        pad.rightY = 0;
        if (cls == HID_CLASS_PEDALS) pad.leftX = 0;
    }
    const int dz = p ? p->deadzone : 0;
    const int sens = p ? p->sensitivity : 100;

    if (cls == HID_CLASS_WHEEL) {
        if (p && p->axis[ANYLINK_PERIPH_STEER].src != 0u) {
            const AnyLinkPeriphAxis& s = p->axis[ANYLINK_PERIPH_STEER];
            if (Periph_HasAxis(ax, s.src - 1)) {
                pad.leftX = Periph_ScaleSteer(ax.value[s.src - 1], s.minV, s.center, s.maxV, dz, sens);
            }
        } else if (Periph_HasAxis(ax, HID_AXIS_STEERING)) {
            const int lo = ax.lo[HID_AXIS_STEERING], hi = ax.hi[HID_AXIS_STEERING];
            pad.leftX = Periph_ScaleSteer(ax.value[HID_AXIS_STEERING], lo, lo + (hi - lo + 1) / 2, hi, dz, sens);
        }
    }

    // Acelerador -> gatillo derecho; freno -> gatillo izquierdo. Sin calibrar
    // se deja lo que ya hizo el decodificador (usos Simulation).
    for (int r = ANYLINK_PERIPH_ACCEL; r <= ANYLINK_PERIPH_BRAKE; ++r) {
        if (!p || p->axis[r].src == 0u) continue;
        const AnyLinkPeriphAxis& a = p->axis[r];
        const u8 v = Periph_HasAxis(ax, a.src - 1) ? Periph_ScalePedal(ax.value[a.src - 1], a.minV, a.maxV, dz) : 0u;
        if (r == ANYLINK_PERIPH_ACCEL) pad.rightTrigger = v;
        else pad.leftTrigger = v;
    }

    // Embrague: ninguno por defecto.
    if (p && p->clutchOut != PERIPH_CLUTCH_NONE) {
        const AnyLinkPeriphAxis& c = p->axis[ANYLINK_PERIPH_CLUTCH];
        int a = -1, rest = 0, full = 0;
        if (c.src != 0u) {
            a = c.src - 1; rest = c.minV; full = c.maxV;
        } else if (Periph_HasAxis(ax, HID_AXIS_CLUTCH)) {
            a = HID_AXIS_CLUTCH; rest = ax.lo[a]; full = ax.hi[a];
        }
        if (Periph_HasAxis(ax, a)) {
            const short v = static_cast<short>(Periph_ScalePedal(ax.value[a], rest, full, dz) * 32767 / 255);
            if (p->clutchOut == 1u) pad.leftY = v;
            else if (p->clutchOut == 2u) pad.rightX = v;
            else pad.rightY = v;
        }
    }

    // Palanca: el boton fisico elegido activa RB (subir) o LB (bajar).
    if (p) {
        const bool up = p->gearUp != 0u && (pad.rawButtons & (1u << (p->gearUp - 1u))) != 0u;
        const bool down = p->gearDown != 0u && (pad.rawButtons & (1u << (p->gearDown - 1u))) != 0u;
        if (up || down) pad.buttons = static_cast<u16>(pad.buttons & ~HID_PAD_GUIDE_BIT);
        if (up) pad.buttons = static_cast<u16>(pad.buttons | 0x0200u);
        if (down) pad.buttons = static_cast<u16>(pad.buttons | 0x0100u);
    }
}

// ---- asistente de calibracion (lo ejecuta el Manager) ----

struct PeriphCapture {
    unsigned int mask;
    int rest[HID_AXIS_COUNT];
    int minV[HID_AXIS_COUNT];
    int maxV[HID_AXIS_COUNT];
    int range[HID_AXIS_COUNT];
};

// Postura de reposo: volante centrado o pedal suelto.
static inline void PeriphCapture_Begin(PeriphCapture& c, unsigned int mask, const int* raw,
                                       const int* lo, const int* hi) {
    memset(&c, 0, sizeof(c));
    c.mask = mask;
    for (int i = 0; i < HID_AXIS_COUNT; ++i) {
        c.rest[i] = c.minV[i] = c.maxV[i] = raw[i];
        c.range[i] = hi[i] - lo[i];
    }
}

static inline void PeriphCapture_Sample(PeriphCapture& c, unsigned int mask, const int* raw) {
    for (int i = 0; i < HID_AXIS_COUNT; ++i) {
        if (!(c.mask & mask & (1u << i))) continue;
        if (raw[i] < c.minV[i]) c.minV[i] = raw[i];
        if (raw[i] > c.maxV[i]) c.maxV[i] = raw[i];
    }
}

// Elige el eje que mas se movio. Falso si ninguno recorrio lo suficiente (un
// cuarto del rango en pedales; un octavo a cada lado en el volante).
static inline bool PeriphCapture_Finish(const PeriphCapture& c, bool steering, AnyLinkPeriphAxis& out) {
    int best = -1;
    double bestTravel = 0.0;
    for (int i = 0; i < HID_AXIS_COUNT; ++i) {
        if (!(c.mask & (1u << i)) || c.range[i] <= 0) continue;
        const int left = c.rest[i] - c.minV[i];
        const int right = c.maxV[i] - c.rest[i];
        double travel;
        if (steering) {
            const int side = left < right ? left : right;
            if (side * 8 < c.range[i]) continue;
            travel = static_cast<double>(c.maxV[i] - c.minV[i]) / c.range[i];
        } else {
            const int far1 = left > right ? left : right;
            if (far1 * 4 < c.range[i]) continue;
            travel = static_cast<double>(far1) / c.range[i];
        }
        if (travel > bestTravel) { bestTravel = travel; best = i; }
    }
    if (best < 0) return false;
    out.src = static_cast<unsigned char>(best + 1);
    if (steering) {
        out.minV = c.minV[best];
        out.center = c.rest[best];
        out.maxV = c.maxV[best];
    } else {
        const bool up = c.maxV[best] - c.rest[best] >= c.rest[best] - c.minV[best];
        out.minV = c.rest[best];
        out.center = c.rest[best];
        out.maxV = up ? c.maxV[best] : c.minV[best];
    }
    return true;
}
