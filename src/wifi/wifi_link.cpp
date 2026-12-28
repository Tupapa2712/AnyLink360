// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_link.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { LP_WAIT = 0, LP_SCAN, LP_JOIN, LP_UP };

static const u32 INI_RECHECK_MS = 15000u;
static const u32 STABLE_MS = 30000u;
static const u32 NO_IP_MS = 25000u;
static const u32 SIGNAL_MS = 1000u;
static const u8  SAE_FAILS = 2u;        // y la red mixta pasa a WPA2

static volatile long g_ui = WIFI_UI_NONE;
void WifiUi_Set(u8 state) { g_ui = state; }
u8   WifiUi_Get() { return static_cast<u8>(g_ui); }

static bool Due(u32 now, u32 when) { return static_cast<int>(now - when) >= 0; }

static void Log(WifiLink* l, bool error, const char* fmt, ...) {
    char line[240];
    va_list ap;
    va_start(ap, fmt);
    _vsnprintf(line, sizeof(line) - 1u, fmt, ap);
    va_end(ap);
    line[sizeof(line) - 1u] = '\0';
    l->host.log(l->host.ctx, error, line);
}

static void Emit(WifiLink* l, WifiLinkEvent* e, u8 type) {
    if (!l->host.event) return;
    e->type = type;
    e->core = l->core;
    l->host.event(l->host.ctx, e);
}

static WifiLinkEvent Event() {
    WifiLinkEvent e;
    memset(&e, 0, sizeof(e));
    return e;
}

void Wifi_PrintableSsid(const u8* ssid, u8 len, char* out, size_t cap) {
    static const char kHex[] = "0123456789ABCDEF";
    size_t n = 0u;
    if (cap == 0u) return;
    for (u8 i = 0u; i < len; ++i) {
        const u8 c = ssid[i];
        if (c >= 0x20u && c < 0x7Fu && c != '\\' && c != '"') {
            if (n + 1u >= cap) break;
            out[n++] = static_cast<char>(c);
        } else {
            if (n + 4u >= cap) break;
            out[n++] = '\\';
            out[n++] = 'x';
            out[n++] = kHex[c >> 4];
            out[n++] = kHex[c & 15u];
        }
    }
    out[n] = '\0';
}

u32 WifiLink_RetryDelayMs(u8 attempt) {
    static const u32 kDelay[] = { 1000u, 3000u, 8000u, 15000u, 30000u, 60000u };
    const u32 last = sizeof(kDelay) / sizeof(kDelay[0]) - 1u;
    return kDelay[attempt < last ? attempt : last];
}

static void Retry(WifiLink* l, u32 nowMs, bool slow) {
    l->phase = LP_WAIT;
    if (slow) l->attempt = 5u;
    const u32 wait = WifiLink_RetryDelayMs(l->attempt);
    if (l->attempt < 5u) ++l->attempt;
    l->nextMs = nowMs + wait;
    Log(l, false, "Nuevo intento en %u s.", static_cast<unsigned>(wait / 1000u));
}

static void LoadIni(WifiLink* l) {
    WifiIni fresh;
    const bool have = l->host.load(l->host.ctx, &fresh);
    if (!have) memset(&fresh, 0, sizeof(fresh));
    if (have != l->haveIni || !WifiIni_Same(&fresh, &l->ini)) {
        l->attempt = 0u;
        l->toldNoIni = false;
        l->listed = false;
        if (have) Log(l, false, "wifi.ini leido: %d redes.", fresh.count);
    }
    l->ini = fresh;
    l->haveIni = have;
    Wifi_SecureZero(&fresh, sizeof(fresh));
}

static void ListNetworks(WifiLink* l) {
    const WifiBssTable& t = l->core->table;
    if (t.count == 0) Log(l, true, "No se ve ninguna red.");
    for (int i = 0; i < t.count; ++i) {
        const WifiBss& b = t.e[i];
        char name[132];
        Wifi_PrintableSsid(b.ssid, b.ssidLen, name, sizeof(name));
        WifiSecChoice pick;
        Wifi_ChooseSecurity(&b, l->core->drv.info.caps, WIFI_POLICY_AUTO, true, &pick);
        Log(l, false, "  \"%s\" %s GHz canal %u, %d dBm, %s", b.ssidLen != 0u ? name : "(oculta)",
            b.band == WIFI_BAND_5G ? "5" : "2.4", static_cast<unsigned>(b.channel), static_cast<int>(b.rssi),
            Wifi_SecurityName(pick.sec));
    }
}

