// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the camera/direct-aim engine ported from X360Remap.
#include "mousehook/camera_learn.h"
#include "mousehook/mousehook_guard.h"
#include "mousehook/mousehook_status.h"
#include "mousehook/camera_file.h"
#include "kbm_map.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int fails = 0;
static int checks = 0;
static unsigned char mem[0x4000];
static const uint32_t kBase = 0x1000u;

static void check(bool ok, const char* what)
{
    ++checks;
    if (!ok) { ++fails; printf("FAIL %s\n", what); }
}

static bool Read32(uint32_t addr, uint32_t* out, void*)
{
    if (addr < kBase || addr + 4u > kBase + sizeof(mem) || (addr & 3u) != 0u) return false;
    memcpy(out, mem + (addr - kBase), 4u);
    return true;
}

static void PutU32(uint32_t addr, uint32_t v)
{
    memcpy(mem + (addr - kBase), &v, 4u);
}
static void PutFloat(uint32_t addr, float v)
{
    memcpy(mem + (addr - kBase), &v, 4u);
}

// ---------------------------------------------------------------------------
// Barrera de seguridad (mousehook_guard.h) contra una consola simulada
// ---------------------------------------------------------------------------
static const uint32_t kImg = 0x82000000u;       // imagen del titulo
static const uint32_t kImgSize = 0x00100000u;
static const uint32_t kPtr = 0x82010000u;       // global del juego con el puntero
static const uint32_t kObj = 0x40010000u;       // objeto en el heap virtual
static const uint32_t kPhys = 0xB7180000u;      // objeto en memoria fisica
static const uint32_t kDll = 0x86000000u;       // DLL del juego
static const uint32_t kSelf = 0x88000000u;      // imagen vetada fuera de 90-91

struct Word { uint32_t addr; uint32_t value; };
struct Sim {
    Word w[64];
    int n;
    uint32_t invalidPage;     // esta pagina no esta mapeada
    uint32_t protectAddr;     // esta pagina tiene otra proteccion
    uint32_t protect;
    MhTitle title;            // ejecutable "real" en este momento
    int writes;
    int reads;
    int faultWrites;          // 1 = la escritura provoca excepcion
    uint32_t raceAddr;        // el juego cambia este valor justo antes de escribir
    uint32_t garbageAfter;    // tras escribir aqui se lee basura
    int movePointerAtRead;    // el puntero cambia a partir de esta lectura
};
static Sim sim;

static Word* Find(uint32_t a)
{
    for (int i = 0; i < sim.n; ++i) if (sim.w[i].addr == a) return &sim.w[i];
    return NULL;
}
static void Set(uint32_t a, uint32_t v)
{
    Word* w = Find(a);
    if (!w) { w = &sim.w[sim.n++]; w->addr = a; }
    w->value = v;
}
static void SetF(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); Set(a, v); }
static float GetF(uint32_t a) { float f = -9999.0f; Word* w = Find(a); if (w) memcpy(&f, &w->value, 4); return f; }

static bool SimValid(void*, uint32_t a)
{
    if (sim.invalidPage != 0u && (a & ~0xFFFu) == sim.invalidPage) return false;
    return Find(a) != NULL;
}
static uint32_t SimProtect(void*, uint32_t a) { return a == sim.protectAddr ? sim.protect : 0x04u; }
static bool SimRead(void*, uint32_t a, uint32_t* out)
{
    ++sim.reads;
    if (sim.movePointerAtRead != 0 && sim.reads == sim.movePointerAtRead) Set(kPtr, kObj + 0x1000u);
    Word* w = Find(a);
    if (!w) return false;
    *out = w->value;
    return true;
}
static int SimWrite(void*, uint32_t a, uint32_t expected, uint32_t v)
{
    Word* w = Find(a);
    if (sim.faultWrites || !w) return -1;
    if (a == sim.raceAddr) w->value ^= 1u;
    if (w->value != expected) return 0;
    w->value = (a == sim.garbageAfter) ? 0x7FC00000u : v;
    ++sim.writes;
    return 1;
}
static bool SimDll(void*, uint32_t a) { return a >= kDll && a < kDll + 0x100000u; }
static bool SimSame(void*, const MhTitle& t) { return MhSameTitle(t, sim.title); }

static MhGuard g;
static MhSession ses;
static MhView view;

static void SimReset()
{
    memset(&sim, 0, sizeof(sim));
    sim.title.titleId = 0x12345678u;
    sim.title.execTitleId = 0x12345678u;
    sim.title.module = 0x40F00000u;
    sim.title.stamp = 0xAABBCCDDu;
    sim.title.imageBase = kImg;
    sim.title.imageSize = kImgSize;
    sim.title.version = 0x00000001u;
    memset(&g, 0, sizeof(g));
    g.ops.pageValid = SimValid;
    g.ops.pageProtect = SimProtect;
    g.ops.read32 = SimRead;
    g.ops.compareWrite32 = SimWrite;
    g.ops.inTitleDll = SimDll;
    g.ops.sameTitle = SimSame;
    g.protectedRanges[0].start = kSelf;
    g.protectedRanges[0].size = 0x100000u;
    g.protectedCount = 1;
    MhSessionReset(&ses);
}

