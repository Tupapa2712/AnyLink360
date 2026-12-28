// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// AnyLink 360 - barrera de seguridad del mousehook (fase 5, paso 5).
//
// Logica pura (sin API de Xbox) para que las pruebas host ejecuten el mismo
// camino que la consola. El puente (mousehook_directaim.cpp) solo aporta las
// operaciones de memoria (MhMemOps) y la identidad del ejecutable (MhTitle).
//
// Regla general: ante cualquier duda no se escribe y el raton vuelve al stick.
//
// Mapa de memoria segun la documentacion del XDK ("Xbox 360 Memory Page Sizes"
// y "Executable and DLL Images"):
//   00010000-7FFFFFFF  memoria virtual del titulo (VirtualAlloc / HeapAlloc)
//   80000000-81FFFFFF  imagenes del sistema (kernel, xam)
//   82000000-8BFFFFFF  imagenes del titulo con paginas de 64 KB
//   8C000000-8DFFFFFF  memoria cifrada
//   90000000-91FFFFFF  imagenes del sistema y plugins (AnyLink: 91D00000)
//   92000000-9BFFFFFF  imagenes del titulo con paginas de 4 KB
//   A0000000-FFFFFFFF  ventanas de memoria fisica: las comparten el titulo y el
//                      sistema, la direccion sola no dice de quien es
#include <stdint.h>
#include <string.h>
#include "camera_learn.h"

// Motivo por el que no se escribe. Los valores no se reordenan: se pueden
// publicar por IPC. Los nuevos van al final.
enum MhReason {
    MH_OK = 0,
    MH_NO_TITLE = 1,        // sin titulo, o tabla de camaras vacia
    MH_NO_LINE = 2,         // ninguna linea para este TitleID + version/stamp
    MH_IDENTITY = 3,        // el ejecutable no se puede leer o ya no es el mismo
    MH_BAD_LINE = 4,        // linea incoherente (offsets enormes, ejes iguales...)
    MH_UNALIGNED = 5,       // direccion no multiplo de 4
    MH_RANGE = 6,           // fuera de la imagen y del heap del titulo
    MH_PROTECTED = 7,       // kernel, xam o el propio plugin
    MH_PHYSICAL_FIXED = 8,  // direccion fija en memoria fisica: dueno sin demostrar
    MH_PAGE_INVALID = 9,    // MmIsAddressValid dice que no
    MH_PAGE_PROTECT = 10,   // pagina de solo lectura, ejecutable o no cacheable
    MH_POINTER_NULL = 11,   // puntero nulo o mal formado (menus, cargas)
    MH_UNSTABLE = 12,       // la ruta aun no lleva CAM_STABLE_MS quieta
    MH_FLAKY = 13,          // el puntero salta de objeto en objeto
    MH_VALUE = 14,          // el valor actual no parece un angulo
    MH_NEW_VALUE = 15,      // el valor a escribir no seria un angulo plausible
    MH_RACE = 16,           // algo cambio entre la comprobacion y la escritura
    MH_WRITE_FAULT = 17,    // excepcion al escribir, o valor ilegible despues
    MH_LATCHED = 18,        // bloqueado hasta cambiar de titulo (tras MH_WRITE_FAULT)
    MH_OTHER_BUILD = 19,    // hay linea para este TitleID, pero de otra version o stamp
    MH_KBM_INACTIVE = 20,   // sin teclado/raton real reciente (solo estado)
    MH_CLOUD = 21,          // Cloud Gaming Mode o sesion Cloud (solo estado)
    MH_SAFE_MODE = 22,      // safe mode (solo estado)
    MH_DISABLED = 23        // mousehook=0 (solo estado)
};

// Esperas normales (menus, cargas): no cuentan como escritura rechazada.
static inline bool MhIsWaiting(MhReason r) {
    return r == MH_POINTER_NULL || r == MH_UNSTABLE;
}

const uint32_t MH_MAX_OFFSET = 0x00100000u;    // 1 MB; la mayor de la tabla es 0x35F4
const uint32_t MH_MAX_IMAGE = 0x0A000000u;     // tamano de cada ventana de imagen
const uint32_t MH_SAMPLE_GAP_MS = 500u;        // sin muestras tanto tiempo: volver a esperar
const int MH_MAX_PROTECTED = 4;

