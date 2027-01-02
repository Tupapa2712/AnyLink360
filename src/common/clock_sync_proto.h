// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Utilidades puras de fecha/hora, SNTP (UDP 123) y cabecera HTTP Date:
// Sin <string>/<vector>, compatible con MSVC 2010 (XDK PPC) y MSVC 2022 (host).
#include <stddef.h>
#include <stdio.h>

static const unsigned long long CLOCK_MIN_VALID_UNIX       = 1767225600ULL; // 2026-01-01 00:00:00 UTC
static const unsigned long long CLOCK_MAX_VALID_UNIX       = 4102444800ULL; // 2100-01-01 00:00:00 UTC
static const unsigned long long CLOCK_FILETIME_EPOCH_DIFF  = 11644473600ULL; // 1601-01-01..1970-01-01
static const unsigned long long CLOCK_NTP_EPOCH_DIFF       = 2208988800ULL;  // 1900-01-01..1970-01-01
static const unsigned int       CLOCK_BEARSSL_UNIX_DAYS_OFFSET = 719528U;    // 0000-01-01..1970-01-01

static inline bool ClockSync_IsUnixPlausible(unsigned long long unixSec) {
    return unixSec >= CLOCK_MIN_VALID_UNIX && unixSec < CLOCK_MAX_VALID_UNIX;
}

static inline unsigned long long ClockSync_FileTimeToUnix(unsigned long long ft100ns) {
    const unsigned long long sec = ft100ns / 10000000ULL;
    return (sec >= CLOCK_FILETIME_EPOCH_DIFF) ? (sec - CLOCK_FILETIME_EPOCH_DIFF) : 0ULL;
}

static inline unsigned long long ClockSync_UnixToFileTime(unsigned long long unixSec) {
    return (unixSec + CLOCK_FILETIME_EPOCH_DIFF) * 10000000ULL;
}

static inline void ClockSync_UnixToBearSSL(unsigned long long unixSec,
                                           unsigned int* outDays,
                                           unsigned int* outSeconds) {
    if (outDays) {
        *outDays = static_cast<unsigned int>(unixSec / 86400ULL) + CLOCK_BEARSSL_UNIX_DAYS_OFFSET;
    }
    if (outSeconds) {
        *outSeconds = static_cast<unsigned int>(unixSec % 86400ULL);
    }
}

static inline bool ClockSync_IsLeapYear(int y) {
    return ((y % 4) == 0 && (y % 100) != 0) || ((y % 400) == 0);
}

static inline int ClockSync_DaysInMonth(int y, int m) {
    static const unsigned char kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) return 0;
    if (m == 2 && ClockSync_IsLeapYear(y)) return 29;
    return static_cast<int>(kDays[m - 1]);
}

// Conversion civil-from-days / days-from-civil (Howard Hinnant, dominio publico).
static inline void ClockSync_UnixToYmdHms(unsigned long long unixSec,
                                          int* outY, int* outM, int* outD,
                                          int* outH, int* outMin, int* outS) {
    const long long days = static_cast<long long>(unixSec / 86400ULL);
    const unsigned int sod = static_cast<unsigned int>(unixSec % 86400ULL);
    const long long z = days + 719468LL;
    const long long era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    const unsigned long long doe = static_cast<unsigned long long>(z - era * 146097LL);
    const unsigned long long yoe = (doe - doe / 1460ULL + doe / 36524ULL - doe / 146096ULL) / 365ULL;
    long long y = static_cast<long long>(yoe) + era * 400LL;
    const unsigned long long doy = doe - (365ULL * yoe + yoe / 4ULL - yoe / 100ULL);
    const unsigned long long mp = (5ULL * doy + 2ULL) / 153ULL;
    const int d = static_cast<int>(doy - (153ULL * mp + 2ULL) / 5ULL + 1ULL);
    const int m = static_cast<int>(mp < 10ULL ? mp + 3ULL : mp - 9ULL);
    if (m <= 2) y += 1LL;
    if (outY) *outY = static_cast<int>(y);
    if (outM) *outM = m;
    if (outD) *outD = d;
    if (outH) *outH = static_cast<int>(sod / 3600U);
    if (outMin) *outMin = static_cast<int>((sod % 3600U) / 60U);
    if (outS) *outS = static_cast<int>(sod % 60U);
}

