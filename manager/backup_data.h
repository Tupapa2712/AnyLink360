// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Que entra en un respaldo y como se junta con lo que ya hay (X6). Sin disco propio: lee
// a traves de BackupReader y devuelve los archivos completos que habria que dejar.
//
// Regla de los secretos: en claro solo va lo que se reconoce linea a linea. Las claves
// Wi-Fi, los emparejamientos y cualquier linea que no se entienda van en la parte cifrada
// o no van.

#include "backup_format.h"

enum BackupItem { BKI_SETTINGS = 0, BKI_WIFI, BKI_PROFILES, BKI_MAPPINGS, BKI_PAIRING, BKI_COUNT };

enum {
    BKW_NEWER   = 1,        // lo hizo una version posterior
    BKW_UNKNOWN = 2,        // trae algo que esta version no conoce
    BKW_CONSOLE = 4,        // hack o dashboard distintos: se queda lo de esta consola
    BKW_ADAPTER = 8,        // emparejado con otro adaptador Bluetooth
    BKW_NO_KEY  = 16,       // redes que quedan sin contrasena
    BKW_FULL    = 32        // no cabe todo: lo que ya habia manda
};

enum BackupGot { BKR_OK = 0, BKR_MISSING, BKR_BIG, BKR_ERROR };

class BackupReader {
public:
    virtual ~BackupReader() {}
    // name: como en las partes ("profiles/415608C3.ini"). BKR_BIG: pasa de max.
    virtual BackupGot Read(const char* name, size_t max, std::string& out) = 0;
    // Nombres de dir que acaban en ext, sin la carpeta.
    virtual void List(const char* dir, const char* ext, std::vector<std::string>& leaves) = 0;
};

struct BackupChange {
    std::string name;
    std::string data;
};

struct BackupPlan {
    std::vector<BackupChange> files;
    unsigned warn;
    int noKey;              // redes sin contrasena
    BackupPlan() : warn(0u), noKey(0) {}
    ~BackupPlan();
};

int Backup_ItemOf(const std::string& part);             // BackupItem; -1 no se conoce

// adapterMac: "AA:BB:CC:DD:EE:FF" del adaptador Bluetooth, o "" si no se sabe.
// secret solo se rellena con withSecrets. Falso si un archivo que existe no se pudo leer.
bool Backup_Collect(BackupReader& now, const char* adapterMac, bool withSecrets, BackupInfo& info,
                    BackupParts& clear, BackupParts& secret);

// Que partes trae (bits de BackupItem). Con la parte cifrada sin abrir no se sabe si hay
// emparejamientos: se da por hecho que si.
unsigned Backup_Items(const BackupFile& f);

// Lo que se ensena de un respaldo abierto.
struct BackupView {
    BackupInfo info;
    unsigned items;             // bits de BackupItem
    int count[BKI_COUNT];       // redes, perfiles, mapeos y mandos; en ajustes, 0
    bool sealed, unlocked;
    BackupView() : items(0u), sealed(false), unlocked(false) { for (int i = 0; i < BKI_COUNT; ++i) count[i] = 0; }
};
void Backup_Describe(const BackupFile& f, BackupView& out);

// Falso si no se pudo leer lo que hay ahora: entonces no se restaura nada.
bool Backup_Plan(const BackupFile& f, BackupReader& now, unsigned items, const char* adapterMac, const char* version,
                 BackupPlan& out);

enum BackupKeyClass { BKC_SETTING = 0, BKC_CONSOLE, BKC_LOCAL, BKC_PAIR, BKC_UNKNOWN };
BackupKeyClass Backup_KeyClass(const std::string& key, const std::string& value);   // clave de config.ini
