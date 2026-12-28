// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Dibujo del teclado en pantalla (X3). Lo escrito no se junta en ninguna cadena:
// cada letra se pinta sola y su memoria se borra.

#include "osk.h"
#include "pad_screen.h"      // PadSkin: los colores del tema

// title y hint en UTF-8. Ocupa toda la pantalla, dentro de los margenes.
void OskDraw(XboxClassicRenderer& r, const Osk& osk, const PadSkin& skin, const char* title, const char* hint, float timeSec);

#ifdef OSK_TEST
// Para las pruebas: cada texto pintado, con su caja. cut: no cabia.
struct OskTextProbe { float x0, y0, x1, y1; bool cut, popup; char text[96]; };
extern OskTextProbe g_oskText[256];
extern int g_oskTextCount;
#endif
