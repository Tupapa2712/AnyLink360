// SPDX-License-Identifier: GPL-3.0-or-later
#include "wizard_wifi.h"
#include "compact_ui.h"
#include "wizard_ui.h"
#include "wifi_text.h"
#include "../src/wifi/wifi_core.h"
#include "../src/wifi/wifi_frame.h"
#include "../src/wifi/wifi_ui_state.h"
#include <stdio.h>
#include <string.h>

namespace {

const unsigned kPollMs = 500u;
const unsigned kScanMs = 20000u;
const unsigned kSettleMs = 2500u;       // hasta entonces el estado puede ser el de antes
const unsigned kJoinMs = 30000u;
const unsigned kDhcpMs = 20000u;
const unsigned kProbeMs = 25000u;
const int kWeakRssi = -78;

} // namespace

WifiWizAdapter WifiWiz_Adapter(bool attached, bool hasWifi, const AnyLinkWifiInfo* info) {
    if (!attached) return WWA_NO_PLUGIN;
    if (!hasWifi) return WWA_OLD_PLUGIN;
    if (!info) return WWA_STARTING;
    if (!info->enabled) return WWA_OFF;
    if (!info->running) return WWA_RESTART;
    switch (info->ui) {
        case WIFI_UI_NONE:          return info->vid ? WWA_STARTING : WWA_NO_ADAPTER;
        case WIFI_UI_STARTING:      return WWA_STARTING;
        case WIFI_UI_NO_DRIVER:     return WWA_NO_DRIVER;
        case WIFI_UI_FW_MISSING:
        case WIFI_UI_FW_CORRUPT:
        case WIFI_UI_FW_REPAIR:     return WWA_FW;
        case WIFI_UI_ADAPTER_ERROR: return WWA_ERROR;
        case WIFI_UI_LOW_MEMORY:    return WWA_MEMORY;
        default:                    return info->vid ? WWA_READY : WWA_NO_ADAPTER;
    }
}

WifiWizResult WifiWiz_JoinError(const AnyLinkWifiInfo& info, bool atLimit) {
    if (info.vid == 0u || info.ui == WIFI_UI_ADAPTER_ERROR || info.ui == WIFI_UI_NO_DRIVER) return WWR_ADAPTER;
    if (info.ui == WIFI_UI_WRONG_KEY || info.reason == WIFI_REASON_WRONG_KEY) return WWR_KEY;
    if (info.ui == WIFI_UI_SECURITY) return WWR_SECURITY;
    if (!atLimit) return WWR_OK;
    if (info.ui == WIFI_UI_NOT_FOUND) return WWR_SIGNAL;
    switch (info.reason) {
        case WIFI_REASON_AUTH_TIMEOUT:
        case WIFI_REASON_ASSOC_TIMEOUT:
        case WIFI_REASON_BEACON_LOSS:       return WWR_SIGNAL;
        case WIFI_REASON_AUTH_REJECTED:
        case WIFI_REASON_ASSOC_REJECTED:
        case WIFI_REASON_DEAUTH:
        case WIFI_REASON_SAE_FAILED:        return WWR_REJECTED;
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_FAILED:  return WWR_KEY;
        default:                            return WWR_TIMEOUT;
    }
}

WifiWizard::WifiWizard()
    : m_adapter(WWA_NO_PLUGIN), m_step(WW_CHECK), m_result(WWR_OK), m_count(0), m_security(0), m_added(false),
      m_probing(false), m_cursor(0), m_scroll(0), m_now(0), m_pollMs(0), m_stepMs(0), m_scanMs(0), m_scanGen(0),
      m_noticeMs(0), m_probeMs(0), m_notice(MT_COUNT) {
    memset(&m_info, 0, sizeof(m_info));
    memset(&m_req, 0, sizeof(m_req));
}

void WifiWizard::Open(WifiWizHost& host) {
    m_count = 0;
    m_added = false;
    m_probing = false;
    m_scanMs = 0;
    m_notice = MT_COUNT;
    memset(&m_req, 0, sizeof(m_req));
    Poll(host, true);
    Go(WW_CHECK);
}

