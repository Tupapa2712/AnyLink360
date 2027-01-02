// AnyLink 360 - direct aim bridge (first native mousehook PoC).
//
// The camera-line parser, matcher and resolver (camera_learn.*) and the known
// camera table (camera_known.cpp) are ported from HB-Agadir/X360Remap, GPL-3.0.
// Source: https://github.com/HB-Agadir/x360remap
// The original camera-line data includes entries imported by X360Remap from
// Xenia Canary Mousehook (BSD-3-Clause, Ben Vanik) - see camera_known.cpp.
//
// This bridge is intentionally conservative: every read and write goes through
// mousehook_guard.h (fail-closed); it never patches code, never changes gamepads
// and is not used in Cloud Gaming Mode.

#include "mousehook_directaim.h"
#include "camera_learn.h"
#include "mousehook_guard.h"
#include "mousehook_status.h"
#include "camera_file.h"
#include "camera_table.h"

#ifdef _XBOX

#include <xtl.h>
#include <stdio.h>
#include <string.h>

#include "anylink_time.h"
#include "logger.h"
#include "xbox_hooks.h"
#include "kbm_map.h"

extern "C" BOOLEAN __stdcall MmIsAddressValid(PVOID VirtualAddress);

namespace {

// Minimal copy of the LDR entry layout used by xbox_hooks.cpp. Only fields up
// to XexHeaderBase are read; the layout matches that structure.
typedef struct _MH_LDR_DATA_TABLE_ENTRY {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InClosureOrderLinks;
    LIST_ENTRY InInitializationOrderLinks;
    PVOID NtHeadersBase;
    PVOID ImageBase;
    DWORD SizeOfNtImage;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } FullDllName;
    struct { USHORT Length; USHORT MaximumLength; PWSTR Buffer; } BaseDllName;
    DWORD Flags;
    DWORD SizeOfFullImage;
    PVOID EntryPoint;
    WORD LoadCount;
    WORD ModuleIndex;
    PVOID DllBaseOriginal;
    DWORD CheckSum;
    DWORD ModuleLoadFlags;
    DWORD TimeDateStamp;
    PVOID LoadedImports;
    PVOID XexHeaderBase;
} MH_LDR_DATA_TABLE_ENTRY, *PMH_LDR_DATA_TABLE_ENTRY;

static CamTable g_cams = { NULL, 0 };
static bool g_loaded = false;
static char g_appsDir[260];

static MhTitle g_title;              // ejecutable para el que vale g_matchIndex
static bool g_titleKnown = false;
static int g_matchIndex = -1;
static unsigned int g_loggedMissTitle = 0;
static char g_activeName[40] = "direct aim";
static volatile DWORD g_lastActiveMs = 0u;

static MhGuard g_guard;
static MhSession g_session;
static MousehookDiag g_diag;
static MousehookLast g_last;
static volatile LONG g_reloadRequested = 0;
static MhReason g_missReason = MH_NO_LINE;
static MhReason g_loggedReason = MH_OK;
static DWORD g_nextReasonLog = 0u;

static void Mousehook_Invalidate()
{
    g_titleKnown = false;
    g_matchIndex = -1;
    g_activeName[0] = '\0';
    MhSessionReset(&g_session);
}

static void Mousehook_ReadFileLines()
{
    if (g_appsDir[0] == '\0') return;
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\camera_addresses.txt", g_appsDir);
    path[sizeof(path) - 1u] = '\0';
    FILE* in = fopen(path, "rb");
    if (!in) return;
    // A mano y no con <fstream>: arrastraba la biblioteca de C++ a la imagen.
    char line[512];
    size_t n = 0;
    int c = 0;
    while (c != EOF && g_cams.n < static_cast<int>(kCamFileMaxLines)) {
        c = fgetc(in);
        if (c != '\n' && c != EOF) {
            if (n < sizeof(line) - 1u) line[n] = static_cast<char>(c);
            ++n;
            continue;
        }
        line[n < sizeof(line) ? n : sizeof(line) - 1u] = '\0';
        n = 0;
        LearnedCamera e;
        if (CamParseLine(line, &e)) CamTable_Add(g_cams, e);
    }
    fclose(in);
    LogInfo("[MOUSEHOOK] camera_addresses.txt: %d lineas cargadas.", g_cams.n);
}

