// SPDX-License-Identifier: GPL-3.0-or-later
#include "osk.h"
#include "osk_layouts.h"

#include <string.h>

namespace {

const unsigned long kBitLt = 0x10000ul;
const unsigned long kBitRt = 0x20000ul;
const unsigned long kBitDirs = OSKB_UP | OSKB_DOWN | OSKB_LEFT | OSKB_RIGHT;
const int kRepeatDelayMs = 380;
const int kRepeatEveryMs = 90;
const int kHoldMs = 450;        // pulsacion larga
const int kLostMs = 800;        // sin ningun mando
const int kStick = 18000;
const int kLayouts = 9;
const int kLayoutRu = 4;
const int kLayoutPl = 5;

int IndexOf(const wchar_t* s, wchar_t c) {
    for (int i = 0; s[i] != 0; ++i) {
        if (s[i] == c) return i;
    }
    return -1;
}

wchar_t Compose(wchar_t dead, wchar_t base) {
    const int d = IndexOf(kOskDeadMarks, dead);
    if (d < 0) return 0;
    const int i = IndexOf(kOskDeadFrom[d], base);
    return i < 0 ? 0 : kOskDeadTo[d][i];
}

} // namespace

void OskWipe(void* p, size_t n) {
    volatile unsigned char* v = static_cast<volatile unsigned char*>(p);
    while (n-- != 0u) *v++ = 0u;
}

wchar_t OskUpper(wchar_t c) {
    const unsigned u = static_cast<unsigned short>(c);
    if (u >= 'a' && u <= 'z') return static_cast<wchar_t>(u - 32u);
    if (u >= 0x00E0u && u <= 0x00FEu && u != 0x00F7u) return static_cast<wchar_t>(u - 32u);
    // Polacas: la mayuscula va justo antes.
    if (u == 0x0105u || u == 0x0107u || u == 0x0119u || u == 0x0142u || u == 0x0144u || u == 0x015Bu ||
        u == 0x017Au || u == 0x017Cu) return static_cast<wchar_t>(u - 1u);
    if (u >= 0x0430u && u <= 0x044Fu) return static_cast<wchar_t>(u - 32u);
    if (u == 0x0451u) return static_cast<wchar_t>(0x0401u);
    return c;                   // ß, cifras y signos se quedan
}

int OskUtf8Len(wchar_t c) {
    const unsigned u = static_cast<unsigned short>(c);
    return u < 0x80u ? 1 : u < 0x800u ? 2 : 3;
}

void OskUtf8(wchar_t c, char* out) {
    const unsigned u = static_cast<unsigned short>(c);
    if (u < 0x80u) {
        out[0] = static_cast<char>(u);
        out[1] = '\0';
    } else if (u < 0x800u) {
        out[0] = static_cast<char>(0xC0u | (u >> 6));
        out[1] = static_cast<char>(0x80u | (u & 0x3Fu));
        out[2] = '\0';
    } else {
        out[0] = static_cast<char>(0xE0u | (u >> 12));
        out[1] = static_cast<char>(0x80u | ((u >> 6) & 0x3Fu));
        out[2] = static_cast<char>(0x80u | (u & 0x3Fu));
        out[3] = '\0';
    }
}

Osk::Osk() {
    memset(&m_field, 0, sizeof(m_field));
    m_layout = 0;
    Close();
}

void Osk::Close() {
    OskWipe(m_text, sizeof(m_text));
    OskWipe(m_popup, sizeof(m_popup));
    OskWipe(&m_dead, sizeof(m_dead));
    OskWipe(&m_longBase, sizeof(m_longBase));
    m_len = m_cur = 0;
    m_popupN = m_popupSel = 0;
    m_shift = 0;
    m_note = OSKN_NONE;
    m_shown = false;
    m_page = OSKP_LETTERS;
    m_row = 1;
    m_col = 0;
    m_wantX = 0;
    memset(m_keys, 0, sizeof(m_keys));
    memset(m_count, 0, sizeof(m_count));
    m_first = true;
    m_block = m_prev = 0;
    m_dirMs = m_delMs = m_ltMs = m_rtMs = m_holdMs = m_lostMs = 0;
    m_usbShiftOnce = false;
    m_usbModsSeen = false;
}

