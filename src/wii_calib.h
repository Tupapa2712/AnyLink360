// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Calibracion de fabrica del stick del Nunchuk (#63). Logica pura, sin XDK.
// Bloque de 16 bytes en el registro 0xA40020 (copia en 0xA40030): 4 bytes de
// acelerometro a 0 g, 4 a 1 g, X max/min/centro, Y max/min/centro y 2 de
// comprobacion. Formato del emulador Dolphin (WiimoteEmu/Extension/Nunchuk.h);
// wiibrew no lo documenta. La suma de comprobacion no esta verificada en un
// mando real: se anota en el log pero no decide; decide que los valores sean
// plausibles.

#include <stdint.h>
#include <string.h>
#include "ble_link_policy.h" // BleBonds_Crc32

struct WiiStickCal {
    uint8_t xMin, xCtr, xMax;
    uint8_t yMin, yCtr, yMax;
};

static const int kWiiCalBlockSize = 16;
static const int kWiiCalDeadzone = 6; // unidades crudas alrededor del centro

static inline bool WiiCalib_AxisPlausible(int mn, int ctr, int mx) {
    return ctr >= 90 && ctr <= 165 && mx - ctr >= 40 && ctr - mn >= 40;
}

static inline bool WiiCalib_ChecksumOk(const uint8_t* b) {
    uint8_t sum = 0u;
    for (int i = 0; i < 14; ++i) sum = static_cast<uint8_t>(sum + b[i]);
    return b[14] == static_cast<uint8_t>(sum + 0x55u) &&
           b[15] == static_cast<uint8_t>(sum + 0xAAu);
}

static inline bool WiiCalib_ParseBlock(const uint8_t* b, WiiStickCal& out) {
    if (!b) return false;
    WiiStickCal c;
    c.xMax = b[8];  c.xMin = b[9];  c.xCtr = b[10];
    c.yMax = b[11]; c.yMin = b[12]; c.yCtr = b[13];
    if (!WiiCalib_AxisPlausible(c.xMin, c.xCtr, c.xMax) ||
        !WiiCalib_AxisPlausible(c.yMin, c.yCtr, c.yMax)) return false;
    out = c;
    return true;
}

static inline short WiiCalib_ScaleAxis(int raw, int mn, int ctr, int mx) {
    int delta = raw - ctr;
    if (delta >= -kWiiCalDeadzone && delta <= kWiiCalDeadzone) return 0;
    const bool positive = delta > 0;
    delta = (positive ? delta : -delta) - kWiiCalDeadzone;
    const int range = (positive ? mx - ctr : ctr - mn) - kWiiCalDeadzone;
    if (range <= 0) return 0;
    int v = (delta * 32767) / range;
    if (v > 32767) v = 32767;
    return static_cast<short>(positive ? v : -v);
}

// Sustituye los ejes del stick ya decodificados por los calibrados cuando el
// reporte lleva datos de Nunchuk (misma condicion que el decodificador).
static inline bool WiiCalib_Apply(const uint8_t* r, uint16_t len, const WiiStickCal& c,
                                  short& outX, short& outY) {
    if (!r || len < 3u) return false;
    int off = -1;
    if (r[0] == 0x32u) off = 3;
    if (r[0] == 0x35u) off = 6;
    if (off < 0 || len < static_cast<uint16_t>(off + 6)) return false;
    bool allFF = true, all00 = true;
    for (int i = 0; i < 6; ++i) {
        if (r[off + i] != 0xFFu) allFF = false;
        if (r[off + i] != 0x00u) all00 = false;
    }
    if (allFF || all00) return false;
    outX = WiiCalib_ScaleAxis(r[off], c.xMin, c.xCtr, c.xMax);
    outY = WiiCalib_ScaleAxis(r[off + 1], c.yMin, c.yCtr, c.yMax);
    return true;
}

// Respuesta 0x21 a una lectura: botones(2), SE, direccion baja(2), datos(16).
// Devuelve el codigo de error (0 = correcto) o -1 si no es una respuesta.
static inline int WiiCalib_ParseReadReply(const uint8_t* r, uint16_t len, uint16_t& addr,
                                          const uint8_t*& data, int& size) {
    if (!r || len < 6u || r[0] != 0x21u) return -1;
    size = (r[3] >> 4) + 1;
    addr = static_cast<uint16_t>((r[4] << 8) | r[5]);
    data = r + 6;
    const int err = r[3] & 0x0F;
    if (err == 0 && len < static_cast<uint16_t>(6 + size)) return -1;
    return err;
}

