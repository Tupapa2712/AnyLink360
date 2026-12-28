// SPDX-License-Identifier: GPL-3.0-or-later
// Bloques que solo existen cuando hacen falta: OnceBuffer, el freno por memoria baja, la
// marca de pilas y los modulos de consola del informe de dispositivo y de la carga AIC8800,
// con cada reserva fallando y miles de vueltas.
#include "x12a_test.h"
#include <windows.h>
#define _XBOX 1
#include "fake360/pool.h"

static unsigned __int64 g_ms = 1000u;
unsigned __int64 FakeTimeBase() { return g_ms * 50000u; }
static void FakeSleep(DWORD ms) { g_ms += ms ? ms : 1u; }
static void Pool() { CHECK(g_blocks.empty() && g_liveBytes == 0u); g_allocs = 0; g_failAt = -1; g_failLeft = 0; }

#include "src/mem_guard.h"
#include "src/health.h"
#include "src/stack_mark.h"

// --- OnceBuffer ------------------------------------------------------------------------
#include "src/once_buffer.h"
static OnceBuffer g_race = NULL;
static DWORD WINAPI RaceThread(LPVOID out) {
    *static_cast<void**>(out) = OnceBuffer_Get(g_race);
    return 0;
}
static void TestOnce() {
    OnceBuffer b = NULL;
    CHECK(OnceBuffer_Get(b) == NULL && OnceBuffer_Take(b) == NULL);
    g_failAt = 0; g_failLeft = 2;
    CHECK(!OnceBuffer_Ensure(b, 5000u) && !OnceBuffer_Ensure(b, 5000u) && b == NULL);
    u8* const p = static_cast<u8*>(OnceBuffer_Ensure(b, 5000u));
    CHECK(p != NULL && OnceBuffer_Ensure(b, 5000u) == p && g_allocs == 3 && g_blocks.size() == 1u);
    bool zero = p != NULL;
    for (int i = 0; zero && i < 5000; ++i) zero = p[i] == 0u;
    CHECK(zero);
    CHECK(OnceBuffer_Take(b) == p && b == NULL && OnceBuffer_Get(b) == NULL);
    SysMem_Free(p);
    CHECK(OnceBuffer_Ensure(b, 16u) != NULL);
    SysMem_Free(OnceBuffer_Take(b));
    void* seen = &seen;
    HANDLE t = CreateThread(NULL, 0, RaceThread, &seen, 0, NULL);
    void* const mine = OnceBuffer_Ensure(g_race, 64u);
    WaitForSingleObject(t, INFINITE); CloseHandle(t);
    CHECK(seen == NULL || seen == mine);
    SysMem_Free(OnceBuffer_Take(g_race));
    Pool();
}

// --- Freno -----------------------------------------------------------------------------
static int g_chunks = 0, g_most = 0, g_limit = 0;
static void* Take(unsigned n) { if (g_chunks >= g_limit) return NULL; if (++g_chunks > g_most) g_most = g_chunks; return malloc(n); }
static void Give(void* p) { --g_chunks; free(p); }
static void TestGuard() {
    CHECK(MemGuard_ClampKb(0) == 0u && MemGuard_ClampKb(128) == kMemGuardDefaultKb && MemGuard_ClampKb(-1) == kMemGuardDefaultKb &&
          MemGuard_ClampKb(256) == 256u && MemGuard_ClampKb(5000) == kMemGuardMaxKb);
    CHECK(MemGuard_TotalKb(1u, 0u) == 1u && MemGuard_TotalKb(48u * 1024u, 128u) == 176u);
    CHECK(MemGuard_Ask(true, 176u, 48u * 1024u, 128u) == MEMG_OPEN && MemGuard_Ask(true, 175u, 48u * 1024u, 128u) == MEMG_TRY);
    CHECK(MemGuard_Ask(false, 0u, 48u * 1024u, 128u) == MEMG_OPEN);     // sin contador no se frena a nadie
    CHECK(MemGuard_Ask(true, 0u, 48u * 1024u, 0u) == MEMG_OPEN && MemGuard_Ask(true, 0u, 0u, 128u) == MEMG_OPEN);
    // La reserva de prueba falla en cada trozo y siempre lo devuelve todo.
    const int all = static_cast<int>(176u / 64u + 1u);
    for (g_limit = 0; g_limit <= all + 2; ++g_limit) {
        CHECK(MemGuard_Probe(48u * 1024u, 128u, Take, Give) == (g_limit >= all) && g_chunks == 0);
    }
    CHECK(g_most == all && all * 64 >= 176);
    MemWait w = { false, false, 0u };
    CHECK(MemWait_Due(w, 0xFFFFFF00u) && MemWait_Failed(w, 0xFFFFFF00u));
    CHECK(!MemWait_Due(w, 0xFFFFFFF0u) && MemWait_Due(w, 0xFFFFFF00u + kMemGuardRetryMs));   // el reloj da la vuelta
    CHECK(!MemWait_Failed(w, 5000u));
    MemWait_Try(w); CHECK(MemWait_Due(w, 0u) && !MemWait_Failed(w, 6000u));     // cabia y luego no: sin repetir aviso
    MemWait_Clear(w); CHECK(MemWait_Due(w, 0u) && MemWait_Failed(w, 1u));
}

