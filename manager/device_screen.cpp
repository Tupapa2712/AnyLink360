// SPDX-License-Identifier: GPL-3.0-or-later
#include "device_screen.h"
#include "wizard_ui.h"
#include "../src/anylink_ipc.h"
#include "../src/dev_restart.h"
#include <stdio.h>

namespace {
const unsigned long kHave = 0x80000000ul, kRunning = 0x40000000ul;
unsigned Block(unsigned long s) { return static_cast<unsigned>((s >> 20) & 7ul); }
}

// Los que mas se usan, primero.
unsigned DeviceScreen::Mask(int row) {
    static const unsigned char kKind[kRows] = { 0, DK_BT, DK_ETH, DK_WIFI, DK_AUDIO, DK_HID };
    return row == 0 ? DK_ALL : 1u << kKind[row];
}

const char* DeviceScreen::Name(int row) {
    switch (row) {
        case 0:  return MText(MT_DV_ALL);
        case 1:  return "BLUETOOTH";
        case 2:  return "ETHERNET USB";
        case 3:  return "WI-FI USB";
        case 4:  return MText(MT_DV_AUDIO);
        default: return MText(MT_DV_PADS);
    }
}

unsigned DeviceScreen::Outcome(int row) const {
    if (row == 0) return (m_state & kRunning) ? static_cast<unsigned>(DEV_WAITING) : static_cast<unsigned>(DEV_IDLE);
    int kind = 0;
    while (Mask(row) != 1u << kind) ++kind;
    return static_cast<unsigned>((m_state >> (kind * 4)) & 15ul);
}

bool DeviceScreen::Open(DeviceHost& host) {
    m_state = host.Restart(ANYLINK_DEV_GET, 0ul);
    m_cursor = 0;
    m_ask = m_yes = m_pad = false;
    return (m_state & kHave) != 0ul;
}

bool DeviceScreen::Update(DeviceHost& host, const PadKeys& k) {
    m_state = host.Restart(ANYLINK_DEV_GET, 0ul);
    if (m_ask) {
        if (k.up || k.down) m_yes = !m_yes;
        if (k.a && m_yes) m_state = host.Restart(ANYLINK_DEV_START, Mask(m_cursor));
        if (k.a || k.b) m_ask = false;
        return true;
    }
    if (k.b) return false;      // lo que este en marcha sigue solo
    if (k.up || k.down) m_cursor = (m_cursor + (k.up ? kRows - 1 : 1)) % kRows;
    if (k.a && Prompt('A') != MT_COUNT) {
        m_ask = true;
        m_yes = false;
        m_pad = (host.PadKinds() & Mask(m_cursor)) != 0u;
    }
    return true;
}

ManagerText DeviceScreen::Prompt(char b) const {
    if (b == 'B') return MT_PROMPT_BACK;
    if (b == 'A' && (m_ask || ((m_state & (kHave | kRunning)) == kHave && Block(m_state) == DEV_FREE))) return MT_PROMPT_SELECT;
    return MT_COUNT;
}

void DeviceScreen::Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const {
    (void)h;
    static const ManagerText kBadge[6] = { MT_COUNT, MT_DV_WAIT, MT_DV_ABSENT, MT_DV_READY, MT_DV_SHARED, MT_DV_NO_ANSWER };
    const float lh = wizui::Line(r);
    if (m_ask) {
        float cy = wizui::Text(r, x, y, w, k.textLight, Name(m_cursor), 1);
        cy = wizui::Text(r, x, cy, w, k.textLight, MText(MT_DV_ASK), 6);
        if (m_pad) cy = wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_DV_ASK_PAD), 6);
        wizui::Row(r, k, x, cy, w, lh * 1.3f, MText(MT_DV_NO), "", !m_yes);
        wizui::Row(r, k, x, cy + lh * 1.45f, w, lh * 1.3f, MText(MT_DV_YES), "", m_yes);
        return;
    }
    const float step = lh * 1.3f;
    bool bad = false, shared = false;
    for (int i = 0; i < kRows; ++i) {
        const unsigned what = Outcome(i);
        bad = bad || what == DEV_NO_ANSWER;
        shared = shared || what == DEV_SHARED;
        wizui::Row(r, k, x, y + step * static_cast<float>(i), w, step * 0.92f, Name(i),
                   what == DEV_IDLE || what > DEV_NO_ANSWER ? "" : MText(kBadge[what]), i == m_cursor);
    }
    float cy = y + step * static_cast<float>(kRows) + lh * 0.3f;
    // Una explicacion cada vez: la que hace falta ahora.
    const unsigned block = Block(m_state);
    if ((m_state & kHave) == 0ul) wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_TOAST_PLUGIN_MISSING), 4);
    else if (m_state & kRunning) wizui::Text(r, x, cy, w, k.textLight, MText(MT_DV_RUNNING), 5);
    else if (block == DEV_BLOCK_CLOUD) wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_DV_CLOUD), 5);
    else if (block != DEV_FREE) wizui::Text(r, x, cy, w, wizui::kWarn, MText(block == DEV_BLOCK_UPDATE ? MT_DV_UPDATE : MT_DV_BOOT), 5);
    else if (bad) wizui::Text(r, x, cy, w, wizui::kBad, MText(MT_DV_POWER), 7);
    else if (shared) wizui::Text(r, x, cy, w, wizui::kWarn, MText(MT_DV_SHARED_HELP), 6);
    else wizui::Text(r, x, cy, w, k.textDim, MText(MT_DV_HELP), 7);
}
