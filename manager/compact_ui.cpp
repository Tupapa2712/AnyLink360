// SPDX-License-Identifier: GPL-3.0-or-later
#include "compact_ui.h"
#include "pad_draw.h"
#include "text_cells.h"

#include <math.h>
#include <string.h>

namespace {

// Aqui todo se mide en medias celdas (text_cells.h).
int Wide(const XboxClassicRenderer& r) { return r.WideHalves(); }

// Fin de la linea que empieza en p. Una palabra que no cabe (una ruta) se parte tras un signo.
const char* LineEnd(const char* p, int fit, int wide) {
    const char* space = NULL;
    const char* sign = NULL;
    const char* q = p;
    int n = 0;
    for (; *q; q = Text_Next(q)) {
        if (*q == ' ' || Text_BreakBefore(p, q)) space = q;
        const int w = Text_Halves(q, wide);
        if (n + w > fit) break;
        if ((*q == '\\' || *q == '/' || *q == '_' || *q == '|' || *q == '-') && n > 0) sign = q + 1;
        n += w;
    }
    if (!*q || *q == ' ') return q;
    if (space && space > p) return space;
    if (sign && sign > p) return sign;
    return q;
}

const char* SkipSpaces(const char* p) {
    while (*p == ' ') ++p;
    return p;
}

int Fit(const XboxClassicRenderer& r, float w) {
    const int n = static_cast<int>(w / r.TextAdvance(r.GetBodyScale()) + 0.01f);
    return 2 * (n < 1 ? 1 : n > 200 ? 200 : n);
}

int CountLines(const char* text, int fit, int wide) {
    int n = 0;
    for (const char* p = SkipSpaces(text); *p; p = SkipSpaces(LineEnd(p, fit, wide))) ++n;
    return n;
}

void DrawSpan(XboxClassicRenderer& r, float x, float y, D3DCOLOR col, const char* p, const char* end, TextAlign align,
              bool shadow) {
    char buf[820];
    int len = static_cast<int>(end - p);
    if (len > static_cast<int>(sizeof(buf)) - 1) len = static_cast<int>(sizeof(buf)) - 1;
    memcpy(buf, p, static_cast<size_t>(len));
    buf[len] = '\0';
    (void)shadow;       // la pone Put segun el color
    const float s = r.GetBodyScale();
    paddraw::Put(r, x, y, r.MeasureTextWidth(buf, s) + 1.0f, s, s, col, buf, align);
}

float GlyphH(const XboxClassicRenderer& r) { return 8.0f * r.EffectiveTextScale(r.GetBodyScale()); }

// El renglon deja sitio para los acentos de las mayusculas.
float TextTop(const XboxClassicRenderer& r) { return (CompactFlow::Step(r) - GlyphH(r)) * 0.65f; }

float RowPad(const XboxClassicRenderer& r) { return 5.0f * r.GetHeight() / 480.0f; }
float RowGap(const XboxClassicRenderer& r) { return 3.0f * r.GetHeight() / 480.0f; }
float Side(const XboxClassicRenderer& r) { return 12.0f * r.GetUiScale(); }
float DotRoom(const XboxClassicRenderer& r) { return 20.0f * r.GetUiScale(); }

float Floor(float v) { return floorf(v); }

} // namespace

CompactFlow::CompactFlow()
    : m_on(false), m_restart(false), m_key(-1), m_rowKey(-1), m_t0(0.0f), m_hidden(0), m_over(0.0f), m_count(0), m_used(0), m_listFirst(0), m_listTotal(0) {
    memset(&m_box, 0, sizeof(m_box));
    m_pool[0] = '\0';
}

CompactFlow& CompactFlow::Get() {
    static CompactFlow s_flow;
    return s_flow;
}

CompactBox CompactFlow::Picture(float frac) {
    CompactBox out = m_box;
    out.h = Floor(m_box.h * frac);
    m_box.h -= out.h;
    out.y = m_box.y + m_box.h + 4.0f;
    out.h -= 4.0f;
    return out;
}