// --- Pilas ------------------------------------------------------------------------------
static void TestStack() {
    static __declspec(align(16)) u8 fake[0x4000];
    const size_t lo = reinterpret_cast<size_t>(fake), hi = lo + sizeof(fake);
    const size_t sp = hi - 0x800u;
    memset(fake, 0, sizeof(fake));
    CHECK(StackMark_Plausible(lo, hi, sp) && !StackMark_Plausible(lo, hi, hi) && !StackMark_Plausible(0u, hi, sp) &&
          !StackMark_Plausible(hi, lo, sp) && !StackMark_Plausible(lo, lo + 0x1000u, lo + 16u));
    StackMark m[HS_COUNT]; memset(m, 0, sizeof(m));
    memset(fake + sizeof(fake) - 0x800u, 0x77, 0x800u);
    StackMark_Fill(lo, sp);
    bool kept = true;
    for (size_t i = sizeof(fake) - 0x800u; i < sizeof(fake); ++i) kept = kept && fake[i] == 0x77;
    CHECK(kept && fake[sizeof(fake) - 0x800u - 1u] == 0u);      // ni la pila en uso ni el hueco
    StackMark_Begin(m[0], lo, hi);
    StackMark_Read(m[0]);
    CHECK(m[0].used == 0x800u + kStackKeepBytes && m[0].total == sizeof(fake));
    fake[0x2000] = 1; StackMark_Read(m[0]);
    CHECK(m[0].used == 0x2000u);
    fake[0x2000] = 0x5A; StackMark_Read(m[0]);
    CHECK(m[0].used == 0x2000u);        // el maximo no baja
    char line[200];
    StackMark_Format(m, line, sizeof(line));
    CHECK(strstr(line, "=8192/16384") != NULL);
    for (int i = 0; i < HS_COUNT; ++i) { m[i].used = 1048576u; m[i].total = 1048576u; }
    for (size_t cap = 1u; cap < sizeof(line); ++cap) {
        memset(line, 0x55, sizeof(line));
        StackMark_Format(m, line, cap);
        CHECK(strlen(line) < cap && line[cap] == 0x55);
    }
    char big[1024]; StackMark_Format(m, big, sizeof(big));
    for (int i = 0; i < HS_COUNT; ++i) CHECK(strstr(big, StackMark_Name(i)) != NULL && strcmp(StackMark_Name(i), "?") != 0);
}

// --- Lo que rodea a los dos modulos --------------------------------------------------------
#define Sleep FakeSleep
#include "src/device_report.cpp"
#undef NT_SUCCESS
#include "src/wifi/aic8800/aic_usb_boot.cpp"
#undef Sleep

