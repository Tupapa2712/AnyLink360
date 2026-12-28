// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Seleccion round-robin de dispositivos de audio Bluetooth guardados para el
// auto-reconnect. Antes solo se paginaba lastDeviceAddress; si ese altavoz o
// auricular estaba apagado, los demas nunca se intentaban. cursor -1 busca
// desde el indice 0.
static inline int BtAudioReconnectPolicy_NextIndex(const bool* eligible, int count, int cursor) {
    if (!eligible || count <= 0) return -1;
    int c = cursor;
    if (c < -1 || c >= count) c = -1;
    for (int step = 1; step <= count; ++step) {
        int idx = (c + step) % count;
        if (idx < 0) idx += count;
        if (eligible[idx]) return idx;
    }
    return -1;
}

// Espera hasta el siguiente intento saliente tras `fails` fallos seguidos. Un aparato
// apagado ocupa la radio unos segundos en cada intento, y mas si hay un mando activo.
// La conexion entrante no depende de esto: el aparato que vuelve entra al momento.
static inline unsigned int BtAudioReconnectPolicy_BackoffMs(int fails, bool hidActive) {
    unsigned int ms = fails <= 0 ? 30000u : fails == 1 ? 60000u : fails == 2 ? 180000u : 600000u;
    if (hidActive) {
        if (fails >= 2) ms = 600000u;
        else if (ms < 180000u) ms = 180000u;
    }
    return ms;
}
