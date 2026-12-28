// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ---------------------------------------------------------------------------
// Puerta de emulacion por titulo.
//
// Por defecto, cualquier mando HID (USB/BT) se traduce a un mando Xbox 360
// virtual. Hay aplicaciones que NO deben recibir esa emulacion (por ejemplo
// emuladores de Wii/GameCube que gestionan sus propios mandos). Aqui se guarda
// una lista de Title IDs excluidos:
//
//   <Apps>\exceptions.ini   ->  exception=0x415607D1
//   <Apps>\seen_titles.txt  ->  titulos que el plugin ha visto arrancar
//
// El Manager lee ambas listas por IPC. Codigo puro (sin XDK/USBD): se compila
// y se prueba tambien en host.
// ---------------------------------------------------------------------------

static const int TITLE_GATE_MAX_EXCEPTIONS = 32;
static const int TITLE_GATE_MAX_SEEN       = 64;

void TitleGate_Reset();
void TitleGate_SetAppsDir(const char* appsDir);

// Carga/guarda exceptions.ini y seen_titles.txt. El llamador debe serializar
// el acceso (el plugin usa una seccion critica propia).
bool TitleGate_Load();
bool TitleGate_Save();
bool TitleGate_LoadSeen();
bool TitleGate_SaveSeen();

// true = el titulo esta excluido (NO inyectar mando virtual).
bool TitleGate_IsExcluded(unsigned int titleId);
// Devuelve true si la lista cambio (nuevo o actualizado).
bool TitleGate_SetExcluded(unsigned int titleId, bool excluded);
bool TitleGate_Remove(unsigned int titleId);

int  TitleGate_Count();
unsigned int TitleGate_GetAt(int idx);

// Registra un titulo visto. Devuelve true si era nuevo.
bool TitleGate_MarkSeen(unsigned int titleId);
bool TitleGate_IsSeen(unsigned int titleId);
int  TitleGate_SeenCount();
unsigned int TitleGate_GetSeenAt(int idx);

// Acepta "0x415607D1", "415607D1" o "415607D1 " (1..8 digitos hex).
unsigned int TitleGate_ParseId(const char* text);
