// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Tabla de camaras en memoria del sistema: solo la usa el hilo principal (Init, Poll, Tick y
// Shutdown). Si no hay memoria queda vacia y el raton sigue moviendo el stick.
#include "camera_learn.h"
#include "sys_mem.h"

static const int kMousehookMaxCams = 192;   // hasta 128 del archivo + la tabla

struct CamTable {
    LearnedCamera* v;
    int n;              // 0 siempre que v sea NULL
};

static inline bool CamTable_Reset(CamTable& t) {
    t.n = 0;
    if (!t.v) t.v = static_cast<LearnedCamera*>(SysMem_Alloc(kMousehookMaxCams * sizeof(LearnedCamera)));
    return t.v != NULL;
}

static inline bool CamTable_Add(CamTable& t, const LearnedCamera& e) {
    if (!t.v || t.n >= kMousehookMaxCams) return false;
    t.v[t.n++] = e;
    return true;
}

static inline void CamTable_Free(CamTable& t) {
    LearnedCamera* const old = t.v;
    t.n = 0;
    t.v = NULL;
    SysMem_Free(old);
}
