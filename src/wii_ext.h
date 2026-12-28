// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Protocolo del Wii Remote y sus extensiones. Logica pura, sin XDK. Datos comprobados en
// WiiBrew (Wiimote y Extension Controllers), hid-wiimote de Linux y SDL_hidapi_wii.c.

#include <string.h>
#include "native_pad.h"
#include "wii_calib.h"

#ifdef _MSC_VER
#pragma optimize("s", on) // pocos cientos de veces por segundo: que ocupe poco
#endif

static inline u8 WiiExt_FromId(const u8* id) {
    bool allFF = true;
    for (int i = 0; i < 6; ++i) if (id[i] != 0xFFu) allFF = false;
    if (allFF) return WII_EXT_NONE;
    if (id[4] == 0x00u && id[5] == 0x00u) return WII_EXT_NUNCHUK;
    // 01 = 6 bits por eje; 03 = 8 bits por eje.
    if ((id[4] == 0x01u || id[4] == 0x03u) && id[5] == 0x01u) {
        return (id[0] == 0x01u) ? WII_EXT_CLASSIC_PRO : WII_EXT_CLASSIC;
    }
    if (id[4] == 0x01u && id[5] == 0x20u) return WII_EXT_WIIU_PRO;
    return WII_EXT_OTHER;
}

// ---- Calibracion ----

struct WiiAccelCal {
    u16 zero[3];
    u16 oneG[3];
};

// Bloque de 10 bytes: X,Y,Z a 0 g (8 bits altos), sus 2 bits bajos, X,Y,Z a 1 g, bits
// bajos, volumen y suma + 0x55. El de los Nunchuk usa los mismos 8 primeros bytes.
static inline bool WiiAccel_ParseCal(const u8* b, WiiAccelCal& out) {
    WiiAccelCal c;
    for (int i = 0; i < 3; ++i) {
        const int sh = 4 - 2 * i;
        c.zero[i] = static_cast<u16>((b[i] << 2) | ((b[3] >> sh) & 3u));
        c.oneG[i] = static_cast<u16>((b[4 + i] << 2) | ((b[7] >> sh) & 3u));
        if (c.zero[i] < 400u || c.zero[i] > 624u) return false;
        if (c.oneG[i] < c.zero[i] + 50u || c.oneG[i] > c.zero[i] + 300u) return false;
    }
    out = c;
    return true;
}

static inline bool WiiAccel_EepromChecksumOk(const u8* b) {
    u8 sum = 0x55u;
    for (int i = 0; i < 9; ++i) sum = static_cast<u8>(sum + b[i]);
    return sum == b[9];
}

static inline void WiiAccel_Defaults(WiiAccelCal& c, bool nunchuk) {
    for (int i = 0; i < 3; ++i) {
        c.zero[i] = 512u;
        c.oneG[i] = static_cast<u16>(nunchuk ? 712u : 616u);
    }
}

static inline short WiiAccel_Mg(u16 raw, const WiiAccelCal& c, int axis) {
    const int range = static_cast<int>(c.oneG[axis]) - static_cast<int>(c.zero[axis]);
    if (range <= 0) return 0;
    return static_cast<short>((static_cast<int>(raw) - static_cast<int>(c.zero[axis])) * 1000 / range);
}

// Centro de un stick aprendido con la primera lectura. Si el usuario lo tenia movido al
// conectar, vale el centro nominal.
struct StickCenter {
    u16 c[4];
    u8 known;
};

static inline void StickCenter_Learn(StickCenter& s, const u16* v, int nominal, int maxOff) {
    if (s.known) return;
    for (int i = 0; i < 4; ++i) {
        const int d = static_cast<int>(v[i]) - nominal;
        s.c[i] = static_cast<u16>((d >= -maxOff && d <= maxOff) ? v[i] : nominal);
    }
    s.known = 1u;
}

