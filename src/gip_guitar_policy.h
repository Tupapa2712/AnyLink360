// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ---------------------------------------------------------------------------
// Guitarras Rock Band 4 por GIP (Riffmaster, Jaguar, Stratocaster). Logica pura:
// reporte, ajustes y que se envia segun el juego. Se prueba en host.
//
// Formato del reporte y valores del selector de una guitarra de Xbox 360: hechos
// de la documentacion de PlasticBand (TheNathannator, CC BY-SA 4.0), sin copiar
// codigo. La inclinacion con dos umbrales y el whammy vienen del PR #69 de
// NinjaStyle82.
// ---------------------------------------------------------------------------

#include <string.h>

enum GuitarPickupMode { GUITAR_PICKUP_AUTO = 0, GUITAR_PICKUP_OFF = 1, GUITAR_PICKUP_LT = 2 };
enum GuitarTitleFamily { GUITAR_TITLE_OTHER = 0, GUITAR_TITLE_ROCK_BAND = 1, GUITAR_TITLE_GUITAR_HERO = 2 };

static const unsigned int GUITAR_SUBTYPE_AUTO = 0u;
static const unsigned int GUITAR_SUBTYPE_RB   = 6u;  // XINPUT_DEVSUBTYPE_GUITAR
static const unsigned int GUITAR_SUBTYPE_GH   = 7u;  // XINPUT_DEVSUBTYPE_GUITAR_ALTERNATE
static const unsigned int GUITAR_TILT_ON_DEFAULT  = 48u;
static const unsigned int GUITAR_TILT_OFF_DEFAULT = 24u;

// ---- juegos ---------------------------------------------------------------
// TitleID comprobados el 25/12/2026 en xenia-manager/x360db (games.json,
// 3a673638) y, los marcados con *, tambien en el titulo de su ficha de
// xenia-project/game-compatibility o xenia-canary/game-compatibility (+: solo
// ahi). Rock Band Blitz (5841122D) queda fuera a proposito: se juega con mando.
static inline int Guitar_TitleFamily(unsigned int titleId) {
    switch (titleId) {
        case 0x45410829u: // Rock Band *
        case 0x45410869u: // Rock Band 2 *
        case 0x45410914u: // Rock Band 3 *
        case 0x4541891Bu: // Rock Band 3 (id alternativo en x360db)
        case 0x45410889u: // AC/DC LIVE: Rock Band *
        case 0x454108B1u: // The Beatles: Rock Band *
        case 0x454108E7u: // Green Day: Rock Band
        case 0x575207F0u: // LEGO Rock Band *
        case 0x45410881u: // Rock Band Song Pack 2
        case 0x454108B0u: // Rock Band Classic Rock
        case 0x454108CAu: // Rock Band Country Pack
        case 0x4541092Cu: // Rock Band Country Track Pack 2
        case 0x454108CDu: // Rock Band Metal Pack
            return GUITAR_TITLE_ROCK_BAND;
        case 0x415607E7u: // Guitar Hero II *
        case 0x415607F7u: // Guitar Hero III *
        case 0x41560819u: // Guitar Hero: Aerosmith *
        case 0x4156081Au: // Guitar Hero World Tour *
        case 0x41560830u: // Guitar Hero: Metallica *
        case 0x4156083Du: // Guitar Hero: Van Halen *
        case 0x4156083Eu: // Guitar Hero: Smash / Greatest Hits *
        case 0x41560840u: // Guitar Hero 5 *
        case 0x4156085Cu: // Band Hero *
        case 0x41560883u: // Guitar Hero: Warriors of Rock +
            return GUITAR_TITLE_GUITAR_HERO;
        default:
            return GUITAR_TITLE_OTHER;
    }
}

// ---- ajustes --------------------------------------------------------------
struct GuitarConfig {
    unsigned char pickup;   // GuitarPickupMode
    unsigned char subtype;  // 0 auto, 6, 7
    unsigned char tiltOn;   // 2..255
    unsigned char tiltOff;  // 1..tiltOn-1
};

