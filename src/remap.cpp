#include "remap.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#endif

namespace {

// Orden alineado con RemapTarget.
const u16 kTargetBits[REMAP_COUNT] = {
    0x0001, // UP
    0x0002, // DOWN
    0x0004, // LEFT
    0x0008, // RIGHT
    0x0010, // START
    0x0020, // BACK
    0x0040, // LTHUMB
    0x0080, // RTHUMB
    0x0100, // LB
    0x0200, // RB
    0x1000, // A
    0x2000, // B
    0x4000, // X
    0x8000, // Y
    0x0400, // GUIDE
    0x0000, // LT (se gestiona como gatillo)
    0x0000  // RT (se gestiona como gatillo)
};

const char* kTargetKeys[REMAP_COUNT] = {
    "up", "down", "left", "right", "start", "back", "lthumb", "rthumb",
    "lb", "rb", "a", "b", "x", "y", "guide", "lt", "rt"
};

u8 g_map[REMAP_COUNT];
u8 g_axisSrc[REMAP_AXIS_COUNT];
u8 g_axisInv[REMAP_AXIS_COUNT];
u8 g_swapAB;

const char* kAxisKeys[REMAP_AXIS_COUNT] = { "axis_lx", "axis_ly", "axis_rx", "axis_ry" };

} // namespace

void Remap_Reset() {
    memset(g_map, 0, sizeof(g_map));
    memset(g_axisSrc, 0, sizeof(g_axisSrc));
    memset(g_axisInv, 0, sizeof(g_axisInv));
    g_swapAB = 0;
}

void Remap_Init() {
    Remap_Reset();
}

void Remap_Set(u8 target, u8 phys) {
    if (target >= REMAP_COUNT) return;
    g_map[target] = phys;
}

u8 Remap_Get(u8 target) {
    if (target >= REMAP_COUNT) return 0;
    return g_map[target];
}

void Remap_GetAll(u8* outTargets) {
    if (!outTargets) return;
    memcpy(outTargets, g_map, REMAP_COUNT);
}

void Remap_SetAll(const u8* targets) {
    if (!targets) return;
    memcpy(g_map, targets, REMAP_COUNT);
}

void Remap_Apply(HidPadState& pad) {
    if (!pad.valid) return;
    pad.rawButtons = Hid_RawWithDpad(pad);
    for (int t = 0; t < REMAP_COUNT; ++t) {
        const u8 phys = g_map[t];
        if (phys == 0u) continue;  // mapeo automatico del mando

        if (t == REMAP_LT || t == REMAP_RT) {
            u8& trig = (t == REMAP_LT) ? pad.leftTrigger : pad.rightTrigger;
            if (phys == 0xFFu) {
                trig = 0u;
            } else if (phys >= 1u && phys <= 32u) {
                trig = ((pad.rawButtons & (1u << (phys - 1u))) != 0u) ? 255u : 0u;
            }
            continue;
        }

        if (phys == 0xFFu) {
            pad.buttons = static_cast<u16>(pad.buttons & ~kTargetBits[t]);
            continue;
        }
        if (phys >= 1u && phys <= 32u) {
            if ((pad.rawButtons & (1u << (phys - 1u))) != 0u) {
                pad.buttons = static_cast<u16>(pad.buttons | kTargetBits[t]);
            } else {
                pad.buttons = static_cast<u16>(pad.buttons & ~kTargetBits[t]);
            }
        }
    }

    // Inversion rapida A <-> B (intercambia posicion, no etiqueta).
    if (g_swapAB != 0u) {
        const bool a = (pad.buttons & 0x1000u) != 0u;
        const bool b = (pad.buttons & 0x2000u) != 0u;
        pad.buttons = static_cast<u16>(pad.buttons & ~0x3000u);
        if (a) pad.buttons = static_cast<u16>(pad.buttons | 0x2000u);
        if (b) pad.buttons = static_cast<u16>(pad.buttons | 0x1000u);
    }

    // Ejes: leer los valores originales antes de escribir para permitir
    // intercambiar sticks (LX<->RX) sin perder datos.
    const short original[REMAP_AXIS_COUNT] = { pad.leftX, pad.leftY, pad.rightX, pad.rightY };
    for (int ax = 0; ax < REMAP_AXIS_COUNT; ++ax) {
        const u8 src = g_axisSrc[ax];
        if (src == REMAP_AXIS_AUTO) continue;
        short v = 0;
        if (src >= REMAP_AXIS_SRC_LX && src <= REMAP_AXIS_SRC_RY) {
            v = original[src - REMAP_AXIS_SRC_LX];
        } else if (src == REMAP_AXIS_SRC_LT) {
            v = static_cast<short>((static_cast<int>(pad.leftTrigger) - 128) * 256);
        } else if (src == REMAP_AXIS_SRC_RT) {
            v = static_cast<short>((static_cast<int>(pad.rightTrigger) - 128) * 256);
        } else {
            continue;
        }
        if (g_axisInv[ax] != 0u) {
            v = (v == -32768) ? 32767 : static_cast<short>(-v);
        }
        switch (ax) {
            case REMAP_AXIS_LX: pad.leftX  = v; break;
            case REMAP_AXIS_LY: pad.leftY  = v; break;
            case REMAP_AXIS_RX: pad.rightX = v; break;
            case REMAP_AXIS_RY: pad.rightY = v; break;
            default: break;
        }
    }
}