void WifiWizard::Go(WifiWizStep step) {
    m_step = step;
    m_stepMs = m_now;
    m_cursor = m_scroll = 0;
}

void WifiWizard::Poll(WifiWizHost& host, bool force) {
    m_now = host.NowMs();
    if (m_notice != MT_COUNT && m_now - m_noticeMs > 8000u) m_notice = MT_COUNT;
    if (!force && m_now - m_pollMs < kPollMs) return;
    m_pollMs = m_now;
    const bool attached = host.Attached(), has = attached && host.HasWifi();
    const bool got = has && host.Info(m_info);
    if (!got) memset(&m_info, 0, sizeof(m_info));
    m_adapter = WifiWiz_Adapter(attached, has, got ? &m_info : NULL);
    if (m_step != WW_NETS) return;
    // La lista puede cambiar de orden: el cursor sigue a su red.
    AnyLinkWifiNet at;
    memset(&at, 0, sizeof(at));
    const bool onNet = m_cursor < m_count;
    const int extra = m_cursor - m_count;
    if (onNet) at = m_nets[m_cursor];
    m_count = host.List(ANYLINK_WIFI_LIST_SEEN, m_nets, kNets);
    if (onNet) {
        for (int i = 0; i < m_count; ++i) {
            if (m_nets[i].ssidLen == at.ssidLen && memcmp(m_nets[i].ssid, at.ssid, at.ssidLen) == 0) m_cursor = i;
        }
        if (m_cursor >= m_count + 2) m_cursor = 0;
    } else {
        m_cursor = m_count + extra;
    }
    if (m_scanMs && (m_scanGen != m_info.listGen || m_now - m_scanMs > kScanMs)) m_scanMs = 0;
}

void WifiWizard::Scan(WifiWizHost& host) {
    if (host.Do(ANYLINK_WIFI_DO_SCAN, 0u, &m_req) != ANYLINK_WIFI_R_OK) return;
    m_scanGen = m_info.listGen;
    m_scanMs = m_now | 1u;
}

bool WifiWizard::Target(const unsigned char* ssid, unsigned len) const {
    return len == m_req.ssidLen && len != 0u && memcmp(ssid, m_req.ssid, len) == 0;
}

bool WifiWizard::Known(WifiWizHost& host, const unsigned char* ssid, unsigned len) {
    AnyLinkWifiNet saved[kNets];
    const int n = host.List(ANYLINK_WIFI_LIST_SAVED, saved, kNets);
    for (int i = 0; i < n; ++i) {
        if (saved[i].ssidLen == len && memcmp(saved[i].ssid, ssid, len) == 0) return true;
    }
    return false;
}

void WifiWizard::Discard(WifiWizHost& host) {
    if (!m_added) return;
    host.Do(ANYLINK_WIFI_DO_FORGET, 0u, &m_req);
    m_added = false;
}

void WifiWizard::Join(WifiWizHost& host, unsigned long op) {
    const unsigned r = host.Do(op, 0u, &m_req);
    m_req.passLen = 0;
    m_req.passMode = static_cast<unsigned char>(ANYLINK_WIFI_PASS_KEEP);
    WifiText_Wipe(m_req.pass, sizeof(m_req.pass));
    if (r != ANYLINK_WIFI_R_OK) {
        if (m_step == WW_NETS) m_added = false;     // no se llego a guardar
        else Discard(host);
        m_notice = r == ANYLINK_WIFI_R_FULL ? MT_WIFI_FULL : r == ANYLINK_WIFI_R_BAD_KEY ? MT_WIFI_BAD_PASS : MT_WIFI_FAILED;
        m_noticeMs = m_now;
        Go(WW_NETS);
        return;
    }
    m_notice = MT_COUNT;
    Go(WW_CONNECT);
}

