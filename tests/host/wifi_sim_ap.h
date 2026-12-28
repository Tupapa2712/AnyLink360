// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lado del punto de acceso del saludo WPA2 y WPA3, para las pruebas. Usa las primitivas
// de wifi_crypto, que test_wifi_crypto.cpp comprueba con vectores publicados.

#include "wifi_test_util.h"
#include "../../src/wifi/wifi_crypto.h"
#include "../../src/wifi/wifi_supplicant.h"

struct SimAp {
    u8 aa[6], spa[6], pmk[32], anonce[32], snonce[32], ptk[48];
    u8 gtk[16], gtkIndex, rsc[8];
    u8 rsne[128];
    u32 rsneLen;
    u32 replay;
    bool haveSnonce;
    u8 akm;                     // WifiAkm
    u8 rsnxe[8];
    u32 rsnxeLen;
    u8 igtk[16], ipn[6], igtkIndex;     // igtkIndex 0: sin IGTK

    void Init(const u8* a, const u8* s, const u8* p, const u8* ie, u32 ieLen) {
        memset(this, 0, sizeof(*this));
        memcpy(aa, a, 6);
        memcpy(spa, s, 6);
        memcpy(pmk, p, 32);
        memcpy(rsne, ie, ieLen);
        rsneLen = ieLen;
        memset(anonce, 0xA1, 32);
        memset(gtk, 0x61, 16);
        gtkIndex = 1;
        akm = WIFI_AKM_PSK;
    }

    // Trama EAPOL-Key. kd se cifra con la KEK si encrypt.
    u32 Build(u8* out, u16 info, u32 replayCtr, const u8* nonce, const u8* kd, u32 kdLen, bool encrypt) {
        info = (u16)((info & ~7u) | (akm == WIFI_AKM_SAE ? 0 : akm == WIFI_AKM_PSK_SHA256 ? 3 : 2));
        memset(out, 0, 99);
        out[0] = 2;
        out[1] = 3;
        out[4] = 2;
        WbPutBe16(out + 5, info);
        WbPutBe16(out + 7, (info & 8) ? 16 : 0);
        WbPutBe32(out + 13, replayCtr);
        if (nonce) memcpy(out + 17, nonce, 32);
        memcpy(out + 65, rsc, 8);
        u32 n = kdLen;
        if (encrypt) {
            u8 pad[600];
            memset(pad, 0, sizeof(pad));
            memcpy(pad, kd, kdLen);
            if (n < 16 || (n & 7)) {
                pad[n++] = 0xDD;
                while (n < 16 || (n & 7)) ++n;
            }
            Wifi_KeyWrap(ptk + 16, 16, pad, n, out + 99);
            n += 8;
        } else if (kdLen) {
            memcpy(out + 99, kd, kdLen);
        }
        WbPutBe16(out + 97, n);
        WbPutBe16(out + 2, 95 + n);
        if (info & 0x0100) WifiSupp_Mic(ptk, out, 99 + n, out + 81, akm);
        return 99 + n;
    }
    u32 M1(u8* out) { return Build(out, 0x008A, ++replay, anonce, NULL, 0, false); }
    u32 GtkKde(u8* kd, u32 gtkLen) {
        kd[0] = 0xDD; kd[1] = (u8)(6 + gtkLen); kd[2] = 0; kd[3] = 0x0F; kd[4] = 0xAC; kd[5] = 1;
        kd[6] = gtkIndex; kd[7] = 0;
        for (u32 i = 0; i < gtkLen; ++i) kd[8 + i] = gtk[i & 15];
        return 8 + gtkLen;
    }
    u32 IgtkKde(u8* kd) {
        if (!igtkIndex) return 0;
        kd[0] = 0xDD; kd[1] = 28; kd[2] = 0; kd[3] = 0x0F; kd[4] = 0xAC; kd[5] = 9;
        kd[6] = igtkIndex; kd[7] = 0;
        memcpy(kd + 8, ipn, 6);
        memcpy(kd + 14, igtk, 16);
        return 30;
    }
    u16 Ver(u16 info) const { return (u16)((info & ~7u) | (akm == WIFI_AKM_SAE ? 0 : akm == WIFI_AKM_PSK_SHA256 ? 3 : 2)); }
    u32 M3(u8* out) {
        u8 kd[256];
        memcpy(kd, rsne, rsneLen);
        u32 n = rsneLen;
        memcpy(kd + n, rsnxe, rsnxeLen);
        n += rsnxeLen;
        n += GtkKde(kd + n, 16);
        n += IgtkKde(kd + n);
        return Build(out, 0x13CA, ++replay, anonce, kd, n, true);
    }
    u32 G1(u8* out) {
        u8 kd[96];
        u32 n = GtkKde(kd, 16);
        n += IgtkKde(kd + n);
        return Build(out, 0x1382, ++replay, NULL, kd, n, true);
    }
    // Comprueba un M2: deriva la PTK con su SNonce y mira el MIC y la RSNE.
    bool TakeM2(const u8* e, u32 len, const u8* staRsne, u32 staLen) {
        if (len < 99 || WbBe16(e + 5) != Ver(0x010A) || WbBe32(e + 13) != replay) return false;
        memcpy(snonce, e + 17, 32);
        WifiSupp_DerivePtk(pmk, aa, spa, anonce, snonce, ptk, akm);
        u8 mic[16];
        WifiSupp_Mic(ptk, e, len, mic, akm);
        haveSnonce = memcmp(mic, e + 81, 16) == 0 && len == 99 + staLen && memcmp(e + 99, staRsne, staLen) == 0;
        return haveSnonce;
    }
    bool TakeReply(const u8* e, u32 len, u16 info) {
        if (len != 99 || WbBe16(e + 5) != Ver(info) || WbBe32(e + 13) != replay) return false;
        u8 mic[16];
        WifiSupp_Mic(ptk, e, len, mic, akm);
        return memcmp(mic, e + 81, 16) == 0;
    }
};