static int g_errors = 0;
static char g_lastError[600];
void LogInfo(const char*, ...) {}
void LogError(const char* f, ...) { ++g_errors; va_list a; va_start(a, f); _vsnprintf(g_lastError, sizeof(g_lastError) - 1u, f, a); va_end(a); }
void Health_StackMark(int) {}
void Health_StackLeave(int) {}
bool IsMemoryAddressValid(const void* p) { return p != NULL; }
extern "C" unsigned long AnyLink360_GetBuildVariant() { return 1u; }
u16 UsbBt_KernelBuild() { return 17559u; }
bool UsbdDpc_IsSerialized() { return true; }
bool UsbdDpc_IsQueued() { return true; }
static bool g_oneUsb = false;
bool HidUsb_GetSlotStatus(u32 i, HidUsbStatus& st) { memset(&st, 0, sizeof(st)); if (i != 0u || !g_oneUsb) return false; st.attached = true; st.vid = 0x054Cu; st.pid = 0x0CE6u; return true; }
bool BtHid_GetSlotStatus(u32, HidUsbStatus&) { return false; }
bool BtHid_GetSlotMac(u32, char*) { return false; }
bool BleHogp_GetConnectedMac(char*) { return false; }
bool BleHogp_GetDisplayName(char*) { return false; }
void HidUsb_RequestDescriptors(u32) {}

// --- Informe de dispositivo -------------------------------------------------------------------
static void Match(int k) {
    u8 dev[18] = { 18, 1 }, cfg[64] = { 9, 4, 0, 0, 1, 3, 0, 0, 0, 7, 5, 0x81, 3, 64, 0, 1 };
    dev[8] = static_cast<u8>(k); dev[10] = 1u;
    cfg[2] = static_cast<u8>(k & 7);
    DevReport_NoteMatch(cfg, dev);
}
static bool ReadNone(void*, u8, u16, u16, u8*, u16, u16* got) { *got = 0u; return false; }
static void FreeReport() { void* kept[3]; const int n = DevReport_TakeMemory(kept); CHECK(n == 3); for (int i = 0; i < n; ++i) SysMem_Free(kept[i]); }

static void TestReport(const char* dir) {
    AnyLinkDevReportInfo info;
    char path[600];
    // Antes de reservar: el DPC, la entrada y el Manager llegan y no pasa nada.
    for (int i = 0; i < 40; ++i) Match(i);
    CHECK(g_seenCount == 0 && g_allocs == 0);
    DevReport_ReadUsbDescriptors(ReadNone, NULL);
    DevReport_CaptureInput(DEVREP_SRC_USB, 0, reinterpret_cast<const u8*>("abc"), 3u);
    CHECK(DevReport_Ipc(ANYLINK_DEVREP_REFRESH, 0u, &info) == 1u && info.count == 0u);
    DevReport_Tick();
    // Sin memoria al arrancar: sin tabla de MatchDevice y lo demas igual.
    g_failAt = 0; g_failLeft = 1;
    CHECK(!DevReport_Prepare());
    Match(1);
    CHECK(g_seenCount == 0);
    CHECK(DevReport_Prepare() && DevReport_Prepare() && g_blocks.size() == 1u);
    for (int i = 0; i < 40; ++i) Match(i);
    CHECK(g_seenCount == kSeenDevices);
    DevReport_SetDir(dir);
    g_oneUsb = true;
    CHECK(DevReport_Ipc(ANYLINK_DEVREP_REFRESH, 0u, &info) == 1u && info.count > 1u);
    // Falla cada una de las dos reservas del informe: no empieza y la siguiente vez si.
    for (int at = 0; at < 2; ++at) {
        FreeReport();
        CHECK(DevReport_Prepare());
        g_allocs = 0; g_failAt = at; g_failLeft = 1;
        const int before = g_errors;
        CHECK(DevReport_Ipc(ANYLINK_DEVREP_START, 0u, &info) == 0u && g_errors == before + 1 && g_state == REPORT_IDLE);
    }
    size_t steady = 0u;
    for (int i = 0; i < 2000; ++i) {
        CHECK(DevReport_Ipc(ANYLINK_DEVREP_START, 0u, &info) == 1u);
        DevReport_ReadUsbDescriptors(ReadNone, NULL);
        DevReport_CaptureInput(DEVREP_SRC_USB, 0, reinterpret_cast<const u8*>("abc"), 3u);
        DevReport_DescriptorsDone();
        DevReport_PortScanDone(NULL, 0);
        g_ms += 20000u;
        if (i % 100 == 0) { DevReport_Tick(); CHECK(g_state == REPORT_DONE); }
        else InterlockedExchange(&g_state, REPORT_IDLE);
        if (i == 0) steady = g_liveBytes;
        if (g_liveBytes != steady) { CHECK(!"crece"); break; }
    }
    _snprintf(path, sizeof(path), "%s\\%s", dir, g_fileName);
    CHECK(remove(path) == 0);
    // Descarga en plena captura.
    CHECK(DevReport_Ipc(ANYLINK_DEVREP_START, 0u, &info) == 1u);
    FreeReport();
    Match(3);
    DevReport_CaptureInput(DEVREP_SRC_USB, 0, reinterpret_cast<const u8*>("abc"), 3u);
    DevReport_ReadUsbDescriptors(ReadNone, NULL);
    DevReport_Tick();
    CHECK(DevReport_Ipc(ANYLINK_DEVREP_REFRESH, 0u, &info) == 1u);
    Pool();
}