static MhReason Step(const LearnedCamera& e, uint32_t now, int dx, int dy)
{
    MhMove m;
    m.dx = dx; m.dy = dy; m.sensitivity = 10000; m.invertY = false;
    return MhStep(g, sim.title, e, &ses, now, m, &view);
}

static LearnedCamera Line(const char* text)
{
    LearnedCamera e;
    memset(&e, 0, sizeof(e));
    check(CamParseLine(text, &e), text);
    return e;
}

static LearnedCamera FixedLine(uint32_t yawAddr, uint32_t pitchAddr)
{
    char t[160];
    sprintf(t, "v3 12345678 0.0.0.1 0 00000000 00000000 %08X %08X 1 -1 deg Fija", yawAddr, pitchAddr);
    return Line(t);
}

static LearnedCamera PointerLine()
{
    return Line("v2 12345678 AABBCCDD 00100000 1 82010000 00000000 00000100 FFFFFFFC 1 -1 deg Puntero");
}

static void PointerScene(uint32_t obj)
{
    SimReset();
    Set(kPtr, obj);
    SetF(obj + 0x100u, 10.0f);
    SetF(obj + 0xFCu, 5.0f);
}

// Deja la ruta con puntero estable (1 s mirando cada 100 ms). Devuelve el tick siguiente.
static uint32_t Settle(const LearnedCamera& e, uint32_t from)
{
    uint32_t now = from;
    for (int i = 0; i <= 10; ++i, now += 100u) Step(e, now, 0, 0);
    return now;
}

// Una linea fija a esta direccion debe rechazarse con este motivo y sin escribir.
static void RejectFixed(uint32_t addr, MhReason want, const char* what)
{
    SimReset();
    if ((addr & 3u) == 0u) { SetF(addr, 1.0f); SetF(addr + 4u, 1.0f); }
    const MhReason r = Step(FixedLine(addr, addr + 4u), 1000u, 21, 21);
    if (r != want) printf("  %08X: motivo %d, esperado %d\n", addr, (int)r, (int)want);
    check(r == want && sim.writes == 0, what);
}