void Osk::Open(const OskField& field, int lang) {
    Close();
    m_field = field;
    if (m_field.maxChars <= 0 || m_field.maxChars > kOskMaxText) m_field.maxChars = kOskMaxText;
    if (m_field.maxBytes <= 0) m_field.maxBytes = m_field.maxChars * 3;
    SetLayout(lang);
}

void Osk::SetLayout(int layout) {
    m_layout = (layout >= 0 && layout < kLayouts) ? layout : 0;
    m_dead = 0;
    ClosePopup();
    Build(HasPage(OSKP_LETTERS) ? OSKP_LETTERS : OSKP_LATIN);
    m_row = 1;
    m_col = 0;
    RememberX();
}

bool Osk::HasPage(int page) const {
    switch (page) {
        case OSKP_LETTERS: return !(m_field.basicOnly && m_layout == kLayoutRu);
        case OSKP_LATIN:   return m_layout == kLayoutRu;
        case OSKP_SYMBOLS: return true;
        case OSKP_ACCENTS: return !m_field.basicOnly;
        default:           return false;
    }
}

int Osk::PageCount() const {
    int n = 0;
    for (int p = OSKP_LETTERS; p <= OSKP_ACCENTS; ++p) n += HasPage(p) ? 1 : 0;
    return n;
}

int Osk::PageNumber() const {
    int n = 0;
    for (int p = OSKP_LETTERS; p <= m_page; ++p) n += HasPage(p) ? 1 : 0;
    return n;
}

int Osk::NextPage() const {
    for (int i = 1; i <= 4; ++i) {
        const int p = (m_page + i) % 4;
        if (HasPage(p)) return p;
    }
    return m_page;
}

void Osk::PageStep(int step) {
    for (int i = 1; i <= 4; ++i) {
        const int p = (m_page + (step < 0 ? 4 - i : i)) % 4;
        if (!HasPage(p)) continue;
        Build(p);
        return;
    }
}

void Osk::Build(int page) {
    m_page = page;
    memset(m_keys, 0, sizeof(m_keys));
    memset(m_count, 0, sizeof(m_count));
    for (int r = 0; r < kOskCharRows; ++r) {
        const wchar_t* s = page == OSKP_SYMBOLS ? kOskSymbols[r] : page == OSKP_ACCENTS ? kOskAccents[r]
                         : kOskLetters[page == OSKP_LATIN ? 0 : m_layout][r];
        for (int i = 0; s[i] != 0 && i < kOskCols; ++i) {
            OskKey& k = m_keys[r][m_count[r]++];
            const bool dead = (page == OSKP_LETTERS || page == OSKP_LATIN) && IndexOf(kOskDeadMarks, s[i]) >= 0;
            k.kind = static_cast<unsigned char>(dead ? OSKK_DEAD : OSKK_CHAR);
            k.w = 1;
            k.ch = s[i];
        }
    }
    static const unsigned char kBar1[][2] = {
        { OSKK_SHIFT, 2 }, { OSKK_PAGE, 2 }, { OSKK_SPACE, 4 }, { OSKK_LEFT, 1 }, { OSKK_RIGHT, 1 }, { OSKK_DELETE, 2 }
    };
    static const unsigned char kBarPass[][2] = {
        { OSKK_LAYOUT, 2 }, { OSKK_CONSOLE, 4 }, { OSKK_SHOW, 2 }, { OSKK_CANCEL, 2 }, { OSKK_OK, 2 }
    };
    static const unsigned char kBarText[][2] = {
        { OSKK_LAYOUT, 2 }, { OSKK_CONSOLE, 6 }, { OSKK_CANCEL, 2 }, { OSKK_OK, 2 }
    };
    for (int i = 0; i < 6; ++i) {
        OskKey& k = m_keys[4][m_count[4]++];
        k.kind = kBar1[i][0];
        k.w = kBar1[i][1];
    }
    const int n = m_field.password ? 5 : 4;
    for (int i = 0; i < n; ++i) {
        OskKey& k = m_keys[5][m_count[5]++];
        k.kind = m_field.password ? kBarPass[i][0] : kBarText[i][0];
        k.w = m_field.password ? kBarPass[i][1] : kBarText[i][1];
    }
    if (m_row < 0 || m_row >= kOskRows) m_row = 1;
    if (m_col >= m_count[m_row]) m_col = m_count[m_row] - 1;
}