static inline short Stick_Scale(int raw, int center, int range, int dead) {
    int d = raw - center;
    const bool neg = d < 0;
    if (neg) d = -d;
    if (d <= dead || range <= dead) return 0;
    int v = (d - dead) * 32767 / (range - dead);
    if (v > 32767) v = 32767;
    return static_cast<short>(neg ? -v : v);
}

// ---- Decodificadores ----

struct WiiCalSet {
    WiiAccelCal accel;
    WiiAccelCal extAccel;
    WiiStickCal nunchuk;
    StickCenter center;     // Classic y Wii U Pro
    u8 hasAccel, hasExtAccel, hasNunchuk;
};

static inline void WiiCalSet_Reset(WiiCalSet& c) {
    memset(&c, 0, sizeof(c));
    WiiAccel_Defaults(c.accel, false);
    WiiAccel_Defaults(c.extAccel, true);
}

static inline void WiiExt_ResetCal(WiiCalSet& c) {
    WiiAccel_Defaults(c.extAccel, true);
    memset(&c.center, 0, sizeof(c.center));
    c.hasExtAccel = 0u;
    c.hasNunchuk = 0u;
}

// Botones comunes del Classic y del Wii U Pro: dos bytes, 0 = pulsado.
static inline u32 WiiClassic_Buttons(u8 a, u8 b) {
    static const u8 kA[8] = { 0xFFu, NB_R, NB_PLUS, NB_HOME, NB_MINUS, NB_L, NB_DOWN, NB_RIGHT };
    static const u8 kB[8] = { NB_UP, NB_LEFT, NB_ZR, NB_X, NB_A, NB_Y, NB_B, NB_ZL };
    u32 out = 0u;
    for (int i = 0; i < 8; ++i) {
        if (kA[i] != 0xFFu && !(a & (1u << i))) out |= NB_BIT(kA[i]);
        if (!(b & (1u << i))) out |= NB_BIT(kB[i]);
    }
    return out;
}

static inline bool WiiExt_AllSame(const u8* e, int n, u8 v) {
    for (int i = 0; i < n; ++i) if (e[i] != v) return false;
    return true;
}

static inline bool WiiNunchuk_Decode(const u8* e, int n, WiiCalSet& c, NativePad& p) {
    if (n < 6 || WiiExt_AllSame(e, 6, 0xFFu) || WiiExt_AllSame(e, 6, 0u)) return false;
    if (!(e[5] & 0x02u)) p.buttons |= NB_BIT(NB_C);
    if (!(e[5] & 0x01u)) p.buttons |= NB_BIT(NB_Z);
    if (c.hasNunchuk) {
        p.lx = WiiCalib_ScaleAxis(e[0], c.nunchuk.xMin, c.nunchuk.xCtr, c.nunchuk.xMax);
        p.ly = WiiCalib_ScaleAxis(e[1], c.nunchuk.yMin, c.nunchuk.yCtr, c.nunchuk.yMax);
    } else {
        p.lx = Stick_Scale(e[0], 128, 100, 6);
        p.ly = Stick_Scale(e[1], 128, 100, 6);
    }
    for (int i = 0; i < 3; ++i) {
        p.extAccelRaw[i] = static_cast<u16>((e[2 + i] << 2) | ((e[5] >> (2 + 2 * i)) & 3u));
        p.extAccelMg[i] = WiiAccel_Mg(p.extAccelRaw[i], c.extAccel, i);
    }
    p.flags |= NATIVE_HAS_EXT_ACCEL;
    if (c.hasExtAccel) p.flags |= NATIVE_EXT_ACCEL_CALIBRATED;
    return true;
}

