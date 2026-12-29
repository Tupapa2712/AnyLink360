// SPDX-License-Identifier: GPL-3.0-or-later
#include "osk_view.h"
#include "osk_layouts.h"
#include "i18n.h"
#include "text_cells.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef OSK_TEST
OskTextProbe g_oskText[256];
int g_oskTextCount = 0;
static bool s_popup = false;
#endif

namespace {

const D3DCOLOR kNoteColor = D3DCOLOR_ARGB(255, 255, 205, 110);

void Probe(XboxClassicRenderer& r, float x, float y, float maxW, float scale, float minScale, const char* text,
           TextAlign align) {
#ifdef OSK_TEST
    if (!text[0] || g_oskTextCount >= 256) return;
    OskTextProbe& p = g_oskText[g_oskTextCount++];
    const ManagerTextFitResult f = r.FitText(r.TextCells(text), maxW, scale, minScale);
    const float tw = f.truncated ? maxW : r.MeasureTextWidth(text, f.scale);
    p.cut = f.truncated || !f.canDraw;
    p.popup = s_popup;
    p.x0 = align == TEXT_ALIGN_CENTER ? x - tw * 0.5f : align == TEXT_ALIGN_RIGHT ? x - tw : x;
    p.x1 = p.x0 + tw;
    p.y0 = y;
    p.y1 = y + 8.0f * r.EffectiveTextScale(f.scale);
    strncpy(p.text, text, sizeof(p.text) - 1);
    p.text[sizeof(p.text) - 1] = '\0';
#else
    (void)r; (void)x; (void)y; (void)maxW; (void)scale; (void)minScale; (void)text; (void)align;
#endif
}

void Put(XboxClassicRenderer& r, float x, float y, float maxW, float scale, D3DCOLOR col, const char* text,
         TextAlign align = TEXT_ALIGN_LEFT) {
    Probe(r, x, y, maxW, scale, 1.0f, text, align);
    r.DrawTextFitted(x, y, maxW, scale, 1.0f, col, text, align, (col & 0xFF00u) > 0x5000u);    // sobre fondo claro, sin sombra
}

// Texto centrado en una caja.
void Center(XboxClassicRenderer& r, float x, float y, float w, float h, float scale, D3DCOLOR col, const char* text) {
    if (!text[0]) return;
    float s = (w - 4.0f) / (8.0f * r.TextCells(text));
    if (s > scale) s = scale;
    Put(r, x + w * 0.5f, y + (h - 8.0f * r.EffectiveTextScale(s)) * 0.5f, w - 3.0f, s, col, text, TEXT_ALIGN_CENTER);
}

// Parrafo corto en hasta dos renglones. Devuelve la Y siguiente. draw false: solo la calcula.
float Lines(XboxClassicRenderer& r, float x, float y, float maxW, float scale, float step, D3DCOLOR col, const char* text,
            bool draw = true) {
    const int fit = static_cast<int>(maxW / r.TextAdvance(scale) + 0.01f);
    const char* p = text;
    char line[256];
    for (int n = 0; n < 2 && *p; ++n) {
        const char* end = p;
        const char* space = NULL;
        const char* gap = NULL;             // separacion entre dos botones de la leyenda
        for (int used = 0; *end; end = Text_Next(end)) {
            used += Text_Halves(end, r.WideHalves());
            if (Text_BreakBefore(p, end)) space = end;
            if (used > fit * 2) break;
            if (*end == ' ') {
                space = end;
                if (end[1] == ' ') gap = end;
            }
        }
        // Los botones de la leyenda van separados por tres espacios: se parte ahi.
        const char* cut = end;
        if (*end) cut = gap ? gap : space && *end != ' ' ? space : end;
        size_t len = static_cast<size_t>(cut - p);
        if (n == 1 && cut[0] != '\0') len = strlen(p);      // lo que sobre, que se vea cortado
        if (len > sizeof(line) - 1u) len = sizeof(line) - 1u;
        memcpy(line, p, len);
        while (len > 0u && line[len - 1u] == ' ') --len;
        line[len] = '\0';
        if (draw) Put(r, x, y, maxW, scale, col, line);
        y += step;
        p = cut;
        while (*p == ' ') ++p;
    }
    return y;
}

void Box(XboxClassicRenderer& r, float x, float y, float w, float h, D3DCOLOR fill, D3DCOLOR edge) {
    r.DrawRectSolid(x, y, w, h, fill);
    r.DrawRectSolid(x, y, w, 1.0f, edge);
    r.DrawRectSolid(x, y + h - 1.0f, w, 1.0f, edge);
    r.DrawRectSolid(x, y, 1.0f, h, edge);
    r.DrawRectSolid(x + w - 1.0f, y, 1.0f, h, edge);
}

const char* KeyLabel(const Osk& osk, const OskKey& k, char (&buf)[16]) {
    switch (k.kind) {
        case OSKK_CHAR:
        case OSKK_DEAD: {
            const wchar_t c = osk.Shift() != 0 ? OskUpper(k.ch) : k.ch;
            OskUtf8(c, buf);
            return buf;
        }
        case OSKK_SHIFT:   return MText(MT_OSK_SHIFT);
        case OSKK_PAGE:
            return osk.NextPage() == OSKP_LETTERS && osk.Layout() == ML_RU ? kOskPageLabelCyrillic : kOskPageLabel[osk.NextPage()];
        case OSKK_SPACE:   return MText(MT_OSK_SPACE);
        case OSKK_LEFT:    return "<";
        case OSKK_RIGHT:   return ">";
        case OSKK_DELETE:  return MText(MT_OSK_DELETE);
        case OSKK_LAYOUT:  _snprintf(buf, sizeof(buf) - 1, "%s >", MLangCode(osk.Layout())); buf[15] = '\0'; return buf;
        case OSKK_CONSOLE: return MText(MT_OSK_USE_CONSOLE);
        case OSKK_SHOW:    return MText(osk.Shown() ? MT_OSK_HIDE : MT_OSK_SHOW);
        case OSKK_CANCEL:  return MText(MT_OSK_CANCEL);
        case OSKK_OK:      return MText(MT_OSK_OK);
        default:           return "";
    }
}

// Lo que avanza una letra: una china de un nombre ya guardado ocupa mas.
float OskLetterW(const XboxClassicRenderer& r, wchar_t c, float cw) {
    char one[4];
    OskUtf8(c, one);
    const float w = r.TextCells(one) * cw;
    OskWipe(one, sizeof(one));
    return w;
}

// El texto escrito, letra a letra, con el cursor.
void DrawField(XboxClassicRenderer& r, const Osk& osk, const PadSkin& skin, float x, float y, float w, float h, float timeSec) {
    Box(r, x, y, w, h, D3DCOLOR_ARGB(235, 2, 8, 3), skin.panelEdge);
    float scale = h * 0.5f / 8.0f;
    // Que quepan al menos 32 letras; las claves largas se desplazan.
    const float most = (w - 16.0f) / (32.0f * 8.0f);
    if (scale > most) scale = most;
    const float cw = r.TextAdvance(scale);
    const float room = (static_cast<float>(static_cast<int>((w - 16.0f) / cw)) - 1.0f) * cw + 0.1f;
    const bool clear = osk.Shown();
    int first = osk.Cursor();
    for (float used = 0.0f; first > 0; --first) {
        used += OskLetterW(r, clear ? osk.Text()[first - 1] : L'*', cw);
        if (used > room) break;
    }
    const float ty = y + (h - 8.0f * r.EffectiveTextScale(scale)) * 0.5f;
    char one[4];
    float at = 0.0f, cursorAt = 0.0f;
    for (int i = first; i < osk.Length() && at <= room; ++i) {
        if (i == osk.Cursor()) cursorAt = at;
        if (clear) OskUtf8(osk.Text()[i], one);
        else { one[0] = '*'; one[1] = '\0'; }
        r.DrawText(x + 8.0f + at, ty, scale, skin.textLight, one, TEXT_ALIGN_LEFT, false);
        at += OskLetterW(r, clear ? osk.Text()[i] : L'*', cw);
        if (i + 1 == osk.Cursor()) cursorAt = at;
    }
    OskWipe(one, sizeof(one));
    const float cx = x + 8.0f + cursorAt;
    if (fmodf(timeSec, 1.0f) < 0.6f) r.DrawRectSolid(cx - 1.0f, ty - 3.0f, 2.0f, cw + 6.0f, skin.limeTop);
    if (osk.Dead() != 0) {
        char mark[4];
        OskUtf8(osk.Dead(), mark);
        r.DrawText(cx + 2.0f, ty, scale, kNoteColor, mark, TEXT_ALIGN_LEFT, false);
    }
}

} // namespace