CompactBox CompactFlow::Page(XboxClassicRenderer& r, const PadSkin& skin, const char* title, D3DCOLOR dot, float dx, float footH) {
    const float u = r.GetUiScale(), pad = Side(r), x = r.GetSafeMarginX() + dx, y = r.GetSafeMarginY();
    const float w = r.GetWidth() - 2.0f * r.GetSafeMarginX();
    const float h = Floor(r.GetHeight() - 2.0f * y - footH - (footH > 0.0f ? 8.0f * u : 0.0f));
    r.DrawBeveledPanel(x, y, w, h, 14.0f * u, 14.0f * u, skin.panelTop, skin.panelBot, skin.panelEdge, skin.panelSheen);
    const float s = r.GetBodyScale() * 1.25f, top = y + pad * 0.8f + 3.0f * r.GetHeight() / 480.0f;
    const float room = dot ? 22.0f * u : 0.0f, textH = 8.0f * r.EffectiveTextScale(s);
    paddraw::Put(r, x + pad, top, w - 2.0f * pad - room, s, r.GetBodyScale(), skin.limeTop, title);
    if (dot) r.DrawCircleSolid(x + w - pad - 7.0f * u, top + textH * 0.5f, 6.0f * u, dot, dot, 14);
    const float line = Floor(top + textH + 5.0f * u);
    r.DrawLine2D(x + pad, line, x + w - pad, line, skin.panelEdge, skin.panelEdge);
    CompactBox b;
    b.x = x + pad;
    b.w = w - 2.0f * pad;
    b.y = line + 6.0f * u;
    b.h = y + h - pad * 0.7f - b.y;
    return b;
}

void CompactFlow::Begin(int key, const CompactBox& box) {
    m_on = true;
    m_restart = m_restart || key != m_key;
    m_key = key;
    m_box = box;
    m_count = m_used = 0;
    m_listFirst = m_listTotal = 0;
}

void CompactFlow::List(int cursor, int total, int& first, int& shown) {
    if (!m_on) return;
    shown = total < 30 ? total : 30;
    first = cursor - 15;
    if (first > total - shown) first = total - shown;
    if (first < 0) first = 0;
    SetList(first, total);
}

CompactFlow::Item* CompactFlow::Add(Kind kind, D3DCOLOR col) {
    if (m_count >= kMaxItems) return NULL;
    Item* it = &m_item[m_count++];
    it->kind = kind;
    it->col = col;
    it->dot = 0u;
    it->text = it->badge = -1;
    it->a = it->b = 0.0f;
    it->selected = false;
    return it;
}

int CompactFlow::Store(const char* text) {
    if (!text || !text[0]) return -1;
    int len = static_cast<int>(strlen(text));
    if (len > kPool - 1 - m_used) {
        len = kPool - 1 - m_used;
        while (len > 0 && (text[len] & 0xC0) == 0x80) --len;
    }
    if (len <= 0) return -1;
    const int at = m_used;
    memcpy(m_pool + at, text, static_cast<size_t>(len));
    m_pool[at + len] = '\0';
    m_used += len + 1;
    if (m_used > kPool - 1) m_used = kPool - 1;
    return at;
}

void CompactFlow::Text(D3DCOLOR col, const char* text) {
    const int at = Store(text);
    if (at < 0) return;
    Item* it = Add(IT_TEXT, col | 0xFF000000u);
    if (it) it->text = at;
}

void CompactFlow::Status(D3DCOLOR dot, D3DCOLOR col, const char* text) {
    const int at = Store(text);
    if (at < 0) return;
    Item* it = Add(IT_STATUS, col | 0xFF000000u);
    if (it) {
        it->text = at;
        it->dot = dot | 0xFF000000u;
    }
}

void CompactFlow::Row(const char* label, const char* badge, bool selected, D3DCOLOR labelCol) {
    Item* it = Add(IT_ROW, labelCol);
    if (!it) return;
    it->text = Store(label);
    it->badge = Store(badge);
    it->selected = selected;
}

void CompactFlow::Bar(float frac, D3DCOLOR col) {
    Item* it = Add(IT_BAR, col);
    if (it) it->a = frac < 0.0f ? 0.0f : frac > 1.0f ? 1.0f : frac;
}

void CompactFlow::Meter(const char* label, float level, float peak, D3DCOLOR tint) {
    Item* it = Add(IT_METER, tint);
    if (!it) return;
    it->text = Store(label);
    it->a = level;
    it->b = peak;
}

float CompactFlow::Step(const XboxClassicRenderer& r) { return Floor(GlyphH(r) * 1.32f + 0.5f); }

