// SPDX-License-Identifier: GPL-3.0-or-later
#include "cloud_screen.h"
#include "wizard_ui.h"
#include "../src/anylink_ipc.h"
#include "../src/boot_profile.h"
#include <stdio.h>
#include <string>

namespace {
const unsigned long kHave = 0x80000000ul;
unsigned long ModeOf(unsigned long s) { return s & 3ul; }
unsigned long TestOf(unsigned long s) { return (s >> 2) & 3ul; }
bool CloudBoot(unsigned long s) { return (s & 0x10ul) != 0ul; }
unsigned long BootTest(unsigned long s) { return (s >> 5) & 3ul; }
ManagerText TestText(unsigned long test) {
    static const ManagerText kText[CLOUD_TEST_COUNT] = { MT_CG_T_NONE, MT_CG_T_KERNEL, MT_CG_T_PADS, MT_CG_T_GUIDE };
    return kText[test & 3ul];
}
}

ManagerText CloudScreen::ModeText(unsigned long state) {
    return ModeOf(state) == CLOUD_MODE_ONCE ? MT_CG_ONCE : ModeOf(state) == CLOUD_MODE_ON ? MT_CG_ALWAYS : MT_OFF;
}

bool CloudScreen::Pending(unsigned long s) {
    if ((s & kHave) == 0ul) return false;
    const bool wanted = ModeOf(s) != CLOUD_MODE_OFF;
    return wanted != CloudBoot(s) || (wanted && TestOf(s) != BootTest(s));
}

bool CloudScreen::Open(CloudHost& host) {
    m_state = m_opened = host.Cloud(ANYLINK_CLOUD_GET, 0ul);
    m_cursor = 0;
    return (m_state & kHave) != 0ul;
}

bool CloudScreen::Update(CloudHost& host, const PadKeys& k) {
    if (k.b) return false;
    // Sin modo Cloud la prueba no hace nada: no se ofrece.
    const int rows = ModeOf(m_state) == CLOUD_MODE_OFF ? 1 : 2;
    if (k.up || k.down) m_cursor = (m_cursor + 1) % rows;
    if (k.x && Prompt('X') != MT_COUNT) {
        host.Reboot();
        return true;
    }
    if (!k.a && !k.left && !k.right) return true;
    // En el orden de la pantalla: apagado, una vez, siempre.
    static const unsigned long kOrder[3] = { CLOUD_MODE_OFF, CLOUD_MODE_ONCE, CLOUD_MODE_ON };
    static const unsigned long kPlace[4] = { 0ul, 2ul, 1ul, 0ul };
    const unsigned long step = k.left ? 1ul : 0ul;
    unsigned long now;
    if (m_cursor == 0) now = host.Cloud(ANYLINK_CLOUD_MODE, kOrder[(kPlace[ModeOf(m_state)] + 1ul + step) % 3ul]);
    else now = host.Cloud(ANYLINK_CLOUD_TEST, (TestOf(m_state) + (k.left ? 3ul : 1ul)) & 3ul);
    if ((now & kHave) == 0ul) {
        host.Failed();
        return true;
    }
    m_state = now;
    if (ModeOf(m_state) == CLOUD_MODE_OFF) m_cursor = 0;
    return true;
}

ManagerText CloudScreen::Prompt(char b) const {
    if (b == 'B') return MT_PROMPT_BACK;
    if (b == 'A') return MT_PROMPT_SELECT;
    if (b == 'X' && Pending(m_state) && ((m_state ^ m_opened) & 0xFul) != 0ul) return MT_INST_REBOOT;
    return MT_COUNT;
}

void CloudScreen::Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const {
    (void)h;
    static const ManagerText kHelp[4] = { MT_CG_H_OFF, MT_CG_H_ALWAYS, MT_CG_H_ONCE, MT_CG_H_OFF };
    const float lh = wizui::Line(r), step = lh * 1.45f;
    const bool cloud = CloudBoot(m_state);
    std::string now = MText(cloud ? MT_CG_NOW_CLOUD : MT_CG_NOW_NORMAL);
    if (cloud && BootTest(m_state) != CLOUD_TEST_NONE) now += std::string(" + ") + MText(TestText(BootTest(m_state)));
    float cy = wizui::Text(r, x, y, w, cloud ? wizui::kWarn : k.textDim, now.c_str(), 2);
    char badge[96];
    _snprintf(badge, sizeof(badge) - 1u, "< %s >", MText(ModeText(m_state)));
    badge[sizeof(badge) - 1u] = '\0';
    wizui::Row(r, k, x, cy, w, step * 0.9f, MText(MT_CG_MODE), badge, m_cursor == 0);
    cy += step;
    if (ModeOf(m_state) != CLOUD_MODE_OFF) {
        _snprintf(badge, sizeof(badge) - 1u, "< %s >", MText(TestText(TestOf(m_state))));
        wizui::Row(r, k, x, cy, w, step * 0.9f, MText(MT_CG_TEST), badge, m_cursor == 1);
        cy += step;
    }
    cy += lh * 0.3f;
    if (m_cursor == 1) {
        cy = wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_CG_TEST_HELP), 7);
    } else {
        cy = wizui::Text(r, x, cy, w, k.textLight, MText(kHelp[ModeOf(m_state)]), 4);
        cy = wizui::Text(r, x, cy, w, k.textDim, MText(MT_CG_LOSES), 6);
    }
    wizui::Text(r, x, cy, w, k.textDim, MText(MT_CG_AFTER), 4);
}
