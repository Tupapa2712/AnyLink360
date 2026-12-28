// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// Navegacion del panel de pestanas de la Guia, sin nada de la consola: la prueba
// tests\host\test_guide_nav.cpp la ejecuta entera.

enum GpTab { GP_TAB_SOUND = 0, GP_TAB_MIC, GP_TAB_BT, GP_TAB_WIFI, GP_TAB_COUNT };

static const int GP_VISIBLE_ROWS = 7;      // HUD_AL_ROWS
static const int GP_LIST_MAX = 16;         // kMaxSavedBtDevices
static const int GP_BAR_STEP = 5;
static const uint32_t GP_NOTICE_MS = 1000u;
static const uint32_t GP_PRESS_MS = 4000u; // el aviso de pulsar el boton del mando se lee con calma

// Pestana y fila de cada una; se conservan entre dos aperturas.
struct GpNav {
    int tab;
    int row[GP_TAB_COUNT];
    int top[GP_TAB_COUNT];

    void Reset() {
        tab = 0;
        for (int i = 0; i < GP_TAB_COUNT; ++i) row[i] = top[i] = 0;
    }
    void MoveTab(int dir) { tab = (tab + dir + GP_TAB_COUNT) % GP_TAB_COUNT; }
    // De la ultima fila se pasa a la primera y al reves.
    void MoveRow(int dir, int rows) {
        if (rows <= 0) return;
        row[tab] = (row[tab] + dir + rows) % rows;
        Fit(rows);
    }
    // La lista pudo cambiar de largo: la fila elegida existe y se ve.
    void Fit(int rows) { FitTo(row[tab], top[tab], rows); }

    static void FitTo(int& at, int& first, int rows) {
        if (at >= rows) at = rows - 1;
        if (at < 0) at = 0;
        if (first > rows - GP_VISIBLE_ROWS) first = rows - GP_VISIBLE_ROWS;
        if (first < 0) first = 0;
        if (at < first) first = at;
        if (at >= first + GP_VISIBLE_ROWS) first = at - GP_VISIBLE_ROWS + 1;
    }
};

// Un paso al pulsar y, si se mantiene, uno cada everyMs a partir de delayMs.
struct GpRepeat {
    int last;
    uint32_t since, stepped;

    void Reset() { last = 0; since = stepped = 0u; }
    int Step(int dir, uint32_t now, uint32_t delayMs, uint32_t everyMs) {
        if (dir != last) {
            last = dir;
            since = stepped = now;
            return dir;
        }
        if (dir == 0 || now - since < delayMs || now - stepped < everyMs) return 0;
        stepped = now;
        return dir;
    }
};

// Botones recien pulsados. Lo que ya estaba pulsado al abrir (la A del dialogo anterior)
// no cuenta hasta que se suelta.
struct GpEdges {
    uint16_t held;

    void Reset() { held = 0xFFFFu; }
    uint16_t Pressed(uint16_t now) {
        const uint16_t fresh = static_cast<uint16_t>(now & ~held);
        held = now;
        return fresh;
    }
};

inline int GpBarStep(int percent, int dir) {
    const int v = percent + dir * GP_BAR_STEP;
    return v < 0 ? 0 : (v > 100 ? 100 : v);
}

// order[] recibe los indices del mas reciente al mas antiguo; sin hora, detras y en el orden
// que tenian. Devuelve cuantos hay (GP_LIST_MAX como mucho).
inline int GpSortRecent(const uint32_t* lastUsed, int count, int* order) {
    if (count > GP_LIST_MAX) count = GP_LIST_MAX;
    for (int i = 0; i < count; ++i) {
        int at = i;
        while (at > 0 && lastUsed[order[at - 1]] < lastUsed[i]) {
            order[at] = order[at - 1];
            --at;
        }
        order[at] = i;
    }
    return count;
}

// Barras de 0 a 100 del Wi-Fi: -90 dBm nada, -50 todo.
inline int GpSignalPercent(int rssi) {
    if (rssi >= 0 || rssi <= -90) return 0;
    return rssi >= -50 ? 100 : (rssi + 90) * 100 / 40;
}
