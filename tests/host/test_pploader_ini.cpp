// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for #64 (Peer Pressure / pploader.ini).
//   MSVC:  cl /nologo /EHsc /I. tests\host\test_pploader_ini.cpp
//   Linux: g++ -std=c++11 -D_snprintf=snprintf -I. tests/host/test_pploader_ini.cpp
#include <stdio.h>
#include <string.h>
#include "src/launch_ini_editor.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

// Minimal copy of pploader 1.2 ParsePluginIni (proferabg/pploader, MIT) to check
// that what we write is what pploader will load.
static void PpParse(const char* text, char plugins[5][260]) {
    memset(plugins, 0, 5 * 260);
    bool in = false;
    const char* p = text ? text : "";
    while (*p) {
        const char* e = p;
        while (*e && *e != '\r' && *e != '\n') ++e;
        char line[512];
        LaunchIni_TrimCopy(p, static_cast<size_t>(e - p), line, sizeof(line));
        p = e;
        while (*p == '\r' || *p == '\n') ++p;
        if (!line[0] || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            char* c = strchr(line, ']');
            if (!c) { in = false; continue; }
            *c = 0;
            char sec[64];
            LaunchIni_TrimCopy(line + 1, strlen(line + 1), sec, sizeof(sec));
            in = LaunchIni_EqualsNoCase(sec, "Plugins");
            continue;
        }
        if (!in) continue;
        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char key[64];
        LaunchIni_TrimCopy(line, strlen(line), key, sizeof(key));
        char val[260];
        LaunchIni_TrimCopy(eq + 1, strlen(eq + 1), val, sizeof(val));
        // pploader GetPluginIndex: "Plugin" + one digit 1..5, any case.
        if (strlen(key) != 7 || key[6] < '1' || key[6] > '5') continue;
        char head[7];
        memcpy(head, key, 6);
        head[6] = 0;
        if (!LaunchIni_EqualsNoCase(head, "Plugin")) continue;
        memcpy(plugins[key[6] - '1'], val, strlen(val) + 1);
    }
}

static const char* kAny = "Hdd:\\PeerPressure\\AnyLink360.xex";
static const char* kThermal = "Hdd:\\PeerPressure\\thermal-manager.xex";

