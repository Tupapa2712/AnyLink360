// SPDX-License-Identifier: GPL-3.0-or-later
// [DIAG-NEWDEV]: que se anota, que texto sale y que nunca lleve nombres ni numeros de serie.
#include <stdio.h>
#include "wifi_test_util.h"
#include "../../src/new_device.h"
#include "../../src/usb_hci_core.h"
#include <windows.h>
#include <string.h>

#define CHECK(c) ck((c), #c)
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static u8 g_dev[18] = { 18, 1, 0, 2, 0, 0, 0, 64, 0x34, 0x12, 0x78, 0x56, 0x05, 0x01, 1, 2, 3, 1 };
static const u8 kCfg[] = {
    9, 2, 41, 0, 1, 1, 4, 0x80, 50,
    9, 4, 0, 0, 2, 3, 0, 0, 0,   9, 0x21, 0x11, 1, 0, 1, 0x22, 90, 0,   7, 5, 0x81, 3, 32, 0, 4,   7, 5, 0x02, 3, 32, 0, 4
};

static void TestWho() {
    CHECK(NewDev_IsUnknownHid(0x1234, 0x5678, 3, 0));
    CHECK(!NewDev_IsUnknownHid(0x1234, 0x5678, 3, 1) && !NewDev_IsUnknownHid(0x1234, 0x5678, 3, 2));     // teclado, raton
    CHECK(!NewDev_IsUnknownHid(0x1234, 0x5678, 8, 0) && !NewDev_IsUnknownHid(0x054C, 0x09CC, 3, 0));
    CHECK(!NewDev_IsUnknownHid(0x045E, 0x0001, 3, 0) && !NewDev_IsUnknownHid(0x05AC, 0x0001, 3, 0));
    CHECK(!NewDev_IsUnknownHid(0x289B, 0x002B, 3, 0) && NewDev_IsUnknownHid(0x289B, 0x0017, 3, 0));
    CHECK(NewDev_IsUnknownBt(0x33FA, 0x0012) && !NewDev_IsUnknownBt(0x33FA, 0x0010));
    CHECK(!NewDev_IsUnknownBt(0x2357, 0x0604) && !NewDev_IsUnknownBt(0x0A12, 0x0001) && !NewDev_IsUnknownBt(0x0E8D, 0x7961));
    CHECK(NewDev_IsUnknownBt(0x33FA, 0x0099) && HciUsb_IsAllowlistedAdapter(0x33FA, 0x0012));
}

static void TestText() {
    char t[NEWDEV_TEXT];
    NewDev_FormatDevice(NEWDEV_HID, g_dev, kCfg, sizeof(kCfg), t, sizeof(t));
    CHECK(strcmp(t, "1234:5678 rev=0x0105 clase=0x00/0x00/0x00; interfaz 0.0 0x03/0x00/0x00 0x81/int/32 0x02/int/32"
                    " - HID sin reclamar: si es un mando, prueba hid_generic=1") == 0);
    NewDev_FormatDevice(NEWDEV_WIRELESS, g_dev, NULL, 0, t, sizeof(t));
    CHECK(strcmp(t, "1234:5678 rev=0x0105 clase=0x00/0x00/0x00 - sin reclamar: no esta en las tablas") == 0);
    // Los indices de los textos (nombre y serie) no salen: cambiarlos no cambia la linea.
    char a[NEWDEV_TEXT], b[NEWDEV_TEXT];
    NewDev_FormatDevice(NEWDEV_HID, g_dev, kCfg, sizeof(kCfg), a, sizeof(a));
    g_dev[14] = 77; g_dev[15] = 78; g_dev[16] = 79;
    NewDev_FormatDevice(NEWDEV_HID, g_dev, kCfg, sizeof(kCfg), b, sizeof(b));
    CHECK(strcmp(a, b) == 0);
    // Cortado por cualquier sitio y con cualquier byte cambiado: sin leer fuera y con su final.
    Guarded g;
    for (u32 n = 0; n <= sizeof(kCfg); ++n) {
        NewDev_FormatDevice(NEWDEV_HID, g_dev, g.Put(kCfg, n), n, t, sizeof(t));
        CHECK(strstr(t, "hid_generic=1") != NULL);
    }
    for (u32 i = 0; i < sizeof(kCfg); ++i) for (int v = 0; v < 256; v += 5) {
        u8 c[sizeof(kCfg)];
        memcpy(c, kCfg, sizeof(c));
        c[i] = (u8)v;
        NewDev_FormatDevice(NEWDEV_HID, g_dev, g.Put(c, sizeof(c)), sizeof(c), t, sizeof(t));
        if (strlen(t) >= sizeof(t) || !strstr(t, "hid_generic=1")) CHECK(false);
    }
    // Muchas interfaces: se corta, avisa y conserva el final.
    u8 many[256];
    memset(many, 0, sizeof(many));
    many[0] = 9; many[1] = 2; many[2] = 255;
    for (int o = 9; o + 9 <= 255; o += 9) { many[o] = 9; many[o + 1] = 4; many[o + 5] = 0xFF; }
    NewDev_FormatDevice(NEWDEV_BLUETOOTH, g_dev, many, 255, t, sizeof(t));
    CHECK(strstr(t, " ... - Bluetooth por su clase") != NULL && strlen(t) < sizeof(t));

    NewDevBt bt = { "Barrot", "", 1, 0x0E, 0x0A5C, 0x1234, true };
    NewDev_FormatBt(0x33FA, 0x0012, bt, t, sizeof(t));
    CHECK(strcmp(t, "33FA:0012 Bluetooth: chip=Barrot fabricante=0x0A5C version=0x0E lmp=0x1234 firmware=ninguno (no necesita) "
                    "resultado=listo") == 0);
    bt.chip = NULL; bt.firmware = "rtl8761bu_fw.bin"; bt.firmwareState = 3; bt.ready = false;
    NewDev_FormatBt(1, 2, bt, t, sizeof(t));
    CHECK(strstr(t, "chip=desconocido") && strstr(t, "rtl8761bu_fw.bin (falta) resultado=no arranca"));
}

static void TestOnce() {
    static NewDevList l;
    CHECK(NewDevList_Add(l, 5, "uno", false) && !NewDevList_Add(l, 5, "otro", false) && l.count == 1);
    CHECK(strcmp(l.text[0], "uno") == 0);
    CHECK(!NewDevList_Add(l, 5, "uno", true) && NewDevList_Add(l, 5, "dos", true) && l.count == 1 && strcmp(l.text[0], "dos") == 0);
    for (u32 k = 10; k < 30; ++k) NewDevList_Add(l, k, "x", false);
    CHECK(l.count == NEWDEV_MAX && !NewDevList_Add(l, 99, "x", false) && NewDevList_Add(l, 5, "tres", true));
}

int main() {
    TestWho();
    TestText();
    TestOnce();
    printf("test_new_device: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
