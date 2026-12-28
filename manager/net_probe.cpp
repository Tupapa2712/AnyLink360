// SPDX-License-Identifier: GPL-3.0-or-later
#include "net_probe.h"
#include "XboxTcp.h"

#include <xtl.h>
#include <winsockx.h>
#include <xbox.h>

void ManagerLog(const char* fmt, ...);

namespace {

const DWORD kDnsMs = 6000u;
const DWORD kConnectMs = 5000u;
const DWORD kReplyMs = 5000u;

HANDLE g_thread = NULL;
volatile LONG g_cancel = 0;
volatile LONG g_result = NETPROBE_IDLE;
bool g_net = false;                 // solo lo usa el hilo, y no hay dos a la vez

bool Cancelled(void* = NULL) { return InterlockedCompareExchange(&g_cancel, 0, 0) != 0; }

bool NetInit() {
    if (g_net) return true;
    XNetStartupParams x;
    memset(&x, 0, sizeof(x));
    x.cfgSizeOfStruct = sizeof(x);
    x.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    XNetStartup(&x);
    WSADATA w;
    memset(&w, 0, sizeof(w));
    g_net = WSAStartup(MAKEWORD(2, 2), &w) == 0;
    return g_net;
}

bool Resolve(IN_ADDR& out) {
    XNDNS* dns = NULL;
    if (XNetDnsLookup(NETPROBE_HOST, NULL, &dns) != 0 || !dns) return false;
    const DWORD t0 = GetTickCount();
    while (dns->iStatus == WSAEINPROGRESS && !Cancelled() && GetTickCount() - t0 < kDnsMs) Sleep(50);
    const bool ok = dns->iStatus == 0 && dns->cina > 0;
    if (ok) out = dns->aina[0];
    XNetDnsRelease(dns);
    return ok;
}

NetProbeResult Fetch(const IN_ADDR& ip) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return NETPROBE_NOREPLY;
    BOOL insecure = TRUE;
    setsockopt(s, SOL_SOCKET, 0x5801, reinterpret_cast<const char*>(&insecure), sizeof(insecure));
    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(80);
    sa.sin_addr = ip;
    char reply[768];
    int len = 0;
    if (XboxTcpConnect(s, sa, kConnectMs, Cancelled, NULL) == 0) {
        const int want = static_cast<int>(sizeof(NETPROBE_REQUEST)) - 1;
        if (send(s, NETPROBE_REQUEST, want, 0) == want) {
            const DWORD t0 = GetTickCount();
            while (len < static_cast<int>(sizeof(reply)) && XboxTcpWait(s, false, t0, kReplyMs, Cancelled, NULL) == 0) {
                const int n = recv(s, reply + len, static_cast<int>(sizeof(reply)) - len, 0);
                if (n <= 0) break;
                len += n;
                if (NetProbe_Classify(reply, len) == NETPROBE_OK) break;
            }
        }
    }
    closesocket(s);
    return NetProbe_Classify(reply, len);
}

DWORD WINAPI Worker(LPVOID) {
    NetProbeResult r = NETPROBE_NOREPLY;
    __try {
        IN_ADDR ip;
        if (NetInit()) r = Resolve(ip) ? Fetch(ip) : NETPROBE_DNS;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = NETPROBE_NOREPLY;
    }
    ManagerLog("[WIZ-WIFI] probe result=%d", static_cast<int>(r));
    InterlockedExchange(&g_result, Cancelled() ? NETPROBE_IDLE : r);
    return 0u;
}

} // namespace

bool NetProbe_Start() {
    if (g_thread) {
        if (WaitForSingleObject(g_thread, 0) != WAIT_OBJECT_0) return false;
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    InterlockedExchange(&g_cancel, 0);
    InterlockedExchange(&g_result, NETPROBE_BUSY);
    g_thread = CreateThread(NULL, 64 * 1024, Worker, NULL, 0, NULL);
    if (!g_thread) InterlockedExchange(&g_result, NETPROBE_NOREPLY);
    return true;
}

void NetProbe_Cancel() {
    InterlockedExchange(&g_cancel, 1);
}

NetProbeResult NetProbe_State() {
    return static_cast<NetProbeResult>(InterlockedCompareExchange(&g_result, 0, 0));
}

void NetProbe_Shutdown() {
    NetProbe_Cancel();
    if (!g_thread) return;
    // Cada paso tiene su limite, asi que el hilo acaba; no se le mata.
    WaitForSingleObject(g_thread, kDnsMs + kConnectMs + kReplyMs + 2000u);
    CloseHandle(g_thread);
    g_thread = NULL;
}