// wide: formato 03, ocho bytes con ejes de 8 bits.
static inline bool WiiClassic_Decode(const u8* e, int n, bool wide, WiiCalSet& c, NativePad& p) {
    const int need = wide ? 8 : 6;
    if (n < need || WiiExt_AllSame(e, need, 0xFFu) || WiiExt_AllSame(e, need, 0u)) return false;
    u16 v[4];
    if (wide) {
        v[0] = e[0]; v[1] = e[2]; v[2] = e[1]; v[3] = e[3];
        p.lt = e[4];
        p.rt = e[5];
        p.buttons |= WiiClassic_Buttons(e[6], e[7]);
    } else {
        // Todo a la escala de 8 bits, para que centro y margenes sean los mismos.
        const int rx = ((e[0] >> 3) & 0x18) | ((e[1] >> 5) & 0x06) | ((e[2] >> 7) & 0x01);
        const int lt = ((e[2] >> 2) & 0x18) | ((e[3] >> 5) & 0x07);
        v[0] = static_cast<u16>((e[0] & 0x3F) << 2);
        v[1] = static_cast<u16>((e[1] & 0x3F) << 2);
        v[2] = static_cast<u16>(rx << 3);
        v[3] = static_cast<u16>((e[2] & 0x1F) << 3);
        p.lt = static_cast<u8>(lt * 255 / 31);
        p.rt = static_cast<u8>((e[3] & 0x1F) * 255 / 31);
        p.buttons |= WiiClassic_Buttons(e[4], e[5]);
    }
    StickCenter_Learn(c.center, v, 128, 28);
    p.lx = Stick_Scale(v[0], c.center.c[0], 92, 10);
    p.ly = Stick_Scale(v[1], c.center.c[1], 92, 10);
    p.rx = Stick_Scale(v[2], c.center.c[2], 84, 10);
    p.ry = Stick_Scale(v[3], c.center.c[3], 84, 10);
    // El recorrido del gatillo termina en un pulsador; el Classic Pro solo tiene este.
    if (p.buttons & NB_BIT(NB_L)) p.lt = 255u;
    else if (p.lt < 24u) p.lt = 0u;
    if (p.buttons & NB_BIT(NB_R)) p.rt = 255u;
    else if (p.rt < 24u) p.rt = 0u;
    return true;
}

static inline bool WiiUPro_Decode(const u8* e, int n, WiiCalSet& c, NativePad& p) {
    if (n < 11 || WiiExt_AllSame(e, 11, 0xFFu) || WiiExt_AllSame(e, 11, 0u)) return false;
    u16 v[4]; // LX, LY, RX, RY: en el informe van LX, RX, LY, RY
    v[0] = static_cast<u16>(e[0] | ((e[1] & 0x0F) << 8));
    v[2] = static_cast<u16>(e[2] | ((e[3] & 0x0F) << 8));
    v[1] = static_cast<u16>(e[4] | ((e[5] & 0x0F) << 8));
    v[3] = static_cast<u16>(e[6] | ((e[7] & 0x0F) << 8));
    StickCenter_Learn(c.center, v, 2048, 500);
    p.lx = Stick_Scale(v[0], c.center.c[0], 1000, 100);
    p.ly = Stick_Scale(v[1], c.center.c[1], 1000, 100);
    p.rx = Stick_Scale(v[2], c.center.c[2], 1000, 100);
    p.ry = Stick_Scale(v[3], c.center.c[3], 1000, 100);
    p.buttons |= WiiClassic_Buttons(e[8], e[9]);
    if (!(e[10] & 0x02u)) p.buttons |= NB_BIT(NB_L3);
    if (!(e[10] & 0x01u)) p.buttons |= NB_BIT(NB_R3);
    const u8 level = static_cast<u8>((e[10] >> 4) & 7u);
    static const u8 kPct[5] = { 3u, 10u, 40u, 70u, 100u };
    p.battery = kPct[level > 4u ? 4u : level];
    return true;
}

