// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_text.h"
#include "../src/wifi/usb_tether.h"
#include "../src/wifi/wifi_device_db.h"
#include "../src/wifi/wifi_frame.h"
#include "../src/wifi/wifi_regdb.h"

#include <string.h>

// Longitud de la secuencia UTF-8 que empieza en s, o 0 si no es valida.
static unsigned int SeqLen(const unsigned char* s, unsigned int left) {
    const unsigned char c = s[0];
    if (c < 0x80u) return 1u;
    const unsigned int n = c >= 0xC2u && c <= 0xDFu ? 2u : (c & 0xF0u) == 0xE0u ? 3u : c >= 0xF0u && c <= 0xF4u ? 4u : 0u;
    if (n == 0u || n > left) return 0u;
    for (unsigned int i = 1u; i < n; ++i) {
        if ((s[i] & 0xC0u) != 0x80u) return 0u;
    }
    if ((c == 0xE0u && s[1] < 0xA0u) || (c == 0xEDu && s[1] > 0x9Fu) ||
        (c == 0xF0u && s[1] < 0x90u) || (c == 0xF4u && s[1] > 0x8Fu)) return 0u;
    return n;
}

void WifiText_Ssid(const unsigned char* ssid, unsigned int len, char* out, size_t cap) {
    if (!out || cap == 0u) return;
    size_t o = 0u;
    unsigned int i = 0u;
    while (i < len) {
        unsigned int n = SeqLen(ssid + i, len - i);
        const bool bad = n == 0u || ssid[i] < 0x20u || ssid[i] == 0x7Fu || (n == 2u && ssid[i] == 0xC2u && ssid[i + 1u] < 0xA0u);
        if (n == 0u) n = 1u;
        const unsigned int w = bad ? 1u : n;
        if (o + w >= cap) break;
        if (bad) out[o] = '?';
        else memcpy(out + o, ssid + i, n);
        o += w;
        i += n;
    }
    out[o] = '\0';
}

int WifiText_WideToUtf8(const wchar_t* in, unsigned char* out, int cap) {
    int o = 0;
    for (int i = 0; in[i] != 0; ++i) {
        unsigned long c = static_cast<unsigned short>(in[i]);
        if (c >= 0xD800u && c <= 0xDFFFu) {
            const unsigned long lo = static_cast<unsigned short>(in[i + 1]);
            if (c >= 0xDC00u || lo < 0xDC00u || lo > 0xDFFFu) return -1;
            c = 0x10000u + ((c - 0xD800u) << 10) + (lo - 0xDC00u);
            ++i;
        }
        const int n = c < 0x80u ? 1 : c < 0x800u ? 2 : c < 0x10000u ? 3 : 4;
        if (o + n > cap) return -1;
        static const unsigned char kLead[5] = { 0u, 0u, 0xC0u, 0xE0u, 0xF0u };
        for (int k = n - 1; k > 0; --k) {
            out[o + k] = static_cast<unsigned char>(0x80u | (c & 0x3Fu));
            c >>= 6;
        }
        out[o] = static_cast<unsigned char>(kLead[n] | c);
        o += n;
    }
    return o != 0 ? o : -1;
}

void WifiText_Utf8ToWide(const char* in, wchar_t* out, int cap) {
    const unsigned char* s = reinterpret_cast<const unsigned char*>(in);
    unsigned int left = static_cast<unsigned int>(strlen(in));
    int o = 0;
    while (left != 0u && o + 2 < cap) {
        const unsigned int n = SeqLen(s, left);
        if (n == 0u) {
            out[o++] = L'?';
            ++s;
            --left;
            continue;
        }
        unsigned long c = n == 1u ? s[0] : s[0] & (0x7Fu >> n);
        for (unsigned int k = 1u; k < n; ++k) c = (c << 6) | (s[k] & 0x3Fu);
        if (c >= 0x10000u) {
            c -= 0x10000u;
            out[o++] = static_cast<wchar_t>(0xD800u + (c >> 10));
            c = 0xDC00u + (c & 0x3FFu);
        }
        out[o++] = static_cast<wchar_t>(c);
        s += n;
        left -= n;
    }
    out[o] = 0;
}

void WifiText_Wipe(void* p, size_t n) {
    volatile unsigned char* v = static_cast<volatile unsigned char*>(p);
    while (n-- != 0u) *v++ = 0u;
}

