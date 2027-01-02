// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager_speedtest.h"
#include "manager_https.h"
#include "manager_firmware.h"
#include "manager_update.h"
#include "ui_msg.h"
#include "../src/anylink_ipc.h"
#include "XboxTcp.h"

#include <xtl.h>
#include <winsockx.h>
#include <xbox.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

void ManagerLog(const char* fmt, ...);

namespace {

// Se prueba la descarga completa de cada candidato antes de medir el ping
// contra el host, IP y puerto efectivos (incluidas las redirecciones).
struct SpeedEndpoint {
    const char*  name;
    const char*  downloadUrl;
};

static const SpeedEndpoint kEndpoints[] = {
    { "github",
      "https://github.com/Tupapa2712/AnyLink360/releases/latest/download/AnyLink360_firmware.pack" },
    { "cloudflare",
      "https://speed.cloudflare.com/__down?bytes=16000000" }
};
static const int kEndpointCount = static_cast<int>(sizeof(kEndpoints) / sizeof(kEndpoints[0]));

static const unsigned long kPingSamples = 3;            // promedio de 3 handshakes TCP
static const unsigned long kPingTimeoutMs = 3000;
static const unsigned long long kDownloadMaxBytes = 16ull * 1000ull * 1000ull; // corta antes el tiempo si la red es lenta
static const unsigned long long kDownloadMaxMs = 6500ull;                      // 5-8 s
static const unsigned int kHandshakeTimeoutMs = 6000u;
static const unsigned int kBodyTimeoutMs = 800u;
static const char kRawHost[] = "speed.cloudflare.com";
static const DWORD kRawMs = 2500u;                      // por cada medicion sin cifrar

static volatile LONG g_cancel = 0;
static volatile LONG g_lockState = 0;
static bool g_netInitialized = false;
static CRITICAL_SECTION g_lock;
static HANDLE g_worker = NULL;
static bool g_stopping = false;
static AnyLinkSpeedTestSnapshot g_snap;
static unsigned long long g_freqQ = 0;

static unsigned long long NowTicks() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<unsigned long long>(t.QuadPart);
}

static unsigned long long TicksToMs(unsigned long long ticks) {
    if (g_freqQ == 0) return ticks / 50000ull;
    return (ticks * 1000ull) / static_cast<unsigned long long>(g_freqQ);
}

static bool IsCancelled(void* = NULL) {
    return InterlockedCompareExchange(&g_cancel, 0, 0) != 0;
}

static void EnsureLock() {
    if (InterlockedCompareExchange(&g_lockState, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        g_freqQ = (f.QuadPart > 0) ? static_cast<unsigned long long>(f.QuadPart) : 50000000ull;
        memset(&g_snap, 0, sizeof(g_snap));
        strcpy(g_snap.server, "github.com:443");
        UiMsgSet(g_snap.message, sizeof(g_snap.message), MT_M_SPD_READY);
        InterlockedExchange(&g_lockState, 2);
        return;
    }
    while (InterlockedCompareExchange(&g_lockState, 0, 0) != 2) Sleep(1);
}

// Los mensajes van por id (ui_msg.h): se traducen al dibujarlos.
#define SetErr UiMsgSet

// XNetStartup (bypass security) + WSAStartup una sola vez por proceso.
// El updater/firmware dependen del socket Xbox; WSAStartup tambien es
// necesario para socket()/connect()/closesocket() del ping TCP.
static bool EnsureNetInit() {
    if (g_netInitialized) return true;

    XNetStartupParams xnsp;
    memset(&xnsp, 0, sizeof(xnsp));
    xnsp.cfgSizeOfStruct = sizeof(xnsp);
    xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    const int xr = XNetStartup(&xnsp);

    WSADATA wsa;
    memset(&wsa, 0, sizeof(wsa));
    const int wr = WSAStartup(MAKEWORD(2, 2), &wsa);

    ManagerLog("[SPEEDTEST] Red init: XNetStartup=%d WSAStartup=%d (BYPASS_SECURITY).", xr, wr);
    g_netInitialized = (wr == 0);
    return g_netInitialized;
}

static bool TcpHandshakeOnce(const char* ip, unsigned short port,
                             unsigned long& outMs, char* err, size_t errCap) {
    if (!ip || ip[0] == '\0') {
        SetErr(err, errCap, MT_M_IP_BAD, "-");
        return false;
    }
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        const int we = WSAGetLastError();
        SetErr(err, errCap, MT_M_CALL_FAIL, "socket()", we);
        return false;
    }
    BOOL optTrue = TRUE;
    setsockopt(s, SOL_SOCKET, 0x5801, (const char*)&optTrue, sizeof(optTrue));

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = inet_addr(ip);
    if (sa.sin_addr.s_addr == INADDR_NONE) {
        closesocket(s);
        SetErr(err, errCap, MT_M_IP_BAD, ip);
        return false;
    }

    const unsigned long long t0 = NowTicks();
    const int we = XboxTcpConnect(s, sa, kPingTimeoutMs, IsCancelled, NULL);
    const unsigned long long t1 = NowTicks();
    closesocket(s);
    if (we != 0) {
        char target[64];
        _snprintf(target, sizeof(target) - 1u, "%s:%u", ip, static_cast<unsigned>(port));
        target[sizeof(target) - 1u] = '\0';
        SetErr(err, errCap, MT_M_CALL_FAIL, target, we);
        return false;
    }
    unsigned long long ms = TicksToMs(t1 - t0);
    if (ms < 1ull) ms = 1ull;
    outMs = static_cast<unsigned long>(ms);
    return true;
}

