// SPDX-License-Identifier: GPL-3.0-or-later
// Pasar de la 5.3 a la 6.0 con el mismo config.ini, con el codigo real de config_store.cpp:
// que valor toma cada clave nueva sin archivo, con uno de la 5.3 y con basura, y que lo de la 5.3
// (valores, dispositivos, comentarios y claves ajenas) sigue entero al guardar.
//   cl /EHsc /I. tests\host\test_config_53.cpp + config_store
#include "src/config_store.h"
#include "src/config_merge.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
extern bool (*g_configHostSave)(const char* appsDir, const char* text);

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %.200s\n", what.c_str()); }
}

static std::string g_dir;
static std::string Ini() { return g_dir + "\\config.ini"; }
static std::string Get() {
    std::string s;
    if (FILE* f = fopen(Ini().c_str(), "rb")) {
        char buf[4096];
        for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0; ) s.append(buf, n);
        fclose(f);
    }
    return s;
}
static void Put(const std::string& s) {
    FILE* f = fopen(Ini().c_str(), "wb");
    fwrite(s.data(), 1, s.size(), f);
    fclose(f);
}

// Lo mismo que hace la consola con el texto generado.
static bool Save(const char* dir, const char* text) {
    static char merged[16384];
    if (g_dir != dir || !ConfigMerge_Build(Get().c_str(), text, "saved_", merged, sizeof(merged))) return false;
    Put(merged);
    return true;
}

static std::string Value(const std::string& text, const std::string& key) {
    size_t len = 0;
    const char* p = ConfigMerge_Find(text.c_str(), key.c_str(), key.size(), &len);
    return p ? std::string(p + key.size() + 1, len - key.size() - 1) : "(falta)";
}

// Un config.ini escrito por la 5.3 con casi todo cambiado, mas lo que anade el usuario.
static const char k53[] =
    "; mi consola\r\n[AnyLink360]\r\naudio_volume=55\r\naudio_muted=1\r\nmic_volume=33\r\nmic_enabled=0\r\nmic_muted=1\r\n"
    "audio_profile_mode=1\r\naudio_quality=0\r\naudio_low_latency=1\r\naudio_output_mode=2\r\nusb_volume=44\r\nusb_muted=1\r\n"
    "usb_audio_enabled=0\r\nusb_audio_default_v2=1\r\nble_default_v2=1\r\nusb_channel_mode=1\r\nauto_reconnect=0\r\n"
    "bt_boot_guard=0\r\nbt_boot_guard_sec=33\r\nusb_eth_enabled=1\r\nbt_hci_cmd_timeout_ms=2500\r\nbt_ohci_rescan=1\r\n"
    "bt_last_ctrl=1\r\nbt_last_port=2\r\nbt_audio_enabled=0\r\nds4_audio_enabled=1\r\nbt_ble_enabled=0\r\nhid_enabled=1\r\n"
    "hid_generic=1\r\nhid_keyboard_mouse=1\r\nhid_inject=0\r\nxinput_safe_hooks=0\r\nxinput_kernel_hooks=0\r\nsafe_mode=1\r\n"
    "cloud_gaming_mode=1\r\nhid_defaults_v2=1\r\nguide_quick_panel=0\r\nlanguage=4\r\nlang_defaults_v11=1\r\ntheme=3\r\n"
    "manager_advanced=1\r\nvibration_scale=40\r\nimpulse_triggers=0\r\ndiag_verbose=1\r\nlast_device=AA:BB:CC:00:00:01\r\n"
    "saved_count=2\r\nsaved_0_mac=AA:BB:CC:00:00:01\r\nsaved_0_name=Auriculares\r\nsaved_0_cod=0x240404\r\nsaved_0_kind=1\r\n"
    "saved_0_key=00112233445566778899AABBCCDDEEFF\r\nsaved_1_mac=AA:BB:CC:00:00:02\r\nsaved_1_name=Mando\r\n"
    "saved_1_cod=0x002508\r\nsaved_1_kind=2\r\n# otra nota\r\nsetup_done=1\r\nclave_de_otro=hola que tal\r\n";

struct Key { const char* name; const char* def; const char* valid; };   // valid: lo que puede quedar con basura
static const Key kNew[] = {
    { "ble_keepalive", "1", "0,1" }, { "bt_worker_event", "0", "0,1" }, { "hid_switch_minimal_init", "0", "0,1" },
    { "usbd_cfglen_patch", "0", "0,1" },
    { "wifi", "0", "0,1" }, { "usb_tether", "0", "0,1" }, { "a2dp_adaptive_bitpool", "0", "0,1" },
    { "wifi_country", "auto", "auto" }, { "net_prefer", "enet", "enet" }, { "diag_net_loopback", "0", "0,1" },
    { "usb_modeswitch", "1", "0,1" }, { "safe_boot", "1", "1" }, { "cloud_test", "0", "0" },
    { "cloud_exit_safe", "1", "0,1" }, { "cloud_exit_fix_all", "0", "0,1" }, { "cloud_exit_fix_early_notify", "0", "0,1" },
    { "cloud_exit_fix_enet_detach", "0", "0,1" }, { "cloud_exit_fix_enet_sync_detach", "0", "0,1" },
    { "cloud_exit_fix_enet_offline", "0", "0,1" }, { "cloud_exit_fix_bt_quiesce", "0", "0,1" },
    { "cloud_exit_fix_usb_quiet", "0", "0,1" }, { "cloud_exit_fix_delay_resume", "0", "0,1" },
    { "cloud_exit_fix_hold_ms", "12000", "12000,99999" }, { "manager_update_check", "1", "0,1" }, { "profiles", "1", "0,1" },
    { "profile_notice", "0", "0,1" }, { "reboot_close", "1", "0,1" }, { "guitar_pickup", "auto", "auto" },
    { "guitar_subtype", "auto", "auto" }, { "guitar_tilt_on", "*", "*" }, { "guitar_tilt_off", "*", "*" },
    { "mem_guard_kb", "*", "*" }, { "cloud_off_v62", "1", "1" }
};
static const int kNewCount = sizeof(kNew) / sizeof(kNew[0]);

