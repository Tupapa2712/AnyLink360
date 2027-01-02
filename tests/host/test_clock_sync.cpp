// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/common/clock_sync_proto.h"
#include <stdio.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

static void Check(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        ++g_fails;
        printf("FAIL: %s\n", msg);
    }
}

static void WriteBe32(unsigned char* p, unsigned long v) {
    p[0] = static_cast<unsigned char>((v >> 24) & 0xFFu);
    p[1] = static_cast<unsigned char>((v >> 16) & 0xFFu);
    p[2] = static_cast<unsigned char>((v >> 8) & 0xFFu);
    p[3] = static_cast<unsigned char>(v & 0xFFu);
}

int main() {
    // 1. Round-trip FILETIME <-> Unix
    const unsigned long long samples[] = {
        1132617600ULL, // 2005-11-22 00:00:00 UTC
        1798502400ULL, // 2026-12-29 00:00:00 UTC
        1798761600ULL, // 2027-01-01 00:00:00 UTC
        2085978496ULL, // 2036-02-07 06:28:16 UTC (NTP rollover)
        2208988800ULL  // 2040-01-01 00:00:00 UTC
    };
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
        const unsigned long long ft = ClockSync_UnixToFileTime(samples[i]);
        Check(ClockSync_FileTimeToUnix(ft) == samples[i], "FileTime round-trip");
    }
    Check(ClockSync_FileTimeToUnix(0ULL) == 0ULL, "Pre-1970 FILETIME clamped to 0");
    Check(ClockSync_FileTimeToUnix(10000000ULL) == 0ULL, "1601+1s FILETIME clamped to 0");

    // 2. Plausibility bounds
    Check(!ClockSync_IsUnixPlausible(1132617600ULL), "2005-11-22 rejected");
    Check(!ClockSync_IsUnixPlausible(1767225599ULL), "2025-12-31 23:59:59 rejected");
    Check(ClockSync_IsUnixPlausible(1767225600ULL), "2026-01-01 00:00:00 accepted");
    Check(ClockSync_IsUnixPlausible(1798761600ULL), "2027-01-01 00:00:00 accepted");
    Check(!ClockSync_IsUnixPlausible(4102444800ULL), "2100-01-01 00:00:00 rejected");

    // 3. BearSSL reference date: 2027-01-01 00:00:00 UTC
    unsigned int bDays = 0u, bSecs = 0u;
    ClockSync_UnixToBearSSL(1798761600ULL, &bDays, &bSecs);
    Check(bDays == 740347u && bSecs == 0u, "BearSSL days/seconds for 2027-01-01");

    // 4. Calendar formatting & round-trip
    char fmt[32];
    ClockSync_FormatUtc(1798761600ULL, fmt, sizeof(fmt));
    Check(strcmp(fmt, "2027-01-01 00:00 UTC") == 0, "FormatUtc 2027-01-01 00:00 UTC");
    ClockSync_FormatUtc(1132617600ULL, fmt, sizeof(fmt));
    Check(strcmp(fmt, "2005-11-22 00:00 UTC") == 0, "FormatUtc 2005-11-22 00:00 UTC");
    ClockSync_FormatUtc(0ULL, fmt, sizeof(fmt));
    Check(strcmp(fmt, "1970-01-01 00:00 UTC") == 0, "FormatUtc 0 safe");

    unsigned long long parsed = 0ULL;
    Check(ClockSync_YmdHmsToUnix(2027, 1, 1, 23, 19, 19, &parsed) && parsed == 1798845559ULL,
          "YmdHmsToUnix 2027-01-01 23:19:19");
    Check(ClockSync_YmdHmsToUnix(2028, 2, 29, 12, 0, 0, &parsed), "Leap year 2028-02-29 accepted");
    Check(!ClockSync_YmdHmsToUnix(2027, 2, 29, 12, 0, 0, &parsed), "Non-leap 2027-02-29 rejected");

    // 5. NTP request & reply parsing
    unsigned char req[48];
    ClockSync_BuildNtpRequest(req);
    Check(req[0] == 0x23u && req[1] == 0u && req[47] == 0u, "BuildNtpRequest format");

    unsigned char rep[48];
    memset(rep, 0, sizeof(rep));
    rep[0] = 0x24u; // LI=0, VN=4, Mode=4 (server)
    rep[1] = 2u;    // stratum 2
    WriteBe32(rep + 40, static_cast<unsigned long>(1798761600ULL + CLOCK_NTP_EPOCH_DIFF));
    Check(ClockSync_ParseNtpReply(rep, sizeof(rep), &parsed) && parsed == 1798761600ULL,
          "Valid NTP v4 reply 2027-01-01");

    // Truncated packet
    Check(!ClockSync_ParseNtpReply(rep, 47u, &parsed), "Truncated NTP reply rejected");

    // Kiss-o'-Death stratum 0
    rep[1] = 0u;
    Check(!ClockSync_ParseNtpReply(rep, sizeof(rep), &parsed), "NTP KoD stratum 0 rejected");
    rep[1] = 2u;

    // LI=3 unsynchronized
    rep[0] = 0xE4u;
    Check(!ClockSync_ParseNtpReply(rep, sizeof(rep), &parsed), "NTP LI=3 rejected");

    // Wrong mode (client=3)
    rep[0] = 0x23u;
    Check(!ClockSync_ParseNtpReply(rep, sizeof(rep), &parsed), "NTP wrong mode rejected");

    // 2005 timestamp rejected
    rep[0] = 0x24u;
    WriteBe32(rep + 40, static_cast<unsigned long>(1132617600ULL + CLOCK_NTP_EPOCH_DIFF));
    Check(!ClockSync_ParseNtpReply(rep, sizeof(rep), &parsed), "NTP 2005 timestamp rejected");

    // Post-2036 era-1 rollover (2040-01-01 00:00:00 UTC)
    const unsigned long long y2040 = 2208988800ULL;
    const unsigned long ntpEra1 = static_cast<unsigned long>((y2040 + CLOCK_NTP_EPOCH_DIFF) & 0xFFFFFFFFULL);
    WriteBe32(rep + 40, ntpEra1);
    Check(ClockSync_ParseNtpReply(rep, sizeof(rep), &parsed) && parsed == y2040,
          "NTP era-1 post-2036 rollover accepted");

    // 6. HTTP Date header parsing
    const char* httpOk =
        "HTTP/1.1 200 OK\r\n"
        "Server: GitHub.com\r\n"
        "Date: Fri, 01 Jan 2027 23:19:19 GMT\r\n"
        "Content-Length: 0\r\n\r\n";
    Check(ClockSync_ParseHttpDateHeader(httpOk, strlen(httpOk), &parsed) && parsed == 1798845559ULL,
          "HTTP Date GitHub header");

    const char* httpLower = "HTTP/1.1 200 OK\r\ndate: 01 Jan 2027 23:19:19 GMT\r\n\r\n";
    Check(ClockSync_ParseHttpDateHeader(httpLower, strlen(httpLower), &parsed) && parsed == 1798845559ULL,
          "HTTP lowercase date without weekday");

    const char* httpMissing = "HTTP/1.1 200 OK\r\nServer: test\r\n\r\nDate: Fri, 01 Jan 2027 23:19:19 GMT\r\n";
    Check(!ClockSync_ParseHttpDateHeader(httpMissing, strlen(httpMissing), &parsed),
          "HTTP Date in body ignored");

    const char* httpBadMonth = "HTTP/1.1 200 OK\r\nDate: Fri, 01 Foo 2027 23:19:19 GMT\r\n\r\n";
    Check(!ClockSync_ParseHttpDateHeader(httpBadMonth, strlen(httpBadMonth), &parsed),
          "HTTP Date invalid month rejected");

    const char* http2005 = "HTTP/1.1 200 OK\r\nDate: Tue, 22 Nov 2005 00:00:00 GMT\r\n\r\n";
    Check(!ClockSync_ParseHttpDateHeader(http2005, strlen(http2005), &parsed),
          "HTTP Date year 2005 rejected");

    printf("test_clock_sync: %d checks, %d failed\n", g_checks, g_fails);
    return g_fails == 0 ? 0 : 1;
}
