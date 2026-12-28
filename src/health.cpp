// SPDX-License-Identifier: GPL-3.0-or-later
#include "health.h"

#ifdef _XBOX
#include <xtl.h>
#include "anylink_time.h"
#include "build_id.h"
#include "config_store.h"
#include "lockfree_port.h"
#include "logger.h"
#include "safe_boot.h"
#include "sys_mem.h"
#include "usb_enet.h"
#include "xbox_hooks.h"

HealthBeat g_healthBeats[HT_COUNT];

void Health_Beat(int thread, const char* step) {
    HealthBeat& b = g_healthBeats[thread];
    b.lastMs = AnyLink_NowMs();
    b.step = step;
    b.on = 1u;
    if (Config_GetDiagVerbose()) Health_StackMark(thread);
}

void Health_Stop(int thread) {
    g_healthBeats[thread].on = 0u;
    if (Config_GetDiagVerbose()) Health_StackLeave(thread);
}

// --- Memoria ---------------------------------------------------------------------
// Statistics de memoria del kernel (4 KB por pagina). El kernel rechaza cualquier
// tamano que no sea 104. Disposicion publicada en xenia (BSD).
struct MmSection360 {
    ULONG availablePages;
    ULONG totalVirtualBytes;
    ULONG reservedVirtualBytes;
    ULONG physicalPages;
    ULONG poolPages;
    ULONG otherPages[6];
};
struct MmStatistics360 {
    ULONG size;
    ULONG totalPhysicalPages;
    ULONG kernelPages;
    MmSection360 title;
    MmSection360 system;
    ULONG highestPhysicalPage;
};
typedef char assert_mm_statistics_360[(sizeof(MmStatistics360) == 104u) ? 1 : -1];
extern "C" {
    LONG    __stdcall MmQueryStatistics(MmStatistics360* statistics);
    BOOLEAN __stdcall MmIsAddressValid(PVOID address);
    PVOID   __stdcall MmAllocatePhysicalMemory(DWORD type, DWORD bytes, DWORD protect);
    VOID    __stdcall MmFreePhysicalMemory(DWORD type, PVOID base);
}

