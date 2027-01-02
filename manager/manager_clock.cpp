// SPDX-License-Identifier: GPL-3.0-or-later
#include "manager_clock.h"
#include "../src/common/clock_sync_proto.h"
#include "XboxTcp.h"

#include <xtl.h>
#include <winsockx.h>
#include <xbox.h>
#include <stdio.h>
#include <string.h>

void ManagerLog(const char* fmt, ...);

namespace {

typedef LONG NTSTATUS_CLK;
typedef NTSTATUS_CLK (__stdcall *NtSetSystemTime_t)(PLARGE_INTEGER SystemTime, PLARGE_INTEGER PreviousTime);

extern "C" {
    NTSTATUS_CLK __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    NTSTATUS_CLK __stdcall XexGetProcedureAddress(HANDLE hand, DWORD dwOrdinal, PVOID* pvAddress);
}

static CRITICAL_SECTION g_lock;
static volatile LONG g_lockReady = 0;
static bool g_netInit = false;
static unsigned long long g_syncedUnix = 0ULL;
static DWORD g_syncedTickMs = 0u;
static char g_lastFormatted[32] = "";

static HANDLE g_thread = NULL;
static volatile LONG g_cancel = 0;
static volatile LONG g_state = MCLK_IDLE;

static bool IsCancelled(void* = NULL) {
    return InterlockedCompareExchange(&g_cancel, 0, 0) != 0;
}

static void EnsureLock() {
    if (InterlockedCompareExchange(&g_lockReady, 1, 0) == 0) {
        InitializeCriticalSection(&g_lock);
        InterlockedExchange(&g_lockReady, 2);
        return;
    }
    while (InterlockedCompareExchange(&g_lockReady, 0, 0) != 2) Sleep(1);
}

static bool EnsureNet() {
    if (g_netInit) return true;
    XNetStartupParams xnsp;
    memset(&xnsp, 0, sizeof(xnsp));
    xnsp.cfgSizeOfStruct = sizeof(xnsp);
    xnsp.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
    XNetStartup(&xnsp);
    WSADATA wsa;
    memset(&wsa, 0, sizeof(wsa));
    g_netInit = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    return g_netInit;
}

static bool ResolveHostAddr(const char* host, unsigned long* outAddr,
                            AnyLinkHttpsCancelFn cancel, void* cancelUser) {
    const unsigned long direct = inet_addr(host);
    if (direct != INADDR_NONE) {
        *outAddr = direct;
        return true;
    }
    XNDNS* dns = NULL;
    if (XNetDnsLookup(host, NULL, &dns) != 0 || !dns) return false;
    const DWORD t0 = GetTickCount();
    while (dns->iStatus == WSAEINPROGRESS && GetTickCount() - t0 < 4000u) {
        if (cancel && cancel(cancelUser)) break;
        Sleep(50);
    }
    const bool ok = (dns->iStatus == 0 && dns->cina > 0);
    if (ok) *outAddr = dns->aina[0].s_addr;
    XNetDnsRelease(dns);
    return ok;
}

static bool ApplySystemUnix(unsigned long long unixSec, NTSTATUS_CLK* outSt) {
    HANDLE hKrnl = NULL;
    PVOID proc = NULL;
    if (XexGetModuleHandle("xboxkrnl.exe", &hKrnl) < 0 || !hKrnl) {
        if (outSt) *outSt = static_cast<NTSTATUS_CLK>(0xC0000135L);
        return false;
    }
    if (XexGetProcedureAddress(hKrnl, 249u, &proc) < 0 || !proc) {
        if (outSt) *outSt = static_cast<NTSTATUS_CLK>(0xC0000002L);
        return false;
    }
    NtSetSystemTime_t pSet = reinterpret_cast<NtSetSystemTime_t>(proc);
    LARGE_INTEGER li;
    li.QuadPart = static_cast<LONGLONG>(ClockSync_UnixToFileTime(unixSec));
    const NTSTATUS_CLK st = pSet(&li, NULL);
    if (outSt) *outSt = st;
    return st >= 0;
}

static bool TryNtp(const char* host, unsigned long long* outUnix,
                   AnyLinkHttpsCancelFn cancel, void* cancelUser) {
    unsigned long ip = 0ul;
    if (!ResolveHostAddr(host, &ip, cancel, cancelUser)) return false;

    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return false;
    BOOL insecure = TRUE;
    setsockopt(s, SOL_SOCKET, 0x5801, reinterpret_cast<const char*>(&insecure), sizeof(insecure));
    u_long nb = 1ul;
    ioctlsocket(s, FIONBIO, &nb);

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(123);
    sa.sin_addr.s_addr = ip;

    unsigned char req[48], rep[48];
    ClockSync_BuildNtpRequest(req);
    bool ok = false;
    if (sendto(s, reinterpret_cast<const char*>(req), sizeof(req), 0,
               reinterpret_cast<const sockaddr*>(&sa), sizeof(sa)) == sizeof(req)) {
        const DWORD t0 = GetTickCount();
        while (GetTickCount() - t0 < 2000u) {
            if (cancel && cancel(cancelUser)) break;
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(s, &rfds);
            timeval tv;
            tv.tv_sec = 0;
            tv.tv_usec = 100000;
            const int sr = select(0, &rfds, NULL, NULL, &tv);
            if (sr > 0) {
                sockaddr_in from;
                int fromLen = sizeof(from);
                const int n = recvfrom(s, reinterpret_cast<char*>(rep), sizeof(rep), 0,
                                       reinterpret_cast<sockaddr*>(&from), &fromLen);
                if (n >= 48) {
                    ok = ClockSync_ParseNtpReply(rep, static_cast<size_t>(n), outUnix);
                    break;
                }
            } else if (sr < 0) {
                break;
            }
        }
    }
    closesocket(s);
    return ok;
}

static bool TryHttpDate(const char* host, unsigned long long* outUnix,
                        AnyLinkHttpsCancelFn cancel, void* cancelUser) {
    unsigned long ip = 0ul;
    if (!ResolveHostAddr(host, &ip, cancel, cancelUser)) return false;

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    BOOL insecure = TRUE;
    setsockopt(s, SOL_SOCKET, 0x5801, reinterpret_cast<const char*>(&insecure), sizeof(insecure));

    sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons(80);
    sa.sin_addr.s_addr = ip;

    bool ok = false;
    if (XboxTcpConnect(s, sa, 3000u, cancel, cancelUser) == 0) {
        char req[128];
        const int reqLen = _snprintf(req, sizeof(req) - 1u,
            MANAGER_CLOCK_HTTP_HEAD_FMT, host);
        if (reqLen > 0 && send(s, req, reqLen, 0) == reqLen) {
            char buf[768];
            int total = 0;
            const DWORD t0 = GetTickCount();
            while (total < static_cast<int>(sizeof(buf)) - 1 &&
                   XboxTcpWait(s, false, t0, 3000u, cancel, cancelUser) == 0) {
                const int n = recv(s, buf + total, static_cast<int>(sizeof(buf)) - 1 - total, 0);
                if (n <= 0) break;
                total += n;
                buf[total] = '\0';
                if (strstr(buf, "\r\n\r\n") != NULL) break;
            }
            if (total > 0) ok = ClockSync_ParseHttpDateHeader(buf, static_cast<size_t>(total), outUnix);
        }
    }
    closesocket(s);
    return ok;
}

static DWORD WINAPI SyncWorkerProc(LPVOID) {
    __try {
        char src[64];
        src[0] = '\0';
        const bool ok = ManagerClock_SyncNow(true, src, sizeof(src), IsCancelled, NULL);
        InterlockedExchange(&g_state, IsCancelled() ? MCLK_IDLE : (ok ? MCLK_OK : MCLK_FAIL));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ManagerLog("[CLOCK] Excepcion en worker: 0x%08X", static_cast<unsigned>(GetExceptionCode()));
        InterlockedExchange(&g_state, MCLK_FAIL);
    }
    return 0u;
}

} // namespace