// Identidad del ejecutable en curso. Si cambia cualquier campo, la camara se
// invalida.
struct MhTitle {
    uint32_t titleId;
    uint32_t module;      // direccion de la entrada del cargador
    uint32_t stamp;
    uint32_t imageBase;
    uint32_t imageSize;
    uint32_t version;     // 0 si no se pudo leer
    uint32_t execTitleId; // TitleID de la cabecera del XEX; 0 si no se pudo leer
};

static inline bool MhSameTitle(const MhTitle& a, const MhTitle& b) {
    return a.titleId == b.titleId && a.module == b.module && a.stamp == b.stamp &&
           a.imageBase == b.imageBase && a.imageSize == b.imageSize &&
           a.version == b.version && a.execTitleId == b.execTitleId;
}

struct MhMemOps {
    void* ctx;
    bool (*pageValid)(void* ctx, uint32_t addr);                 // MmIsAddressValid
    uint32_t (*pageProtect)(void* ctx, uint32_t addr);           // XQueryMemoryProtect
    bool (*read32)(void* ctx, uint32_t addr, uint32_t* out);
    // Escribe solo si la memoria aun vale 'expected'. 1 = escrito, 0 = habia
    // cambiado (no se escribe), -1 = excepcion.
    int (*compareWrite32)(void* ctx, uint32_t addr, uint32_t expected, uint32_t value);
    bool (*inTitleDll)(void* ctx, uint32_t addr);                // DLL cargada por el juego
    bool (*sameTitle)(void* ctx, const MhTitle& expected);       // relee la identidad
};

struct MhGuard {
    MhMemOps ops;
    CamRange protectedRanges[MH_MAX_PROTECTED];
    int protectedCount;
};

struct MhSession {
    CamStability yaw;
    CamStability pitch;
    uint32_t lastTick;
    bool ticked;
    bool latched;
};

struct MhMove {
    int32_t dx;
    int32_t dy;
    int32_t sensitivity;   // escala de CamApplyMouse: 10000 = 1x (MhBuildMove)
    bool invertY;
};

struct MhView {
    bool haveYaw;
    bool havePitch;
    float yaw;
    float pitch;
    uint32_t addr;         // direccion que provoco el rechazo (0 = ninguna)
};

static inline void MhSessionReset(MhSession* s) { memset(s, 0, sizeof(*s)); }

static inline bool MhInRange(uint32_t addr, uint32_t start, uint32_t size) {
    // Los 4 bytes completos dentro, sin desbordar.
    return size >= 4u && addr >= start && addr - start <= size - 4u;
}

static inline bool MhInTitleImageWindow(uint32_t addr) {
    return (addr >= 0x82000000u && addr < 0x8C000000u) || (addr >= 0x92000000u && addr < 0x9C000000u);
}

// La imagen que dice el cargador es coherente y cabe en su ventana.
static inline bool MhImageSane(uint32_t base, uint32_t size) {
    if ((base & 0xFFFFu) != 0u || size < 0x1000u || size > MH_MAX_IMAGE) return false;
    const uint32_t last = base + size - 1u;
    return MhInTitleImageWindow(base) && MhInTitleImageWindow(last) && (base >> 28) == (last >> 28);
}

// Se puede usar esta linea con este ejecutable?
static inline bool MhTitleUsable(const MhTitle& t, const LearnedCamera& e) {
    if (t.titleId == 0u || t.module == 0u || !MhImageSane(t.imageBase, t.imageSize)) return false;
    // El TitleID del sistema se sondea cada segundo; el del propio ejecutable es
    // inmediato. Si no coinciden, el juego esta cambiando.
    if (t.execTitleId != 0u) return t.execTitleId == t.titleId;
    return e.timeStamp != 0u;   // sin TitleID propio solo vale una linea con stamp
}

static inline bool MhSmallOffset(uint32_t off) {
    const int32_t v = static_cast<int32_t>(off);
    return v >= -static_cast<int32_t>(MH_MAX_OFFSET) && v <= static_cast<int32_t>(MH_MAX_OFFSET);
}

static inline bool MhWantsYaw(const LearnedCamera& e) { return e.levels != 0u || e.yawAddr != 0u; }
static inline bool MhWantsPitch(const LearnedCamera& e) { return e.pitchMode != 0u || e.pitchAddr != 0u; }

