// SPDX-License-Identifier: GPL-3.0-or-later
// Wi-Fi W0: tabla de adaptadores (src/wifi/wifi_device_db.h) y clave wifi de
// config.ini.
#include <stdio.h>
#include <string.h>

#include "../../src/wifi/wifi_device_db.h"
#include "../../src/bt_chipset_db.h"
#include "../../src/config_store.h"
#include "../../src/hid_device_class_policy.h"
#include "../../src/usb_filter.h"

static int g_checks = 0, g_fails = 0;

static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s\n", what); }
}

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static void TestLookup() {
    int count = 0;
    const WifiDevice* t = Wifi_Table(&count);
    ck(count > 100, "tabla cargada");
    bool unique = true, sane = true, found = true;
    for (int i = 0; i < count; ++i) {
        const WifiDevice& d = t[i];
        for (int j = i + 1; j < count; ++j) {
            if (d.vid == t[j].vid && d.pid == t[j].pid) unique = false;
        }
        const bool storage = (d.flags & WIFI_F_STORAGE) != 0;
        if (d.family == WIFI_FAM_NONE || d.drivers[0] == WIFI_DRV_NONE || d.chip == WIFI_CHIP_NONE) sane = false;
        if (d.ifClass != (storage ? 0x08u : 0xFFu)) sane = false;
        if (!storage && (d.switchVid != 0 || d.switchPid != 0)) sane = false;
        if (Wifi_FindDevice(d.vid, d.pid) != &d) found = false;
    }
    ck(unique, "VID:PID sin repetir");
    ck(sane, "cada entrada con familia, chip, driver y clase de interfaz");
    ck(found, "busqueda por VID:PID de todas las entradas");

    const WifiDevice* d = Wifi_FindDevice(0xA69C, 0x5721);
    ck(d && (d->flags & WIFI_F_STORAGE) && d->switchVid == 0xA69C && d->switchPid == 0x8D80 &&
       !(d->flags & WIFI_F_AMBIGUOUS_ID), "A69C:5721 almacenamiento -> 8D80");
    d = Wifi_FindDevice(0x1111, 0x1111);
    ck(d && (d->flags & WIFI_F_STORAGE) && (d->flags & WIFI_F_AMBIGUOUS_ID) && d->switchPid == 0x8D80,
       "clon 1111:1111 almacenamiento, ID ambiguo");
    d = Wifi_FindDevice(0xA69C, 0x8D80);
    ck(d && d->family == WIFI_FAM_AIC && d->chip == WIFI_CHIP_AIC8800D80 && d->bt == WIFI_BT_NONE, "A69C:8D80");
    d = Wifi_FindDevice(0xA69C, 0x8D81);
    ck(d && d->chip == WIFI_CHIP_AIC8800D81 && d->bt == WIFI_BT_EXPECTED, "A69C:8D81 con Bluetooth");
    d = Wifi_FindDevice(0xA69C, 0x8D83);
    ck(d && d->family == WIFI_FAM_AIC && !(d->flags & WIFI_F_STORAGE), "A69C:8D83 ya en modo Wi-Fi");
    d = Wifi_FindDevice(0x0BDA, 0xC811);
    ck(d && d->chip == WIFI_CHIP_RTL8821C && d->drivers[0] == WIFI_DRV_RTW88, "8821CU");
    d = Wifi_FindDevice(0x2357, 0x012D);
    ck(d && d->chip == WIFI_CHIP_RTL8822B, "8822BU de TP-Link");
    d = Wifi_FindDevice(0x0BDA, 0xC812);
    ck(d && d->chip == WIFI_CHIP_RTL8822C, "8822CU");
    d = Wifi_FindDevice(0x0BDA, 0x8812);
    ck(d && d->chip == WIFI_CHIP_RTL8812A && d->bt == WIFI_BT_NONE, "8812AU");
    d = Wifi_FindDevice(0x0BDA, 0x0811);
    ck(d && d->chip == WIFI_CHIP_RTL8821A, "8821AU");
    d = Wifi_FindDevice(0x13B1, 0x0043);
    ck(d && d->chip == WIFI_CHIP_RTL8822B && d->altChip == WIFI_CHIP_RTL8822C, "13B1:0043, dos chips");
    d = Wifi_FindDevice(0x0E8D, 0x7961);
    ck(d && d->chip == WIFI_CHIP_MT7921 && d->drivers[0] == WIFI_DRV_MT7921, "MT7921U");
    d = Wifi_FindDevice(0x0E8D, 0x7612);
    ck(d && d->chip == WIFI_CHIP_MT76X2 && d->drivers[0] == WIFI_DRV_MT76X2, "MT7612U");
    d = Wifi_FindDevice(0x0E8D, 0x2870);
    ck(d && d->ifClass == 0x08 && d->switchVid == 0x0E8D && d->switchPid == 0x7612 && !Wifi_Match(0x0E8D, 0x2870, 0xFF, NULL),
       "MT7612U con su CD de controladores");
    ck(!Wifi_FindDevice(0x1234, 0x5678), "VID:PID ajeno");
}