void ManagerClock_Init() {
    EnsureLock();
}

void ManagerClock_Shutdown() {
    InterlockedExchange(&g_cancel, 1);
    if (g_thread) {
        WaitForSingleObject(g_thread, 8000u);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
}

unsigned long long ManagerClock_GetSystemUnix() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    const unsigned long long raw =
        (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) |
        static_cast<unsigned long long>(ft.dwLowDateTime);
    return ClockSync_FileTimeToUnix(raw);
}

bool ManagerClock_IsSystemClockValid() {
    return ClockSync_IsUnixPlausible(ManagerClock_GetSystemUnix());
}

void ManagerClock_LogInitialState() {
    const unsigned long long now = ManagerClock_GetSystemUnix();
    char buf[32];
    ClockSync_FormatUtc(now, buf, sizeof(buf));
    ManagerLog("[CLOCK] Fecha inicial del sistema: %s (valida=%d)",
               buf, ClockSync_IsUnixPlausible(now) ? 1 : 0);
}

bool ManagerClock_GetEffectiveBearSSLTime(unsigned int* outDays, unsigned int* outSeconds) {
    if (ManagerClock_IsSystemClockValid()) return false;
    EnsureLock();
    EnterCriticalSection(&g_lock);
    const unsigned long long baseUnix = g_syncedUnix;
    const DWORD baseTick = g_syncedTickMs;
    LeaveCriticalSection(&g_lock);
    if (baseUnix == 0ULL) return false;
    const unsigned long long elapsedSec = static_cast<unsigned long long>(GetTickCount() - baseTick) / 1000ULL;
    const unsigned long long effUnix = baseUnix + elapsedSec;
    if (!ClockSync_IsUnixPlausible(effUnix)) return false;
    ClockSync_UnixToBearSSL(effUnix, outDays, outSeconds);
    return true;
}