// Por que no vale la seguridad de la red elegida: la mejor de las que se ven con
// ese nombre.
static const char* SecurityText(WifiLink* l, const WifiIniNet& n) {
    for (int i = 0; i < l->core->table.count; ++i) {
        const WifiBss& b = l->core->table.e[i];
        if (b.ssidLen != n.ssidLen || memcmp(b.ssid, n.ssid, n.ssidLen) != 0) continue;
        WifiSecChoice c;
        Wifi_ChooseSecurity(&b, l->core->drv.info.caps, n.policy, true, &c);
        return Wifi_SecurityName(c.sec);
    }
    return "tipo de seguridad no admitido";
}

static const char* ResultText(WifiResult r) {
    switch (r) {
        case WIFI_ERR_NOT_FOUND:    return "no esta a la vista";
        case WIFI_ERR_KEY_FORMAT:   return "password de wifi.ini no valida: de 8 a 63 caracteres, o 64 hexadecimales (WPA3: de 1 a 64)";
        case WIFI_ERR_KEY_NEEDED:   return "la red pide clave y wifi.ini no trae password";
        case WIFI_ERR_OPEN_NETWORK: return "la red es abierta y wifi.ini trae password: no se conecta por si es una copia";
        case WIFI_ERR_SECURITY:     return "tipo de seguridad no admitido";
        case WIFI_ERR_DRIVER:       return "el adaptador no acepto la conexion";
        default:                    return "no se puede conectar ahora";
    }
}

static bool IsNet(const WifiIniNet& n, const u8* ssid, u8 len) {
    return len != 0u && n.ssidLen == len && memcmp(n.ssid, ssid, len) == 0;
}

static void PickAndJoin(WifiLink* l, u32 nowMs) {
    u8 ui = WIFI_UI_NOT_FOUND;
    bool any = false;
    for (int k = -1; k < l->ini.count; ++k) {
        // Primero, la elegida en el Manager; despues, por orden de preferencia.
        int i = k;
        if (k < 0) {
            i = l->wantLen != 0u ? WifiIni_Find(&l->ini, l->want, l->wantLen) : -1;
            if (i < 0) continue;
        } else if (l->ini.net[i].manual || IsNet(l->ini.net[i], l->want, l->wantLen)) {
            continue;
        }
        any = true;
        const WifiIniNet& n = l->ini.net[i];
        char name[132];
        Wifi_PrintableSsid(n.ssid, n.ssidLen, name, sizeof(name));
        const bool noSae = l->saeOff && IsNet(n, l->saeSsid, l->saeSsidLen);
        WifiConnectParams p;
        p.ssid = n.ssid;
        p.ssidLen = n.ssidLen;
        p.bssid = NULL;
        p.pass = n.hasPass ? n.pass : NULL;
        p.passLen = n.passLen;
        p.policy = n.policy == WIFI_POLICY_AUTO && noSae ? static_cast<u8>(WIFI_POLICY_WPA2) : n.policy;
        const WifiResult r = n.badPass ? WIFI_ERR_KEY_FORMAT : WifiCore_Connect(l->core, &p, nowMs);
        if (r == WIFI_OK) {
            Log(l, false, "Conectando a \"%s\".", name);
            l->joining = i;
            // El nucleo lo olvida al soltar el enlace.
            l->mixedSae = l->core->akm == WIFI_AKM_SAE && Wifi_NetSecurity(&l->core->bss) == WIFI_NET_WPA2_WPA3;
            l->phase = LP_JOIN;
            l->joinMs = nowMs;
            WifiUi_Set(WIFI_UI_CONNECTING);
            return;
        }
        // El nombre va aparte: el informe de problema solo lleva las lineas de error.
        Log(l, false, "Red %d de wifi.ini: \"%s\".", i + 1, name);
        Log(l, true, "Red %d de wifi.ini: %s.", i + 1, r == WIFI_ERR_SECURITY ? SecurityText(l, n) : ResultText(r));
        if (r == WIFI_ERR_KEY_FORMAT) ui = WIFI_UI_WRONG_KEY;
        else if (r != WIFI_ERR_NOT_FOUND && ui == WIFI_UI_NOT_FOUND) {
            ui = r == WIFI_ERR_DRIVER ? static_cast<u8>(WIFI_UI_ADAPTER_ERROR) : static_cast<u8>(WIFI_UI_SECURITY);
        }
    }
    if (!any) {
        // Todas las guardadas esperan a que se elijan.
        WifiUi_Set(WIFI_UI_PICK_NETWORK);
        l->phase = LP_WAIT;
        l->nextMs = nowMs + INI_RECHECK_MS;
        return;
    }
    WifiUi_Set(ui);
    Retry(l, nowMs, false);
}

