// SPDX-License-Identifier: GPL-3.0-or-later
#include "plugin_screen.h"
#include "compact_ui.h"
#include "wizard_ui.h"
#include <stdio.h>
#include <string>

namespace {
const char* FileOf(const char* path) {
    const char* base = path;
    for (const char* p = path; *p; ++p) if (*p == '\\' || *p == '/' || *p == ':') base = p + 1;
    return *base ? base : path;
}

std::string Fill(ManagerText id, const char* a) {
    char buf[400];
    _snprintf(buf, sizeof(buf) - 1u, MText(id), a);
    buf[sizeof(buf) - 1u] = '\0';
    return buf;
}
}

PluginScreen::PluginScreen() : m_cursor(0), m_ask(false), m_yes(false), m_changed(false), m_note(MT_COUNT) {
    memset(&m_view, 0, sizeof(m_view));
}

void PluginScreen::Load(PluginHost& host, int at) {
    host.Load(m_view, at);
    if (m_cursor >= m_view.count) m_cursor = m_view.count > 0 ? m_view.count - 1 : 0;
}

void PluginScreen::Open(PluginHost& host) {
    m_cursor = 0;
    m_ask = m_yes = false;
    m_note = MT_COUNT;
    Load(host, 0);
}

bool PluginScreen::CanChange() const {
    return m_view.files > 0 && m_view.readable && !Ini().readOnly && m_cursor < m_view.count && m_view.entry[m_cursor].value[0] != '\0';
}

bool PluginScreen::Update(PluginHost& host, const PadKeys& k) {
    if (m_ask) {
        if (k.up || k.down) m_yes = !m_yes;
        if (k.a && m_yes) {
            int slot = 0;
            const PluginSlotsResult r = host.Change(Ini(), m_view.entry[m_cursor], &slot);
            static const ManagerText kNote[5] = { MT_COUNT, MT_PL_E_CHANGED, MT_PL_E_FULL, MT_PL_E_READ, MT_PL_E_WRITE };
            m_note = kNote[r];
            if (r == PSLOT_OK) m_changed = true;
            const PluginSource* const was = &Ini();
            Load(host, m_view.at);
            // Si cambiaron las unidades, ese numero ya es otro archivo: se empieza por el primero.
            if (m_view.files > 0 && &Ini() != was) Load(host, 0);
        }
        if (k.a || k.b) m_ask = false;
        return true;
    }
    if (k.b) return false;
    if (k.x && Prompt('X') != MT_COUNT) {
        host.Reboot();
        return true;
    }
    if ((k.left || k.right) && m_view.files > 1) {
        m_cursor = 0;
        m_note = MT_COUNT;
        Load(host, (m_view.at + (k.left ? m_view.files - 1 : 1)) % m_view.files);
    }
    if ((k.up || k.down) && m_view.count > 0) {
        m_cursor = (m_cursor + (k.up ? m_view.count - 1 : 1)) % m_view.count;
        m_note = MT_COUNT;
    }
    if (k.a && CanChange()) {
        m_ask = true;
        m_yes = false;
        m_note = MT_COUNT;
    }
    return true;
}

ManagerText PluginScreen::Prompt(char b) const {
    if (b == 'B') return MT_PROMPT_BACK;
    if (b == 'A' && (m_ask || CanChange())) return MT_PROMPT_SELECT;
    if (b == 'X' && m_changed && !m_ask) return MT_INST_REBOOT;
    return MT_COUNT;
}

