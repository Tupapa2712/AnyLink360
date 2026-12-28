// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Edicion de los archivos de mapeo por secciones y exportacion a es_input.cfg. Logica pura.
// El formato esta en docs\MAPEO_MANDOS.md; lo lee src\pad_map_parse.cpp.

#include "pad_map.h"

static const int PADCFG_TEXT_CAP = ANYLINK_PADMAP_TEXT;     // tope de la IPC, con el cero final

// "button 3", "hat 0 1", "axis 2 full"... Cadena vacia si no es un origen.
void PadCfg_Source(u8 src, char* out, int cap);

// title 0 = lo comun ([global] y lo escrito antes de cualquier seccion).
bool PadCfg_HasSection(const char* text, int len, u32 title);
// Cambia solo esa seccion; el resto queda igual, comentarios incluidos. body "" la quita.
// Devuelve la longitud, o -1 si no cabe.
int PadCfg_ReplaceSection(const char* text, int len, u32 title, const char* body, char* out, int cap);
// false: solo quedan comentarios y lineas en blanco, asi que el archivo sobra.
bool PadCfg_HasContent(const char* text, int len);
// Escribe las reglas y opciones de m, una por linea. clearInvert: anula las inversiones que
// una seccion de juego heredaria de [global].
int PadCfg_Body(const PadMap& m, bool clearInvert, char* out, int cap);

enum PadExport { PADEXP_OK = 0, PADEXP_KNOWN_PAD, PADEXP_NO_MAP, PADEXP_TOO_BIG };
// es_input.cfg de RetroBat con este mando. Solo para mandos genericos: en los demas AnyLink
// no numera botones y ejes como Windows. skipped: entradas que ese formato no sabe expresar.
PadExport PadCfg_EsInput(const PadMap& m, const AnyLinkPadLive& live, unsigned vid, unsigned pid,
                         const char* name, char* out, int cap, int& skipped);
