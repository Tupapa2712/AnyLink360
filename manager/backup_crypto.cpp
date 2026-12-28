// SPDX-License-Identifier: GPL-3.0-or-later
#include "backup_crypto.h"
#include "inc/bearssl_aead.h"
#include "inc/bearssl_block.h"
#include "inc/bearssl_hash.h"
#include <string.h>

void Backup_Wipe(void* p, size_t len) {
    volatile unsigned char* b = static_cast<volatile unsigned char*>(p);
    while (len-- != 0u) *b++ = 0u;
}

void Backup_Sha256(const void* data, size_t len, unsigned char out[32]) {
    br_sha256_context c;
    br_sha256_init(&c);
    br_sha256_update(&c, data, len);
    br_sha256_out(&c, out);
}

BackupKdf::BackupKdf() : m_done(0u), m_total(0u) { Wipe(); }
BackupKdf::~BackupKdf() { Wipe(); }

void BackupKdf::Wipe() {
    Backup_Wipe(&m_key, sizeof(m_key));
    Backup_Wipe(m_u, sizeof(m_u));
    Backup_Wipe(m_t, sizeof(m_t));
    m_done = m_total = 0u;
}

void BackupKdf::Start(const void* pass, size_t passLen, const void* salt, size_t saltLen, unsigned int iterations) {
    static const unsigned char kBlock1[4] = { 0u, 0u, 0u, 1u };
    br_hmac_context h;
    br_hmac_key_init(&m_key, &br_sha256_vtable, pass, passLen);
    br_hmac_init(&h, &m_key, 0u);
    br_hmac_update(&h, salt, saltLen);
    br_hmac_update(&h, kBlock1, sizeof(kBlock1));
    br_hmac_out(&h, m_u);
    memcpy(m_t, m_u, sizeof(m_t));
    Backup_Wipe(&h, sizeof(h));
    m_done = 1u;
    m_total = iterations;
}

bool BackupKdf::Run(unsigned int steps) {
    br_hmac_context h;
    for (; steps != 0u && m_done < m_total; --steps, ++m_done) {
        br_hmac_init(&h, &m_key, 0u);
        br_hmac_update(&h, m_u, sizeof(m_u));
        br_hmac_out(&h, m_u);
        for (int i = 0; i < 32; ++i) m_t[i] = static_cast<unsigned char>(m_t[i] ^ m_u[i]);
    }
    Backup_Wipe(&h, sizeof(h));
    return m_done >= m_total;
}

void BackupKdf::Key(unsigned char out[kBackupKey]) const { memcpy(out, m_t, kBackupKey); }

namespace {

// tag: se escribe al cifrar y se compara (en tiempo constante) al descifrar.
bool Gcm(bool seal, const unsigned char* key, const unsigned char* nonce, const void* aad, size_t aadLen,
         void* data, size_t len, unsigned char* tag) {
    br_aes_ct_ctr_keys aes;
    br_gcm_context g;
    br_aes_ct_ctr_init(&aes, key, kBackupKey);
    br_gcm_init(&g, &aes.vtable, br_ghash_ctmul);
    br_gcm_reset(&g, nonce, kBackupNonce);
    br_gcm_aad_inject(&g, aad, aadLen);
    br_gcm_flip(&g);
    br_gcm_run(&g, seal ? 1 : 0, data, len);
    bool ok = true;
    if (seal) br_gcm_get_tag(&g, tag);
    else ok = br_gcm_check_tag(&g, tag) == 1u;
    Backup_Wipe(&aes, sizeof(aes));
    Backup_Wipe(&g, sizeof(g));
    if (!ok) Backup_Wipe(data, len);
    return ok;
}

bool AllZero(const unsigned char* p, size_t n) {
    unsigned char any = 0u;
    while (n-- != 0u) any = static_cast<unsigned char>(any | *p++);
    return any == 0u;
}

} // namespace

void Backup_Seal(const unsigned char* key, const unsigned char* nonce, const void* aad, size_t aadLen,
                 void* data, size_t len, unsigned char* tag) {
    Gcm(true, key, nonce, aad, aadLen, data, len, tag);
}

bool Backup_Open(const unsigned char* key, const unsigned char* nonce, const void* aad, size_t aadLen,
                 void* data, size_t len, const unsigned char* tag) {
    return Gcm(false, key, nonce, aad, aadLen, data, len, const_cast<unsigned char*>(tag));
}

bool Backup_FreshRandom(BackupRandom source, unsigned char* salt, unsigned char* nonce) {
    unsigned char a[kBackupSalt + kBackupNonce], b[sizeof(a)];
    memset(a, 0, sizeof(a));
    memset(b, 0, sizeof(b));
    const bool ok = source && source(a, sizeof(a)) && source(b, sizeof(b)) &&
                    !AllZero(a, kBackupSalt) && !AllZero(a + kBackupSalt, kBackupNonce) && !AllZero(b, sizeof(b)) &&
                    memcmp(a, b, sizeof(a)) != 0;
    if (ok) {
        memcpy(salt, a, kBackupSalt);
        memcpy(nonce, a + kBackupSalt, kBackupNonce);
    }
    return ok;
}