int Osk::Left(int row, int col) const {
    int sum = 0, before = 0;
    for (int i = 0; i < m_count[row]; ++i) {
        if (i < col) before += m_keys[row][i].w;
        sum += m_keys[row][i].w;
    }
    return (kOskCols - sum) + 2 * before;       // fila centrada
}

bool Osk::Disabled(const OskKey& k) const {
    if (!m_field.basicOnly) return false;
    return k.kind == OSKK_DEAD || (k.kind == OSKK_CHAR && static_cast<unsigned short>(k.ch) > 0x7Eu);
}

void Osk::RememberX() {
    m_wantX = Left(m_row, m_col) + m_keys[m_row][m_col].w;     // centro, en medias unidades
}

bool Osk::Select(int row, int col) {
    if (row < 0 || row >= kOskRows || col < 0 || col >= m_count[row]) return false;
    m_row = row;
    m_col = col;
    RememberX();
    return true;
}

void Osk::Horizontal(int step) {
    m_col = (m_col + m_count[m_row] + step) % m_count[m_row];
    RememberX();
}

void Osk::Vertical(int step) {
    m_row = (m_row + kOskRows + step) % kOskRows;
    int best = 0, bestD = 1000;
    for (int i = 0; i < m_count[m_row]; ++i) {
        const int d = Left(m_row, i) + m_keys[m_row][i].w - m_wantX;
        const int a = d < 0 ? -d : d;
        if (a < bestD) { bestD = a; best = i; }
    }
    m_col = best;
}

int Osk::Bytes() const {
    int n = 0;
    for (int i = 0; i < m_len; ++i) n += OskUtf8Len(m_text[i]);
    return n;
}

bool Osk::Insert(wchar_t c) {
    const unsigned u = static_cast<unsigned short>(c);
    if (u < 0x20u || u == 0x7Fu || (u >= 0xD800u && u <= 0xDFFFu)) return false;
    if (m_field.basicOnly && u > 0x7Eu) {
        SetNote(OSKN_BASIC);
        return false;
    }
    if (m_len >= m_field.maxChars || Bytes() + OskUtf8Len(c) > m_field.maxBytes) {
        SetNote(OSKN_FULL);
        return false;
    }
    for (int i = m_len; i > m_cur; --i) m_text[i] = m_text[i - 1];
    m_text[m_cur++] = c;
    m_text[++m_len] = 0;
    SetNote(OSKN_NONE);
    return true;
}

void Osk::Backspace() {
    SetNote(OSKN_NONE);
    if (m_cur == 0) return;
    for (int i = m_cur - 1; i < m_len; ++i) m_text[i] = m_text[i + 1];  // incluye el cero final
    m_text[m_len] = 0;
    --m_cur;
    --m_len;
}

void Osk::MoveText(int step) {
    m_cur += step;
    if (m_cur < 0) m_cur = 0;
    if (m_cur > m_len) m_cur = m_len;
    m_dead = 0;
}

