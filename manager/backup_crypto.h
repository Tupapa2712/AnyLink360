// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Cifrado de la parte privada de un respaldo (X6): PBKDF2-HMAC-SHA256 (RFC 8018) y
// AES-256-GCM. SHA-256, HMAC, AES y GHASH son los de BearSSL, ya enlazados en el
// Manager. Nada de aqui escribe en el log.

#include <stddef.h>
#include "inc/bearssl_hmac.h"

enum { kBackupSalt = 16, kBackupNonce = 12, kBackupTag = 16, kBackupKey = 32 };
static const unsigned int kBackupIterMin = 50000u;      // menos no se escribe ni se acepta
static const unsigned int kBackupIterMax = 2000000u;    // un archivo trucado no puede pedir mas

void Backup_Wipe(void* p, size_t len);
void Backup_Sha256(const void* data, size_t len, unsigned char out[32]);

// Se calcula a trozos para poder ensenar el avance y cancelar.
class BackupKdf {
public:
    BackupKdf();
    ~BackupKdf();
    void Start(const void* pass, size_t passLen, const void* salt, size_t saltLen, unsigned int iterations);
    bool Run(unsigned int steps);       // true: terminado
    unsigned int Done() const { return m_done; }
    void Key(unsigned char out[kBackupKey]) const;
    void Wipe();
private:
    BackupKdf(const BackupKdf&);
    void operator=(const BackupKdf&);
    br_hmac_key_context m_key;
    unsigned char m_u[32], m_t[32];
    unsigned int m_done, m_total;
};

// Cifran y descifran en el sitio. Open devuelve false y borra data si no es autentico.
void Backup_Seal(const unsigned char key[kBackupKey], const unsigned char nonce[kBackupNonce], const void* aad, size_t aadLen,
                 void* data, size_t len, unsigned char tag[kBackupTag]);
bool Backup_Open(const unsigned char key[kBackupKey], const unsigned char nonce[kBackupNonce], const void* aad, size_t aadLen,
                 void* data, size_t len, const unsigned char tag[kBackupTag]);

// Azar del sistema. false: no hay, y entonces no se cifra.
typedef bool (*BackupRandom)(void* out, size_t len);
// Pide salt y nonce y descarta una fuente que devuelva ceros o se repita.
bool Backup_FreshRandom(BackupRandom source, unsigned char salt[kBackupSalt], unsigned char nonce[kBackupNonce]);