void Remap_SetAxis(u8 axis, u8 source, bool invert) {
    if (axis >= REMAP_AXIS_COUNT) return;
    if (source > REMAP_AXIS_SRC_RT) source = REMAP_AXIS_AUTO;
    if (source != REMAP_AXIS_AUTO) {
        // Ningun eje puede compartir fuente con otro: si el asistente captura
        // dos veces el mismo eje, el anterior vuelve a AUTO en vez de dejar
        // los sticks cruzados.
        for (int ax = 0; ax < REMAP_AXIS_COUNT; ++ax) {
            if (ax != axis && g_axisSrc[ax] == source) {
                g_axisSrc[ax] = REMAP_AXIS_AUTO;
                g_axisInv[ax] = 0u;
            }
        }
    }
    g_axisSrc[axis] = source;
    g_axisInv[axis] = invert ? 1u : 0u;
}

u8 Remap_GetAxisSource(u8 axis) {
    return (axis < REMAP_AXIS_COUNT) ? g_axisSrc[axis] : REMAP_AXIS_AUTO;
}

bool Remap_GetAxisInvert(u8 axis) {
    return (axis < REMAP_AXIS_COUNT) && (g_axisInv[axis] != 0u);
}

void Remap_SetSwapAB(bool enabled) {
    g_swapAB = enabled ? 1u : 0u;
}

bool Remap_GetSwapAB() {
    return g_swapAB != 0u;
}

const char* Remap_TargetName(u8 target) {
    switch (target) {
        case REMAP_UP: return "D-PAD UP";
        case REMAP_DOWN: return "D-PAD DOWN";
        case REMAP_LEFT: return "D-PAD LEFT";
        case REMAP_RIGHT: return "D-PAD RIGHT";
        case REMAP_START: return "START";
        case REMAP_BACK: return "BACK";
        case REMAP_LTHUMB: return "LEFT STICK (L3)";
        case REMAP_RTHUMB: return "RIGHT STICK (R3)";
        case REMAP_LB: return "LB";
        case REMAP_RB: return "RB";
        case REMAP_A: return "A";
        case REMAP_B: return "B";
        case REMAP_X: return "X";
        case REMAP_Y: return "Y";
        case REMAP_GUIDE: return "GUIDE";
        case REMAP_LT: return "LT";
        case REMAP_RT: return "RT";
        default: return "?";
    }
}