static inline void Guitar_Normalize(struct GuitarConfig* c) {
    if (c->pickup > GUITAR_PICKUP_LT) c->pickup = GUITAR_PICKUP_AUTO;
    if (c->subtype != GUITAR_SUBTYPE_RB && c->subtype != GUITAR_SUBTYPE_GH) c->subtype = GUITAR_SUBTYPE_AUTO;
    if (c->tiltOn < 2u) c->tiltOn = (unsigned char)GUITAR_TILT_ON_DEFAULT;
    if (c->tiltOff == 0u || c->tiltOff >= c->tiltOn) c->tiltOff = (unsigned char)(c->tiltOn / 2u);
}

static inline void Guitar_Defaults(struct GuitarConfig* c) {
    c->pickup = GUITAR_PICKUP_AUTO;
    c->subtype = (unsigned char)GUITAR_SUBTYPE_AUTO;
    c->tiltOn = (unsigned char)GUITAR_TILT_ON_DEFAULT;
    c->tiltOff = (unsigned char)GUITAR_TILT_OFF_DEFAULT;
}

// En una palabra, para leer los ajustes sin lock desde el hilo del driver.
static inline unsigned int Guitar_Pack(const struct GuitarConfig* c) {
    return (unsigned int)c->pickup << 24 | (unsigned int)c->subtype << 16 |
           (unsigned int)c->tiltOn << 8 | c->tiltOff;
}

static inline void Guitar_Unpack(unsigned int v, struct GuitarConfig* c) {
    c->pickup = (unsigned char)(v >> 24);
    c->subtype = (unsigned char)(v >> 16);
    c->tiltOn = (unsigned char)(v >> 8);
    c->tiltOff = (unsigned char)v;
}

static inline const char* Guitar_PickupName(unsigned int mode) {
    return mode == GUITAR_PICKUP_LT ? "lt" : (mode == GUITAR_PICKUP_OFF ? "off" : "auto");
}

static inline const char* Guitar_SubtypeName(unsigned int subtype) {
    return subtype == GUITAR_SUBTYPE_RB ? "6" : (subtype == GUITAR_SUBTYPE_GH ? "7" : "auto");
}

// Cualquier otro texto es auto.
static inline unsigned char Guitar_ParsePickup(const char* s) {
    if (strcmp(s, "off") == 0) return GUITAR_PICKUP_OFF;
    if (strcmp(s, "lt") == 0) return GUITAR_PICKUP_LT;
    return GUITAR_PICKUP_AUTO;
}

static inline unsigned char Guitar_ParseSubtype(const char* s) {
    if (strcmp(s, "6") == 0) return (unsigned char)GUITAR_SUBTYPE_RB;
    if (strcmp(s, "7") == 0) return (unsigned char)GUITAR_SUBTYPE_GH;
    return (unsigned char)GUITAR_SUBTYPE_AUTO;
}

// ---- que ve el juego ------------------------------------------------------
// El modo guitarra global gana. En auto, un juego que no esta en la lista recibe
// 7, lo que se probo en consola con el PR #69.
static inline unsigned int Guitar_XinputSubtype(const struct GuitarConfig* c, unsigned int titleId,
                                                bool globalGuitar) {
    if (globalGuitar) return GUITAR_SUBTYPE_RB;
    if (c->subtype != GUITAR_SUBTYPE_AUTO) return c->subtype;
    return Guitar_TitleFamily(titleId) == GUITAR_TITLE_ROCK_BAND ? GUITAR_SUBTYPE_RB : GUITAR_SUBTYPE_GH;
}

// Con el selector en LT, Guitar Hero II ignora el whammy (PR #69).
static inline bool Guitar_PickupToLt(const struct GuitarConfig* c, unsigned int titleId) {
    if (c->pickup == GUITAR_PICKUP_AUTO) return Guitar_TitleFamily(titleId) == GUITAR_TITLE_ROCK_BAND;
    return c->pickup == GUITAR_PICKUP_LT;
}

