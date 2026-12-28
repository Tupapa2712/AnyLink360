// SPDX-License-Identifier: GPL-3.0-or-later
#include "wizard_bt.h"
#include "compact_ui.h"
#include "wizard_ui.h"
#include "bt_status_label.h"
#include <stdio.h>
#include <string.h>

namespace {

const unsigned kPollMs = 250u;
const unsigned kSearchMs = 35000u;          // Inquiry, segunda pasada y nombres
const unsigned kSearchStartMs = 6000u;      // si no empieza en esto, no va a empezar
const unsigned kWaitMs = 60000u;            // mandos que se conectan solos
const unsigned kConnectMs = 30000u;
const unsigned kHoldMs = 1000u;
const unsigned kLostMs = 3000u;
const unsigned kStopMs = 4000u;

bool Has(const char* text, const char* part) {
    for (; *text; ++text) {
        int i = 0;
        while (part[i] && text[i] && (text[i] | 0x20) == (part[i] | 0x20)) ++i;
        if (!part[i]) return true;
    }
    return false;
}

bool Audio(const AnyLinkIpcDevice& d) { return d.isAudioDevice != 0u || d.deviceKind == 1u; }

const char* TypeName(int t) {
    switch (t) {
        case BTT_DS4:    return PadArt_Name(PAD_ART_PS4);
        case BTT_DS5:    return PadArt_Name(PAD_ART_PS5);
        case BTT_SWITCH: return PadArt_Name(PAD_ART_SWITCH_PRO);
        case BTT_JOYCON: return PadArt_Name(PAD_ART_JOYCON);
        case BTT_WII:    return MText(MT_WZ_T_WII);
        case BTT_XBOX:   return PadArt_Name(PAD_ART_XBOXONE);
        case BTT_DS3:    return "PLAYSTATION 3";
        case BTT_8BITDO: return "8BITDO";
        case BTT_OTHER:  return MText(MT_WZ_T_OTHER);
        default:         return MText(MT_WZ_T_CABLE);
    }
}

ManagerText HowText(BtWizType t) {
    static const ManagerText k[BTT_COUNT] = {
        MT_WZ_HOW_DS4, MT_WZ_HOW_DS5, MT_WZ_HOW_SWITCH, MT_WZ_HOW_JOYCON, MT_WZ_HOW_WII, MT_WZ_HOW_XBOX,
        MT_WZ_HOW_DS3, MT_WZ_HOW_8BITDO, MT_WZ_HOW_OTHER, MT_WZ_HOW_CABLE
    };
    return k[t < BTT_COUNT ? t : BTT_OTHER];
}

} // namespace

BtWizAdapter BtWiz_Adapter(const AnyLinkIpcStatus* st) {
    if (!st) return BTA_NO_PLUGIN;
    const bool diag = st->btDiagValid != 0u;
    if (ManagerBt_AicFirmware(diag, st->dongleConnected != 0u, st->btDiagFamily, st->btDiagStatusText) != BT_AIC_FW_NONE)
        return BTA_FW_AIC;
    if (!st->dongleConnected) return BTA_NO_DONGLE;
    if (ManagerBt_FirmwareMissing(diag, st->hciReady != 0u, st->btDiagFirmwareState, st->btDiagStatusText))
        return BTA_FW_MISSING;
    if (!st->hciReady) return diag && st->btDiagFirmwareState == 4u ? BTA_FW_FAILED : BTA_LOADING;
    if (st->streamActive || st->scoConnected) return BTA_AUDIO;
    return st->isScanning ? BTA_SEARCHING : BTA_READY;
}

bool BtWiz_Scans(BtWizType t) { return t != BTT_XBOX && t != BTT_DS3 && t != BTT_CABLE; }