static inline u32 WiiRemote_Buttons(u8 b1, u8 b2) {
    static const u8 k1[5] = { NB_WM_LEFT, NB_WM_RIGHT, NB_WM_DOWN, NB_WM_UP, NB_WM_PLUS };
    static const u8 k2[5] = { NB_WM_2, NB_WM_1, NB_WM_B, NB_WM_A, NB_WM_MINUS };
    u32 out = 0u;
    for (int i = 0; i < 5; ++i) {
        if (b1 & (1u << i)) out |= NB_BIT(k1[i]);
        if (b2 & (1u << i)) out |= NB_BIT(k2[i]);
    }
    if (b2 & 0x80u) out |= NB_BIT(NB_WM_HOME);
    return out;
}

// Informes de datos 0x30-0x37 y 0x3D. false: no es de datos o esta truncado.
static inline bool WiiNative_Decode(const u8* r, u16 len, u8 ext, bool wide, WiiCalSet& c, NativePad& p) {
    memset(&p, 0, sizeof(p));
    p.battery = 0xFFu;
    p.ext = ext;
    if (!r || len < 3u) return false;
    const u8 id = r[0];
    if (id == 0x3Du) {
        if (ext != WII_EXT_WIIU_PRO) return false;
        p.kind = NATIVE_WIIU_PRO;
        return WiiUPro_Decode(r + 1, static_cast<int>(len) - 1, c, p);
    }
    if (id < 0x30u || id > 0x37u) return false;
    p.kind = NATIVE_WII;
    p.buttons = WiiRemote_Buttons(r[1], r[2]);
    if ((id == 0x31u || id == 0x33u || id == 0x35u || id == 0x37u) && len >= 6u) {
        p.accelRaw[0] = static_cast<u16>((r[3] << 2) | ((r[1] >> 5) & 3u));
        p.accelRaw[1] = static_cast<u16>((r[4] << 2) | ((r[2] >> 4) & 2u));
        p.accelRaw[2] = static_cast<u16>((r[5] << 2) | ((r[2] >> 5) & 2u));
        for (int i = 0; i < 3; ++i) p.accelMg[i] = WiiAccel_Mg(p.accelRaw[i], c.accel, i);
        p.flags |= NATIVE_HAS_ACCEL;
        if (c.hasAccel) p.flags |= NATIVE_ACCEL_CALIBRATED;
    }
    int off = 0, n = 0;
    if (id == 0x32u) { off = 3; n = 8; }
    if (id == 0x34u) { off = 3; n = 19; }
    if (id == 0x35u) { off = 6; n = 16; }
    if (n == 0) return true;
    if (static_cast<int>(len) < off + n) n = static_cast<int>(len) - off;
    if (ext == WII_EXT_NUNCHUK) WiiNunchuk_Decode(r + off, n, c, p);
    else if (ext == WII_EXT_CLASSIC || ext == WII_EXT_CLASSIC_PRO) WiiClassic_Decode(r + off, n, wide, c, p);
    return true;
}

// ---- Movimiento ----

struct WiiMotion {
    u32 shakeUntil[2];     // mando y Nunchuk
    u8 shaking[2];
    short tilt[2];         // filtradas
};

static const u32 kWiiShakeHoldMs = 150u;

// level 1 (suave) .. 3 (fuerte). Entra por encima del umbral, sigue mientras no baje de
// 1,4 g y dura al menos kWiiShakeHoldMs, para que el juego llegue a verlo.
static inline bool WiiMotion_Shake(WiiMotion& m, int which, const short* mg, int level, u32 now) {
    static const int kOn[4] = { 2200, 1800, 2200, 2800 };
    const int on = kOn[level & 3];
    int sq = 0; // en centesimas de g, para que quepa en 32 bits
    for (int i = 0; i < 3; ++i) sq += (mg[i] / 10) * (mg[i] / 10);
    const bool hard = sq > (on / 10) * (on / 10);
    const bool soft = sq > 140 * 140;
    if (hard || (m.shaking[which] && soft)) {
        m.shaking[which] = 1u;
        m.shakeUntil[which] = now + kWiiShakeHoldMs;
    } else if (m.shaking[which] && static_cast<int>(now - m.shakeUntil[which]) >= 0) {
        m.shaking[which] = 0u;
    }
    return m.shaking[which] != 0u;
}