void OskDraw(XboxClassicRenderer& r, const Osk& osk, const PadSkin& skin, const char* title, const char* hint, float timeSec) {
#ifdef OSK_TEST
    g_oskTextCount = 0;
    s_popup = false;
#endif
    r.SetOrtho2D();
    r.SetBlendAlpha();
    const float W = static_cast<float>(r.GetWidth()), H = static_cast<float>(r.GetHeight());
    r.DrawRectSolid(0.0f, 0.0f, W, H, D3DCOLOR_ARGB(232, 0, 6, 2));
    const float px = r.GetSafeMarginX(), py = r.GetSafeMarginY();
    const float pw = W - 2.0f * px, ph = H - 2.0f * py;
    const float k = ph / 432.0f;            // 432: alto util a 640x480
    r.DrawBeveledPanel(px, py, pw, ph, 14.0f * k, 14.0f * k, skin.panelTop, skin.panelBot, skin.panelEdge, skin.panelSheen);
    const float x = px + 10.0f * k, w = pw - 20.0f * k;

    float y = py + 9.0f * k;
    char page[24];
    _snprintf(page, sizeof(page) - 1, "%s  %d/%d", MLangCode(osk.Layout()), osk.PageNumber(), osk.PageCount());
    page[sizeof(page) - 1] = '\0';
    const float tagW = 100.0f * k;
    Put(r, x, y, w - tagW - 8.0f * k, 2.0f * k, skin.limeTop, title);
    Put(r, x + w, y + 2.0f * k, tagW, 1.25f * k, skin.textDim, page, TEXT_ALIGN_RIGHT);
    y += 24.0f * k;
    // En la compacta la letra es mas alta: el renglon se mide.
    const float lineStep = r.Compact() ? 8.0f * r.EffectiveTextScale(1.2f * k) * 1.1f : 0.0f;
    const float hintEnd = Lines(r, x, y, w, 1.2f * k, r.Compact() ? lineStep : 12.0f * k, skin.textLight, hint);
    y += 27.0f * k;
    if (r.Compact() && hintEnd + 3.0f * k > y) y = hintEnd + 3.0f * k;

    DrawField(r, osk, skin, x, y, w, 36.0f * k, timeSec);
    y += 40.0f * k;

    char count[24];
    const bool bytes = osk.Field().maxBytes < osk.Field().maxChars * 3;
    const bool byBytes = bytes && osk.Field().maxBytes <= osk.Field().maxChars && !osk.Field().basicOnly;
    _snprintf(count, sizeof(count) - 1, "%d/%d", byBytes ? osk.Bytes() : osk.Length(), byBytes ? osk.Field().maxBytes : osk.Field().maxChars);
    count[sizeof(count) - 1] = '\0';
    const float countW = 70.0f * k;
    Put(r, x + w, y, countW, 1.2f * k, skin.textDim, count, TEXT_ALIGN_RIGHT);
    char note[200];
    note[0] = '\0';
    D3DCOLOR noteCol = kNoteColor;
    switch (osk.Note()) {
        case OSKN_FULL:  _snprintf(note, sizeof(note) - 1, "%s", MText(MT_OSK_FULL)); break;
        case OSKN_BASIC: _snprintf(note, sizeof(note) - 1, "%s", MText(MT_OSK_BASIC)); break;
        case OSKN_SHORT: _snprintf(note, sizeof(note) - 1, MText(MT_OSK_SHORT), osk.Field().minChars > 1 ? osk.Field().minChars : 1); break;
        case OSKN_INVALID: _snprintf(note, sizeof(note) - 1, "%s", MText(osk.Field().password ? MT_WIFI_BAD_PASS : MT_WIFI_BAD_SSID)); break;
        default:
            if (osk.CanCompose()) { _snprintf(note, sizeof(note) - 1, "%s", MText(MT_OSK_HOLD)); noteCol = skin.textDim; }
            break;
    }
    note[sizeof(note) - 1] = '\0';
    const float noteEnd = Lines(r, x, y, w - countW - 8.0f * k, 1.15f * k, r.Compact() ? lineStep : 11.0f * k, noteCol, note);
    y += 25.0f * k;
    if (r.Compact() && noteEnd + 3.0f * k > y) y = noteEnd + 3.0f * k;

    // Teclado: seis filas de doce unidades.
    float helpH = 52.0f * k, helpStep = 11.5f * k;
    if (r.Compact()) {      // la letra es mas alta: sitio para los renglones que salgan
        helpStep = 8.0f * r.EffectiveTextScale(1.1f * k) * 1.2f;
        helpH = Lines(r, x, 0.0f, w, 1.1f * k, helpStep, 0u, MText(MT_OSK_HELP1), false);
        helpH = Lines(r, x, helpH, w, 1.1f * k, helpStep, 0u, MText(MT_OSK_HELP2), false) + 7.0f * k;
    }
    const float rowH = (py + ph - helpH - y) / kOskRows;
    float gridW = w;
    if (gridW > rowH * 1.55f * kOskCols) gridW = rowH * 1.55f * kOskCols;
    const float gx = x + (w - gridW) * 0.5f, unit = gridW / kOskCols;
    const float gap = 2.0f * k;
    float popX = 0.0f, popY = 0.0f;
    for (int row = 0; row < kOskRows; ++row) {
        for (int col = 0; col < osk.Count(row); ++col) {
            const OskKey& key = osk.Key(row, col);
            const float kx = gx + osk.Left(row, col) * unit * 0.5f + gap * 0.5f;
            const float ky = y + row * rowH + gap * 0.5f;
            const float kw = key.w * unit - gap, kh = rowH - gap;
            const bool sel = row == osk.Row() && col == osk.Col();
            const bool on = (key.kind == OSKK_SHIFT && osk.Shift() != 0) || (key.kind == OSKK_DEAD && osk.Dead() == key.ch);
            D3DCOLOR fill = key.kind == OSKK_CHAR || key.kind == OSKK_DEAD ? D3DCOLOR_ARGB(235, 20, 66, 27) : D3DCOLOR_ARGB(235, 11, 40, 16);
            D3DCOLOR text = skin.textLight;
            if (sel) { fill = skin.limeTop; text = skin.textDark; }
            else if (on) { fill = skin.limeBot; text = skin.textDark; }
            if (osk.Disabled(key)) { fill = sel ? D3DCOLOR_ARGB(255, 110, 120, 100) : D3DCOLOR_ARGB(150, 16, 26, 18); text = D3DCOLOR_ARGB(255, 92, 112, 90); }
            Box(r, kx, ky, kw, kh, fill, skin.panelEdge);
            if (key.kind == OSKK_SHIFT && osk.Shift() == 2) r.DrawRectSolid(kx + kw * 0.2f, ky + kh - 5.0f * k, kw * 0.6f, 2.0f * k, text);
            char buf[16];
            const bool glyph = key.kind == OSKK_CHAR || key.kind == OSKK_DEAD;
            Center(r, kx, ky, kw, kh, (glyph ? 2.3f : 1.3f) * k, text, KeyLabel(osk, key, buf));
            if (sel) { popX = kx + kw * 0.5f; popY = ky; }
        }
    }

    float hy = py + ph - helpH + 3.0f * k;
    hy = Lines(r, x, hy, w, 1.1f * k, helpStep, skin.textDim, MText(MT_OSK_HELP1));
    Lines(r, x, hy + 1.0f * k, w, 1.1f * k, helpStep, skin.textDim, MText(MT_OSK_HELP2));

    if (osk.Popup()) {
#ifdef OSK_TEST
        s_popup = true;
#endif
        const float cw = 32.0f * k, ch = 38.0f * k;
        const float bw = osk.PopupCount() * cw + 8.0f * k;
        float bx = popX - bw * 0.5f;
        if (bx < x) bx = x;
        if (bx + bw > x + w) bx = x + w - bw;
        const float by = popY - ch - 10.0f * k;
        Box(r, bx, by, bw, ch + 8.0f * k, D3DCOLOR_ARGB(255, 4, 18, 8), skin.limeTop);
        for (int i = 0; i < osk.PopupCount(); ++i) {
            const float ix = bx + 4.0f * k + i * cw;
            const bool sel = i == osk.PopupSel();
            if (sel) r.DrawRectSolid(ix, by + 4.0f * k, cw, ch, skin.limeTop);
            char one[4];
            OskUtf8(osk.PopupChar(i), one);
            Center(r, ix, by + 4.0f * k, cw, ch, 2.3f * k, sel ? skin.textDark : skin.textLight, one);
        }
    }
}
