// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Cambia una clave de un perfil por juego (docs\extra\PERFILES.md) sin tocar lo demas: los
// comentarios y las claves que este Manager no conozca se quedan como estan.

#include "title_profile.h"

static const int PROFCFG_SECTION = 24;

// Nombre de la seccion en el archivo, con corchetes.
void ProfileCfg_Section(int kind, int cls, unsigned vid, unsigned pid, char* out, int cap);
// section "" es lo de antes de la primera seccion (version y name). value NULL quita la clave.
// false: no cabe, y text queda igual. cap incluye el cero final.
bool ProfileCfg_Set(char* text, int cap, const char* section, const char* key, const char* value);
// Deja s en una linea que el archivo admite como nombre.
void ProfileCfg_CleanName(char* s);
// "4D5307E6" o "0x4D5307E6"; 0 si no vale.
u32 ProfileCfg_ParseId(const char* s);