static void Mousehook_LoadLinesOnce()
{
    if (g_loaded) return;
    g_loaded = true;
    if (!CamTable_Reset(g_cams)) {
        LogError("[MOUSEHOOK] sin memoria para la tabla de camaras: el raton mueve el stick.");
        return;
    }
    Mousehook_ReadFileLines();
    for (size_t k = 0; k < kCamKnownCount && g_cams.n < kMousehookMaxCams; ++k) {
        LearnedCamera e;
        if (CamParseLine(kCamKnownLines[k], &e)) CamTable_Add(g_cams, e);
    }
    LogInfo("[MOUSEHOOK] Tabla de camaras: %d entradas en total.", g_cams.n);
}

// ---------------------------------------------------------------------------
// Operaciones de memoria para mousehook_guard.h
// ---------------------------------------------------------------------------
static bool Mousehook_PageValid(void*, uint32_t addr)
{
    return MmIsAddressValid(reinterpret_cast<PVOID>(addr)) != 0;
}

static uint32_t Mousehook_PageProtect(void*, uint32_t addr)
{
    return static_cast<uint32_t>(XQueryMemoryProtect(reinterpret_cast<LPVOID>(addr)));
}

static bool Mousehook_Read32(void*, uint32_t addr, uint32_t* out)
{
    if (addr == 0u || out == NULL || (addr & 3u) != 0u) return false;
    __try {
        if (!MmIsAddressValid(reinterpret_cast<PVOID>(addr))) return false;
        *out = *reinterpret_cast<volatile uint32_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static int Mousehook_CompareWrite32(void*, uint32_t addr, uint32_t expected, uint32_t value)
{
    if (addr == 0u || (addr & 3u) != 0u) return -1;
    __try {
        if (!MmIsAddressValid(reinterpret_cast<PVOID>(addr))) return 0;
        const LONG before = InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(addr),
                                                       static_cast<LONG>(value), static_cast<LONG>(expected));
        return before == static_cast<LONG>(expected) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

static bool Mousehook_LdrReadable(const MH_LDR_DATA_TABLE_ENTRY* e)
{
    const uint32_t a = reinterpret_cast<uint32_t>(e);
    return a != 0u && (a & 3u) == 0u && MmIsAddressValid(reinterpret_cast<PVOID>(a)) &&
           MmIsAddressValid(reinterpret_cast<PVOID>(a + sizeof(MH_LDR_DATA_TABLE_ENTRY) - 1u));
}

// Entrada del cargador del ejecutable en curso, o NULL. Llamar dentro de __try.
static PMH_LDR_DATA_TABLE_ENTRY Mousehook_TitleEntry()
{
    static void* s_handleExport = NULL;   // XexExecutableModuleHandle: variable fija del kernel
    if (s_handleExport == NULL) s_handleExport = ResolveModuleExport("xboxkrnl.exe", 403u);
    if (s_handleExport == NULL) return NULL;
    PMH_LDR_DATA_TABLE_ENTRY e = *reinterpret_cast<PMH_LDR_DATA_TABLE_ENTRY volatile*>(s_handleExport);
    return Mousehook_LdrReadable(e) ? e : NULL;
}

// Identidad del ejecutable en curso. false si no se puede inspeccionar.
static bool Mousehook_GetTitle(uint32_t titleId, MhTitle* out)
{
    memset(out, 0, sizeof(*out));
    __try {
        PMH_LDR_DATA_TABLE_ENTRY e = Mousehook_TitleEntry();
        if (e == NULL) return false;
        out->titleId = titleId;
        out->module = reinterpret_cast<uint32_t>(e);
        out->stamp = static_cast<uint32_t>(e->TimeDateStamp);
        out->imageBase = reinterpret_cast<uint32_t>(e->ImageBase);
        out->imageSize = static_cast<uint32_t>(e->SizeOfFullImage);
        static void* s_rtlExport = NULL;
        if (s_rtlExport == NULL) s_rtlExport = ResolveModuleExport("xboxkrnl.exe", 299u); // RtlImageXexHeaderField
        if (s_rtlExport != NULL && e->XexHeaderBase != NULL && MmIsAddressValid(e->XexHeaderBase)) {
            typedef PVOID (__stdcall *RtlImageXexHeaderFieldFn)(PVOID, DWORD);
            RtlImageXexHeaderFieldFn rtl = reinterpret_cast<RtlImageXexHeaderFieldFn>(s_rtlExport);
            // XEX_HEADER_EXECUTION_ID = XEX_HEADER_STRUCT(0x400, sizeof(XEX_EXECUTION_ID))
            // = (0x400 << 8) | (0x18 >> 2) = 0x00040006.
            unsigned char* id = reinterpret_cast<unsigned char*>(rtl(e->XexHeaderBase, 0x00040006u));
            if (id != NULL && MmIsAddressValid(id) && MmIsAddressValid(id + 15)) {
                out->version = *reinterpret_cast<volatile uint32_t*>(id + 4);       // Version
                out->execTitleId = *reinterpret_cast<volatile uint32_t*>(id + 12);  // TitleID
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static bool Mousehook_SameTitle(void*, const MhTitle& expected)
{
    MhTitle now;
    return Mousehook_GetTitle(expected.titleId, &now) && MhSameTitle(now, expected);
}

// true si addr cae en una DLL cargada desde la carpeta del juego (Source tiene
// la camara en una). Solo lee la lista del cargador; si algo no cuadra, false.
static bool Mousehook_InTitleDll(void*, uint32_t addr)
{
    __try {
        PMH_LDR_DATA_TABLE_ENTRY exe = Mousehook_TitleEntry();
        if (exe == NULL) return false;
        const uint32_t exeChars = exe->FullDllName.Length / sizeof(WCHAR);
        if (exeChars == 0u || !MmIsAddressValid(exe->FullDllName.Buffer) ||
            !MmIsAddressValid(exe->FullDllName.Buffer + exeChars - 1u)) return false;
        PMH_LDR_DATA_TABLE_ENTRY cur = reinterpret_cast<PMH_LDR_DATA_TABLE_ENTRY>(exe->InLoadOrderLinks.Flink);
        for (int i = 0; i < 96 && cur != exe; ++i) {
            if (!Mousehook_LdrReadable(cur)) return false;
            const uint32_t base = reinterpret_cast<uint32_t>(cur->ImageBase);
            const uint32_t size = static_cast<uint32_t>(cur->SizeOfFullImage);
            if (MhImageSane(base, size) && MhInRange(addr, base, size)) {
                const uint32_t chars = cur->FullDllName.Length / sizeof(WCHAR);
                if (chars == 0u || !MmIsAddressValid(cur->FullDllName.Buffer) ||
                    !MmIsAddressValid(cur->FullDllName.Buffer + chars - 1u)) return false;
                return MhUnderExeFolder(reinterpret_cast<const uint16_t*>(exe->FullDllName.Buffer), exeChars,
                                        reinterpret_cast<const uint16_t*>(cur->FullDllName.Buffer), chars);
            }
            cur = reinterpret_cast<PMH_LDR_DATA_TABLE_ENTRY>(cur->InLoadOrderLinks.Flink);
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static void Mousehook_AddProtected(uint32_t base, uint32_t size)
{
    if (base == 0u || size == 0u || g_guard.protectedCount >= MH_MAX_PROTECTED) return;
    g_guard.protectedRanges[g_guard.protectedCount].start = base;
    g_guard.protectedRanges[g_guard.protectedCount].size = size;
    ++g_guard.protectedCount;
}

// Las ventanas 80-81 y 90-91 ya estan vetadas en mousehook_guard.h; esto cubre
// ademas una imagen que el cargador hubiera puesto en otro sitio.
static void Mousehook_InitGuard(void* pluginModule)
{
    memset(&g_guard, 0, sizeof(g_guard));
    g_guard.ops.pageValid = &Mousehook_PageValid;
    g_guard.ops.pageProtect = &Mousehook_PageProtect;
    g_guard.ops.read32 = &Mousehook_Read32;
    g_guard.ops.compareWrite32 = &Mousehook_CompareWrite32;
    g_guard.ops.inTitleDll = &Mousehook_InTitleDll;
    g_guard.ops.sameTitle = &Mousehook_SameTitle;
    u32 base = 0u, size = 0u;
    if (GetModuleImageRange("xboxkrnl.exe", &base, &size)) Mousehook_AddProtected(base, size);
    if (GetModuleImageRange("xam.xex", &base, &size)) Mousehook_AddProtected(base, size);
    __try {
        const MH_LDR_DATA_TABLE_ENTRY* self = reinterpret_cast<const MH_LDR_DATA_TABLE_ENTRY*>(pluginModule);
        if (Mousehook_LdrReadable(self)) {
            Mousehook_AddProtected(reinterpret_cast<uint32_t>(self->ImageBase),
                                   static_cast<uint32_t>(self->SizeOfFullImage));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Al dejar un juego que tiene lineas, guarda lo que se vio en el: el Manager es
// otro titulo y sin esto nunca podria ensenar la camara del juego.
static void Mousehook_KeepLast()
{
    if (!g_titleKnown || g_diag.reason == MH_NO_TITLE || g_diag.reason == MH_NO_LINE ||
        g_diag.reason == MH_IDENTITY) return;
    memset(&g_last, 0, sizeof(g_last));
    g_last.titleId = g_title.titleId;
    g_last.diag = g_diag;
    _snprintf(g_last.name, sizeof(g_last.name) - 1u, "%s", g_activeName);
}

// Busca la linea del ejecutable en curso. La identidad se relee en cada tick:
// si cambia el titulo o su imagen, se invalida todo y se busca de nuevo.
static MhReason Mousehook_RefreshMatch(uint32_t titleId)
{
    MhTitle t;
    if (!Mousehook_GetTitle(titleId, &t)) {
        Mousehook_Invalidate();
        if (g_loggedMissTitle != titleId) {
            g_loggedMissTitle = titleId;
            LogInfo("[MOUSEHOOK] titulo %08X: no se pudo inspeccionar el ejecutable.", titleId);
        }
        return MH_IDENTITY;
    }
    if (g_titleKnown && MhSameTitle(t, g_title)) return g_matchIndex >= 0 ? MH_OK : g_missReason;

    if (g_titleKnown) LogInfo("[MOUSEHOOK] el ejecutable ha cambiado: camara invalidada.");
    Mousehook_KeepLast();
    Mousehook_Invalidate();
    g_title = t;
    g_titleKnown = true;

    int index = -1;
    g_missReason = MhFindLine(g_cams.v, g_cams.n, t, &index);
    if (g_missReason == MH_OK) {
        _snprintf(g_activeName, sizeof(g_activeName) - 1u, "%s", g_cams.v[index].name);
        g_activeName[sizeof(g_activeName) - 1u] = '\0';
        g_matchIndex = index;
        LogInfo("[MOUSEHOOK] camara '%s' reconocida: title=%08X stamp=%08X base=%08X size=%08X ver=%08X idx=%d.",
                g_activeName, titleId, t.stamp, t.imageBase, t.imageSize, t.version, index);
        return MH_OK;
    }
    if (g_loggedMissTitle != titleId) {
        g_loggedMissTitle = titleId;
        LogInfo("[MOUSEHOOK] titulo %08X: sin linea de camara compatible (stamp=%08X size=%08X ver=%08X).",
                titleId, t.stamp, t.imageSize, t.version);
    }
    return g_missReason;
}

// Publica el resultado del tick y anota los rechazos (una linea por cambio de
// motivo y como mucho una cada 5 s).
static void Mousehook_Report(MhReason r, const MhView& v, bool moved, DWORD now)
{
    g_diag.reason = static_cast<uint32_t>(r);
    g_diag.haveYaw = v.haveYaw;
    g_diag.havePitch = v.havePitch;
    g_diag.yaw = v.yaw;
    g_diag.pitch = v.pitch;
    if (r == MH_OK || r == MH_NO_TITLE || r == MH_NO_LINE || r == MH_OTHER_BUILD || MhIsWaiting(r)) return;
    if (moved) ++g_diag.rejectedWrites;
    g_diag.rejectAddr = v.addr;
    if (r == g_loggedReason || (g_nextReasonLog != 0u && static_cast<LONG>(now - g_nextReasonLog) < 0)) return;
    g_loggedReason = r;
    g_nextReasonLog = now + 5000u;
    LogInfo("[MOUSEHOOK] escritura rechazada: motivo=%d dir=%08X total=%u (el raton vuelve al stick).",
            static_cast<int>(r), v.addr, g_diag.rejectedWrites);
}

static void Mousehook_ClearDiag()
{
    memset(&g_diag, 0, sizeof(g_diag));
    g_diag.reason = MH_NO_TITLE;
}

} // namespace

void Mousehook_Init(const char* appsDir, void* pluginModule)
{
    g_loaded = false;
    g_cams.n = 0;
    g_loggedMissTitle = 0u;
    g_appsDir[0] = '\0';
    g_lastActiveMs = 0u;
    Mousehook_ClearDiag();
    memset(&g_last, 0, sizeof(g_last));
    if (appsDir != NULL) {
        _snprintf(g_appsDir, sizeof(g_appsDir) - 1u, "%s", appsDir);
        g_appsDir[sizeof(g_appsDir) - 1u] = '\0';
    }
    Mousehook_Invalidate();
    Mousehook_InitGuard(pluginModule);
    Mousehook_LoadLinesOnce();
}

void Mousehook_Shutdown()
{
    // Solo desde el hilo principal, con el bucle ya terminado: nadie mas lee la tabla.
    Mousehook_Invalidate();
    CamTable_Free(g_cams);
}

void Mousehook_OnTitleChanged(uint32_t titleId)
{
    (void)titleId;
    g_loggedMissTitle = 0u;
    g_loggedReason = MH_OK;
    Mousehook_KeepLast();
    Mousehook_ClearDiag();
    Mousehook_Invalidate();
}

bool Mousehook_IsMatched()
{
    return g_matchIndex >= 0;
}

const char* Mousehook_ActiveName()
{
    return g_activeName;
}

unsigned int Mousehook_LastActiveMs()
{
    return static_cast<unsigned int>(g_lastActiveMs);
}

unsigned int Mousehook_LoadedLineCount()
{
    return static_cast<unsigned int>(g_cams.n);
}

void Mousehook_GetDiag(MousehookDiag* out)
{
    if (out != NULL) *out = g_diag;
}

void Mousehook_GetLast(MousehookLast* out)
{
    if (out != NULL) *out = g_last;
}

void Mousehook_RequestReload()
{
    InterlockedExchange(&g_reloadRequested, 1);
}

// Solo desde el hilo principal: g_cams no tiene lock.
void Mousehook_Poll()
{
    if (InterlockedExchange(&g_reloadRequested, 0) == 0) return;
    g_loaded = false;
    g_loggedMissTitle = 0u;
    Mousehook_Invalidate();
    Mousehook_LoadLinesOnce();
}

bool Mousehook_Tick(uint32_t titleId, int32_t dx, int32_t dy)
{
    const DWORD now = AnyLink_NowMs();
    const bool moved = dx != 0 || dy != 0;
    MhView view;
    memset(&view, 0, sizeof(view));
    MhReason r = MH_NO_TITLE;
    if (g_loaded && g_cams.n != 0 && titleId != 0u) r = Mousehook_RefreshMatch(titleId);
    if (r == MH_OK) {
        KbmConfig kcfg;
        Kbm_GetEffectiveConfig(kcfg);
        const MhMove move = MhBuildMove(kcfg.mouseSensitivity, kcfg.mhSensitivity,
                                        kcfg.mhInvertX != 0u, kcfg.mhInvertY != 0u, dx, dy);
        r = MhStep(g_guard, g_title, g_cams.v[g_matchIndex], &g_session, static_cast<uint32_t>(now), move, &view);
    }
    Mousehook_Report(r, view, moved, now);
    if (r != MH_OK) return false;
    g_lastActiveMs = now;   // con el raton quieto tambien: la camara sigue siendo valida
    return true;
}

#else // !_XBOX

#include <string.h>

void Mousehook_Init(const char*, void*) {}
void Mousehook_Shutdown() {}
void Mousehook_OnTitleChanged(uint32_t) {}
bool Mousehook_Tick(uint32_t, int32_t, int32_t) { return false; }
bool Mousehook_IsMatched() { return false; }
const char* Mousehook_ActiveName() { return ""; }
unsigned int Mousehook_LastActiveMs() { return 0u; }
unsigned int Mousehook_LoadedLineCount() { return 0u; }
void Mousehook_GetDiag(MousehookDiag* out) { if (out) memset(out, 0, sizeof(*out)); }
void Mousehook_GetLast(MousehookLast* out) { if (out) memset(out, 0, sizeof(*out)); }
void Mousehook_RequestReload() {}
void Mousehook_Poll() {}

#endif