bool BtWiz_Matches(BtWizType t, const char* name) {
    switch (t) {
        case BTT_DS4:    // anuncia un nombre generico que tambien llevan otros
            return Has(name, "dualshock") || (Has(name, "wireless") && Has(name, "controller") &&
                                              !Has(name, "dualsense") && !Has(name, "xbox"));
        case BTT_DS5:    return Has(name, "dualsense");
        case BTT_SWITCH: return Has(name, "pro") && Has(name, "controller") && !Has(name, "8bitdo");
        case BTT_JOYCON: return Has(name, "joy-con");
        case BTT_WII:    return Has(name, "rvl-cnt") || Has(name, "wii");
        case BTT_XBOX:   return Has(name, "xbox");
        case BTT_DS3:    return Has(name, "playstation") || Has(name, "sixaxis");
        case BTT_8BITDO: return Has(name, "8bitdo");
        default:         return false;
    }
}

unsigned BtWiz_Highlight(BtWizType t) {
    switch (t) {
        case BTT_DS4: case BTT_DS5:  return 0x0400u | 0x0020u;      // PS y SHARE / CREATE
        case BTT_DS3: case BTT_XBOX: return 0x0400u;                // PS / Xbox
        case BTT_8BITDO:             return 0x0010u;                // START
        default:                     return 0u;                     // el boton no sale en el dibujo
    }
}

PadArtId BtWiz_Art(BtWizType t) {
    static const PadArtId k[BTT_COUNT] = {
        PAD_ART_PS4, PAD_ART_PS5, PAD_ART_SWITCH_PRO, PAD_ART_JOYCON, PAD_ART_WIIMOTE, PAD_ART_XBOXONE,
        PAD_ART_PS3, PAD_ART_RETRO, PAD_ART_GENERIC, PAD_ART_XBOX360
    };
    return k[t < BTT_COUNT ? t : BTT_OTHER];
}

BtWizard::BtWizard()
    : m_online(false), m_adapter(BTA_NO_PLUGIN), m_step(BTW_ADAPTER), m_back(BTW_ADAPTER), m_type(BTT_DS4),
      m_fail(BTF_NONE_FOUND), m_cursor(0), m_scroll(0), m_now(0), m_pollMs(0), m_stepMs(0), m_stopUntil(0),
      m_holdMs(0), m_padMs(0), m_lostMs(0), m_linkMs(0), m_seenScan(false), m_wasSaved(false), m_saved(false), m_holdArmed(false),
      m_found(0), m_baseCount(0), m_savedBeforeCount(0), m_linkedBeforeCount(0), m_havePad(false), m_player(0) {
    memset(&m_st, 0, sizeof(m_st));
    memset(&m_target, 0, sizeof(m_target));
    memset(&m_pad, 0, sizeof(m_pad));
}

void BtWizard::Open(BtWizHost& host) {
    m_step = BTW_ADAPTER;
    m_cursor = m_scroll = 0;
    m_type = BTT_DS4;
    m_found = 0;
    Poll(host, true);
}

void BtWizard::Poll(BtWizHost& host, bool force) {
    m_now = host.NowMs();
    if (!force && m_now - m_pollMs < kPollMs) return;
    m_pollMs = m_now;
    m_online = host.Status(m_st);
    if (!m_online) memset(&m_st, 0, sizeof(m_st));
    if (m_st.deviceCount > ANYLINK_IPC_MAX_DEVICES) m_st.deviceCount = ANYLINK_IPC_MAX_DEVICES;
    m_adapter = BtWiz_Adapter(m_online ? &m_st : NULL);
}

void BtWizard::Go(BtWizStep step) {
    m_step = step;
    m_stepMs = m_now;
    m_cursor = m_scroll = 0;
}

int BtWizard::ReadPads(BtWizHost& host, PadKey* out) {
    int n = 0;
    unsigned count = 1u;
    for (unsigned i = 0; i < count && n < MAX_PADS; ++i) {
        AnyLinkPadMapInfo& q = paddraw::g_io;
        if (!host.Pads().QueryPad(static_cast<int>(i), 0u, q)) break;
        count = q.count;
        if (i >= count) break;
        if (q.transport != 2u && q.transport != 3u) continue;      // solo Bluetooth
        const PadKey k = { q.transport, q.vid, q.pid, q.tag, q.player };
        out[n++] = k;
    }
    return n;
}