static bool MeasurePingEndpoint(const AnyLinkHttpsSpeedResult& server,
                                char* err, size_t errCap) {
    EnterCriticalSection(&g_lock);
    g_snap.state = ANYLINK_SPEED_PING;
    UiMsgSet(g_snap.message, sizeof(g_snap.message), MT_M_SPD_PING);
    g_snap.progress = 80ul;
    LeaveCriticalSection(&g_lock);
    unsigned long long sumMs = 0ull;
    unsigned long minMs = 0xFFFFFFFFul;
    unsigned long maxMs = 0ul;
    for (unsigned long i = 0; i < kPingSamples; ++i) {
        if (IsCancelled()) {
            SetErr(err, errCap, MT_M_CANCELLED);
            return false;
        }
        unsigned long sample = 0ul;
        char perr[128];
        perr[0] = '\0';
        if (!TcpHandshakeOnce(server.ip, server.port, sample, perr, sizeof(perr))) {
            SetErr(err, errCap, MT_M_SPD_PING_FAIL, server.host,
                   perr);
            return false;
        }
        sumMs += sample;
        if (sample < minMs) minMs = sample;
        if (sample > maxMs) maxMs = sample;
        const unsigned long avgNow = static_cast<unsigned long>(sumMs / (i + 1ul));
        ManagerLog("[SPEEDTEST] Ping %s:%u (%s) muestra %lu/%lu: %lu ms",
                   server.host, static_cast<unsigned>(server.port), server.ip,
                   i + 1ul, kPingSamples, sample);
        EnterCriticalSection(&g_lock);
        g_snap.pingSamplesDone = i + 1ul;
        g_snap.pingSamplesTotal = kPingSamples;
        g_snap.pingLastMs = sample;
        g_snap.pingMs = avgNow;
        g_snap.pingMinMs = minMs;
        g_snap.pingMaxMs = maxMs;
        g_snap.progress = 80ul + ((i + 1ul) * 19ul) / kPingSamples;
        LeaveCriticalSection(&g_lock);
    }
    return true;
}

static void SetServerLocked(const AnyLinkHttpsSpeedResult& server) {
    _snprintf(g_snap.server, sizeof(g_snap.server) - 1u, "%s:%u", server.host, static_cast<unsigned>(server.port));
    g_snap.server[sizeof(g_snap.server) - 1u] = '\0';
}

struct DownloadCtx {
    unsigned long long firstByteTicks;
    unsigned long long lastLogTicks;
    const AnyLinkHttpsSpeedResult* server;
};

