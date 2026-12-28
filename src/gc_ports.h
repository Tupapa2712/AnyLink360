// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Adaptador de GameCube 057E:0337: cuatro puertos, cada uno con su mando. Logica pura.
// Informe 0x21: 4 x 9 bytes (estado, botones, botones, LX, LY, CX, CY, L, R).

#include "wii_ext.h"

#ifdef _MSC_VER
#pragma optimize("s", on) // pocos cientos de veces por segundo: que ocupe poco
#endif

static const int GC_PORTS = 4;
static const u8 kGcGoneReports = 6; // informes seguidos sin mando para darlo por retirado

struct GcPort {
    u8 present;
    u8 missing;
    u8 canRumble;   // por cable y con el segundo USB del adaptador
    u8 wireless;    // WaveBird
    u8 rest[2];     // L y R en reposo
    StickCenter center;
};

struct GcPorts {
    u8 primary;     // puerto que sale por el slot USB de siempre; 0xFF = ninguno
    GcPort port[GC_PORTS];
};

static inline void GcPorts_Reset(GcPorts& g) {
    memset(&g, 0, sizeof(g));
    g.primary = 0xFFu;
}

static inline bool GcPorts_IsReport(const u8* r, u16 len) {
    return r != NULL && len >= 37u && r[0] == 0x21u;
}

// Actualiza las altas y bajas. Devuelve los puertos con datos validos en este informe.
static inline u8 GcPorts_Update(GcPorts& g, const u8* r, u16 len) {
    if (!GcPorts_IsReport(r, len)) return 0u;
    u8 fresh = 0u;
    bool any = false;
    for (int i = 0; i < GC_PORTS; ++i) {
        GcPort& p = g.port[i];
        const u8* d = r + 1 + i * 9;
        if ((d[0] & 0x30u) == 0u) {
            if (p.present && ++p.missing >= kGcGoneReports) memset(&p, 0, sizeof(p));
            if (p.present) any = true;
            p.canRumble = 0u;
            continue;
        }
        p.missing = 0u;
        p.wireless = (d[0] & 0x20u) ? 1u : 0u;
        p.canRumble = ((d[0] & 0x24u) == 0x04u) ? 1u : 0u;
        // Recien conectado puede llegar un informe a cero, todavia sin lectura.
        if (!p.center.known && WiiExt_AllSame(d + 3, 4, 0u)) continue;
        if (!p.center.known) {
            u16 v[4];
            for (int a = 0; a < 4; ++a) v[a] = d[3 + a];
            StickCenter_Learn(p.center, v, 128, 28);
            for (int t = 0; t < 2; ++t) p.rest[t] = (d[7 + t] <= 60u) ? d[7 + t] : 0u;
            p.present = 1u;
        }
        any = true;
        // El principal no cambia mientras quede algun mando: asi nadie cambia de jugador
        // porque otro enchufe o quite el suyo.
        if (g.primary == 0xFFu) g.primary = static_cast<u8>(i);
        fresh |= static_cast<u8>(1u << i);
    }
    if (!any) g.primary = 0xFFu;
    return fresh;
}

// bit 0: el principal esta conectado; bits 4..7: los demas puertos con mando.
static inline u32 GcPorts_Ready(const GcPorts& g) {
    u32 out = 0u;
    for (int i = 0; i < GC_PORTS; ++i) {
        if (g.port[i].present) out |= (g.primary == i) ? 1u : (1u << (4 + i));
    }
    return out;
}

// Motores: on[i] es lo que pide el juego al puerto i.
static inline u8 GcPorts_RumbleMask(const GcPorts& g, const bool on[GC_PORTS]) {
    u8 mask = 0u;
    for (int i = 0; i < GC_PORTS; ++i) {
        if (on[i] && g.port[i].present && g.port[i].canRumble) mask |= static_cast<u8>(1u << i);
    }
    return mask;
}

static inline u8 GcPorts_Trigger(u8 v, u8 rest) {
    if (v <= rest) return 0u;
    return static_cast<u8>((v - rest) * 255 / (255 - rest));
}

// Copia los 9 bytes del puerto con el centro y el reposo corregidos.
static inline void GcPorts_Calibrated(const GcPorts& g, int port, const u8* r, u8 out[9]) {
    const GcPort& p = g.port[port];
    memcpy(out, r + 1 + port * 9, 9u);
    for (int a = 0; a < 4; ++a) {
        int v = static_cast<int>(out[3 + a]) - static_cast<int>(p.center.c[a]) + 128;
        if (v < 0) v = 0;
        if (v > 255) v = 255;
        out[3 + a] = static_cast<u8>(v);
    }
    for (int t = 0; t < 2; ++t) out[7 + t] = GcPorts_Trigger(out[7 + t], p.rest[t]);
}

static inline void GcPorts_Native(const u8 d[9], bool wireless, NativePad& n) {
    static const u8 k1[8] = { NB_A, NB_B, NB_X, NB_Y, NB_LEFT, NB_RIGHT, NB_DOWN, NB_UP };
    static const u8 k2[4] = { NB_PLUS, NB_Z, NB_R, NB_L };
    memset(&n, 0, sizeof(n));
    n.kind = NATIVE_GAMECUBE;
    n.battery = 0xFFu;
    if (wireless) n.flags |= NATIVE_WIRELESS;
    for (int i = 0; i < 8; ++i) if (d[1] & (1u << i)) n.buttons |= NB_BIT(k1[i]);
    for (int i = 0; i < 4; ++i) if (d[2] & (1u << i)) n.buttons |= NB_BIT(k2[i]);
    n.lx = Stick_Scale(d[3], 128, 100, 0);
    n.ly = Stick_Scale(d[4], 128, 100, 0);
    n.rx = Stick_Scale(d[5], 128, 100, 0);
    n.ry = Stick_Scale(d[6], 128, 100, 0);
    n.lt = d[7];
    n.rt = d[8];
}

#ifdef _MSC_VER
#pragma optimize("", on)
#endif