void WifiLink_Init(WifiLink* l, WifiCore* core, const WifiLinkHost* host, u32 nowMs) {
    memset(l, 0, sizeof(*l));
    l->core = core;
    l->host = *host;
    l->nextMs = nowMs;
}

void WifiLink_Stop(WifiLink* l) {
    Wifi_SecureZero(&l->ini, sizeof(l->ini));
    l->haveIni = false;
}

// Suelta lo que haya en marcha y vuelve a buscar en la vuelta siguiente.
static void Restart(WifiLink* l, u32 nowMs) {
    const bool up = l->phase == LP_UP;
    WifiCore_Disconnect(l->core, nowMs);
    l->phase = LP_WAIT;
    if (up) {
        WifiLinkEvent e = Event();
        e.reason = WIFI_REASON_USER;
        Emit(l, &e, WIFI_LE_LOST);
    }
    l->attempt = 0u;
    l->nextMs = nowMs;
}

// true: esta vuelta no hay nada mas que hacer.
static bool Commands(WifiLink* l, u32 nowMs) {
    if (!l->host.command) return false;
    u8 ssid[32];
    u8 len = 0u;
    bool paused = false;
    const u8 cmd = l->host.command(l->host.ctx, ssid, &len, &paused);
    if (paused != l->paused) {
        l->paused = paused;
        Log(l, false, paused ? "Wi-Fi apagado desde el Manager." : "Wi-Fi encendido desde el Manager.");
        Restart(l, nowMs);
        if (paused) WifiUi_Set(WIFI_UI_OFF);
    }
    if (paused) return true;
    switch (cmd) {
        case WIFI_LC_RELOAD:
            if (l->phase != LP_UP && l->phase != LP_JOIN) Restart(l, nowMs);
            break;
        case WIFI_LC_SCAN:
            if (l->phase == LP_SCAN) break;
            l->scanAsked = true;
            Restart(l, nowMs);
            break;
        case WIFI_LC_JOIN:
            memcpy(l->want, ssid, sizeof(l->want));
            l->wantLen = len;
            l->saeOff = false;
            l->saeFails = 0u;
            Restart(l, nowMs);
            break;
        case WIFI_LC_LEAVE:
            l->wantLen = 0u;
            Restart(l, nowMs);
            break;
        default:
            break;
    }
    return false;
}

// Una red mixta con la que WPA3 no termina, sin ser la clave: algunos routers lo
// anuncian y no lo hacen bien. Solo en automatico, y se escribe en el log.
static void NoteSae(WifiLink* l) {
    if (!l->mixedSae || l->core->lastReason == WIFI_REASON_WRONG_KEY || l->joining >= l->ini.count) return;
    const WifiIniNet& n = l->ini.net[l->joining];
    if (n.policy != WIFI_POLICY_AUTO) return;
    if (!IsNet(n, l->saeSsid, l->saeSsidLen)) {
        memcpy(l->saeSsid, n.ssid, sizeof(l->saeSsid));
        l->saeSsidLen = n.ssidLen;
        l->saeFails = 0u;
        l->saeOff = false;
    }
    if (++l->saeFails < SAE_FAILS || l->saeOff) return;
    l->saeOff = true;
    Log(l, true, "WPA3 no termina con esta red mixta: se usa WPA2 hasta reiniciar. Para que nunca baje, fija WPA3 "
        "en la red.");
}