// wii_calib.bin: "AWCB", version 1, n, 0, 0, n x {addr[6], 6 ejes}, CRC-32 LE.
static const int kWiiCalMaxEntries = 8;
static const int kWiiCalEntrySize = 12;
static const int kWiiCalFileMax = 8 + kWiiCalMaxEntries * kWiiCalEntrySize + 4;

struct WiiCalTable {
    int count;
    uint8_t addr[kWiiCalMaxEntries][6];
    WiiStickCal cal[kWiiCalMaxEntries];
};

static inline int WiiCalib_Find(const WiiCalTable& t, const uint8_t* addr) {
    for (int i = 0; i < t.count; ++i) {
        if (memcmp(t.addr[i], addr, 6) == 0) return i;
    }
    return -1;
}

// true si la tabla cambio. Llena: se descarta la entrada mas antigua.
static inline bool WiiCalib_Upsert(WiiCalTable& t, const uint8_t* addr, const WiiStickCal& c) {
    int i = WiiCalib_Find(t, addr);
    if (i >= 0 && memcmp(&t.cal[i], &c, sizeof(c)) == 0) return false;
    if (i < 0) {
        if (t.count >= kWiiCalMaxEntries) {
            memmove(&t.addr[0], &t.addr[1], sizeof(t.addr[0]) * (kWiiCalMaxEntries - 1));
            memmove(&t.cal[0], &t.cal[1], sizeof(t.cal[0]) * (kWiiCalMaxEntries - 1));
            t.count = kWiiCalMaxEntries - 1;
        }
        i = t.count++;
        memcpy(t.addr[i], addr, 6);
    }
    t.cal[i] = c;
    return true;
}

static inline size_t WiiCalib_Serialize(const WiiCalTable& t, uint8_t* out, size_t cap) {
    if (!out || t.count < 0 || t.count > kWiiCalMaxEntries) return 0u;
    const size_t total = 8u + static_cast<size_t>(t.count) * kWiiCalEntrySize + 4u;
    if (cap < total) return 0u;
    memset(out, 0, total);
    memcpy(out, "AWCB", 4);
    out[4] = 1u;
    out[5] = static_cast<uint8_t>(t.count);
    for (int i = 0; i < t.count; ++i) {
        uint8_t* e = out + 8 + i * kWiiCalEntrySize;
        memcpy(e, t.addr[i], 6);
        e[6] = t.cal[i].xMin; e[7] = t.cal[i].xCtr; e[8] = t.cal[i].xMax;
        e[9] = t.cal[i].yMin; e[10] = t.cal[i].yCtr; e[11] = t.cal[i].yMax;
    }
    BleBonds_Put32(out + total - 4u, BleBonds_Crc32(out, total - 4u));
    return total;
}

// Ante magic, version, tamano, CRC o valores no validos deja la tabla vacia.
static inline bool WiiCalib_Parse(const uint8_t* in, size_t len, WiiCalTable& t) {
    memset(&t, 0, sizeof(t));
    if (!in || len < 12u || memcmp(in, "AWCB", 4) != 0 || in[4] != 1u) return false;
    const int count = in[5];
    if (count > kWiiCalMaxEntries) return false;
    if (len != 8u + static_cast<size_t>(count) * kWiiCalEntrySize + 4u) return false;
    if (BleBonds_Get32(in + len - 4u) != BleBonds_Crc32(in, len - 4u)) return false;
    for (int i = 0; i < count; ++i) {
        const uint8_t* e = in + 8 + i * kWiiCalEntrySize;
        WiiStickCal c;
        c.xMin = e[6]; c.xCtr = e[7]; c.xMax = e[8];
        c.yMin = e[9]; c.yCtr = e[10]; c.yMax = e[11];
        if (!WiiCalib_AxisPlausible(c.xMin, c.xCtr, c.xMax) ||
            !WiiCalib_AxisPlausible(c.yMin, c.yCtr, c.yMax)) continue;
        WiiCalib_Upsert(t, e, c);
    }
    return true;
}
