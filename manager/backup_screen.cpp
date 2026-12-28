// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_screen.h"
#include "compact_ui.h"
#include "wifi_text.h"
#include "wizard_ui.h"
#include <stdio.h>
#include <string.h>

namespace {

const int kMaxRows = 8;

std::string Fmt(ManagerText id, const char* s) {
    char b[512];
    _snprintf(b, sizeof(b) - 1u, MText(id), s);
    b[sizeof(b) - 1u] = '\0';
    return b;
}
std::string Fmt(ManagerText id, unsigned v) {
    char b[512];
    _snprintf(b, sizeof(b) - 1u, MText(id), v);
    b[sizeof(b) - 1u] = '\0';
    return b;
}

// "20261226_141900..." a "2026-12-26 14:19"; otro nombre se deja como esta.
std::string DateText(const std::string& d) {
    if (d.size() < 15u || d[8] != '_') return d;
    for (size_t i = 0; i < 15u; ++i) if (i != 8u && (d[i] < '0' || d[i] > '9')) return d;
    return d.substr(0u, 4u) + "-" + d.substr(4u, 2u) + "-" + d.substr(6u, 2u) + " " + d.substr(9u, 2u) + ":" + d.substr(11u, 2u);
}

std::string EntryText(const BackupEntry& e) {
    const size_t n = e.automatic ? sizeof(BACKUP_AUTO) - 1u : 11u;
    std::string s = e.leaf.substr(0u, e.leaf.size() - (sizeof(BACKUP_EXT) - 1u));
    if (s.compare(0u, 11u, "AnyLink360_") == 0) s = DateText(s.substr(n));
    return e.automatic ? s + " (" + MText(MT_BK_AUTO) + ")" : s;
}

std::string Short(const std::string& s, size_t max) {
    if (s.size() <= max) return s;
    size_t n = max;
    while (n > 0u && (static_cast<unsigned char>(s[n]) & 0xC0u) == 0x80u) --n;
    return s.substr(0u, n) + "...";
}

ManagerText ErrorText(BackupJobResult r) {
    switch (r) {
        case BJ_CANCEL:     return MT_BK_E_CANCEL;
        case BJ_NOTHING:    return MT_BK_E_NOTHING;
        case BJ_READ:       return MT_BK_E_READ;
        case BJ_NO_DRIVE:   return MT_BK_E_DRIVE;
        case BJ_SPACE:      return MT_BK_E_SPACE;
        case BJ_RANDOM:     return MT_BK_E_RANDOM;
        case BJ_TOO_BIG:    return MT_BK_E_BIG;
        case BJ_PHRASE:     return MT_BK_E_PHRASE;
        case BJ_DAMAGED:    return MT_BK_E_DAMAGED;
        case BJ_NEWER:      return MT_BK_E_NEWER;
        case BJ_NOT_BACKUP: return MT_BK_E_OTHER;
        case BJ_BUSY:       return MT_BK_E_BUSY;
        default:            return MT_BK_E_WRITE;
    }
}

} // namespace

BackupScreen::BackupScreen()
    : m_step(BS_MENU), m_back(BS_MENU), m_queued(false), m_pct(0u), m_error(BJ_OK), m_pending(false), m_drive(0u),
      m_secrets(false), m_notice(MT_COUNT), m_omitted(0u), m_marked(0u), m_cursor(0), m_scroll(0) {}

void BackupScreen::Go(BackupStep step) {
    m_step = step;
    m_cursor = m_scroll = 0;
}

void BackupScreen::Work(BackupHost& host, int op, BackupStep back) {
    m_req.op = op;
    m_back = back;
    m_pct = 0u;
    Go(BS_WORK);
    m_queued = !host.Start(m_req);
    if (!m_queued) Backup_WipeText(m_req.phrase);
}

void BackupScreen::Rescan(BackupHost& host) { Work(host, BKOP_SCAN, BS_MENU); }

void BackupScreen::Open(BackupHost& host) {
    m_secrets = false;
    m_notice = MT_COUNT;
    m_drive = 0u;
    Rescan(host);
}

void BackupScreen::Leave(BackupHost& host) {
    host.Close();
    m_queued = false;
    Backup_WipeText(m_phrase);
    Backup_WipeText(m_req.phrase);
    m_view = BackupView();
    Go(BS_MENU);
}

