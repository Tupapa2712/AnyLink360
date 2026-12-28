// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Hilo de los respaldos (X6): nada de leer discos ni calcular la clave en el hilo que dibuja.
// Una tarea a la vez. La respuesta solo se lee con la tarea terminada.

#include "backup_job.h"

enum BackupOp { BKOP_SCAN = 0, BKOP_CREATE, BKOP_OPEN, BKOP_UNLOCK, BKOP_CHECK, BKOP_PREPARE, BKOP_DROP };

struct BackupRequest {
    int op;
    std::string where;          // CREATE: unidad; OPEN: ruta del archivo
    std::string phrase;         // CREATE: "" = sin parte cifrada; UNLOCK
    unsigned items;             // CHECK y PREPARE
    std::string appsDir, adapterMac;        // los pone el puente
    BackupRequest() : op(BKOP_SCAN), items(0u) {}
    ~BackupRequest() { Backup_WipeText(phrase); }
};

struct BackupReply {
    int op;
    BackupJobResult result;
    std::vector<std::string> drives;        // SCAN
    std::vector<BackupEntry> list;
    bool pending;                           // hay una restauracion esperando el reinicio
    std::string leaf;                       // CREATE
    unsigned omitted;
    BackupView view;                        // OPEN y UNLOCK
    BackupOutcome outcome;                  // CHECK y PREPARE
    BackupReply() : op(BKOP_SCAN), result(BJ_OK), pending(false), omitted(0u) {}
};

bool BackupTask_Start(const BackupRequest& rq);     // false: la anterior aun no ha terminado
void BackupTask_Cancel();                           // no espera
bool BackupTask_Busy(unsigned& pct);
const BackupReply& BackupTask_Reply();
void BackupTask_Close();                            // cancela y olvida la frase y el archivo abierto
void BackupTask_Shutdown();                         // ademas espera al hilo (al salir)