int CompactFlow::Lines(const XboxClassicRenderer& r, float w, const char* text) { return CountLines(text, Fit(r, w), Wide(r)); }

float CompactFlow::Paragraph(XboxClassicRenderer& r, float x, float y, float w, D3DCOLOR col, const char* text, TextAlign align) {
    const int fit = Fit(r, w);
    for (const char* p = SkipSpaces(text); *p;) {
        const char* end = LineEnd(p, fit, Wide(r));
        DrawSpan(r, x, y + TextTop(r), col, p, end, align, (col & 0xFF00u) > 0x5000u);
        y += Step(r);
        p = SkipSpaces(end);
    }
    return y;
}

float CompactFlow::Players(XboxClassicRenderer& r, const PadSkin& skin, float x, float y, float w, int on, unsigned used) {
    const float gap = RowGap(r) * 2.0f, pw = (w - 3.0f * gap) * 0.25f, h = Step(r) + RowPad(r) * 0.6f;
    for (int p = 0; p < 4; ++p) {
        const float px = x + static_cast<float>(p) * (pw + gap);
        const bool sel = p == on, have = ((used >> p) & 1u) != 0u;
        char label[4] = { 'P', static_cast<char>('1' + p), '\0', '\0' };
        r.DrawBeveledPanel(px, y, pw, h, 5.0f, 5.0f, sel ? skin.limeTop : skin.panelTop, sel ? skin.limeBot : skin.panelBot,
                           skin.panelEdge, skin.panelSheen);
        DrawSpan(r, px + pw * 0.5f, y + TextTop(r) + RowPad(r) * 0.3f, sel ? skin.textDark : have ? skin.textLight : skin.textDim,
                 label, label + 2, TEXT_ALIGN_CENTER, true);
        // Con mando, un punto encendido.
        const D3DCOLOR dot = have ? D3DCOLOR_ARGB(255, 70, 230, 70) : D3DCOLOR_ARGB(255, 60, 80, 60);
        r.DrawCircleSolid(px + pw - h * 0.5f, y + h * 0.5f, h * 0.2f, dot, sel ? skin.textDark : dot, 12);
    }
    return Floor(y + h + RowGap(r) * 1.5f);
}

void CompactFlow::Sections(int& firstRow, int& endRow) const {
    firstRow = endRow = m_count;
    for (int i = 0; i < m_count; ++i) {
        if (m_item[i].kind != IT_ROW) continue;
        if (firstRow == m_count) firstRow = i;
        endRow = i + 1;
    }
}

int CompactFlow::SectionLines(const XboxClassicRenderer& r, int from, int to, float w) const {
    int n = 0;
    for (int i = from; i < to; ++i) {
        const Item& it = m_item[i];
        if (it.kind == IT_TEXT) n += CountLines(m_pool + it.text, Fit(r, w), Wide(r));
        else if (it.kind == IT_STATUS) n += CountLines(m_pool + it.text, Fit(r, w - DotRoom(r)), Wide(r));
        else ++n;
    }
    return n;
}

float CompactFlow::RowHeight(const XboxClassicRenderer& r, const Item& it, float w, bool& split) const {
    split = false;
    if (it.kind != IT_ROW) {
        const int at = static_cast<int>(&it - m_item);
        return static_cast<float>(SectionLines(r, at, at + 1, w - 2.0f * Side(r))) * Step(r) + RowPad(r);
    }
    const int fit = Fit(r, w - 2.0f * Side(r));
    const char* label = it.text >= 0 ? m_pool + it.text : "";
    const char* badge = it.badge >= 0 ? m_pool + it.badge : "";
    int lines = CountLines(label, fit, Wide(r));
    if (badge[0]) {
        // En la misma linea si queda un hueco de dos letras; si no, el valor va debajo.
        if (lines > 1 || Text_SpanHalves(label, label + strlen(label), Wide(r)) + 4 + Text_SpanHalves(badge, badge + strlen(badge), Wide(r)) > fit) {
            split = true;
            lines += CountLines(badge, fit, Wide(r));
        }
    }
    if (lines < 1) lines = 1;
    return Floor(static_cast<float>(lines) * Step(r) + RowPad(r) + 0.5f);
}

