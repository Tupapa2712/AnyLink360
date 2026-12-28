// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// ---------------------------------------------------------------------------
// Mini-panel rapido dentro del menu Guia de Xbox (solo dialogos nativos XAM).
//
// - Renombra el acceso "Windows Media Center" de la pestana Multimedia de
//   hud.xex mediante hooks IAT XEX2 encadenados/fail-closed.
// - Intercepta XamShowMessageBoxUI@714 para evitar el aviso de salida y
//   encadena XamLoaderLaunchTitleEx@421 como red de seguridad.
// - Abre un panel de 3 acciones: Bluetooth (guardados), Volumen de Sonido
//   (BT/USB) y Volumen de Microfono (BT/USB).
// ---------------------------------------------------------------------------

bool GuidePanel_Initialize();
void GuidePanel_Shutdown();
void GuidePanel_Tick();          // PASSIVE, llamado desde el bucle principal
void GuidePanel_SetEnabled(bool enabled);
bool GuidePanel_IsEnabled();
bool GuidePanel_HasHooks();
bool GuidePanel_IsOpen();
struct HookUse;
// Ganchos de xam para compat.cpp. 0: panel apagado o en pausa. iat: cuantos de hud.xex tiene.
int  GuidePanel_HookUses(HookUse* out, int cap, int* iat);

extern volatile long g_inAnyLinkUi;