static void StartSearch(WifiLink* l, u32 nowMs) {
    LoadIni(l);
    if (l->ini.count == 0 && l->toldNoIni && !l->scanAsked) {
        l->nextMs = nowMs + INI_RECHECK_MS;
        return;
    }
    l->scanAsked = false;
    const WifiIniNet* hidden = NULL;
    const int want = l->wantLen != 0u ? WifiIni_Find(&l->ini, l->want, l->wantLen) : -1;
    if (want >= 0 && l->ini.net[want].hidden) hidden = &l->ini.net[want];
    for (int k = 0; k < l->ini.count && !hidden; ++k) {
        const int i = (l->hiddenTurn + k) % l->ini.count;
        if (l->ini.net[i].hidden) {
            hidden = &l->ini.net[i];
            l->hiddenTurn = static_cast<u8>((i + 1) % l->ini.count);
        }
    }
    const WifiResult r = WifiCore_StartScan(l->core, hidden ? hidden->ssid : NULL,
                                            hidden ? hidden->ssidLen : static_cast<u8>(0), nowMs);
    if (r != WIFI_OK) {
        Log(l, true, "No se pudo empezar la busqueda de redes (error %d).", static_cast<int>(r));
        Retry(l, nowMs, false);
        return;
    }
    l->phase = LP_SCAN;
    if (l->attempt == 0u) WifiUi_Set(WIFI_UI_SEARCHING);
}

void WifiLink_Tick(WifiLink* l, u32 nowMs) {
    if (Commands(l, nowMs)) return;
    const u8 st = l->core->state;
    switch (l->phase) {
        case LP_WAIT:
            if (st == WIFI_ST_IDLE && Due(nowMs, l->nextMs)) StartSearch(l, nowMs);
            break;
        case LP_SCAN:
            if (st == WIFI_ST_SCANNING) break;
            if (!l->listed) {
                ListNetworks(l);
                l->listed = l->core->table.count != 0;
            }
            {
                WifiLinkEvent e = Event();
                Emit(l, &e, WIFI_LE_SCAN);
            }
            if (l->ini.count != 0) {
                PickAndJoin(l, nowMs);
                break;
            }
            if (!l->toldNoIni) {
                Log(l, true, "%s. Crea wifi.ini junto a config.ini con dos lineas, ssid=NombreDeLaRed y "
                    "password=Clave; se vuelve a leer solo.", l->haveIni ? "wifi.ini no tiene ninguna red"
                                                                         : "No hay wifi.ini");
                l->toldNoIni = true;
            }
            WifiUi_Set(WIFI_UI_NO_NETWORK_SET);
            l->phase = LP_WAIT;
            l->nextMs = nowMs + INI_RECHECK_MS;
            break;
        case LP_JOIN:
            if (st == WIFI_ST_CONNECTED) {
                l->phase = LP_UP;
                l->upMs = nowMs;
                l->dhcpAsked = l->dhcpDone = l->ipSeen = l->ipTold = l->toldNoIp = false;
                WifiUi_Set(WIFI_UI_CONNECTED);
                Log(l, false, "Enlace listo en %u ms; ahora la consola pide direccion (DHCP).",
                    static_cast<unsigned>(nowMs - l->joinMs));
                l->signalMs = nowMs;
                l->saeFails = 0u;
                WifiLinkEvent e = Event();
                e.connectMs = nowMs - l->joinMs;
                e.rssi = l->core->bss.rssi;
                Emit(l, &e, WIFI_LE_JOINED);
            } else if (st == WIFI_ST_IDLE) {
                const u8 why = l->core->lastReason;
                const bool key = why == WIFI_REASON_WRONG_KEY;
                Log(l, true, "No se pudo conectar: %s (codigo %u).", WifiCore_ReasonName(why),
                    static_cast<unsigned>(l->core->lastStatus));
                WifiUi_Set(key ? WIFI_UI_WRONG_KEY : WIFI_UI_RETRYING);
                l->listed = false;
                NoteSae(l);
                WifiLinkEvent e = Event();
                e.reason = why;
                e.detail = l->core->lastStatus;
                e.wrongKey = key;
                Emit(l, &e, WIFI_LE_FAILED);
                // Probar una clave mala sin parar hace que algunos routers bloqueen.
                Retry(l, nowMs, key);
            }
            break;
        default:
            if (st == WIFI_ST_CONNECTED) {
                if (nowMs - l->upMs >= STABLE_MS) l->attempt = 0u;
                if (nowMs - l->signalMs >= SIGNAL_MS) {
                    l->signalMs = nowMs;
                    WifiLinkEvent e = Event();
                    e.rssi = l->core->bss.rssi;
                    Emit(l, &e, WIFI_LE_SIGNAL);
                }
                if (!l->toldNoIp && !l->dhcpDone && !l->ipSeen && nowMs - l->upMs >= NO_IP_MS) {
                    l->toldNoIp = true;
                    Log(l, true, l->dhcpAsked
                        ? "La consola pide direccion y nadie contesta (DHCP): mira el router."
                        : "La consola no ha pedido direccion por el Wi-Fi: puede tener la red el cable "
                          "(net_prefer) o una direccion fija.");
                }
                break;
            }
            ++l->lostLinks;
            Log(l, true, "Conexion perdida: %s (codigo %u).", WifiCore_ReasonName(l->core->lastReason),
                static_cast<unsigned>(l->core->lastStatus));
            WifiUi_Set(WIFI_UI_RETRYING);
            {
                WifiLinkEvent e = Event();
                e.reason = l->core->lastReason;
                e.detail = l->core->lastStatus;
                Emit(l, &e, WIFI_LE_LOST);
            }
            Retry(l, nowMs, false);
            break;
    }
}

