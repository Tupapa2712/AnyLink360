// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Maqueta de una columna para SD, 4:3 y texto grande. Las pantallas dan sus textos y filas en
// orden, sin coordenadas, y aqui se reparten: lo anterior a la primera fila va arriba, lo
// posterior a la ultima abajo y la lista en medio, con la fila del cursor siempre a la vista.
// Nada se corta: los textos saltan de linea y, si aun asi no caben, avanzan solos.

#include "pad_screen.h"

struct CompactPrompt {
    char        btn;
    D3DCOLOR    col;
    const char* label;
};

struct CompactBox { float x, y, w, h; };

class CompactFlow {
public:
    // Unica: el Manager dibuja una pantalla a la vez.
    static CompactFlow& Get();

    // key cambia con la pantalla: los textos que avanzan solos vuelven al principio.
    void Begin(int key, const CompactBox& box);
    void End() { m_on = false; }
    void Resume() { m_on = true; }      // tras un End() para dibujar algo a mano
    bool On() const { return m_on; }

    void Text(D3DCOLOR col, const char* text);
    void Status(D3DCOLOR dot, D3DCOLOR col, const char* text);      // con un punto de color delante
    void Row(const char* label, const char* badge, bool selected, D3DCOLOR labelCol = 0u);
    void Bar(float frac, D3DCOLOR col);
    void Meter(const char* label, float level, float peak, D3DCOLOR tint);
    // La lista dada empieza en first de un total mayor.
    void SetList(int first, int total) { m_listFirst = first; m_listTotal = total; }
    // Igual, y cambia la ventana de la pantalla grande (first, shown) por todas las filas que
    // puedan caber alrededor del cursor. Sin la compacta en marcha no toca nada.
    void List(int cursor, int total, int& first, int& shown);

    // Aparta la parte de abajo para un dibujo; frac, del alto que queda.
    CompactBox Picture(float frac);
    const CompactBox& Box() const { return m_box; }

    void Draw(XboxClassicRenderer& r, const PadSkin& skin, float timeSec);
    // Lineas de texto que no caben a la vez en lo ultimo dibujado y avanzan solas.
    int  Hidden() const { return m_hidden; }
    // Lo que las filas pasan de su sitio; nunca mas de cero.
    float Over() const { return m_over; }

    // Panel con el titulo, sobre un pie de alto footH. Devuelve el hueco para el contenido.
    // dot: estado del plugin; 0, sin punto.
    static CompactBox Page(XboxClassicRenderer& r, const PadSkin& skin, const char* title, D3DCOLOR dot,
                           float dx, float footH);

    // Texto en varias lineas a la escala normal. Devuelve la Y siguiente.
    static float Paragraph(XboxClassicRenderer& r, float x, float y, float w, D3DCOLOR col, const char* text,
                           TextAlign align = TEXT_ALIGN_LEFT);
    static int   Lines(const XboxClassicRenderer& r, float w, const char* text);
    static float Step(const XboxClassicRenderer& r);
    // Botones del pie en una o varias lineas. Devuelve su alto; con draw=false solo mide.
    static float Prompts(XboxClassicRenderer& r, const CompactPrompt* p, int count, float x, float bottom, float w, bool draw);

    // Reparto de P1 a P4; devuelve la Y siguiente. used y on: bit por jugador.
    static float Players(XboxClassicRenderer& r, const PadSkin& skin, float x, float y, float w, int on, unsigned used);

private:
    CompactFlow();
    enum Kind { IT_TEXT = 0, IT_STATUS, IT_ROW, IT_BAR, IT_METER };
    struct Item {
        Kind     kind;
        D3DCOLOR col, dot;
        int      text, badge;       // posicion en m_pool; -1, ninguno
        float    a, b;
        bool     selected;
    };
    static const int kMaxItems = 80;
    static const int kPool = 8192;