void BackupScreen::Finished(BackupHost& host) {
    const BackupReply& a = host.Reply();
    m_error = a.result;
    if (a.op == BKOP_SCAN) {
        m_drives = a.drives;
        m_list = a.list;
        m_pending = a.pending;
        if (m_drive >= m_drives.size()) m_drive = 0u;
        Go(m_back);
        return;
    }
    if (a.op == BKOP_CHECK) m_outcome = a.outcome;
    if (a.result != BJ_OK) {
        Go(BS_ERROR);
        return;
    }
    switch (a.op) {
        case BKOP_CREATE:
            m_leaf = a.leaf;
            m_omitted = a.omitted;
            Go(BS_DONE);
            break;
        case BKOP_OPEN:
        case BKOP_UNLOCK:
            m_view = a.view;
            // La parte cifrada no se puede marcar sin abrirla.
            m_marked = m_view.sealed && !m_view.unlocked ? m_view.items & ~(1u << BKI_PAIRING) : m_view.items;
            Go(BS_OPEN);
            break;
        case BKOP_CHECK:
            Go(m_outcome.warn != 0u ? BS_WARN : BS_CONFIRM);
            break;
        case BKOP_PREPARE:
            m_pending = true;
            Go(BS_READY);
            break;
        default:                    // DROP
            Rescan(host);
            break;
    }
}

int BackupScreen::Rows(int* out) const {
    int n = 0;
    for (int i = 0; i < BKI_COUNT; ++i) {
        if (i == BKI_PAIRING && m_view.sealed && !m_view.unlocked) continue;
        if ((m_view.items & (1u << i)) != 0u) out[n++] = ROW_ITEM + i;
    }
    if (m_view.sealed && !m_view.unlocked) out[n++] = ROW_PHRASE;
    out[n++] = ROW_APPLY;
    return n;
}

void BackupScreen::PhraseTyped(BackupHost& host, const wchar_t* text) {
    unsigned char utf8[256];
    const int len = WifiText_WideToUtf8(text, utf8, sizeof(utf8));
    std::string typed;
    typed.reserve(sizeof(utf8));            // sin copias por la memoria al crecer
    if (len > 0) typed.assign(reinterpret_cast<const char*>(utf8), static_cast<size_t>(len));
    WifiText_Wipe(utf8, sizeof(utf8));
    if (typed.size() < kBackupPhraseMin) {
        m_notice = MT_BK_PHRASE_SHORT;
    } else if (m_step == BS_OPEN) {
        Backup_WipeText(m_req.phrase);
        m_req.phrase.swap(typed);
        Work(host, BKOP_UNLOCK, BS_OPEN);
    } else if (m_step == BS_NEW && m_phrase.empty()) {
        m_phrase.swap(typed);
        host.AskPhrase(MT_BK_PHRASE_AGAIN);
    } else if (m_step == BS_NEW) {
        if (typed == m_phrase) {
            Backup_WipeText(m_req.phrase);
            m_req.phrase.swap(typed);
            Backup_WipeText(m_phrase);
            Work(host, BKOP_CREATE, BS_NEW);
        } else {
            m_notice = MT_BK_PHRASE_DIFF;
            Backup_WipeText(m_phrase);
        }
    }
    Backup_WipeText(typed);
}