static void TestMatch() {
    WifiMatch m;
    ck(Wifi_Match(0x0BDA, 0xC811, 0xFF, &m) && m.device && m.driverCount == 1 &&
       m.drivers[0] == WIFI_DRV_RTW88, "conocido por interfaz FF");
    ck(!Wifi_Match(0x0BDA, 0xC811, 0xE0, &m), "la interfaz Bluetooth del combo no es Wi-Fi");
    ck(!Wifi_Match(0xA69C, 0x8D81, 0xE0, &m), "la interfaz Bluetooth del AIC no es Wi-Fi");
    ck(Wifi_Match(0xA69C, 0x5721, 0x08, &m) && (m.device->flags & WIFI_F_STORAGE), "almacenamiento AIC");
    ck(!Wifi_Match(0xA69C, 0x5721, 0xFF, &m), "almacenamiento solo por su clase");
    ck(!Wifi_Match(0x1111, 0x1111, 0xFF, &m), "1111:1111 solo como almacenamiento");

    ck(Wifi_Match(0x0BDA, 0xFFF0, 0xFF, &m) && !m.device && m.family == WIFI_FAM_REALTEK &&
       m.driverCount == 1 && m.drivers[0] == WIFI_DRV_RTW88, "Realtek desconocido");
    ck(Wifi_Match(0x0E8D, 0xFFF0, 0xFF, &m) && !m.device && m.family == WIFI_FAM_MEDIATEK &&
       m.driverCount == 2 && m.drivers[0] == WIFI_DRV_MT7921 && m.drivers[1] == WIFI_DRV_MT76X2,
       "MediaTek desconocido: mt7921 antes que mt76x2");
    ck(Wifi_Match(0xA69C, 0xFFF0, 0xFF, &m) && !m.device && m.family == WIFI_FAM_AIC &&
       m.drivers[0] == WIFI_DRV_AIC8800, "AICSemi desconocido");
    ck(!Wifi_Match(0x0BDA, 0xFFF0, 0x08, &m) && !Wifi_Match(0x0E8D, 0xFFF0, 0xE0, &m) &&
       !Wifi_Match(0xA69C, 0xFFF0, 0x03, &m), "desconocido sin interfaz FF");
    ck(!Wifi_Match(0x1234, 0x5678, 0xFF, &m), "otro fabricante con FF");
    ck(!Wifi_Match(0x0BDA, 0x8152, 0xFF, &m) && !Wifi_Match(0x0BDA, 0x8153, 0xFF, &m),
       "Ethernet Realtek no es Wi-Fi");
    ck(Wifi_Match(0x0BDA, 0xC811, 0xFF, NULL), "salida opcional");
}