static inline bool MhLineSane(const LearnedCamera& e) {
    if (e.levels > 2u || e.pitchLevels > 2u) return false;
    if (e.unit != CAM_UNIT_DEGREES && e.unit != CAM_UNIT_RADIANS) return false;
    if ((e.signX != 1 && e.signX != -1) || (e.signY != 1 && e.signY != -1)) return false;
    if (e.levels != 0u && (!MhSmallOffset(e.off1) || !MhSmallOffset(e.yawAddr))) return false;
    if (e.pitchMode) {
        if (e.pitchLevels != 0u && (!MhSmallOffset(e.pitchOff1) || !MhSmallOffset(e.pitchAddr))) return false;
    } else if (e.levels != 0u && !MhSmallOffset(e.pitchAddr)) {
        return false;
    }
    return MhWantsYaw(e) || MhWantsPitch(e);
}

// Comprobaciones de una direccion. fixed = viene escrita en la linea (no de un
// puntero del juego); forWrite = es el destino, no un salto intermedio.
static inline MhReason MhCheckAddress(const MhGuard& g, const MhTitle& t, uint32_t addr, bool fixed, bool forWrite) {
    if ((addr & 3u) != 0u) return MH_UNALIGNED;
    if ((addr >= 0x80000000u && addr < 0x82000000u) || (addr >= 0x90000000u && addr < 0x92000000u)) {
        return MH_PROTECTED;
    }
    for (int i = 0; i < g.protectedCount && i < MH_MAX_PROTECTED; ++i) {
        if (MhInRange(addr, g.protectedRanges[i].start, g.protectedRanges[i].size)) return MH_PROTECTED;
    }
    if (addr >= 0xA0000000u) {
        // El titulo y el sistema comparten la memoria fisica. Solo se acepta un
        // objeto al que llega un puntero del propio juego.
        if (fixed) return MH_PHYSICAL_FIXED;
    } else if (addr >= 0x80000000u) {
        if (!MhInTitleImageWindow(addr)) return MH_RANGE;
        if (!MhInRange(addr, t.imageBase, t.imageSize) && !g.ops.inTitleDll(g.ops.ctx, addr)) return MH_RANGE;
    } else if (addr < 0x00010000u || addr >= 0x70000000u) {
        return MH_RANGE;   // pagina nula; pilas de hilos y registros de la GPU
    }
    if (!g.ops.pageValid(g.ops.ctx, addr)) return MH_PAGE_INVALID;
    if (forWrite) {
        const uint32_t p = g.ops.pageProtect(g.ops.ctx, addr);
        if (!CamProtectIsData(p) || (p & 0xF0u) != 0u) return MH_PAGE_PROTECT;   // 0xF0 = PAGE_EXECUTE*
    }
    return MH_OK;
}

// Un angulo plausible para su eje y unidad, a partir de los bits leidos.
static inline bool MhAngleOk(uint32_t bits, uint8_t unit, bool isPitch) {
    if ((bits & 0x7F800000u) == 0x7F800000u) return false;   // NaN o infinito
    float v;
    memcpy(&v, &bits, sizeof(v));
    if (!CamPlausibleValue(v, CamDefaultLimits())) return false;
    // Pitch: una vuelta como mucho. Yaw: hay motores que lo acumulan sin
    // normalizar, se admiten 100 vueltas.
    const float turn = (unit == CAM_UNIT_RADIANS) ? 6.2831853f : 360.0f;
    const float limit = isPitch ? turn * 1.002f : turn * 100.0f;
    return v <= limit && v >= -limit;
}

struct MhReadCtx {
    const MhGuard* guard;
    const MhTitle* title;
    const LearnedCamera* line;
    MhReason reason;
    uint32_t addr;
};

// Lectura de cada salto de puntero para CamResolve.
static inline bool MhHopRead(uint32_t addr, uint32_t* out, void* ctx) {
    MhReadCtx* c = static_cast<MhReadCtx*>(ctx);
    const bool fixed = addr == c->line->base || addr == c->line->pitchBase;
    const MhReason r = MhCheckAddress(*c->guard, *c->title, addr, fixed, false);
    if (r != MH_OK) { c->reason = r; c->addr = addr; return false; }
    if (!c->guard->ops.read32(c->guard->ops.ctx, addr, out)) {
        c->reason = MH_PAGE_INVALID;
        c->addr = addr;
        return false;
    }
    return true;
}

