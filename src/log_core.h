// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string.h>

// Nucleo del registro, sin consola ni disco: anillo en memoria, tope por sesion y
// escritor por lotes. Quien escribe una linea nunca espera al disco; solo el hilo del
// registro lo toca. logger.cpp pone el cerrojo del anillo, el hilo y los archivos.

// Lineas completas una detras de otra. Push y Pop se llaman con el mismo cerrojo.
struct LogRing {
    char*        buf;
    unsigned int cap;
    unsigned int head;    // bytes escritos desde siempre
    unsigned int tail;    // bytes leidos desde siempre
    unsigned int lost;    // lineas perdidas por anillo lleno

    void Init(char* memory, unsigned int bytes) {
        buf = memory;
        cap = bytes;
        head = tail = lost = 0u;
    }
    unsigned int Used() const { return head - tail; }

    bool Push(const char* line, unsigned int len) {
        if (!buf || len == 0u) return false;
        if (len > cap - Used()) {
            ++lost;
            return false;
        }
        const unsigned int at = head % cap;
        const unsigned int first = (len < cap - at) ? len : cap - at;
        memcpy(buf + at, line, first);
        memcpy(buf, line + first, len - first);
        head += len;
        return true;
    }

    // Copia sin consumir: si el disco falla, las lineas siguen en el anillo.
    unsigned int Peek(char* out, unsigned int outCap) const {
        unsigned int n = Used();
        if (n > outCap) n = outCap;
        if (n == 0u) return 0u;
        const unsigned int at = tail % cap;
        const unsigned int first = (n < cap - at) ? n : cap - at;
        memcpy(out, buf + at, first);
        memcpy(out + first, buf, n - first);
        return n;
    }
    void Consume(unsigned int n) { tail += n; }
};

// Con cap potencia de 2 el resto de head y tail no salta al dar la vuelta a 2^32.
typedef char assert_log_u32[(sizeof(unsigned int) == 4u) ? 1 : -1];

enum LogVerdict { LOG_DROP = 0, LOG_KEEP, LOG_KEEP_AND_NOTICE };

// Tope de lo que se escribe en una sesion. Pasado, solo entran errores (pocos por
// minuto) y las lineas que dicen hasta cuando siguio viva la consola.
struct LogSession {
    unsigned int bytes;
    unsigned int capBytes;
    unsigned int errMinute;
    unsigned int errCount;
    bool         noticed;

    void Init(unsigned int limit) {
        memset(this, 0, sizeof(*this));
        capBytes = limit;
    }

    LogVerdict Decide(bool isError, const char* text, unsigned int len, unsigned int nowMs) {
        if (bytes < capBytes) {
            bytes += len;
            return LOG_KEEP;
        }
        const bool first = !noticed;
        noticed = true;
        bool keep = strncmp(text, "[SALUD]", 7) == 0 || strncmp(text, "[BT] latido", 11) == 0;
        if (!keep && isError) {
            const unsigned int minute = nowMs / 60000u;
            if (minute != errMinute) {
                errMinute = minute;
                errCount = 0u;
            }
            keep = errCount < 10u;
            if (keep) ++errCount;
        }
        if (first) return LOG_KEEP_AND_NOTICE; // esta linea aun entra, con el aviso
        return keep ? LOG_KEEP : LOG_DROP;
    }
};

struct LogSink {
    void* ctx;
    // Anade al final; en *size deja el tamano del archivo (0 = desconocido).
    bool (*append)(void* ctx, const char* data, unsigned int len, unsigned int* size);
    // Archiva el actual y empieza otro.
    void (*rotate)(void* ctx);
    void (*lock)(void* ctx);
    void (*unlock)(void* ctx);
};

struct LogWriter {
    enum { kRetryMinMs = 1000, kRetryMaxMs = 30000 };

    unsigned int rotateBytes;
    unsigned int retryMs;       // 0 = el ultimo intento fue bien
    unsigned int retryAtMs;

    void Init(unsigned int rotateAt) {
        rotateBytes = rotateAt;
        retryMs = 0u;
        retryAtMs = 0u;
    }

    // Pasa el anillo al disco. false = queda algo sin escribir porque el disco falla.
    bool Service(LogRing& ring, const LogSink& sink, char* batch, unsigned int batchCap,
                 unsigned int nowMs) {
        if (retryMs != 0u && static_cast<int>(nowMs - retryAtMs) < 0) return false;
        for (;;) {
            sink.lock(sink.ctx);
            const unsigned int n = ring.Peek(batch, batchCap);
            sink.unlock(sink.ctx);
            if (n == 0u) return true;
            unsigned int size = 0u;
            if (!sink.append(sink.ctx, batch, n, &size)) {
                retryMs = retryMs == 0u ? kRetryMinMs : retryMs * 2u;
                if (retryMs > kRetryMaxMs) retryMs = kRetryMaxMs;
                retryAtMs = nowMs + retryMs;
                return false;
            }
            retryMs = 0u;
            sink.lock(sink.ctx);
            ring.Consume(n);
            sink.unlock(sink.ctx);
            if (size > rotateBytes) sink.rotate(sink.ctx);
        }
    }
};
