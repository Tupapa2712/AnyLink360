// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// SHA-256, HMAC, PRF y operaciones de la curva P-256 que necesita WPA3 (Wi-Fi
// W8), sobre el micro-ecc y el sha256 que ya usa AmpJack. Puntos y escalares
// viajan como bytes big-endian: un punto son 64 bytes (x || y) y un escalar 32.
//
// uECC_point_mult cuesta lo mismo con cualquier escalar salvo su inversion
// final. El resto de operaciones usa exponentes publicos o seleccion por
// mascara. Sin memoria dinamica ni estado global; nada de aqui escribe en el log.

#include "wifi_crypto.h"

const u32 WIFI_P256_LEN = 32u;
const u32 WIFI_P256_POINT = 64u;

void Wifi_HmacSha256(const u8* key, u32 keyLen, const WifiPart* parts, u32 count, u8 out[32]);
// KDF-SHA-256 de IEEE 802.11 (12.7.1.7.2).
void Wifi_PrfSha256(const u8* key, u32 keyLen, const char* label, const u8* data, u32 dataLen,
                    u8* out, u32 outLen);

// Coordenadas menores que p y punto en la curva.
bool WifiP256_ValidPoint(const u8 point[64]);
// SSWU sobre un valor de 48 bytes que se reduce modulo p (802.11, 12.4.4.2.3).
bool WifiP256_HashToPoint(const u8 value[48], u8 out[64]);
// false si el resultado es el punto del infinito.
bool WifiP256_Add(const u8 a[64], const u8 b[64], u8 out[64]);
bool WifiP256_Mul(const u8 scalar[32], const u8 point[64], u8 out[64]);
void WifiP256_Negate(u8 point[64]);

// 1 < s < n
bool WifiP256_ScalarInRange(const u8 s[32]);
void WifiP256_ScalarAdd(const u8 a[32], const u8 b[32], u8 out[32]);
// h mod (n - 1) + 1
void WifiP256_ScalarFromHash(const u8 h[32], u8 out[32]);

#if !defined(_XBOX)
// Multiplicaciones de punto hechas: la prueba host cuenta el coste de un SAE.
extern u32 g_wifiP256Mults;
#endif