// Inclinacion a stick. X positiva sale por la izquierda del mando e Y por la base; en
// horizontal (la punta a la izquierda) el volante es el eje largo.
static inline void WiiMotion_Tilt(WiiMotion& m, const short* mg, bool sideways, bool invert,
                                  short& outX, short& outY) {
    int want[2];
    want[0] = sideways ? -mg[1] : mg[0];
    want[1] = sideways ? mg[0] : mg[1];
    short out[2];
    for (int i = 0; i < 2; ++i) {
        if (want[i] > 1000) want[i] = 1000;
        if (want[i] < -1000) want[i] = -1000;
        m.tilt[i] = static_cast<short>(m.tilt[i] + (want[i] - m.tilt[i]) / 4);
        int v = Stick_Scale(m.tilt[i], 0, 700, 170);
        if (invert) v = -v;
        out[i] = static_cast<short>(v);
    }
    outX = out[0];
    outY = out[1];
}

// ---- Enlace: identificar la extension, calibrar y rearmar los informes ----

enum WiiStep {
    WII_STEP_IDLE = 0,
    WII_STEP_INIT1,     // 0x55 -> 0xA400F0
    WII_STEP_INIT2,     // 0x00 -> 0xA400FB
    WII_STEP_ID,        // lee 0xA400FA
    WII_STEP_EXTCAL,    // lee 0xA40020 (Nunchuk)
    WII_STEP_ACCEL,     // lee 0x0016 de la EEPROM
    WII_STEP_STATUS,    // pide 0x15
    WII_STEP_MODE       // 0x12
};

struct WiiLink {
    u8 ext;
    u8 wide;
    u8 step;
    u8 waiting;     // enviado, a la espera de respuesta
    u8 tries;
    u8 modeDirty;
    u8 accelAsked;
    u8 battery;     // 0..100, 0xFF = no se sabe
    u8 plugged;     // ultimo bit de extension: 0, 1 o 0xFF
    u8 pro;         // Wii U Pro por nombre
    u8 idTries;     // identificaciones fallidas desde que se conecto
    u32 atMs;       // no enviar antes de / enviado en
    u32 statusMs;
};

static const u32 kWiiReplyMs = 700u;
static const u32 kWiiStatusEveryMs = 600000u;

static inline void WiiLink_Begin(WiiLink& l, bool pro, u32 now) {
    memset(&l, 0, sizeof(l));
    l.battery = 0xFFu;
    l.plugged = 0xFFu;
    l.pro = pro ? 1u : 0u;
    l.ext = static_cast<u8>(pro ? WII_EXT_WIIU_PRO : WII_EXT_PENDING);
    l.step = WII_STEP_ID;   // la extension ya se inicio con el saludo
    l.atMs = now + 60u;
    l.statusMs = now;
}

static inline u8 WiiLink_Mode(const WiiLink& l) {
    return l.ext == WII_EXT_WIIU_PRO ? 0x3Du : 0x35u;
}

static inline void WiiLink_Go(WiiLink& l, u8 step, u32 now, u32 delay) {
    l.step = step;
    l.waiting = 0u;
    l.tries = 0u;
    l.atMs = now + delay;
}

