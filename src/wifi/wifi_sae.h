// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// SAE con hash-to-element en el grupo 19 (WPA3-Personal, Wi-Fi W8). Codigo
// propio escrito desde IEEE 802.11-2020, 12.4; el orden de los campos y los
// vectores se contrastaron con hostap (src/common/sae.c, BSD).
//
// Calcula por pasos: cada llamada a WifiSae_Step hace como mucho una
// multiplicacion de punto, para que quien la llame no se quede parado. No envia
// nada ni escribe en el log; rand, mask, PWE, KCK y PMK no salen de aqui salvo
// la PMK que lee el nucleo.

#include "wifi_p256.h"

const u32 WIFI_SAE_GROUP = 19u;
const u32 WIFI_SAE_MAX_PASSWORD = 64u;
const u32 WIFI_SAE_MAX_TOKEN = 254u;        // el elemento lleva 1 byte de extension
// Grupo, escalar, elemento y contenedor del token.
const u32 WIFI_SAE_MAX_COMMIT = 2u + 32u + 64u + 3u + WIFI_SAE_MAX_TOKEN;
const u32 WIFI_SAE_CONFIRM_LEN = 2u + 32u;

const u16 WIFI_SAE_STATUS_TOKEN = 76u;
const u16 WIFI_SAE_STATUS_GROUP = 77u;
const u16 WIFI_SAE_STATUS_UNKNOWN_ID = 123u;
const u16 WIFI_SAE_STATUS_H2E = 126u;

enum WifiSaeState {
    WIFI_SAE_IDLE = 0,
    WIFI_SAE_PREPARING,         // hay que seguir llamando a Step
    WIFI_SAE_COMMIT_READY,      // se puede enviar el commit y esperar el del otro
    WIFI_SAE_DERIVING,          // hay que seguir llamando a Step
    WIFI_SAE_CONFIRM_READY,     // se puede enviar el confirm y esperar el del otro
    WIFI_SAE_ACCEPTED,
    WIFI_SAE_FAILED
};

enum WifiSaeRx {
    WIFI_SAE_RX_OK = 0,
    WIFI_SAE_RX_IGNORE,         // repetida, reflejada o fuera de sitio
    WIFI_SAE_RX_REJECT
};

typedef bool (*WifiSaeRandom)(void* ctx, u8* out, u32 len);

struct WifiSae {
    WifiSaeState state;
    u8  step;
    bool havePt;
    u8  seed[32];               // pwd-seed del PT guardado: si no cambia, se reutiliza
    u8  pt[64];
    u8  own[6];
    u8  peer[6];
    u8  pwe[64];
    u8  rand[32];
    u8  mask[32];
    u8  ownScalar[32];
    u8  ownElement[64];
    u8  peerScalar[32];
    u8  peerElement[64];
    u8  work[64];
    u8  kck[32];
    u8  pmk[32];
    u8  pmkid[16];
    u8  token[WIFI_SAE_MAX_TOKEN];
    u32 tokenLen;
    u16 sendConfirm;
    WifiSaeRandom random;
    void* randomCtx;
};

// Borra todo, incluido el PT.
void WifiSae_Clear(WifiSae* s);
// Borra lo del intento y conserva el PT de la red.
void WifiSae_Reset(WifiSae* s);
bool WifiSae_Begin(WifiSae* s, const u8* ssid, u32 ssidLen, const u8* password, u32 passwordLen,
                   const u8 own[6], const u8 peer[6], WifiSaeRandom random, void* randomCtx);
// Un trozo de calculo. Solo hace algo en PREPARING y DERIVING.
WifiSaeState WifiSae_Step(WifiSae* s);

// Cuerpo tras algoritmo, secuencia y estado. 0 si no es el momento o no cabe.
u32 WifiSae_BuildCommit(const WifiSae* s, u8* out, u32 cap);
u32 WifiSae_BuildConfirm(WifiSae* s, u8* out, u32 cap);
// Peticion de token (estado 76): se reenvia el mismo commit con el.
WifiSaeRx WifiSae_RxToken(WifiSae* s, const u8* body, u32 len);
WifiSaeRx WifiSae_RxCommit(WifiSae* s, const u8* body, u32 len);
WifiSaeRx WifiSae_RxConfirm(WifiSae* s, const u8* body, u32 len);