    Item* Add(Kind kind, D3DCOLOR col);
    int   Store(const char* text);
    float RowHeight(const XboxClassicRenderer& r, const Item& it, float w, bool& split) const;
    int   SectionLines(const XboxClassicRenderer& r, int from, int to, float w) const;
    void  DrawSection(XboxClassicRenderer& r, const PadSkin& skin, int from, int to, float x, float y, float w,
                      int visible, int total, float t);
    void  DrawRow(XboxClassicRenderer& r, const PadSkin& skin, const Item& it, float x, float y, float w, float h, bool split);
    void  Sections(int& firstRow, int& endRow) const;

    bool  m_on, m_restart;
    int   m_key, m_rowKey;
    float m_t0;
    int   m_hidden;
    float m_over;
    CompactBox m_box;
    int   m_count, m_used;
    int   m_listFirst, m_listTotal;
    Item  m_item[kMaxItems];
    char  m_pool[kPool];
};

// Donde dibujan las pantallas del Manager. Con CompactFlow en marcha los textos y las filas van
// a su lista y los marcos sobran; si no, todo pasa igual al renderer.
class ScreenCanvas {
public:
    explicit ScreenCanvas(XboxClassicRenderer& r) : m_r(r) {}
    static bool Flow() { return CompactFlow::Get().On(); }

    void DrawTextFitted(float x, float y, float maxW, float maxScale, float minScale, D3DCOLOR col, const char* text,
                        TextAlign align = TEXT_ALIGN_LEFT, bool shadow = true) {
        if (Flow()) CompactFlow::Get().Text(col, text);
        else m_r.DrawTextFitted(x, y, maxW, maxScale, minScale, col, text, align, shadow);
    }
    void DrawTextTruncated(float x, float y, float maxW, float scale, D3DCOLOR col, const char* text,
                           TextAlign align = TEXT_ALIGN_LEFT, bool shadow = true) {
        if (Flow()) CompactFlow::Get().Text(col, text);
        else m_r.DrawTextTruncated(x, y, maxW, scale, col, text, align, shadow);
    }
    void DrawTextWrapped(float x, float y, float maxW, float scale, float lineH, D3DCOLOR col, const char* text, int maxLines) {
        if (Flow()) CompactFlow::Get().Text(col, text);
        else m_r.DrawTextWrapped(x, y, maxW, scale, lineH, col, text, maxLines);
    }
    // Flechas de una lista: en la compacta lo dice su barra.
    void DrawArrow(float x, float y, float scale, D3DCOLOR col, const char* text) {
        if (!Flow()) m_r.DrawText(x, y, scale, col, text);
    }
    void DrawBeveledPanel(float x, float y, float w, float h, float cutTL, float cutBR, D3DCOLOR top, D3DCOLOR bot,
                          D3DCOLOR edge, D3DCOLOR sheen) {
        if (!Flow()) m_r.DrawBeveledPanel(x, y, w, h, cutTL, cutBR, top, bot, edge, sheen);
    }
    void DrawRectSolid(float x, float y, float w, float h, D3DCOLOR col) { if (!Flow()) m_r.DrawRectSolid(x, y, w, h, col); }
    void DrawRectGrad(float x, float y, float w, float h, D3DCOLOR top, D3DCOLOR bot) {
        if (!Flow()) m_r.DrawRectGrad(x, y, w, h, top, bot);
    }
    void DrawLine2D(float x0, float y0, float x1, float y1, D3DCOLOR c0, D3DCOLOR c1) {
        if (!Flow()) m_r.DrawLine2D(x0, y0, x1, y1, c0, c1);
    }
    // Barra de progreso: solo en la compacta; la otra la dibuja cada pantalla.
    void FlowBar(unsigned long percent, D3DCOLOR col) {
        if (Flow()) CompactFlow::Get().Bar(static_cast<float>(percent > 100ul ? 100ul : percent) / 100.0f, col);
    }

private:
    ScreenCanvas& operator=(const ScreenCanvas&);
    XboxClassicRenderer& m_r;
};
