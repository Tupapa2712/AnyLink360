// SPDX-License-Identifier: GPL-3.0-or-later
#include "clock_sync.h"
#include "common/clock_sync_proto.h"
#include "config_store.h"
#include "logger.h"
#include "xbox_hooks.h"

#ifdef _XBOX
#include <xtl.h>
#include <winsockx.h>
#include <string.h>
#include <stdio.h>

#pragma optimize("s", on)

namespace {

typedef LONG NTSTATUS;
typedef struct _CK_KRNL_VERSION { USHORT Major, Minor, Build, Qfe; } CK_KRNL_VERSION;
extern "C" extern CK_KRNL_VERSION* XboxKrnlVersion;
typedef NTSTATUS (__stdcall *NtSetSystemTime_t)(PLARGE_INTEGER SystemTime, PLARGE_INTEGER PreviousTime);

// xam.xex NetDll_* usan XNCALLER_SYSAPP (2) para no interferir con el titulo activo.
static const DWORD kCallerSysApp = 2u;

typedef int    (__stdcall *NetXNetStartup_t)(DWORD xnc, XNetStartupParams* xnsp);
typedef int    (__stdcall *NetXNetCleanup_t)(DWORD xnc);
typedef int    (__stdcall *NetWSAStartupEx_t)(DWORD xnc, WORD ver, LPWSADATA wsa, DWORD xdkVer);
typedef int    (__stdcall *NetWSAStartup_t)(DWORD xnc, WORD ver, LPWSADATA wsa);
typedef int    (__stdcall *NetWSACleanup_t)(DWORD xnc);
typedef SOCKET (__stdcall *NetSocket_t)(DWORD xnc, int af, int type, int proto);
typedef int    (__stdcall *NetCloseSocket_t)(DWORD xnc, SOCKET s);
typedef int    (__stdcall *NetSetSockOpt_t)(DWORD xnc, SOCKET s, int lvl, int opt, const char* val, int len);
typedef int    (__stdcall *NetConnect_t)(DWORD xnc, SOCKET s, const struct sockaddr* addr, int len);
typedef int    (__stdcall *NetRecv_t)(DWORD xnc, SOCKET s, char* buf, int len, int flags);
typedef int    (__stdcall *NetRecvFrom_t)(DWORD xnc, SOCKET s, char* buf, int len, int flags, struct sockaddr* from, int* fromLen);
typedef int    (__stdcall *NetSend_t)(DWORD xnc, SOCKET s, const char* buf, int len, int flags);
typedef int    (__stdcall *NetSendTo_t)(DWORD xnc, SOCKET s, const void* buf, int len, int flags, const struct sockaddr* to, int toLen);
typedef int    (__stdcall *NetDnsLookup_t)(DWORD xnc, LPCSTR host, WSAEVENT ev, XNDNS** out);
typedef int    (__stdcall *NetDnsRelease_t)(DWORD xnc, XNDNS* dns);

struct NetApi {
    NetXNetStartup_t  xnetStartup;
    NetXNetCleanup_t  xnetCleanup;
    NetWSAStartupEx_t wsaStartupEx;
    NetWSAStartup_t   wsaStartup;
    NetWSACleanup_t   wsaCleanup;
    NetSocket_t       sock;
    NetCloseSocket_t  close;
    NetSetSockOpt_t   setsockopt;
    NetConnect_t      connect;
    NetRecv_t         recv;
    NetRecvFrom_t     recvfrom;
    NetSend_t         send;
    NetSendTo_t       sendto;
    NetDnsLookup_t    dnsLookup;
    NetDnsRelease_t   dnsRelease;
};

static volatile LONG g_clockStop = 0;
static volatile LONG g_clockStarted = 0;
static volatile LONG g_clockDone = 0;
static volatile LONG g_validLogged = 0;
static HANDLE g_clockThread = NULL;
static char g_clockSource[16] = "usb-enet";

static unsigned long long QuerySystemUnix() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const unsigned long long raw =
        (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) |
        static_cast<unsigned long long>(ft.dwLowDateTime);
    return ClockSync_FileTimeToUnix(raw);
}

static bool ApplySystemUnix(unsigned long long unixSec, NTSTATUS* outSt) {
    NtSetSystemTime_t pSet = reinterpret_cast<NtSetSystemTime_t>(
        ResolveModuleExport("xboxkrnl.exe", 249u));
    if (!pSet) {
        if (outSt) *outSt = static_cast<NTSTATUS>(0xC0000002L);
        return false;
    }
    LARGE_INTEGER li;
    li.QuadPart = static_cast<LONGLONG>(ClockSync_UnixToFileTime(unixSec));
    const NTSTATUS st = pSet(&li, NULL);
    if (outSt) *outSt = st;
    return st >= 0;
}

