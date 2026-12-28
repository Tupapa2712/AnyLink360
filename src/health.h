// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "health_policy.h"
#include "lang.h"
#include "mem_guard.h"
#include "stack_mark.h"

// Latidos y estado para distinguir un bloqueo de un apagado. El disco solo lo toca el
// hilo del registro.

extern HealthBeat g_healthBeats[HT_COUNT];

// En cada vuelta de un hilo, o antes de algo que puede tardar. Vale en cualquier IRQL.
void Health_Beat(int thread, const char* step);
// El hilo termina a proposito.
void Health_Stop(int thread);

struct HealthMemory {
    bool         ok;
    unsigned int titleFreeKb;
    unsigned int systemFreeKb;
    unsigned int systemPoolKb;
};
void Health_ReadMemory(HealthMemory& out);

// Freno por memoria baja (mem_guard_kb; 0 = apagado). Solo a IRQL 0.
void Health_SetMemGuard(unsigned kb);
// true: se puede abrir. physical: lo que se va a pedir son sobre todo bloques fisicos para
// USB. Si no cabe lo anota y avisa una vez, y hasta dentro de unos segundos no vuelve a mirar.
bool Health_MayOpen(const char* who, LangText notice, MemWait& wait, unsigned needBytes, bool physical);
// La reserva de verdad ha fallado: mismo aviso y misma espera.
void Health_NoMemory(const char* who, LangText notice, MemWait& wait, unsigned needBytes);

// Uso maximo de pila, solo con diag_verbose=1. El propio hilo, de vez en cuando; los que
// laten ya lo hacen en Health_Beat.
void Health_StackMark(int id);
void Health_StackLeave(int id);     // el hilo esta a punto de terminar
void Health_BeatReport(char* out, size_t cap);      // hilos en marcha y ms desde su ultimo latido
void Health_StackReport(char* out, size_t cap);     // hilo principal: lo medido, y pide otra ronda

// Hilo principal, con el registro en marcha. appsDir puede llegar tarde.
void Health_Start();
void Health_SetDir(const char* appsDir);
// Cierre a proposito del plugin: deja la marca y espera un poco a que llegue al disco.
void Health_MarkOrderly();