void CompactFlow::DrawSection(XboxClassicRenderer& r, const PadSkin& skin, int from, int to, float x, float y, float w,
                              int visible, int total, float t) {
    if (visible <= 0 || total <= 0) return;
    const float step = Step(r);
    int skip = 0;
    if (total > visible) {
        // Tres segundos quieto en cada extremo y una linea cada 1,2 s.
        const int over = total - visible;
        const float move = static_cast<float>(over) * 1.2f, cycle = move + 6.0f;
        float at = fmodf(t, cycle) - 3.0f;
        skip = at <= 0.0f ? 0 : static_cast<int>(at / 1.2f) + 1;
        if (skip > over) skip = over;
        const float barH = static_cast<float>(visible) * step - 2.0f;
        const float thumb = barH * static_cast<float>(visible) / static_cast<float>(total);
        const float barX = x + w + Side(r) * 0.35f;
        r.DrawRectSolid(barX, y, 3.0f, barH, (skin.panelEdge & 0x00FFFFFFu) | 0x50000000u);
        r.DrawRectSolid(barX, y + (barH - thumb) * static_cast<float>(skip) / static_cast<float>(over), 3.0f, thumb, skin.limeTop);
    }
    int line = 0;
    for (int i = from; i < to; ++i) {
        const Item& it = m_item[i];
        const char* p = it.text >= 0 ? SkipSpaces(m_pool + it.text) : "";
        const float indent = it.kind == IT_STATUS ? DotRoom(r) : 0.0f;
        if (it.kind == IT_BAR || it.kind == IT_METER) {
            const int at = line++ - skip;
            if (at < 0 || at >= visible) continue;
            const float ly = y + static_cast<float>(at) * step, bh = step * 0.55f, by = ly + (step - bh) * 0.5f;
            float bx = x;
            if (*p) {
                // Todos los medidores empiezan en el mismo sitio.
                int longest = 0;
                for (int k = from; k < to; ++k) {
                    if (m_item[k].kind != IT_METER || m_item[k].text < 0) continue;
                    const char* s = m_pool + m_item[k].text;
                    const int n = Text_SpanHalves(s, s + strlen(s), Wide(r));
                    if (n > longest) longest = n;
                }
                DrawSpan(r, x, ly + TextTop(r), it.col, p, p + strlen(p), TEXT_ALIGN_LEFT, true);
                bx = x + (static_cast<float>(longest) * 0.5f + 1.0f) * r.TextAdvance(r.GetBodyScale());
            }
            const float bw = x + w - bx;
            r.DrawRectSolid(bx, by, bw, bh, D3DCOLOR_ARGB(255, 12, 38, 18));
            if (it.kind == IT_BAR) {
                if (it.a > 0.0f) r.DrawRectSolid(bx, by, bw * it.a, bh, it.col);
                continue;
            }
            const int segs = 20;
            const float segW = bw / static_cast<float>(segs);
            for (int s = 0; s < segs; ++s) {
                const float frac = static_cast<float>(s + 1) / static_cast<float>(segs);
                if (it.a < frac - 0.02f && fabsf(it.b - frac) >= 1.0f / static_cast<float>(segs)) continue;
                r.DrawRectSolid(bx + static_cast<float>(s) * segW + 1.0f, by, segW - 2.0f, bh,
                                frac > 0.84f ? D3DCOLOR_ARGB(255, 235, 65, 45) : it.col);
            }
            continue;
        }
        const int fit = Fit(r, w - indent);
        for (bool first = true; *p; first = false) {
            const char* end = LineEnd(p, fit, Wide(r));
            const int at = line++ - skip;
            if (at >= 0 && at < visible) {
                const float ly = y + static_cast<float>(at) * step;
                if (first && it.kind == IT_STATUS) {
                    r.DrawCircleSolid(x + indent * 0.4f, ly + step * 0.5f, 5.5f * r.GetUiScale(), it.dot, it.dot, 14);
                }
                DrawSpan(r, x + indent, ly + TextTop(r), it.col, p, end, TEXT_ALIGN_LEFT, true);
            }
            p = SkipSpaces(end);
        }
    }
}

