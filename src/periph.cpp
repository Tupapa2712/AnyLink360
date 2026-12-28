// SPDX-License-Identifier: GPL-3.0-or-later
#include "periph.h"
#include "periph_profile.h"
#include "logger.h"

#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#include <xtl.h>
#endif

namespace {

struct Entry {
    bool used;
    u16 vid, pid;
    u8 family, fieldCount;
    u8 detected, effective;
    u32 rawButtons;
    HidAxes axes;
};

Entry g_dev[PERIPH_SOURCES][PERIPH_SLOTS];
AnyLinkPeriphProfile g_prof[PERIPH_MAX_PROFILES];
int g_profCount = 0;
u32 g_titleId = 0;
bool g_dirty = false;
char g_dir[260];

#ifdef _XBOX
CRITICAL_SECTION g_lock;
bool g_lockInit = false;
struct Guard {
    Guard() { if (g_lockInit) EnterCriticalSection(&g_lock); }
    ~Guard() { if (g_lockInit) LeaveCriticalSection(&g_lock); }
};
#else
struct Guard { Guard() {} };
#endif

Entry* Slot(u8 source, u32 slot) {
    if (source < 1u || source > PERIPH_SOURCES || slot >= PERIPH_SLOTS) return NULL;
    return &g_dev[source - 1u][slot];
}

const AnyLinkPeriphProfile* ActiveProfile(const Entry& e) {
    const int i = Periph_FindActive(g_prof, g_profCount, e.vid, e.pid, g_titleId);
    return (i >= 0) ? &g_prof[i] : NULL;
}

void Refresh(Entry& e) {
    e.effective = Periph_EffectiveClass(e.detected, ActiveProfile(e));
}

void RefreshAll() {
    for (int s = 0; s < PERIPH_SOURCES; ++s) {
        for (int i = 0; i < PERIPH_SLOTS; ++i) {
            if (g_dev[s][i].used) Refresh(g_dev[s][i]);
        }
    }
}

void Register(Entry& e, const HidDeviceInfo& info) {
    memset(&e, 0, sizeof(e));
    e.used = true;
    e.vid = info.vid;
    e.pid = info.pid;
    e.family = info.family;
    e.fieldCount = info.fieldCount;
    e.detected = HidClass_Detect(info);
    Refresh(e);
    if (e.effective != HID_CLASS_GAMEPAD) {
        LogInfo("[PERIPH] %04X:%04X clase=%u (detectada=%u subtipo=0x%02X).",
                static_cast<unsigned>(e.vid), static_cast<unsigned>(e.pid),
                static_cast<unsigned>(e.effective), static_cast<unsigned>(e.detected),
                static_cast<unsigned>(HidClass_XinputSubtype(e.effective, false)));
    }
}

void Path(char* out, int cap, const char* name) {
    _snprintf(out, cap - 1, "%s\\%s", g_dir, name);
    out[cap - 1] = '\0';
}

} // namespace

void Periph_Init(const char* appsDir) {
#ifdef _XBOX
    if (!g_lockInit) {
        InitializeCriticalSection(&g_lock);
        g_lockInit = true;
    }
#endif
    Guard guard;
    g_profCount = 0;
    g_dirty = false;
    g_dir[0] = '\0';
    if (!appsDir || !appsDir[0]) return;
    _snprintf(g_dir, sizeof(g_dir) - 1, "%s", appsDir);
    g_dir[sizeof(g_dir) - 1] = '\0';

    char path[300];
    Path(path, sizeof(path), "periph.ini");
    FILE* f = fopen(path, "r");
    if (!f) {
        Path(path, sizeof(path), "periph.bak");
        f = fopen(path, "r");
    }
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            AnyLinkPeriphProfile p;
            if (Periph_ParseLine(line, p)) Periph_Upsert(g_prof, g_profCount, p);
        }
        fclose(f);
        LogInfo("[PERIPH] periph.ini cargado (%d perfiles).", g_profCount);
    }
    RefreshAll();
}

void Periph_Reset() {
    Guard guard;
    g_profCount = 0;
    g_dirty = true;
    RefreshAll();
}

void Periph_SetTitle(u32 titleId) {
    Guard guard;
    g_titleId = titleId;
    RefreshAll();
}

void Periph_Attach(u8 source, u32 slot, const HidDeviceInfo& info) {
    Guard guard;
    Entry* e = Slot(source, slot);
    if (e) Register(*e, info);
}

