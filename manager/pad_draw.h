// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lo que comparten las pantallas de mandos: textos que se ajustan al hueco, marcos, la
// esfera de un stick y la lectura del mando por la IPC.

#include "pad_screen.h"

namespace paddraw {

extern AnyLinkPadMapInfo g_io;      // 4 KB: fuera de la pila; todo va en el hilo principal

float Clamp(float v, float lo, float hi);
void Put(XboxClassicRenderer& r, float x, float y, float maxW, float scale, float minScale, D3DCOLOR col,
         const char* text, TextAlign align = TEXT_ALIGN_LEFT);
// Parrafo en varias lineas. Devuelve la Y siguiente.
float Paragraph(XboxClassicRenderer& r, float x, float y, float maxW, float scale, float step, D3DCOLOR col,
                const char* text, int maxLines, TextAlign align = TEXT_ALIGN_LEFT);
void Card(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h, float u);
void StickDial(XboxClassicRenderer& r, const PadSkin& k, float cx, float cy, float rad, int sx, int sy, int deadzone);

const char* BusName(unsigned transport);
bool SamePad(const AnyLinkPadMapInfo& a, const AnyLinkPadMapInfo& b);
void ReadLive(PadHost& host, PadTap& t);
void FillDevice(const PadTap& t, PadArtDevice& d);

} // namespace paddraw