static void TestGuard()
{
    // --- Camino bueno -------------------------------------------------------
    const uint32_t yA = kImg + 0x2000u, pA = kImg + 0x2004u;
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    LearnedCamera fix = FixedLine(yA, pA);
    check(Step(fix, 1000u, 21, 21) == MH_OK && sim.writes == 2, "fija en la imagen: escribe los dos ejes");
    check(fabsf(GetF(yA) - 12.0f) < 0.001f && fabsf(GetF(pA) - 7.0f) < 0.001f, "valores escritos");
    check(view.haveYaw && view.havePitch && fabsf(view.yaw - 12.0f) < 0.001f, "valores en vivo");
    check(Step(fix, 1100u, 0, 0) == MH_OK && sim.writes == 2, "raton quieto: valida sin escribir");

    // --- Alineacion y rango -------------------------------------------------
    RejectFixed(kImg + 0x2002u, MH_UNALIGNED, "fija sin alinear");
    RejectFixed(0x00000100u, MH_RANGE, "pagina nula");
    RejectFixed(0x70000000u, MH_RANGE, "pilas de hilos");
    RejectFixed(0x7FC80000u, MH_RANGE, "registros de la GPU");
    RejectFixed(0x80040000u, MH_PROTECTED, "kernel");
    RejectFixed(0x81680000u, MH_PROTECTED, "xam");
    RejectFixed(0x91D00000u, MH_PROTECTED, "plugin");
    RejectFixed(0x91FFFFF8u, MH_PROTECTED, "final de la ventana de plugins");
    RejectFixed(kSelf + 0x100u, MH_PROTECTED, "imagen vetada en ventana de titulo");
    RejectFixed(kImg + kImgSize, MH_RANGE, "justo detras de la imagen");
    RejectFixed(0x8C000000u, MH_RANGE, "memoria cifrada");
    RejectFixed(0x9C000000u, MH_RANGE, "detras de la ventana 4K");
    RejectFixed(0xAA4D2388u, MH_PHYSICAL_FIXED, "fija en memoria fisica");
    RejectFixed(0xC0010000u, MH_PHYSICAL_FIXED, "fija en memoria fisica 16M");
    check(!MhInRange(kImg + kImgSize - 2u, kImg, kImgSize), "los 4 bytes deben caber");
    check(MhInRange(kImg + kImgSize - 4u, kImg, kImgSize), "ultima palabra valida");

    SimReset();
    SetF(kDll + 0x53ACu, 10.0f); SetF(kDll + 0x53A8u, 5.0f);
    check(Step(FixedLine(kDll + 0x53ACu, kDll + 0x53A8u), 1000u, 21, 0) == MH_OK, "DLL del propio juego");

    // --- Pagina -------------------------------------------------------------
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    sim.invalidPage = yA & ~0xFFFu;
    check(Step(fix, 1000u, 21, 21) == MH_PAGE_INVALID && sim.writes == 0, "MmIsAddressValid falso");
    static const uint32_t badProtect[] = { 0u, 0x01u, 0x02u, 0x10u, 0x20u, 0x40u, 0x80u, 0x104u, 0x204u, 0x404u };
    for (size_t i = 0; i < sizeof(badProtect) / sizeof(badProtect[0]); ++i) {
        SimReset();
        SetF(yA, 10.0f); SetF(pA, 5.0f);
        sim.protectAddr = pA;            // solo falla el segundo eje
        sim.protect = badProtect[i];
        check(Step(fix, 1000u, 21, 21) == MH_PAGE_PROTECT && sim.writes == 0,
              "proteccion no valida en un eje: no se escribe ninguno");
        check(view.addr == pA, "direccion del rechazo");
    }

    // --- Valores ------------------------------------------------------------
    static const uint32_t badBits[] = { 0x7FC00000u, 0xFFC00000u, 0x7F800000u, 0xFF800000u, 0x7F800001u,
                                        0x82743CBCu, 0x00000001u, 0x49742400u /* 1e6 */ };
    for (size_t i = 0; i < sizeof(badBits) / sizeof(badBits[0]); ++i) {
        SimReset();
        Set(yA, badBits[i]); SetF(pA, 5.0f);
        check(Step(fix, 1000u, 21, 21) == MH_VALUE && sim.writes == 0, "yaw no plausible");
        SimReset();
        SetF(yA, 10.0f); Set(pA, badBits[i]);
        check(Step(fix, 1000u, 21, 21) == MH_VALUE && sim.writes == 0, "pitch no plausible: tampoco yaw");
    }
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 400.0f);
    check(Step(fix, 1000u, 0, 1) == MH_VALUE && sim.writes == 0, "pitch de mas de una vuelta");
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    check(Step(fix, 1000u, 32767, 0) == MH_NEW_VALUE && sim.writes == 0, "salto de mas de una vuelta");
    SimReset();
    SetF(yA, 35999.0f); SetF(pA, 5.0f);
    check(Step(fix, 1000u, 210, 0) == MH_NEW_VALUE && sim.writes == 0, "el valor nuevo saldria del rango");
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 360.0f);
    check(Step(fix, 1000u, 21, 210) == MH_NEW_VALUE && sim.writes == 0, "pitch nuevo fuera: tampoco yaw");
    LearnedCamera rad = fix; rad.unit = CAM_UNIT_RADIANS;
    SimReset();
    SetF(yA, 1.0f); SetF(pA, 7.0f);
    check(Step(rad, 1000u, 1, 1) == MH_VALUE && sim.writes == 0, "limite de pitch en radianes");

    // --- Punteros -----------------------------------------------------------
    const LearnedCamera ptr = PointerLine();
    PointerScene(kObj);
    check(Step(ptr, 1000u, 21, 21) == MH_UNSTABLE && sim.writes == 0, "puntero recien visto: no escribe");
    uint32_t now = Settle(ptr, 1100u);
    check(Step(ptr, now, 21, 21) == MH_OK && sim.writes == 2, "puntero estable 1 s: escribe");
    check(Step(ptr, now + 5000u, 21, 21) == MH_UNSTABLE, "sin muestras 5 s: vuelve a esperar");

    PointerScene(kPhys);
    now = Settle(ptr, 1000u);
    check(Step(ptr, now, 21, 21) == MH_OK, "objeto fisico al que llega un puntero del juego");

    PointerScene(kObj);
    now = Settle(ptr, 1000u);
    Set(kPtr, 0u);
    check(Step(ptr, now, 21, 21) == MH_POINTER_NULL && sim.writes == 0, "puntero nulo");
    Set(kPtr, kObj);
    check(Step(ptr, now + 100u, 21, 21) == MH_UNSTABLE, "tras el nulo hay que volver a esperar");
    Set(kPtr, kObj + 2u);
    check(Step(ptr, now + 200u, 21, 21) == MH_POINTER_NULL && sim.writes == 0, "puntero sin alinear");
    Set(kPtr, 0x80040000u);
    SetF(0x80040100u, 1.0f); SetF(0x800400FCu, 1.0f);
    check(Step(ptr, now + 300u, 21, 21) == MH_PROTECTED && sim.writes == 0, "puntero hacia el kernel");
    Set(kPtr, 0xFFFFFFFCu);
    check(Step(ptr, now + 400u, 21, 21) == MH_POINTER_NULL && sim.writes == 0, "puntero + offset desborda");
    Set(kPtr, 0x43210000u);
    check(Step(ptr, now + 500u, 21, 21) == MH_PAGE_INVALID && sim.writes == 0, "objeto ya liberado");

    // Puntero que salta de objeto en objeto: bloqueado aunque despues se quede quieto.
    PointerScene(kObj);
    SetF(kObj + 0x1100u, 1.0f); SetF(kObj + 0x10FCu, 1.0f);
    now = 1000u;
    MhReason last = MH_OK;
    for (int i = 0; i < 6; ++i, now += 100u) {
        Set(kPtr, (i & 1) ? kObj + 0x1000u : kObj);
        last = Step(ptr, now, 21, 21);
    }
    check(last == MH_FLAKY && sim.writes == 0, "puntero inestable");
    now = Settle(ptr, now);
    check(Step(ptr, now, 21, 21) == MH_FLAKY && sim.writes == 0, "inestable hasta cambiar de titulo");
    now = Settle(ptr, now + 10000u);
    check(Step(ptr, now, 21, 21) == MH_FLAKY, "una pausa no lo desbloquea");
    MhSessionReset(&ses);
    now = Settle(ptr, now);
    check(Step(ptr, now, 21, 21) == MH_OK, "titulo nuevo: se vuelve a evaluar");

    // Dos niveles: el segundo salto tambien se comprueba.
    LearnedCamera two = Line("v3 12345678 0.0.0.1 2 82010000 00000038 00000148 00000004 1 -1 deg Dos");
    SimReset();
    Set(kPtr, kObj); Set(kObj + 0x38u, 0x40020000u);
    SetF(0x40020148u, 10.0f); SetF(0x4002014Cu, 5.0f);
    now = Settle(two, 1000u);
    check(Step(two, now, 21, 21) == MH_OK, "dos niveles");
    Set(kPtr, 0x91D00000u); Set(0x91D00038u, 0x40020000u);
    check(Step(two, now + 100u, 21, 21) == MH_PROTECTED, "salto intermedio dentro del plugin");

    // --- Cambios entre la comprobacion y la escritura -----------------------
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    sim.raceAddr = yA;
    check(Step(fix, 1000u, 21, 21) == MH_RACE && sim.writes == 0, "el juego cambio el valor: no se pisa");
    PointerScene(kObj);
    SetF(kObj + 0x1100u, 10.0f); SetF(kObj + 0x10FCu, 5.0f);
    now = Settle(ptr, 1000u);
    sim.reads = 0;
    sim.movePointerAtRead = 4;   // 1 puntero, 2-3 ejes, 4 = puntero releido
    check(Step(ptr, now, 21, 21) == MH_RACE && sim.writes == 0, "la ruta cambio antes de escribir");

    // --- Excepcion o basura al escribir: bloqueo --------------------------------
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    sim.faultWrites = 1;
    check(Step(fix, 1000u, 21, 21) == MH_WRITE_FAULT, "excepcion al escribir");
    sim.faultWrites = 0;
    check(Step(fix, 1100u, 21, 21) == MH_LATCHED && sim.writes == 0, "bloqueado tras la excepcion");
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    sim.garbageAfter = yA;
    check(Step(fix, 1000u, 21, 21) == MH_WRITE_FAULT && sim.writes == 1, "relectura no plausible: no sigue con pitch");
    check(Step(fix, 1100u, 21, 21) == MH_LATCHED, "bloqueado tras la relectura");

    // --- Identidad del titulo -----------------------------------------------
    for (int i = 0; i < 5; ++i) {
        SimReset();
        SetF(yA, 10.0f); SetF(pA, 5.0f);
        const MhTitle seen = sim.title;
        if (i == 0) sim.title.module += 0x100u;
        if (i == 1) sim.title.stamp ^= 1u;
        if (i == 2) sim.title.imageBase += 0x10000u;
        if (i == 3) sim.title.imageSize += 0x10000u;
        if (i == 4) sim.title.version += 1u;
        MhMove m;
        m.dx = 21; m.dy = 21; m.sensitivity = 10000; m.invertY = false;
        check(MhStep(g, seen, fix, &ses, 1000u, m, &view) == MH_IDENTITY && sim.writes == 0,
              "la imagen cambio justo antes de escribir");
    }
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    sim.title.execTitleId = 0x99999999u;
    check(Step(fix, 1000u, 21, 21) == MH_IDENTITY && sim.writes == 0, "TitleID sondeado distinto del ejecutable");
    sim.title.execTitleId = 0u;
    check(Step(fix, 1000u, 21, 21) == MH_IDENTITY, "sin TitleID propio y sin stamp: no");
    LearnedCamera stamped = Line("12345678 AABBCCDD 00100000 82002000 82002004 1 -1 deg Con stamp");
    check(Step(stamped, 1000u, 21, 21) == MH_OK, "sin TitleID propio pero con stamp: si");
    sim.title.imageBase = 0x91D00000u;
    check(Step(stamped, 1100u, 21, 21) == MH_IDENTITY, "imagen fuera de la ventana de titulos");
    check(!MhImageSane(0x82000000u, 0x0B000000u) && !MhImageSane(0x8B000000u, 0x02000000u) &&
          !MhImageSane(0x82000000u, 0u) && !MhImageSane(0x82001000u, 0x10000u), "tamanos de imagen incoherentes");

    // --- Linea incoherente --------------------------------------------------
    PointerScene(kObj);
    LearnedCamera bad = ptr; bad.yawAddr = 0x00200000u;
    check(Step(bad, 1000u, 1, 1) == MH_BAD_LINE, "offset enorme");
    bad = ptr; bad.levels = 3u;
    check(Step(bad, 1000u, 1, 1) == MH_BAD_LINE, "niveles fuera de rango");
    SimReset();
    SetF(yA, 1.0f);
    check(Step(FixedLine(yA, yA), 1000u, 1, 1) == MH_BAD_LINE && sim.writes == 0, "yaw y pitch en la misma direccion");
    uint32_t y = 0, p = 0;
    LearnedCamera odd = FixedLine(yA, pA + 1u);
    check(CamResolve(odd, MhHopRead, NULL, &y, &p) && y == yA && p == 0u, "CamResolve descarta un pitch sin alinear");

    // --- Carpeta del juego --------------------------------------------------
    const char* names[] = { "\\Device\\Cdrom0\\default.xex", "\\device\\CDROM0\\bin\\engine_360.dll",
                            "\\Device\\Harddisk0\\Partition1\\Plugins\\x.xex", "default.xex" };
    uint16_t w[4][64];
    uint32_t len[4];
    for (int i = 0; i < 4; ++i) {
        len[i] = (uint32_t)strlen(names[i]);
        for (uint32_t k = 0; k < len[i]; ++k) w[i][k] = (uint16_t)(unsigned char)names[i][k];
    }
    check(MhUnderExeFolder(w[0], len[0], w[1], len[1]), "DLL bajo la carpeta del juego");
    check(!MhUnderExeFolder(w[0], len[0], w[2], len[2]), "plugin en otra unidad");
    check(!MhUnderExeFolder(w[3], len[3], w[1], len[1]), "ejecutable sin carpeta: no");

    // --- Tabla interna ------------------------------------------------------
    int physical = 0, outside = 0, insane = 0;
    for (size_t i = 0; i < kCamKnownCount; ++i) {
        LearnedCamera e;
        if (!CamParseLine(kCamKnownLines[i], &e)) continue;
        if (!MhLineSane(e)) ++insane;
        const uint32_t a = e.levels ? e.base : e.yawAddr;
        if (a >= 0xA0000000u) ++physical;
        if (e.imageSize != 0u && !MhInRange(a, 0x82000000u, e.imageSize)) ++outside;
    }
    check(insane == 0, "todas las lineas conocidas son coherentes");
    check(outside == 0, "las lineas con tamano de imagen caen dentro de ella");
    check(physical == 2, "solo Case Zero y Case West usan direccion fisica fija");
}