// ---- reporte --------------------------------------------------------------
//   0-1 botones: trastes en A/B/X/Y/LB (verde, rojo, azul, amarillo, naranja),
//       flag de solo en el click del stick izquierdo (en la Riffmaster tambien
//       el click del joystick) y rasgueo en la cruceta
//   2 inclinacion, 3 whammy, 4 selector (0x00, 0x10 .. 0x40), 5 trastes
//   superiores, 6 trastes de solo, 7-9 autocalibracion
//   Riffmaster (28 bytes): 10-11 joystick X, 12-13 joystick Y (arriba positivo)
#define GUITAR_REPORT_LEN 10u
#define GUITAR_REPORT_LEN_RIFFMASTER 28u
#define GUITAR_JOYSTICK_ON 16384

// Botones en el formato de GIP (GIP_GP_BTN_*).
#define GUITAR_BTN_FRETS  0x10F0u
#define GUITAR_BTN_SOLO   0x4000u
#define GUITAR_BTN_UP     0x0100u
#define GUITAR_BTN_DOWN   0x0200u
#define GUITAR_BTN_LEFT   0x0400u
#define GUITAR_BTN_RIGHT  0x0800u

struct GuitarInput {
    unsigned short buttons;
    unsigned char  pickup;  // valor de LT de una guitarra Rock Band de Xbox 360
    short          whammy;  // -32768 suelto .. 32767 a fondo
    bool           tilted;
};

static inline unsigned int Guitar_FretButtons(unsigned int frets) {
    return ((frets & 0x01u) ? 0x0010u : 0u) |  // verde
           ((frets & 0x02u) ? 0x0020u : 0u) |  // rojo
           ((frets & 0x04u) ? 0x0080u : 0u) |  // amarillo
           ((frets & 0x08u) ? 0x0040u : 0u) |  // azul
           ((frets & 0x10u) ? 0x1000u : 0u);   // naranja
}

static inline int Guitar_Le16s(const unsigned char* p) {
    const int v = p[0] | p[1] << 8;
    return v >= 32768 ? v - 65536 : v;
}

// wasTilted: el ultimo estado enviado. false = reporte corto, *out sin tocar.
static inline bool Guitar_Decode(const unsigned char* d, unsigned int len, unsigned int tiltOn,
                                 unsigned int tiltOff, bool wasTilted, struct GuitarInput* out) {
    static const unsigned char kPickup[5] = { 0x17u, 0x4Bu, 0x79u, 0xABu, 0xE0u };
    unsigned int buttons, solo, upper, notch;

    if (len < GUITAR_REPORT_LEN) return false;

    solo = d[6] & 0x1Fu;
    upper = d[5] & 0x1Fu;
    buttons = (unsigned int)d[0] | (unsigned int)d[1] << 8;
    buttons |= Guitar_FretButtons(upper | solo);
    if (solo) buttons |= GUITAR_BTN_SOLO;
    else if (upper) buttons &= ~GUITAR_BTN_SOLO;  // era el click del joystick

    // El joystick hace de cruceta solo sin trastes ni rasgueo: rozarlo al tocar
    // no mete rasgueos.
    if (len >= GUITAR_REPORT_LEN_RIFFMASTER &&
        !(buttons & (GUITAR_BTN_FRETS | GUITAR_BTN_UP | GUITAR_BTN_DOWN))) {
        const int x = Guitar_Le16s(d + 10), y = Guitar_Le16s(d + 12);
        const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
        if (ay >= ax) {
            if (ay >= GUITAR_JOYSTICK_ON) buttons |= y > 0 ? GUITAR_BTN_UP : GUITAR_BTN_DOWN;
        } else if (ax >= GUITAR_JOYSTICK_ON) {
            buttons |= x > 0 ? GUITAR_BTN_RIGHT : GUITAR_BTN_LEFT;
        }
    }

    notch = d[4] >> 4;
    out->buttons = (unsigned short)buttons;
    out->pickup = kPickup[notch > 4u ? 4u : notch];
    out->whammy = (short)((int)d[3] * 257 - 32768);
    out->tilted = d[2] >= (wasTilted ? tiltOff : tiltOn);
    return true;
}
