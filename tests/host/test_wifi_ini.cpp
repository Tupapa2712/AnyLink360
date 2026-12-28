// SPDX-License-Identifier: GPL-3.0-or-later
// wifi.ini (W8): lo que se guarda vuelve igual, el formato de antes sigue valiendo
// y un archivo danado no rompe nada.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#include "../../src/wifi/wifi_device_db.h"
#include "../../src/wifi/wifi_frame.h"
#include "../../src/wifi/wifi_ini.h"

static int g_checks = 0, g_fail = 0;
static void ck(bool ok, const char* what) { ++g_checks; if (!ok) { ++g_fail; printf("FALLO: %s\n", what); } }

static u32 g_r = 1u;
static u32 Rnd() { g_r = g_r * 1103515245u + 12345u; return g_r >> 16; }

static void Parse(const std::string& s, WifiIni* o) { WifiIni_Parse(s.data(), (u32)s.size(), o); }

static WifiIniNet Net(const std::string& ssid, const std::string& pass) {
    WifiIniNet n;
    memset(&n, 0, sizeof(n));
    memcpy(n.ssid, ssid.data(), ssid.size());
    n.ssidLen = (u8)ssid.size();
    n.hasPass = !pass.empty();
    memcpy(n.pass, pass.data(), pass.size());
    n.passLen = (u8)pass.size();
    return n;
}

static bool RoundTrip(const WifiIni& a) {
    char buf[WIFI_INI_MAX_BYTES];
    const u32 n = WifiIni_Serialize(&a, buf, sizeof(buf));
    WifiIni b;
    WifiIni_Parse(buf, n, &b);
    if (n == 0 || !WifiIni_IsComplete(buf, n) || b.lossy || !WifiIni_Same(&a, &b) || a.adapterCount != b.adapterCount) return false;
    for (int i = 0; i < a.adapterCount; ++i) {
        const WifiIniAdapter &x = a.adapter[i], &y = b.adapter[i];
        if (x.vid != y.vid || x.pid != y.pid || x.driver != y.driver || x.manual != y.manual || x.rssi != y.rssi ||
            x.connectMs != y.connectMs || x.dhcpMs != y.dhcpMs) return false;
    }
    return true;
}

