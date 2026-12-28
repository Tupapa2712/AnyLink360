// SPDX-License-Identifier: GPL-3.0-or-later
// X1: update_manifest.json y que archivos tocan a cada variante.
#include "src/common/update_manifest.h"
#include "src/common/hack_detect.h"
#include <stdio.h>
#include <string>

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static std::string File(const char* name, const char* variant, const char* role, char h) {
    return std::string("{\"file\":\"") + name + "\",\"variant\":\"" + variant + "\",\"role\":\"" + role +
           "\",\"size\":1234,\"sha256\":\"" + std::string(64, h) + "\"}";
}
static std::string Doc(const std::string& files) {
    return "\xEF\xBB\xBF{\r\n  \"schema\": 1,\r\n  \"version\": \"6.0.0\", \"build\": \"20261226-0737+545811ff\",\r\n"
           "  \"channel\": \"stable\", \"min_version\": \"4.1.0\", \"notas\": {\"a\": [1, -2.5e3, true, null, \"x\\\"\\u00f1\"]},\r\n"
           "  \"files\": [\r\n" + files + "\r\n]}\r\n";
}
static UpdManifest m;
static UpdParse Parse(const std::string& s) { return UpdManifest_Parse(s.data(), s.size(), m); }

int main() {
    const std::string rgh = File("AnyLink360_RGH.xex", "rgh", "plugin", 'A');
    const std::string rest = "," + File("AnyLink360_XeUnshackle.xex", "xe", "plugin", 'b') +
        "," + File("AnyLink360_Manager.xex", "all", "manager", 'd') +
        "," + File("AnyLink360_firmware.pack", "all", "firmware", 'e') +
        "," + File("AnyLink360_assets.pack", "all", "assets", 'f') +
        "," + File("AnyLink360_licenses.pack", "all", "licenses", '1');
    const std::string pp = "," + File("AnyLink360_PeerPressure.xex", "pp", "plugin", 'c');
    const std::string extra = "," + File("AnyLink360_Installer.exe", "all", "installer", '2');
    int set[UR_COUNT], miss = 0;

    CHECK(Parse(Doc(rgh + rest + pp + extra)) == UPM_OK);
    CHECK(strcmp(m.version, "6.0.0") == 0 && strcmp(m.minVersion, "4.1.0") == 0 && strcmp(m.channel, "stable") == 0);
    CHECK(m.count == 7);                         // el papel desconocido no estorba
    static const char* const kNames[3] = { "AnyLink360_RGH.xex", "AnyLink360_XeUnshackle.xex", "AnyLink360_PeerPressure.xex" };
    for (int k = HACK_RGH; k <= HACK_PEERPRESSURE; ++k) {
        CHECK(UpdManifest_SelectSet(m, Hack_VariantKey(k), set, &miss));
        CHECK(strcmp(m.file[set[UR_PLUGIN]].name, kNames[k]) == 0);
        CHECK(strcmp(m.file[set[UR_MANAGER]].name, "AnyLink360_Manager.xex") == 0);
        CHECK(m.file[set[UR_FIRMWARE]].size == 1234ul && m.file[set[UR_PLUGIN]].sha[0] >= 'a');
    }
    CHECK(!UpdManifest_SelectSet(m, "", set, &miss) && !UpdManifest_SelectSet(m, "otra", set, &miss));

    // Sin esa variante, o sin una parte del conjunto: no se instala nada a medias.
    CHECK(Parse(Doc(rgh + rest)) == UPM_OK);
    CHECK(!UpdManifest_SelectSet(m, "pp", set, &miss) && miss == UR_PLUGIN);
    CHECK(UpdManifest_SelectSet(m, "rgh", set, &miss));
    CHECK(Parse(Doc(rgh + "," + File("AnyLink360_Manager.xex", "all", "manager", 'd'))) == UPM_OK);
    CHECK(!UpdManifest_SelectSet(m, "rgh", set, &miss) && miss == UR_FIRMWARE);
    // Plugin para "todas" o repetido: no vale.
    CHECK(Parse(Doc(File("a.xex", "all", "plugin", 'a') + rest)) == UPM_OK && !UpdManifest_SelectSet(m, "rgh", set, &miss));
    CHECK(Parse(Doc(rgh + "," + rgh + rest)) == UPM_OK && !UpdManifest_SelectSet(m, "rgh", set, &miss));

    // Cortado por cualquier sitio: nunca es valido.
    const std::string whole = Doc(rgh + rest + pp);
    for (size_t n = 0; n + 3 < whole.size(); ++n) CHECK(Parse(whole.substr(0, n)) != UPM_OK);
    CHECK(Parse(whole + "x") == UPM_SYNTAX && Parse("<html>404</html>") == UPM_SYNTAX);
    CHECK(Parse("{\"schema\":2,\"version\":\"7.0.0\"}") == UPM_SCHEMA);
    CHECK(Parse(Doc(File("..\\\\x.xex", "rgh", "plugin", 'a') + rest)) == UPM_FIELD);
    CHECK(Parse(Doc(File("a/b.xex", "rgh", "plugin", 'a') + rest)) == UPM_FIELD);
    CHECK(Parse(Doc(File("a.xex", "rgh", "plugin", 'z') + rest)) == UPM_FIELD);
    CHECK(Parse(Doc(File(std::string(200, 'a').c_str(), "rgh", "plugin", 'a') + rest)) == UPM_FIELD);
    CHECK(Parse(std::string(20000, ' ')) == UPM_SYNTAX);
    CHECK(Parse("{\"x\":" + std::string(5000, '[')) == UPM_SYNTAX);

    printf("test_variant_select: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