// Siguiente paquete a enviar (con la cabecera HID 0xA2). Devuelve su tamano, 0 = nada.
// rumble: el motor esta en marcha. El bit 0 de cada orden lo gobierna y sin el se para.
static inline u8 WiiLink_Next(WiiLink& l, u32 now, bool rumble, u8 out[23]) {
    const u8 rb = rumble ? 1u : 0u;
    if (l.modeDirty) {
        out[0] = 0xA2u; out[1] = 0x12u; out[2] = static_cast<u8>(4u | rb); out[3] = WiiLink_Mode(l);
        return 4u;
    }
    if (l.step == WII_STEP_IDLE) {
        if (now - l.statusMs < kWiiStatusEveryMs) return 0u;
        WiiLink_Go(l, WII_STEP_STATUS, now, 0u);
    }
    if (l.waiting) {
        if (now - l.atMs < kWiiReplyMs) return 0u;
        l.waiting = 0u;
        if (++l.tries >= 3u) { // no contesta: se sigue con lo que haya
            if (l.step == WII_STEP_ID || l.step == WII_STEP_EXTCAL) {
                WiiLink_Go(l, l.accelAsked ? WII_STEP_STATUS : WII_STEP_ACCEL, now, 0u);
            } else if (l.step == WII_STEP_ACCEL) {
                WiiLink_Go(l, WII_STEP_STATUS, now, 0u);
            } else {
                WiiLink_Go(l, WII_STEP_IDLE, now, 0u);
                l.statusMs = now;
                return 0u;
            }
        }
        l.atMs = now;
    }
    if (static_cast<int>(now - l.atMs) < 0) return 0u;

    memset(out, 0, 23u);
    out[0] = 0xA2u;
    u32 addr = 0u;
    switch (l.step) {
        case WII_STEP_INIT1:
        case WII_STEP_INIT2:
            // Una escritura ocupa siempre 21 bytes, aunque lleve un solo dato.
            out[1] = 0x16u;
            out[2] = static_cast<u8>(4u | rb);
            out[3] = 0xA4u;
            out[5] = (l.step == WII_STEP_INIT1) ? 0xF0u : 0xFBu;
            out[6] = 1u;
            out[7] = (l.step == WII_STEP_INIT1) ? 0x55u : 0x00u;
            return 23u;
        case WII_STEP_ID:     addr = 0xA400FAu; out[7] = 6u;  break;
        case WII_STEP_EXTCAL: addr = 0xA40020u; out[7] = 32u; break;
        case WII_STEP_ACCEL:  addr = 0x000016u; out[7] = 10u; break;
        case WII_STEP_STATUS:
            out[1] = 0x15u;
            out[2] = rb;
            return 3u;
        default:
            return 0u;
    }
    out[1] = 0x17u;
    out[2] = static_cast<u8>(((addr >> 16) ? 4u : 0u) | rb);
    out[3] = static_cast<u8>(addr >> 16);
    out[4] = static_cast<u8>(addr >> 8);
    out[5] = static_cast<u8>(addr);
    return 8u;
}

// ok = false: no habia sitio para enviarlo; se repite en la vuelta siguiente.
static inline void WiiLink_Sent(WiiLink& l, u32 now, bool ok) {
    if (!ok) return;
    if (l.modeDirty) { l.modeDirty = 0u; return; }
    if (l.step == WII_STEP_INIT1) { WiiLink_Go(l, WII_STEP_INIT2, now, 20u); return; }
    if (l.step == WII_STEP_INIT2) { WiiLink_Go(l, WII_STEP_ID, now, 20u); return; }
    l.waiting = 1u;
    l.atMs = now;
    if (l.step == WII_STEP_ACCEL) l.accelAsked = 1u;
}

enum WiiEvent { WII_EV_NONE = 0, WII_EV_EXT_CHANGED = 1, WII_EV_STATUS = 2 };