// ---------------------------------------------------------------------------
// Fase 5: ajustes propios, otra version, desconexion, Cloud/safe, IPC e importador
// ---------------------------------------------------------------------------
static float TurnWith(const MhMove& m, float* pitchOut)
{
    const uint32_t yA = kImg + 0x2000u, pA = kImg + 0x2004u;
    SimReset();
    SetF(yA, 10.0f); SetF(pA, 5.0f);
    check(MhStep(g, sim.title, FixedLine(yA, pA), &ses, 1000u, m, &view) == MH_OK, "paso con ajustes");
    *pitchOut = GetF(pA) - 5.0f;
    return GetF(yA) - 10.0f;
}

static void TestSettings()
{
    check(MhBuildMove(50, 100, false, false, 1, 1).sensitivity == 5000, "100 % = la sensibilidad de antes");
    check(MhBuildMove(100, 400, false, false, 1, 1).sensitivity == 40000, "400 % no se recorta");
    check(MhBuildMove(50, 0, false, false, 1, 1).sensitivity == 5000, "porcentaje 0 = sin ajustar");
    float p1 = 0, p2 = 0;
    const float y1 = TurnWith(MhBuildMove(100, 100, false, false, 21, 21), &p1);
    const float y2 = TurnWith(MhBuildMove(100, 200, false, false, 21, 21), &p2);
    check(fabsf(y1 - 2.0f) < 0.01f && fabsf(y2 - 4.0f) < 0.01f && fabsf(p2 - 2.0f * p1) < 0.01f,
          "mh_sensitivity escala los dos ejes");
    const float yx = TurnWith(MhBuildMove(100, 100, true, false, 21, 21), &p2);
    check(fabsf(yx + y1) < 0.01f && fabsf(p2 - p1) < 0.01f, "mh_invert_x solo invierte el yaw");
    const float yy = TurnWith(MhBuildMove(100, 100, false, true, 21, 21), &p2);
    check(fabsf(yy - y1) < 0.01f && fabsf(p2 + p1) < 0.01f, "mh_invert_y solo invierte el pitch");
}