// Ningun mando, Bluetooth o Ethernet ya soportado puede aparecer como Wi-Fi.
static void TestNoOverlap() {
    static const unsigned char kClasses[] = { 0x00, 0x01, 0x02, 0x03, 0x08, 0x09, 0xE0, 0xEF, 0xFF };
    int count = 0;
    const WifiDevice* t = Wifi_Table(&count);
    bool noBt = true, noPad = true;
    for (int i = 0; i < count; ++i) {
        const u16 vid = t[i].vid, pid = t[i].pid;
        if (IsKnownBtAdapter(vid, pid)) { noBt = false; printf("BT %04X:%04X\n", vid, pid); }
        if (UsbFilter_IsKnownGamepadVid(vid) || vid == 0x045Eu ||
            HidClass_Known(vid, pid) != HID_CLASS_GAMEPAD ||
            UsbFilter_IsColdBoot24GHzAllowlisted(vid, pid) ||
            UsbFilter_IsColdBootHidControllerAllowlisted(vid, pid)) {
            noPad = false;
            printf("mando %04X:%04X\n", vid, pid);
        }
    }
    ck(noBt, "ninguna entrada es un adaptador Bluetooth soportado");
    ck(noPad, "ninguna entrada es un mando ni usa VID de mandos");

    // Por la regla de desconocidos: todo PID de los tres fabricantes.
    static const u16 kVids[] = { 0x0BDAu, 0x0E8Du, 0xA69Cu };
    bool btClean = true;
    int btSeen = 0;
    for (int v = 0; v < 3; ++v) {
        for (u32 pid = 0; pid <= 0xFFFFu; ++pid) {
            if (!IsKnownBtAdapter(kVids[v], static_cast<u16>(pid))) continue;
            ++btSeen;
            for (size_t c = 0; c < sizeof(kClasses); ++c) {
                if (Wifi_Match(kVids[v], static_cast<u16>(pid), kClasses[c], NULL)) {
                    btClean = false;
                    printf("BT %04X:%04X clase %02X\n", kVids[v], static_cast<unsigned>(pid), kClasses[c]);
                }
            }
        }
    }
    ck(btSeen > 0 && btClean, "ningun Bluetooth conocido cae en la regla de desconocidos");

    bool padClean = true;
    for (u32 pid = 0; pid <= 0xFFFFu; ++pid) {
        if (Wifi_Match(0x045Eu, static_cast<u16>(pid), 0xFF, NULL)) padClean = false;
    }
    ck(padClean, "ningun 045E (mandos y Xbox Wireless Adapter) es Wi-Fi");

    // Los VID:PID Ethernet de usb_enet_logic.h (hechos repetidos aqui).
    static const u16 kEnet[][2] = {
        { 0x0BDA, 0x8153 }, { 0x2357, 0x0601 }, { 0x2357, 0x0602 }, { 0x04E8, 0xA101 },
        { 0x13B1, 0x0041 }, { 0x0955, 0x09FF }, { 0x2001, 0xB301 }, { 0x413C, 0xB097 },
        { 0x0B05, 0x1976 }, { 0x20F4, 0xE02B }, { 0x20F4, 0xE02C }, { 0x0B95, 0x1790 },
        { 0x0B95, 0x178A }
    };
    bool enetClean = true;
    for (size_t i = 0; i < sizeof(kEnet) / sizeof(kEnet[0]); ++i) {
        if (Wifi_Match(kEnet[i][0], kEnet[i][1], 0xFF, NULL)) enetClean = false;
    }
    ck(enetClean, "ningun adaptador Ethernet es Wi-Fi");
}

static bool LoadText(const char* dir, const char* text, AnyLinkConfig& cfg) {
    char path[300];
    _snprintf(path, sizeof(path) - 1, "%s\\config.ini", dir);
    path[sizeof(path) - 1] = '\0';
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fputs(text, f);
    fclose(f);
    return LoadAnyLinkConfig(dir, cfg);
}

static void TestConfig(const char* dir) {
    static AnyLinkConfig cfg;
    cfg.wifiEnabled = true;
    ResetDefaultConfig(cfg);
    ck(!cfg.wifiEnabled, "wifi=0 por defecto");
    ck(LoadText(dir, "wifi=1\nconfig_end=1\n", cfg) && cfg.wifiEnabled, "wifi=1 leido");
    ck(LoadText(dir, "wifi=0\nconfig_end=1\n", cfg) && !cfg.wifiEnabled, "wifi=0 leido");
    LoadText(dir, "wifi=2\nconfig_end=1\n", cfg);
    ck(!cfg.wifiEnabled, "valor no valido: apagado");
    LoadText(dir, "wifi=1\nconfig_end=1\n", cfg);
    ck(LoadText(dir, "vibration_scale=50\nconfig_end=1\n", cfg) && !cfg.wifiEnabled,
       "config.ini sin wifi: apagado");
}

int main(int argc, char** argv) {
    TestLookup();
    TestMatch();
    TestNoOverlap();
    TestConfig(argc > 1 ? argv[1] : ".");
    printf("test_wifi_device_db: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
