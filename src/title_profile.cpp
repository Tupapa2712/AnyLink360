// SPDX-License-Identifier: GPL-3.0-or-later
#include "title_profile.h"
#include "anylink_time.h"
#include "hid_device_class_policy.h"
#include "logger.h"
#include "pad_snapshot.h"
#include "periph.h"
#include "remap.h"
#include "sys_mem.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef _XBOX
#pragma optimize("s", on)
#endif

namespace {

// Lo que un mando tiene resuelto del perfil. Solo lo toca su hilo de entrada.
struct View {
    LONG pub;           // g_pub con el que se resolvio
    u32  held;          // lo que venia pulsado del perfil anterior; bits 16 y 17, gatillos
    u16  vid, pid;
    u8   cls;
    u8   fresh;         // falta mirar que venia pulsado
    u8   resting;       // sticks y gatillos todavia en reposo
    u32  since;
    PadTweaks t;
};

struct State {
    TitleProfile prof[2];
    View view[TPROF_ORIGINS][TPROF_SLOTS];
    u32  titleId;       // titulo del perfil leido; 0 ninguno
    volatile bool force;
    char dir[260];
    char text[TPROF_TEXT_MAX + 2];
};

State* g_st = NULL;

// Bit 0: cual de los dos perfiles vale. Bits 1 a 8: numero de cambio, que viaja en cada
// HidPadState. 0: aun no se ha aplicado ninguno y todo va como si esto no existiera. El
// perfil nuevo se escribe en el que no vale y luego se cambia este valor, asi que un informe
// usa siempre uno entero.
volatile LONG g_pub = 0;

LONG Pub() { return InterlockedCompareExchange(&g_pub, 0, 0); }
u8 Epoch(LONG pub) { return static_cast<u8>(pub >> 1); }

void Rest(HidPadState& st) {
    st.leftTrigger = st.rightTrigger = 0u;
    st.leftX = st.leftY = st.rightX = st.rightY = 0;
}

View* Begin(u8 origin, u32 slot, u16 vid, u16 pid, u8 cls) {
    LONG pub = Pub();
    if (pub == 0 || origin >= TPROF_ORIGINS || slot >= TPROF_SLOTS) return NULL;
    PAD_SNAPSHOT_SYNC();
    View& v = g_st->view[origin][slot];
    if (v.pub == pub && v.vid == vid && v.pid == pid && v.cls == cls) return &v;
    // Si cambia a mitad, otra vuelta: el perfil leido podria estar reescribiendose.
    for (;;) {
        if (origin == TPROF_KBM) memset(&v.t, 0, sizeof(v.t));      // lo suyo va en [kbm]
        else TitleProfile_Resolve(g_st->prof[pub & 1], vid, pid, cls, v.t);
        PAD_SNAPSHOT_SYNC();
        const LONG now = Pub();
        if (now == pub) break;
        pub = now;
        PAD_SNAPSHOT_SYNC();
    }
    if (Epoch(v.pub) != Epoch(pub)) v.fresh = 1u;
    v.pub = pub;
    v.vid = vid;
    v.pid = pid;
    v.cls = cls;
    return &v;
}

void End(View& v, HidPadState& st) {
    if (v.fresh) {
        v.fresh = 0u;
        v.held = 0xFFFFFFFFu;
        v.resting = 1u;
        v.since = AnyLink_NowMs();
    }
    // Lo que seguia pulsado no cuenta hasta que se suelte. El gatillo de una guitarra puede
    // ser un selector que nunca vuelve a cero.
    u32 down = st.buttons;
    if (v.cls == HID_CLASS_GAMEPAD) down |= (st.leftTrigger >> 7 << 16) | (st.rightTrigger >> 7 << 17);
    v.held &= down;
    st.buttons = static_cast<u16>(st.buttons & ~v.held);
    if (v.held & 0x10000u) st.leftTrigger = 0u;
    if (v.held & 0x20000u) st.rightTrigger = 0u;
    if (v.resting) {
        if (AnyLink_NowMs() - v.since < TPROF_RELEASE_MS) Rest(st);
        else v.resting = 0u;
    }
    TitleProfile_Output(v.t, v.cls, st);
    st.epoch = Epoch(v.pub);
}

int ReadFile(const char* ext) {
    char path[300];
    _snprintf(path, sizeof(path) - 1u, "%s\\profiles\\%08X.ini%s", g_st->dir, static_cast<unsigned>(g_st->titleId), ext);
    path[sizeof(path) - 1u] = '\0';
    FILE* f = fopen(path, "rb");
    if (!f) return -1;
    const size_t n = fread(g_st->text, 1u, sizeof(g_st->text) - 1u, f);
    fclose(f);
    return static_cast<int>(n);
}

} // namespace

