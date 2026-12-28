// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Criptografia que necesita WPA2-PSK con CCMP (Wi-Fi W3): SHA-1 (FIPS 180-4),
// HMAC (RFC 2104), PRF (IEEE 802.11, 12.7.1.2), PBKDF2 (RFC 8018), AES
// (FIPS 197), AES Key Wrap (RFC 3394) y CCM/CCMP (RFC 3610 e IEEE 802.11,
// 12.5.3). Codigo propio escrito desde esas normas; se comprueba con los
// vectores publicados en tests/host/test_wifi_crypto.cpp.
//
// Sin memoria dinamica ni estado global. Nada de aqui escribe en el log.

#include "wifi_bytes.h"

void Wifi_SecureZero(void* p, u32 len);
bool Wifi_ConstEqual(const u8* a, const u8* b, u32 len);

struct WifiPart {
    const u8* data;
    u32 len;
};

struct WifiSha1 {
    u64 total;
    u32 h[5];
    u32 used;
    u8  buf[64];
};
void Wifi_Sha1Init(WifiSha1* s);
void Wifi_Sha1Update(WifiSha1* s, const u8* data, u32 len);
void Wifi_Sha1Final(WifiSha1* s, u8 out[20]);

struct WifiHmacSha1 {
    WifiSha1 inner;
    WifiSha1 outer;
};
void Wifi_HmacInit(WifiHmacSha1* m, const u8* key, u32 keyLen);
void Wifi_HmacUpdate(WifiHmacSha1* m, const u8* data, u32 len);
void Wifi_HmacFinal(WifiHmacSha1* m, u8 out[20]);
void Wifi_HmacSha1(const u8* key, u32 keyLen, const u8* data, u32 len, u8 out[20]);

void Wifi_PrfSha1(const u8* key, u32 keyLen, const char* label, const u8* data, u32 dataLen,
                  u8* out, u32 outLen);

// PBKDF2-HMAC-SHA1 por trozos: 4096 iteraciones x 2 bloques no deben hacerse de
// una vez en un hilo que atienda mandos o Bluetooth.
struct WifiPbkdf2 {
    WifiHmacSha1 keyed;
    u8   salt[36];
    u32  saltLen;
    u32  iterations;
    u32  outLen;
    u32  block;
    u32  iter;
    u8   u[20];
    u8   t[20];
    u8   out[40];
    bool active;
    bool done;
};
bool Wifi_Pbkdf2Begin(WifiPbkdf2* j, const u8* pass, u32 passLen, const u8* salt, u32 saltLen,
                      u32 iterations, u32 outLen);
// Hasta `budget` iteraciones. true cuando j->out esta completo (el resto del
// estado se borra entonces).
bool Wifi_Pbkdf2Step(WifiPbkdf2* j, u32 budget);

struct WifiAes {
    u32 rk[60];
    u32 rounds;
};
bool Wifi_AesSetKey(WifiAes* a, const u8* key, u32 keyLen);
void Wifi_AesEncrypt(const WifiAes* a, const u8 in[16], u8 out[16]);
void Wifi_AesDecrypt(const WifiAes* a, const u8 in[16], u8 out[16]);

// out: len + 8 bytes al envolver, len - 8 al desenvolver (borrado si no cuadra).
bool Wifi_KeyWrap(const u8* kek, u32 kekLen, const u8* plain, u32 len, u8* out);
bool Wifi_KeyUnwrap(const u8* kek, u32 kekLen, const u8* wrapped, u32 len, u8* out);

// CCM con MIC de 8 bytes y longitud de 2, sobre el propio buffer.
bool Wifi_CcmEncrypt(const WifiAes* a, const u8 nonce[13], const u8* aad, u32 aadLen,
                     u8* data, u32 len, u8 mic[8]);
bool Wifi_CcmDecrypt(const WifiAes* a, const u8 nonce[13], const u8* aad, u32 aadLen,
                     u8* data, u32 len, const u8 mic[8]);

// AES-CMAC (RFC 4493): MIC de EAPOL con SAE o PSK-SHA256 y BIP-CMAC-128 de PMF.
void Wifi_AesCmac(const WifiAes* a, const WifiPart* parts, u32 count, u8 out[16]);

// Comprueba el elemento MME que cierra una trama de gestion de grupo (BIP,
// 802.11, 12.5.4). bodyLen: cuerpo sin el MME. La repeticion la mira quien llama.
bool Wifi_BipParse(const u8* frame, u32 hdrLen, u32 len, u8* keyId, u64* ipn);
bool Wifi_BipVerify(const WifiAes* igtk, const u8* frame, u32 hdrLen, u32 len);
static const u32 WIFI_MME_LEN = 18u;

// CCMP por software: chips sin cifrado por hardware y, con PMF, tramas de gestion
// dirigidas. Disposicion: cabecera 802.11, 8 de cabecera CCMP, datos, 8 de MIC.
void Wifi_CcmpHeader(u8 out[8], u64 pn, u8 keyId);
bool Wifi_CcmpParseHeader(const u8 hdr[8], u64* pn, u8* keyId);
bool Wifi_CcmpEncrypt(const WifiAes* a, u8* frame, u32 hdrLen, u32 payloadLen, u64 pn, u8 keyId);
bool Wifi_CcmpDecrypt(const WifiAes* a, u8* frame, u32 hdrLen, u32 len, u32* payloadLen);