bool ManagerClock_SyncNow(bool force, char* sourceOut, size_t sourceCap,
                          AnyLinkHttpsCancelFn cancel, void* cancelUser) {
    EnsureLock();
    if (!force && ManagerClock_IsSystemClockValid()) return true;
    if (!force) {
        unsigned int d = 0u, s = 0u;
        if (ManagerClock_GetEffectiveBearSSLTime(&d, &s)) return true;
    }
    if (!EnsureNet()) return false;

    static const char* const kNtpHosts[] = {
        "162.159.200.1",
        "time.cloudflare.com",
        "216.239.35.0",
        "time.google.com",
        "pool.ntp.org"
    };
    static const char* const kHttpHosts[] = {
        "github.com",
        "cloudflare.com"
    };

    unsigned long long syncedUnix = 0ULL;
    const char* method = "ntp";
    const char* usedHost = NULL;

    for (unsigned i = 0; i < sizeof(kNtpHosts) / sizeof(kNtpHosts[0]); ++i) {
        if (cancel && cancel(cancelUser)) return false;
        if (TryNtp(kNtpHosts[i], &syncedUnix, cancel, cancelUser)) {
            usedHost = kNtpHosts[i];
            break;
        }
    }
    if (!usedHost) {
        method = "http";
        for (unsigned i = 0; i < sizeof(kHttpHosts) / sizeof(kHttpHosts[0]); ++i) {
            if (cancel && cancel(cancelUser)) return false;
            if (TryHttpDate(kHttpHosts[i], &syncedUnix, cancel, cancelUser)) {
                usedHost = kHttpHosts[i];
                break;
            }
        }
    }
    if (!usedHost) {
        ManagerLog("[CLOCK] No se pudo obtener la hora UTC (NTP ni HTTP).");
        return false;
    }

    char fmt[32];
    ClockSync_FormatUtc(syncedUnix, fmt, sizeof(fmt));
    EnterCriticalSection(&g_lock);
    g_syncedUnix = syncedUnix;
    g_syncedTickMs = GetTickCount();
    _snprintf(g_lastFormatted, sizeof(g_lastFormatted) - 1u, "%s", fmt);
    g_lastFormatted[sizeof(g_lastFormatted) - 1u] = '\0';
    LeaveCriticalSection(&g_lock);

    NTSTATUS_CLK st = 0;
    ApplySystemUnix(syncedUnix, &st);
    ManagerLog("[CLOCK] Sincronizado via %s (%s): %s (NtSetSystemTime=0x%08X)",
               method, usedHost, fmt, static_cast<unsigned>(st));

    if (sourceOut && sourceCap > 0u) {
        _snprintf(sourceOut, sourceCap - 1u, "%s:%s", method, usedHost);
        sourceOut[sourceCap - 1u] = '\0';
    }
    return true;
}

bool ManagerClock_StartAsyncSync() {
    EnsureLock();
    if (g_thread) {
        if (WaitForSingleObject(g_thread, 0u) != WAIT_OBJECT_0) return false;
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    InterlockedExchange(&g_cancel, 0);
    InterlockedExchange(&g_state, MCLK_BUSY);
    g_thread = CreateThread(NULL, 64 * 1024, SyncWorkerProc, NULL, 0, NULL);
    if (!g_thread) {
        InterlockedExchange(&g_state, MCLK_FAIL);
        return false;
    }
    return true;
}

bool ManagerClock_IsBusy() {
    return InterlockedCompareExchange(&g_state, 0, 0) == MCLK_BUSY;
}

ManagerClockSyncState ManagerClock_PollResult(char* formattedDateOut, size_t cap) {
    const LONG st = InterlockedCompareExchange(&g_state, 0, 0);
    if (st == MCLK_OK || st == MCLK_FAIL) {
        if (formattedDateOut && cap > 0u) {
            EnsureLock();
            EnterCriticalSection(&g_lock);
            _snprintf(formattedDateOut, cap - 1u, "%s", g_lastFormatted);
            formattedDateOut[cap - 1u] = '\0';
            LeaveCriticalSection(&g_lock);
        }
        InterlockedCompareExchange(&g_state, MCLK_IDLE, st);
        return static_cast<ManagerClockSyncState>(st);
    }
    return static_cast<ManagerClockSyncState>(st);
}