static inline bool ClockSync_YmdHmsToUnix(int y, int m, int d,
                                          int H, int M, int S,
                                          unsigned long long* outUnix) {
    if (!outUnix) return false;
    if (y < 1970 || y > 2099) return false;
    if (m < 1 || m > 12) return false;
    const int dim = ClockSync_DaysInMonth(y, m);
    if (d < 1 || d > dim) return false;
    if (H < 0 || H > 23 || M < 0 || M > 59 || S < 0 || S > 60) return false;

    const int adjY = (m <= 2) ? (y - 1) : y;
    const long long era = static_cast<long long>(adjY) / 400LL;
    const unsigned long long yoe = static_cast<unsigned long long>(static_cast<long long>(adjY) - era * 400LL);
    const unsigned long long doy =
        (153ULL * static_cast<unsigned long long>(m > 2 ? m - 3 : m + 9) + 2ULL) / 5ULL +
        static_cast<unsigned long long>(d - 1);
    const unsigned long long doe = yoe * 365ULL + yoe / 4ULL - yoe / 100ULL + doy;
    const long long days = era * 146097LL + static_cast<long long>(doe) - 719468LL;
    if (days < 0) return false;
    *outUnix = static_cast<unsigned long long>(days) * 86400ULL +
               static_cast<unsigned long long>(H) * 3600ULL +
               static_cast<unsigned long long>(M) * 60ULL +
               static_cast<unsigned long long>(S);
    return true;
}

static inline void ClockSync_FormatUtc(unsigned long long unixSec, char* out, size_t cap) {
    if (!out || cap == 0u) return;
    int y = 0, m = 0, d = 0, H = 0, M = 0, S = 0;
    ClockSync_UnixToYmdHms(unixSec, &y, &m, &d, &H, &M, &S);
#if defined(_MSC_VER)
    _snprintf(out, cap - 1u, "%04d-%02d-%02d %02d:%02d UTC", y, m, d, H, M);
#else
    snprintf(out, cap, "%04d-%02d-%02d %02d:%02d UTC", y, m, d, H, M);
#endif
    out[cap - 1u] = '\0';
}

static inline void ClockSync_BuildNtpRequest(unsigned char out48[48]) {
    if (!out48) return;
    for (size_t i = 0; i < 48u; ++i) out48[i] = 0u;
    out48[0] = 0x23u; // LI=0, VN=4, Mode=3 (client)
}

static inline bool ClockSync_ParseNtpReply(const unsigned char* pkt,
                                           size_t len,
                                           unsigned long long* outUnix) {
    if (!pkt || !outUnix || len < 48u) return false;
    const unsigned int li = (pkt[0] >> 6) & 0x03u;
    const unsigned int mode = pkt[0] & 0x07u;
    const unsigned int stratum = pkt[1];
    if (li == 3u) return false;                        // unsynchronized
    if (mode != 4u && mode != 5u) return false;        // server or broadcast
    if (stratum == 0u || stratum > 15u) return false;  // Kiss-o'-Death or invalid

    const unsigned long ntpSec =
        (static_cast<unsigned long>(pkt[40]) << 24) |
        (static_cast<unsigned long>(pkt[41]) << 16) |
        (static_cast<unsigned long>(pkt[42]) << 8)  |
        static_cast<unsigned long>(pkt[43]);
    if (ntpSec == 0ul) return false;

    unsigned long long unixSec = 0ULL;
    if (static_cast<unsigned long long>(ntpSec) >= CLOCK_NTP_EPOCH_DIFF) {
        unixSec = static_cast<unsigned long long>(ntpSec) - CLOCK_NTP_EPOCH_DIFF;
    } else {
        // Era 1 (despues del rollover de 2036-02-07)
        unixSec = (static_cast<unsigned long long>(ntpSec) + 0x100000000ULL) - CLOCK_NTP_EPOCH_DIFF;
    }
    if (!ClockSync_IsUnixPlausible(unixSec)) return false;
    *outUnix = unixSec;
    return true;
}

static inline char ClockSync_ToLower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