// Resuelve y comprueba los ejes que define la linea: o valen todos o ninguno.
static inline MhReason MhLocate(const MhGuard& g, const MhTitle& t, const LearnedCamera& e,
                                uint32_t* yaw, uint32_t* pitch, uint32_t* badAddr) {
    MhReadCtx c;
    c.guard = &g; c.title = &t; c.line = &e; c.reason = MH_OK; c.addr = 0u;
    *badAddr = 0u;
    const bool any = CamResolve(e, &MhHopRead, &c, yaw, pitch);
    if (!any || (MhWantsYaw(e) && *yaw == 0u) || (MhWantsPitch(e) && *pitch == 0u)) {
        *yaw = 0u; *pitch = 0u;
        *badAddr = c.addr;
        if (c.reason != MH_OK) return c.reason;
        return (e.levels == 0u && e.pitchLevels == 0u) ? MH_UNALIGNED : MH_POINTER_NULL;
    }
    if (*yaw == *pitch) return MH_BAD_LINE;
    const uint8_t pitchLevels = e.pitchMode ? e.pitchLevels : e.levels;
    MhReason r = MH_OK;
    if (*yaw != 0u) {
        r = MhCheckAddress(g, t, *yaw, e.levels == 0u, true);
        if (r != MH_OK) *badAddr = *yaw;
    }
    if (r == MH_OK && *pitch != 0u) {
        r = MhCheckAddress(g, t, *pitch, pitchLevels == 0u, true);
        if (r != MH_OK) *badAddr = *pitch;
    }
    if (r != MH_OK) { *yaw = 0u; *pitch = 0u; }
    return r;
}

static inline MhReason MhStable(CamStability* st, uint32_t addr, uint8_t levels, uint32_t now) {
    if (addr == 0u || levels == 0u) return MH_OK;
    if (CamStabilityFeed(st, addr, now) == addr) return MH_OK;
    return st->flaky ? MH_FLAKY : MH_UNSTABLE;
}

// Lee un eje, calcula el valor nuevo y comprueba los dos.
static inline MhReason MhReadAxis(const MhGuard& g, uint32_t addr, uint8_t unit, bool isPitch,
                                  uint32_t* bits, float* value) {
    if (!g.ops.read32(g.ops.ctx, addr, bits)) return MH_PAGE_INVALID;
    if (!MhAngleOk(*bits, unit, isPitch)) return MH_VALUE;
    memcpy(value, bits, sizeof(*value));
    return MH_OK;
}

static inline bool MhNewValueOk(float oldValue, float newValue, uint8_t unit, bool isPitch, uint32_t* bits) {
    memcpy(bits, &newValue, sizeof(*bits));
    if (!MhAngleOk(*bits, unit, isPitch)) return false;
    const float turn = (unit == CAM_UNIT_RADIANS) ? 6.2831853f : 360.0f;
    const float d = newValue - oldValue;
    return d <= turn && d >= -turn;   // mas de una vuelta en un tick no es un movimiento real
}

static inline MhReason MhWriteAxis(const MhGuard& g, MhSession* s, uint32_t addr, uint32_t oldBits,
                                   uint32_t newBits, uint8_t unit, bool isPitch) {
    if (addr == 0u || newBits == oldBits) return MH_OK;
    const int w = g.ops.compareWrite32(g.ops.ctx, addr, oldBits, newBits);
    if (w == 0) return MH_RACE;
    uint32_t back = 0u;
    // El juego puede haber movido ya la camara: basta con que siga siendo un angulo.
    if (w < 0 || !g.ops.read32(g.ops.ctx, addr, &back) || !MhAngleOk(back, unit, isPitch)) {
        s->latched = true;
        return MH_WRITE_FAULT;
    }
    return MH_OK;
}