void WifiWizard::Select(WifiWizHost& host, const AnyLinkWifiNet& net) {
    const bool saved = (net.flags & ANYLINK_WIFI_NET_SAVED) != 0u;
    if ((net.flags & ANYLINK_WIFI_NET_USABLE) == 0u) {
        m_notice = WifiText_Blocked(net.block);
        m_noticeMs = m_now;
        return;
    }
    memset(&m_req, 0, sizeof(m_req));
    memcpy(m_req.ssid, net.ssid, sizeof(m_req.ssid));
    m_req.ssidLen = net.ssidLen;
    m_req.policy = net.policy;
    m_req.hidden = (net.flags & ANYLINK_WIFI_NET_HIDDEN) != 0u ? 1u : 0u;
    m_req.autoConnect = !saved || (net.flags & ANYLINK_WIFI_NET_AUTO) != 0u ? 1u : 0u;
    m_security = net.security;
    m_added = !saved;
    if (saved) {
        Join(host, ANYLINK_WIFI_DO_JOIN);
    } else if (net.security == WIFI_NET_OPEN) {
        m_req.passMode = static_cast<unsigned char>(ANYLINK_WIFI_PASS_NONE);
        Join(host, ANYLINK_WIFI_DO_SAVE);
    } else {
        host.AskPassword(m_req, m_security);
    }
}

void WifiWizard::SsidTyped(WifiWizHost& host, const wchar_t* text) {
    if (m_step != WW_NETS) return;
    Poll(host, true);                   // con el teclado abierto el asistente no avanza
    memset(&m_req, 0, sizeof(m_req));
    const int len = WifiText_WideToUtf8(text, m_req.ssid, sizeof(m_req.ssid));
    if (len < 0) {
        m_notice = MT_WIFI_BAD_SSID;
        m_noticeMs = m_now;
        return;
    }
    m_req.ssidLen = static_cast<unsigned char>(len);
    m_req.hidden = 1u;
    m_req.autoConnect = 1u;
    m_security = static_cast<unsigned char>(WIFI_NET_WPA2);
    m_added = !Known(host, m_req.ssid, m_req.ssidLen);
    host.AskPassword(m_req, m_security);
}

void WifiWizard::PassTyped(WifiWizHost& host, const wchar_t* text) {
    if ((m_step != WW_NETS && m_step != WW_RESULT) || !m_req.ssidLen) return;
    Poll(host, true);
    if (m_req.hidden && text[0] == 0) {
        m_req.passMode = static_cast<unsigned char>(ANYLINK_WIFI_PASS_NONE);
    } else if (!WifiText_Password(text, m_security, &m_req)) {
        m_notice = MT_WIFI_BAD_PASS;
        m_noticeMs = m_now;
        return;
    }
    Join(host, ANYLINK_WIFI_DO_SAVE);
}

void WifiWizard::Finish(WifiWizHost& host, WifiWizResult result) {
    if (m_probing) host.ProbeCancel();
    m_probing = false;
    m_result = result;
    Go(WW_RESULT);
}

void WifiWizard::StartTest() {
    m_probing = false;
    m_probeMs = 0;
    Go(WW_TEST);
}

void WifiWizard::Retry(WifiWizHost& host) {
    if (m_result == WWR_KEY && m_security != WIFI_NET_OPEN) {
        host.AskPassword(m_req, m_security);
    } else {
        Join(host, ANYLINK_WIFI_DO_JOIN);
    }
}

void WifiWizard::Leave(WifiWizHost& host) {
    if (m_probing) host.ProbeCancel();
    m_probing = false;
    // Solo una conexion que llego a confirmarse se queda guardada.
    if (m_step == WW_CONNECT || m_step == WW_TEST || (m_step == WW_RESULT && m_result != WWR_OK))
        Discard(host);
    m_added = false;
    WifiText_Wipe(&m_req, sizeof(m_req));
    Go(WW_CHECK);
}