static void DownloadProgressCb(unsigned long long received,
                               unsigned long long total,
                               void* userData) {
    DownloadCtx* ctx = static_cast<DownloadCtx*>(userData);
    if (!ctx) return;
    const unsigned long long now = NowTicks();
    if (ctx->firstByteTicks == 0ull && received > 0ull) ctx->firstByteTicks = now;
    const unsigned long long denom = total != 0ull && total < kDownloadMaxBytes
        ? total : kDownloadMaxBytes;
    unsigned long pct = static_cast<unsigned long>((received * 100ull) / denom);
    const unsigned long timePct = ctx->firstByteTicks != 0ull && now > ctx->firstByteTicks
        ? static_cast<unsigned long>((TicksToMs(now - ctx->firstByteTicks) * 100ull) / kDownloadMaxMs) : 0ul;
    if (timePct > pct) pct = timePct;       // en redes lentas la prueba acaba por tiempo
    if (pct > 100ul) pct = 100ul;

    EnterCriticalSection(&g_lock);
    g_snap.downloadBytes = received;
    g_snap.downloadTotal = denom;
    g_snap.progress = (pct * 80ul) / 100ul;
    if (ctx->lastLogTicks == 0ull) SetServerLocked(*ctx->server);
    LeaveCriticalSection(&g_lock);

    if (ctx->lastLogTicks == 0ull || TicksToMs(now - ctx->lastLogTicks) >= 500u) {
        ctx->lastLogTicks = now;
        const unsigned long long elapsedMs =
            (ctx->firstByteTicks != 0ull && now > ctx->firstByteTicks)
                ? TicksToMs(now - ctx->firstByteTicks) : 0ull;
        const double partialMbps = (elapsedMs > 0ull)
            ? (static_cast<double>(received) * 8.0) / (static_cast<double>(elapsedMs) * 1000.0)
            : 0.0;
        ManagerLog("[SPEEDTEST] Descarga progreso: %llu/%llu bytes (%lu%%) %.2f Mbps parciales",
                   static_cast<unsigned long long>(received),
                    denom,
                   pct, partialMbps);
    }
}

static bool RunDownloadForEndpoint(const SpeedEndpoint& ep,
                                   AnyLinkHttpsSpeedResult& res, char* err, size_t errCap) {
    DownloadCtx dctx = { 0ull, 0ull, &res };
    EnterCriticalSection(&g_lock);
    g_snap.state = ANYLINK_SPEED_DOWNLOAD;
    UiMsgSet(g_snap.message, sizeof(g_snap.message), MT_M_SPD_DOWN);
    g_snap.server[0] = '\0';
    g_snap.pingSamplesDone = 0ul;
    g_snap.pingMs = 0ul;
    g_snap.pingMinMs = 0ul;
    g_snap.pingMaxMs = 0ul;
    g_snap.pingLastMs = 0ul;
    g_snap.downloadBytes = 0ull;
    g_snap.downloadTotal = kDownloadMaxBytes;
    g_snap.downloadMs = 0ul;
    g_snap.downloadMbpsX100 = 0ul;
    g_snap.progress = 0ul;
    LeaveCriticalSection(&g_lock);

    ManagerLog("[SPEEDTEST] Descarga inicio endpoint=%s url=%s maxBytes=%llu maxMs=%llu "
               "handshakeTimeout=%u bodyTimeout=%u",
                ep.name, ep.downloadUrl,
               static_cast<unsigned long long>(kDownloadMaxBytes),
               static_cast<unsigned long long>(kDownloadMaxMs),
               kHandshakeTimeoutMs, kBodyTimeoutMs);

    const bool ok = AnyLinkHttpsSpeedDownloadWindow(
        ep.downloadUrl, kDownloadMaxBytes, kDownloadMaxMs,
        kHandshakeTimeoutMs, kBodyTimeoutMs,
        DownloadProgressCb, &dctx,
        IsCancelled, NULL, &res, err, errCap);
    const unsigned long long tEnd = NowTicks();
    if (IsCancelled()) {
        SetErr(err, errCap, MT_M_CANCELLED);
        return false;
    }
    if (!ok) return false;
    if (res.bytes < 1024ull) {
        SetErr(err, errCap, MT_M_SPD_SHORT,
                res.bytes);
        return false;
    }
    const unsigned long long tFirst = dctx.firstByteTicks ? dctx.firstByteTicks : tEnd;
    const unsigned long long elapsedTicks = (tEnd > tFirst) ? (tEnd - tFirst) : 1ull;
    unsigned long elapsedMs = static_cast<unsigned long>(TicksToMs(elapsedTicks));
    if (elapsedMs < 1ul) elapsedMs = 1ul;

    EnterCriticalSection(&g_lock);
    SetServerLocked(res);
    g_snap.downloadBytes = res.bytes;
    g_snap.downloadMs = elapsedMs;
    g_snap.progress = 80ul;
    LeaveCriticalSection(&g_lock);

    ManagerLog("[SPEEDTEST] Descarga fin endpoint=%s host=%s:%u ip=%s bytes=%llu ms=%lu windowReached=%d",
                ep.name, res.host, static_cast<unsigned>(res.port), res.ip, res.bytes, elapsedMs,
               res.windowReached ? 1 : 0);
    return true;
}