// Un mando Bluetooth que no estaba al empezar. Dos iguales se cuentan por separado.
bool BtWizard::NewPad(BtWizHost& host, PadKey& out) {
    PadKey now[MAX_PADS];
    const int n = ReadPads(host, now);
    bool used[MAX_PADS] = { false };
    for (int i = 0; i < n; ++i) {
        int j = 0;
        while (j < m_baseCount && (used[j] || m_base[j].transport != now[i].transport || m_base[j].vid != now[i].vid ||
                                   m_base[j].pid != now[i].pid || m_base[j].tag != now[i].tag)) ++j;
        if (j == m_baseCount) {
            out = now[i];
            return true;
        }
        used[j] = true;
    }
    return false;
}

const AnyLinkIpcDevice* BtWizard::Device(const char* mac) const {
    for (unsigned i = 0; i < m_st.deviceCount; ++i) {
        if (_stricmp(m_st.devices[i].macStr, mac) == 0) return &m_st.devices[i];
    }
    return NULL;
}

// Un mando que se ha conectado desde que se eligio el tipo.
const AnyLinkIpcDevice* BtWizard::NewLink() const {
    for (unsigned i = 0; i < m_st.deviceCount; ++i) {
        const AnyLinkIpcDevice& d = m_st.devices[i];
        if (!d.isConnected || Audio(d) || d.deviceKind > 2u) continue;
        int j = 0;
        while (j < m_linkedBeforeCount && _stricmp(m_linkedBefore[j], d.macStr) != 0) ++j;
        if (j == m_linkedBeforeCount) return &d;
    }
    return NULL;
}

void BtWizard::StartSearch(BtWizHost& host) {
    m_stopUntil = 0;
    m_seenScan = false;
    m_found = 0;
    Go(BTW_SEARCH);
    if (BtWiz_Scans(m_type)) host.Scan(true);
}

void BtWizard::StopSearch(BtWizHost& host) {
    if (!BtWiz_Scans(m_type)) return;
    host.Scan(false);
    // La busqueda puede no haber empezado aun: se insiste un rato.
    m_stopUntil = (m_now + kStopMs) | 1u;
}

void BtWizard::Tick(BtWizHost& host) {
    if (!m_stopUntil) return;
    Poll(host, false);
    if (static_cast<int>(m_now - m_stopUntil) >= 0) m_stopUntil = 0;
    else if (m_st.isScanning) host.Scan(false);
}

// Lo encontrado: lo nuevo antes que lo ya emparejado, y el tipo elegido primero.
void BtWizard::BuildList() {
    m_found = 0;
    for (int pass = 0; pass < 4; ++pass) {
        for (unsigned i = 0; i < m_st.deviceCount && m_found < ANYLINK_IPC_MAX_DEVICES; ++i) {
            const AnyLinkIpcDevice& d = m_st.devices[i];
            if (d.isConnected || Audio(d)) continue;
            if (m_type != BTT_OTHER && d.deviceKind > 2u) continue;
            const bool match = BtWiz_Matches(m_type, d.name);
            const int rank = (match ? 0 : 2) + (d.isSaved ? 1 : 0);
            // Un emparejado de otro tipo no es lo que se busca.
            if (rank == 3 && m_type != BTT_OTHER) continue;
            if (rank == pass) m_list[m_found++] = d;
        }
    }
}

void BtWizard::BuildOld() {
    m_found = 0;
    for (unsigned i = 0; i < m_st.deviceCount && m_found < ANYLINK_IPC_MAX_DEVICES; ++i) {
        if (m_st.devices[i].isSaved && !Audio(m_st.devices[i])) m_list[m_found++] = m_st.devices[i];
    }
}

void BtWizard::Failed(BtWizFail why) {
    m_fail = why;
    Go(BTW_HELP);
}

void BtWizard::EndSearch(BtWizHost& host) {
    StopSearch(host);
    Poll(host, true);
    BuildList();
    if (m_found == 0) Failed(BTF_NONE_FOUND);
    else Go(BTW_PICK);
}

void BtWizard::StartConnect(BtWizHost& host, const AnyLinkIpcDevice& dev) {
    m_target = dev;
    m_wasSaved = dev.isSaved != 0u;
    m_padMs = 0;
    Go(BTW_CONNECT);
    if (!host.Connect(m_target.macStr)) {
        Abort(host);
        Failed(BTF_CONNECT);
    }
}

