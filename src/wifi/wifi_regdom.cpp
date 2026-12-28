// SPDX-License-Identifier: GPL-3.0-or-later
#include "wifi_regdom.h"
#include "wifi_regdb.h"

#include <string.h>

// Codigo ISO de cada XONLINE_COUNTRY_* del SDK (0 a 235); "--" sin asignar.
static const char kConsoleCountry[] =
    "--AEALAMARATAUAZBEBGBHBNBOBRBYBZCA--CHCLCNCOCRCZDEDKDODZECEE"
    "EGESFIFOFRGBGEGRGTHKHNHRHUIDIEILINIQIRISITJMJOJPKEKGKRKWKZLB"
    "LILTLULVLYMAMCMKMNMOMVMXMYNINLNONZOMPAPEPHPKPLPRPTPYQARORUSA"
    "SESGSISK--SVSYTHTNTRTTTWUAUSUYUZVEVNYEZAZWAF--ADAOAI--AGAWBS"
    "BDBBBJBMBTBABWBFBIKHCMCVKYCFTDCXCCKMCGCDCKCICYDJDM--GQERETFK"
    "FJGFPFGAGMGHGIGLGDGP--GGGNGWGYHTJEKILALSLRMGMWMLMTMHMQMRMUYT"
    "FMMDMEMSMZMMNANRNPANNCNENGNUNF--PWPSPGPNRERWWSSMSTSNRSSCSLSB"
    "SOLKSHKNLCPMVCSRSZTJTZTLTGTKTOTMTCTVUGVUVA--VGWFEHZM";

static const u32 kRegCount = sizeof(kWifiRegDb) / sizeof(kWifiRegDb[0]);

static const WifiRegEntry* FindCountry(char a, char b) {
    for (u32 i = 0u; i < kRegCount; ++i) {
        if (kWifiRegDb[i].cc[0] == a && kWifiRegDb[i].cc[1] == b) return &kWifiRegDb[i];
    }
    return NULL;
}

void WifiReg_Resolve(WifiRegDomain* out, const char* configured, u32 consoleCountry) {
    out->cc[0] = out->cc[1] = '0';
    out->cc[2] = '\0';
    out->source = WIFI_COUNTRY_WORLD;
    out->entry = &kWifiRegDb[0];
    const WifiRegEntry* e = NULL;
    if (configured && configured[0] != '\0' && configured[1] != '\0') {
        // Un pais elegido a mano que no esta en la tabla no se cambia por el de
        // la consola: dominio mundial.
        e = FindCountry(configured[0], configured[1]);
        if (e) out->source = WIFI_COUNTRY_CONFIG;
    } else if (consoleCountry != 0u && consoleCountry < (sizeof(kConsoleCountry) - 1u) / 2u) {
        e = FindCountry(kConsoleCountry[2u * consoleCountry], kConsoleCountry[2u * consoleCountry + 1u]);
        if (e) out->source = WIFI_COUNTRY_CONSOLE;
    }
    if (!e) return;
    out->entry = e;
    out->cc[0] = e->cc[0];
    out->cc[1] = e->cc[1];
}

// Subbanda de 5 GHz (0 a 3) o -1.
static int SubBand(u8 ch) {
    if ((ch & 3u) == 0u) {
        if (ch >= 36u && ch <= 48u) return 0;
        if (ch >= 52u && ch <= 64u) return 1;
        if (ch >= 100u && ch <= 144u) return 2;
    } else if ((ch & 3u) == 1u && ch >= 149u && ch <= 165u) {
        return 3;
    }
    return -1;
}

bool WifiReg_IsValidChannel(u8 band, u8 channel) {
    if (band == WIFI_BAND_2G) return channel >= 1u && channel <= 13u;
    return band == WIFI_BAND_5G && SubBand(channel) >= 0;
}

bool WifiReg_Channel(const WifiRegDomain* reg, u8 band, u8 channel, WifiChanDef* out) {
    if (!WifiReg_IsValidChannel(band, channel)) return false;
    const WifiRegEntry& e = *reg->entry;
    u8 state, dbm;
    if (band == WIFI_BAND_2G) {
        if (channel > 11u && (e.flags & WIFI_REGF_CH12_13) == 0u) return false;
        const u16 noIr = static_cast<u16>(WIFI_REGF_2G_NOIR | (channel > 11u ? WIFI_REGF_1213_NOIR : 0u));
        state = (e.flags & noIr) != 0u ? 2u : 1u;
        dbm = e.dbm2g;
    } else {
        const int sub = SubBand(channel);
        const u8 v = sub == 0 ? e.u1 : sub == 1 ? e.u2 : sub == 2 ? e.u2c : e.u3;
        if (sub == 2 && ((e.flags >> ((channel - 100u) / 4u)) & 1u) == 0u) return false;
        if (channel == 165u && (e.flags & WIFI_REGF_165) == 0u) return false;
        state = static_cast<u8>(v >> 6);
        dbm = static_cast<u8>(v & 0x3Fu);
        if (state == 0u) return false;
    }
    out->band = band;
    out->primary = channel;
    out->widthMhz = 20u;
    out->center = channel;
    out->maxDbm = dbm;
    out->passive = state == 2u ? 1u : 0u;
    return true;
}

int WifiReg_ScanList(const WifiRegDomain* reg, u32 halCaps, WifiChanDef* out, int cap) {
    int n = 0;
    if ((halCaps & WIFI_CAP_2G) != 0u) {
        static const u8 order[13] = { 1, 6, 11, 2, 3, 4, 5, 7, 8, 9, 10, 12, 13 };
        for (int i = 0; i < 13 && n < cap; ++i) {
            if (WifiReg_Channel(reg, WIFI_BAND_2G, order[i], &out[n])) ++n;
        }
    }
    if ((halCaps & WIFI_CAP_5G) != 0u) {
        for (u8 passive = 0u; passive < 2u; ++passive) {
            for (u8 ch = 36u; ch <= 165u && n < cap; ++ch) {
                if (WifiReg_Channel(reg, WIFI_BAND_5G, ch, &out[n]) && out[n].passive == passive) ++n;
            }
        }
    }
    return n;
}

void WifiReg_ApplyWidth(const WifiRegDomain* reg, WifiChanDef* chan, u8 wantedMhz) {
    chan->widthMhz = 20u;
    chan->center = chan->primary;
    if (chan->band != WIFI_BAND_5G) return;
    const int sub = SubBand(chan->primary);
    if (sub < 0) return;
    const u8 first = static_cast<u8>(sub == 0 ? 36 : sub == 1 ? 52 : sub == 2 ? 100 : 149);
    const u8 maxCode = static_cast<u8>((reg->entry->width >> (2 * sub)) & 3u);
    for (u8 width = 40u; width <= 80u && width <= wantedMhz; width = static_cast<u8>(width * 2u)) {
        if (maxCode < (width == 40u ? 1u : 2u)) return;
        const u8 count = static_cast<u8>(width / 20u);
        const u8 block = static_cast<u8>(first + ((chan->primary - first) / (4u * count)) * (4u * count));
        WifiChanDef part;
        for (u8 i = 0u; i < count; ++i) {
            if (!WifiReg_Channel(reg, WIFI_BAND_5G, static_cast<u8>(block + 4u * i), &part)) return;
            if (part.maxDbm < chan->maxDbm) chan->maxDbm = part.maxDbm;
        }
        chan->widthMhz = width;
        chan->center = static_cast<u8>(block + 2u * (count - 1u));
    }
}
