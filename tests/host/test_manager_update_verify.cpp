// SPDX-License-Identifier: GPL-3.0-or-later
// X1: hash y firma de lo que se baja. La clave y la firma son las del RFC 6979 (A.2.5, P-256,
// SHA-256): vectores publicos, no una clave del proyecto.
#include "src/common/update_manifest.h"
#include "src/common/release_sig.h"
extern "C" {
#include "src/ampjack/core/sha256.h"
}
#include <stdio.h>
#include <string>

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static void Digest(const std::string& s, unsigned char out[32]) {
    struct sha256 c;
    sha256_init(&c);
    sha256_update(&c, s.data(), s.size());
    sha256_final(&c, out);
}

int main() {
    const std::string h1(64, 'a'), h2(64, 'b'), h3(64, 'c');
    UpdFile f;
    memset(&f, 0, sizeof(f));
    strcpy(f.name, "AnyLink360_RGH.xex");
    strcpy(f.sha, h1.c_str());
    f.size = 100ul;
    const std::string sums = h1 + "  AnyLink360_RGH.xex\r\n" + h2 + " *AnyLink360_RGH_JTAG.xex\n" + h3 + "  update_manifest.json\n";

    CHECK(Upd_CheckFile(&f, sums.c_str(), 100ul, h1.c_str()) == UV_OK);
    CHECK(Upd_CheckFile(&f, sums.c_str(), 100ul, std::string(64, 'A').c_str()) == UV_OK);
    CHECK(Upd_CheckFile(&f, sums.c_str(), 100ul, h2.c_str()) == UV_HASH);
    CHECK(Upd_CheckFile(&f, sums.c_str(), 100ul, "") == UV_HASH && Upd_CheckFile(&f, sums.c_str(), 100ul, NULL) == UV_HASH);
    CHECK(Upd_CheckFile(&f, sums.c_str(), 99ul, h1.c_str()) == UV_SIZE);
    CHECK(Upd_CheckFile(&f, "", 100ul, h1.c_str()) == UV_NOT_LISTED);
    CHECK(Upd_CheckFile(&f, (h1 + "  RGH.xex\n" + h1 + "  xAnyLink360_RGH.xex\n").c_str(), 100ul, h1.c_str()) == UV_NOT_LISTED);
    CHECK(Upd_CheckFile(&f, (h2 + "  AnyLink360_RGH.xex\n").c_str(), 100ul, h1.c_str()) == UV_LISTS_DIFFER);
    CHECK(Upd_CheckFile(&f, (sums + h1 + "  AnyLink360_RGH.xex\n").c_str(), 100ul, h1.c_str()) == UV_NOT_LISTED);
    CHECK(Upd_CheckFile(&f, (std::string(64, 'z') + "  AnyLink360_RGH.xex\n").c_str(), 100ul, h1.c_str()) == UV_NOT_LISTED);
    f.sha[0] = '\0';
    CHECK(Upd_CheckFile(&f, sums.c_str(), 100ul, h1.c_str()) == UV_NOT_LISTED);
    CHECK(Upd_ManifestListed(sums.c_str(), h3.c_str()) && !Upd_ManifestListed(sums.c_str(), h1.c_str()));
    CHECK(!Upd_ManifestListed("", h3.c_str()) && !Upd_ManifestListed(sums.c_str(), NULL));

    unsigned char pub[64], d[32], none[64] = { 0 };
    CHECK(ReleaseSig_HexToBytes("60FED4BA255A9D31C961EB74C6356D68C049B8923B61FA6CE669622E60F29FB6"
                                "7903FE1008B8BC99A41AE9E95628BC64F2F1B20C2D7E9F5177A3C294D4462299", pub));
    const std::string sig = "EFD48B2AACB6A8FD1140DD9CD45E81D69D2C877B56AAF991C34D0EA84EAF3716"
                            "F7CB1C942D657C41D436C7A1B6E29F65F3E900DBB9AFF4064DC4AB2F843ACDA8";
    Digest("sample", d);
    CHECK(ReleaseSig_Check(d, sig.c_str(), pub) == SIG_GOOD);
    CHECK(ReleaseSig_Check(d, (sig + "\r\n").c_str(), pub) == SIG_GOOD);
    CHECK(ReleaseSig_Check(d, NULL, pub) == SIG_ABSENT);
    CHECK(ReleaseSig_Check(d, sig.c_str(), none) == SIG_NO_KEY);
    CHECK(ReleaseSig_Check(d, "", pub) == SIG_BAD && ReleaseSig_Check(d, (sig + "00").c_str(), pub) == SIG_BAD);
    CHECK(ReleaseSig_Check(d, std::string(128, '0').c_str(), pub) == SIG_BAD);
    for (int i = 0; i < 128; i += 5) {
        std::string bad = sig;
        bad[i] = bad[i] == '0' ? '1' : '0';
        CHECK(ReleaseSig_Check(d, bad.c_str(), pub) == SIG_BAD);
    }
    unsigned char other[64];
    memcpy(other, pub, 64);
    other[3] ^= 1u;                              // fuera de la curva
    CHECK(ReleaseSig_Check(d, sig.c_str(), other) == SIG_BAD);
    Digest("Sample", d);
    CHECK(ReleaseSig_Check(d, sig.c_str(), pub) == SIG_BAD);

    // La del programa tiene que ser un punto de la curva.
    unsigned char any = 0u;
    for (int i = 0; i < 64; ++i) any = static_cast<unsigned char>(any | kReleasePublicKey[i]);
    CHECK(any == 0u || uECC_valid_public_key(kReleasePublicKey, uECC_secp256r1()));
    if (any == 0u) printf("AVISO: sin clave publica, la firma de las releases no se comprueba.\n");

    printf("test_manager_update_verify: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