static void TestOtherBuild()
{
    LearnedCamera cams[2];
    cams[0] = Line("v3 12345678 0.0.0.2 0 00000000 00000000 82002000 82002004 1 -1 deg Otra version");
    cams[1] = Line("12345678 11112222 00100000 82002000 82002004 1 -1 deg Otro stamp");
    SimReset();
    int idx = 7;
    check(MhFindLine(cams, 2, sim.title, &idx) == MH_OTHER_BUILD && idx == -1,
          "mismo TitleID con otra version o stamp: no se usa");
    sim.title.version = CamParseVersion("0.0.0.2");
    check(MhFindLine(cams, 2, sim.title, &idx) == MH_OK && idx == 0, "la version correcta si");
    sim.title.titleId = 0x0BADF00Du;
    check(MhFindLine(cams, 2, sim.title, &idx) == MH_NO_LINE && idx == -1, "TitleID sin linea");
}

static void TestGates(const char* dir)
{
    check(MhMayRun(false, false, false, true, true), "condiciones normales");
    check(!MhMayRun(true, false, false, true, true), "safe mode: no corre");
    check(!MhMayRun(false, true, false, true, true), "Cloud Gaming Mode: no corre");
    check(!MhMayRun(false, false, true, true, true), "sesion Cloud: no corre");
    check(!MhMayRun(false, false, false, true, false), "raton desconectado o quieto: no corre");
    check(!MhMayRun(false, false, false, false, true), "KBM sin activar: no corre");
    check(MhStatusReason(true, true, true, false, MH_OK) == MH_SAFE_MODE, "motivo safe");
    check(MhStatusReason(false, true, true, false, MH_OK) == MH_CLOUD, "motivo Cloud");
    check(MhStatusReason(false, false, false, true, MH_OK) == MH_DISABLED, "motivo apagado");
    check(MhStatusReason(false, false, true, false, MH_OK) == MH_KBM_INACTIVE, "motivo KBM inactivo");
    check(MhStatusReason(false, false, true, true, MH_VALUE) == MH_VALUE, "motivo del tick");

    Kbm_Init(dir);
    Kbm_SetEnabled(true);
    KbmConfig cfg;
    Kbm_GetConfig(cfg);
    cfg.mousehook = 1u;
    Kbm_SetConfig(cfg);
    int dx = 0, dy = 0;
    check(Kbm_GetMouseHookDelta(dx, dy), "KBM entrega el delta con mousehook=1");
    Kbm_SetCloudMode(true);
    check(!Kbm_GetMouseHookDelta(dx, dy), "KBM no entrega delta en Cloud Gaming Mode");
    Kbm_SetCloudMode(false);
    Kbm_SetCloudSession(true);
    check(!Kbm_GetMouseHookDelta(dx, dy), "KBM no entrega delta en sesion Cloud");
    Kbm_SetCloudSession(false);
    Kbm_SetEnabled(false);
    check(!Kbm_IsReady() && !Kbm_GetMouseHookDelta(dx, dy), "KBM apagado: sin delta");

    // Sin raton el bucle deja de llamar; al volver, el puntero espera otra vez 1 s.
    const LearnedCamera e = PointerLine();
    PointerScene(kObj);
    uint32_t now = Settle(e, 1000u);
    check(Step(e, now, 0, 0) == MH_OK, "puntero estable");
    check(Step(e, now + 6000u, 21, 0) == MH_UNSTABLE && sim.writes == 0, "tras la desconexion vuelve a esperar");
}