// Estado 0x20: BB BB LF 00 00 VV. Llega solo al poner o quitar una extension, y desde ese
// momento el mando no manda mas informes hasta recibir otra vez el modo (0x12).
static inline u32 WiiLink_OnStatus(WiiLink& l, const u8* r, u16 len, u32 now) {
    if (!r || len < 7u || r[0] != 0x20u) return WII_EV_NONE;
    const u8 plugged = (r[3] & 0x02u) ? 1u : 0u;
    const u8 before = l.plugged;
    l.plugged = plugged;
    l.statusMs = now;
    l.modeDirty = 1u;
    if (l.ext != WII_EXT_WIIU_PRO) {
        const u32 pct = static_cast<u32>(r[6]) * 100u / 200u;
        l.battery = static_cast<u8>(pct > 100u ? 100u : pct);
    }
    u32 ev = WII_EV_STATUS;
    if (l.step == WII_STEP_STATUS) WiiLink_Go(l, WII_STEP_IDLE, now, 0u);
    if (l.pro) return ev;
    if (!plugged) {
        if (l.ext != WII_EXT_NONE) ev |= WII_EV_EXT_CHANGED;
        l.ext = WII_EXT_NONE;
        // Sin extension no queda nada que leer de ella.
        if (l.step >= WII_STEP_INIT1 && l.step <= WII_STEP_EXTCAL) {
            WiiLink_Go(l, l.accelAsked ? WII_STEP_IDLE : WII_STEP_ACCEL, now, 0u);
        }
    } else if (before != 1u && l.ext != WII_EXT_PENDING && (before == 0u || l.ext == WII_EXT_NONE)) {
        l.idTries = 0u;
        l.ext = WII_EXT_PENDING;
        ev |= WII_EV_EXT_CHANGED;
        WiiLink_Go(l, WII_STEP_INIT1, now, 100u); // deja que la extension arranque
    }
    return ev;
}

// Respuesta 0x21 que no es de calibracion del stick. Devuelve WiiEvent.
static inline u32 WiiLink_OnId(WiiLink& l, int err, const u8* data, int size, u32 now) {
    if (l.step != WII_STEP_ID || !l.waiting) return WII_EV_NONE;
    const u8 before = l.ext;
    if (err == 0 && size >= 6) {
        l.ext = WiiExt_FromId(data);
        l.wide = (data[4] == 0x03u) ? 1u : 0u;
    } else {
        l.ext = WII_EXT_NONE;
    }
    // Hay algo y no contesta, o contesta algo raro: otra vez desde el principio.
    if (((l.ext == WII_EXT_NONE && l.plugged == 1u) || l.ext == WII_EXT_OTHER) && l.idTries < 2u) {
        ++l.idTries;
        WiiLink_Go(l, WII_STEP_INIT1, now, 150u);
        l.ext = before;
        return WII_EV_NONE;
    }
    if (l.pro) l.ext = WII_EXT_WIIU_PRO;
    if (l.ext == WII_EXT_WIIU_PRO) l.modeDirty = 1u;
    if (l.ext == WII_EXT_NUNCHUK) WiiLink_Go(l, WII_STEP_EXTCAL, now, 0u);
    else WiiLink_Go(l, l.accelAsked || l.ext == WII_EXT_WIIU_PRO ? WII_STEP_STATUS : WII_STEP_ACCEL, now, 0u);
    return l.ext != before ? WII_EV_EXT_CHANGED : WII_EV_NONE;
}

// Se sabe que extension hay, o ya no se va a averiguar.
static inline bool WiiLink_Settled(const WiiLink& l) {
    return l.ext != WII_EXT_PENDING || (l.step != WII_STEP_INIT1 && l.step != WII_STEP_INIT2 && l.step != WII_STEP_ID);
}

// Los bytes de extension no valen como Nunchuk. Si el mando dice que hay algo enchufado y
// no se pudo identificar, se tratan como siempre.
static inline bool WiiLink_IgnoreExt(const WiiLink& l) {
    return l.ext == WII_EXT_OTHER || (l.ext == WII_EXT_NONE && l.plugged != 1u);
}

static inline void WiiLink_ExtCalDone(WiiLink& l, u32 now) {
    if (l.step == WII_STEP_EXTCAL) WiiLink_Go(l, l.accelAsked ? WII_STEP_STATUS : WII_STEP_ACCEL, now, 0u);
}

static inline void WiiLink_AccelDone(WiiLink& l, u32 now) {
    if (l.step == WII_STEP_ACCEL) WiiLink_Go(l, WII_STEP_STATUS, now, 0u);
}

#ifdef _MSC_VER
#pragma optimize("", on)
#endif