bool BackupScreen::Update(BackupHost& host, const PadKeys& k) {
    if (m_step == BS_WORK) {
        if (k.b) {
            if (m_queued) {                 // no llego a empezar
                m_queued = false;
                Backup_WipeText(m_req.phrase);
                m_error = BJ_CANCEL;
                Go(m_req.op == BKOP_SCAN ? BS_MENU : BS_ERROR);
                return m_req.op != BKOP_SCAN;
            }
            host.Cancel();
        }
        if (m_queued) {
            m_queued = !host.Start(m_req);
            if (!m_queued) Backup_WipeText(m_req.phrase);
        } else if (!host.Busy(m_pct)) {
            Finished(host);
        }
        return true;
    }
    // Llegar aqui con la primera frase puesta es que se cancelo el teclado de la segunda.
    if (!m_phrase.empty()) Backup_WipeText(m_phrase);
    if (k.a || k.b || k.up || k.down) m_notice = MT_COUNT;

    int rows[kMaxRows], count = 0;
    if (m_step == BS_MENU) count = m_pending ? 4 : 2;
    else if (m_step == BS_NEW) count = 3;
    else if (m_step == BS_LIST) count = static_cast<int>(m_list.size());
    else if (m_step == BS_OPEN) count = Rows(rows);
    if (count > 0) {
        if (k.up) m_cursor = (m_cursor + count - 1) % count;
        if (k.down) m_cursor = (m_cursor + 1) % count;
    }

    switch (m_step) {
        case BS_MENU: {
            if (k.b) return false;
            if (!k.a) break;
            const int row = m_pending ? m_cursor - 2 : m_cursor;
            if (row == -2) host.Reboot();
            else if (row == -1) Work(host, BKOP_DROP, BS_MENU);
            else if (row == 0) Go(BS_NEW);
            else Go(BS_LIST);
            break;
        }
        case BS_NEW: {
            const size_t n = m_drives.size();
            if (k.b) {
                Go(BS_MENU);
            } else if (m_cursor == 0 && n > 1u && (k.a || k.right)) {
                m_drive = (m_drive + 1u) % n;
            } else if (m_cursor == 0 && n > 1u && k.left) {
                m_drive = (m_drive + n - 1u) % n;
            } else if (m_cursor == 1 && (k.a || k.left || k.right)) {
                m_secrets = !m_secrets;
            } else if (m_cursor == 2 && k.a) {
                if (n == 0u) {
                    m_error = BJ_NO_DRIVE;
                    m_back = BS_NEW;
                    Go(BS_ERROR);
                    break;
                }
                m_root = m_drives[m_drive];
                m_req.where = m_root;
                Backup_WipeText(m_req.phrase);
                if (m_secrets) host.AskPhrase(MT_BK_PHRASE);
                else Work(host, BKOP_CREATE, BS_NEW);
            }
            break;
        }
        case BS_LIST:
            if (k.b) {
                Go(BS_MENU);
            } else if (k.x) {
                Work(host, BKOP_SCAN, BS_LIST);
            } else if (k.a && m_cursor < count) {
                m_req.where = m_list[static_cast<size_t>(m_cursor)].Path();
                Work(host, BKOP_OPEN, BS_LIST);
            }
            break;
        case BS_OPEN: {
            const int row = rows[m_cursor < count ? m_cursor : 0];
            if (k.b) {
                Go(BS_LIST);
            } else if (row < ROW_PHRASE && (k.a || k.left || k.right)) {
                m_marked ^= 1u << (row - ROW_ITEM);
            } else if (row == ROW_PHRASE && k.a) {
                host.AskPhrase(MT_BK_PHRASE);
            } else if (row == ROW_APPLY && k.a) {
                if (m_marked == 0u) {
                    m_notice = MT_BK_NONE_MARKED;
                    break;
                }
                m_req.items = m_marked;
                Work(host, BKOP_CHECK, BS_OPEN);
            }
            break;
        }
        case BS_WARN:
            if (k.b) Go(BS_OPEN);
            else if (k.a) Go(BS_CONFIRM);
            break;
        case BS_CONFIRM:
            if (k.b) Go(BS_OPEN);
            else if (k.a) Work(host, BKOP_PREPARE, BS_OPEN);
            break;
        case BS_READY:
            if (k.a) host.Reboot();
            else if (k.x) Work(host, BKOP_DROP, BS_MENU);
            else if (k.b) Rescan(host);
            break;
        case BS_DONE:
            if (k.a || k.b) Rescan(host);
            break;
        default:                        // BS_ERROR
            if (k.a || k.b) Go(m_back);
            break;
    }
    return true;
}

ManagerText BackupScreen::Prompt(char b) const {
    if (b == 'B') return m_step == BS_WORK ? MT_CANCEL : m_step == BS_READY ? MT_BK_LATER : MT_PROMPT_BACK;
    if (b == 'X') return m_step == BS_LIST ? MT_REFRESH : m_step == BS_READY ? MT_BK_REMOVE : MT_COUNT;
    if (b != 'A') return MT_COUNT;
    switch (m_step) {
        case BS_WORK:    return MT_COUNT;
        case BS_LIST:    return m_list.empty() ? MT_COUNT : MT_PROMPT_SELECT;
        case BS_WARN:
        case BS_DONE:
        case BS_ERROR:   return MT_WZ_CONTINUE;
        case BS_CONFIRM: return MT_BK_PREPARE;
        case BS_READY:   return MT_INST_REBOOT;
        default:         return MT_PROMPT_SELECT;
    }
}