static void WriteText(const std::string& path, const char* text)
{
    check(CamFileWriteRaw(path.c_str(), text), "escribir archivo de prueba");
}

static void TestKbmKeys(const char* dir)
{
    const std::string ini = std::string(dir) + "\\kbm.ini";
    KbmConfig c;
    Kbm_ResetDefaults(c);
    check(c.mhSensitivity == 100u && c.mhInvertX == 0u && c.mhInvertY == 0u, "valores por defecto");
    WriteText(ini, "enabled=1\nmouse_sensitivity_x=40\ninvert_y=1\nmousehook=1\n");
    check(Kbm_Load(dir, c) && c.mhSensitivity == 100u && c.mhInvertX == 0u && c.mhInvertY == 1u,
          "kbm.ini viejo: como hasta ahora (invert_y sigue valiendo)");
    c.mhSensitivity = 250u; c.mhInvertX = 1u; c.mhInvertY = 0u;
    check(Kbm_Save(dir, c), "guardar kbm.ini");
    KbmConfig d;
    check(Kbm_Load(dir, d) && d.mhSensitivity == 250u && d.mhInvertX == 1u && d.mhInvertY == 0u && d.invertY == 1u,
          "claves mh_* persisten y son independientes");
    Kbm_ApplyPreset(d, KBM_PRESET_SHOOTER);
    check(d.mhSensitivity == 250u && d.mhInvertX == 1u, "un preset no borra los ajustes del mousehook");
    WriteText(ini, "mh_sensitivity=9999\n");
    check(Kbm_Load(dir, d) && d.mhSensitivity == 400u, "tope 400 %");

    WriteText(std::string(dir) + "\\kbm_profiles.ini",
              "[0x11111111]\nname=Viejo\ninvert_y=1\n\n[0x22222222]\nname=Nuevo\ninvert_y=1\nmh_sensitivity=30\nmh_invert_y=0\n");
    Kbm_Init(dir);
    Kbm_OnTitleChanged(0x11111111u);
    Kbm_GetConfig(c);
    check(c.mhSensitivity == 100u && c.mhInvertY == 1u, "perfil viejo");
    Kbm_OnTitleChanged(0x22222222u);
    Kbm_GetConfig(c);
    check(c.mhSensitivity == 30u && c.mhInvertY == 0u && c.invertY == 1u, "perfil con claves propias");
    remove(ini.c_str());
    remove((std::string(dir) + "\\kbm_profiles.ini").c_str());
}

