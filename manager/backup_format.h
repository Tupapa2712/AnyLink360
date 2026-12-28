// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Archivo de respaldo .alb (X6). Formato completo en docs\extra\RESPALDO.md:
//
//   cabecera de 64 bytes | manifiesto | partes en claro | parte cifrada + sello | SHA-256
//
// El manifiesto son lineas clave=valor acabadas en end=1, con una linea
// part=<bytes>|<sha256>|<nombre> por parte y en el orden de los datos. La parte cifrada
// lleva dentro otro manifiesto igual. El SHA-256 final detecta un archivo danado; que
// nadie lo haya cambiado solo lo asegura el sello de la parte cifrada, que cubre tambien
// la cabecera y el manifiesto (y con el, los SHA-256 de lo que va en claro).

#include <string>
#include <vector>
#include "backup_crypto.h"

static const unsigned int kBackupFormat = 1u;
static const size_t kBackupHeader = 64u;
static const size_t kBackupMaxFile = 6u * 1024u * 1024u;
static const size_t kBackupMaxManifest = 64u * 1024u;
static const size_t kBackupMaxParts = 400u;         // en claro y cifradas, por separado
static const size_t kBackupMaxPart = 64u * 1024u;
static const size_t kBackupMaxInfo = 40u;           // lineas pad=

struct BackupPart {
    std::string name;       // "config.ini", "profiles/415608C3.ini"
    std::string data;
};
typedef std::vector<BackupPart> BackupParts;

struct BackupInfo {
    std::string version;                // de AnyLink
    std::string build;
    std::string date;                   // AAAAMMDD-HHMMSS
    std::vector<std::string> pads;      // "<tipo>|<nombre>": solo para saber que emparejar
    unsigned int omitted;               // lineas que no se entendieron y no van en claro
    bool automatic;                     // copia previa a una restauracion
    BackupInfo() : omitted(0u), automatic(false) {}
};

enum BackupError {
    BKE_OK = 0,
    BKE_NOT_BACKUP,         // no es un respaldo
    BKE_NEWER,              // de un formato que esta version no sabe leer
    BKE_DAMAGED,
    BKE_PHRASE,             // frase equivocada, o parte cifrada cambiada: no se distinguen
    BKE_TOO_BIG,
    BKE_RANDOM              // la consola no dio numeros al azar
};

// Un respaldo abierto. cipher sigue cifrado hasta Backup_Unlock.
struct BackupFile {
    BackupInfo info;
    BackupParts clear;
    BackupParts secret;
    bool unlocked;
    std::string sealed;                 // cifrado + sello; vacio: no lleva parte privada
    std::string aad;
    unsigned int iterations;
    unsigned char salt[kBackupSalt], nonce[kBackupNonce];
    BackupFile();
    ~BackupFile() { Reset(); }
    void Reset();
private:
    BackupFile(const BackupFile&);
    void operator=(const BackupFile&);
};

void Backup_WipeText(std::string& s);
void Backup_WipeParts(BackupParts& p);
const BackupPart* Backup_FindPart(const BackupParts& parts, const char* name);
// Nombre de parte que puede acabar en una ruta: sin unidades, ni .., ni barras de mas, y
// que quepa en FATX.
bool Backup_NameOk(const std::string& name);

// key NULL: sin parte privada (y secret tiene que ir vacio).
BackupError Backup_Encode(const BackupInfo& info, const BackupParts& clear, const BackupParts& secret, const unsigned char* key,
                          const unsigned char salt[kBackupSalt], const unsigned char nonce[kBackupNonce], unsigned int iterations,
                          std::string& out);
BackupError Backup_Decode(const std::string& in, BackupFile& out);
BackupError Backup_Unlock(BackupFile& f, const unsigned char key[kBackupKey]);
