// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Los pasos de un respaldo (X6) sobre un disco cualquiera: crear, abrir y dejar preparada una
// restauracion. Sin XTL, para probarlos en el PC con cortes y fallos en cada operacion.
// Restaurar no toca los ajustes en uso: los pone el plugin al arrancar (common\set_settings.h).

#include "backup_data.h"
#include "../src/file_txn.h"

// Fuera de \AnyLink\backup, que es del actualizador y se borra al desinstalar.
#define BACKUP_DIR "\\AnyLink\\settings_backup"
#define BACKUP_EXT ".alb"
#define BACKUP_AUTO "AnyLink360_auto_"
static const int kBackupAutoKeep = 5;
static const size_t kBackupPhraseMin = 8u;

class BackupFs : public FileTxnFs {
public:
    virtual bool MakeDir(const char* path) = 0;                       // true si ya existe
    virtual bool FreeKb(const char* root, unsigned long& kb) = 0;     // false: no se sabe
    // Nombres de los archivos de dir que acaban en ext ("" = todos).
    virtual void List(const char* dir, const char* ext, std::vector<std::string>& leaves) = 0;
    virtual BackupGot ReadAll(const char* path, size_t max, std::string& out);
};

enum BackupJobResult {
    BJ_OK = 0,
    BJ_CANCEL,
    BJ_NOTHING,         // ya esta todo igual
    BJ_READ,            // no se pudo leer la configuracion de ahora
    BJ_NO_DRIVE,        // la unidad ya no esta, o no deja crear la carpeta
    BJ_SPACE,
    BJ_WRITE,           // no se pudo escribir o lo escrito no coincide
    BJ_RANDOM,
    BJ_TOO_BIG,
    BJ_PHRASE,
    BJ_DAMAGED,
    BJ_NEWER,
    BJ_NOT_BACKUP,
    BJ_BUSY             // otra tarea esta cambiando archivos de AnyLink
};

struct BackupEnv {
    BackupFs* fs;
    BackupRandom random;
    unsigned (*nowMs)();
    bool (*step)(unsigned pct, void* user);     // false: cancelar
    void* user;
    std::string appsDir;            // "Hdd1:\Apps\AnyLink 360"
    std::string root;               // "Hdd1:"
    std::string adapterMac;
    std::string version, build;
    std::string date;               // AAAAMMDD_HHMMSS
};

struct BackupEntry {
    std::string root, leaf;
    bool automatic;
    std::string Path() const { return root + BACKUP_DIR "\\" + leaf; }
};

// Iteraciones para que calcular la clave cueste cerca de un segundo en esta consola.
unsigned int Backup_Calibrate(const BackupEnv& env);

// phrase NULL: sin contrasenas ni emparejamientos. leaf: nombre del archivo creado.
BackupJobResult Backup_Create(BackupEnv& env, const std::string& destRoot, const std::string* phrase, bool automatic,
                              std::string& leaf, unsigned& omitted);
void Backup_List(BackupFs& fs, const std::string& root, std::vector<BackupEntry>& out);     // las mas recientes primero
BackupJobResult Backup_Load(BackupEnv& env, const std::string& path, BackupFile& f);
BackupJobResult Backup_UnlockWith(BackupEnv& env, BackupFile& f, const std::string& phrase);

struct BackupOutcome {
    unsigned warn;          // BKW_*
    int noKey;
    int files;
    std::string safety;     // copia previa
    BackupOutcome() : warn(0u), noKey(0), files(0) {}
};
// Que pasaria con esa eleccion, sin escribir nada.
BackupJobResult Backup_Check(BackupEnv& env, const BackupFile& f, unsigned items, BackupOutcome& out);
// phrase: la que abrio f, para que la copia previa lleve tambien lo privado; NULL si no se abrio.
BackupJobResult Backup_Prepare(BackupEnv& env, const BackupFile& f, unsigned items, const std::string* phrase, BackupOutcome& out);

bool Backup_Pending(BackupFs& fs, const std::string& root);
// Quita la restauracion preparada, o los restos de una que no llego a prepararse.
void Backup_DropPending(BackupFs& fs, const std::string& root);
