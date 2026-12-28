// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Firma ECDSA P-256 de SHA256SUMS.txt: SHA256SUMS.sig lleva r||s en 128 cifras hexadecimales.
//
// kReleasePublicKey sale de tools\sign_release.ps1 -CreateKey y es la misma que en
// installer\src\SetInstaller.cs. La privada la guarda el autor fuera del repositorio. Si esta
// clave cambia, las versiones ya instaladas rechazan las releases firmadas con la nueva.
// Una release sin SHA256SUMS.sig se sigue aceptando: la firma no protege de que la quiten.

#include <stddef.h>
#include <string.h>
#include "../ampjack/micro-ecc/uECC.h"

static const unsigned char kReleasePublicKey[64] = {
    0x95, 0x6f, 0xbe, 0xf0, 0xe4, 0xbb, 0x71, 0x58, 0x18, 0x8b, 0xe0, 0x3f, 0x37, 0x7e, 0x6c, 0x71,
    0x46, 0xff, 0x19, 0x02, 0x06, 0x9e, 0xff, 0x01, 0xf9, 0xdf, 0x81, 0x18, 0xdd, 0xa1, 0x79, 0x6e,
    0x66, 0x14, 0x08, 0x43, 0x88, 0xd1, 0xcd, 0xb9, 0x4a, 0xb6, 0x93, 0x1e, 0x32, 0x75, 0x9d, 0x8f,
    0x64, 0xd1, 0xd8, 0xf3, 0xc9, 0x6d, 0x3f, 0x82, 0x37, 0x23, 0xfe, 0x20, 0xd7, 0x44, 0xfc, 0x4c
};

enum SigResult {
    SIG_ABSENT = 0,      // la release no lleva .sig
    SIG_NO_KEY,          // lleva .sig, pero este programa no tiene clave con que comprobarla
    SIG_GOOD,
    SIG_BAD
};

inline bool ReleaseSig_HexToBytes(const char* hex, unsigned char out[64]) {
    if (!hex) return false;
    int n = 0;
    for (; n < 128; ++n) {
        const char c = hex[n];
        const int v = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                    : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
        if (v < 0) return false;
        if (n & 1) out[n / 2] = static_cast<unsigned char>(out[n / 2] | v);
        else out[n / 2] = static_cast<unsigned char>(v << 4);
    }
    while (hex[n] == '\r' || hex[n] == '\n' || hex[n] == ' ') ++n;
    return hex[n] == '\0';
}

// digest: SHA-256 de SHA256SUMS.txt tal como se bajo. sigText NULL = no hay .sig.
inline SigResult ReleaseSig_Check(const unsigned char digest[32], const char* sigText,
                                  const unsigned char publicKey[64]) {
    if (!sigText) return SIG_ABSENT;
    unsigned char any = 0u;
    for (int i = 0; i < 64; ++i) any = static_cast<unsigned char>(any | publicKey[i]);
    if (any == 0u) return SIG_NO_KEY;
    unsigned char sig[64];
    if (!ReleaseSig_HexToBytes(sigText, sig) || !uECC_valid_public_key(publicKey, uECC_secp256r1())) return SIG_BAD;
    return uECC_verify(publicKey, digest, 32u, sig, uECC_secp256r1()) ? SIG_GOOD : SIG_BAD;
}
