#pragma once

#include <xtl.h>
#include <winsockx.h>

#ifndef SO_ERROR
#define SO_ERROR 0x1007
#endif

typedef bool (*XboxTcpCancelFn)(void*);

// Descargas: con los 16 KB de fabrica la velocidad queda en 16 KB por ida y vuelta.
// 64240 = 44 segmentos de 1460 y cabe en la ventana TCP sin escalado.
// Llamar antes de connect()/listen(). Si falla, sigue el tamano de fabrica.
static inline int XboxTcpBigReceive(SOCKET sock) {
    const int bytes = 64240;
    return setsockopt(sock, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&bytes), sizeof(bytes));
}

// The worker owns the socket, including across cancellation.
static inline int XboxTcpWait(SOCKET sock, bool write, DWORD started, DWORD timeoutMs,
                              XboxTcpCancelFn cancel, void* user) {
    for (;;) {
        if (cancel && cancel(user)) return WSAEINTR;
        const DWORD elapsed = GetTickCount() - started;
        if (elapsed >= timeoutMs) return WSAETIMEDOUT;
        DWORD waitMs = timeoutMs - elapsed;
        if (waitMs > 50u) waitMs = 50u;
        timeval tv = { 0, static_cast<long>(waitMs * 1000u) };
        fd_set ready, failed;
        FD_ZERO(&ready);
        FD_ZERO(&failed);
        FD_SET(sock, &ready);
        FD_SET(sock, &failed);
        const int rc = select(0, write ? NULL : &ready, write ? &ready : NULL, &failed, &tv);
        if (rc == SOCKET_ERROR) return WSAGetLastError();
        if (rc > 0) {
            if (FD_ISSET(sock, &failed)) {
                int error = 0;
                int length = sizeof(error);
                if (getsockopt(sock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &length) == 0 &&
                    error != 0) return error;
                return WSAECONNABORTED;
            }
            return 0;
        }
    }
}

static inline int XboxTcpConnect(SOCKET sock, const sockaddr_in& address, DWORD timeoutMs,
                                XboxTcpCancelFn cancel, void* user) {
    if (cancel && cancel(user)) return WSAEINTR;
    u_long nonblocking = 1;
    if (ioctlsocket(sock, FIONBIO, &nonblocking) == SOCKET_ERROR) return WSAGetLastError();
    const DWORD started = GetTickCount();
    if (connect(sock, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0) return 0;
    const int error = WSAGetLastError();
    if (error != WSAEWOULDBLOCK && error != WSAEINPROGRESS) return error;
    return XboxTcpWait(sock, true, started, timeoutMs, cancel, user);
}
