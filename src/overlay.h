#pragma once

// ---------------------------------------------------------------------------
// Overlay de configuracion rapida de dispositivos.
//
// Se abre con LB + RB + BACK (mantenidos ~1 s) en Aurora, juegos, apps o
// dashboard. NO usa el menu del boton Guia ni el Manager: usa un dialogo
// modal de XAM desde un hilo propio, igual que hace BT360, para que se dibuje
// por encima de cualquier titulo.
// ---------------------------------------------------------------------------

bool Overlay_Initialize();
void Overlay_Shutdown();
void Overlay_Tick();          // PASSIVE, llamado desde el bucle principal
bool Overlay_IsOpen();
void Overlay_SetEnabled(bool enabled);
bool Overlay_IsEnabled();