void Osk::TypeKey(wchar_t c) {
    wchar_t ch = m_shift != 0 ? OskUpper(c) : c;
    if (m_dead != 0) {
        const wchar_t both = Compose(m_dead, c);
        if (both != 0) ch = m_shift != 0 ? OskUpper(both) : both;
        m_dead = 0;
    }
    // ÿ en mayuscula no esta en la fuente: se queda la minuscula.
    if (Insert(ch) && m_shift == 1) m_shift = 0;
    OskWipe(&ch, sizeof(ch));
}

// La marca sola: las que no son ASCII salen como comilla.
void Osk::TypeMark(wchar_t dead) {
    const unsigned u = static_cast<unsigned short>(dead);
    Insert(u == 0x00B4u ? L'\'' : u == 0x00A8u ? L'"' : dead);
}

wchar_t Osk::PopupChar(int i) const {
    if (i < 0 || i >= m_popupN) return 0;
    // Con la misma caja que la letra que se escribio.
    return OskUpper(m_longBase) == m_longBase ? OskUpper(m_popup[i]) : m_popup[i];
}

void Osk::OpenPopup() {
    for (size_t v = 0; v < sizeof(kOskVariants) / sizeof(kOskVariants[0]); ++v) {
        const wchar_t* s = kOskVariants[v];
        if (s[0] != m_longBase && OskUpper(s[0]) != m_longBase) continue;
        m_popupN = 0;
        while (s[m_popupN] != 0 && m_popupN < 16) {
            m_popup[m_popupN] = s[m_popupN];
            ++m_popupN;
        }
        m_popupSel = 1;
        return;
    }
}

void Osk::PickPopup() {
    const wchar_t c = PopupChar(m_popupSel);
    const wchar_t before = m_longBase;
    ClosePopup();
    Backspace();
    if (!Insert(c)) {                   // no cabe (mas bytes): se queda la letra
        const int note = m_note;
        Insert(before);
        SetNote(note);
    }
}

void Osk::ClosePopup() {
    m_popupN = 0;
    m_popupSel = 0;
    OskWipe(&m_longBase, sizeof(m_longBase));
}

OskResult Osk::Accept() {
    m_dead = 0;
    if (m_len == 0 && m_field.allowEmpty) return OSK_ACCEPT;
    if (m_len < m_field.minChars || m_len == 0) {
        SetNote(OSKN_SHORT);
        return OSK_OPEN;
    }
    if (m_field.check != NULL && !m_field.check(m_text, m_field.ctx)) {
        SetNote(OSKN_INVALID);
        return OSK_OPEN;
    }
    return OSK_ACCEPT;
}

OskResult Osk::Press() {
    const OskKey k = m_keys[m_row][m_col];
    if (Disabled(k)) {
        SetNote(OSKN_BASIC);
        return OSK_OPEN;
    }
    switch (k.kind) {
        case OSKK_CHAR: TypeKey(k.ch); break;
        case OSKK_DEAD:
            if (m_dead == k.ch) { m_dead = 0; TypeMark(k.ch); }
            else m_dead = k.ch;
            break;
        case OSKK_SHIFT:   m_shift = (m_shift + 1) % 3; break;
        case OSKK_PAGE:    PageStep(1); break;
        case OSKK_SPACE:
            if (m_dead != 0) { const wchar_t d = m_dead; m_dead = 0; TypeMark(d); }
            else Insert(L' ');
            break;
        case OSKK_LEFT:    MoveText(-1); break;
        case OSKK_RIGHT:   MoveText(1); break;
        case OSKK_DELETE:
            if (m_dead != 0) m_dead = 0;
            else Backspace();
            break;
        case OSKK_LAYOUT: {
            const int row = m_row, col = m_col;
            SetLayout((m_layout + 1) % kLayouts);
            Select(row, col < m_count[row] ? col : 0);
            break;
        }
        case OSKK_CONSOLE: return OSK_CONSOLE;
        case OSKK_SHOW:    m_shown = !m_shown; break;
        case OSKK_CANCEL:  return OSK_CANCEL;
        case OSKK_OK:      return Accept();
        default: break;
    }
    return OSK_OPEN;
}

