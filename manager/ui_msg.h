// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include "i18n.h"

// Mensajes de las tareas de fondo (actualizador, firmware, HTTPS, test de
// velocidad) guardados por id y datos, no como texto: se traducen al dibujarse,
// asi que cambian de idioma en caliente aunque la tarea ya haya acabado.
// Un dato puede ser a su vez otro mensaje ("Descarga de X: <causa>").
// Los datos siguen el formato del texto en ingles (%s %d %u %lu %llu %08X...).
void UiMsgSet(char* out, size_t cap, int id, ...);

// En el idioma actual, UTF-8. Un texto que no sea un mensaje pasa igual.
const char* UiMsgText(const char* msg, char* out, size_t cap);

// Para manager.log: siempre en espanol y en ASCII, como el resto del log.
const char* UiMsgLog(const char* msg, char* out, size_t cap);

// Quita un caracter UTF-8 cortado al final (tras un _snprintf que no cupo).
void UiTrimUtf8(char* s);

// Texto que el plugin manda por IPC en su idioma de registro -> idioma actual.
// Lo desconocido (plugin mas nuevo o mas viejo) se deja tal cual.
const char* UiPluginText(const char* raw, char* out, size_t cap);
bool UiPluginTextKnown(const char* raw);
