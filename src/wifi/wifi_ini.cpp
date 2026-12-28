// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_ini.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "wifi_crypto.h"
#include "wifi_device_db.h"
#include "wifi_frame.h"

static const char kEnd[] = "; fin\r\n";
static const char* const kPolicy[WIFI_POLICY_COUNT] = { "auto", "wpa2", "wpa3" };

static bool IsBlank(char c) { return c == ' ' || c == '\t'; }

static bool KeyIs(const char* p, u32 n, const char* key) {
    if (strlen(key) != n) return false;
    for (u32 i = 0u; i < n; ++i) {
        const char c = (p[i] >= 'A' && p[i] <= 'Z') ? static_cast<char>(p[i] - 'A' + 'a') : p[i];
        if (c != key[i]) return false;
    }
    return true;
}

const char* WifiIni_DriverName(u8 driver) {
    switch (driver) {
        case WIFI_DRV_AIC8800: return "aic8800";
        case WIFI_DRV_RTW88:   return "rtw88";
        case WIFI_DRV_MT76X2:  return "mt76x2";
        case WIFI_DRV_MT7921:  return "mt7921";
        default:               return "";
    }
}

static int HexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Bytes de una cadena hexadecimal; -1 si no lo es o no cabe.
static int HexBytes(const char* v, u32 n, u8* out, u32 cap) {
    if ((n & 1u) != 0u || n / 2u > cap) return -1;
    for (u32 i = 0u; i < n; i += 2u) {
        const int hi = HexDigit(v[i]), lo = HexDigit(v[i + 1u]);
        if (hi < 0 || lo < 0) return -1;
        out[i / 2u] = static_cast<u8>((hi << 4) | lo);
    }
    return static_cast<int>(n / 2u);
}

static u32 Number(const char* v, u32 n, u32 max) {
    u32 r = 0u;
    for (u32 i = 0u; i < n; ++i) {
        if (v[i] < '0' || v[i] > '9') return 0u;
        r = r * 10u + static_cast<u32>(v[i] - '0');
        if (r > max) return max;
    }
    return r;
}

// "VID:PID clave=valor ..."
static bool ParseAdapter(const char* v, u32 n, WifiIniAdapter* out) {
    memset(out, 0, sizeof(*out));
    u8 id[4];
    if (n < 9u || v[4] != ':' || HexBytes(v, 4u, id, 2u) != 2 || HexBytes(v + 5, 4u, id + 2, 2u) != 2) return false;
    out->vid = WbBe16(id);
    out->pid = WbBe16(id + 2);
    u32 pos = 9u;
    while (pos < n) {
        while (pos < n && IsBlank(v[pos])) ++pos;
        const u32 start = pos;
        u32 eq = n;
        while (pos < n && !IsBlank(v[pos])) {
            if (v[pos] == '=' && eq == n) eq = pos;
            ++pos;
        }
        if (eq == n) continue;
        const char* k = v + start;
        const u32 kn = eq - start;
        const char* a = v + eq + 1u;
        const u32 an = pos - eq - 1u;
        if (KeyIs(k, kn, "driver")) {
            for (u8 d = WIFI_DRV_AIC8800; d <= WIFI_DRV_MT7921; ++d) if (KeyIs(a, an, WifiIni_DriverName(d))) out->driver = d;
        } else if (KeyIs(k, kn, "mode")) {
            out->manual = KeyIs(a, an, "manual");
        } else if (KeyIs(k, kn, "connect_ms")) {
            out->connectMs = static_cast<u16>(Number(a, an, 65535u));
        } else if (KeyIs(k, kn, "dhcp_ms")) {
            out->dhcpMs = static_cast<u16>(Number(a, an, 65535u));
        } else if (KeyIs(k, kn, "signal") && an > 1u && a[0] == '-') {
            out->rssi = static_cast<s8>(-static_cast<int>(Number(a + 1, an - 1u, 127u)));
        }
    }
    return out->driver != WIFI_DRV_NONE;
}

static void SetPass(WifiIniNet* net, const u8* v, u32 n) {
    memset(net->pass, 0, sizeof(net->pass));
    net->hasPass = n != 0u;
    net->badPass = n > 64u;
    net->passLen = 0u;
    if (n == 0u || n > 64u) return;
    memcpy(net->pass, v, n);
    net->passLen = static_cast<u8>(n);
}