static bool LoadNetApi(NetApi& a) {
    memset(&a, 0, sizeof(a));
    a.xnetStartup  = reinterpret_cast<NetXNetStartup_t>(ResolveModuleExport("xam.xex", 51u));
    a.xnetCleanup  = reinterpret_cast<NetXNetCleanup_t>(ResolveModuleExport("xam.xex", 52u));
    a.wsaStartupEx = reinterpret_cast<NetWSAStartupEx_t>(ResolveModuleExport("xam.xex", 36u));
    a.wsaStartup   = reinterpret_cast<NetWSAStartup_t>(ResolveModuleExport("xam.xex", 1u));
    a.wsaCleanup   = reinterpret_cast<NetWSACleanup_t>(ResolveModuleExport("xam.xex", 2u));
    a.sock         = reinterpret_cast<NetSocket_t>(ResolveModuleExport("xam.xex", 3u));
    a.close        = reinterpret_cast<NetCloseSocket_t>(ResolveModuleExport("xam.xex", 4u));
    a.setsockopt   = reinterpret_cast<NetSetSockOpt_t>(ResolveModuleExport("xam.xex", 7u));
    a.connect      = reinterpret_cast<NetConnect_t>(ResolveModuleExport("xam.xex", 12u));
    a.recv         = reinterpret_cast<NetRecv_t>(ResolveModuleExport("xam.xex", 18u));
    a.recvfrom     = reinterpret_cast<NetRecvFrom_t>(ResolveModuleExport("xam.xex", 20u));
    a.send         = reinterpret_cast<NetSend_t>(ResolveModuleExport("xam.xex", 22u));
    a.sendto       = reinterpret_cast<NetSendTo_t>(ResolveModuleExport("xam.xex", 24u));
    a.dnsLookup    = reinterpret_cast<NetDnsLookup_t>(ResolveModuleExport("xam.xex", 67u));
    a.dnsRelease   = reinterpret_cast<NetDnsRelease_t>(ResolveModuleExport("xam.xex", 68u));
    return a.xnetStartup && a.xnetCleanup && (a.wsaStartupEx || a.wsaStartup) &&
           a.wsaCleanup && a.sock && a.close && a.setsockopt && a.connect &&
           a.recv && a.recvfrom && a.send && a.sendto;
}

static bool SleepAbortable(DWORD ms) {
    DWORD waited = 0u;
    while (waited < ms) {
        if (InterlockedCompareExchange(&g_clockStop, 0, 0) != 0) return false;
        const DWORD chunk = (ms - waited > 250u) ? 250u : (ms - waited);
        Sleep(chunk);
        waited += chunk;
    }
    return true;
}

