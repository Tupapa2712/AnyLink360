// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// internalMemory: el plugin se cargo desde la memoria interna de la consola. Si no, nunca
// se escribe en ella, aunque sea la unica unidad lista.
void LogInitEarly(bool internalMemory);
void LogInit(const char* logFilePath);
// A partir de aqui las lineas van a memoria y un hilo propio las escribe. Antes se
// escriben al momento, para que un cuelgue en el arranque deje hasta la ultima.
void LogStartWriter();
// Espera (como mucho maxMs) a que lo pendiente este en disco. Solo desde un hilo.
void LogFlush(unsigned long maxMs);
// Cierra el hilo; lo que venga despues se escribe al momento.
void LogStopWriter();
// Despierta al hilo del registro. Vale en cualquier IRQL.
void LogWake();
// Tarea periodica en el hilo del registro (cada segundo o menos).
void LogSetTick(void (*fn)(unsigned long nowMs));
void LogInfo(const char* fmt, ...);
void LogError(const char* fmt, ...);
void ShowConsoleNotification(const wchar_t* message);
// Deja el chino como lo puede pintar la fuente de esta consola (cjk_system.h).
void Cjk_FitConsole(wchar_t* text);