void CompactFlow::DrawRow(XboxClassicRenderer& r, const PadSkin& skin, const Item& it, float x, float y, float w, float h, bool split) {
    if (it.kind != IT_ROW) {
        const int at = static_cast<int>(&it - m_item);
        const int n = SectionLines(r, at, at + 1, w - 2.0f * Side(r));
        DrawSection(r, skin, at, at + 1, x + Side(r), y + RowPad(r) * 0.5f, w - 2.0f * Side(r), n, n, 0.0f);
        return;
    }
    const float u = r.GetUiScale();
    if (it.selected) {
        r.DrawBeveledPanel(x, y, w, h, 8.0f * u, 8.0f * u, skin.limeTop, skin.limeBot,
                           D3DCOLOR_ARGB(255, 235, 255, 165), D3DCOLOR_ARGB(80, 255, 255, 220));
    } else {
        r.DrawBeveledPanel(x, y, w, h, 6.0f * u, 6.0f * u, D3DCOLOR_ARGB(118, 6, 27, 10), D3DCOLOR_ARGB(148, 3, 16, 6),
                           (skin.panelEdge & 0x00FFFFFFu) | 0x64000000u, (skin.panelSheen & 0x00FFFFFFu) | 0x24000000u);
    }
    const int fit = Fit(r, w - 2.0f * Side(r));
    const float step = Step(r), left = x + Side(r), right = x + w - Side(r);
    const D3DCOLOR lc = it.selected ? skin.textDark : it.col ? it.col : skin.textLight, rc = it.selected ? skin.textDark : skin.limeTop;
    float ly = y + RowPad(r) * 0.5f + TextTop(r) * 0.8f;
    const float first = ly;
    if (it.text >= 0) {
        for (const char* p = SkipSpaces(m_pool + it.text); *p; ly += step) {
            const char* end = LineEnd(p, fit, Wide(r));
            DrawSpan(r, left, ly, lc, p, end, TEXT_ALIGN_LEFT, !it.selected);
            p = SkipSpaces(end);
        }
    }
    if (it.badge < 0) return;
    if (!split) ly = first;
    for (const char* p = SkipSpaces(m_pool + it.badge); *p; ly += step) {
        const char* end = LineEnd(p, fit, Wide(r));
        DrawSpan(r, right, ly, rc, p, end, TEXT_ALIGN_RIGHT, !it.selected);
        p = SkipSpaces(end);
    }
}