bool Remap_Load(const char* appsDir) {
    if (!appsDir) return false;
    char path[260];
    _snprintf(path, sizeof(path) - 1, "%s\\remap.ini", appsDir);
    path[sizeof(path) - 1] = '\0';

    FILE* f = fopen(path, "r");
    if (!f) return false;

    Remap_Reset();
    char line[128];
    int loaded = 0;
    while (fgets(line, sizeof(line), f)) {
        for (int t = 0; t < REMAP_COUNT; ++t) {
            int v = -1;
            char key[32];
            _snprintf(key, sizeof(key) - 1, "%s=", kTargetKeys[t]);
            key[sizeof(key) - 1] = '\0';
            if (strncmp(line, key, strlen(key)) == 0) {
                if (sscanf(line + strlen(key), "%d", &v) == 1) {
                    g_map[t] = static_cast<u8>(v < 0 ? 0 : (v > 255 ? 255 : v));
                    ++loaded;
                }
                break;
            }
        }

        int v = -1;
        if (sscanf(line, "swap_ab=%d", &v) == 1) {
            g_swapAB = (v != 0) ? 1u : 0u;
        } else {
            for (int ax = 0; ax < REMAP_AXIS_COUNT; ++ax) {
                char key[32];
                char invKey[32];
                _snprintf(key, sizeof(key) - 1, "%s=", kAxisKeys[ax]);
                key[sizeof(key) - 1] = '\0';
                _snprintf(invKey, sizeof(invKey) - 1, "%s_inv=", kAxisKeys[ax]);
                invKey[sizeof(invKey) - 1] = '\0';
                if (strncmp(line, key, strlen(key)) == 0) {
                    if (sscanf(line + strlen(key), "%d", &v) == 1) {
                        g_axisSrc[ax] = static_cast<u8>(v < 0 ? 0 : (v > REMAP_AXIS_SRC_RT ? REMAP_AXIS_AUTO : v));
                        ++loaded;
                    }
                    break;
                }
                if (strncmp(line, invKey, strlen(invKey)) == 0) {
                    if (sscanf(line + strlen(invKey), "%d", &v) == 1) {
                        g_axisInv[ax] = (v != 0) ? 1u : 0u;
                        ++loaded;
                    }
                    break;
                }
            }
        }
    }
    fclose(f);

    // Validacion: un eje no puede usar la misma fuente que otro (el asistente
    // antiguo podia guardar LY<-LX y RY<-RX, rompiendo ambos sticks). Si hay
    // duplicados o una inversion con fuente AUTO, se vuelve a ejes automaticos.
    bool badAxis = false;
    for (int ax = 0; ax < REMAP_AXIS_COUNT; ++ax) {
        if (g_axisSrc[ax] == REMAP_AXIS_AUTO && g_axisInv[ax] != 0u) badAxis = true;
        for (int bx = 0; bx < ax; ++bx) {
            if (g_axisSrc[ax] != REMAP_AXIS_AUTO && g_axisSrc[ax] == g_axisSrc[bx]) {
                badAxis = true;
            }
        }
    }
    if (badAxis) {
        for (int ax = 0; ax < REMAP_AXIS_COUNT; ++ax) {
            g_axisSrc[ax] = REMAP_AXIS_AUTO;
            g_axisInv[ax] = 0u;
        }
        LogInfo("[REMAP] Ejes duplicados/corruptos en remap.ini: reset a automatico.");
        Remap_Save(appsDir);
    }
#ifdef _XBOX
    LogInfo("[REMAP] remap.ini cargado (%d entradas).", loaded);
#endif
    return loaded > 0;
}

bool Remap_Save(const char* appsDir) {
    if (!appsDir) return false;
    char path[260];
    _snprintf(path, sizeof(path) - 1, "%s\\remap.ini", appsDir);
    path[sizeof(path) - 1] = '\0';

    FILE* f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "# AnyLink 360 - remapeo de mandos HID\n");
    fprintf(f, "# 0=automatico, 255=desactivado, 1..32=boton fisico HID\n");
    for (int t = 0; t < REMAP_COUNT; ++t) {
        fprintf(f, "%s=%u\n", kTargetKeys[t], static_cast<unsigned>(g_map[t]));
    }
    fprintf(f, "swap_ab=%u\n", static_cast<unsigned>(g_swapAB));
    for (int ax = 0; ax < REMAP_AXIS_COUNT; ++ax) {
        fprintf(f, "%s=%u\n", kAxisKeys[ax], static_cast<unsigned>(g_axisSrc[ax]));
        fprintf(f, "%s_inv=%u\n", kAxisKeys[ax], static_cast<unsigned>(g_axisInv[ax]));
    }
    fflush(f);
    fclose(f);
    LogInfo("[REMAP] remap.ini guardado.");
    return true;
}