// Un paso completo. MH_OK = camara valida (y movimiento aplicado si lo habia);
// cualquier otro valor = no usar la camara en este tick.
static inline MhReason MhStep(const MhGuard& g, const MhTitle& t, const LearnedCamera& e, MhSession* s,
                              uint32_t now, const MhMove& m, MhView* view) {
    memset(view, 0, sizeof(*view));
    if (s->latched) return MH_LATCHED;
    if (!MhTitleUsable(t, e)) return MH_IDENTITY;
    if (!MhLineSane(e)) return MH_BAD_LINE;

    // La estabilidad solo vale si se ha estado mirando.
    if (s->ticked && now - s->lastTick > MH_SAMPLE_GAP_MS) {
        CamStabilityFeed(&s->yaw, 0u, now);
        CamStabilityFeed(&s->pitch, 0u, now);
    }
    s->ticked = true;
    s->lastTick = now;

    uint32_t yawAddr = 0u, pitchAddr = 0u;
    MhReason r = MhLocate(g, t, e, &yawAddr, &pitchAddr, &view->addr);
    if (r != MH_OK) {
        CamStabilityFeed(&s->yaw, 0u, now);
        CamStabilityFeed(&s->pitch, 0u, now);
        return r;
    }
    // Se alimentan los dos aunque el primero ya diga que no.
    const MhReason ry = MhStable(&s->yaw, yawAddr, e.levels, now);
    const MhReason rp = MhStable(&s->pitch, pitchAddr, e.pitchMode ? e.pitchLevels : e.levels, now);
    if (ry == MH_FLAKY || rp == MH_FLAKY) return MH_FLAKY;
    if (ry != MH_OK || rp != MH_OK) return MH_UNSTABLE;

    uint32_t yawOld = 0u, pitchOld = 0u;
    float yaw = 0.0f, pitch = 0.0f;
    if (yawAddr != 0u) {
        r = MhReadAxis(g, yawAddr, e.unit, false, &yawOld, &yaw);
        if (r != MH_OK) { view->addr = yawAddr; return r; }
    }
    if (pitchAddr != 0u) {
        r = MhReadAxis(g, pitchAddr, e.unit, true, &pitchOld, &pitch);
        if (r != MH_OK) { view->addr = pitchAddr; return r; }
    }
    view->haveYaw = yawAddr != 0u;
    view->havePitch = pitchAddr != 0u;
    view->yaw = yaw;
    view->pitch = pitch;
    if (m.dx == 0 && m.dy == 0) return MH_OK;

    float newYaw = yaw, newPitch = pitch;
    CamApplyMouse(yawAddr != 0u ? &newYaw : NULL, pitchAddr != 0u ? &newPitch : NULL,
                  m.dx, m.dy, m.sensitivity, m.invertY, e);
    uint32_t yawNew = 0u, pitchNew = 0u;
    if (yawAddr != 0u && !MhNewValueOk(yaw, newYaw, e.unit, false, &yawNew)) {
        view->addr = yawAddr;
        return MH_NEW_VALUE;
    }
    if (pitchAddr != 0u && !MhNewValueOk(pitch, newPitch, e.unit, true, &pitchNew)) {
        view->addr = pitchAddr;
        return MH_NEW_VALUE;
    }

    // Justo antes de escribir se repite todo: mismo ejecutable, misma ruta y
    // paginas aun validas. La escritura ademas exige que el valor no haya cambiado.
    if (!g.ops.sameTitle(g.ops.ctx, t)) return MH_IDENTITY;
    uint32_t yawAgain = 0u, pitchAgain = 0u;
    r = MhLocate(g, t, e, &yawAgain, &pitchAgain, &view->addr);
    if (r != MH_OK) return r;
    if (yawAgain != yawAddr || pitchAgain != pitchAddr) return MH_RACE;

    r = MhWriteAxis(g, s, yawAddr, yawOld, yawNew, e.unit, false);
    if (r != MH_OK) { view->addr = yawAddr; return r; }
    r = MhWriteAxis(g, s, pitchAddr, pitchOld, pitchNew, e.unit, true);
    if (r != MH_OK) { view->addr = pitchAddr; return r; }
    view->yaw = newYaw;
    view->pitch = newPitch;
    return MH_OK;
}

// true si 'dll' esta en la carpeta de 'exe' o por debajo (rutas del cargador,
// UTF-16, longitudes en caracteres; sin distinguir mayusculas ASCII).
static inline bool MhUnderExeFolder(const uint16_t* exe, uint32_t exeLen, const uint16_t* dll, uint32_t dllLen) {
    uint32_t dir = 0u;
    for (uint32_t i = 0u; i < exeLen; ++i) {
        if (exe[i] == static_cast<uint16_t>('\\')) dir = i + 1u;
    }
    if (dir < 2u || dllLen <= dir) return false;
    for (uint32_t i = 0u; i < dir; ++i) {
        uint16_t a = exe[i], b = dll[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<uint16_t>(a + 32);
        if (b >= 'A' && b <= 'Z') b = static_cast<uint16_t>(b + 32);
        if (a != b) return false;
    }
    return true;
}