static void TestIpcSizes()
{
    check(offsetof(AnyLinkMousehookStatus, reason) == ANYLINK_MOUSEHOOK_STATUS_V1_SIZE, "la version 1 no se ha movido");
    AnyLinkMousehookStatus full;
    memset(&full, 0x5A, sizeof(full));
    full.magic = ANYLINK_MOUSEHOOK_STATUS_MAGIC;
    full.structSize = 0u;
    unsigned char buf[sizeof(AnyLinkMousehookStatus) + 8];
    AnyLinkMousehookStatus* out = reinterpret_cast<AnyLinkMousehookStatus*>(buf);

    // Manager viejo: reserva 84 bytes y no anuncia nada.
    const unsigned int stale[2] = { 0u, ANYLINK_MOUSEHOOK_STATUS_MAGIC };
    for (int k = 0; k < 2; ++k) {
        memset(buf, 0xCC, sizeof(buf));
        out->magic = stale[k];
        out->structSize = 4000u;
        MhStatusReply(full, out);
        bool untouched = true;
        for (size_t i = ANYLINK_MOUSEHOOK_STATUS_V1_SIZE; i < sizeof(buf); ++i) untouched = untouched && buf[i] == 0xCC;
        check(untouched && out->structSize == ANYLINK_MOUSEHOOK_STATUS_V1_SIZE, "Manager viejo: sin desbordar");
    }
    // Manager nuevo.
    memset(buf, 0xCC, sizeof(buf));
    out->magic = ANYLINK_MOUSEHOOK_REQUEST_MAGIC;
    out->structSize = sizeof(AnyLinkMousehookStatus);
    MhStatusReply(full, out);
    check(out->structSize == sizeof(AnyLinkMousehookStatus) && out->sensitivity == 0x5A5A5A5Au &&
          buf[sizeof(AnyLinkMousehookStatus)] == 0xCC, "Manager nuevo: estado completo");
    // Un Manager mas nuevo que el plugin declara mas de lo que hay.
    out->magic = ANYLINK_MOUSEHOOK_REQUEST_MAGIC;
    out->structSize = sizeof(AnyLinkMousehookStatus) + 8u;
    memset(buf + sizeof(AnyLinkMousehookStatus), 0xCC, 8);
    MhStatusReply(full, out);
    check(out->structSize == sizeof(AnyLinkMousehookStatus) && buf[sizeof(AnyLinkMousehookStatus)] == 0xCC,
          "Manager futuro: solo lo que el plugin tiene");
}

static void TestCameraFile(const char* dir)
{
    const char* a = "v3 12345678 * 0 00000000 00000000 82002000 82002004 1 -1 deg Juego A";
    const char* b = "v2 87654321 AABBCCDD 00100000 1 82010000 00000000 00000100 FFFFFFFC 1 -1 rad Juego B";
    std::string dest = std::string("# mis lineas\r\n") + a + "\r\nbasura que se conserva\r\n";
    const std::string src = std::string("\xEF\xBB\xBF") + b + "\n" + a + "\n" + b + "\n# comentario\n\n"
        "v3 12345678 * 3 0 0 1 2 1 -1 deg niveles\n"
        "v2 12345678 0 0 1 82010000 0 7FFFFFFF 0 1 -1 deg offset enorme\n"
        "no es una linea\n";
    CamFileImportResult r = CamFileImport(&dest, src);
    check(r.added == 1u && r.repeated == 2u && r.invalid == 3u && r.noRoom == 0u, "importar valida y no duplica");
    std::vector<CamFileEntry> list;
    CamFileList(dest, &list);
    check(list.size() == 2u && list[0].cam.titleId == 0x87654321u && strcmp(list[1].cam.name, "Juego A") == 0 &&
          dest.find("basura que se conserva") != std::string::npos, "las nuevas van delante; nada se borra");

    check(CamFileToggle(&dest, list[1].line), "desactivar");
    CamFileList(dest, &list);
    LearnedCamera cam;
    std::vector<std::string> lines;
    CamFileSplit(dest, &lines);
    check(!list[1].enabled && !CamParseLine(lines[list[1].line].c_str(), &cam),
          "desactivada sigue en el archivo y el plugin la ignora");
    r = CamFileImport(&dest, a);
    check(r.added == 0u && r.repeated == 1u, "una desactivada no se reimporta activa");
    check(CamFileToggle(&dest, list[1].line), "reactivar");
    CamFileList(dest, &list);
    check(list[1].enabled, "reactivada");
    check(!CamFileToggle(&dest, 999u) && !CamFileToggle(&dest, list[1].line + 1u), "solo se conmutan lineas de camara");

    std::string many;
    for (unsigned int i = 0; i < kCamFileMaxLines + 3u; ++i) {
        char t[120];
        sprintf(t, "v3 %08X * 0 00000000 00000000 82002000 82002004 1 -1 deg N\n", i + 1u);
        many += t;
    }
    std::string big;
    r = CamFileImport(&big, many);
    check(r.added == kCamFileMaxLines && r.noRoom == 3u, "tope de lineas del plugin");

    const std::string path = std::string(dir) + "\\camera_addresses.txt";
    const std::string bak = path + ".bak";
    remove(path.c_str()); remove(bak.c_str());
    std::string back;
    check(CamFileRead(path.c_str(), &back) == 0, "archivo inexistente");
    check(CamFileSave(path.c_str(), "uno\r\n") && CamFileRead(bak.c_str(), &back) == 0, "primera vez: sin .bak");
    check(CamFileSave(path.c_str(), dest), "guardar");
    check(CamFileRead(bak.c_str(), &back) == 1 && back == "uno\r\n", ".bak con el contenido anterior");
    check(CamFileRead(path.c_str(), &back) == 1 && back == dest, "contenido nuevo");
    WriteText(path, std::string(kCamFileMaxBytes + 1u, 'x').c_str());
    check(CamFileRead(path.c_str(), &back) == -1 && !CamFileSave(path.c_str(), "dos"), "archivo enorme: no se toca");
    remove(path.c_str()); remove(bak.c_str());
}

