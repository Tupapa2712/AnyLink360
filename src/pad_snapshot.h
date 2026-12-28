// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string.h>
#include "hid_parse.h"
#ifdef _XBOX
#include <xtl.h>
#define PAD_SNAPSHOT_SYNC() __lwsync()
#else
#include <windows.h>
#define PAD_SNAPSHOT_SYNC() MemoryBarrier()
#endif

// Copia el estado de un mando mientras otro hilo puede estar escribiendolo (seq impar).
// true: la copia es de un solo reporte. false: el hilo que escribe sigue a medias, por
// ejemplo porque el juego lo desalojo; la copia puede mezclar dos reportes seguidos.
// No se devuelve vacia: el juego leeria "mando desconectado" con el mando conectado, y
// los de Xbox clasica, que leen por el kernel, lo dan por retirado.
static __inline bool PadSnapshot_Read(const volatile LONG* seq, const HidPadState* pad, HidPadState* out) {
    for (int i = 0; i < 4; ++i) {
        const LONG s1 = *seq;
        if ((s1 & 1) != 0) continue;
        PAD_SNAPSHOT_SYNC();
        memcpy(out, pad, sizeof(*out));
        PAD_SNAPSHOT_SYNC();
        if (s1 == *seq) return true;
    }
    memcpy(out, pad, sizeof(*out));
    return false;
}