// Lo que se empezo y no llego a conectar no queda ni conectado ni emparejado.
void BtWizard::Abort(BtWizHost& host) {
    host.Disconnect(m_target.macStr);
    if (!m_wasSaved) host.Forget(m_target.macStr);
    Poll(host, true);
}

void BtWizard::StartTest(BtWizHost& host, const PadKey& pad) {
    m_pad = pad;
    m_havePad = pad.transport != 0u;
    m_player = pad.player < 4u ? static_cast<int>(pad.player) : 0;
    m_tester.Open();
    m_holdMs = 0;
    m_holdArmed = false;
    m_padMs = m_now;
    m_lostMs = 0;
    Go(BTW_TEST);
    m_tester.Update(host.Pads(), m_player);
}

void BtWizard::Done(BtWizHost& host) {
    host.Save();
    Poll(host, true);
    m_saved = false;
    if (m_target.macStr[0]) {
        const AnyLinkIpcDevice* d = Device(m_target.macStr);
        m_saved = d && d->isSaved;
    } else {
        // Se conecto solo: emparejado si hay uno guardado que antes no estaba.
        for (unsigned i = 0; i < m_st.deviceCount && !m_saved; ++i) {
            if (!m_st.devices[i].isSaved) continue;
            int j = 0;
            while (j < m_savedBeforeCount && _stricmp(m_savedBefore[j], m_st.devices[i].macStr) != 0) ++j;
            m_saved = j == m_savedBeforeCount;
        }
    }
    Go(BTW_DONE);
}

void BtWizard::Leave(BtWizHost& host) {
    if (m_step == BTW_SEARCH) StopSearch(host);
    if (m_step == BTW_CONNECT) Abort(host);
    Go(BTW_ADAPTER);
}

int BtWizard::Seconds() const {
    const unsigned total = m_step == BTW_CONNECT ? kConnectMs : BtWiz_Scans(m_type) ? kSearchMs : kWaitMs;
    const unsigned used = m_now - m_stepMs;
    return used >= total ? 0 : static_cast<int>((total - used + 999u) / 1000u);
}

