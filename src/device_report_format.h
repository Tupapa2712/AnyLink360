// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Informe de dispositivo (6.0 fase 3): formato del texto, privacidad, limite de
// tamano y captura de reportes. Logica pura, sin XDK, para probarla en host.

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const size_t kDevReportMaxBytes = 256u * 1024u;
static const int    kDevReportMaxReports = 64;
static const int    kDevReportReportBytes = 64;

// --- Captura de reportes de entrada ---------------------------------------
// El productor puede ser un DPC: solo copia a memoria.
struct DevReportSample {
    uint32_t ms;
    uint16_t len;      // longitud real; se guardan como mucho 64 bytes
    uint8_t  data[kDevReportReportBytes];
};
struct DevReportCapture {
    volatile long count;
    DevReportSample s[kDevReportMaxReports];
};

static inline bool DevReport_CaptureAt(DevReportCapture& c, int index, uint32_t ms,
                                       const uint8_t* data, uint16_t len) {
    if (!data || len == 0u || index < 0 || index >= kDevReportMaxReports) return false;
    DevReportSample& e = c.s[index];
    e.ms = ms;
    e.len = len;
    memcpy(e.data, data, len < kDevReportReportBytes ? len : kDevReportReportBytes);
    return true;
}

// --- Escritor con tope de tamano ------------------------------------------
typedef bool (*DevReportSinkFn)(void* ctx, const char* text, size_t len);

struct DevReportWriter {
    DevReportSinkFn sink;
    void*  ctx;
    size_t written;
    bool   truncated;
    bool   failed;
};

static const char kDevReportTruncatedMark[] = "\r\n[recortado a 256 KB]\r\n";

static inline void DevReport_WriterInit(DevReportWriter& w, DevReportSinkFn sink, void* ctx) {
    w.sink = sink;
    w.ctx = ctx;
    w.written = 0u;
    w.truncated = false;
    w.failed = false;
}

static inline void DevReport_Write(DevReportWriter& w, const char* text, size_t len) {
    if (w.truncated || w.failed || !w.sink) return;
    const size_t mark = sizeof(kDevReportTruncatedMark) - 1u;
    if (w.written + len + mark > kDevReportMaxBytes) {
        w.truncated = true;
        if (w.sink(w.ctx, kDevReportTruncatedMark, mark)) w.written += mark;
        else w.failed = true;
        return;
    }
    if (w.sink(w.ctx, text, len)) w.written += len;
    else w.failed = true;
}

static inline void DevReport_Line(DevReportWriter& w, const char* fmt, ...) {
    char line[400];
    va_list args;
    va_start(args, fmt);
#ifdef _MSC_VER
    _vsnprintf(line, sizeof(line) - 3u, fmt, args);
#else
    vsnprintf(line, sizeof(line) - 3u, fmt, args);
#endif
    va_end(args);
    line[sizeof(line) - 3u] = '\0';
    const size_t n = strlen(line);
    line[n] = '\r';
    line[n + 1u] = '\n';
    DevReport_Write(w, line, n + 2u);
}

static inline void DevReport_Hex(DevReportWriter& w, const uint8_t* data, size_t len) {
    static const char kHex[] = "0123456789ABCDEF";
    for (size_t off = 0u; off < len && !w.truncated && !w.failed; off += 16u) {
        char line[64];
        size_t p = 0u;
        for (size_t i = off; i < len && i < off + 16u; ++i) {
            line[p++] = ' ';
            line[p++] = kHex[data[i] >> 4];
            line[p++] = kHex[data[i] & 0x0Fu];
        }
        line[p] = '\0';
        DevReport_Line(w, "  %04X:%s", static_cast<unsigned>(off), line);
    }
}

// --- Nombre de archivo y privacidad ----------------------------------------
static inline void DevReport_FileName(uint16_t vid, uint16_t pid, char* out, size_t cap) {
    if (!out || cap == 0u) return;
#ifdef _MSC_VER
    _snprintf(out, cap - 1u, "device_report_%04X_%04X.txt",
              static_cast<unsigned>(vid), static_cast<unsigned>(pid));
#else
    snprintf(out, cap - 1u, "device_report_%04X_%04X.txt",
             static_cast<unsigned>(vid), static_cast<unsigned>(pid));
#endif
    out[cap - 1u] = '\0';
}