// --- Carga del firmware AIC8800 ------------------------------------------------------------------
const char* const kAicFwDirs[] = { "x" };
const int kAicFwDirCount = 1;
static AicResult g_loadResult = AIC_OK;
static bool g_loadNoReply = false;  // la ultima orden: el chip arranca y no contesta
static bool g_loadTouches = true, g_loadUnplugs = false, g_loadThrows = false;
static int g_loads = 0, g_budgetTaken = 0, g_outStuck = 0, g_stuckInLoad = 0;
u32 Aic_BuildMessage(u8* out, u32, u16, const u8*, u32) { memset(out, 0, 20u); return 20u; }
bool Aic_FindReply(const u8*, u32, u16, const u8**, u32*) { return true; }
static int g_devNode = 0;
int AicFw_PickFolder(const char* const*, int, u32, AicFolder* out) { memset(out, 0, sizeof(*out)); return AIC_FOLDER_COMPLETE; }
void AicFw_BindFiles(AicFolder*, AicFiles* out) { memset(out, 0, sizeof(*out)); }
const char* Aic_MainFileFor(u32) { return "main"; }
const char* Aic_TableFileFor(u32) { return "tabla"; }
const char* Aic_PatchFileFor(u32) { return "parche"; }
void Aic_Init(AicLoader* l, const AicIo& io, const AicFiles& files) { memset(l, 0, sizeof(*l)); l->io = io; l->files = files; }
AicResult Aic_Load(AicLoader* l) {
    ++g_loads;
    if (g_stuckInLoad != 0) { g_outStuck = g_stuckInLoad; g_stuckInLoad = 0; }   // envios que no terminan hasta cancelarlos
    memset(l->file, 0, sizeof(l->file));
    l->touched = g_loadTouches;
    if (g_loadThrows) RaiseException(0xE0000001u, 0, 0, NULL);
    for (int i = 0; i < 20 && !l->io.aborted(l->io.user); ++i) {
        u8 b[64] = { 0 };
        if (g_loadUnplugs && i == 7) AicBoot_RemoveDevice(&g_devNode);
        if (!l->io.send(l->io.user, b, sizeof(b)) || l->io.recv(l->io.user, b, sizeof(b)) < 0) return AIC_ERR_USB;
    }
    if (g_loadResult == AIC_OK) {
        u8 b[16] = { 0 };
        g_loadNoReply = true;
        const bool sent = l->io.send(l->io.user, b, sizeof(b));
        g_loadNoReply = false;
        if (!sent) return AIC_ERR_USB;
    }
    return g_loadResult;
}
bool Aic_BudgetTake(AicBudget*, u32) { ++g_budgetTaken; return true; }
void Aic_BudgetRefund(AicBudget*) { --g_budgetTaken; }
void Aic_BudgetSuccess(AicBudget*, u32) {}
void BtAic_NoteLoaded(const char*) {}
int UsbModeSwitch_GetMode() { return 1; }
bool UsbBt_BootGuardReadyForEnet() { return true; }
static int g_removedDone = 0, g_openEps = 0;
static bool g_outBeforeIn = false;  // se envio sin tener puesta la recepcion
static NTSTATUS AddDone(void*, NTSTATUS) { return 0; }
static NTSTATUS RemoveDone(void*) { ++g_removedDone; return 0; }
static void Cancel(void* t) { if (t == &g_ab.rx) OnRxComplete(NULL, 0xC0000120L); else OnTransferComplete(NULL, 0xC0000120L); }
void* ResolveModuleExport(const char*, u32 ord) {
    return ord == 740u ? reinterpret_cast<void*>(AddDone) : (ord == 751u ? reinterpret_cast<void*>(RemoveDone) : reinterpret_cast<void*>(Cancel));
}
long UsbdDpc_OpenDefaultEndpoint(void*, u32* ep, u32) { *ep = 0x100u; ++g_openEps; return 0; }
long UsbdDpc_OpenEndpoint(void*, u8, u8 addr, u16, u8, u32* ep, u32) { *ep = addr; ++g_openEps; return 0; }
void UsbdDpc_CloseEndpoint(void*, void*, bool) { --g_openEps; OnTransferComplete(NULL, 0); }
void UsbdDpc_RemoveComplete(void*) { ++g_removedDone; }
void UsbdDpc_CancelAsync(void* t) { Cancel(t); }
void UsbdDpc_DrainFromDpc() {}
bool UsbdDpc_QueueAsync(void*, void* p) {
    static const u8 cfg[] = { 9,2,32,0,1,1,0,0x80,50, 9,4,0,0,2,0xFF,0,0,0, 7,5,0x01,2,0,2,0, 7,5,0x82,2,0,2,0 };
    UsbTrb* const t = static_cast<UsbTrb*>(p);
    if (t == &g_ab.rx) return true;     // espera a que el chip conteste
    if (t->endpoint == 0x100u) {
        const UsbControlTrb* const c = static_cast<const UsbControlTrb*>(p);
        if (c->bRequest == 6u) { memcpy(t->buffer, cfg, sizeof(cfg)); t->length = sizeof(cfg); }
        else if (c->bRequest == 8u) *static_cast<u8*>(t->buffer) = 1u;
    }
    if (t->endpoint == 0x01u) {
        if (InterlockedCompareExchange(&g_ab.rxPending, 0, 0) == 0) g_outBeforeIn = true;
        if (g_outStuck > 0) { --g_outStuck; return true; }
        OnTransferComplete(NULL, 0);
        if (!g_loadNoReply) { t->length = 0u; g_ab.rx.length = 64u; OnRxComplete(NULL, 0); }
        return true;
    }
    OnTransferComplete(NULL, 0);
    return true;
}
HANDLE WifiSys_StartThread(LPTHREAD_START_ROUTINE, DWORD, DWORD*) { return NULL; }