void BackupScreen::List(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float bottom) {
    static const ManagerText kItem[BKI_COUNT] = { MT_BK_I_SETTINGS, MT_BK_I_WIFI, MT_BK_I_PROFILES, MT_BK_I_MAPPINGS, MT_BK_I_PAIRING };
    int rows[kMaxRows], count = 0;
    if (m_step == BS_MENU) count = m_pending ? 4 : 2;
    else if (m_step == BS_NEW) count = 3;
    else if (m_step == BS_LIST) count = static_cast<int>(m_list.size());
    else count = Rows(rows);
    const float step = wizui::Line(r) * 1.45f;
    int visible = static_cast<int>((bottom - y) / step);
    if (visible < 1) visible = 1;
    m_scroll = wizui::Scroll(m_cursor, count, visible, m_scroll);
    CompactFlow::Get().SetList(m_scroll, count);
    for (int i = m_scroll; i < count && i < m_scroll + visible; ++i) {
        std::string label, badge;
        if (m_step == BS_MENU) {
            static const ManagerText kMenu[4] = { MT_INST_REBOOT, MT_BK_DROP, MT_BK_NEW, MT_BK_RESTORE };
            label = MText(kMenu[m_pending ? i : i + 2]);
        } else if (m_step == BS_NEW) {
            static const ManagerText kNew[3] = { MT_BK_WHERE, MT_BK_SECRETS, MT_BK_CREATE };
            label = MText(kNew[i]);
            if (i == 0) badge = m_drives.empty() ? "--" : (m_drives.size() > 1u ? "< " : "") + m_drives[m_drive] + (m_drives.size() > 1u ? " >" : "");
            if (i == 1) badge = MText(m_secrets ? MT_ON : MT_OFF);
        } else if (m_step == BS_LIST) {
            label = EntryText(m_list[static_cast<size_t>(i)]);
            badge = m_list[static_cast<size_t>(i)].root;
        } else if (rows[i] < ROW_PHRASE) {
            const int item = rows[i] - ROW_ITEM;
            label = MText(kItem[item]);
            if (m_view.count[item] > 0) {
                char n[16];
                sprintf(n, " (%d)", m_view.count[item]);
                label += n;
            }
            badge = MText((m_marked & (1u << item)) != 0u ? MT_ON : MT_OFF);
        } else {
            label = MText(rows[i] == ROW_PHRASE ? MT_BK_ENTER_PHRASE : MT_BK_APPLY);
        }
        wizui::Row(r, k, x, y + step * (i - m_scroll), w, step * 0.9f, label.c_str(), badge.c_str(), i == m_cursor);
    }
}