int main(int argc, char** argv)
{
    const char* dir = argc > 1 ? argv[1] : ".";
    memset(mem, 0, sizeof(mem));

    // Every line in the built-in table must parse.
    int parsed = 0;
    for (size_t i = 0; i < kCamKnownCount; ++i) {
        LearnedCamera e;
        if (CamParseLine(kCamKnownLines[i], &e)) ++parsed;
        else printf("parse failed: %s\n", kCamKnownLines[i]);
    }
    check(kCamKnownCount > 20, "known camera table is populated");
    check(parsed == (int)kCamKnownCount, "all known camera lines parse");

    // Fixed-address line: v3 with '*' version.
    LearnedCamera fix;
    check(CamParseLine("v3 12345678 * 0 00000000 00000000 00001010 00001014 1 -1 deg Test fixed", &fix),
          "parse v3 fixed line");
    check(fix.titleId == 0x12345678u && fix.levels == 0 && fix.yawAddr == 0x1010u &&
          fix.pitchAddr == 0x1014u && fix.unit == CAM_UNIT_DEGREES, "fixed line fields");
    check(CamMatches(fix, 0x12345678u, 0u, 0u, 0u), "v3 '*' matches any version");
    check(!CamMatches(fix, 0x12345679u, 0u, 0u, 0u), "different TitleID rejected");
    uint32_t yaw = 0, pitch = 0;
    check(CamResolve(fix, Read32, NULL, &yaw, &pitch) && yaw == 0x1010u && pitch == 0x1014u,
          "resolve fixed camera");

    // Build-stamp line.
    LearnedCamera stamp;
    check(CamParseLine("12345678 AABBCCDD 00001000 00001010 00001014 1 -1 deg Stamp game", &stamp),
          "parse old fixed line");
    check(CamMatches(stamp, 0x12345678u, 0xAABBCCDDu, 0x1000u, 0u), "matching stamp+size");
    check(!CamMatches(stamp, 0x12345678u, 0xAABBCCDEu, 0x1000u, 0u), "different stamp rejected");
    check(!CamMatches(stamp, 0x12345678u, 0xAABBCCDDu, 0x1001u, 0u), "different image size rejected");

    // Pointer line: v2, levels 1.
    LearnedCamera ptr;
    check(CamParseLine("v2 12345678 AABBCCDD 00001000 1 00001020 00000004 00000008 FFFFFFFC 1 -1 rad Pointer game", &ptr),
          "parse v2 pointer line");
    PutU32(0x1020u, 0x1100u);
    check(CamResolve(ptr, Read32, NULL, &yaw, &pitch) && yaw == 0x1108u && pitch == 0x1104u,
          "resolve one-level pointer + pitch delta");

    // Stability: a pointer path is safe only after staying at one address.
    CamStability st;
    CamStabilityReset(&st);
    check(CamStabilityFeed(&st, 0x1208u, 1000u) == 0u, "pointer not safe immediately");
    check(CamStabilityFeed(&st, 0x1208u, 1999u) == 0u, "pointer not safe before 1s");
    check(CamStabilityFeed(&st, 0x1208u, 2000u) == 0x1208u, "pointer safe after 1s");
    check(CamStabilityFeed(&st, 0u, 2001u) == 0u, "null address resets safe path");

    // Mouse application.
    float y = 1.0f, p = 2.0f;
    CamApplyMouse(&y, &p, 21, 21, 10000, false, fix);
    check(fabsf(y - 3.0f) < 0.001f, "yaw changes by 21 counts at sensitivity 10000");
    check(fabsf(p - 4.0f) < 0.001f, "pitch follows signY with invertY off");
    y = 0.0f; p = 0.0f;
    CamApplyMouse(&y, &p, 21, 21, 10000, true, fix);
    check(fabsf(p + 2.0f) < 0.001f, "invertY flips pitch");
    check(fabsf(y - 2.0f) < 0.001f, "invertY does not affect yaw");

    TestGuard();
    TestSettings();
    TestOtherBuild();
    TestGates(dir);
    TestKbmKeys(dir);
    TestIpcSizes();
    TestCameraFile(dir);

    printf("test_mousehook_directaim: checks=%d fails=%d (%d/%zu known parsed)\n",
           checks, fails, parsed, kCamKnownCount);
    return fails ? 1 : 0;
}