void CompactFlow::Draw(XboxClassicRenderer& r, const PadSkin& skin, float timeSec) {
    const float x = m_box.x, y = m_box.y, w = m_box.w, h = m_box.h;
    m_on = false;
    m_hidden = 0;
    m_over = 0.0f;
    // Otra fila elegida: otra explicacion, desde el principio.
    int at = -1;
    for (int i = 0; i < m_count; ++i) if (m_item[i].kind == IT_ROW && m_item[i].selected) at = m_listFirst + i;
    if (at != m_rowKey) m_restart = true;
    m_rowKey = at;
    if (m_restart) {
        m_t0 = timeSec;
        m_restart = false;
    }
    const float t = timeSec - m_t0, step = Step(r), air = RowPad(r), gap = RowGap(r);
    int a, b;
    Sections(a, b);
    const int head = SectionLines(r, 0, a, w), foot = SectionLines(r, b, m_count, w);
    if (a >= b) {
        const int fit = static_cast<int>(h / step);
        m_hidden = head > fit ? head - fit : 0;
        DrawSection(r, skin, 0, m_count, x, y, w, head < fit ? head : fit, head, t);
        return;
    }
    bool split;
    float rows = 0.0f, least = 0.0f;
    for (int i = a; i < b; ++i) {
        const float rh = RowHeight(r, m_item[i], w, split) + gap;
        rows += rh;
        if (i < a + 4) least += rh;
    }
    // Todo entero si cabe. Si no, la lista guarda unas cuatro filas y el resto se reparte.
    int showHead = head, showFoot = foot;
    const float airH = head ? air : 0.0f, airF = foot ? air : 0.0f;
    float listH = h - static_cast<float>(head + foot) * step - airH - airF;
    if (listH < rows && listH < least) {
        int lines = static_cast<int>((h - least - airH - airF) / step);
        if (lines < 2) lines = 2;
        const int half = lines / 2;
        showFoot = foot < lines - half ? foot : (head < half ? lines - head : lines - half);
        if (showFoot > foot) showFoot = foot;
        showHead = lines - showFoot;
        if (showHead > head) showHead = head;
        listH = h - static_cast<float>(showHead + showFoot) * step - airH - airF;
    }
    m_hidden = head - showHead + foot - showFoot;
    DrawSection(r, skin, 0, a, x, y, w, showHead, head, t);
    DrawSection(r, skin, b, m_count, x, y + h - static_cast<float>(showFoot) * step, w, showFoot, foot, t);

    // Con barra las filas son mas estrechas, y alguna puede necesitar otro renglon.
    const int total = m_listTotal > b - a ? m_listTotal : b - a;
    const bool bar = total > b - a || rows - gap > listH;
    const float rowW = bar ? w - 8.0f : w;

    // Ventana alrededor del cursor: crece hacia abajo y hacia arriba mientras quepa.
    int sel = a;
    for (int i = a; i < b; ++i) if (m_item[i].selected) sel = i;
    int lo = sel, hi = sel + 1;
    float used = RowHeight(r, m_item[sel], rowW, split);
    for (bool more = true; more;) {
        more = false;
        if (hi < b) {
            const float rh = RowHeight(r, m_item[hi], rowW, split) + gap;
            if (used + rh <= listH) { used += rh; ++hi; more = true; }
        }
        if (lo > a) {
            const float rh = RowHeight(r, m_item[lo - 1], rowW, split) + gap;
            if (used + rh <= listH) { used += rh; --lo; more = true; }
        }
    }
    float ry = y + static_cast<float>(showHead) * step + airH;
    if (bar) {
        const float barH = listH - 2.0f;
        float thumb = barH * static_cast<float>(hi - lo) / static_cast<float>(total);
        if (thumb < 10.0f) thumb = 10.0f;
        const float frac = static_cast<float>(m_listFirst + lo - a) / static_cast<float>(total - (hi - lo));
        r.DrawRectSolid(x + w - 4.0f, ry, 4.0f, barH, (skin.panelEdge & 0x00FFFFFFu) | 0x50000000u);
        r.DrawRectSolid(x + w - 4.0f, ry + (barH - thumb) * (frac > 1.0f ? 1.0f : frac), 4.0f, thumb, skin.limeTop);
    }
    for (int i = lo; i < hi; ++i) {
        const float rh = RowHeight(r, m_item[i], rowW, split);
        DrawRow(r, skin, m_item[i], x, ry, rowW, rh, split);
        ry += rh + gap;
    }
    m_over = ry - gap - (y + static_cast<float>(showHead) * step + airH + listH);
}

float CompactFlow::Prompts(XboxClassicRenderer& r, const CompactPrompt* p, int count, float x, float bottom, float w, bool draw) {
    if (count <= 0) return 0.0f;
    const float u = r.GetBodyScale() / 1.9f;         // el texto del boton sale a la escala normal
    const float circle = 12.0f * u, gap = 20.0f * u, line = Floor(2.0f * circle + 7.0f * u);
    float width[8];
    int row[8];
    int rows = 1;
    float used = 0.0f;
    if (count > 8) count = 8;
    for (int i = 0; i < count; ++i) {
        width[i] = 2.0f * circle + 7.0f * u + r.MeasureTextWidth(p[i].label, 1.9f * u);
        if (used > 0.0f && used + gap + width[i] > w) {
            ++rows;
            used = 0.0f;
        }
        used += (used > 0.0f ? gap : 0.0f) + width[i];
        row[i] = rows - 1;
    }
    if (draw) {
        for (int k = 0; k < rows; ++k) {
            float total = 0.0f;
            int n = 0;
            for (int i = 0; i < count; ++i) if (row[i] == k) { total += width[i]; ++n; }
            // Repartidos: el primero a la izquierda y el ultimo a la derecha.
            const float space = n > 1 ? (w - total) / static_cast<float>(n - 1) : 0.0f;
            const float step = rows > 1 && space > 3.0f * gap ? 3.0f * gap : space;
            float at = x;
            const float cy = bottom - (static_cast<float>(rows - 1 - k) + 0.5f) * line;
            for (int i = 0; i < count; ++i) {
                if (row[i] != k) continue;
                r.DrawButtonPrompt(at + circle, cy, p[i].btn, p[i].col, p[i].label, u);
                at += width[i] + step;
            }
        }
    }
    return static_cast<float>(rows) * line;
}