bool BtWizard::Update(BtWizHost& host, const PadKeys& k) {
    Poll(host, false);
    // El adaptador se ha ido o ha dejado de estar listo.
    if (m_step != BTW_ADAPTER && m_step != BTW_CABLE && m_step != BTW_TEST && m_step != BTW_DONE &&
        m_adapter < BTA_AUDIO) {
        Leave(host);
        return true;
    }
    switch (m_step) {
        case BTW_ADAPTER:
            if (k.b) return false;
            if (k.a && m_adapter == BTA_READY) Go(BTW_TYPE);
            else if (k.x && m_adapter == BTA_AUDIO) host.DisconnectAudio();
            break;
        case BTW_TYPE:
            if (k.up) m_cursor = (m_cursor + BTT_COUNT - 1) % BTT_COUNT;
            if (k.down) m_cursor = (m_cursor + 1) % BTT_COUNT;
            if (k.b) return false;
            if (k.a) {
                m_type = static_cast<BtWizType>(m_cursor);
                if (m_type == BTT_CABLE) {
                    Go(BTW_CABLE);
                    break;
                }
                // Lo que ya estaba antes de poner el mando nuevo.
                m_baseCount = ReadPads(host, m_base);
                m_savedBeforeCount = m_linkedBeforeCount = 0;
                m_linkMs = 0;
                for (unsigned i = 0; i < m_st.deviceCount; ++i) {
                    if (m_st.devices[i].isSaved) {
                        memcpy(m_savedBefore[m_savedBeforeCount], m_st.devices[i].macStr, 18);
                        m_savedBefore[m_savedBeforeCount++][17] = '\0';
                    }
                    if (m_st.devices[i].isConnected) {
                        memcpy(m_linkedBefore[m_linkedBeforeCount], m_st.devices[i].macStr, 18);
                        m_linkedBefore[m_linkedBeforeCount++][17] = '\0';
                    }
                }
                memset(&m_target, 0, sizeof(m_target));
                m_padMs = m_now;
                Go(BTW_HOWTO);
            }
            break;
        case BTW_CABLE:
            if (k.a || k.b) {
                Go(BTW_TYPE);
                m_cursor = BTT_CABLE;
            }
            break;
        case BTW_HOWTO:
        case BTW_SEARCH: {
            if (k.b) {
                if (m_step == BTW_SEARCH) {
                    StopSearch(host);
                    Go(BTW_HOWTO);
                } else {
                    Go(BTW_TYPE);
                    m_cursor = m_type;
                }
                break;
            }
            if (m_step == BTW_HOWTO && k.a) {
                if (BtWiz_Scans(m_type) && m_adapter == BTA_AUDIO) Go(BTW_ADAPTER);
                else StartSearch(host);
                break;
            }
            // Un mando que se conecta solo (ya emparejado, Xbox o PS3) ya vale.
            if (m_now - m_padMs >= 500u) {
                m_padMs = m_now;
                PadKey pad;
                if (NewPad(host, pad)) {
                    if (m_step == BTW_SEARCH) StopSearch(host);
                    StartTest(host, pad);
                    break;
                }
            }
            // Conectado segun el adaptador pero sin mandar nada aun: se le da un momento.
            const AnyLinkIpcDevice* in = NewLink();
            if (!in) {
                m_linkMs = 0;
            } else if (!m_linkMs) {
                m_linkMs = m_now | 1u;
            } else if (m_now - m_linkMs >= 3000u) {
                const PadKey none = { 0u, 0u, 0u, 0u, 0u };
                m_target = *in;
                m_wasSaved = true;
                if (m_step == BTW_SEARCH) StopSearch(host);
                StartTest(host, none);
                break;
            }
            if (m_step != BTW_SEARCH) break;
            const unsigned used = m_now - m_stepMs;
            if (!BtWiz_Scans(m_type)) {
                if (used >= kWaitMs) Failed(BTF_NONE_FOUND);
                break;
            }
            if (m_st.isScanning) m_seenScan = true;
            if (used >= kSearchMs || (m_seenScan && !m_st.isScanning) || (!m_seenScan && used >= kSearchStartMs))
                EndSearch(host);
            break;
        }
        case BTW_PICK:
            if (k.up && m_found) m_cursor = (m_cursor + m_found - 1) % m_found;
            if (k.down && m_found) m_cursor = (m_cursor + 1) % m_found;
            if (k.b) Go(BTW_HOWTO);
            else if (k.x) StartSearch(host);
            else if (k.a && m_cursor < m_found) StartConnect(host, m_list[m_cursor]);
            else if (k.y && m_cursor < m_found && m_list[m_cursor].isSaved) {
                m_target = m_list[m_cursor];
                m_back = BTW_PICK;
                const int at = m_cursor;
                Go(BTW_CONFIRM);
                m_cursor = at;
            }
            break;
        case BTW_CONNECT: {
            if (k.b) {
                Abort(host);
                BuildList();
                Go(m_found ? BTW_PICK : BTW_HOWTO);
                break;
            }
            PadKey pad = { 0u, 0u, 0u, 0u, 0u };
            const AnyLinkIpcDevice* d = Device(m_target.macStr);
            const bool linked = d && d->isConnected;
            if (NewPad(host, pad)) {
                StartTest(host, pad);
            } else if (linked) {
                if (m_target.deviceKind > 2u) Done(host);           // teclado o raton
                else if (!m_padMs) m_padMs = m_now | 1u;
                else if (m_now - m_padMs >= 3000u) StartTest(host, pad);
            } else if (m_now - m_stepMs >= kConnectMs) {
                Abort(host);
                Failed(BTF_CONNECT);
            }
            break;
        }
        case BTW_TEST: {
            m_tester.Update(host.Pads(), m_player);
            const bool b = (host.Held() & 0x2000u) != 0u;
            if (!b) {
                m_holdArmed = true;
                m_holdMs = 0;
            } else if (m_holdArmed) {
                if (!m_holdMs) m_holdMs = m_now | 1u;
                else if (m_now - m_holdMs >= kHoldMs) {
                    Done(host);
                    break;
                }
            }
            if (m_havePad && m_now - m_padMs >= 500u) {
                m_padMs = m_now;
                PadKey now[MAX_PADS];
                const int n = ReadPads(host, now);
                int i = 0;
                while (i < n && (now[i].transport != m_pad.transport || now[i].vid != m_pad.vid ||
                                 now[i].pid != m_pad.pid || now[i].tag != m_pad.tag)) ++i;
                if (i < n) {
                    m_lostMs = 0;
                    if (now[i].player < 4u) m_player = static_cast<int>(now[i].player);
                } else if (!m_lostMs) {
                    m_lostMs = m_now | 1u;
                } else if (m_now - m_lostMs >= kLostMs) {
                    Failed(BTF_LOST);
                }
            }
            break;
        }
        case BTW_DONE:
            if (k.b) return false;
            if (k.a) Go(BTW_TYPE);
            break;
        case BTW_HELP:
            if (k.a) Go(BTW_HOWTO);
            else if (k.b) {
                Go(BTW_TYPE);
                m_cursor = m_type;
            } else if (k.y) {
                BuildOld();
                Go(BTW_OLD);
            }
            break;
        case BTW_OLD:
            if (k.up && m_found) m_cursor = (m_cursor + m_found - 1) % m_found;
            if (k.down && m_found) m_cursor = (m_cursor + 1) % m_found;
            if (k.b) Go(BTW_HELP);
            else if (k.a && m_cursor < m_found) {
                m_target = m_list[m_cursor];
                m_back = BTW_OLD;
                const int at = m_cursor;
                Go(BTW_CONFIRM);
                m_cursor = at;
            }
            break;
        case BTW_CONFIRM:
            if (k.a || k.b) {
                if (k.a) {
                    host.Forget(m_target.macStr);
                    Poll(host, true);
                }
                if (m_back == BTW_PICK) {
                    BuildList();
                    Go(m_found ? BTW_PICK : BTW_HOWTO);
                } else {
                    BuildOld();
                    Go(BTW_OLD);
                }
            }
            break;
    }
    return true;
}