void Health_ReadMemory(HealthMemory& out) {
    MmStatistics360 mm;
    memset(&mm, 0, sizeof(mm));
    mm.size = sizeof(mm);
    memset(&out, 0, sizeof(out));
    __try {
        if (MmQueryStatistics(&mm) >= 0 && mm.size == sizeof(mm) &&
            Health_MemPlausible(mm.totalPhysicalPages, mm.title.availablePages,
                                mm.system.availablePages, mm.system.poolPages)) {
            out.ok = true;
            out.titleFreeKb = mm.title.availablePages * 4u;
            out.systemFreeKb = mm.system.availablePages * 4u;
            out.systemPoolKb = mm.system.poolPages * 4u;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// --- Freno por memoria baja --------------------------------------------------------
static volatile LONG g_memGuardKb = static_cast<LONG>(kMemGuardDefaultKb);

void Health_SetMemGuard(unsigned kb) { InterlockedExchange(&g_memGuardKb, static_cast<LONG>(kb)); }

static void* PhysicalAlloc(unsigned bytes) { return MmAllocatePhysicalMemory(2u, bytes, PAGE_READWRITE); }
static void PhysicalFree(void* p) { if (p) MmFreePhysicalMemory(2u, p); }

bool Health_MayOpen(const char* who, LangText notice, MemWait& wait, unsigned needBytes, bool physical) {
    const unsigned now = AnyLink_NowMs();
    if (!MemWait_Due(wait, now)) return false;
    const unsigned margin = static_cast<unsigned>(LfLoad(&g_memGuardKb));
    HealthMemory mem;
    Health_ReadMemory(mem);
    bool ok = MemGuard_Ask(mem.ok, mem.systemFreeKb, needBytes, margin) == MEMG_OPEN;
    if (!ok) {
        ok = physical ? MemGuard_Probe(needBytes, margin, PhysicalAlloc, PhysicalFree)
                      : MemGuard_Probe(needBytes, margin, SysMem_Alloc, SysMem_Free);
        if (ok) {
            LogInfo("[MEMORIA] %s: el contador marca %u KB libres y hacen falta %u, pero la reserva de prueba cabe; "
                    "se abre.", who, mem.systemFreeKb, MemGuard_TotalKb(needBytes, margin));
        }
    }
    if (ok) {
        if (wait.waiting) LogInfo("[MEMORIA] %s: ya hay sitio.", who);
        MemWait_Try(wait);
        return true;
    }
    if (MemWait_Failed(wait, now)) {
        LogError("[MEMORIA] %s sin abrir: pide %u KB y deja %u de margen (mem_guard_kb), y quedan %u KB del sistema. "
                 "El resto sigue.", who, MemGuard_TotalKb(needBytes, 0u), margin, mem.systemFreeKb);
        ShowConsoleNotification(LT(notice));
    }
    return false;
}

void Health_NoMemory(const char* who, LangText notice, MemWait& wait, unsigned needBytes) {
    if (!MemWait_Failed(wait, AnyLink_NowMs())) return;
    LogError("[MEMORIA] %s sin abrir: no se han podido reservar %u KB. El resto sigue.", who,
             MemGuard_TotalKb(needBytes, 0u));
    ShowConsoleNotification(LT(notice));
}

// --- Pilas ---------------------------------------------------------------------------
static StackMark g_stacks[HS_COUNT];
static volatile LONG g_stackRound = 1;

// PCR del kernel: StackBase (la direccion alta) y StackLimit (la baja).
static __forceinline unsigned PcrStackBase() { unsigned v; __asm { lwz v, 0x70(r13) } return v; }
static __forceinline unsigned PcrStackLimit() { unsigned v; __asm { lwz v, 0x74(r13) } return v; }

static __declspec(noinline) void FillStack(size_t lo) {
    volatile unsigned here = 0u;
    StackMark_Fill(lo, reinterpret_cast<size_t>(&here));
}

void Health_StackMark(int id) {
    if (!Config_GetDiagVerbose() || KeGetCurrentIrql360() != 0u) return;
    volatile unsigned here = 0u;
    const size_t sp = reinterpret_cast<size_t>(&here);
    StackMark& m = g_stacks[id];
    const unsigned round = static_cast<unsigned>(g_stackRound);
    __try {
        if (!StackMark_Inside(m, sp)) {     // la primera vez, u otro hilo con el mismo papel
            if (m.starts >= kStackMaxStarts) return;
            ++m.starts;
            m.lo = 0u;
            const size_t lo = PcrStackLimit(), hi = PcrStackBase();
            if (!StackMark_Plausible(lo, hi, sp)) return;
            for (size_t page = lo; page < sp; page += 4096u) {
                if (!MmIsAddressValid(reinterpret_cast<PVOID>(page))) return;
            }
            FillStack(lo);
            StackMark_Begin(m, lo, hi);
        } else if (m.round == round) {
            return;
        }
        m.round = round;
        StackMark_Read(m);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        m.lo = 0u;
        m.starts = kStackMaxStarts;
    }
}

void Health_StackLeave(int id) {
    volatile unsigned here = 0u;
    StackMark& m = g_stacks[id];
    // Quien cierra puede ser otro hilo: entonces no se toca esa pila.
    if (!StackMark_Inside(m, reinterpret_cast<size_t>(&here)) || KeGetCurrentIrql360() != 0u) return;
    __try {
        StackMark_Read(m);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    m.lo = 0u;
}

void Health_BeatReport(char* out, size_t cap) { Health_FormatBeats(g_healthBeats, AnyLink_NowMs(), out, cap); }

void Health_StackReport(char* out, size_t cap) {
    StackMark_Format(g_stacks, out, cap);
    InterlockedIncrement(&g_stackRound);
}

// --- Aviso de apagado ------------------------------------------------------------
// HalRegisterPowerDownNotification (xboxkrnl 38). La posicion de los campos no esta
// documentada: los demas avisos del kernel llevan la lista detras y xkelib la pone
// delante (asi no se enlazaba). Se prueban las dos y se queda la que el kernel enlaza.
union PowerDownEntry {
    struct { void (*routine)(void); LONG priority; LIST_ENTRY link; } listLast;
    struct { LIST_ENTRY link; void (*routine)(void); LONG priority; } listFirst;
};
typedef void (__stdcall *HalRegisterPowerDown_t)(PowerDownEntry* entry, BOOLEAN insert);

namespace {
char             g_path[260] = "";
volatile LONG    g_dirReady = 0;
volatile LONG    g_orderly = 0;         // pide la marca
volatile LONG    g_orderlySaved = 0;    // la marca ya esta en el disco
bool             g_notify = false;
bool             g_previousDone = false;
bool             g_fileOk = false;
unsigned int     g_seq = 0u;
unsigned int     g_startMs = 0u;
unsigned int     g_lastSaveMs = 0u;
unsigned int     g_lastReportMs = 0u;
unsigned int     g_orderlyMs = 0u;
unsigned int     g_saveRetries = 0u;
bool             g_firstReport = true;
HealthWatch      g_watch;
PowerDownEntry   g_powerDown[2];        // una por orden probado: ninguna se reutiliza
PowerDownEntry*  g_powerDownUsed = NULL;

void WaitForMark(DWORD maxMs) {
    InterlockedExchange(&g_orderly, 1);
    LogWake();
    for (DWORD waited = 0u; waited < maxMs && LfLoad(&g_orderlySaved) == 0; waited += 5u) Sleep(5);
}

// La llama el kernel al apagar o reiniciar. Nada de disco aqui: lo hace el hilo del
// registro, y se le espera poco para no retrasar el apagado.
void OnPowerDown(void) {
    if (KeGetCurrentIrql360() >= 2u) {
        InterlockedExchange(&g_orderly, 1);
        LogWake();
        return;
    }
    WaitForMark(150u);
}

bool TryPowerDown(HalRegisterPowerDown_t reg, bool listLast) {
    PowerDownEntry& entry = g_powerDown[listLast ? 0 : 1];
    LIST_ENTRY& link = listLast ? entry.listLast.link : entry.listFirst.link;
    void (*&routine)(void) = listLast ? entry.listLast.routine : entry.listFirst.routine;
    LONG& priority = listLast ? entry.listLast.priority : entry.listFirst.priority;
    routine = OnPowerDown;
    priority = 0x100;
    bool ok = false;
    __try {
        reg(&entry, TRUE);
        LIST_ENTRY* next = link.Flink;
        LIST_ENTRY* prev = link.Blink;
        ok = next != NULL && prev != NULL && MmIsAddressValid(next) && MmIsAddressValid(prev) &&
             next->Blink == &link && prev->Flink == &link &&
             routine == OnPowerDown && priority == 0x100;
        if (ok) g_powerDownUsed = &entry;
        else reg(&entry, FALSE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    return ok;
}

bool RegisterPowerDown() {
    HalRegisterPowerDown_t reg = reinterpret_cast<HalRegisterPowerDown_t>(ResolveModuleExport("xboxkrnl.exe", 38u));
    return reg && (TryPowerDown(reg, true) || TryPowerDown(reg, false));
}

void ReadPrevious() {
    static union { HealthRecord rec; unsigned char raw[kHealthBlock]; } copy[2];
    memset(copy, 0, sizeof(copy));
    FILE* f = fopen(g_path, "rb");
    if (f) {
        fread(copy, 1u, sizeof(copy), f);
        fclose(f);
        g_fileOk = true;
        const int pick = Health_PickCopy(copy[0].rec, copy[1].rec);
        if (pick >= 0) {
            HealthRecord& r = copy[pick].rec;
            r.build[sizeof(r.build) - 1u] = '\0';
            for (int i = 0; i < HT_COUNT; ++i) r.t[i].step[kHealthStepChars - 1u] = '\0';
            g_seq = r.seq;
            char line[400];
            Health_FormatPrevious(r, line, sizeof(line));
            LogInfo("%s", line);
            return;
        }
    }
    LogInfo("[SALUD] Sin estado de una sesion anterior.");
}

// Una copia cada vez: si el corte pilla la escritura, queda la otra.
bool SaveState(unsigned int nowMs, bool clean) {
    static unsigned char block[kHealthBlock];
    if (!g_fileOk) {
        FILE* c = fopen(g_path, "wb");
        if (!c) return false;
        memset(block, 0, sizeof(block));
        const bool made = fwrite(block, 1u, sizeof(block), c) == sizeof(block) &&
                          fwrite(block, 1u, sizeof(block), c) == sizeof(block);
        fclose(c);
        if (!made) return false;
        g_fileOk = true;
    }
    memset(block, 0, sizeof(block));
    Health_Fill(*reinterpret_cast<HealthRecord*>(block), g_healthBeats, g_seq + 1u, clean, g_notify,
                g_startMs, nowMs, ANYLINK_BUILD_ID);
    FILE* f = fopen(g_path, "r+b");
    if (!f) {
        g_fileOk = false;
        return false;
    }
    const long at = ((g_seq + 1u) & 1u) ? static_cast<long>(kHealthBlock) : 0L;
    const bool ok = fseek(f, at, SEEK_SET) == 0 &&
                    fwrite(block, 1u, sizeof(block), f) == sizeof(block) && fflush(f) == 0;
    fclose(f);
    if (ok) ++g_seq;
    return ok;
}

void Report(unsigned int nowMs) {
    HealthMemory mem;
    Health_ReadMemory(mem);
    char beats[260];
    Health_FormatBeats(g_healthBeats, nowMs, beats, sizeof(beats));
    if (mem.ok) {
        LogInfo("[SALUD] t=%u min memoria libreKB titulo=%u sistema=%u poolSistemaKB=%u | ms sin latir: %s",
                (nowMs - g_startMs) / 60000u, mem.titleFreeKb, mem.systemFreeKb, mem.systemPoolKb, beats);
    } else {
        LogInfo("[SALUD] t=%u min memoria=no disponible | ms sin latir: %s",
                (nowMs - g_startMs) / 60000u, beats);
    }
}

// En el hilo del registro, cada segundo o menos.
void Tick(unsigned long nowUl) {
    const unsigned int now = static_cast<unsigned int>(nowUl);
    Health_Beat(HT_LOG, "bucle");
    const bool haveDir = LfLoad(&g_dirReady) != 0;
    if (haveDir && !g_previousDone) {
        g_previousDone = true;
        ReadPrevious();
    }

    if (LfLoad(&g_orderly) != 0) {
        if (LfLoad(&g_orderlySaved) == 0) {
            const bool saved = !haveDir || SaveState(now, true);
            SafeBoot_Undo();    // apagar durante el arranque no es un fallo
            // La marca va la ultima: al verla, el aviso de apagado deja cortar la corriente.
            if (saved) InterlockedExchange(&g_orderlySaved, 1);
            g_orderlyMs = now;
            LogInfo("[SALUD] Cierre ordenado a los %u min.", (now - g_startMs) / 60000u);
        } else if (now - g_orderlyMs >= 60000u) {
            // Se aviso de un apagado que no llego: la sesion sigue.
            InterlockedExchange(&g_orderly, 0);
            InterlockedExchange(&g_orderlySaved, 0);
        }
        return;
    }

    unsigned int back = 0u;
    const unsigned int gone = g_watch.Scan(g_healthBeats, now, &back);
    for (int i = 0; i < HT_COUNT; ++i) {
        const char* step = g_healthBeats[i].step;
        if (gone & (1u << i)) {
            LogError("[SALUD] El hilo %s lleva %u s sin latir; estaba en '%s'.", Health_ThreadName(i),
                     Health_Age(now, g_healthBeats[i].lastMs) / 1000u, step ? step : "?");
        }
        if (back & (1u << i)) LogInfo("[SALUD] El hilo %s vuelve a latir.", Health_ThreadName(i));
    }
    if (g_firstReport ? now - g_startMs >= 60000u : now - g_lastReportMs >= kHealthReportMs) {
        g_firstReport = false;
        g_lastReportMs = now;
        Report(now);
    }
    if (haveDir && g_saveRetries < 10u && (gone != 0u || now - g_lastSaveMs >= kHealthSaveMs)) {
        g_lastSaveMs = now;
        if (SaveState(now, false)) {
            g_saveRetries = 0u;
        } else if (++g_saveRetries == 10u) {
            LogError("[SALUD] No se puede guardar el estado de la sesion; se deja de intentar.");
        }
    }
}
} // namespace

void Health_SetDir(const char* appsDir) {
    if (LfLoad(&g_dirReady) != 0 || !Health_PathAllowed(appsDir)) return;
    _snprintf(g_path, sizeof(g_path) - 1u, "%s\\AnyLink360.estado", appsDir);
    g_path[sizeof(g_path) - 1u] = '\0';
    LF_BARRIER();
    InterlockedExchange(&g_dirReady, 1);
}

void Health_Start() {
    g_watch.Init();
    g_startMs = AnyLink_NowMs();
    g_lastSaveMs = g_startMs - kHealthSaveMs + 5000u;
    g_lastReportMs = g_startMs;
    g_notify = RegisterPowerDown();
    LogInfo("[SALUD] Aviso de apagado del sistema %s.", g_notify ? "activo" : "no disponible");
    LogSetTick(Tick);
}

void Health_MarkOrderly() {
    if (g_startMs == 0u) return;
    if (g_notify) {
        g_notify = false;
        HalRegisterPowerDown_t reg =
            reinterpret_cast<HalRegisterPowerDown_t>(ResolveModuleExport("xboxkrnl.exe", 38u));
        if (reg && g_powerDownUsed) reg(g_powerDownUsed, FALSE);
    }
    WaitForMark(1000u);
}
#endif
