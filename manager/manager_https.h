// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdio.h>
#include <stddef.h>

// Cliente HTTPS minimo para AnyLink 360 Manager (XboxTLS/BearSSL).
// Soporta TLS 1.2, validacion de cadena contra anclas embebidas, redirecciones
// de GitHub y descarga en memoria o a un archivo con SHA-256 incremental.

typedef void (*AnyLinkHttpsProgressFn)(unsigned long long received,
                                      unsigned long long total,
                                      void* userData);
typedef bool (*AnyLinkHttpsCancelFn)(void* userData);

// Devuelve true solo si la respuesta final es HTTP 200 y el cuerpo se copio
// completo. En caso de error no deja el archivo como valido: el llamador debe
// borrar el archivo temporal.
bool AnyLinkHttpsGet(const char* url,
                     char* memBuf, size_t memCap, size_t* outMemLen,
                     FILE* outFile, unsigned long long maxBytes,
                     char* outSha256Hex, size_t outSha256Cap,
                     AnyLinkHttpsProgressFn progress, void* progressUser,
                     char* errorText, size_t errorCap);

// Descarga HTTPS descartando el cuerpo (para el test de velocidad): no usa
// RAM ni disco, informa el progreso y permite cancelar entre lecturas.
bool AnyLinkHttpsSpeedDownload(const char* url, unsigned long long maxBytes,
                               AnyLinkHttpsProgressFn progress, void* progressUser,
                               AnyLinkHttpsCancelFn cancel, void* cancelUser,
                               char* errorText, size_t errorCap);

// Variante del test de velocidad con ventana controlada (por bytes o tiempo)
// reutilizando el mismo transporte XboxTLS de manager_https.cpp. Devuelve true
// con los bytes medidos aunque la ventana corte la descarga antes del final.
struct AnyLinkHttpsSpeedResult {
    unsigned long long bytes;
    bool               windowReached; // corto por limite de bytes/tiempo o inactividad
    char               host[256];
    char               ip[64];
    unsigned short     port;
    const char*        phase;
};

bool AnyLinkHttpsSpeedDownloadWindow(const char* url,
                                     unsigned long long maxBytes,
                                     unsigned long long maxMs,
                                     unsigned int handshakeTimeoutMs,
                                     unsigned int bodyTimeoutMs,
                                     AnyLinkHttpsProgressFn progress, void* progressUser,
                                     AnyLinkHttpsCancelFn cancel, void* cancelUser,
                                     AnyLinkHttpsSpeedResult* outResult,
                                     char* errorText, size_t errorCap);