// Descarga sin cifrar, solo para el registro: separa la red del coste del TLS y
// compara el buffer de 16 KB de fabrica con el grande. Si falla, no cambia el resultado.
static void LogRawRate(const char* ip, bool bigBuffer) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return;
    BOOL optTrue = TRUE;
    setsockopt(s, SOL_SOCKET, 0x5801, (const char*)&optTrue, sizeof(optTrue));
    const int setError = bigBuffer && XboxTcpBigReceive(s) != 0 ? WSAGetLastError() : 0;
    int window = 0;
    int windowLen = sizeof(window);
    getsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<char*>(&window), &windowLen);

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(80);
    sa.sin_addr.s_addr = inet_addr(ip);
    int error = XboxTcpConnect(s, sa, kPingTimeoutMs, IsCancelled, NULL);
    char request[192];
    const int requestLen = _snprintf(request, sizeof(request) - 1u,
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "User-Agent: AnyLink360-Manager\r\n"
        "Connection: close\r\n\r\n", "/__down?bytes=16000000", kRawHost);
    if (error == 0 && send(s, request, requestLen, 0) != requestLen) error = WSAGetLastError();

    static char buf[16384];         // solo hay un hilo de prueba a la vez
    unsigned long long bytes = 0ull, first = 0ull, last = 0ull;
    unsigned long reads = 0ul, waits = 0ul;
    int status = 0;
    while (error == 0 && !IsCancelled()) {
        const int n = recv(s, buf, sizeof(buf), 0);
        if (n == 0) break;
        if (n < 0) {
            error = WSAGetLastError();
            if (error != WSAEWOULDBLOCK) break;
            ++waits;
            error = XboxTcpWait(s, false, GetTickCount(), 1500u, IsCancelled, NULL);
            continue;
        }
        last = NowTicks();
        if (first == 0ull) {
            first = last;               // el primer trozo solo pone el reloj en marcha
            if (n > 12 && memcmp(buf, "HTTP/1.", 7) == 0) status = atoi(buf + 9);
            if (status != 200) break;
            continue;
        }
        bytes += static_cast<unsigned long long>(n);
        ++reads;
        if (TicksToMs(last - first) >= kRawMs) break;
    }
    closesocket(s);
    const unsigned long ms = first != 0ull ? static_cast<unsigned long>(TicksToMs(last - first)) : 0ul;
    ManagerLog("[SPEEDTEST] Red sin cifrar buffer=%d (ajuste=%d): %.2f Mbps, %llu bytes en %lu ms, "
               "lecturas=%lu esperas=%lu http=%d error=%d", window, setError,
               ms != 0ul ? static_cast<double>(bytes) * 8.0 / (static_cast<double>(ms) * 1000.0) : 0.0,
               bytes, ms, reads, waits, status, error);
}

static void LogRawRates() {
    XNDNS* dns = NULL;
    if (IsCancelled() || XNetDnsLookup(kRawHost, NULL, &dns) != 0 || !dns) return;
    for (int i = 0; i < 60 && dns->iStatus == WSAEINPROGRESS && !IsCancelled(); ++i) Sleep(50);
    char ip[64] = "";
    if (dns->iStatus == 0 && dns->cina > 0) XNetInAddrToString(dns->aina[0], ip, sizeof(ip));
    XNetDnsRelease(dns);
    if (!ip[0]) return;
    LogRawRate(ip, false);
    if (!IsCancelled()) LogRawRate(ip, true);
}