void PluginScreen::Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const {
    (void)h;
    const float lh = wizui::Line(r), step = lh * 1.3f;
    if (m_view.files == 0) {
        wizui::Text(r, x, y, w, wizui::kWarn, MText(MT_PL_NONE), 6);
        return;
    }
    const PluginSource& ini = Ini();
    const PluginEntry& sel = m_view.entry[m_cursor];
    if (m_ask) {
        char name[80];
        _snprintf(name, sizeof(name) - 1u, "plugin%d: %s", sel.slot, FileOf(sel.value));
        name[sizeof(name) - 1u] = '\0';
        float cy = wizui::Text(r, x, y, w, k.limeTop, name, 1);
        cy = wizui::Text(r, x, cy, w, k.textLight, MText(sel.off ? MT_PL_ASK_ON : MT_PL_ASK_OFF), 6);
        if (!sel.off && m_view.self[m_cursor]) cy = wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_PL_ASK_SELF), 7);
        wizui::Row(r, k, x, cy, w, step, MText(MT_DV_NO), "", !m_yes);
        wizui::Row(r, k, x, cy + lh * 1.45f, w, step, MText(sel.off ? MT_PL_YES_ON : MT_PL_YES_OFF), "", m_yes);
        return;
    }

    char line[96];
    if (m_view.files > 1) _snprintf(line, sizeof(line) - 1u, "< %s >  %d/%d", ini.show, m_view.at + 1, m_view.files);
    else _snprintf(line, sizeof(line) - 1u, "%s", ini.show);
    line[sizeof(line) - 1u] = '\0';
    float cy = wizui::Text(r, x, y, w, k.limeTop, line, 1);
    const int first = PluginSources_Winner(m_view.order, m_view.at);
    const std::string state = first == m_view.at ? Fill(MT_PL_READS, ini.ppLoader ? "pploader" : "DashLaunch")
                                                 : Fill(MT_PL_SHADOW, kPluginSources[m_view.order[first]].show);
    cy = wizui::Text(r, x, cy, w, first == m_view.at ? k.textDim : wizui::kWarn, state.c_str(), 2);
    if (!m_view.readable) {
        wizui::Text(r, x, cy, w, wizui::kBad, MText(MT_PL_E_READ), 6);
        return;
    }

    int shown = m_view.count < 6 ? m_view.count : 6;
    int top = wizui::Scroll(m_cursor, m_view.count, shown, 0);
    CompactFlow::Get().List(m_cursor, m_view.count, top, shown);
    for (int v = 0; v < shown; ++v) {
        const int i = top + v;
        const PluginEntry& e = m_view.entry[i];
        _snprintf(line, sizeof(line) - 1u, "%d  %s", e.slot, e.value[0] ? FileOf(e.value) : "-");
        line[sizeof(line) - 1u] = '\0';
        const char* badge = !e.value[0] ? MText(MT_INST_SLOT_FREE) : e.off ? MText(MT_PL_OFF)
                          : m_view.badge[i] == PLB_LOADED ? MText(MT_PL_LOADED)
                          : m_view.badge[i] == PLB_MISSING ? MText(MT_PL_MISSING) : "";
        wizui::Row(r, k, x, cy + step * static_cast<float>(v), w, step * 0.92f, line, badge, i == m_cursor);
    }
    cy += step * static_cast<float>(shown) + lh * 0.3f;

    // Una explicacion cada vez: la que hace falta ahora.
    if (m_note != MT_COUNT) {
        wizui::Text(r, x, cy, w, wizui::kBad, MText(m_note), 6);
        return;
    }
    if (ini.readOnly) {
        wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_PL_FLASH), 6);
        return;
    }
    if (m_changed) {
        cy = wizui::Text(r, x, cy, w, wizui::kGood, MText(MT_PL_DONE), 3);
        if (m_view.rerun) wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_PL_RERUN), 4);
        return;
    }
    if (sel.value[0]) {
        static const ManagerText kWhat[4] = { MT_INST_SLOT_CONFLICT, MT_INST_SLOT_WARN, MT_INST_SLOT_YIELD, MT_INST_SLOT_OK };
        std::string path = sel.value;
        if (m_view.row[m_cursor]) path += std::string("  [") + MText(kWhat[m_view.row[m_cursor]->action & 3]) + "]";
        cy = wizui::Text(r, x, cy, w, k.textLight, path.c_str(), 2);
    }
    wizui::Text(r, x, cy, w, k.textDim, MText(MT_PL_HELP), 5);
}
