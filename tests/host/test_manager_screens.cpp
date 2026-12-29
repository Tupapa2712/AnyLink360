// SPDX-License-Identifier: GPL-3.0-or-later
// Todas las pantallas del Manager, con manager_app.cpp entero, en cada modo de video y en los
// 7 idiomas: nada se corta, se pisa, se sale de la zona segura ni baja del tamano minimo.
//   scr.exe [carpeta]            prueba; con carpeta, ademas guarda las imagenes
//   scr.exe hash                 suma de cada imagen a 1280x720 y 1920x1080 16:9
#include "manager_screens_host.h"

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c) && ++g_fails <= 60) printf("FAIL %d: %s\n", __LINE__, #c); } while (0)

struct Mode { int w, h; BOOL wide; const char* name; };
static const Mode kModes[] = {
    { 640, 480, FALSE, "480_43" }, { 640, 480, TRUE, "480_169" }, { 720, 576, FALSE, "576_43" }, { 720, 576, TRUE, "576_169" },
    { 1024, 768, FALSE, "768_43" }, { 1280, 720, TRUE, "720" }, { 1920, 1080, TRUE, "1080" }
};
enum { MODES = sizeof(kModes) / sizeof(kModes[0]) };

template <size_t N> static void Str(char (&d)[N], const char* s) { _snprintf(d, N - 1u, "%s", s); d[N - 1u] = '\0'; }

static void Dev(AnyLinkIpcDevice& d, const char* name, const char* mac, int kind, int rssi, bool saved, bool on) {
    memset(&d, 0, sizeof(d));
    Str(d.name, name);
    Str(d.macStr, mac);
    d.deviceKind = static_cast<unsigned char>(kind);
    d.isAudioDevice = kind == 1;
    d.rssi = static_cast<signed char>(rssi);
    d.isSaved = saved;
    d.isConnected = on;
}

static void Net(AnyLinkWifiNet& n, const char* ssid, int sec, int rssi, int channel, unsigned flags) {
    memset(&n, 0, sizeof(n));
    n.ssidLen = static_cast<unsigned char>(strlen(ssid));
    memcpy(n.ssid, ssid, n.ssidLen);
    n.bands = channel > 14 ? 2 : 1;
    n.channel = static_cast<unsigned char>(channel);
    n.security = static_cast<unsigned char>(sec);
    n.rssi = static_cast<signed char>(rssi);
    n.flags = static_cast<unsigned char>(flags);
}

static AnyLinkWifiInfo g_wifiInfo;
static unsigned long __cdecl FakeWifi() { return 0ul; }

// Estado de siempre: plugin activo, adaptador, un mando y un auricular.
static void Base(ManagerApp& a) {
    g_startup.state = ANYLINK_STARTUP_UPD_UP_TO_DATE;
    a.m_attached = true;
    a.m_running = true;
    a.m_timeSec = 40.0f;
    a.m_toastTimer = 0.0f;
    a.m_toastText[0] = '\0';
    a.m_kb.state = KB_IDLE;
#ifndef HASH_ONLY
    a.m_screenTrial = false;
#endif
    memset(&a.m_profiles.m_tap, 0, sizeof(a.m_profiles.m_tap));
    a.m_profiles.m_tap.index = -1;
    memset(&a.m_padWizard.m_tap, 0, sizeof(a.m_padWizard.m_tap));
    a.m_padWizard.m_tap.index = -1;
    a.m_advancedMode = true;
    a.m_hubIndex = 0;
    a.m_theme = 0;
    AnyLinkIpcStatus& s = a.m_status;
    memset(&s, 0, sizeof(s));
    s.magic = 1u;
    s.dongleConnected = s.hciReady = 1;
    s.vendorId = 0x0BDA;
    s.productId = 0x8771;
    s.hciVersion = 10;
    s.volumePercent = 80;
    s.micVolumePercent = 70;
    Str(s.adapterName, "Realtek RTL8761BU Bluetooth 5.1");
    Str(s.hciVersionStr, "Bluetooth 5.1");
    Str(s.adapterMac, "8C:88:2B:10:20:30");
    s.connState = 3u;
    Str(s.connectedName, "Sony WH-1000XM4");
    Str(s.connectedMac, "AA:BB:CC:00:00:01");
    s.negotiatedSampleRate = 48000u;
    s.negotiatedBitpool = 53u;
    s.a2dpPacketsSent = 1234567u;
    s.a2dpPacketsFailed = 12u;
    s.aclCreditsAvailable = 6u;
    s.aclCreditsMax = 8u;
    s.levelLeft = 22000;
    s.levelRight = 15000;
    s.micLevel = 9000;
    s.deviceCount = 7u;
    Dev(s.devices[0], "Sony WH-1000XM4", "AA:BB:CC:00:00:01", 1, -48, true, true);
    Dev(s.devices[1], "DualSense Wireless Controller", "AA:BB:CC:00:00:02", 2, -55, true, false);
    Dev(s.devices[2], "Wireless Controller", "AA:BB:CC:00:00:03", 2, -60, true, false);
    Dev(s.devices[3], "8BitDo Ultimate Bluetooth Controller", "AA:BB:CC:00:00:04", 2, -61, true, false);
    Dev(s.devices[4], "Pro Controller", "AA:BB:CC:00:00:05", 2, -70, true, false);
    Dev(s.devices[5], "Logitech K380 Multi-Device Keyboard", "AA:BB:CC:00:00:06", 3, -71, false, false);
    Dev(s.devices[6], "", "AA:BB:CC:00:00:07", 0, -88, false, false);
    static const unsigned char kLink[5] = { BT_LINK_CONNECTED, BT_LINK_CONNECTING, BT_LINK_CLOSING, BT_LINK_FAILED, BT_LINK_HELD };
    a.m_btLinkCount = 5;
    for (int i = 0; i < 5; ++i) {
        memset(&a.m_btLinks[i], 0, sizeof(a.m_btLinks[i]));
        Str(a.m_btLinks[i].mac, s.devices[i].macStr);
        Str(a.m_btLinks[i].name, s.devices[i].name);
        a.m_btLinks[i].link = kLink[i];
        a.m_btLinks[i].battery = 255;
    }
    Str(s.btDiagFamily, "Realtek");
    Str(s.btDiagFirmwareFile, "rtl8761bu_fw.bin");
    Str(s.btDiagStatusText, "Firmware loaded and controller ready");
    s.btDiagValid = 1;
    s.btDiagFirmwareState = 2;

    AnyLinkUsbAudioStatus& ua = a.m_usbStatus;
    memset(&ua, 0, sizeof(ua));
    ua.magic = 1u;
    ua.attached = ua.ready = ua.streaming = ua.enabled = ua.hasMic = ua.micReady = 1;
    ua.volumePercent = 90;
    ua.channels = 2;
    ua.bitDepth = 16;
    ua.vendorId = 0x046D;
    ua.productId = 0x0A87;
    ua.sampleRate = 48000;
    ua.maxPacket = 192;
    ua.micLevel = 12000;
    ua.packetsSent = 998877u;
    Str(ua.deviceName, "Logitech G935 Gaming Headset");

    AnyLinkHidStatus& h = a.m_hidStatus;
    memset(&h, 0, sizeof(h));
    h.magic = 1u;
    h.attached = h.ready = 1;
    h.kind = HID_KIND_GAMEPAD;
    h.vid = 0x054C;
    h.pid = 0x0CE6;
    h.transport = 2;
    h.battery = 85;
    h.reports = 45678u;
    h.options = 0x0F;
    h.injectActive = h.injectAvailable = 1;
    Str(h.name, "DualSense Wireless Controller");
    h.deviceCount = h.gamepadCount = h.slotsUsed = 2;
    for (int i = 0; i < 2; ++i) {
        AnyLinkHidSlotInfo& q = h.slots[i];
        q.attached = q.ready = 1;
        q.kind = HID_KIND_GAMEPAD;
        q.battery = i ? 255 : 85;
        q.transport = static_cast<unsigned char>(((i + 1) << 4) | (i ? 1 : 2));
        q.vid = i ? 0x057E : 0x054C;
        q.pid = i ? 0x2009 : 0x0CE6;
        q.reports = 5000u;
        Str(q.name, i ? "Nintendo Switch Pro Controller" : "DualSense Wireless Controller");
    }
    h.kbmEnabled = 1;
    h.kbmSensitivity = 50;
    h.kbmDeadzone = 8;

    AnyLinkWirelessStatus& w = a.m_wirelessStatus;
    memset(&w, 0, sizeof(w));
    w.vendorId = 0x045E;
    w.productId = 0x02E6;
    w.state = ANYLINK_WLS_READY;
    w.attached = w.ready = 1;
    AnyLinkUsbEnetStatus& e = a.m_usbEnetStatus;
    memset(&e, 0, sizeof(e));
    e.magic = 1u;
    e.enabled = e.configured = e.attached = e.linkUp = e.fullDuplex = 1;
    e.state = ANYLINK_ENET_CONNECTED;
    e.speedMbps = 100;
    e.vendorId = 0x0BDA;
    e.productId = 0x8152;
    Str(e.stateText, "Connected");
    Str(e.chipset, "RTL8152B");

    a.m_ipc.m_attached = true;
    *reinterpret_cast<void**>(&a.m_ipc.m_pWifiInfo) = reinterpret_cast<void*>(FakeWifi);
    *reinterpret_cast<void**>(&a.m_ipc.m_pWifiList) = reinterpret_cast<void*>(FakeWifi);
    *reinterpret_cast<void**>(&a.m_ipc.m_pWifiDo) = reinterpret_cast<void*>(FakeWifi);

    memset(&g_wifiInfo, 0, sizeof(g_wifiInfo));
    g_wifiInfo.cbSize = sizeof(g_wifiInfo);
    g_wifiInfo.ip = 0xC0A8014Bu;
    g_wifiInfo.vid = 0x0E8D;
    g_wifiInfo.pid = 0x7961;
    g_wifiInfo.rateMbps = 144;
    g_wifiInfo.enabled = g_wifiInfo.running = 1;
    g_wifiInfo.ui = WIFI_UI_CONNECTED;
    g_wifiInfo.driver = 4;
    g_wifiInfo.driverMask = 0x10;
    g_wifiInfo.wpa3 = 1;
    memcpy(g_wifiInfo.ssid, "MiFibra-7C2A-5G-Salon de arriba", 31);
    g_wifiInfo.ssidLen = 31;
    g_wifiInfo.bands = 2;
    g_wifiInfo.channel = 36;
    g_wifiInfo.akm = 8;
    g_wifiInfo.security = WIFI_NET_WPA3;
    g_wifiInfo.rssi = -58;
    a.m_wifiInfo = g_wifiInfo;
    a.m_wifiPage = WIFI_PAGE_MAIN;
    a.m_wifiCursor = a.m_wifiScroll = 0;
    a.m_wifiNotice = MT_COUNT;
    a.m_wifiSeenCount = 5;
    Net(a.m_wifiSeen[0], "MiFibra-7C2A-5G-Salon de arriba", WIFI_NET_WPA3, -58, 36, ANYLINK_WIFI_NET_USABLE);
    Net(a.m_wifiSeen[1], "Vecino", WIFI_NET_WPA2, -71, 6, ANYLINK_WIFI_NET_USABLE);
    Net(a.m_wifiSeen[2], "WIFI-GRATIS", WIFI_NET_OPEN, -80, 11, ANYLINK_WIFI_NET_USABLE);
    Net(a.m_wifiSeen[3], "\xD0\x94\xD0\xBE\xD0\xBC 24", WIFI_NET_WPA2, -82, 1, ANYLINK_WIFI_NET_USABLE);
    Net(a.m_wifiSeen[4], "TP-Link_90AB", WIFI_NET_WPA2, -84, 3, ANYLINK_WIFI_NET_USABLE);
    a.m_wifiSavedCount = 0;
    a.m_btCursor = a.m_btScroll = 0;
    a.m_audioCursor = a.m_usbAudioCursor = a.m_diagScroll = a.m_cfgCursor = a.m_cfgScroll = 0;
    a.m_controlsCursor = a.m_controlsScroll = a.m_advCursor = 0;
    memset(a.m_hubBarLerp, 0, sizeof(a.m_hubBarLerp));
    memset(a.m_rowLerp, 0, sizeof(a.m_rowLerp));
    a.m_hubBarLerp[0] = 1.0f;
    a.m_rowLerp[0] = 1.0f;
    a.m_testerPlayer = 0;
    a.m_trailLCount = a.m_trailRCount = 0;
    a.m_kbmWizard = 0;
    a.m_mhList = false;
    a.m_wizardActive = a.m_captureActive = false;
    g_fakePadOn = true;
    memset(&g_fakePad, 0, sizeof(g_fakePad));
    g_fakePad.wButtons = XINPUT_GAMEPAD_A;
    g_fakePad.sThumbLX = 17000;
    g_fakePad.sThumbLY = -9000;
    g_fakePad.bRightTrigger = 180;
}

static void Pad(PadTester& t, bool on) {
    t.Open();
    if (!on) {
        t.m_online = false;
        t.m_tap.index = -1;
        Str(t.m_newDevice, "2DC8:3106 8BitDo Ultimate 2C");
        return;
    }
    t.m_online = true;
    t.m_newDevice[0] = '\0';
    t.m_art = PAD_ART_PS5;
    t.m_tap.index = 0;
    t.m_tap.hasLive = true;
    t.m_tap.info.count = 1u;
    t.m_tap.info.vid = 0x054C;
    t.m_tap.info.pid = 0x0CE6;
    t.m_tap.info.transport = 2u;
    AnyLinkPadLive& v = t.m_tap.live;
    memset(&v, 0, sizeof(v));
    v.reports = 900u;
    v.rawButtons = 0x12u;
    v.hasHat = 1u;
    v.hat = 1u;
    v.buttonCount = 15u;
    v.axisMask = 0x3Fu;
    for (int i = 0; i < 6; ++i) {
        v.axisHi[i] = 255;
        v.axisValue[i] = i == 1 ? 220 : 128;
        t.m_lo[i] = 90;
        t.m_hi[i] = 225;
        t.m_rest[i] = 128;
    }
    memset(&t.m_state, 0, sizeof(t.m_state));
    t.m_state.buttons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_LEFT_SHOULDER;
    t.m_state.lx = 1000;
    t.m_state.ly = -23600;
    t.m_state.rx = -32768;
    t.m_state.rt = 180;
    t.m_drawn = t.m_state;
    t.m_map.deadzone[0] = 12;
    t.m_map.deadzone[1] = 8;
}

static void Go(ManagerApp& a, AppScreen s) {
    a.m_screen = a.m_lastSubScreen = s;
    a.m_subLerp = s == SCREEN_HUB ? 0.0f : 1.0f;
}

// ---- Escenas ----
#define SCENE(n) static void n(ManagerApp& a)
SCENE(Hub) { Go(a, SCREEN_HUB); }
SCENE(HubOff) {
    Go(a, SCREEN_HUB);
    a.m_attached = false;
    a.m_hubIndex = 5;
    a.m_wirelessStatus.state = ANYLINK_WLS_FW_MISSING;
    a.m_usbEnetStatus.state = ANYLINK_ENET_HOOK_CONFLICT;
    Str(a.m_usbEnetStatus.conflictFunction, "NicStartPort");
}
SCENE(HubUpdate) {
    Go(a, SCREEN_HUB);
    g_startup.state = ANYLINK_STARTUP_UPD_AVAILABLE;
    g_startup.dismissed = false;
    Str(g_startup.currentVersionText, "6.0.0");
    Str(g_startup.remoteVersionText, "6.0.1");
    Str(g_startup.currentBuildText, "20261226-2003+e3faa3f2");
    Str(g_startup.remoteBuildText, "20270110-1200+01234567");
}
SCENE(HubToast) { Go(a, SCREEN_HUB); a.ShowToast(MText(MT_SET_FIX_BODY)); a.m_toastTimer = 2.0f; }
SCENE(NoPlugin) { Go(a, SCREEN_AUDIO); a.m_attached = false; a.m_ipc.m_attached = false; }
SCENE(Bluetooth) { Go(a, SCREEN_BLUETOOTH); a.m_btCursor = 4; }
SCENE(BluetoothTop) { Go(a, SCREEN_BLUETOOTH); a.m_status.isScanning = 1; }
SCENE(BluetoothNone) {
    Go(a, SCREEN_BLUETOOTH);
    AnyLinkIpcStatus& s = a.m_status;
    s.dongleConnected = s.hciReady = 0;
    s.deviceCount = 0u;
    s.btDiagFirmwareState = 3;
    Str(s.btDiagStatusText, "Firmware file missing");
    Str(s.btDiagReasonText, "rtl8761bu_fw.bin not found in Apps\\AnyLink 360\\firmware");
}
SCENE(Audio) { Go(a, SCREEN_AUDIO); a.m_vuLeftSmooth = 0.7f; a.m_vuRightSmooth = 0.5f; a.m_vuPeakHoldL = 0.8f; a.m_vuPeakHoldR = 0.6f; a.m_vuMicSmooth = 0.3f; }
SCENE(UsbAudio) { Go(a, SCREEN_USB_AUDIO); a.m_usbAudioCursor = 2; }
SCENE(Diag) {
    Go(a, SCREEN_DIAG);
    a.m_logLineCount = 10;
    for (int i = 0; i < 10; ++i) _snprintf(a.m_logLines[i], sizeof(a.m_logLines[i]) - 1, "[%05d] [BT] HCI command complete opcode=0x0C%02X status=0 credits=%d", 1200 + i * 37, i, i);
}
SCENE(Config) { Go(a, SCREEN_CONFIG); }
SCENE(ConfigEnd) { Go(a, SCREEN_CONFIG); a.m_cfgCursor = a.CfgItemCount() - 1; a.m_cfgScroll = a.m_cfgCursor > 10 ? a.m_cfgCursor - 10 : 0; }
SCENE(Controls) { Go(a, SCREEN_CONTROLS); }
SCENE(ControlsEnd) { Go(a, SCREEN_CONTROLS); a.m_controlsCursor = 6; }
SCENE(Remap) { Go(a, SCREEN_REMAP); Pad(a.m_padTester, true); a.m_remapCursor = 3; a.m_remapScroll = 0; }
SCENE(RemapWizard) { Remap(a); a.m_wizardActive = true; a.m_wizardStep = 4; }
SCENE(RemapCapture) { Remap(a); a.m_remapCursor = 5; a.m_captureActive = true; a.m_captureTarget = 2; }
SCENE(KbmWizard) { Go(a, SCREEN_KBM); a.m_kbmWizard = 1; a.m_kbmWizardStep = 3; }
SCENE(Tester) { Go(a, SCREEN_TESTER); Pad(a.m_padTester, true); }
SCENE(TesterNone) { Go(a, SCREEN_TESTER); Pad(a.m_padTester, false); g_fakePadOn = false; a.m_testerPlayer = 3; }
SCENE(Kbm) { Go(a, SCREEN_KBM); a.m_kbmCursor = a.m_kbmScroll = 0; }
SCENE(KbmDown) { Go(a, SCREEN_KBM); a.m_kbmCursor = 9; a.m_kbmScroll = 5; }
SCENE(Analog) { Go(a, SCREEN_ANALOG); Pad(a.m_padTester, true); }
SCENE(Layouts) { Go(a, SCREEN_LAYOUTS); a.m_layoutPreview = 3; }
SCENE(Exceptions) {
    Go(a, SCREEN_EXCEPTIONS);
    a.m_titleExcCount = 3;
    a.m_titleSeenCount = 4;
    for (int i = 0; i < 3; ++i) a.m_titleExc[i] = 0x415607E6ul + i;
    for (int i = 0; i < 4; ++i) a.m_titleSeen[i] = 0x545408A7ul + i;
    a.m_excCursor = a.m_excScroll = 0;
}
static void Info(bool whole) {
    memset(&g_updInfo, 0, sizeof(g_updInfo));
    Str(g_updInfo.self, "Hdd1:\\Apps\\AnyLink 360\\default.xex");
    Str(g_updInfo.root, "Hdd1:");
    Str(g_updInfo.plugin, "Hdd1:\\Apps\\AnyLink 360\\AnyLink360_RGH.xex");
    Str(g_updInfo.version, "6.0.0");
    Str(g_updInfo.build, "20261226-2003+e3faa3f2");
    Str(g_updInfo.backVersion, "5.3.0");
    g_updInfo.whole = whole;
    g_updTags.count = 2;
    Str(g_updTags.tag[0], "v6.0.0");
    Str(g_updTags.tag[1], "v5.3.0");
}
SCENE(Update) { Go(a, SCREEN_UPDATE); Info(true); memset(&g_upd, 0, sizeof(g_upd)); a.m_updCursor = 0; a.m_updHack = -1; a.m_updNote = MT_COUNT; }
SCENE(UpdateBusy) {
    Update(a);
    g_upd.state = ANYLINK_UPDATE_DOWNLOADING;
    g_upd.progress = 43ul;
    Str(g_upd.latestVersionText, "6.0.1");
    UiMsgSet(g_upd.message, sizeof(g_upd.message), MT_SPD_CANCELLED);
}
SCENE(Firmware) { Go(a, SCREEN_FIRMWARE); memset(&g_fw, 0, sizeof(g_fw)); a.m_fwPluginChecked = false; a.m_fwPluginPath[0] = a.m_fwLocalDir[0] = '\0'; }
SCENE(FirmwareDone) {
    Go(a, SCREEN_FIRMWARE);
    g_fw.state = ANYLINK_FIRMWARE_INSTALLING;
    g_fw.progress = 62ul;
    g_fw.fileCount = 41ul;
    Str(g_fw.versionText, "2026.12");
    Str(g_fw.firmwareDir, "Hdd1:\\Apps\\AnyLink 360\\firmware");
    a.m_fwPluginChecked = true;
    a.m_fwPluginOk = true;
    Str(a.m_fwPluginPath, "Hdd1:\\Apps\\AnyLink 360\\firmware\\rtl_bt\\rtl8761bu_fw.bin");
}
SCENE(Speed) { Go(a, SCREEN_SPEEDTEST); memset(&g_speed, 0, sizeof(g_speed)); }
SCENE(SpeedBusy) {
    Go(a, SCREEN_SPEEDTEST);
    g_speed.state = ANYLINK_SPEED_DOWNLOAD;
    g_speed.progress = 55ul;
    g_speed.pingSamplesDone = g_speed.pingSamplesTotal = 10ul;
    g_speed.pingMs = 23ul;
    g_speed.pingMinMs = 19ul;
    g_speed.pingMaxMs = 41ul;
    g_speed.downloadBytes = 5500000ull;
    g_speed.downloadTotal = 10000000ull;
    g_speed.downloadMbpsX100 = 4512ul;
    Str(g_speed.server, "speed.cloudflare.com");
}
static void InstEnv(ManagerApp& a, int step, int cursor) {
    Go(a, SCREEN_INSTALLER);
    a.m_instStep = step;
    a.m_instCursor = cursor;
    memset(&a.m_instEnv, 0, sizeof(a.m_instEnv));
    memset(&a.m_instOpts, 0, sizeof(a.m_instOpts));
    a.m_instWarned = false;
    AnyLinkInstallerEnv& e = a.m_instEnv;
    Str(e.iniPath, "Hdd1:\\launch.ini");
    e.slots.fileFound = true;
    for (int i = 0; i < 5; ++i) e.slots.slots[i].isEmpty = true;
    e.slots.slots[0].isEmpty = false;
    e.slots.slots[0].isAnyLink = true;
    Str(e.slots.slots[0].value, "Hdd:\\Apps\\AnyLink 360\\AnyLink360_RGH.xex");
    e.slots.slots[1].isEmpty = false;
    Str(e.slots.slots[1].value, "Hdd:\\Plugins\\xbdm.xex");
    e.oldAnyLinkFound = true;
    e.hddAvailable = e.localRghFound = true;
    e.found.kind = 0;
}
SCENE(Inst0) { InstEnv(a, 0, 1); }
SCENE(Inst1) { InstEnv(a, 1, 0); }
SCENE(Inst1Warn) { InstEnv(a, 1, 2); a.m_instWarned = true; a.m_instEnv.found.signals = 1u; }
SCENE(Inst2) { InstEnv(a, 2, 0); }
SCENE(Inst3) { InstEnv(a, 3, 0); a.m_instEnv.totalConflicts = 1; }
SCENE(Inst3Slot) { InstEnv(a, 3, 4); }
SCENE(Inst4) {
    InstEnv(a, 4, 0);
    memset(&g_inst, 0, sizeof(g_inst));
    g_inst.state = ANYLINK_INSTALL_DONE_REBOOT;
    g_inst.progress = 100ul;
    Str(g_inst.stepText, MText(MT_INST_STEP_RUN));
    Str(g_inst.message, MText(MT_SET_FIX_BODY));
    Str(g_inst.pluginDest, "Hdd1:\\Apps\\AnyLink 360\\AnyLink360_RGH.xex");
    Str(g_inst.iniDest, "Hdd1:\\launch.ini");
}
SCENE(Mousehook) {
    Go(a, SCREEN_MOUSEHOOK);
    a.m_mousehookCursor = a.m_mousehookScroll = 0;
    AnyLinkMousehookStatus& m = a.m_mousehookStatus;
    memset(&m, 0, sizeof(m));
    m.magic = ANYLINK_MOUSEHOOK_STATUS_MAGIC;
    m.structSize = sizeof(m);
    m.enabled = 1u;
    m.loadedLines = 12u;
    m.sensitivity = 100u;
    m.lastTitleId = 0x415607E6u;
    Str(m.lastCameraName, "Call of Duty 4: Modern Warfare");
}
SCENE(MousehookList) {
    Mousehook(a);
    a.m_mhList = true;
    a.m_mhListCursor = 1;
    a.m_mhListScroll = 0;
    a.m_mhEntries.clear();
    for (int i = 0; i < 5; ++i) {
        CamFileEntry e;
        memset(&e, 0, sizeof(e));
        e.line = i;
        e.enabled = i != 2;
        a.m_mhEntries.push_back(e);
    }
}
SCENE(DevReport) {
    Go(a, SCREEN_DEVREPORT);
    a.m_devRepCursor = a.m_devRepScroll = 0;
    memset(&a.m_devRepInfo, 0, sizeof(a.m_devRepInfo));
    a.m_devRepInfo.magic = ANYLINK_IPC_MAGIC;
    a.m_devRepInfo.count = 8u;
    for (int i = 0; i < ManagerApp::kDevRepRows; ++i) {
        AnyLinkDevReportInfo& e = a.m_devRepRows[i];
        memset(&e, 0, sizeof(e));
        e.vid = 0x054C;
        e.pid = 0x0CE6 + i;
        e.transport = 1u + i % 3;
        e.claimed = i & 1;
        Str(e.name, i ? "Guitar Hero X-plorer" : "Thrustmaster T300RS Racing Wheel");
    }
}
SCENE(Periph) {
    Go(a, SCREEN_PERIPH);
    a.m_periphCursor = a.m_periphScroll = 0;
    AnyLinkPeriphInfo& p = a.m_periphInfo;
    memset(&p, 0, sizeof(p));
    p.magic = ANYLINK_PERIPH_MAGIC;
    p.count = 1u;
    p.vid = 0x044F;
    p.pid = 0xB66E;
    p.transport = 1u;
    p.detectedClass = p.effectiveClass = 4u;
    p.axisMask = 0x0Fu;
    for (int i = 0; i < 4; ++i) { p.axisHi[i] = 1023; p.axisValue[i] = 400 + i * 100; }
    a.m_periphEdit = p.profile;
    a.m_periphCapRole = -1;
}
SCENE(Pads) {
    Go(a, SCREEN_PADS);
    a.m_padsCursor = a.m_padsScroll = 0;
    AnyLinkPadMapInfo& p = a.m_padsInfo;
    memset(&p, 0, sizeof(p));
    p.magic = ANYLINK_PADMAP_MAGIC;
    p.count = 1u;
    p.vid = 0x057E;
    p.pid = 0x0306;
    p.transport = 2u;
    p.nativeKind = 1u;
    p.battery = 70u;
    p.titleId = 0x415607E6u;
}
SCENE(PadWiz) { Go(a, SCREEN_PADWIZ); a.m_padWizard.m_running = false; a.m_padWizard.m_cursor = 0; }
SCENE(PadWizPad) {
    PadWiz(a);
    PadTap& t = a.m_padWizard.m_tap;
    t.index = 0;
    t.info.count = 1u;
    t.info.vid = a.m_padWizard.m_dev.vid = 0x054C;
    t.info.pid = a.m_padWizard.m_dev.pid = 0x0CE6;
    t.info.transport = 2u;
}
SCENE(PadWizAsk) { Go(a, SCREEN_PADWIZ); a.m_padWizard.m_running = true; a.m_padWizard.m_wiz.Start(PADWIZ_PAD); a.m_padWizard.m_wiz.m_phase = PADWIZ_ASK; a.m_padWizard.m_wiz.m_step = 5; }
SCENE(PadWizReview) { PadWizAsk(a); a.m_padWizard.m_wiz.m_phase = PADWIZ_REVIEW; }
SCENE(AdvSet) { Go(a, SCREEN_ADVSET); }
SCENE(Report) { Go(a, SCREEN_REPORT); a.m_reportSaved = true; a.m_qrSide = -1; memset(&a.m_reportIn, 0, sizeof(a.m_reportIn)); a.m_reportIn.build = "20261226-2003+e3faa3f2"; }
SCENE(ReportFail) { Go(a, SCREEN_REPORT); a.m_reportSaved = false; a.m_qrSide = -1; memset(&a.m_reportIn, 0, sizeof(a.m_reportIn)); }
SCENE(Wifi) { Go(a, SCREEN_WIFI); }
SCENE(WifiNet) { Go(a, SCREEN_WIFI); a.m_wifiPage = WIFI_PAGE_NET; a.m_wifiNet = a.m_wifiSeen[0]; }
SCENE(WifiKey) { Go(a, SCREEN_WIFI); a.m_wifiInfo.ui = WIFI_UI_WRONG_KEY; a.m_wifiInfo.ip = 0u; }
static void ProfList(ManagerApp& a) {
    Go(a, SCREEN_PROFILES);
    ProfileScreen& p = a.m_profiles;
    p.m_mode = ProfileScreen::MODE_LIST;
    p.m_cursor = p.m_scroll = 0;
    p.m_count = 6;
    for (int i = 0; i < 6; ++i) { p.m_file[i].title = 0x415607E6u + i; p.m_file[i].bad = i == 5; Str(p.m_file[i].name, i ? "Forza Motorsport 4" : "Call of Duty 4: Modern Warfare"); }
}
SCENE(Profiles) { ProfList(a); }
SCENE(ProfilesFile) { ProfList(a); a.m_profiles.m_cursor = 4; }
SCENE(ProfilesEdit) { ProfList(a); a.m_profiles.m_mode = ProfileScreen::MODE_EDIT; a.m_profiles.m_title = 0x415607E6u; a.m_profiles.m_ok = true; }
static void ProfPad(ProfileScreen& p) {
    p.m_tap.index = 0;
    p.m_tap.info.count = 1u;
    p.m_tap.info.vid = 0x054C;
    p.m_tap.info.pid = 0x0CE6;
    p.m_dev.vid = 0x054C;
    p.m_dev.pid = 0x0CE6;
}
SCENE(ProfilesPad) { ProfilesEdit(a); ProfPad(a.m_profiles); a.m_profiles.m_cursor = 9; a.m_profiles.m_scroll = 4; }
SCENE(ProfilesPadTest) { ProfilesEdit(a); ProfPad(a.m_profiles); a.m_profiles.m_mode = ProfileScreen::MODE_TEST; }
SCENE(ProfilesTest) { ProfilesEdit(a); a.m_profiles.m_mode = ProfileScreen::MODE_TEST; }
static void BtW(ManagerApp& a, BtWizStep s) {
    Go(a, SCREEN_BTWIZ);
    BtWizard& w = a.m_btWiz;
    w.m_st = a.m_status;
    w.m_online = true;
    w.m_adapter = BTA_READY;
    w.m_step = s;
    w.m_type = BTT_DS5;
    w.m_cursor = w.m_scroll = 0;
    w.m_now = 20000u;
    w.m_stepMs = 12000u;
    w.m_found = 3;
    for (int i = 0; i < 3; ++i) w.m_list[i] = a.m_status.devices[i + 1];
    w.m_target = a.m_status.devices[1];
    w.m_player = 0;
    w.m_saved = true;
    w.m_havePad = true;
    Pad(w.m_tester, true);
}
#define BTW(n, s) SCENE(n) { BtW(a, s); }
BTW(BtwAdapter, BTW_ADAPTER) BTW(BtwType, BTW_TYPE) BTW(BtwHow, BTW_HOWTO) BTW(BtwSearch, BTW_SEARCH) BTW(BtwPick, BTW_PICK)
BTW(BtwConnect, BTW_CONNECT) BTW(BtwTest, BTW_TEST) BTW(BtwDone, BTW_DONE) BTW(BtwHelp, BTW_HELP) BTW(BtwOld, BTW_OLD)
BTW(BtwConfirm, BTW_CONFIRM) BTW(BtwCable, BTW_CABLE)
SCENE(BtwNoDongle) { BtW(a, BTW_ADAPTER); a.m_btWiz.m_adapter = BTA_NO_DONGLE; }
static void WiW(ManagerApp& a, WifiWizStep s, WifiWizAdapter ad, WifiWizResult r) {
    Go(a, SCREEN_WIWIZ);
    WifiWizard& w = a.m_wiWiz;
    w.m_info = a.m_wifiInfo;
    w.m_adapter = ad;
    w.m_step = s;
    w.m_result = r;
    w.m_count = 5;
    for (int i = 0; i < 5; ++i) w.m_nets[i] = a.m_wifiSeen[i];
    memset(&w.m_req, 0, sizeof(w.m_req));
    memcpy(w.m_req.ssid, a.m_wifiInfo.ssid, 31);
    w.m_req.ssidLen = 31;
    w.m_cursor = w.m_scroll = 0;
    w.m_notice = MT_COUNT;
    w.m_now = 5000u;
    w.m_stepMs = 1000u;
}
SCENE(WiwCheck) { WiW(a, WW_CHECK, WWA_READY, WWR_OK); }
SCENE(WiwNoDriver) { WiW(a, WW_CHECK, WWA_NO_DRIVER, WWR_OK); }
SCENE(WiwNets) { WiW(a, WW_NETS, WWA_READY, WWR_OK); a.m_wiWiz.m_cursor = 1; }
SCENE(WiwConnect) { WiW(a, WW_CONNECT, WWA_READY, WWR_OK); }
SCENE(WiwTest) { WiW(a, WW_TEST, WWA_READY, WWR_OK); }
SCENE(WiwOk) { WiW(a, WW_RESULT, WWA_READY, WWR_OK); }
SCENE(WiwKey) { WiW(a, WW_RESULT, WWA_READY, WWR_KEY); }
static void Bk(ManagerApp& a, BackupStep s) {
    Go(a, SCREEN_BACKUP);
    BackupScreen& b = a.m_backup;
    b.m_step = s;
    b.m_drives.clear();
    b.m_drives.push_back("Hdd1:\\");
    b.m_drives.push_back("Usb0:\\");
    b.m_drive = 0;
    b.m_list.clear();
    for (int i = 0; i < 4; ++i) {
        BackupEntry e;
        e.root = i & 1 ? "Usb0:\\" : "Hdd1:\\";
        e.leaf = std::string(i == 3 ? BACKUP_AUTO : "AnyLink360_") + "20261226-20031" + std::string(1, static_cast<char>('0' + i)) + BACKUP_EXT;
        e.automatic = i == 3;
        b.m_list.push_back(e);
    }
    b.m_leaf = b.m_list[0].leaf;
    b.m_root = "Hdd1:\\";
    b.m_view = BackupView();
    b.m_view.info.version = "6.0.0";
    b.m_view.info.date = "20261226-200310";
    b.m_view.info.pads.push_back("2|DualSense Wireless Controller");
    b.m_view.items = 31u;
    b.m_view.count[1] = 3;
    b.m_view.count[2] = 5;
    b.m_view.count[3] = 2;
    b.m_view.count[4] = 4;
    b.m_view.sealed = true;
    b.m_marked = 7u;
    b.m_outcome = BackupOutcome();
    b.m_outcome.warn = 3u;
    b.m_outcome.files = 9;
    b.m_error = BJ_DAMAGED;
    b.m_pct = 40u;
    b.m_secrets = true;
    b.m_pending = false;
    b.m_notice = MT_COUNT;
    b.m_omitted = 0u;
    b.m_cursor = b.m_scroll = 0;
}
#define BKS(n, s) SCENE(n) { Bk(a, s); }
BKS(BkMenu, BS_MENU) BKS(BkNew, BS_NEW) BKS(BkWork, BS_WORK) BKS(BkDone, BS_DONE) BKS(BkList, BS_LIST) BKS(BkOpen, BS_OPEN)
BKS(BkWarn, BS_WARN) BKS(BkConfirm, BS_CONFIRM) BKS(BkReady, BS_READY) BKS(BkError, BS_ERROR)
SCENE(Cloud) { Go(a, SCREEN_CLOUD); a.m_cloudScreen.m_state = a.m_cloudScreen.m_opened = 0ul; a.m_cloudScreen.m_cursor = 0; }
SCENE(CloudTest) { Cloud(a); a.m_cloudScreen.m_state = 0x15ul | (2ul << 5) | (2ul << 2); a.m_cloudScreen.m_cursor = 1; }
SCENE(CloudOnce) { Cloud(a); a.m_cloudScreen.m_state = 2ul; }
SCENE(Devices) { Go(a, SCREEN_DEVICES); a.m_devices.m_state = 0x80053425ul; a.m_devices.m_cursor = 1; a.m_devices.m_ask = false; }
SCENE(DevicesAsk) { Devices(a); a.m_devices.m_ask = a.m_devices.m_pad = true; a.m_devices.m_yes = false; }
SCENE(DevicesOn) { Devices(a); a.m_devices.m_state = 0xC0011123ul; }
SCENE(Plugins) { Go(a, SCREEN_PLUGINS); a.m_plugins = PluginScreen(); a.m_plugins.Open(a.m_pluginHost); a.m_plugins.m_cursor = 1; }
SCENE(PluginsAsk) { Plugins(a); a.m_plugins.m_cursor = 0; a.m_plugins.m_ask = true; }
SCENE(PluginsDone) { Plugins(a); a.m_plugins.m_changed = true; }
SCENE(OskPass) {
    Go(a, SCREEN_WIFI);
    a.m_wifiReq.ssidLen = 6;
    memcpy(a.m_wifiReq.ssid, "Vecino", 6);
    a.OpenKeyboard(true, WIFI_NET_WPA2, false);
}
SCENE(OskSsid) { Go(a, SCREEN_WIFI); a.OpenKeyboard(false, 0, true); a.m_osk.Select(2, 3); a.m_osk.Press(); }

#ifndef HASH_ONLY
SCENE(ConfigScreen) { Go(a, SCREEN_CONFIG); while (a.CfgItemAt(a.m_cfgCursor) != ManagerApp::CFG_ASPECT) ++a.m_cfgCursor; a.m_cfgScroll = a.m_cfgCursor - 4; }
SCENE(ConfigSounds) { Go(a, SCREEN_CONFIG); while (a.CfgItemAt(a.m_cfgCursor) != ManagerApp::CFG_SOUND_VOLUME) ++a.m_cfgCursor; a.m_cfgScroll = a.m_cfgCursor - 4; }
SCENE(ScreenTrial) { ConfigScreen(a); a.m_trialAspect = MANAGER_ASPECT_AUTO; a.m_trialLarge = false; a.m_screenTrial = true; a.m_trialMs = g_tick - 3000u; }
#endif

struct Scene { const char* name; void (*set)(ManagerApp&); };
#define S(n) { #n, n }
static const Scene kScenes[] = {
    S(Hub), S(HubOff), S(HubUpdate), S(HubToast), S(NoPlugin), S(Bluetooth), S(BluetoothTop), S(BluetoothNone), S(Audio), S(UsbAudio),
    S(Diag), S(Config), S(ConfigEnd), S(Controls), S(ControlsEnd), S(Remap), S(Tester), S(TesterNone), S(Kbm), S(KbmDown),
    S(Analog), S(Layouts), S(Exceptions), S(Update), S(UpdateBusy), S(Firmware), S(FirmwareDone), S(Speed), S(SpeedBusy), S(Inst0),
    S(Inst1), S(Inst1Warn), S(Inst2), S(Inst3), S(Inst4), S(Mousehook), S(DevReport), S(Periph), S(Pads), S(PadWiz), S(PadWizAsk),
    S(PadWizReview), S(AdvSet), S(Report), S(ReportFail), S(Wifi), S(WifiNet), S(WifiKey), S(Profiles), S(ProfilesFile), S(ProfilesEdit),
    S(ProfilesTest), S(BtwAdapter), S(BtwType), S(BtwHow), S(BtwSearch), S(BtwPick), S(BtwConnect), S(BtwTest), S(BtwDone), S(BtwHelp),
    S(BtwOld), S(BtwConfirm), S(BtwCable), S(BtwNoDongle), S(WiwCheck), S(WiwNoDriver), S(WiwNets), S(WiwConnect), S(WiwTest), S(WiwOk),
    S(WiwKey), S(BkMenu), S(BkNew), S(BkWork), S(BkDone), S(BkList), S(BkOpen), S(BkWarn), S(BkConfirm), S(BkReady), S(BkError),
    S(Cloud), S(CloudTest), S(OskPass), S(OskSsid), S(CloudOnce), S(ProfilesPad), S(ProfilesPadTest), S(PadWizPad), S(RemapWizard), S(RemapCapture), S(KbmWizard),
    S(MousehookList), S(Inst3Slot),
#ifndef HASH_ONLY
    S(ConfigScreen), S(ConfigSounds), S(ScreenTrial), S(Devices), S(DevicesAsk), S(DevicesOn), S(Plugins), S(PluginsAsk), S(PluginsDone),
#endif
};
enum { SCENES = sizeof(kScenes) / sizeof(kScenes[0]) };

static void Paint(ManagerApp& a, const Scene& s) {
    g_tick = 100000u;
    Base(a);
    s.set(a);
    a.Render();
}

static unsigned long long Hash() {
    const IDirect3DDevice9* d = IDirect3DDevice9::Last();
    unsigned long long h = 1469598103934665603ull;
    for (size_t i = 0; i < d->fb.size(); ++i) h = (h ^ d->fb[i]) * 1099511628211ull;
    return h;
}

#ifndef HASH_ONLY
#include "manager_screens_checks.h"
#endif

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    const bool hash = argc > 1 && strcmp(argv[1], "hash") == 0;
    if (hash) {
        for (int m = 5; m < MODES; ++m) {
            g_fakeVideo.dwDisplayWidth = kModes[m].w;
            g_fakeVideo.dwDisplayHeight = kModes[m].h;
            g_fakeVideo.fIsWideScreen = kModes[m].wide;
            ManagerApp* a = new ManagerApp;
            if (!a->m_renderer.Initialize()) return 1;
            for (int lang = 0; lang < ML_COUNT; ++lang) {
                MSetLang(lang);
                a->m_lang = lang;
                for (int i = 0; i < SCENES; ++i) {
                    Paint(*a, kScenes[i]);
                    printf("%s %s %s %016llx\n", kModes[m].name, MLangCode(lang), kScenes[i].name, Hash());
                }
            }
        }
        return 0;
    }
#ifdef HASH_ONLY
    return 1;
#else
    return Checks(argc > 1 ? argv[1] : NULL, argc > 2 ? argv[2] : NULL);
#endif
}
