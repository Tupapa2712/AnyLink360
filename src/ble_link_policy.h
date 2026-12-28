// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Logica pura del mantenimiento de enlaces BLE (fase 2 v6.0). Sin dependencias
// de plataforma para poder probarla en host (tests/host/test_ble_link_maint.cpp).
// Implementado desde la Bluetooth Core Specification: Vol 3 Part A 4.20-4.21
// (senalizacion L2CAP LE), Vol 3 Part F (ATT) y Vol 4 Part E 7.8 (HCI LE).
// Idea de mantener los enlaces BLE: fork de HG-ERIK; reimplementado desde la
// especificacion.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

// --- Constantes ------------------------------------------------------------
static const uint32_t kBleStartupWatchdogMs = 20000u; // conectado sin GATT listo
static const uint32_t kBleKeepAliveIdleMs   = 10000u; // sin ATT recibido
static const uint16_t kBleL2capCidSignaling = 0x0005u;
static const int      kBleConnLogLimit      = 4;      // lineas por conexion
static const uint32_t kBleAttTransactionMs  = 30000u; // timeout de transaccion ATT (Vol 3 Part F 3.3.3)

static inline uint16_t BleLink_Le16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}
static inline void BleLink_Put16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>(v >> 8);
}

// --- Parametros de conexion -----------------------------------------------
struct BleConnParams {
    uint16_t intervalMin; // 1,25 ms
    uint16_t intervalMax; // 1,25 ms
    uint16_t latency;
    uint16_t timeout;     // 10 ms
};

static inline bool BleLink_ConnParamsValid(uint16_t mn, uint16_t mx, uint16_t lat, uint16_t timeout) {
    if (mn < 6u || mn > mx || mx > 3200u) return false;
    if (lat > 499u) return false;
    if (timeout < 10u || timeout > 3200u) return false;
    // timeout*10 ms > (1+lat) * max*1,25 ms * 2
    return static_cast<uint32_t>(timeout) * 4u >
           (1u + static_cast<uint32_t>(lat)) * static_cast<uint32_t>(mx);
}

enum BleSigAction {
    BLE_SIG_NONE = 0,        // no responder
    BLE_SIG_REJECT_COMMAND,  // rsp = Command Reject
    BLE_SIG_PARAMS_ACCEPTED, // rsp = 0x13 aceptado; enviar LE Connection Update
    BLE_SIG_PARAMS_REJECTED  // rsp = 0x13 rechazado
};

// pdu = paquete de senalizacion (code, identifier, length LE, data).
// Cuando la accion no es NONE, rsp lleva 6 bytes a enviar por el CID 0x0005.
static inline BleSigAction BleLink_HandleSignaling(const uint8_t* pdu, uint16_t len,
                                                   uint8_t rsp[6], BleConnParams* out) {
    if (!pdu || !rsp || len < 4u) return BLE_SIG_NONE;
    const uint8_t code = pdu[0];
    // En el canal LE la regla par/impar no vale (0x17 y 0x19 son peticiones).
    // No se contestan respuestas ni indicaciones; el resto, si no es 0x12,
    // recibe Command Reject (Vol 3 Part A 4.1).
    switch (code) {
        case 0x01u: // Command Reject
        case 0x07u: // Disconnection Response
        case 0x13u: // Connection Parameter Update Response
        case 0x15u: // LE Credit Based Connection Response
        case 0x16u: // Flow Control Credit Ind
        case 0x18u: // Credit Based Connection Response
        case 0x1Au: // Credit Based Reconfigure Response
            return BLE_SIG_NONE;
        default:
            break;
    }
    const uint16_t dataLen = BleLink_Le16(pdu + 2);
    rsp[1] = pdu[1];
    BleLink_Put16(rsp + 2, 2u);
    if (code == 0x12u && dataLen == 8u && len >= 12u) {
        BleConnParams p;
        p.intervalMin = BleLink_Le16(pdu + 4);
        p.intervalMax = BleLink_Le16(pdu + 6);
        p.latency     = BleLink_Le16(pdu + 8);
        p.timeout     = BleLink_Le16(pdu + 10);
        const bool ok = BleLink_ConnParamsValid(p.intervalMin, p.intervalMax, p.latency, p.timeout);
        if (out) *out = p;
        rsp[0] = 0x13u;
        BleLink_Put16(rsp + 4, ok ? 0x0000u : 0x0001u);
        return ok ? BLE_SIG_PARAMS_ACCEPTED : BLE_SIG_PARAMS_REJECTED;
    }
    rsp[0] = 0x01u;              // Command Reject
    BleLink_Put16(rsp + 4, 0u);  // command not understood
    return BLE_SIG_REJECT_COMMAND;
}

