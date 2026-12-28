// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdio.h>
#include "bt_chipset_db.h"

// Acceso a archivos de firmware/config por ruta NT nativa (con fopen de
// respaldo). Todo el consumo se hace por streaming con FwStore_ReadAt; nunca
// se carga un firmware completo en un buffer estatico.

struct FwFile {
    bool   isOpen;
    bool   isNt;
    void*  hNt;
    FILE*  fp;
    u32    size;
};

bool   FwStore_Open(const char* rawPath, FwFile* out);
void   FwStore_Close(FwFile* f);
size_t FwStore_ReadAt(FwFile* f, u32 offset, u8* dst, size_t len);

// Devuelve la etiqueta legible de todas las raices reales consultadas por FwStore.
const char* FwStore_GetRootsLabel();

// Comprueba si un directorio existe (usando NT en Xbox 360 y stat/_stat en host).
bool   FwStore_DirExists(const char* dirPath);

// Valida tamano minimo y cabecera (rechaza archivos vacios, muy cortos o HTML/texto).
// Devuelve true si es valido; si devuelve false, *outReason recibe el motivo breve.
bool   FwStore_ValidateCandidate(const char* name, const u8* hdr, size_t got, u32 fileSize,
                                 const char** outReason);

// Busca un archivo dentro de <raiz>\firmware\<name> en appsDir y las raices
// conocidas (Hdd1:, Hdd:, Usb0:..Usb3:, Usb:, IntMu:). Las rutas se resuelven por NT.
// Cuando falla o rechaza un candidato, registra en el log por cada raiz si el
// directorio existe y por cada candidato el resultado (falta, fallo abrir o rechazo).
bool   FwStore_FindFirmware(const char* appsDir, const char* name,
                            char* outPath, size_t outCap,
                            char* outRoot, size_t rootCap);
bool   FwStore_FindAnyFirmware(const char* appsDir, const char* const* names, int count,
                               const char** outName, char* outPath, size_t outCap,
                               char* outRoot, size_t rootCap);
// Busca un archivo en la raiz de Apps (p. ej. dongle.ini).
bool   FwStore_FindFileInApps(const char* appsDir, const char* name,
                              char* outPath, size_t outCap);