int main() {
    static char scratch[18432], out[18432], out2[18432];
    int slot = 0, conf = 0, bare = 0;
    char pl[5][260];

    // 1) Exact broken file reported in #64 (written by Manager 5.3.0).
    const char* broken =
        "[Plugins]\r\nPlugin2 = Hdd:\\PeerPressure\\thermal-manager.xex\r\nPlugin3 = \r\n"
        "Plugin4 = \r\nPlugin5 = \r\nHdd:\\PeerPressure\\AnyLink360.xex\r\n";
    CHECK(PpLoaderIni_Edit(broken, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    CHECK(slot == 1 && bare == 1);
    PpParse(out, pl);
    CHECK(strcmp(pl[0], kAny) == 0);
    CHECK(strcmp(pl[1], kThermal) == 0);
    CHECK(pl[2][0] == 0 && pl[3][0] == 0 && pl[4][0] == 0);
    CHECK(strstr(out, "\r\nHdd:\\PeerPressure\\AnyLink360.xex") == NULL); // no bare line left
    // Byte-for-byte the file the reporter wrote by hand (pploader's own format).
    CHECK(strcmp(out, "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\AnyLink360.xex\r\n"
                      "Plugin2 = Hdd:\\PeerPressure\\thermal-manager.xex\r\n"
                      "Plugin3 = \r\nPlugin4 = \r\nPlugin5 = \r\n") == 0);

    // 2) Reporter's manual file is kept as is (slot 1 reused, thermal untouched).
    const char* manual =
        "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\AnyLink360.xex\r\n"
        "Plugin2 = Hdd:\\PeerPressure\\thermal-manager.xex\r\nPlugin3 = \r\nPlugin4 = \r\nPlugin5 = \r\n";
    CHECK(PpLoaderIni_Edit(manual, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    PpParse(out, pl);
    CHECK(slot == 1 && bare == 0 && strcmp(pl[0], kAny) == 0 && strcmp(pl[1], kThermal) == 0);

    // 3) Idempotent: editing twice gives the same text.
    CHECK(PpLoaderIni_Edit(out, kAny, 0, false, NULL, scratch, sizeof(scratch), out2, sizeof(out2), &slot, &conf, &bare));
    CHECK(strcmp(out, out2) == 0);

    // 4) pploader default file (xbdm in Plugin1): AnyLink goes to Plugin2.
    const char* def = "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\xbdm.xex\r\nPlugin2 = \r\nPlugin3 = \r\nPlugin4 = \r\nPlugin5 = ";
    CHECK(PpLoaderIni_Edit(def, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    PpParse(out, pl);
    CHECK(slot == 2 && strcmp(pl[0], "Hdd:\\PeerPressure\\xbdm.xex") == 0 && strcmp(pl[1], kAny) == 0);

    // 5) No ini at all: keep pploader's xbdm default, AnyLink in Plugin2.
    CHECK(PpLoaderIni_Edit("", kAny, 0, false, "Hdd:\\PeerPressure\\xbdm.xex", scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    PpParse(out, pl);
    CHECK(slot == 2 && strcmp(pl[1], kAny) == 0);
    CHECK(PpLoaderIni_Edit(NULL, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    PpParse(out, pl);
    CHECK(slot == 1 && strcmp(pl[0], kAny) == 0);

    // 6) All five slots used by other plugins: fail-closed, nothing written.
    const char* full = "[Plugins]\r\nPlugin1 = Hdd:\\a.xex\r\nPlugin2 = Hdd:\\b.xex\r\nPlugin3 = Hdd:\\c.xex\r\n"
                       "Plugin4 = Hdd:\\d.xex\r\nPlugin5 = Hdd:\\e.xex\r\n";
    CHECK(!PpLoaderIni_Edit(full, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));

    // 7) Conflicting old BT plugin removed only when asked; others kept.
    const char* bt = "[Plugins]\r\nPlugin1 = Hdd:\\bt360.xex\r\nPlugin2 = Hdd:\\PeerPressure\\thermal-manager.xex\r\n";
    CHECK(PpLoaderIni_Edit(bt, kAny, 0, true, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    PpParse(out, pl);
    CHECK(conf == 1 && slot == 1 && strcmp(pl[0], kAny) == 0 && strcmp(pl[1], kThermal) == 0);

    // 8) Comments and other sections survive.
    const char* cm = "; my notes\r\n[Other]\r\nfoo = bar\r\n[Plugins]\r\n# keep\r\nPlugin1 = \r\n";
    CHECK(PpLoaderIni_Edit(cm, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    CHECK(strstr(out, "; my notes") && strstr(out, "foo = bar") && strstr(out, "# keep"));

    // 9) Uninstall: AnyLink slot blanked, bare lines removed, thermal kept.
    int removed = 0;
    CHECK(PpLoaderIni_RemoveAnyLink(broken, scratch, sizeof(scratch), out, sizeof(out), &removed));
    PpParse(out, pl);
    CHECK(removed == 1 && pl[0][0] == 0 && strcmp(pl[1], kThermal) == 0 && !LaunchIni_ContainsNoCase(out, "AnyLink360"));
    CHECK(PpLoaderIni_RemoveAnyLink(manual, scratch, sizeof(scratch), out, sizeof(out), &removed));
    PpParse(out, pl);
    CHECK(removed == 1 && pl[0][0] == 0 && strcmp(pl[1], kThermal) == 0);

    // 10) Effective path follows pploader: USB first, then HDD root.
    CHECK(strcmp(PpLoaderIni_EffectivePath(true), "Usb0:\\pploader.ini") == 0);
    CHECK(strcmp(PpLoaderIni_EffectivePath(false), "Hdd1:\\pploader.ini") == 0);

    // 11) #64 after reinstalling pploader: the new root ini lists only the thermal
    // plugin and the old ini written by Manager 5.3.0 keeps the bare line.
    const char* fresh = "[Plugins]\r\nPlugin1 = Hdd:\\PeerPressure\\thermal-manager.xex\r\n";
    CHECK(PpLoaderIni_Edit(fresh, kAny, 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, &conf, &bare));
    PpParse(out, pl);
    CHECK(slot == 2 && strcmp(pl[0], kThermal) == 0 && strcmp(pl[1], kAny) == 0);
    CHECK(PpLoaderIni_RemoveAnyLink(broken, scratch, sizeof(scratch), out2, sizeof(out2), &removed));
    PpParse(out2, pl);
    CHECK(removed == 1 && strcmp(pl[1], kThermal) == 0 && !LaunchIni_ContainsNoCase(out2, "AnyLink360"));

    printf("test_pploader_ini: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