void WifiIni_Parse(const char* text, u32 len, WifiIni* out) {
    memset(out, 0, sizeof(*out));
    if (!text) return;
    u32 pos = 0u;
    if (len >= 3u && memcmp(text, "\xEF\xBB\xBF", 3u) == 0) pos = 3u;
    WifiIniNet* cur = NULL;
    while (pos < len) {
        const u32 start = pos;
        while (pos < len && text[pos] != '\n' && text[pos] != '\r' && text[pos] != '\0') ++pos;
        const char* p = text + start;
        u32 n = pos - start;
        ++pos;
        while (n != 0u && IsBlank(*p)) { ++p; --n; }
        while (n != 0u && IsBlank(p[n - 1u])) --n;
        if (n == 0u || *p == ';' || *p == '#' || *p == '[') continue;
        u32 eq = 0u;
        while (eq < n && p[eq] != '=') ++eq;
        if (eq == n) { out->lossy = true; continue; }
        const char* v = p + eq + 1u;
        u32 vn = n - eq - 1u;
        while (eq != 0u && IsBlank(p[eq - 1u])) --eq;
        while (vn != 0u && IsBlank(*v)) { ++v; --vn; }
        if (vn >= 2u && v[0] == '"' && v[vn - 1u] == '"') { ++v; vn -= 2u; }

        const bool ssidHex = KeyIs(p, eq, "ssid_hex");
        if (ssidHex || KeyIs(p, eq, "ssid")) {
            cur = NULL;
            u8 raw[32];
            int rn = -1;
            if (ssidHex) rn = HexBytes(v, vn, raw, sizeof(raw));
            else if (vn <= sizeof(raw)) { memcpy(raw, v, vn); rn = static_cast<int>(vn); }
            if (rn <= 0 || out->count >= WIFI_INI_MAX_NETS) { out->lossy = true; continue; }
            cur = &out->net[out->count++];
            memcpy(cur->ssid, raw, static_cast<size_t>(rn));
            cur->ssidLen = static_cast<u8>(rn);
        } else if (cur && KeyIs(p, eq, "password")) {
            SetPass(cur, reinterpret_cast<const u8*>(v), vn);
            out->lossy = out->lossy || cur->badPass;
        } else if (cur && KeyIs(p, eq, "password_hex")) {
            u8 raw[64];
            const int rn = HexBytes(v, vn, raw, sizeof(raw));
            SetPass(cur, raw, rn < 0 ? 65u : static_cast<u32>(rn));
            out->lossy = out->lossy || cur->badPass;
            Wifi_SecureZero(raw, sizeof(raw));
        } else if (cur && KeyIs(p, eq, "hidden")) {
            cur->hidden = vn == 1u && v[0] == '1';
        } else if (cur && KeyIs(p, eq, "auto")) {
            cur->manual = vn == 1u && v[0] == '0';
        } else if (cur && KeyIs(p, eq, "security")) {
            for (u8 i = 0u; i < WIFI_POLICY_COUNT; ++i) if (KeyIs(v, vn, kPolicy[i])) cur->policy = i;
        } else if (KeyIs(p, eq, "adapter")) {
            WifiIniAdapter a;
            if (!ParseAdapter(v, vn, &a) || out->adapterCount >= WIFI_INI_MAX_ADAPTERS) { out->lossy = true; continue; }
            if (!WifiIni_Adapter(out, a.vid, a.pid, false)) out->adapter[out->adapterCount++] = a;
        } else {
            out->lossy = true;
        }
    }
}

bool WifiIni_Same(const WifiIni* a, const WifiIni* b) {
    if (a->count != b->count) return false;
    for (int i = 0; i < a->count; ++i) {
        const WifiIniNet& x = a->net[i];
        const WifiIniNet& y = b->net[i];
        if (x.ssidLen != y.ssidLen || memcmp(x.ssid, y.ssid, x.ssidLen) != 0 || x.hidden != y.hidden ||
            x.hasPass != y.hasPass || x.badPass != y.badPass || x.manual != y.manual || x.policy != y.policy ||
            x.passLen != y.passLen || memcmp(x.pass, y.pass, x.passLen) != 0) return false;
    }
    return true;
}

// --- Escritura ----------------------------------------------------------------

struct IniOut { char* p; u32 cap, n; bool ok; };

static void Raw(IniOut* o, const void* data, u32 len) {
    if (!o->ok || len >= o->cap - o->n) { o->ok = false; return; }
    memcpy(o->p + o->n, data, len);
    o->n += len;
}

static void Str(IniOut* o, const char* s) { Raw(o, s, static_cast<u32>(strlen(s))); }

static void Fmt(IniOut* o, const char* fmt, ...) {
    char line[160];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(line, sizeof(line) - 1u, fmt, ap);
    va_end(ap);
    line[sizeof(line) - 1u] = '\0';
    Str(o, line);
}

// Entre comillas siempre: el lector solo quita las dos de fuera.
static void Value(IniOut* o, const char* key, const u8* v, u32 n) {
    static const char kHex[] = "0123456789ABCDEF";
    bool plain = true;
    for (u32 i = 0u; i < n; ++i) plain = plain && v[i] >= 0x20u && v[i] != 0x7Fu;
    Str(o, key);
    if (plain) {
        Str(o, "=\"");
        Raw(o, v, n);
        Str(o, "\"\r\n");
        return;
    }
    Str(o, "_hex=");
    for (u32 i = 0u; i < n; ++i) {
        const char two[2] = { kHex[v[i] >> 4], kHex[v[i] & 15u] };
        Raw(o, two, 2u);
    }
    Str(o, "\r\n");
}

