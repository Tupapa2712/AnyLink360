// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Conjunto entero de AnyLink en la consola: que hay puesto, que se ofrece y como se instala
// (src\common\set_*.h). Todo lo de aqui es sincrono: se llama desde los hilos de
// manager_update.cpp y manager_installer.cpp, nunca desde el que dibuja.

#include <stddef.h>
#include "../src/common/hack_detect.h"
#include "../src/common/dash_detect.h"
#include "../src/common/semver.h"

struct MsetInfo {
    char         self[260];            // Manager en marcha
    char         root[16];             // unidad de AnyLink ("Hdd1:")
    char         plugin[260];          // "" = no hay
    int          pluginHack;           // HackKind de su .xex
    char         version[32];          // la mas alta de plugin y Manager
    char         build[48];
    bool         whole;                // todo esta y es de esta version
    HackResult   found;
    int          hackSetting;          // HACK_UNKNOWN = automatico
    HackChoice   choice;
    int          channel;              // UpdateChannel
    int          dashSetting;          // DashKind
    int          dash;
    DashList     dashes;
    char         backVersion[32];      // "" = no hay copia a la que volver
};

struct MsetProgress { void (*set)(unsigned long pct, int msgId, const char* data, void* user); void* user; };

enum MsetSource { MSET_LATEST = 0, MSET_OWN, MSET_TAG, MSET_LOCAL };

struct MsetOffer {
    char version[32];
    char build[48];
    int  verdict;                      // UpdateVerdict
    unsigned long kb;                  // por bajar; 0 = no se sabe
    bool old;                          // release sin manifiesto
};

struct MsetInstall {
    char root[16];
    char plugin[260];
    int  hack;
    char ini[260];                     // "" = no se toca
    const char* iniText;
    int  source;                       // MsetSource
    char tag[40];
    char expectBuild[48];              // lo que se confirmo; "" = lo que haya
    char localXex[260];                // origen local
    char localFw[260];
    bool toCanonical;                  // instalar: el Manager va a Apps\AnyLink 360 Manager
};

enum MsetDone { MSET_FAILED = 0, MSET_DONE, MSET_SAME, MSET_RELAUNCH };

void ManagerSet_Scan(const char* activePath, unsigned long activeVariant, MsetInfo& out);
unsigned int ManagerSet_HackSignals(unsigned long activeVariant);
// Que senales se encontraron, para ensenarlas ("launch.ini Hdd, XeUnshackle").
void ManagerSet_SignalText(unsigned int signals, char* out, size_t cap);

bool ManagerSet_Check(const MsetInfo& in, int source, const char* tag, MsetOffer& offer, char* msg, size_t cap);
bool ManagerSet_ListTags(int channel, ReleaseTags& tags, char* msg, size_t cap);

// msg: mensaje de ui_msg.h con el resultado. MSET_RELAUNCH: launch es el .xex que hay que abrir.
// missing: papeles que no venian en el paquete local (bits de UpdRole).
int ManagerSet_Install(const MsetInfo& in, const MsetInstall& rq, MsetProgress p, char* msg, size_t cap,
                       char* launch, size_t launchCap, int* missing);
int ManagerSet_GoBack(const MsetInfo& in, char* msg, size_t cap, char* launch, size_t launchCap);

// Turno unico para cambiar archivos de AnyLink. No espera.
bool ManagerSet_TryLock();
void ManagerSet_Unlock();

// Al abrir: algo quedo a medias, o esta es la copia temporal que tiene que instalar.
bool ManagerSet_HasPending(const char* self);
int  ManagerSet_Resume(const char* self, MsetProgress p, char* msg, size_t cap, char* launch, size_t launchCap);

// Tras una instalacion buena, ya desde el Manager de siempre: restos de descargas antiguas.
void ManagerSet_DropTemps(const MsetInfo& in);

// Imagenes a las carpetas que Aurora ya creo para el Manager. Devuelve cuantas cambio.
int  ManagerSet_SyncDash();
// El .xex de cada dashboard que hay en la consola, por DashKind; "" = no esta. Solo mira si
// existen: es lo unico de aqui que se puede llamar desde el hilo que dibuja.
struct DashPaths { char xex[DASH_COUNT][200]; };
void ManagerSet_FindDashes(DashPaths& out);
// Deja pasar el arranque del enlace (#59): true si lleva unos segundos con direccion.
bool ManagerSet_WaitLink(unsigned long maxMs);