bool WifiWizard::Update(WifiWizHost& host, const PadKeys& k) {
    Poll(host, false);
    if (m_step != WW_CHECK && m_adapter <= WWA_RESTART) {
        Leave(host);
        return true;
    }
    switch (m_step) {
        case WW_CHECK:
            if (k.b) return false;
            if (k.y && m_adapter > WWA_OLD_PLUGIN) host.OpenWifiScreen();
            if (!k.a) break;
            if (m_adapter == WWA_OFF) {
                host.Do(ANYLINK_WIFI_DO_ENABLE, 1u, &m_req);
                Poll(host, true);
            } else if (m_adapter == WWA_RESTART) {
                host.Reboot();
            } else if (m_adapter == WWA_READY) {
                Go(WW_NETS);
                Poll(host, true);
                m_cursor = 0;
                if (m_info.ssidLen == 0u) Scan(host);       // buscar corta la conexion que haya
            }
            break;
        case WW_NETS: {
            if (m_adapter != WWA_READY && m_adapter != WWA_STARTING) {
                Go(WW_CHECK);
                break;
            }
            const int rows = m_count + 2;       // redes, red oculta y buscar
            if (k.up) m_cursor = (m_cursor + rows - 1) % rows;
            if (k.down) m_cursor = (m_cursor + 1) % rows;
            if (k.b) Go(WW_CHECK);
            else if (k.x || (k.a && m_cursor == m_count + 1)) Scan(host);
            else if (k.a && m_cursor == m_count) host.AskSsid();
            else if (k.a && m_cursor < m_count) Select(host, m_nets[m_cursor]);
            break;
        }
        case WW_CONNECT: {
            if (k.b) {
                Discard(host);
                Go(WW_NETS);
                break;
            }
            const unsigned used = m_now - m_stepMs;
            if (used < kSettleMs) break;
            if (m_info.ui == WIFI_UI_CONNECTED && Target(m_info.ssid, m_info.ssidLen)) {
                StartTest();
                break;
            }
            // Conectado a otra red: el estado no habla de la que se pidio.
            const bool other = m_info.ui == WIFI_UI_CONNECTED;
            const WifiWizResult why = other && used < kJoinMs ? WWR_OK : WifiWiz_JoinError(m_info, used >= kJoinMs);
            if (why != WWR_OK) Finish(host, why);
            break;
        }
        case WW_TEST: {
            if (k.b) {
                if (m_probing) host.ProbeCancel();
                m_probing = false;
                Discard(host);
                Go(WW_NETS);
                break;
            }
            if (m_info.ui != WIFI_UI_CONNECTED || !Target(m_info.ssid, m_info.ssidLen)) {
                Finish(host, m_info.vid == 0u ? WWR_ADAPTER : WWR_SIGNAL);
                break;
            }
            const unsigned used = m_now - m_stepMs;
            if (!m_probing) {
                // La direccion que ve el Wi-Fi: solo hay si la consola va por el.
                const bool mine = m_info.ip != 0u && (m_info.ip >> 16) != 0xA9FEu;      // 169.254: sin DHCP
                if (mine) {
                    if (host.ProbeStart()) {
                        m_probing = true;
                        m_probeMs = m_now;
                    }
                } else if (used >= kDhcpMs) {
                    const bool cable = !host.PreferWifi() && m_info.ip == 0u && host.ConsoleHasAddress();
                    Finish(host, cable ? WWR_CABLE : m_info.rssi < kWeakRssi ? WWR_SIGNAL : WWR_DHCP);
                }
                break;
            }
            const NetProbeResult p = host.ProbeState();
            if (p == NETPROBE_OK) Finish(host, WWR_OK);
            else if (p == NETPROBE_DNS) Finish(host, WWR_DNS);
            else if (p == NETPROBE_PORTAL) Finish(host, WWR_PORTAL);
            else if (p == NETPROBE_NOREPLY || m_now - m_probeMs >= kProbeMs) Finish(host, WWR_NOREPLY);
            break;
        }
        case WW_RESULT:
            if (m_result == WWR_OK) {
                if (k.a || k.b) {
                    m_added = false;
                    return false;
                }
            } else if (WifiWiz_Joined(m_result)) {
                if (k.a) {                  // quedarse con la red
                    m_added = false;
                    return false;
                }
                if (k.x) {
                    StartTest();
                } else if (k.b) {
                    Discard(host);
                    Go(WW_NETS);
                }
            } else if (k.a) {
                Retry(host);
            } else if (k.b) {
                Discard(host);
                Go(WW_NETS);
            }
            break;
    }
    return true;
}