// Fallo el DNS de todos los servidores: el problema es la red, no el ultimo que se probo.
static void SetNetworkError(AnyLinkHttpsSpeedResult& result, char* err, size_t errCap) {
    XNADDR addr;
    memset(&addr, 0, sizeof(addr));
    const DWORD st = XNetGetTitleXnAddr(&addr);
    const bool hasIp = st != XNET_GET_XNADDR_PENDING && (st & XNET_GET_XNADDR_NONE) == 0u && addr.ina.s_addr != 0u;
    const DWORD link = XNetGetEthernetLinkStatus();
    ManagerLog("[SPEEDTEST] Sin DNS en ningun servidor: xnaddr=0x%08X ip=%u.%u.%u.%u enlace=0x%X",
               static_cast<unsigned>(st), addr.ina.S_un.S_un_b.s_b1, addr.ina.S_un.S_un_b.s_b2,
               addr.ina.S_un.S_un_b.s_b3, addr.ina.S_un.S_un_b.s_b4, static_cast<unsigned>(link));
    UiMsgSet(err, errCap, hasIp ? MT_WZ_W_DNS :
             ((link & XNET_ETHERNET_LINK_ACTIVE) == 0u ? MT_ENET_LINKDOWN : MT_WZ_W_DHCP));
    result.host[0] = '\0';
}

static bool RunWorkerBody(AnyLinkHttpsSpeedResult& result, char* err, size_t errCap) {
    result.phase = "red-init";
    if (IsCancelled()) return false;
    if (!EnsureNetInit()) {
        SetErr(err, errCap, MT_M_NET_INIT);
        return false;
    }
    int dnsFails = 0;
    for (int e = 0; e < kEndpointCount && !IsCancelled(); ++e) {
        err[0] = '\0';
        if (RunDownloadForEndpoint(kEndpoints[e], result, err, errCap) && !IsCancelled()) {
            result.phase = "tcp-ping";
            if (MeasurePingEndpoint(result, err, errCap)) {
                LogRawRates();
                return true;
            }
        }
        char text[400];
        ManagerLog("[SPEEDTEST] Intento endpoint=%s fase=%s host=%s ip=%s resultado=%s detalle=%s",
                   kEndpoints[e].name, result.phase, result.host, result.ip,
                   IsCancelled() ? "cancelado" : "error", UiMsgLog(err, text, sizeof(text)));
        if (result.phase && strcmp(result.phase, "dns") == 0) ++dnsFails;
    }
    if (dnsFails == kEndpointCount && !IsCancelled()) SetNetworkError(result, err, errCap);
    return false;
}

static DWORD WINAPI SpeedWorkerThreadProc(LPVOID) {
    char err[sizeof(g_snap.errorText)] = "";
    AnyLinkHttpsSpeedResult result;
    memset(&result, 0, sizeof(result));
    bool ok = false;
    ManagerLog("[SPEEDTEST] Inicio de test (worker).");
    __try {
        ok = RunWorkerBody(result, err, sizeof(err));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        SetErr(err, sizeof(err), MT_M_SPD_EXCEPTION,
               static_cast<unsigned>(GetExceptionCode()));
    }

    EnterCriticalSection(&g_lock);
    const bool cancelled = IsCancelled();
    if (cancelled) {
        g_snap.state = ANYLINK_SPEED_CANCELLED;
        UiMsgSet(g_snap.message, sizeof(g_snap.message), MT_M_SPD_CANCELLED);
    } else if (!ok) {
        g_snap.state = ANYLINK_SPEED_ERROR;
        if (result.host[0]) SetServerLocked(result);
        if (!err[0]) UiMsgSet(err, sizeof(err), MT_M_SPD_FAILED);
        strcpy(g_snap.errorText, err);
        strcpy(g_snap.message, err);
    } else {
        const double mbpsX100 = (static_cast<double>(g_snap.downloadBytes) * 0.8) /
                                static_cast<double>(g_snap.downloadMs);
        g_snap.downloadMbpsX100 = static_cast<unsigned long>(mbpsX100 + 0.5);
        g_snap.progress = 100ul;
        g_snap.state = ANYLINK_SPEED_DONE;
        SetErr(g_snap.message, sizeof(g_snap.message), MT_M_SPD_RESULT,
               g_snap.pingMs, g_snap.downloadMbpsX100 / 100ul, g_snap.downloadMbpsX100 % 100ul);
    }
    char text[400];
    UiMsgLog(g_snap.message, text, sizeof(text));
    LeaveCriticalSection(&g_lock);
    ManagerLog("[SPEEDTEST] Fin resultado=%s fase=%s host=%s:%u ip=%s: %s",
               cancelled ? "cancelado" : (ok ? "ok" : "error"),
               result.phase ? result.phase : "worker", result.host, static_cast<unsigned>(result.port),
               result.ip, text);
    return 0;
}

} // namespace