int main() {
    WifiIni i;
    // Formato de W5 a W7, tal cual.
    Parse("\xEF\xBB\xBFssid=Mi Red\r\npassword=  clave = con; cosas# \r\nhidden=1\r\n\r\nssid=Libre\n", &i);
    ck(i.count == 2 && !i.lossy && i.net[0].hidden && strcmp(i.net[0].pass, "clave = con; cosas#") == 0 && !i.net[1].hasPass &&
       !i.net[0].manual && i.net[0].policy == WIFI_POLICY_AUTO, "formato anterior: mismas redes, conexion automatica");
    ck(RoundTrip(i), "y se vuelve a escribir igual");

    const char* odd[] = { "\"", "\"\"", "a\"b", "\"Casa\"", " ", "  bordes  ", "a=b", "=", ";no comentario", "#x", "[seccion]", "caf\xC3\xA9 \xE2\x98\x95",
                          "\xFF\xFE\x80", "12345678901234567890123456789012", "ssid=otra", "tab\tdentro", "\r\n", "a\nb", "\x7F", "\\x41" };
    for (int k = 0; k < (int)(sizeof(odd) / sizeof(odd[0])); ++k) {
        memset(&i, 0, sizeof(i));
        WifiIniNet n = Net(odd[k], std::string(odd[k]) + odd[k]);
        n.hidden = (k & 1) != 0; n.manual = (k & 2) != 0; n.policy = (u8)(k % 3);
        ck(WifiIni_Put(&i, &n) && RoundTrip(i), odd[k]);
    }
    memset(&i, 0, sizeof(i));
    const std::string nul("a\0b", 3);
    WifiIniNet z = Net(nul, nul);
    ck(WifiIni_Put(&i, &z) && RoundTrip(i) && i.net[0].ssidLen == 3, "SSID con un cero dentro");

    // Al azar: todos los bytes, todos los tamanos y el archivo lleno.
    bool all = true;
    u32 longest = 0;
    for (int t = 0; t < 3000; ++t) {
        memset(&i, 0, sizeof(i));
        const int nets = t < 20 ? 8 : (int)(Rnd() % 9);
        for (int k = 0; k < nets; ++k) {
            const u32 sl = t < 20 ? 32 : 1 + Rnd() % 32, pl = t < 20 ? 64 : Rnd() % 65;
            std::string s, p;
            for (u32 q = 0; q < sl; ++q) s += (char)(t < 20 ? 1 + Rnd() % 31 : Rnd());
            for (u32 q = 0; q < pl; ++q) p += (char)(t < 20 ? 1 + Rnd() % 31 : Rnd());
            WifiIniNet n = Net(s, p);
            n.hidden = n.manual = true; n.policy = 2;
            if (WifiIni_Find(&i, n.ssid, n.ssidLen) < 0) WifiIni_Put(&i, &n);
        }
        for (int k = 0; k < WIFI_INI_MAX_ADAPTERS; ++k) {
            WifiIniAdapter* a = WifiIni_Adapter(&i, (u16)Rnd(), (u16)(k * 257), true);
            a->driver = (u8)(1 + Rnd() % 4); a->manual = (Rnd() & 1) != 0; a->rssi = (s8)-(int)(Rnd() % 128);
            a->connectMs = 65535; a->dhcpMs = (u16)Rnd();
        }
        char buf[WIFI_INI_MAX_BYTES];
        const u32 n = WifiIni_Serialize(&i, buf, sizeof(buf));
        if (n > longest) longest = n;
        all = all && RoundTrip(i);
    }
    ck(all, "3000 archivos al azar, ida y vuelta");
    ck(longest != 0 && longest < WIFI_INI_MAX_BYTES, "el mayor archivo posible cabe");
    printf("wifi.ini mas largo: %u bytes de %u\n", longest, WIFI_INI_MAX_BYTES);
    char small_[64];
    ck(WifiIni_Serialize(&i, small_, sizeof(small_)) == 0 && small_[0] == 0, "si no cabe, nada a medias");

    // Redes: limite, sustituir, olvidar y preferencia.
    memset(&i, 0, sizeof(i));
    for (int k = 0; k < 8; ++k) { WifiIniNet n = Net(std::string(1, (char)('a' + k)), "12345678"); ck(WifiIni_Put(&i, &n), "caben ocho"); }
    WifiIniNet n = Net("nueva", "12345678");
    ck(!WifiIni_Put(&i, &n) && i.count == 8, "la novena no entra ni borra otra");
    n = Net("c", "otraclave");
    ck(WifiIni_Put(&i, &n) && i.count == 8 && i.net[0].ssid[0] == 'c' && strcmp(i.net[0].pass, "otraclave") == 0, "guardar una conocida la cambia y la pone la primera");
    ck(WifiIni_Forget(&i, 0) && i.count == 7 && WifiIni_Find(&i, (const u8*)"c", 1) < 0, "olvidar");
    bool clean = true;
    for (size_t k = 0; k < sizeof(WifiIniNet); ++k) clean = clean && ((const u8*)&i.net[7])[k] == 0;
    ck(clean, "y no queda su clave en memoria");
    ck(!WifiIni_Forget(&i, 7) && !WifiIni_Forget(&i, -1), "posiciones que no existen");

    // Adaptadores.
    Parse("adapter=0E8D:7961 driver=mt7921 mode=manual connect_ms=900 dhcp_ms=70000 signal=-52\nadapter=0bda:b812 driver=RTW88\n"
          "adapter=1234 driver=rtw88\nadapter=0E8D:7612 driver=otro\nadapter=0E8D:7961 driver=mt76x2\nssid=x\n", &i);
    ck(i.adapterCount == 2 && i.adapter[0].driver == WIFI_DRV_MT7921 && i.adapter[0].manual && i.adapter[0].connectMs == 900 &&
       i.adapter[0].dhcpMs == 65535 && i.adapter[0].rssi == -52, "driver por VID:PID");
    ck(i.adapter[1].vid == 0x0BDA && i.adapter[1].pid == 0xB812 && i.adapter[1].driver == WIFI_DRV_RTW88 && !i.adapter[1].manual, "y en minusculas");
    ck(i.lossy && i.count == 1, "las lineas que no valen se saltan y se recuerda que las habia");
    memset(&i, 0, sizeof(i));
    for (int k = 0; k < 9; ++k) { WifiIniAdapter* a = WifiIni_Adapter(&i, 1, (u16)k, true); a->driver = 1; a->manual = k < 2; }
    ck(i.adapterCount == 8 && WifiIni_Adapter(&i, 1, 0, false) && WifiIni_Adapter(&i, 1, 1, false) && !WifiIni_Adapter(&i, 1, 2, false) &&
       WifiIni_Adapter(&i, 1, 8, false), "lleno: sale el automatico mas antiguo, no los elegidos a mano");

    // Archivo danado.
    Parse("ssid=buena\npassword=12345678\nssid_hex=ZZ\npassword=perdida\nssid_hex=4\nssid_hex=\nssid=" + std::string(33, 'x') + "\nssid=\nbasura\n", &i);
    ck(i.count == 1 && i.lossy && strcmp(i.net[0].pass, "12345678") == 0, "una linea mala no se lleva la clave de otra red");
    Parse("ssid=larga\npassword=" + std::string(80, 'k') + "\n", &i);
    ck(i.net[0].badPass && i.lossy, "clave imposible");
    char buf[WIFI_INI_MAX_BYTES];
    u32 len = WifiIni_Serialize(&i, buf, sizeof(buf));
    WifiIni j;
    WifiIni_Parse(buf, len, &j);
    ck(j.count == 1 && j.net[0].badPass, "al reescribirla no pasa a parecer una red abierta");
    memset(&i, 0, sizeof(i));
    n = Net("casa", "12345678");
    WifiIni_Put(&i, &n);
    len = WifiIni_Serialize(&i, buf, sizeof(buf));
    bool cut = true;
    for (u32 k = 0; k < len; ++k) cut = cut && !WifiIni_IsComplete(buf, k);
    ck(cut && WifiIni_IsComplete(buf, len), "un archivo cortado se nota en cualquier punto");
    for (int t = 0; t < 20000; ++t) {
        std::string x(buf, len);
        for (int q = 0; q < 6; ++q) x[Rnd() % x.size()] = (char)Rnd();
        x.resize(Rnd() % (x.size() + 1));
        Parse(x, &j);
        if (j.count > WIFI_INI_MAX_NETS || j.adapterCount > WIFI_INI_MAX_ADAPTERS) { ck(false, "limites"); break; }
        if (!RoundTrip(j) && !j.lossy) { ck(false, "lo leido de un archivo danado se puede guardar"); break; }
    }
    ck(true, "20000 archivos danados");
    printf("test_wifi_ini: %d checks, %d fallos\n", g_checks, g_fail);
    return g_fail != 0;
}