ManagerText BtWizard::Prompt(char b) const {
    switch (b) {
        case 'A':
            if (m_step == BTW_ADAPTER) return m_adapter == BTA_READY ? MT_WZ_CONTINUE : MT_COUNT;
            if (m_step == BTW_TYPE || m_step == BTW_OLD) return MT_PROMPT_SELECT;
            if (m_step == BTW_PICK) return MT_PROMPT_CONNECT;
            if (m_step == BTW_HOWTO) return MT_WZ_CONTINUE;
            if (m_step == BTW_DONE) return MT_WZ_BT_AGAIN;
            if (m_step == BTW_HELP) return MT_WZ_RETRY;
            if (m_step == BTW_CONFIRM) return MT_WZ_BT_DELETE;
            return MT_COUNT;
        case 'B':
            if (m_step == BTW_TEST) return MT_COUNT;
            return m_step == BTW_SEARCH || m_step == BTW_CONNECT || m_step == BTW_CONFIRM ? MT_CANCEL : MT_PROMPT_BACK;
        case 'X':
            if (m_step == BTW_ADAPTER && m_adapter == BTA_AUDIO) return MT_PROMPT_DISCONNECT;
            return m_step == BTW_PICK ? MT_REFRESH : MT_COUNT;
        case 'Y':
            if (m_step == BTW_HELP) return MT_WZ_BT_OLD;
            return m_step == BTW_PICK && m_cursor < m_found && m_list[m_cursor].isSaved ? MT_PROMPT_FORGET : MT_COUNT;
        default:
            return MT_COUNT;
    }
}

