// SPDX-License-Identifier: GPL-3.0-or-later
// BearSSL 7bea48e: un registro CBC cuya longitud no es multiplo del bloque se rechaza antes de
// descifrar. Se prueba el ssl_rec_cbc.c real; el descifrador de aqui solo cuenta lo que le llega.
#include "x12a_test.h"
extern "C" {
#include "bearssl_ssl.h"
void br_hmac_key_init(br_hmac_key_context*, const br_hash_class*, const void*, size_t) {}
void br_hmac_init(br_hmac_context*, const br_hmac_key_context*, size_t) {}
void br_hmac_update(br_hmac_context*, const void*, size_t) {}
size_t br_hmac_out(const br_hmac_context*, void*) { return 0; }
size_t br_hmac_outCT(const br_hmac_context*, const void*, size_t, size_t, size_t, void*) { return 0; }
}

static const br_block_cbcdec_class* g_dec = NULL;
static void NoInit(const br_block_cbcdec_class** p, const void*, size_t) { *p = g_dec; }
static void NoRun(const br_block_cbcdec_class* const*, void*, void*, size_t) {}
static const br_hash_class kSha1 = { 0, BR_HASHDESC_ID(2) | BR_HASHDESC_OUT(20) };

static void Check(unsigned block, bool explicitIv) {
    const br_block_cbcdec_class dec = { sizeof(br_sslrec_in_cbc_context), block, block == 8 ? 3u : 4u,
        NoInit, NoRun };
    g_dec = &dec;
    static br_sslrec_in_cbc_context cc;
    memset(&cc, 0, sizeof(cc));
    const unsigned char key[32] = { 0 };
    br_sslrec_in_cbc_vtable.init(&cc.vtable, &dec, key, 24, &kSha1, key, 20, 20, explicitIv ? NULL : key);
    const br_sslrec_in_class* const* p = (const br_sslrec_in_class* const*)&cc.vtable;
    int bad = 0, good = 0;
    for (size_t n = 0; n < 17000; ++n) {
        if (!(*p)->check_length(p, n)) continue;
        if (n % block) ++bad; else ++good;
    }
    CHECK(bad == 0);
    CHECK(good > 1000); // los validos siguen entrando
}

int main() {
    Check(8, true); Check(8, false);   // 3DES
    Check(16, true); Check(16, false); // AES
    return Finish("test_bearssl_cbc");
}
