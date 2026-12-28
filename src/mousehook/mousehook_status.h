// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// AnyLink 360 - partes puras del puente del mousehook (fase 5): busqueda de la
// linea, ajustes de movimiento, condiciones para ejecutarse y estado por IPC.
// Sin API de Xbox, para que las pruebas host usen el mismo codigo.
#include <string.h>
#include "mousehook_guard.h"
#include "../anylink_ipc.h"

// Primera linea que vale para el ejecutable. MH_OTHER_BUILD = hay lineas de ese
// TitleID, pero ninguna de esta version o stamp.
static inline MhReason MhFindLine(const LearnedCamera* cams, int count, const MhTitle& t, int* index) {
    MhReason r = MH_NO_LINE;
    for (int i = 0; i < count; ++i) {
        if (cams[i].titleId != t.titleId) continue;
        if (CamMatches(cams[i], t.titleId, t.stamp, t.imageSize, t.version)) {
            *index = i;
            return MH_OK;
        }
        r = MH_OTHER_BUILD;
    }
    *index = -1;
    return r;
}

// mouseSensitivity (1..100) del KBM x mh_sensitivity (1..400 %). Con 100 % el
// resultado es el de antes: mouseSensitivity * 100.
static inline MhMove MhBuildMove(uint32_t mouseSensitivity, uint32_t percent, bool invertX, bool invertY,
                                 int32_t dx, int32_t dy) {
    if (mouseSensitivity < 1u) mouseSensitivity = 1u;
    if (mouseSensitivity > 100u) mouseSensitivity = 100u;
    if (percent < 1u) percent = 100u;
    if (percent > 400u) percent = 400u;
    MhMove m;
    m.dx = invertX ? -dx : dx;
    m.dy = dy;
    m.sensitivity = static_cast<int32_t>(mouseSensitivity * percent);
    m.invertY = invertY;
    return m;
}

// El direct aim solo corre con raton/teclado real, fuera de safe mode y Cloud.
static inline bool MhMayRun(bool safeMode, bool cloudMode, bool cloudSession, bool kbmReady, bool kbmActive) {
    return !safeMode && !cloudMode && !cloudSession && kbmReady && kbmActive;
}

// Motivo que se publica: si no corre, el del bloqueo; si corre, el del ultimo tick.
static inline unsigned int MhStatusReason(bool safeMode, bool cloud, bool enabled, bool kbmActive,
                                          uint32_t tickReason) {
    if (safeMode) return MH_SAFE_MODE;
    if (cloud) return MH_CLOUD;
    if (!enabled) return MH_DISABLED;
    if (!kbmActive) return MH_KBM_INACTIVE;
    return tickReason;
}

// Copia el estado sin pasar del bufer del Manager: uno viejo reserva solo la
// version 1 y no anuncia tamano (ver anylink_ipc.h).
static inline void MhStatusReply(const AnyLinkMousehookStatus& full, AnyLinkMousehookStatus* out) {
    unsigned int size = ANYLINK_MOUSEHOOK_STATUS_V1_SIZE;
    if (out->magic == ANYLINK_MOUSEHOOK_REQUEST_MAGIC && out->structSize > size) {
        size = out->structSize < sizeof(full) ? out->structSize : static_cast<unsigned int>(sizeof(full));
    }
    memcpy(out, &full, size);
    out->structSize = size;
}