bool Osk::Repeat(unsigned long bit, unsigned long held, unsigned long pressed, unsigned ms, int& timer) {
    if ((pressed & bit) != 0ul) {
        timer = kRepeatDelayMs;
        return true;
    }
    if ((held & bit) == 0ul) return false;
    timer -= static_cast<int>(ms);
    if (timer > 0) return false;
    timer += kRepeatEveryMs;            // se arrastra el resto: mismo ritmo a 50 y a 60 Hz
    if (timer <= 0) timer = kRepeatEveryMs;
    return true;
}

OskResult Osk::Update(const OskPad& pad, unsigned ms, bool present) {
    if (ms > 100u) ms = 100u;
    if (present) {
        m_lostMs = 0;
    } else {
        m_lostMs += static_cast<int>(ms);
        if (m_lostMs >= kLostMs) return OSK_LOST;
    }
    unsigned long held = pad.buttons;
    if (pad.ly >  kStick) held |= OSKB_UP;
    if (pad.ly < -kStick) held |= OSKB_DOWN;
    if (pad.lx < -kStick) held |= OSKB_LEFT;
    if (pad.lx >  kStick) held |= OSKB_RIGHT;
    if (pad.lt > 100u) held |= kBitLt;
    if (pad.rt > 100u) held |= kBitRt;
    // Lo que ya estaba pulsado al abrir no cuenta hasta soltarlo.
    if (m_first) {
        m_block = held;
        m_first = false;
    }
    m_block &= held;
    held &= ~m_block;
    const unsigned long pressed = held & ~m_prev;
    m_prev = held;

    // Una sola cadencia para las cuatro direcciones.
    unsigned long dirs = 0ul;
    if ((pressed & kBitDirs) != 0ul) {
        dirs = pressed & kBitDirs;
        m_dirMs = kRepeatDelayMs;
    } else if ((held & kBitDirs) != 0ul && Repeat(kBitDirs, held, 0ul, ms, m_dirMs)) {
        dirs = held & kBitDirs;
    }

    if (m_popupN > 0) {
        if ((dirs & OSKB_LEFT) != 0ul) m_popupSel = (m_popupSel + m_popupN - 1) % m_popupN;
        if ((dirs & OSKB_RIGHT) != 0ul) m_popupSel = (m_popupSel + 1) % m_popupN;
        if ((pressed & OSKB_A) != 0ul) PickPopup();
        else if ((pressed & (OSKB_B | OSKB_BACK)) != 0ul) ClosePopup();
        return OSK_OPEN;
    }

    if ((pressed & (OSKB_B | OSKB_BACK)) != 0ul) return OSK_CANCEL;
    if ((pressed & OSKB_START) != 0ul) return Accept();

    if ((dirs & OSKB_UP) != 0ul) Vertical(-1);
    else if ((dirs & OSKB_DOWN) != 0ul) Vertical(1);
    else if ((dirs & OSKB_LEFT) != 0ul) Horizontal(-1);
    else if ((dirs & OSKB_RIGHT) != 0ul) Horizontal(1);
    if (dirs != 0ul) OskWipe(&m_longBase, sizeof(m_longBase));

    if ((pressed & OSKB_LB) != 0ul) PageStep(-1);
    if ((pressed & OSKB_RB) != 0ul) PageStep(1);
    if ((pressed & OSKB_L3) != 0ul) m_shift = (m_shift + 1) % 3;
    if ((pressed & OSKB_R3) != 0ul) SetLayout((m_layout + 1) % kLayouts);
    if ((pressed & OSKB_Y) != 0ul) {
        if (m_dead != 0) { const wchar_t d = m_dead; m_dead = 0; TypeMark(d); }
        else Insert(L' ');
    }
    if (Repeat(OSKB_X, held, pressed, ms, m_delMs)) {
        if (m_dead != 0) m_dead = 0;
        else Backspace();
    }
    if (Repeat(kBitLt, held, pressed, ms, m_ltMs)) MoveText(-1);
    if (Repeat(kBitRt, held, pressed, ms, m_rtMs)) MoveText(1);

    if ((pressed & OSKB_A) != 0ul) {
        const int before = m_len;
        const bool isChar = m_keys[m_row][m_col].kind == OSKK_CHAR;
        const OskResult r = Press();
        OskWipe(&m_longBase, sizeof(m_longBase));
        if (isChar && m_len > before) m_longBase = m_text[m_cur - 1];
        m_holdMs = 0;
        return r;
    }
    // En los demas controles la repeticion la da la tecla: borrar y mover.
    if ((held & OSKB_A) != 0ul) {
        const unsigned char kind = m_keys[m_row][m_col].kind;
        if (kind == OSKK_DELETE || kind == OSKK_LEFT || kind == OSKK_RIGHT) {
            m_holdMs += static_cast<int>(ms);
            if (m_holdMs >= kRepeatDelayMs) {
                m_holdMs -= kRepeatEveryMs;
                return Press();
            }
        } else if (m_longBase != 0 && !m_field.basicOnly) {
            m_holdMs += static_cast<int>(ms);
            if (m_holdMs >= kHoldMs) {
                m_holdMs = 0;
                OpenPopup();
                if (m_popupN == 0) OskWipe(&m_longBase, sizeof(m_longBase));
            }
        }
    } else {
        OskWipe(&m_longBase, sizeof(m_longBase));
    }
    return OSK_OPEN;
}