ManagerText WifiWizard::Prompt(char b) const {
    switch (b) {
        case 'A':
            if (m_step == WW_CHECK) return m_adapter == WWA_OFF ? MT_WZ_W_ENABLE : m_adapter == WWA_RESTART ? MT_INST_REBOOT
                                           : m_adapter == WWA_READY ? MT_WZ_CONTINUE : MT_COUNT;
            if (m_step == WW_NETS) return MT_PROMPT_SELECT;
            if (m_step != WW_RESULT) return MT_COUNT;
            return m_result == WWR_OK ? MT_WZ_FINISH : WifiWiz_Joined(m_result) ? MT_WZ_W_KEEP : MT_WZ_RETRY;
        case 'B':
            if (m_step == WW_CONNECT || m_step == WW_TEST) return MT_CANCEL;
            if (m_step == WW_RESULT && m_result != WWR_OK && WifiWiz_Joined(m_result) && m_added) return MT_WZ_W_DISCARD;
            return MT_PROMPT_BACK;
        case 'X':
            if (m_step == WW_NETS) return MT_REFRESH;
            return m_step == WW_RESULT && m_result != WWR_OK && WifiWiz_Joined(m_result) ? MT_WZ_RETRY : MT_COUNT;
        case 'Y':
            return m_step == WW_CHECK && m_adapter > WWA_OLD_PLUGIN ? MT_WZ_W_SCREEN : MT_COUNT;
        default:
            return MT_COUNT;
    }
}