static inline bool ClockSync_StartsWithNoCase(const char* p, const char* end, const char* lit) {
    while (*lit) {
        if (p >= end || ClockSync_ToLower(*p) != ClockSync_ToLower(*lit)) return false;
        ++p;
        ++lit;
    }
    return true;
}

static inline int ClockSync_ParseMonth3(const char* p, const char* end) {
    static const char* const kMonths[12] = {
        "jan", "feb", "mar", "apr", "may", "jun",
        "jul", "aug", "sep", "oct", "nov", "dec"
    };
    if (end - p < 3) return 0;
    for (int i = 0; i < 12; ++i) {
        if (ClockSync_ToLower(p[0]) == kMonths[i][0] &&
            ClockSync_ToLower(p[1]) == kMonths[i][1] &&
            ClockSync_ToLower(p[2]) == kMonths[i][2]) {
            return i + 1;
        }
    }
    return 0;
}

static inline bool ClockSync_ReadInt(const char*& p, const char* end, int minDigits, int maxDigits, int* outVal) {
    int val = 0;
    int digits = 0;
    while (p < end && *p >= '0' && *p <= '9' && digits < maxDigits) {
        val = val * 10 + (*p - '0');
        ++p;
        ++digits;
    }
    if (digits < minDigits) return false;
    *outVal = val;
    return true;
}

static inline bool ClockSync_ParseHttpDateHeader(const char* resp,
                                                 size_t len,
                                                 unsigned long long* outUnix) {
    if (!resp || !outUnix || len == 0u) return false;
    const char* p = resp;
    const char* end = resp + len;

    while (p < end) {
        const char* lineStart = p;
        const char* lineEnd = p;
        while (lineEnd < end && *lineEnd != '\r' && *lineEnd != '\n') ++lineEnd;
        if (lineEnd == lineStart) break; // linea vacia: fin de cabeceras HTTP

        if (ClockSync_StartsWithNoCase(lineStart, lineEnd, "date:")) {
            const char* v = lineStart + 5;
            while (v < lineEnd && (*v == ' ' || *v == '\t')) ++v;

            // Saltar dia de semana opcional ("Fri, ")
            for (const char* q = v; q < lineEnd; ++q) {
                if (*q == ',') {
                    v = q + 1;
                    while (v < lineEnd && (*v == ' ' || *v == '\t')) ++v;
                    break;
                }
            }

            int day = 0, year = 0, hour = 0, minute = 0, second = 0;
            if (!ClockSync_ReadInt(v, lineEnd, 1, 2, &day)) return false;
            if (v >= lineEnd || (*v != ' ' && *v != '\t' && *v != '-')) return false;
            while (v < lineEnd && (*v == ' ' || *v == '\t' || *v == '-')) ++v;

            const int month = ClockSync_ParseMonth3(v, lineEnd);
            if (month == 0) return false;
            v += 3;
            if (v >= lineEnd || (*v != ' ' && *v != '\t' && *v != '-')) return false;
            while (v < lineEnd && (*v == ' ' || *v == '\t' || *v == '-')) ++v;

            if (!ClockSync_ReadInt(v, lineEnd, 4, 4, &year)) return false;
            if (v >= lineEnd || (*v != ' ' && *v != '\t')) return false;
            while (v < lineEnd && (*v == ' ' || *v == '\t')) ++v;

            if (!ClockSync_ReadInt(v, lineEnd, 2, 2, &hour)) return false;
            if (v >= lineEnd || *v != ':') return false;
            ++v;
            if (!ClockSync_ReadInt(v, lineEnd, 2, 2, &minute)) return false;
            if (v >= lineEnd || *v != ':') return false;
            ++v;
            if (!ClockSync_ReadInt(v, lineEnd, 2, 2, &second)) return false;

            unsigned long long unixSec = 0ULL;
            if (!ClockSync_YmdHmsToUnix(year, month, day, hour, minute, second, &unixSec)) return false;
            if (!ClockSync_IsUnixPlausible(unixSec)) return false;
            *outUnix = unixSec;
            return true;
        }

        p = lineEnd;
        if (p < end && *p == '\r') ++p;
        if (p < end && *p == '\n') ++p;
    }
    return false;
}