void TitleProfile_Init(const char* appsDir) {
    if (!g_st) {
        State* s = static_cast<State*>(SysMem_Alloc(sizeof(State)));
        if (!s) return;     // sin memoria: el comportamiento global
        memset(s, 0, sizeof(*s));
        g_st = s;
    }
    _snprintf(g_st->dir, sizeof(g_st->dir) - 1u, "%s", appsDir ? appsDir : "");
    g_st->force = true;
}

void TitleProfile_Shutdown() {
    State* const s = g_st;
    InterlockedExchange(&g_pub, 0);
    g_st = NULL;
    SysMem_Free(s);
}

void TitleProfile_Reset() {
    if (!g_st || !g_st->dir[0]) return;
    char path[340];
    _snprintf(path, sizeof(path) - 1u, "%s\\profiles\\*", g_st->dir);
    path[sizeof(path) - 1u] = '\0';
    WIN32_FIND_DATAA fd;
    const HANDLE h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !strstr(fd.cFileName, ".ini")) continue;
        _snprintf(path, sizeof(path) - 1u, "%s\\profiles\\%s", g_st->dir, fd.cFileName);
        path[sizeof(path) - 1u] = '\0';
        remove(path);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    g_st->force = true;
}

bool TitleProfile_Tick(u32 titleId, bool enabled) {
    if (!g_st) return false;
    const u32 want = enabled && g_st->dir[0] ? titleId : 0u;
    if (want == g_st->titleId && !g_st->force) return false;
    g_st->force = false;
    g_st->titleId = want;

    const LONG pub = g_pub;
    const TitleProfile& old = g_st->prof[pub & 1];
    TitleProfile& next = g_st->prof[(pub & 1) ^ 1];
    memset(&next, 0, sizeof(next));
    const bool had = old.lines != 0u;
    int n = -1;
    if (want != 0u) {
        n = ReadFile("");
        if (n < 0) n = ReadFile(".old");    // corte mientras el Manager lo sustituia
    }
    const unsigned id = static_cast<unsigned>(titleId);
    if (n >= 0 && !TitleProfile_Parse(g_st->text, static_cast<u32>(n), next)) {
        LogError("[PROFILE] %08X: perfil danado (%d bytes); se ignora y queda el global.", id, n);
    } else if (n >= 0) {
        LogInfo("[PROFILE] %08X: perfil \"%s\" (mandos: %u secciones, teclado y raton: %s, lineas ignoradas: %u).", id,
                next.name, static_cast<unsigned>(next.count), next.hasKbm ? "si" : "no", static_cast<unsigned>(next.errors));
    } else if (had) {
        LogInfo("[PROFILE] %08X: %s; queda el global.", id, enabled ? "sin perfil" : "perfiles apagados");
    }
    // Nombre y contadores aparte, si hace lo mismo que el anterior no se toca nada.
    const size_t from = offsetof(TitleProfile, count);
    const bool same = memcmp(reinterpret_cast<const char*>(&old) + from,
                             reinterpret_cast<const char*>(&next) + from, sizeof(next) - from) == 0;
    if (same && !had && next.lines == 0u) return false;
    LONG epoch = (pub >> 1) & 0xFF;
    if (!same) epoch = epoch == 0xFF ? 1 : epoch + 1;
    // Con lo mismo pero otro nombre se cambia de lado sin soltar nada.
    PAD_SNAPSHOT_SYNC();
    if (epoch != 0) InterlockedExchange(&g_pub, (epoch << 1) | ((pub & 1) ^ 1));
    else g_st->prof[0] = next;
    return true;
}

const TitleProfile* TitleProfile_Current() {
    if (!g_st) return NULL;
    const TitleProfile& p = g_st->prof[g_pub & 1];
    return p.lines != 0u ? &p : NULL;
}

void TitleProfile_Chain(u8 origin, u32 slot, u16 tag, const HidDeviceInfo& info, const u8* rep, u16 len,
                        HidPadState& st) {
    const u8 source = static_cast<u8>(origin + 1u);     // XV_SRC_* y PadMap: 1 USB, 2 Bluetooth, 3 BLE
    View* const v = Begin(origin, slot, info.vid, info.pid, Periph_GetClass(source, slot));
    PadMap_Apply(source, slot, tag, info, rep, len, st, v ? &v->t : NULL);
    if (origin != TPROF_BLE) {
        Periph_Apply(source, slot, info, rep, len, st);
        Remap_Apply(st);
    }
    if (v) End(*v, st);
}

void TitleProfile_Direct(u8 origin, u32 slot, u16 vid, u16 pid, u8 cls, HidPadState& st) {
    View* const v = Begin(origin, slot, vid, pid, cls);
    if (!v) return;
    PadMap m;
    memset(&m, 0, sizeof(m));
    TitleProfile_ShapeMap(v->t, m);
    PadMap_Shape(m, st);
    End(*v, st);
}

void TitleProfile_Fresh(HidPadState& st) {
    const u8 now = Epoch(Pub());
    if (st.epoch == now) return;
    Rest(st);
    st.buttons = 0u;
    st.epoch = now;
}