void WifiWizard::Draw(XboxClassicRenderer& r, const PadSkin& k, WifiWizHost& host,
                      float x, float y, float w, float h) {
    static const ManagerText kStepName[5] = { MT_WZ_S_ADAPTER, MT_WZ_S_NETWORK, MT_WZ_S_CONNECT, MT_WZ_S_TEST, MT_WZ_S_DONE };
    float cy = wizui::Header(r, k, x, y, w, m_step + 1, 5, kStepName[m_step]);
    const float lh = wizui::Line(r), bottom = y + h;
    char buf[640], name[33];
    buf[0] = '\0';
    WifiText_Ssid(m_req.ssid, m_req.ssidLen, name, sizeof(name));

    if (m_step == WW_CHECK) {
        ManagerText t = MT_WZ_W_STARTING;
        D3DCOLOR col = wizui::kWarn;
        switch (m_adapter) {
            case WWA_NO_PLUGIN:  t = MT_WZ_NO_PLUGIN; col = wizui::kBad; break;
            case WWA_OLD_PLUGIN: t = MT_WIFI_OLD_PLUGIN; col = wizui::kBad; break;
            case WWA_OFF:        t = MT_WZ_W_OFF; col = k.textLight; break;
            case WWA_RESTART:    t = MT_WZ_W_RESTART; break;
            case WWA_NO_ADAPTER: t = MT_WZ_W_NO_ADAPTER; col = wizui::kBad; break;
            case WWA_NO_DRIVER:  t = MT_WZ_W_NO_DRIVER; col = wizui::kBad; break;
            case WWA_FW:         t = MT_WZ_W_FW; col = wizui::kBad; break;
            case WWA_ERROR:      t = MT_WZ_W_ERROR; col = wizui::kBad; break;
            case WWA_MEMORY:     t = MT_WZ_W_MEMORY; col = wizui::kBad; break;
            case WWA_READY:      col = wizui::kGood; break;
            default:             break;
        }
        if (m_adapter == WWA_READY) {
            _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_W_READY), static_cast<unsigned>(m_info.vid),
                      static_cast<unsigned>(m_info.pid), WifiText_Driver(m_info.driver));
            buf[sizeof(buf) - 1u] = '\0';
            cy = wizui::Text(r, x, cy, w, col, buf, 4);
        } else {
            cy = wizui::Text(r, x, cy, w, col, MText(t), 8);
        }
        if (m_adapter > WWA_OLD_PLUGIN) {
            wizui::Text(r, x, cy, w, k.textDim, MText(host.PreferWifi() ? MT_WZ_W_PREFER_WIFI : MT_WZ_W_PREFER_CABLE), 4);
        }
        return;
    }

    if (m_step == WW_NETS) {
        cy = wizui::Text(r, x, cy, w, m_notice != MT_COUNT ? wizui::kWarn : k.textDim,
                         MText(m_notice != MT_COUNT ? m_notice : m_scanMs ? MT_WIFI_SCANNING :
                               m_count == 0 ? MT_WIFI_EMPTY : m_info.ssidLen ? MT_WIFI_SCAN_HINT : MT_WZ_W_PICK), 3);
        const float step = lh * 1.45f;
        const int rows = m_count + 2, visible = step > 0.0f ? static_cast<int>((bottom - cy) / step) : 1;
        m_scroll = wizui::Scroll(m_cursor, rows, visible, m_scroll);
        CompactFlow::Get().SetList(m_scroll, rows);
        for (int i = m_scroll; i < rows && i < m_scroll + visible; ++i) {
            const float ry = cy + step * (i - m_scroll);
            if (i >= m_count) {
                wizui::Row(r, k, x, ry, w, step * 0.9f, MText(i == m_count ? MT_WIFI_HIDDEN : MT_WIFI_SCAN), "", i == m_cursor);
                continue;
            }
            const AnyLinkWifiNet& net = m_nets[i];
            char ssid[33], left[48], right[96];
            WifiText_Ssid(net.ssid, net.ssidLen, ssid, sizeof(ssid));
            _snprintf(left, sizeof(left) - 1u, "%s%s", (net.flags & ANYLINK_WIFI_NET_CURRENT) != 0u ? "* " :
                      (net.flags & ANYLINK_WIFI_NET_SAVED) != 0u ? "+ " : "", ssid);
            left[sizeof(left) - 1u] = '\0';
            _snprintf(right, sizeof(right) - 1u, "%s %s %s", WifiText_Band(net.bands), WifiText_Security(net.security),
                      net.channel ? WifiText_Bars(net.rssi) : "-");
            right[sizeof(right) - 1u] = '\0';
            wizui::Row(r, k, x, ry, w, step * 0.9f, left, right, i == m_cursor);
        }
        return;
    }

    if (m_step == WW_CONNECT || m_step == WW_TEST) {
        _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_W_JOINING), name);
        buf[sizeof(buf) - 1u] = '\0';
        cy = wizui::Text(r, x, cy, w, m_step == WW_TEST ? wizui::kGood : k.textLight, buf, 3);
        if (m_step == WW_TEST) cy = wizui::Text(r, x, cy, w, k.textLight, MText(MT_WZ_W_TESTING), 4);
        _snprintf(buf, sizeof(buf) - 1u, "%u s", (m_now - m_stepMs) / 1000u);
        buf[sizeof(buf) - 1u] = '\0';
        paddraw::Put(r, x + w * 0.5f, cy + lh, w, wizui::Scale(r) * 2.2f, 1.0f, k.limeTop, buf, TEXT_ALIGN_CENTER);
        return;
    }

    static const ManagerText kResult[12] = {
        MT_WZ_W_OK, MT_WZ_W_CABLE, MT_WZ_W_DNS, MT_WZ_W_NOREPLY, MT_WZ_W_PORTAL, MT_WZ_W_KEY, MT_WZ_W_SIGNAL,
        MT_WIFI_SECURITY, MT_WZ_W_REJECTED, MT_WZ_W_DHCP, MT_WZ_W_LOST, MT_WZ_W_TIMEOUT
    };
    paddraw::Put(r, x, cy, w, wizui::Scale(r), 1.0f, k.textDim, name);
    cy += lh * 1.3f;
    const D3DCOLOR col = m_result == WWR_OK ? wizui::kGood : WifiWiz_Joined(m_result) ? wizui::kWarn : wizui::kBad;
    if (m_result == WWR_REJECTED) {
        _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_W_REJECTED), static_cast<unsigned>(m_info.detail));
        buf[sizeof(buf) - 1u] = '\0';
        cy = wizui::Text(r, x, cy, w, col, buf, 8);
    } else {
        cy = wizui::Text(r, x, cy, w, col, MText(kResult[m_result]), 8);
    }
    if (m_notice != MT_COUNT) wizui::Text(r, x, cy, w, wizui::kWarn, MText(m_notice), 3);
}