static std::string Round(const char* text) {        // leer y guardar, como un arranque
    AnyLinkConfig c;
    if (text) Put(text);
    LoadAnyLinkConfig(g_dir.c_str(), c);
    SaveAnyLinkConfig(g_dir.c_str(), c);
    return Get();
}

int main(int argc, char** argv) {
    g_dir = argc > 1 ? argv[1] : ".";
    g_configHostSave = Save;
    DeleteFileA(Ini().c_str());
    DeleteFileA((Ini() + ".new").c_str());

    const std::string none = Round(NULL), old = Round(k53);
    std::string garbage[6];
    static const char* const kJunk[6] = { "", "zzz", "-1", "99999", "%s%n%x", "\xFF\xFE\x01" };

    // Cada clave que escribe la 6.0 es de la 5.3 o esta en la tabla de arriba.
    for (const char* p = none.c_str(); *p; ) {
        size_t len = 0, kl = 0;
        const char* k = NULL;
        const char* next = ConfigMerge_NextLine(p, &len);
        if (ConfigMerge_Key(p, len, &k, &kl)) {
            const std::string name(k, kl);
            size_t tmp = 0;
            bool known = ConfigMerge_Find(k53, k, kl, &tmp) != NULL || name == "config_end";
            for (int i = 0; i < kNewCount; ++i) known = known || name == kNew[i].name;
            ck(known, "clave nueva sin revisar: " + name);
        }
        p = next;
    }

    // Lo de la 5.3 sigue igual, linea a linea y en el mismo orden.
    size_t from = 0;
    for (const char* p = k53; *p; ) {
        size_t len = 0;
        const char* next = ConfigMerge_NextLine(p, &len);
        std::string want(p, len);
        if (want == "cloud_gaming_mode=1") want = "cloud_gaming_mode=0";     // la 6.2 lo apaga una vez
        const size_t at = old.find(want + "\r\n", from);
        ck(at != std::string::npos, "se pierde o cambia al guardar: " + std::string(p, len));
        if (at != std::string::npos) from = at + len;
        p = next;
    }
    ck(Round(NULL) == old, "guardar otra vez no cambia nada");
    // Quien lo vuelva a encender a mano despues, lo conserva.
    std::string again = old;
    again.replace(again.find("cloud_gaming_mode=0"), 19, "cloud_gaming_mode=1");
    ck(Value(Round(again.c_str()), "cloud_gaming_mode") == "1", "modo nube encendido a mano");
    Put(old);
    AnyLinkConfig c;
    LoadAnyLinkConfig(g_dir.c_str(), c);
    ck(c.savedDeviceCount == 2 && c.savedDevices[0].hasLinkKey && c.savedDevices[0].linkKey[15] == 0xFFu && !c.savedDevices[1].hasLinkKey, "dispositivos");
    ck(!c.cloudGamingMode && !c.cloudOnce && c.safeMode && c.language == 4, "ajustes de la 5.3");

    printf("%-33s %-10s %-10s %s\n", "clave nueva", "sin ini", "ini 5.3", "vacio | zzz | -1 | 99999 | %s%n%x | FF FE 01");
    for (int i = 0; i < kNewCount; ++i) {
        const Key& k = kNew[i];
        const std::string a = Value(none, k.name), b = Value(old, k.name);
        ck(a == b && (k.def[0] == '*' || a == k.def), std::string("valor por defecto de ") + k.name + ": " + a + " / " + b);
        std::string line;
        for (int j = 0; j < 6; ++j) {
            const std::string v = Value(Round((std::string("[AnyLink360]\r\n") + k.name + "=" + kJunk[j] + "\r\n").c_str()), k.name);
            line += (j ? " | " : "") + v;
            // Un valor que no se entiende deja el de siempre; un numero raro, uno valido.
            if (j == 0 || j == 1 || j >= 4) ck(v == a, std::string(k.name) + "=" + kJunk[j] + " da " + v);
            if (k.valid[0] != '*') ck(("," + std::string(k.valid) + ",").find("," + v + ",") != std::string::npos, std::string(k.name) + "=" + kJunk[j] + " da " + v);
        }
        printf("%-33s %-10s %-10s %s\n", k.name, a.c_str(), b.c_str(), line.c_str());
    }
    // Una linea larguisima o a medias no rompe las demas.
    const std::string longText = "[AnyLink360]\r\nbasura=" + std::string(3000, 'x') + "\r\naudio_volume=55\r\nwifi";
    const std::string longed = Round(longText.c_str());
    ck(Value(longed, "audio_volume") == "55" && Value(longed, "wifi") == "0" && Value(longed, "basura").size() == 3000u, "linea larguisima");
    DeleteFileA(Ini().c_str());
    printf("test_config_53: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
