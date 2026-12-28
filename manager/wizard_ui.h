// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lo que comparten los asistentes de emparejar y de Wi-Fi: cabecera de paso,
// parrafos y filas, con los colores del tema.

#include "i18n.h"
#include "pad_draw.h"

namespace wizui {

static const D3DCOLOR kWarn = D3DCOLOR_ARGB(255, 255, 190, 90);
static const D3DCOLOR kBad  = D3DCOLOR_ARGB(255, 255, 130, 110);
static const D3DCOLOR kGood = D3DCOLOR_ARGB(255, 140, 240, 130);

inline float Scale(const XboxClassicRenderer& r) { return paddraw::Clamp(1.9f * r.GetUiScale(), 1.0f, 2.8f); }
inline float Line(const XboxClassicRenderer& r) { return 8.0f * r.EffectiveTextScale(Scale(r)) * 1.55f; }

// "PASO 2 DE 6: ..." Devuelve la Y siguiente.
float Header(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, int step, int total, ManagerText name);
// Parrafo; devuelve la Y siguiente con medio renglon de aire.
float Text(XboxClassicRenderer& r, float x, float y, float w, D3DCOLOR col, const char* text, int maxLines = 6);
void Row(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, const char* label,
         const char* badge, bool selected);
// Primera fila visible para que la del cursor se vea.
int Scroll(int cursor, int count, int visible, int scroll);

} // namespace wizui
