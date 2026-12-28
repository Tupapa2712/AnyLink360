// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_selector.h"

#include <string.h>

static u8 Bit(u8 driver) { return static_cast<u8>(1u << driver); }

u8 WifiSel_Mask(u16 vid, u16 pid) {
    WifiMatch m;
    if (!Wifi_Match(vid, pid, 0xFFu, &m)) return 0u;
    u8 mask = 0u;
    for (int i = 0; i < m.driverCount; ++i) mask = static_cast<u8>(mask | Bit(m.drivers[i]));
    return mask;
}

bool WifiSel_Begin(WifiSelector* s, u16 vid, u16 pid, const WifiIniAdapter* ini) {
    memset(s, 0, sizeof(*s));
    s->vid = vid;
    s->pid = pid;
    WifiMatch m;
    if (!Wifi_Match(vid, pid, 0xFFu, &m)) return false;
    int i;
    // Un recuerdo que no es de este adaptador (archivo editado) no se usa: nunca
    // se prueba el driver de otro fabricante.
    u8 first = WIFI_DRV_NONE;
    for (i = 0; ini && i < m.driverCount; ++i) if (m.drivers[i] == ini->driver) first = ini->driver;
    if (first != WIFI_DRV_NONE) {
        s->order[s->count++] = first;
        s->manual = ini->manual;
    }
    for (i = 0; !s->manual && i < m.driverCount; ++i) if (m.drivers[i] != first) s->order[s->count++] = m.drivers[i];
    return s->count != 0;
}

bool WifiSel_Failed(const WifiSelBoot* boot, u16 vid, u16 pid, u8 driver) {
    for (int i = 0; i < boot->count; ++i) {
        if (boot->e[i].vid == vid && boot->e[i].pid == pid) return (boot->e[i].failed & Bit(driver)) != 0u;
    }
    return false;
}

void WifiSel_Fail(WifiSelector* s, WifiSelBoot* boot) {
    if (s->current == WIFI_DRV_NONE) return;
    const int cap = sizeof(boot->e) / sizeof(boot->e[0]);
    int i = 0;
    while (i < boot->count && (boot->e[i].vid != s->vid || boot->e[i].pid != s->pid)) ++i;
    if (i == boot->count) {
        if (i == cap) i = 0;
        else ++boot->count;
        boot->e[i].vid = s->vid;
        boot->e[i].pid = s->pid;
        boot->e[i].failed = 0u;
    }
    boot->e[i].failed = static_cast<u8>(boot->e[i].failed | Bit(s->current));
    s->current = WIFI_DRV_NONE;
}

static u8 Pick(const WifiSelector* s, const WifiSelBoot* boot) {
    for (int i = 0; i < s->count; ++i) {
        if (s->order[i] != s->current && !WifiSel_Failed(boot, s->vid, s->pid, s->order[i])) return s->order[i];
    }
    return WIFI_DRV_NONE;
}

u8 WifiSel_Next(WifiSelector* s, const WifiSelBoot* boot) {
    s->current = Pick(s, boot);
    s->worked = false;
    s->emptyScans = s->failedJoins = 0u;
    return s->current;
}

bool WifiSel_HasOther(const WifiSelector* s, const WifiSelBoot* boot) { return Pick(s, boot) != WIFI_DRV_NONE; }

bool WifiSel_NoteScan(WifiSelector* s, const WifiSelBoot* boot, int networks) {
    if (networks != 0) {
        s->emptyScans = 0u;
        return false;
    }
    if (s->emptyScans < 255u) ++s->emptyScans;
    return !s->worked && s->emptyScans >= WIFI_SEL_EMPTY_SCANS && WifiSel_HasOther(s, boot);
}

bool WifiSel_NoteJoin(WifiSelector* s, const WifiSelBoot* boot, bool ok, bool wrongKey) {
    if (ok) {
        s->worked = true;
        s->failedJoins = 0u;
        return false;
    }
    if (wrongKey) return false;         // el driver hace su trabajo
    if (s->failedJoins < 255u) ++s->failedJoins;
    return !s->worked && s->failedJoins >= WIFI_SEL_FAILED_JOINS && WifiSel_HasOther(s, boot);
}

// Tiempo hasta tener red; una senal por debajo de -60 dBm cuesta 50 ms por dB.
u32 WifiSel_Score(u32 connectMs, u32 dhcpMs, s8 rssi) {
    const u32 weak = rssi < -60 ? static_cast<u32>(-60 - rssi) * 50u : 0u;
    return connectMs + (dhcpMs != 0u ? dhcpMs : 20000u) + weak;
}

static u16 Clip(u32 v) { return static_cast<u16>(v < 1u ? 1u : v > 65535u ? 65535u : v); }

bool WifiSel_Remember(WifiIniAdapter* a, u8 driver, u32 connectMs, u32 dhcpMs, s8 rssi) {
    if (a->manual && a->driver != driver) return false;
    const u16 connect = Clip(connectMs), dhcp = dhcpMs != 0u ? Clip(dhcpMs) : static_cast<u16>(0);
    if (a->driver == driver && a->connectMs != 0u) {
        // El mismo de siempre: no se gasta la unidad por unos milisegundos.
        const u32 was = WifiSel_Score(a->connectMs, a->dhcpMs, a->rssi), now = WifiSel_Score(connect, dhcp, rssi);
        if (now + 2000u > was && was + 2000u > now) return false;
    } else if (a->driver != driver && a->connectMs != 0u &&
               WifiSel_Score(connect, dhcp, rssi) >= WifiSel_Score(a->connectMs, a->dhcpMs, a->rssi)) {
        return false;
    }
    a->driver = driver;
    a->connectMs = connect;
    a->dhcpMs = dhcp;
    a->rssi = rssi;
    return true;
}