u32 WifiIni_Serialize(const WifiIni* ini, char* out, u32 cap) {
    IniOut o = { out, cap, 0u, cap != 0u };
    Str(&o, "; Redes Wi-Fi de AnyLink 360. Lleva claves: no lo compartas.\r\n");
    int i;
    for (i = 0; i < ini->adapterCount; ++i) {
        const WifiIniAdapter& a = ini->adapter[i];
        Fmt(&o, "adapter=%04X:%04X driver=%s mode=%s connect_ms=%u dhcp_ms=%u signal=%d\r\n",
            static_cast<unsigned>(a.vid), static_cast<unsigned>(a.pid), WifiIni_DriverName(a.driver),
            a.manual ? "manual" : "auto", static_cast<unsigned>(a.connectMs), static_cast<unsigned>(a.dhcpMs),
            static_cast<int>(a.rssi));
    }
    for (i = 0; i < ini->count; ++i) {
        const WifiIniNet& n = ini->net[i];
        Str(&o, "\r\n");
        Value(&o, "ssid", n.ssid, n.ssidLen);
        if (n.hasPass && !n.badPass) Value(&o, "password", reinterpret_cast<const u8*>(n.pass), n.passLen);
        // Sin esto, al releerla pareceria una red abierta.
        if (n.badPass) Str(&o, "password_hex=no-valida\r\n");
        if (n.hidden) Str(&o, "hidden=1\r\n");
        if (n.policy != WIFI_POLICY_AUTO && n.policy < WIFI_POLICY_COUNT) Fmt(&o, "security=%s\r\n", kPolicy[n.policy]);
        if (n.manual) Str(&o, "auto=0\r\n");
    }
    Str(&o, kEnd);
    if (!o.ok) {
        Wifi_SecureZero(out, cap);
        return 0u;
    }
    out[o.n] = '\0';
    return o.n;
}

bool WifiIni_IsComplete(const char* text, u32 len) {
    const u32 n = sizeof(kEnd) - 1u;
    return len >= n && memcmp(text + len - n, kEnd, n) == 0;
}

// --- Cambios ------------------------------------------------------------------

int WifiIni_Find(const WifiIni* ini, const u8* ssid, u8 len) {
    for (int i = 0; i < ini->count; ++i) {
        if (ini->net[i].ssidLen == len && memcmp(ini->net[i].ssid, ssid, len) == 0) return i;
    }
    return -1;
}

void WifiIni_Prefer(WifiIni* ini, int index) {
    if (index <= 0 || index >= ini->count) return;
    WifiIniNet n = ini->net[index];
    memmove(&ini->net[1], &ini->net[0], static_cast<size_t>(index) * sizeof(n));
    ini->net[0] = n;
    Wifi_SecureZero(&n, sizeof(n));
}

bool WifiIni_Put(WifiIni* ini, const WifiIniNet* net) {
    if (net->ssidLen == 0u || net->ssidLen > 32u || net->passLen > 64u) return false;
    int at = WifiIni_Find(ini, net->ssid, net->ssidLen);
    if (at < 0) {
        if (ini->count >= WIFI_INI_MAX_NETS) return false;
        at = ini->count++;
    }
    ini->net[at] = *net;
    WifiIni_Prefer(ini, at);
    return true;
}

bool WifiIni_Forget(WifiIni* ini, int index) {
    if (index < 0 || index >= ini->count) return false;
    --ini->count;
    memmove(&ini->net[index], &ini->net[index + 1], static_cast<size_t>(ini->count - index) * sizeof(ini->net[0]));
    Wifi_SecureZero(&ini->net[ini->count], sizeof(ini->net[0]));
    return true;
}

WifiIniAdapter* WifiIni_Adapter(WifiIni* ini, u16 vid, u16 pid, bool create) {
    int i;
    for (i = 0; i < ini->adapterCount; ++i) {
        if (ini->adapter[i].vid == vid && ini->adapter[i].pid == pid) return &ini->adapter[i];
    }
    if (!create) return NULL;
    if (ini->adapterCount >= WIFI_INI_MAX_ADAPTERS) {
        int drop = 0;
        while (drop < ini->adapterCount - 1 && ini->adapter[drop].manual) ++drop;
        --ini->adapterCount;
        memmove(&ini->adapter[drop], &ini->adapter[drop + 1],
                static_cast<size_t>(ini->adapterCount - drop) * sizeof(ini->adapter[0]));
    }
    WifiIniAdapter* a = &ini->adapter[ini->adapterCount++];
    memset(a, 0, sizeof(*a));
    a->vid = vid;
    a->pid = pid;
    return a;
}