void BtWizard::Draw(XboxClassicRenderer& r, PadView& view, const PadSkin& k, BtWizHost& host,
                    float x, float y, float w, float h, float timeSec) {
    static const ManagerText kStepName[12] = {
        MT_WZ_S_ADAPTER, MT_WZ_S_TYPE, MT_WZ_S_HOWTO, MT_WZ_S_SEARCH, MT_WZ_S_PICK, MT_WZ_S_CONNECT, MT_WZ_S_TEST,
        MT_WZ_S_DONE, MT_WZ_S_HELP, MT_WZ_S_HELP, MT_WZ_S_HELP, MT_WZ_S_TYPE
    };
    static const int kStepNo[12] = { 1, 2, 3, 4, 5, 5, 6, 7, 5, 5, 5, 2 };
    float cy = wizui::Header(r, k, x, y, w, kStepNo[m_step], 7, kStepName[m_step]);
    const float lh = wizui::Line(r);
    const float bottom = y + h;
    char buf[640];
    buf[0] = '\0';
    CompactFlow& flow = CompactFlow::Get();

    if (m_step == BTW_ADAPTER) {
        D3DCOLOR col = wizui::kWarn;
        const char* file = m_st.btDiagFirmwareFile[0] ? m_st.btDiagFirmwareFile : "-";
        switch (m_adapter) {
            case BTA_NO_PLUGIN:  _snprintf(buf, sizeof(buf) - 1u, "%s", MText(MT_WZ_NO_PLUGIN)); col = wizui::kBad; break;
            case BTA_NO_DONGLE:  _snprintf(buf, sizeof(buf) - 1u, "%s", MText(MT_WZ_BT_NONE)); col = wizui::kBad; break;
            case BTA_FW_MISSING: _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_BT_FW), file); col = wizui::kBad; break;
            case BTA_FW_AIC:     _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_BT_FW_AIC), file); col = wizui::kBad; break;
            case BTA_FW_FAILED:  _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_BT_FW_FAIL), file); col = wizui::kBad; break;
            case BTA_LOADING:    _snprintf(buf, sizeof(buf) - 1u, "%s", MText(MT_WZ_BT_LOADING)); break;
            case BTA_AUDIO:      _snprintf(buf, sizeof(buf) - 1u, "%s", MText(MT_WZ_BT_AUDIO)); break;
            case BTA_SEARCHING:  _snprintf(buf, sizeof(buf) - 1u, "%s", MText(MT_WZ_BT_BUSY)); break;
            default:             _snprintf(buf, sizeof(buf) - 1u, "%s", MText(MT_WZ_BT_READY)); col = wizui::kGood; break;
        }
        buf[sizeof(buf) - 1u] = '\0';
        cy = wizui::Text(r, x, cy, w, col, buf, 8);
        if (m_online && m_st.dongleConnected) {
            _snprintf(buf, sizeof(buf) - 1u, "%s (%04X:%04X)", m_st.adapterName[0] ? m_st.adapterName : "Bluetooth",
                      static_cast<unsigned>(m_st.vendorId), static_cast<unsigned>(m_st.productId));
            buf[sizeof(buf) - 1u] = '\0';
            paddraw::Put(r, x, cy, w, wizui::Scale(r), 1.0f, k.textDim, buf);
        }
        return;
    }

    if (m_step == BTW_TEST) {
        if (flow.On()) {
            flow.Text(k.limeTop, MText(MT_WZ_BT_TEST));
            const CompactBox b = flow.Picture(0.78f);
            m_tester.Draw(r, view, k, m_player, m_tester.Online(), host.Pads().PlayerName(m_player), b.x, b.y, b.w, b.h, timeSec);
            return;
        }
        const float u = r.GetUiScale(), hint = lh * 2.0f + 14.0f * u;
        m_tester.Draw(r, view, k, m_player, m_tester.Online(), host.Pads().PlayerName(m_player),
                      x, cy, w, bottom - cy - hint, timeSec);
        paddraw::Paragraph(r, x + w * 0.5f, bottom - hint + 12.0f * u, w, wizui::Scale(r), lh, k.limeTop,
                           MText(MT_WZ_BT_TEST), 2, TEXT_ALIGN_CENTER);
        return;
    }

    if (m_step == BTW_TYPE || m_step == BTW_HOWTO || m_step == BTW_CABLE) {
        // Izquierda, la lista o las instrucciones; derecha, el mando.
        const float left = w * (m_step == BTW_TYPE ? 0.52f : 0.56f), gap = 14.0f * r.GetUiScale();
        const BtWizType t = m_step == BTW_TYPE ? static_cast<BtWizType>(m_cursor) : m_type;
        if (m_step == BTW_TYPE) {
            const float step = (bottom - cy) / static_cast<float>(BTT_COUNT);
            for (int i = 0; i < BTT_COUNT; ++i) {
                wizui::Row(r, k, x, cy + step * i, left, step * 0.9f, TypeName(i), "", i == m_cursor);
            }
        } else {
            paddraw::Put(r, x, cy, left, wizui::Scale(r), 1.0f, k.limeTop, TypeName(t));
            wizui::Text(r, x, cy + lh, left, k.textLight, MText(HowText(t)), 14);
        }
        PadArtState st;
        memset(&st, 0, sizeof(st));
        st.buttons = BtWiz_Highlight(t);
        if (flow.On()) {
            const CompactBox b = flow.Picture(m_step == BTW_TYPE ? 0.30f : 0.36f);
            view.Draw(r, BtWiz_Art(t), b.x, b.y, b.w, b.h, st, NULL, timeSec);
            return;
        }
        view.Draw(r, BtWiz_Art(t), x + left + gap, cy, w - left - gap, (bottom - cy) * 0.8f, st, NULL, timeSec);
        return;
    }

    if (m_step == BTW_SEARCH || m_step == BTW_CONNECT) {
        if (m_step == BTW_CONNECT) _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_BT_CONNECTING), m_target.name);
        else _snprintf(buf, sizeof(buf) - 1u, "%s", MText(BtWiz_Scans(m_type) ? MT_WZ_BT_SEARCHING : MT_WZ_BT_WAITING));
        buf[sizeof(buf) - 1u] = '\0';
        cy = wizui::Text(r, x, cy, w, k.textLight, buf, 4);
        _snprintf(buf, sizeof(buf) - 1u, "%d s", Seconds());
        buf[sizeof(buf) - 1u] = '\0';
        paddraw::Put(r, x + w * 0.5f, cy + lh, w, wizui::Scale(r) * 2.2f, 1.0f, k.limeTop, buf, TEXT_ALIGN_CENTER);
        return;
    }

    if (m_step == BTW_PICK || m_step == BTW_OLD) {
        cy = wizui::Text(r, x, cy, w, k.textDim,
                         MText(m_step == BTW_PICK ? MT_WZ_BT_PICK : m_found ? MT_WZ_BT_PICK_OLD : MT_WZ_BT_NO_SAVED), 3);
        const float step = lh * 1.45f;
        const int visible = step > 0.0f ? static_cast<int>((bottom - cy) / step) : 1;
        m_scroll = wizui::Scroll(m_cursor, m_found, visible, m_scroll);
        flow.SetList(m_scroll, m_found);
        for (int i = m_scroll; i < m_found && i < m_scroll + visible; ++i) {
            wizui::Row(r, k, x, cy + step * (i - m_scroll), w, step * 0.9f, m_list[i].name,
                       m_list[i].isSaved ? MText(MT_WZ_BT_PAIRED) : "", i == m_cursor);
        }
        return;
    }

    if (m_step == BTW_CONFIRM) {
        _snprintf(buf, sizeof(buf) - 1u, MText(MT_WZ_BT_CONFIRM), m_target.name);
        buf[sizeof(buf) - 1u] = '\0';
        wizui::Text(r, x, cy, w, wizui::kWarn, buf, 6);
        return;
    }

    if (m_step == BTW_DONE) {
        wizui::Text(r, x, cy, w, wizui::kGood, MText(m_saved ? MT_WZ_BT_SAVED : MT_WZ_BT_LINKED), 6);
        return;
    }

    // BTW_HELP
    cy = wizui::Text(r, x, cy, w, wizui::kBad,
                     MText(m_fail == BTF_CONNECT ? MT_WZ_BT_FAIL_CONNECT : m_fail == BTF_LOST ? MT_WZ_BT_FAIL_LOST
                                                                                             : MT_WZ_BT_FAIL_NONE), 3);
    cy = wizui::Text(r, x, cy, w, k.textLight, MText(MT_WZ_BT_TIP_NEAR), 3);
    cy = wizui::Text(r, x, cy, w, k.textLight, MText(MT_WZ_BT_TIP_RESET), 3);
    wizui::Text(r, x, cy, w, k.textLight, MText(MT_WZ_BT_TIP_OLD), 3);
}
