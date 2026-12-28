// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stddef.h>
#include "manager_set.h"

// Estados publicos del actualizador. El Manager los muestra en la pantalla de
// actualizacion; las cadenas de mensaje se generan en manager_update.cpp.
enum AnyLinkUpdateState {
    ANYLINK_UPDATE_IDLE = 0,
    ANYLINK_UPDATE_CHECKING = 1,
    ANYLINK_UPDATE_DOWNLOADING = 2,
    ANYLINK_UPDATE_VERIFYING = 3,
    ANYLINK_UPDATE_INSTALLING = 4,
    ANYLINK_UPDATE_UP_TO_DATE = 5,
    ANYLINK_UPDATE_DONE_REBOOT = 6,
    ANYLINK_UPDATE_READY = 7,
    ANYLINK_UPDATE_ERROR = 8,
    ANYLINK_UPDATE_CONFIRM = 9     // confirmOp dice que se hara al aceptar
};

enum AnyLinkUpdateOp {
    ANYLINK_UPDATE_OP_SCAN = 1,    // solo mirar que hay puesto
    ANYLINK_UPDATE_OP_CHECK,       // y que se ofrece; no escribe nada
    ANYLINK_UPDATE_OP_INSTALL,     // lo que se acaba de confirmar
    ANYLINK_UPDATE_OP_LIST,        // versiones anteriores publicadas
    ANYLINK_UPDATE_OP_BACK_ASK,
    ANYLINK_UPDATE_OP_BACK,        // volver a la copia guardada
    ANYLINK_UPDATE_OP_RESUME       // al abrir, si algo quedo pendiente
};

struct AnyLinkUpdateRequest {
    int op;
    unsigned long variant;         // del plugin activo; 0 si no responde
    char path[260];
    char tag[40];                  // "" = la ultima
};

struct AnyLinkUpdateSnapshot {
    unsigned long state;
    unsigned long progress;
    int confirmOp;                 // AnyLinkUpdateOp
    int offerSource;               // MsetSource
    char confirmTag[40];           // version elegida que se confirma; "" = la ultima
    char latestVersionText[32];
    char message[320];
};

void AnyLinkUpdate_Init();
void AnyLinkUpdate_GetSnapshot(AnyLinkUpdateSnapshot& out);
bool AnyLinkUpdate_IsBusy();
bool AnyLinkUpdate_Start(const AnyLinkUpdateRequest& rq);
bool AnyLinkUpdate_HasPendingLaunch();
bool AnyLinkUpdate_LaunchPending();
// El instalador del Manager deja aqui la copia que tiene que terminar su trabajo.
void AnyLinkUpdate_SetLaunch(const char* path);
void AnyLinkUpdate_GetInfo(MsetInfo& out);
void AnyLinkUpdate_GetTags(ReleaseTags& out);
void AnyLinkUpdate_NormalizePath(const char* in, char* out, size_t cap);
// Plugin instalado: primero el que nombra el ini del cargador.
bool AnyLinkUpdate_FindPlugin(char* out, size_t cap, bool preferPploader);
// Marcas que lleva dentro el .xex.
bool AnyLinkUpdate_ReadMarkers(const char* path, int& hack, char* version, size_t versionCap, char* build, size_t buildCap);
// Ruta del Manager instalado. Util para derivar la carpeta Apps\AnyLink 360
// en el mismo almacenamiento (firmware, configuracion, etc.).
bool AnyLinkUpdate_GetManagerPath(char* out, size_t outCap);

// Se llama al arrancar el Manager. Si hay un Manager descargado esperando,
// reemplaza el XEX instalado (con backup) y relanza la copia canonica.
// Devuelve true si no habia actualizacion pendiente o si ya se relanzo.
bool AnyLinkUpdate_ProcessStagedSelfUpdate(char* message, size_t messageCap);