OskResult Osk::NativeKey(wchar_t ch, unsigned vk) {
    ClosePopup();
    switch (vk) {
        case 0x08u: Backspace(); return OSK_OPEN;           // VK_BACK
        case 0x0Du: return Accept();                        // VK_RETURN
        case 0x1Bu: return OSK_CANCEL;                      // VK_ESCAPE
        case 0x25u: MoveText(-1); return OSK_OPEN;
        case 0x27u: MoveText(1); return OSK_OPEN;
        case 0x24u: m_cur = 0; return OSK_OPEN;             // VK_HOME
        case 0x23u: m_cur = m_len; return OSK_OPEN;         // VK_END
        case 0x2Eu:                                         // VK_DELETE
            if (m_cur < m_len) { ++m_cur; Backspace(); }
            return OSK_OPEN;
        default: break;
    }
    if (static_cast<unsigned short>(ch) >= 0x20u) {
        m_dead = 0;
        Insert(ch);
    }
    return OSK_OPEN;
}

OskResult Osk::UsbKey(unsigned usage, unsigned mods) {
    if (mods != 0u) m_usbModsSeen = true;
    if (usage >= 0xE0u) {
        // Un plugin que no manda los modificadores: Mayus vale para la letra siguiente.
        if ((usage == 0xE1u || usage == 0xE5u) && !m_usbModsSeen) m_usbShiftOnce = true;
        return OSK_OPEN;
    }
    const bool shift = (mods & 0x22u) != 0u || m_usbShiftOnce;
    const bool altGr = (mods & 0x40u) != 0u;
    m_usbShiftOnce = false;
    switch (usage) {
        case 0x28u: case 0x58u: return NativeKey(0, 0x0Du);
        case 0x29u: return NativeKey(0, 0x1Bu);
        case 0x2Au: return NativeKey(0, 0x08u);
        case 0x4Cu: return NativeKey(0, 0x2Eu);
        case 0x50u: return NativeKey(0, 0x25u);
        case 0x4Fu: return NativeKey(0, 0x27u);
        case 0x4Au: return NativeKey(0, 0x24u);
        case 0x4Du: return NativeKey(0, 0x23u);
        case 0x39u: m_shift = m_shift == 2 ? 0 : 2; return OSK_OPEN;    // Bloq Mayus
        default: break;
    }
    if ((mods & (0x11u | 0x04u | 0x88u)) != 0u) return OSK_OPEN;        // Ctrl, Alt, Windows
    if (altGr && m_layout != kLayoutPl) return OSK_OPEN;

    const bool cyrillic = m_layout == kLayoutRu && m_page == OSKP_LETTERS;
    // Signos: solo se traducen los de un teclado americano. En los demas idiomas
    // cambian segun el pais y una clave oculta no admite adivinar.
    const bool us = !cyrillic && (m_layout == 0 || m_layout == kLayoutPl || m_layout == kLayoutRu);
    wchar_t c = 0;
    bool letter = false;
    if (usage >= 0x04u && usage <= 0x1Du) {
        letter = true;
        if (cyrillic) {
            c = kOskUsbCyrillic[usage - 0x04u];
        } else {
            c = static_cast<wchar_t>(L'a' + (usage - 0x04u));
            if (m_layout == 3) {                        // AZERTY
                c = usage == 0x04u ? L'q' : usage == 0x14u ? L'a' : usage == 0x1Au ? L'z' : usage == 0x1Du ? L'w' : c;
                if (usage == 0x10u) return OSK_OPEN;    // ahi va la coma
            } else if (m_layout == 6) {                 // QWERTZ
                c = usage == 0x1Cu ? L'z' : usage == 0x1Du ? L'y' : c;
            }
            if (altGr) {
                const int i = IndexOf(kOskPolishBase, c);
                if (i < 0) return OSK_OPEN;
                c = kOskPolishAltGr[i];
            }
        }
    } else if (altGr) {
        return OSK_OPEN;
    } else if (usage >= 0x1Eu && usage <= 0x27u) {      // fila de cifras
        const int i = static_cast<int>(usage - 0x1Eu);
        const bool azerty = m_layout == 3;
        if (shift == azerty) c = L"1234567890"[i];
        else if (us) c = L"!@#$%^&*()"[i];
    } else if (usage == 0x2Cu) {
        c = L' ';
    } else if (usage >= 0x54u && usage <= 0x57u) {      // teclado numerico
        c = L"/*-+"[usage - 0x54u];
    } else if (usage >= 0x59u && usage <= 0x62u) {
        c = L"1234567890"[usage - 0x59u];
    } else if (usage == 0x63u) {
        c = L'.';
    } else if (m_layout == 1 && usage == 0x33u) { c = L'ñ'; letter = true; }
    else if (m_layout == 2 && usage == 0x33u) { c = L'ç'; letter = true; }
    else if (m_layout == 3 && usage == 0x33u) { c = L'm'; letter = true; }
    else if (m_layout == 6 && (usage == 0x2Fu || usage == 0x33u || usage == 0x34u)) {
        c = usage == 0x2Fu ? L'ü' : usage == 0x33u ? L'ö' : L'ä';
        letter = true;
    } else if (m_layout == 6 && usage == 0x2Du && !shift) {
        c = L'ß';
    } else if (cyrillic) {
        static const unsigned char kAt[7] = { 0x2F, 0x30, 0x33, 0x34, 0x36, 0x37, 0x35 };
        for (int i = 0; i < 7; ++i) {
            if (usage == kAt[i]) { c = kOskUsbCyrillicMarks[i]; letter = true; }
        }
    } else if (us && ((usage >= 0x2Du && usage <= 0x31u) || (usage >= 0x33u && usage <= 0x38u))) {
        static const wchar_t* const kPlain   = L"-=[]\\\0;'`,./";
        static const wchar_t* const kShifted = L"_+{}|\0:\"~<>?";
        c = (shift ? kShifted : kPlain)[usage - 0x2Du];
    }
    if (c == 0) return OSK_OPEN;
    // En las letras Mayus y Bloq Mayus se anulan entre si.
    if (letter && (shift != (m_shift == 2) || m_shift == 1)) c = OskUpper(c);
    ClosePopup();
    m_dead = 0;
    if (Insert(c) && m_shift == 1) m_shift = 0;
    OskWipe(&c, sizeof(c));
    return OSK_OPEN;
}