// HCI LE Connection Update (0x2013) y Remote Connection Parameter Request
// Reply (0x2020): mismos 14 bytes.
static inline void BleLink_BuildConnUpdate(uint16_t handle, const BleConnParams& p, uint8_t out[14]) {
    BleLink_Put16(out + 0, handle);
    BleLink_Put16(out + 2, p.intervalMin);
    BleLink_Put16(out + 4, p.intervalMax);
    BleLink_Put16(out + 6, p.latency);
    BleLink_Put16(out + 8, p.timeout);
    BleLink_Put16(out + 10, 0u);
    BleLink_Put16(out + 12, 0u);
}

// Negative Reply (0x2021): handle + reason.
static inline void BleLink_BuildParamNegReply(uint16_t handle, uint8_t reason, uint8_t out[3]) {
    BleLink_Put16(out, handle);
    out[2] = reason;
}

// --- ATT -------------------------------------------------------------------
static inline uint16_t BleLink_ChooseMtu(size_t rxBufCap) {
    size_t mtu = (rxBufCap > 4u) ? rxBufCap - 4u : 0u;
    if (mtu > 247u) mtu = 247u;
    if (mtu < 23u) mtu = 23u;
    return static_cast<uint16_t>(mtu);
}

static inline void BleLink_BuildMtuRsp(uint16_t mtu, uint8_t out[3]) {
    out[0] = 0x03u;
    BleLink_Put16(out + 1, mtu);
}

// Error Response para una peticion del periferico. false = no responder.
// Exchange MTU (0x02) se contesta aparte con BleLink_BuildMtuRsp.
static inline bool BleLink_BuildAttErrorFor(const uint8_t* pdu, uint16_t len, uint8_t out[5]) {
    if (!pdu || !out || len == 0u) return false;
    const uint8_t op = pdu[0];
    if ((op & 0x40u) != 0u) return false; // comandos
    switch (op) {
        case 0x01: case 0x03: case 0x05: case 0x07: case 0x09: case 0x0B:
        case 0x0D: case 0x0F: case 0x11: case 0x13: case 0x17: case 0x19:
        case 0x1F: case 0x21:             // respuestas
        case 0x1B: case 0x1D: case 0x23:  // notificaciones / indicacion
        case 0x1E:                        // confirmacion
        case 0x02:                        // MTU: tiene su propia respuesta
            return false;
        default:
            break;
    }
    const bool notFound = (op == 0x04u || op == 0x06u || op == 0x08u || op == 0x10u);
    out[0] = 0x01u;
    out[1] = op;
    const uint16_t handle = (op != 0x18u && len >= 3u) ? BleLink_Le16(pdu + 1) : 0u;
    BleLink_Put16(out + 2, handle);
    out[4] = notFound ? 0x0Au : 0x01u;
    return true;
}

// Peticion ATT propia sin respuesta durante el timeout de transaccion.
static inline bool BleLink_AttPendingExpired(bool pending, uint32_t msPending) {
    return pending && msPending >= kBleAttTransactionMs;
}

// Direccion privada resoluble (random, dos bits altos 01). addr en orden LE:
// addr[5] es el byte mas significativo. Sin IRK no se puede asociar a un bond.
static inline bool BleLink_IsResolvablePrivate(uint8_t addrType, const uint8_t addr[6]) {
    return addr != 0 && (addrType == 1u || addrType == 3u) && (addr[5] & 0xC0u) == 0x40u;
}

// --- Mantenimiento del enlace ----------------------------------------------
enum BleTickAction { BLE_TICK_NONE = 0, BLE_TICK_KEEPALIVE, BLE_TICK_DISCONNECT };

struct BleLinkState {
    bool connected;          // handle != 0
    bool keepaliveEnabled;   // ble_keepalive
    bool haveReadableHandle; // Battery Level o Report Map conocido
};

static inline BleTickAction BleLink_TickDecision(const BleLinkState& state, uint32_t msSinceRx,
                                                 uint32_t msSinceConnect, bool gattReady,
                                                 bool requestOutstanding) {
    if (!state.connected) return BLE_TICK_NONE;
    if (!gattReady) {
        return (msSinceConnect >= kBleStartupWatchdogMs) ? BLE_TICK_DISCONNECT : BLE_TICK_NONE;
    }
    if (state.keepaliveEnabled && state.haveReadableHandle && !requestOutstanding &&
        msSinceRx >= kBleKeepAliveIdleMs) {
        return BLE_TICK_KEEPALIVE;
    }
    return BLE_TICK_NONE;
}

// --- Emparejamientos guardados (ble_bonds.bin) -----------------------------
// Cabecera 'ALBB', version 1, count, 2 reservados; entradas de 40 bytes; CRC-32.
// La LTK es un secreto: no escribirla nunca en logs.
static const int    kBleMaxBonds     = 16;
static const size_t kBleBondEntry    = 40u;
static const size_t kBleBondsMaxSize = 8u + kBleBondEntry * kBleMaxBonds + 4u;