void Periph_Apply(u8 source, u32 slot, const HidDeviceInfo& info, const u8* report, u16 len,
                  HidPadState& pad) {
    Guard guard;
    Entry* e = Slot(source, slot);
    if (!e) return;
    if (!e->used || e->vid != info.vid || e->pid != info.pid ||
        e->family != info.family || e->fieldCount != info.fieldCount) {
        Register(*e, info);
    }
    e->rawButtons = pad.rawButtons;
    Hid_ReadAxes(info, report, len, e->axes);
    if (e->effective == HID_CLASS_GAMEPAD) return;
    Periph_ApplyToPad(e->effective, ActiveProfile(*e), e->axes, pad);
}

u8 Periph_GetClass(u8 source, u32 slot) {
    const Entry* e = Slot(source, slot);
    return (e && e->used) ? e->effective : static_cast<u8>(HID_CLASS_GAMEPAD);
}

u32 Periph_Ipc(u32 op, u32 arg, u32 aliveMask, AnyLinkPeriphInfo* io) {
    if (!io || io->magic != ANYLINK_PERIPH_REQUEST_MAGIC || io->structSize < sizeof(AnyLinkPeriphInfo)) {
        return 0u;
    }
    Guard guard;
    if (op == ANYLINK_PERIPH_SET) {
        if (!Periph_Upsert(g_prof, g_profCount, io->profile)) return 0u;
        g_dirty = true;
        RefreshAll();
        return 1u;
    }
    if (op == ANYLINK_PERIPH_DELETE) {
        if (!Periph_Remove(g_prof, g_profCount, io->profile.vid, io->profile.pid, io->profile.titleId)) return 0u;
        g_dirty = true;
        RefreshAll();
        return 1u;
    }
    if (op != ANYLINK_PERIPH_QUERY) return 0u;

    // arg = indice en la lista de listos; profile.titleId = alcance pedido.
    const u32 scope = io->profile.titleId;
    memset(io, 0, sizeof(*io));
    io->magic = ANYLINK_PERIPH_MAGIC;
    io->structSize = static_cast<unsigned int>(sizeof(*io));
    Periph_ProfileDefaults(io->profile);
    io->profile.titleId = scope;
    u32 n = 0;
    for (int s = 0; s < PERIPH_SOURCES; ++s) {
        for (int i = 0; i < PERIPH_SLOTS; ++i) {
            const Entry& e = g_dev[s][i];
            if (!e.used || !(aliveMask & (1u << (s * PERIPH_SLOTS + i)))) continue;
            if (n++ != arg) continue;
            io->vid = e.vid;
            io->pid = e.pid;
            io->transport = static_cast<unsigned int>(s + 1);
            io->detectedClass = e.detected;
            io->effectiveClass = e.effective;
            io->rawButtons = e.rawButtons;
            io->axisMask = e.axes.mask;
            for (int a = 0; a < ANYLINK_PERIPH_AXES; ++a) {
                io->axisValue[a] = e.axes.value[a];
                io->axisLo[a] = e.axes.lo[a];
                io->axisHi[a] = e.axes.hi[a];
            }
            const int p = Periph_Find(g_prof, g_profCount, e.vid, e.pid, scope);
            if (p >= 0) {
                io->profile = g_prof[p];
                io->hasProfile = 1u;
            } else {
                io->profile.vid = e.vid;
                io->profile.pid = e.pid;
            }
        }
    }
    io->count = n;
    return 1u;
}

bool Periph_ConsumeDirty() {
    Guard guard;
    const bool d = g_dirty;
    g_dirty = false;
    return d;
}

bool Periph_Save() {
    static AnyLinkPeriphProfile copy[PERIPH_MAX_PROFILES]; // solo el hilo principal
    int count = 0;
    {
        Guard guard;
        count = g_profCount;
        memcpy(copy, g_prof, sizeof(copy));
    }
    if (!g_dir[0]) return false;
    char ini[300], tmp[300], bak[300];
    Path(ini, sizeof(ini), "periph.ini");
    Path(tmp, sizeof(tmp), "periph.tmp");
    Path(bak, sizeof(bak), "periph.bak");
    FILE* f = fopen(tmp, "w");
    if (!f) return false;
    bool ok = fputs("# AnyLink 360 - calibracion de perifericos (la escribe el Manager)\n", f) >= 0;
    for (int i = 0; i < count; ++i) {
        char line[512];
        Periph_FormatLine(copy[i], line, sizeof(line));
        ok = ok && fputs(line, f) >= 0;
    }
    ok = (fclose(f) == 0) && ok;
    if (ok) {
        remove(bak);
        rename(ini, bak);   // la version anterior queda en periph.bak
        ok = rename(tmp, ini) == 0;
    }
    if (!ok) {
        LogInfo("[PERIPH] No se pudo guardar periph.ini.");
        return false;
    }
    LogInfo("[PERIPH] periph.ini guardado (%d perfiles).", count);
    return true;
}