void BackupScreen::Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) {
    const float lh = wizui::Line(r), bottom = y + h;
    float cy = y;
    switch (m_step) {
        case BS_MENU:
            cy = wizui::Text(r, x, cy, w, m_pending ? wizui::kWarn : k.textDim, MText(m_pending ? MT_BK_PENDING : MT_BK_INTRO), 4);
            List(r, k, x, cy, w, bottom);
            break;
        case BS_NEW:
            if (m_notice != MT_COUNT) cy = wizui::Text(r, x, cy, w, wizui::kBad, MText(m_notice), 3);
            else cy = wizui::Text(r, x, cy, w, m_secrets ? wizui::kWarn : k.textDim, MText(m_secrets ? MT_BK_WITH_SECRETS : MT_BK_NO_SECRETS), 6);
            List(r, k, x, cy, w, bottom);
            break;
        case BS_WORK:
            cy = wizui::Text(r, x, cy, w, k.textLight, MText(MT_BK_WORKING), 3);
            if (m_req.op == BKOP_CREATE || m_req.op == BKOP_UNLOCK || m_req.op == BKOP_PREPARE) {
                char pct[16];
                sprintf(pct, "%u %%", m_pct > 100u ? 100u : m_pct);
                paddraw::Put(r, x + w * 0.5f, cy + lh, w, wizui::Scale(r) * 2.2f, 1.0f, k.limeTop, pct, TEXT_ALIGN_CENTER);
            }
            break;
        case BS_DONE:
            cy = wizui::Text(r, x, cy, w, wizui::kGood, MText(MT_BK_DONE), 3);
            paddraw::Put(r, x, cy, w, wizui::Scale(r), 0.9f, k.textLight, (m_root + BACKUP_DIR).c_str());
            cy += lh;
            paddraw::Put(r, x, cy, w, wizui::Scale(r), 0.9f, k.textLight, m_leaf.c_str());
            cy += lh * 1.6f;
            cy = wizui::Text(r, x, cy, w, k.textDim, MText(m_secrets ? MT_BK_DONE_SEALED : MT_BK_DONE_PLAIN), 4);
            if (m_omitted) wizui::Text(r, x, cy, w, wizui::kWarn, Fmt(m_secrets ? MT_BK_OMITTED_SEALED : MT_BK_OMITTED, m_omitted).c_str(), 4);
            break;
        case BS_LIST:
            cy = wizui::Text(r, x, cy, w, k.textDim, m_list.empty() ? Fmt(MT_BK_EMPTY, BACKUP_DIR).c_str() : MText(MT_BK_PICK), 5);
            List(r, k, x, cy, w, bottom);
            break;
        case BS_OPEN: {
            const std::string head = "AnyLink " + m_view.info.version + "   " + DateText(m_view.info.date) +
                                     (m_view.info.automatic ? std::string("   (") + MText(MT_BK_AUTO) + ")" : std::string());
            paddraw::Put(r, x, cy, w, wizui::Scale(r), 1.0f, k.limeTop, head.c_str());
            cy += lh * 1.3f;
            if (m_notice != MT_COUNT) cy = wizui::Text(r, x, cy, w, wizui::kBad, MText(m_notice), 3);
            else if (!m_view.sealed) cy = wizui::Text(r, x, cy, w, k.textDim, MText(MT_BK_HAS_PLAIN), 3);
            else if (!m_view.unlocked) cy = wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_BK_HAS_SEALED), 4);
            if (!m_view.info.pads.empty()) {
                std::string names;
                size_t shown = 0u;
                for (size_t i = 0; i < m_view.info.pads.size() && shown < 3u; ++i) {
                    const std::string name = m_view.info.pads[i].substr(m_view.info.pads[i].find('|') + 1u);
                    if (name.empty()) continue;
                    names += (shown++ ? ", " : "") + Short(name, 24u);
                }
                if (m_view.info.pads.size() > shown) {
                    char more[16];
                    sprintf(more, "%s+%d", shown ? " " : "", static_cast<int>(m_view.info.pads.size() - shown));
                    names += more;
                }
                cy = wizui::Text(r, x, cy, w, k.textDim, Fmt(MT_BK_PADS, names.c_str()).c_str(), 3);
            }
            List(r, k, x, cy, w, bottom);
            break;
        }
        case BS_WARN: {
            static const ManagerText kWarn[6] = { MT_BK_W_NEWER, MT_BK_W_UNKNOWN, MT_BK_W_CONSOLE, MT_BK_W_ADAPTER, MT_BK_W_NO_KEY, MT_BK_W_FULL };
            for (int i = 0; i < 6; ++i) {
                if ((m_outcome.warn & (1u << i)) == 0u) continue;
                const std::string t = i == 4 ? Fmt(kWarn[i], static_cast<unsigned>(m_outcome.noKey)) : std::string(MText(kWarn[i]));
                cy = wizui::Text(r, x, cy, w, wizui::kWarn, t.c_str(), 3) - lh * 0.15f;
            }
            break;
        }
        case BS_CONFIRM:
            cy = wizui::Text(r, x, cy, w, k.textLight, MText(MT_BK_CONFIRM), 7);
            wizui::Text(r, x, cy, w, k.textDim, MText(m_view.unlocked ? MT_BK_CONFIRM_SEALED : MT_BK_CONFIRM_PLAIN), 5);
            break;
        case BS_READY:
            wizui::Text(r, x, cy, w, wizui::kGood, MText(MT_BK_READY), 6);
            break;
        default:
            wizui::Text(r, x, cy, w, m_error == BJ_NOTHING || m_error == BJ_CANCEL ? wizui::kWarn : wizui::kBad, MText(ErrorText(m_error)), 7);
            break;
    }
}