static void ConfigureSocket(const NetApi& a, SOCKET s) {
    BOOL insecure = TRUE;
    DWORD timeoutMs = 2500u;
    a.setsockopt(kCallerSysApp, s, SOL_SOCKET, 0x5801, reinterpret_cast<const char*>(&insecure), sizeof(insecure));
    a.setsockopt(kCallerSysApp, s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
    a.setsockopt(kCallerSysApp, s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
}

static bool ParseIpv4(const char* s, unsigned long* outAddr) {
    unsigned char b[4] = { 0, 0, 0, 0 };
    const char* p = s;
    for (int i = 0; i < 4; ++i) {
        if (*p < '0' || *p > '9') return false;
        unsigned int v = 0u;
        while (*p >= '0' && *p <= '9') {
            v = v * 10u + static_cast<unsigned int>(*p - '0');
            if (v > 255u) return false;
            ++p;
        }
        b[i] = static_cast<unsigned char>(v);
        if (i < 3) {
            if (*p != '.') return false;
            ++p;
        }
    }
    if (*p != '\0') return false;
    *outAddr = (static_cast<unsigned long>(b[0]) << 24) |
               (static_cast<unsigned long>(b[1]) << 16) |
               (static_cast<unsigned long>(b[2]) << 8)  |
               static_cast<unsigned long>(b[3]);
    return true;
}

static bool ResolveIp(const NetApi& a, const char* host, unsigned long* outAddr) {
    if (ParseIpv4(host, outAddr)) return true;
    if (!a.dnsLookup || !a.dnsRelease) return false;
    XNDNS* dns = NULL;
    if (a.dnsLookup(kCallerSysApp, host, NULL, &dns) != 0 || !dns) return false;
    for (int i = 0; i < 40 && dns->iStatus == WSAEINPROGRESS; ++i) {
        if (InterlockedCompareExchange(&g_clockStop, 0, 0) != 0) break;
        Sleep(100);
    }
    const bool ok = (dns->iStatus == 0 && dns->cina > 0);
    if (ok) *outAddr = dns->aina[0].s_addr;
    a.dnsRelease(kCallerSysApp, dns);
    return ok;
}

static bool TryNtp(const NetApi& a, const char* host, unsigned long long* outUnix) {
    unsigned long ip = 0ul;
    if (!ResolveIp(a, host, &ip)) return false;
    SOCKET s = a.sock(kCallerSysApp, AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    ConfigureSocket(a, s);

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(123);
    sa.sin_addr.s_addr = ip;

    unsigned char req[48], rep[48];
    ClockSync_BuildNtpRequest(req);
    bool ok = false;
    if (a.sendto(kCallerSysApp, s, req, sizeof(req), 0, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa)) == sizeof(req)) {
        sockaddr_in from;
        int fromLen = sizeof(from);
        const int n = a.recvfrom(kCallerSysApp, s, reinterpret_cast<char*>(rep), sizeof(rep), 0,
                                 reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (n >= 48) ok = ClockSync_ParseNtpReply(rep, static_cast<size_t>(n), outUnix);
    }
    a.close(kCallerSysApp, s);
    return ok;
}

static bool TryHttpDate(const NetApi& a, const char* host, unsigned long long* outUnix) {
    unsigned long ip = 0ul;
    if (!ResolveIp(a, host, &ip)) return false;
    SOCKET s = a.sock(kCallerSysApp, AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    ConfigureSocket(a, s);

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(80);
    sa.sin_addr.s_addr = ip;

    bool ok = false;
    if (a.connect(kCallerSysApp, s, reinterpret_cast<const sockaddr*>(&sa), sizeof(sa)) == 0) {
        char req[128];
        const int reqLen = _snprintf(req, sizeof(req) - 1u,
            "HEAD / HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n\r\n", host);
        if (reqLen > 0 && a.send(kCallerSysApp, s, req, reqLen, 0) == reqLen) {
            char buf[512];
            int total = 0;
            while (total < static_cast<int>(sizeof(buf)) - 1) {
                const int n = a.recv(kCallerSysApp, s, buf + total,
                                     static_cast<int>(sizeof(buf)) - 1 - total, 0);
                if (n <= 0) break;
                total += n;
                buf[total] = '\0';
                if (strstr(buf, "\r\n\r\n") != NULL) break;
            }
            if (total > 0) ok = ClockSync_ParseHttpDateHeader(buf, static_cast<size_t>(total), outUnix);
        }
    }
    a.close(kCallerSysApp, s);
    return ok;
}

static DWORD WINAPI ClockSyncWorkerProc(LPVOID) {
    __try {
        static const char* const kNtpHosts[] = {
            "162.159.200.1",
            "216.239.35.0",
            "time.cloudflare.com",
            "pool.ntp.org"
        };
        static const char* const kHttpHosts[] = {
            "cloudflare.com",
            "github.com"
        };

        // El DHCP de un Wi-Fi o de un router recien encendido puede tardar: se insiste unos minutos.
        static const DWORD kWaitMs[] = { 3000u, 10000u, 10000u, 20000u, 30000u, 60000u, 60000u, 60000u };
        for (unsigned attempt = 0; attempt < sizeof(kWaitMs) / sizeof(kWaitMs[0]); ++attempt) {
            if (!SleepAbortable(kWaitMs[attempt])) break;
            if (Config_GetCloudGamingMode()) break;

            const unsigned long long cur = QuerySystemUnix();
            if (ClockSync_IsUnixPlausible(cur)) {
                char nowBuf[32];
                ClockSync_FormatUtc(cur, nowBuf, sizeof(nowBuf));
                LogInfo("[CLOCK] Reloj ya sincronizado externamente (%s).", nowBuf);
                InterlockedExchange(&g_clockDone, 1);
                break;
            }

            NetApi api;
            if (!LoadNetApi(api)) {
                LogError("[CLOCK] Exports NetDll no disponibles en xam.xex.");
                break;
            }

            XNetStartupParams xnsp;
            memset(&xnsp, 0, sizeof(xnsp));
            xnsp.cfgSizeOfStruct = sizeof(xnsp);
            xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
            const int xres = api.xnetStartup(kCallerSysApp, &xnsp);
            WSADATA wsa;
            memset(&wsa, 0, sizeof(wsa));
            DWORD krnlVer = 0x20449700u; // 2.0.17559.0 fallback
            if (XboxKrnlVersion) {
                krnlVer = ((static_cast<DWORD>(XboxKrnlVersion->Major) & 0xFu) << 28) |
                          ((static_cast<DWORD>(XboxKrnlVersion->Minor) & 0xFu) << 24) |
                          ((static_cast<DWORD>(XboxKrnlVersion->Build) & 0xFFFFu) << 8) |
                          (static_cast<DWORD>(XboxKrnlVersion->Qfe) & 0xFFu);
            }
            const int wres = api.wsaStartupEx
                ? api.wsaStartupEx(kCallerSysApp, MAKEWORD(2, 2), &wsa, krnlVer)
                : api.wsaStartup(kCallerSysApp, MAKEWORD(2, 2), &wsa);

            unsigned long long syncedUnix = 0ULL;
            const char* usedHost = NULL;
            const char* method = "NTP";

            if (wres == 0) {
                for (unsigned i = 0; i < sizeof(kNtpHosts) / sizeof(kNtpHosts[0]); ++i) {
                    if (InterlockedCompareExchange(&g_clockStop, 0, 0) != 0) break;
                    if (TryNtp(api, kNtpHosts[i], &syncedUnix)) {
                        usedHost = kNtpHosts[i];
                        break;
                    }
                }
                if (!usedHost) {
                    method = "HTTP";
                    for (unsigned i = 0; i < sizeof(kHttpHosts) / sizeof(kHttpHosts[0]); ++i) {
                        if (InterlockedCompareExchange(&g_clockStop, 0, 0) != 0) break;
                        if (TryHttpDate(api, kHttpHosts[i], &syncedUnix)) {
                            usedHost = kHttpHosts[i];
                            break;
                        }
                    }
                }
                api.wsaCleanup(kCallerSysApp);
            }
            if (xres == 0) api.xnetCleanup(kCallerSysApp);

            if (usedHost) {
                char oldBuf[32], newBuf[32];
                ClockSync_FormatUtc(cur, oldBuf, sizeof(oldBuf));
                ClockSync_FormatUtc(syncedUnix, newBuf, sizeof(newBuf));
                NTSTATUS st = 0;
                ApplySystemUnix(syncedUnix, &st);
                LogInfo("[CLOCK] Sincronizado via %s (%s): %s -> %s (st=0x%08X).",
                        method, usedHost, oldBuf, newBuf, static_cast<unsigned>(st));
                InterlockedExchange(&g_clockDone, 1);
                break;
            }
            LogInfo("[CLOCK] Intento %u sin respuesta (XNet=%d WSA=%d).", attempt + 1u, xres, wres);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("[CLOCK] Excepcion en sincronizacion: 0x%08X",
                 static_cast<unsigned>(GetExceptionCode()));
    }
    InterlockedExchange(&g_clockStarted, 0);
    return 0u;
}

} // namespace

void ClockSync_LogBootClock() {
    const unsigned long long now = QuerySystemUnix();
    char buf[32];
    ClockSync_FormatUtc(now, buf, sizeof(buf));
    LogInfo("[CLOCK] Fecha inicial: %s (valida=%d).", buf, ClockSync_IsUnixPlausible(now) ? 1 : 0);
}

void ClockSync_NotifyLinkUp(const char* sourceTag) {
    if (InterlockedCompareExchange(&g_clockDone, 0, 0) != 0) return;
    if (Config_GetCloudGamingMode()) return;

    const unsigned long long now = QuerySystemUnix();
    if (ClockSync_IsUnixPlausible(now)) {
        if (InterlockedExchange(&g_validLogged, 1) == 0) {
            char buf[32];
            ClockSync_FormatUtc(now, buf, sizeof(buf));
            LogInfo("[CLOCK] Reloj valido (%s); sincronizacion omitida.", buf);
        }
        InterlockedExchange(&g_clockDone, 1);
        return;
    }

    if (InterlockedCompareExchange(&g_clockStarted, 1, 0) != 0) return;
    InterlockedExchange(&g_clockStop, 0);
    _snprintf(g_clockSource, sizeof(g_clockSource) - 1u, "%s", sourceTag ? sourceTag : "enet");
    g_clockSource[sizeof(g_clockSource) - 1u] = '\0';

    if (g_clockThread) {
        CloseHandle(g_clockThread);
        g_clockThread = NULL;
    }
    HANDLE h = CreateThread(NULL, 32 * 1024, ClockSyncWorkerProc, NULL, 0, NULL);
    if (!h) {
        InterlockedExchange(&g_clockStarted, 0);
        return;
    }
    SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL);
    g_clockThread = h;
    LogInfo("[CLOCK] Fecha invalida detectada al enlazar %s; iniciando sincronizacion.", g_clockSource);
}

void ClockSync_Shutdown() {
    InterlockedExchange(&g_clockStop, 1);
    if (g_clockThread) {
        WaitForSingleObject(g_clockThread, 1500u);
        CloseHandle(g_clockThread);
        g_clockThread = NULL;
    }
}

#else
void ClockSync_LogBootClock() {}
void ClockSync_NotifyLinkUp(const char*) {}
void ClockSync_Shutdown() {}
#endif