// Tipo de mensaje DHCP; 0 si no lo es.
static u8 DhcpType(const u8* eth, u32 len, bool fromConsole, u32* yiaddr) {
    if (len < 14u + 20u + 8u + 240u || WbBe16(eth + 12) != 0x0800u) return 0u;
    const u8* ip = eth + 14;
    const u32 ihl = (ip[0] & 15u) * 4u;
    if ((ip[0] >> 4) != 4u || ihl < 20u || ip[9] != 17u || len < 14u + ihl + 8u + 240u) return 0u;
    const u8* udp = ip + ihl;
    if (WbBe16(udp) != (fromConsole ? 68u : 67u) || WbBe16(udp + 2) != (fromConsole ? 67u : 68u)) return 0u;
    const u8* bootp = udp + 8;
    if (WbBe32(bootp + 236) != 0x63825363u) return 0u;
    *yiaddr = WbBe32(bootp + 16);
    u32 off = static_cast<u32>(bootp - eth) + 240u;
    while (off + 2u <= len && eth[off] != 255u) {
        if (eth[off] == 0u) { ++off; continue; }
        const u32 n = eth[off + 1u];
        if (off + 2u + n > len) break;
        if (eth[off] == 53u && n == 1u) return eth[off + 2u];
        off += 2u + n;
    }
    return 0u;
}

static void Address(WifiLink* l, u32 ip, bool dhcp) {
    WifiLinkEvent e = Event();
    e.ip = ip;
    e.dhcpMs = dhcp ? l->core->nowMs - l->upMs : 0u;
    e.rssi = l->core->bss.rssi;
    Emit(l, &e, WIFI_LE_ADDRESS);
}

void WifiLink_NoteFrame(WifiLink* l, bool fromConsole, const u8* eth, u32 len) {
    if (l->phase != LP_UP || l->dhcpDone || len < 14u) return;
    u32 yiaddr = 0u;
    const u8 type = DhcpType(eth, len, fromConsole, &yiaddr);
    if (fromConsole) {
        if (type != 0u && !l->dhcpAsked) {
            l->dhcpAsked = true;
            Log(l, false, "DHCP: la consola pide direccion.");
        }
        // Direccion fija: el origen de lo que manda la consola.
        if (type == 0u && !l->ipTold && len >= 34u && WbBe16(eth + 12) == 0x0800u && WbBe32(eth + 26) != 0u) {
            l->ipSeen = l->ipTold = true;
            Address(l, WbBe32(eth + 26), false);
        }
        return;
    }
    if (type == 5u) {
        l->dhcpDone = true;
        Log(l, false, "DHCP: la consola tiene direccion.");
        Address(l, yiaddr, true);
    } else if (type == 6u) {
        Log(l, true, "DHCP: el router rechazo la direccion.");
    } else if (type == 0u && WbBe16(eth + 12) == 0x0800u && (eth[0] & 1u) == 0u) {
        l->ipSeen = true;       // direccion fija: ya hay trafico
    }
}
