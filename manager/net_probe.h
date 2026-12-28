// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Prueba de Internet del asistente Wi-Fi: DNS y una peticion HTTP sin cifrar a un
// servidor fijo, en un hilo propio y con limite de tiempo. La peticion no lleva nada
// de la consola ni del usuario. detectportal.firefox.com es el punto que Mozilla
// publica para comprobar la conexion y contesta "success".

#include <string.h>

#define NETPROBE_HOST "detectportal.firefox.com"
#define NETPROBE_REQUEST "GET /success.txt HTTP/1.1\r\nHost: " NETPROBE_HOST "\r\nConnection: close\r\n\r\n"

enum NetProbeResult {
    NETPROBE_IDLE = 0,
    NETPROBE_BUSY,
    NETPROBE_OK,
    NETPROBE_DNS,           // el nombre no se resolvio
    NETPROBE_NOREPLY,       // resuelve, pero el servidor no contesta o contesta con error
    NETPROBE_PORTAL         // contesta otra pagina: red que pide iniciar sesion
};

// Lo recibido (cabecera y cuerpo) a resultado. len 0: no llego nada.
static inline NetProbeResult NetProbe_Classify(const char* r, int len) {
    if (!r || len < 12 || strncmp(r, "HTTP/1.", 7) != 0 || r[8] != ' ') return NETPROBE_NOREPLY;
    if (r[9] == '5') return NETPROBE_NOREPLY;
    if (strncmp(r + 9, "200", 3) != 0) return NETPROBE_PORTAL;
    for (int i = 12; i + 4 <= len; ++i) {
        if (memcmp(r + i, "\r\n\r\n", 4) != 0) continue;
        if (len - i - 4 < 7) return NETPROBE_NOREPLY;       // se corto antes del cuerpo
        return memcmp(r + i + 4, "success", 7) == 0 ? NETPROBE_OK : NETPROBE_PORTAL;
    }
    return NETPROBE_NOREPLY;
}

// false: la anterior aun no ha terminado (se esta cancelando); volver a intentar.
bool NetProbe_Start();
void NetProbe_Cancel();             // no espera
NetProbeResult NetProbe_State();
void NetProbe_Shutdown();           // cancela y espera al hilo (al salir)