bool WifiText_Password(const wchar_t* in, unsigned char security, AnyLinkWifiRequest* out) {
    int n = 0;
    bool hex = true;
    for (; in[n] != 0; ++n) {
        const unsigned int c = static_cast<unsigned short>(in[n]);
        if (n >= 64 || c < 0x20u || c > 0x7Eu) return false;
        hex = hex && ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'));
    }
    if (n < (security == WIFI_NET_WPA3 ? 1 : 8) || (n == 64 && !hex)) return false;
    WifiText_Wipe(out->pass, sizeof(out->pass));
    for (int i = 0; i < n; ++i) out->pass[i] = static_cast<char>(in[i]);
    out->passLen = static_cast<unsigned char>(n);
    out->passMode = static_cast<unsigned char>(ANYLINK_WIFI_PASS_SET);
    return true;
}

const char* WifiText_Security(unsigned char security) {
    switch (security) {
        case WIFI_NET_OPEN:       return MText(MT_WIFI_OPEN);
        case WIFI_NET_WEP:        return "WEP";
        case WIFI_NET_WPA1:       return "WPA";
        case WIFI_NET_WPA2:       return "WPA2";
        case WIFI_NET_WPA2_WPA3:  return "WPA2/WPA3";
        case WIFI_NET_WPA3:       return "WPA3";
        case WIFI_NET_ENTERPRISE: return MText(MT_WIFI_BUSINESS);
        default:                  return "?";
    }
}

const char* WifiText_Band(unsigned char bands) {
    if (bands == (ANYLINK_WIFI_BAND_2G | ANYLINK_WIFI_BAND_5G)) return "2.4/5G";
    return bands == ANYLINK_WIFI_BAND_5G ? "5G" : bands == ANYLINK_WIFI_BAND_2G ? "2.4G" : "";
}

const char* WifiText_Bars(signed char rssi) {
    return rssi >= -55 ? "||||" : rssi >= -67 ? "|||." : rssi >= -78 ? "||.." : "|...";
}

const char* WifiText_Driver(unsigned char driver) {
    switch (driver) {
        case WIFI_DRV_AIC8800: return "AIC8800";
        case WIFI_DRV_RTW88:   return "RTW88";
        case WIFI_DRV_MT76X2:  return "MT76X2";
        case WIFI_DRV_MT7921:  return "MT7921";
        default:               return "-";
    }
}

ManagerText WifiText_Blocked(unsigned char block) {
    switch (block) {
        case WIFI_SEC_UNSUP_WEP:
        case WIFI_SEC_UNSUP_WPA1:
        case WIFI_SEC_UNSUP_CIPHER:       return MT_WIFI_B_OLD;
        case WIFI_SEC_UNSUP_WPA3_ONLY:
        case WIFI_SEC_UNSUP_PMF_REQUIRED: return MT_WIFI_B_WPA3;
        case WIFI_SEC_UNSUP_WPA3_NO_H2E:  return MT_WIFI_B_H2E;
        default:                          return MT_WIFI_B_OTHER;
    }
}

unsigned char WifiText_NextDriver(unsigned char mask, unsigned char failed, unsigned char now, int step) {
    for (int i = 0; i < 8; ++i) {
        now = static_cast<unsigned char>((now + (step < 0 ? 7 : 1)) & 7);
        if (now == 0u || ((mask & ~failed) & (1u << now)) != 0u) return now;
    }
    return 0u;
}

int WifiText_CountryCount() {
    return static_cast<int>(sizeof(kWifiRegDb) / sizeof(kWifiRegDb[0]));
}

void WifiText_CountryAt(int i, char cc[3]) {
    cc[0] = cc[1] = cc[2] = '\0';
    if (i <= 0 || i >= WifiText_CountryCount()) return;     // el 0 es "00", el mundial
    cc[0] = kWifiRegDb[i].cc[0];
    cc[1] = kWifiRegDb[i].cc[1];
}

int WifiText_CountryFind(const char* cc) {
    for (int i = 1; i < WifiText_CountryCount(); ++i) {
        if (kWifiRegDb[i].cc[0] == cc[0] && kWifiRegDb[i].cc[1] == cc[1]) return i;
    }
    return 0;
}

ManagerText WifiText_Tether(bool on, unsigned int state) {
    if (!on) return state == TETHER_UI_OFF ? MT_TETHER_HINT : MT_TETHER_RESTART;
    if (state == TETHER_UI_OFF || state >= TETHER_UI_COUNT) return MT_TETHER_RESTART;
    return static_cast<ManagerText>(MT_TETHER_NONE + state - TETHER_UI_NONE);
}
