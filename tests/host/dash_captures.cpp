// SPDX-License-Identifier: GPL-3.0-or-later
// Capturas del Manager para los dashboards: las pantallas de verdad, pintadas en el PC con el
// mismo codigo que en la consola (como test_manager_screens), con datos de ejemplo neutros.
// No es una prueba. Se compila y se ejecuta con dash_captures.cmd; scripts\gen_dash_art.py --captures usa lo que pinta.
//   dash_captures.exe carpeta
#include "manager_screens_host.h"      // define y quita su propio main
#define main test_manager_screens_main
#include "test_manager_screens.cpp"
#undef main

// Sin marcas, direcciones ni modelos: nada de un aparato concreto.
static void Neutral(ManagerApp& a) {
    AnyLinkIpcStatus& s = a.m_status;
    Str(s.adapterName, "Bluetooth adapter");
    s.adapterMac[0] = '\0';
    Str(s.btDiagStatusText, "Ready");
    Str(s.btDiagFamily, "Bluetooth");
    s.btDiagFirmwareFile[0] = '\0';
    Str(s.connectedName, "Wireless headphones");
    s.connectedMac[0] = '\0';
    s.a2dpPacketsFailed = 0u;
    static const char* const kNames[4] = { "Wireless headphones", "Bluetooth controller", "Arcade stick", "Bluetooth keyboard" };
    static const unsigned char kLink[4] = { BT_LINK_CONNECTED, BT_LINK_CONNECTED, BT_LINK_HELD, BT_LINK_HELD };
    s.deviceCount = 4u;
    a.m_btLinkCount = 4;
    for (int i = 0; i < 4; ++i) {
        char id[4] = { static_cast<char>('1' + i), '\0' };
        Dev(s.devices[i], kNames[i], id, i == 0 ? 1 : i == 3 ? 3 : 2, -45 - i * 6, true, i < 2);
        Str(a.m_btLinks[i].mac, id);
        Str(a.m_btLinks[i].name, kNames[i]);
        a.m_btLinks[i].link = kLink[i];
    }
    AnyLinkHidStatus& h = a.m_hidStatus;
    Str(h.name, "Gamepad");
    Str(h.slots[0].name, "Gamepad");
    Str(h.slots[1].name, "Arcade stick");
    h.vid = h.slots[0].vid = h.slots[1].vid = 0x1209;       // reservado para ejemplos (pid.codes)
    h.pid = h.slots[0].pid = 0x0001;
    h.slots[1].pid = 0x0002;
    a.m_localHidEnabled = true;
    Str(a.m_usbStatus.deviceName, "USB headset");
    Str(a.m_usbEnetStatus.chipset, "");
}

static void Tap(ManagerApp& a) {
    a.m_padTester.m_art = PAD_ART_GENERIC;
    a.m_padTester.m_tap.info.vid = 0x1209;
    a.m_padTester.m_tap.info.pid = 0x0001;
}

static void CapHub(ManagerApp& a) { Hub(a); Neutral(a); a.m_status.streamActive = 1; }
static void CapBluetooth(ManagerApp& a) { Bluetooth(a); Neutral(a); a.m_btCursor = 1; }
static void CapAudio(ManagerApp& a) { Audio(a); Neutral(a); }
static void CapControls(ManagerApp& a) { Controls(a); Neutral(a); }
static void CapTester(ManagerApp& a) { Tester(a); Neutral(a); Tap(a); }
static void CapRemap(ManagerApp& a) { Remap(a); Neutral(a); Tap(a); }
static void CapKbm(ManagerApp& a) { Kbm(a); Neutral(a); }
static void CapConfig(ManagerApp& a) { Config(a); Neutral(a); }

int main(int argc, char** argv) {
    static const Scene kCaps[] = {
        { "hub", CapHub }, { "bluetooth", CapBluetooth }, { "audio", CapAudio }, { "controls", CapControls },
        { "tester", CapTester }, { "remap", CapRemap }, { "kbm", CapKbm }, { "config", CapConfig }
    };
    if (argc < 2) return 2;
    ManagerApp* a = NewApp(kModes[5]);                 // 1280x720, 16:9
    MSetLang(ML_EN);
    a->m_lang = ML_EN;
    for (size_t i = 0; i < sizeof(kCaps) / sizeof(kCaps[0]); ++i) {
        char path[400];
        g_fakeRaster = true;
        Paint(*a, kCaps[i]);
        _snprintf(path, sizeof(path) - 1u, "%s\\%s.bmp", argv[1], kCaps[i].name);
        path[sizeof(path) - 1u] = '\0';
        if (!ShotSave(path)) return 1;
        printf("%s\n", path);
    }
    delete a;
    return 0;
}