void AnyLinkSpeedTest_Init() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    const unsigned long prevState = g_snap.state;
    if (prevState == ANYLINK_SPEED_IDLE) {
        UiMsgSet(g_snap.message, sizeof(g_snap.message), MT_M_SPD_READY);
    }
    LeaveCriticalSection(&g_lock);
}

bool AnyLinkSpeedTest_IsBusy() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    const bool busy = g_worker && WaitForSingleObject(g_worker, 0) != WAIT_OBJECT_0;
    LeaveCriticalSection(&g_lock);
    return busy;
}

bool AnyLinkSpeedTest_Start() {
    EnsureLock();
    if (AnyLinkFirmware_IsBusy() || AnyLinkUpdate_IsBusy()) return false;
    EnterCriticalSection(&g_lock);
    if (g_stopping || (g_worker && WaitForSingleObject(g_worker, 0) != WAIT_OBJECT_0)) {
        LeaveCriticalSection(&g_lock);
        return false;
    }
    if (g_worker) CloseHandle(g_worker);
    InterlockedExchange(&g_cancel, 0);
    memset(&g_snap, 0, sizeof(g_snap));
    g_snap.state = ANYLINK_SPEED_DOWNLOAD;
    g_snap.pingSamplesTotal = kPingSamples;
    g_snap.downloadTotal = kDownloadMaxBytes;
    UiMsgSet(g_snap.message, sizeof(g_snap.message), MT_M_SPD_STARTING);
    g_worker = CreateThread(NULL, 256u * 1024u, SpeedWorkerThreadProc, NULL, CREATE_SUSPENDED, NULL);
    const bool started = (g_worker != NULL);
    if (!started) {
        g_snap.state = ANYLINK_SPEED_ERROR;
        UiMsgSet(g_snap.errorText, sizeof(g_snap.errorText), MT_M_THREAD_FAIL);
        strcpy(g_snap.message, g_snap.errorText);
    } else {
        XSetThreadProcessor(g_worker, 4);               // el dibujo va en el 0 y el USB de red en el 2
        ResumeThread(g_worker);
    }
    LeaveCriticalSection(&g_lock);
    return started;
}

void AnyLinkSpeedTest_Cancel() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    if (g_snap.state == ANYLINK_SPEED_PING || g_snap.state == ANYLINK_SPEED_DOWNLOAD) {
        InterlockedExchange(&g_cancel, 1);
    }
    LeaveCriticalSection(&g_lock);
}

void AnyLinkSpeedTest_Shutdown() {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    g_stopping = true;
    InterlockedExchange(&g_cancel, 1);
    HANDLE worker = g_worker;
    LeaveCriticalSection(&g_lock);
    if (worker) {
        WaitForSingleObject(worker, INFINITE);
        EnterCriticalSection(&g_lock);
        CloseHandle(worker);
        g_worker = NULL;
        LeaveCriticalSection(&g_lock);
    }
}

void AnyLinkSpeedTest_GetSnapshot(AnyLinkSpeedTestSnapshot& out) {
    EnsureLock();
    EnterCriticalSection(&g_lock);
    out = g_snap;
    LeaveCriticalSection(&g_lock);
}