static void PlugAic() {
    u8 ifDesc[9] = { 9, 4, 0, 0, 2, 0xFF, 0, 0, 0 };
    CHECK(AicBoot_MatchInterface(ifDesc, 0xA69Cu, 0x8D80u) && AicBoot_TryAddDevice(&g_devNode, 0xA69Cu, 0x8D80u));
}
static void TestAic() {
    CHECK(AicBoot_Initialize());
    for (int i = 0; i < 6000; ++i) {
        g_loadTouches = (i % 3) != 0; g_loadUnplugs = (i % 4) == 1; g_loadThrows = (i % 50) == 7;
        g_loadResult = (i % 5) == 2 ? AIC_ERR_BAD_FILE : ((i % 5) == 3 ? AIC_ERR_CHIP : AIC_OK);
        PlugAic();
        const int loads = g_loads;
        if (g_loadThrows) {
            BootThreadProc(NULL);       // la excepcion la recoge el hilo y tambien suelta el bloque
            CHECK(g_ab.quarantine && g_blocks.empty());
            g_ab.quarantine = false; g_ab.device = NULL; g_openEps = 0;
            continue;
        }
        for (int k = 0; k < 6; ++k) Service();
        CHECK(g_loads == loads + 1 && g_blocks.empty() && g_loader == NULL);
        AicBoot_RemoveDevice(&g_devNode);
        for (int k = 0; k < 3; ++k) Service();
        if (g_ab.device != NULL || g_openEps != 0) { CHECK(!"no se ha soltado"); break; }
    }
    // El primer envio no termina: se recupera y vuelve a cargar; a la tercera se para.
    g_loadTouches = g_loadUnplugs = g_loadThrows = false; g_loadResult = AIC_OK;
    static const int kStuck[3] = { 1, 2, 1000 };
    for (int i = 0; i < 3; ++i) {
        PlugAic();
        const int before = g_loads;
        g_stuckInLoad = kStuck[i];
        for (int k = 0; k < 6; ++k) Service();
        g_outStuck = 0;
        CHECK(g_loads == before + (i == 0 ? 2 : 3) && !g_ab.quarantine && g_openEps == 3);
        CHECK(g_ab.phase == (i == 2 ? PH_HOLD : PH_STARTED));
        AicBoot_RemoveDevice(&g_devNode);
        for (int k = 0; k < 3; ++k) Service();
        CHECK(g_ab.device == NULL && g_openEps == 0 && g_ab.rxPending == 0);
    }
    // La ROM no acepta ni el primer comando: tres pruebas en total y se deja quieta.
    for (int i = 0; i < 3; ++i) {
        const int before = g_loads;
        g_outStuck = i == 2 ? 1000 : i + 1;
        PlugAic();
        for (int k = 0; k < 6; ++k) Service();
        CHECK(!g_ab.quarantine && (i != 2 || g_ab.rxPending == 0));
        CHECK(i != 2 || g_outStuck == 997);
        CHECK(g_loads == before + (i == 2 ? 0 : 1) && g_ab.phase == (i == 2 ? PH_HOLD : PH_STARTED));
        g_outStuck = 0;
        AicBoot_RemoveDevice(&g_devNode);
        for (int k = 0; k < 3; ++k) Service();
        CHECK(g_ab.device == NULL && g_openEps == 0);
    }
    CHECK(!g_outBeforeIn);
    // Sin memoria: no gasta intentos de carga, avisa una vez y al volver el sitio carga.
    g_loadTouches = true; g_loadUnplugs = g_loadThrows = false; g_loadResult = AIC_OK;
    PlugAic();
    g_allocs = 0; g_failAt = 0; g_failLeft = 3;
    const int errors = g_errors, taken = g_budgetTaken, loads = g_loads;
    for (int k = 0; k < 10; ++k) { Service(); g_ms += 100u; }
    CHECK(g_errors == errors + 1 && g_budgetTaken == taken && g_loads == loads && g_allocs == 1);
    for (int k = 0; k < 600; ++k) { Service(); g_ms += 100u; }
    CHECK(g_loads == loads + 1 && g_blocks.empty());
    AicBoot_RemoveDevice(&g_devNode);
    Service(); Service();
    // Nunca hay: acaba parado con su motivo, y se puede desenchufar.
    PlugAic();
    g_allocs = 0; g_failAt = 0; g_failLeft = 1000000;
    for (int k = 0; k < 4000; ++k) { Service(); g_ms += 100u; }
    AicBootStatus st; AicBoot_GetStatus(&st);
    CHECK(st.state == AIC_BOOT_FAILED && strcmp(st.reason, "sin memoria") == 0 && g_allocs == kMaxRechecks + 1);
    AicBoot_RemoveDevice(&g_devNode);
    Service(); Service();
    CHECK(g_ab.device == NULL && g_openEps == 0);
    Pool();
}

int main(int argc, char** argv) {
    TestOnce(); TestGuard(); TestStack(); TestReport(argc > 1 ? argv[1] : "."); TestAic();
    CHECK(g_blocks.empty());
    return Finish("test_mem_tables");
}