static inline bool DevReport_IsHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// Longitud de una direccion que empieza en s: 17 (AA:BB:...) , 12 (AABB...) o 0.
static inline int DevReport_AddressLen(const char* s) {
    int i = 0;
    for (; i < 17; ++i) {
        if ((i % 3) == 2) { if (s[i] != ':' && s[i] != '-' && s[i] != '_') break; }
        else if (!DevReport_IsHex(s[i])) break;
    }
    if (i == 17) return 17;
    for (i = 0; i < 12; ++i) {
        if (!DevReport_IsHex(s[i])) return 0;
    }
    return 12;
}

// Copia un texto de un dispositivo: sin caracteres de control y sin nada que
// parezca una direccion Bluetooth completa.
static inline void DevReport_Sanitize(const char* in, char* out, size_t cap) {
    if (!out || cap == 0u) return;
    size_t j = 0u;
    size_t i = 0u;
    while (in && in[i] != '\0' && j + 1u < cap) {
        const int n = DevReport_AddressLen(in + i);
        if (n != 0) {
            const char* mark = "[oculto]";
            while (*mark && j + 1u < cap) out[j++] = *mark++;
            i += static_cast<size_t>(n);
            continue;
        }
        const unsigned char ch = static_cast<unsigned char>(in[i++]);
        out[j++] = (ch >= 0x20u && ch < 0x7Fu) ? static_cast<char>(ch) : '?';
    }
    out[j] = '\0';
}

// "AA:BB:CC:DD:EE:FF" -> "xx:xx:xx:DD:EE:FF".
static inline void DevReport_MaskAddress(const char* mac, char* out, size_t cap) {
    if (!out || cap == 0u) return;
    out[0] = '\0';
    if (!mac || strlen(mac) != 17u || cap < 18u) return;
    memcpy(out, "xx:xx:xx:", 9);
    memcpy(out + 9, mac + 9, 8);
    out[17] = '\0';
}

// --- Descriptores ----------------------------------------------------------
// Recorre un descriptor de configuracion y devuelve cada interfaz HID con la
// longitud declarada de su descriptor de reportes. cursor empieza en 0.
static inline bool DevReport_NextHidInterface(const uint8_t* cfg, size_t len, size_t& cursor,
                                              uint8_t& ifNum, uint16_t& reportLen) {
    bool inHid = false;
    uint8_t current = 0u;
    while (cursor + 2u <= len) {
        const uint8_t bLen = cfg[cursor];
        const uint8_t bType = cfg[cursor + 1u];
        if (bLen < 2u || cursor + bLen > len) break;
        const uint8_t* d = cfg + cursor;
        cursor += bLen;
        if (bType == 0x04u && bLen >= 9u) {
            inHid = (d[5] == 0x03u && d[3] == 0u);
            current = d[2];
        } else if (bType == 0x21u && bLen >= 9u && inHid) {
            ifNum = current;
            reportLen = static_cast<uint16_t>(d[7] | (d[8] << 8));
            inHid = false;
            return true;
        }
    }
    return false;
}

// Una linea legible por cada interfaz y endpoint.
static inline void DevReport_Interfaces(DevReportWriter& w, const uint8_t* cfg, size_t len) {
    size_t off = 0u;
    while (off + 2u <= len) {
        const uint8_t bLen = cfg[off];
        const uint8_t bType = cfg[off + 1u];
        if (bLen < 2u || off + bLen > len) break;
        const uint8_t* d = cfg + off;
        if (bType == 0x04u && bLen >= 9u) {
            DevReport_Line(w, "  interfaz %u alt %u clase %02X/%02X/%02X endpoints %u",
                           d[2], d[3], d[5], d[6], d[7], d[4]);
        } else if (bType == 0x05u && bLen >= 7u) {
            DevReport_Line(w, "    endpoint 0x%02X atributos 0x%02X maxPaquete %u intervalo %u",
                           d[2], d[3], static_cast<unsigned>(d[4] | (d[5] << 8)), d[6]);
        }
        off += bLen;
    }
}