struct BleBond {
    uint8_t  addr[6];
    uint8_t  addrType;
    uint8_t  keySize;
    uint8_t  ltk[16];
    uint16_t ediv;
    uint8_t  rand[8];
    uint8_t  flags;
    uint32_t useSeq;   // 4 de los 5 bytes reservados: antiguedad de uso
};

struct BleBondTable {
    int     count;
    BleBond items[kBleMaxBonds];
};

static inline void BleBonds_Clear(BleBondTable& t) { memset(&t, 0, sizeof(t)); }

static inline int BleBonds_Find(const BleBondTable& t, const uint8_t addr[6]) {
    for (int i = 0; i < t.count; ++i) {
        if (memcmp(t.items[i].addr, addr, 6) == 0) return i;
    }
    return -1;
}

static inline void BleBonds_Upsert(BleBondTable& t, const BleBond& bond) {
    uint32_t maxSeq = 0u;
    for (int i = 0; i < t.count; ++i) {
        if (t.items[i].useSeq > maxSeq) maxSeq = t.items[i].useSeq;
    }
    int idx = BleBonds_Find(t, bond.addr);
    if (idx < 0) {
        if (t.count < kBleMaxBonds) {
            idx = t.count++;
        } else {
            idx = 0;
            for (int i = 1; i < t.count; ++i) {
                if (t.items[i].useSeq < t.items[idx].useSeq) idx = i;
            }
        }
    }
    t.items[idx] = bond;
    t.items[idx].useSeq = maxSeq + 1u;
}

static inline bool BleBonds_Remove(BleBondTable& t, const uint8_t addr[6]) {
    const int idx = BleBonds_Find(t, addr);
    if (idx < 0) return false;
    for (int i = idx; i + 1 < t.count; ++i) t.items[i] = t.items[i + 1];
    --t.count;
    memset(&t.items[t.count], 0, sizeof(BleBond));
    return true;
}

static inline uint32_t BleBonds_Crc32(const uint8_t* p, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static inline void BleBonds_Put32(uint8_t* p, uint32_t v) {
    BleLink_Put16(p, static_cast<uint16_t>(v & 0xFFFFu));
    BleLink_Put16(p + 2, static_cast<uint16_t>(v >> 16));
}
static inline uint32_t BleBonds_Get32(const uint8_t* p) {
    return static_cast<uint32_t>(BleLink_Le16(p)) | (static_cast<uint32_t>(BleLink_Le16(p + 2)) << 16);
}

// Devuelve los bytes escritos o 0 si no caben.
static inline size_t BleBonds_Serialize(const BleBondTable& t, uint8_t* out, size_t cap) {
    if (!out || t.count < 0 || t.count > kBleMaxBonds) return 0u;
    const size_t total = 8u + kBleBondEntry * static_cast<size_t>(t.count) + 4u;
    if (cap < total) return 0u;
    memset(out, 0, total);
    memcpy(out, "ALBB", 4);
    out[4] = 1u;
    out[5] = static_cast<uint8_t>(t.count);
    for (int i = 0; i < t.count; ++i) {
        uint8_t* e = out + 8u + kBleBondEntry * static_cast<size_t>(i);
        const BleBond& b = t.items[i];
        memcpy(e, b.addr, 6);
        e[6] = b.addrType;
        e[7] = b.keySize;
        memcpy(e + 8, b.ltk, 16);
        BleLink_Put16(e + 24, b.ediv);
        memcpy(e + 26, b.rand, 8);
        e[34] = b.flags;
        BleBonds_Put32(e + 35, b.useSeq);
    }
    BleBonds_Put32(out + total - 4u, BleBonds_Crc32(out, total - 4u));
    return total;
}

// Ante cualquier discrepancia (magic, version, tamano, CRC) deja la tabla vacia.
static inline bool BleBonds_Parse(const uint8_t* in, size_t len, BleBondTable& t) {
    BleBonds_Clear(t);
    if (!in || len < 12u || memcmp(in, "ALBB", 4) != 0 || in[4] != 1u) return false;
    const int count = in[5];
    if (count > kBleMaxBonds) return false;
    if (len != 8u + kBleBondEntry * static_cast<size_t>(count) + 4u) return false;
    if (BleBonds_Get32(in + len - 4u) != BleBonds_Crc32(in, len - 4u)) return false;
    for (int i = 0; i < count; ++i) {
        const uint8_t* e = in + 8u + kBleBondEntry * static_cast<size_t>(i);
        BleBond& b = t.items[i];
        memcpy(b.addr, e, 6);
        b.addrType = e[6];
        b.keySize = e[7];
        memcpy(b.ltk, e + 8, 16);
        b.ediv = BleLink_Le16(e + 24);
        memcpy(b.rand, e + 26, 8);
        b.flags = e[34];
        b.useSeq = BleBonds_Get32(e + 35);
    }
    t.count = count;
    return true;
}
