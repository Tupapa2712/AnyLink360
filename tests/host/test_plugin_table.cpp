// SPDX-License-Identifier: GPL-3.0-or-later
// Tabla unica de plugins: la del plugin y el Manager, la del instalador de PC y la del
// script son la misma, y no falta ningun patron de la 5.3. Edicion de launch.ini y
// pploader.ini sin perder nada.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "launch_ini_editor.h"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("  FALLO %s\n", what.c_str()); }
}

static std::string Read(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) != 0) s.append(b, n);
    fclose(f);
    return s;
}

// Filas del archivo, sin espacios y con llaves en vez de Row(...).
static std::vector<std::string> Rows(const std::string& src, const char* from, const char* to, const char* prefix) {
    std::vector<std::string> out;
    size_t at = src.find(from);
    const size_t end = src.find(to, at == std::string::npos ? 0 : at);
    if (at == std::string::npos || end == std::string::npos) return out;
    while (at < end) {
        const size_t nl = src.find('\n', at);
        const std::string raw = src.substr(at, nl - at);
        std::string line;
        bool quoted = false;
        for (size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == '"') quoted = !quoted;
            if (quoted || (raw[i] != ' ' && raw[i] != '\r' && raw[i] != '\t')) line += raw[i];
        }
        if (!line.empty() && line[line.size() - 1] == ',') line.erase(line.size() - 1);
        const size_t skip = strlen(prefix);
        if (line.compare(0, skip, prefix) == 0) out.push_back(line.substr(skip, line.size() - skip - 1));
        at = nl + 1;
    }
    return out;
}

static void TestTables() {
    const std::string h = Read("src\\plugin_table.h");
    const std::string cs = Read("installer\\src\\AnyLink360Installer.cs");
    const std::string ps = Read("installer\\AnyLink360_Installer.ps1");
    const std::vector<std::string> a = Rows(h, "kPluginRows[] = {", "\n};", "{\"");
    const std::vector<std::string> b = Rows(cs, "// PLUGIN_TABLE inicio", "// PLUGIN_TABLE fin", "Row(\"");
    ck(a.size() == kPluginRowCount && a.size() >= 32u, "se leen todas las filas de C++");
    ck(b.size() == a.size(), "mismo numero de filas en C#");
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) ck(a[i] == b[i], "fila distinta: " + a[i] + " / " + b[i]);
    size_t remove = 0;
    for (size_t i = 0; i < kPluginRowCount; ++i) {
        const PluginRow& r = kPluginRows[i];
        for (const char* p = r.pattern; *p; ++p) ck(PluginTable_Lower(*p) == *p, "patron en minusculas");
        ck(PluginTable_Lookup(r.pattern) == &r, std::string("fila inalcanzable: ") + r.pattern);
        const std::string row = std::string("\"") + r.pattern + (r.match == PM_FILE ? ";file;" : ";sub;") + r.label + "\"";
        if (r.action == PA_REMOVE) { ++remove; ck(ps.find(row) != std::string::npos, "falta en el script: " + row); }
        else ck(ps.find(row) == std::string::npos, "el script no puede quitar " + row);
    }
    const std::string block = ps.substr(ps.find("# PLUGIN_TABLE inicio"), ps.find("# PLUGIN_TABLE fin") - ps.find("# PLUGIN_TABLE inicio"));
    size_t lines = 0;
    for (size_t at = block.find("    \""); at != std::string::npos; at = block.find("    \"", at + 1)) ++lines;
    ck(lines == remove, "el script no tiene filas de mas");
    ck(ps == Read("AnyLink360_Installer.ps1"), "las dos copias del script son iguales");
}

static void TestOldPatterns() {
    // Todo lo que reconocian la 5.3 en compat.cpp, launch_ini_editor.h y el instalador.
    static const char* const kOld[] = {
        "Hdd:\\UsbdSecPatch.xex", "Hdd:\\hiddriver360.xex", "Hdd:\\bt360.xex", "Hdd:\\Blue360.xex",
        "Hdd:\\bt_plugin.xex", "Hdd:\\XInputCapsPatch.xex", "Hdd:\\NetUsb360.xex", "Hdd:\\UsbNet360.xex",
        "Hdd:\\CUsbEnet.xex", "Hdd:\\UsbEnet.xex", "Hdd:\\AmpJack.xex", "Hdd:\\usb_audio.xex",
        "Hdd:\\UsbAudio.xex", "Hdd:\\xbaudio.xex", "Hdd:\\xbox360bt.xex", "Hdd:\\xw.xex", "Hdd:/xa.xex",
        "xw.xex", "XA.XEX", "Hdd:\\hid_filter.xex", "Hdd:\\hidfilter.xex", "Hdd:\\usbhid.xex", "Hdd:\\xboxhid.xex",
        "\"Hdd:\\xw.xex\"", "Hdd:\\xw.xex ; nota"
    };
    for (size_t i = 0; i < sizeof(kOld) / sizeof(kOld[0]); ++i) {
        ck(LaunchIni_IsConflictingPlugin(kOld[i]), std::string("patron de la 5.3 perdido: ") + kOld[i]);
        ck(LaunchIni_ConflictLabel(kOld[i])[0] != '\0', "con etiqueta");
    }
    static const struct { const char* path; int action; } kNew[] = {
        { "Hdd:\\GodStixTools.xex", PA_WARN }, { "Hdd:\\GsNetIso.xex", PA_COEXIST },
        { "Hdd:\\InputBridge.xex", PA_WARN }, { "Hdd:\\WirelessInput360.xex", PA_WARN },
        { "Hdd:\\guia360.xex", PA_YIELD }, { "Hdd:\\NexusPlugin.xex", PA_YIELD },
        { "Hdd:\\NexusLink.xex", PA_COEXIST }, { "Hdd:\\X360Remap.xex", PA_REMOVE }
    };
    for (size_t i = 0; i < sizeof(kNew) / sizeof(kNew[0]); ++i) {
        const PluginRow* r = PluginTable_Lookup(kNew[i].path);
        ck(r != NULL && r->action == kNew[i].action, std::string("nuevo: ") + kNew[i].path);
    }
    static const char* const kNone[] = {
        "", "Hdd:\\AnyLink360.xex", "Hdd:\\bt360\\AnyLink360.xex", "Hdd:\\xbdm.xex", "Hdd:\\Proto.xex",
        "Hdd:\\Omni360.xex", "Hdd:\\thermal-manager.xex", "Hdd:\\Nova.xex", "Hdd:\\foxxw.xex", "Hdd:\\xw.xexy",
        "Hdd:\\Aurora\\Aurora.xex", "Hdd:\\XBLStealth.xex"
    };
    for (size_t i = 0; i < sizeof(kNone) / sizeof(kNone[0]); ++i) {
        ck(PluginTable_Lookup(kNone[i]) == NULL, std::string("no debe reconocerse: ") + kNone[i]);
    }
}

static std::string Clear(const std::string& in, unsigned mask, int* n = NULL) {
    static char out[20000];
    int c = 0;
    if (!LaunchIni_ClearSlots(in.c_str(), mask, out, sizeof(out), &c)) return "<false>";
    if (n) *n = c;
    return out;
}
static std::string Edit(const std::string& in, int slot = 0) {
    static char out[20000];
    if (!LaunchIni_Edit(in.c_str(), "Hdd:\\AnyLink360.xex", slot, false, out, sizeof(out), NULL, NULL)) return "<false>";
    return out;
}
static std::string PpEdit(const std::string& in, const char* value = "Hdd:\\PeerPressure\\AnyLink360.xex") {
    static char out[20000], tmp[20000];
    if (!PpLoaderIni_Edit(in.c_str(), value, 0, false, NULL, tmp, sizeof(tmp), out, sizeof(out), NULL, NULL, NULL)) return "<false>";
    return out;
}

static void TestLaunchIni() {
    const std::string bom = "\xEF\xBB\xBF";
    const std::string ini =
        "; ajustes de se\xF1or\n[Paths]\nDefault = Hdd:\\Aurora\\Aurora.xex\n"
        "[Plugins]\n; bt360 va aqui\nplugin1 = Hdd:\\bt360.xex\nplugin2 = Hdd:\\UsbdSecPatch.xex ; a mano\n"
        "plugin3 = Hdd:\\xbdm.xex\n\n[Settings]\nplugin1 = no es un slot\nliveblock = true\n";
    int n = -1;
    ck(Clear(ini, 0u, &n) == ini && n == 0, "sin elegir nada queda igual");
    ck(Clear(ini, 1u, &n).find("plugin1 = \nplugin2 = Hdd:\\UsbdSecPatch.xex ; a mano\n") != std::string::npos && n == 1,
       "solo el elegido");
    std::string both = Clear(ini, 3u, &n);
    ck(n == 2 && both.find("; a mano\nplugin2 = \n") != std::string::npos, "el comentario de la linea se conserva");
    ck(both.find("plugin1 = no es un slot") != std::string::npos && both.find("se\xF1or") != std::string::npos &&
       both.find("; bt360 va aqui") != std::string::npos && both.find('\r') == std::string::npos,
       "comentarios, otras secciones, bytes y finales de linea");
    ck(Clear(bom + ini, 1u, &n).compare(0, 3, bom) == 0 && n == 1, "con marca BOM");
    ck(Clear("[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\n", 1u, &n) == "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\n" && n == 0,
       "el propio no se vacia");
    ck(Clear("[Plugins]\nplugin1 = x.xex", 1u) == "[Plugins]\nplugin1 = \n", "ultima linea sin salto");
    ck(Clear("\xFF\xFE[", 1u) == "<false>" && Edit("\xFF\xFE[") == "<false>" && PpEdit("\xFE\xFF[") == "<false>",
       "UTF-16 no se toca");

    // Instalar: LF sigue siendo LF, y lo que no es AnyLink sale byte a byte.
    const std::string ed = Edit(ini);
    ck(ed.find('\r') == std::string::npos && ed.find("plugin4 = Hdd:\\AnyLink360.xex\n") != std::string::npos, "LF se conserva");
    ck(ed.compare(0, ini.find("\n[Settings]"), ini, 0, ini.find("\n[Settings]")) == 0, "orden y contenido");
    const std::string eb = Edit(bom + "[Plugins]\r\nplugin1 = Hdd:\\xbdm.xex\r\n");
    ck(eb.compare(0, 12, bom + "[Plugins]") == 0 && eb.find("[Plugins]", 12) == std::string::npos &&
       eb.find("plugin1 = Hdd:\\xbdm.xex\r\nplugin2 = Hdd:\\AnyLink360.xex\r\n") != std::string::npos,
       "BOM delante de [Plugins]: no se duplica la seccion");
    ck(Edit(ed) == ed, "repetir no cambia nada");
    // Una ruta larga no se corta.
    const std::string lon = "Hdd:\\" + std::string(230, 'a') + ".xex";
    ck(Edit("[Plugins]\nplugin1 = " + lon + "\n").find("plugin1 = " + lon + "\n") != std::string::npos, "ruta de 239");
}

static void TestPploader() {
    const std::string bom = "\xEF\xBB\xBF";
    const std::string lon = "Hdd:\\" + std::string(240, 'a') + ".xex";
    std::string r = PpEdit(bom + "[Plugins]\n; nota\nPlugin1 = " + lon + "\n");
    ck(r.compare(0, 9, "[Plugins]") == 0, "la marca BOM se quita: pploader no la salta");
    ck(r.find("Plugin1 = " + lon + "\n") != std::string::npos && r.find("; nota\n") != std::string::npos &&
       r.find("Plugin2 = Hdd:\\PeerPressure\\AnyLink360.xex\n") != std::string::npos && r.find('\r') == std::string::npos,
       "ruta larga, comentario y LF");
    ck(PpEdit(r) == r, "repetir no cambia nada");
    // 16384 bytes es el maximo que lee pploader.
    std::string big = "[Plugins]\r\n";
    while (big.size() < 16250) big += ";" + std::string(50, 'x') + "\r\n";
    ck(PpEdit(big) != "<false>" && PpEdit(big).size() <= kPpLoaderIniMax, "cabe");
    big += ";" + std::string(100, 'y') + "\r\n";
    ck(PpEdit(big) == "<false>", "no se escribe un ini que pploader no leeria");
    char v[64];
    strcpy(v, "Hdd1:\\PeerPressure\\AnyLink360.xex"); PpLoaderIni_FixDrive(v);
    ck(strcmp(v, "Hdd:\\PeerPressure\\AnyLink360.xex") == 0, "Hdd1: pasa a Hdd:");
    strcpy(v, "Hdd:\\hdd1:\\x"); PpLoaderIni_FixDrive(v); ck(strcmp(v, "Hdd:\\hdd1:\\x") == 0, "Hdd: no cambia");
    strcpy(v, "Usb0:\\a.xex"); PpLoaderIni_FixDrive(v); ck(strcmp(v, "Usb0:\\a.xex") == 0, "Usb0: vale");
    strcpy(v, ""); PpLoaderIni_FixDrive(v); ck(v[0] == '\0', "vacio");
}

// Al azar: vaciar slots nunca toca otra linea y nunca aumenta los slots ocupados.
static void TestRandom() {
    static const char* const kLines[] = {
        "[Plugins]", "[Paths]", "[Settings]", "; plugin1 = Hdd:\\bt360.xex", "", "Default = Hdd:\\A.xex",
        "plugin1 = Hdd:\\bt360.xex", "Plugin2=xw.xex", " plugin3 =  Hdd:\\xbdm.xex ", "PLUGIN4 = ", "plugin5 = Hdd:\\AnyLink360.xex",
        "basura sin igual", "plugin9 = x.xex", "plugin2 = Hdd:\\GodStixTools.xex ; dejar"
    };
    srand(11);
    for (int it = 0; it < 20000; ++it) {
        std::string in = (rand() % 8 == 0) ? "\xEF\xBB\xBF" : "";
        const char* eol = (rand() & 1) ? "\r\n" : "\n";
        const int n = rand() % 14;
        for (int i = 0; i < n; ++i) {
            in += kLines[rand() % 14];
            if (i + 1 < n || (rand() & 1)) in += eol;
        }
        const unsigned mask = rand() % 32;
        const std::string out = Clear(in, mask);
        LaunchIniSlots a, b;
        LaunchIni_ParseSlots(in.c_str(), a);
        LaunchIni_ParseSlots(out.c_str(), b);
        bool ok = out != "<false>";
        for (int s = 0; s < 5; ++s) {
            const bool gone = ((mask >> s) & 1u) != 0u && !a.slots[s].isAnyLink;
            // Con claves repetidas gana la ultima; si era la propia, las otras se vacian.
            if (gone) ok = ok && b.slots[s].isEmpty;
            else ok = ok && strcmp(a.slots[s].value, b.slots[s].value) == 0;
        }
        ok = ok && Clear(out, mask) == out && (mask != 0u || out == in);
        if (!ok) { ck(false, "al azar: [" + in + "] -> [" + out + "]"); return; }
    }
    ck(true, "20000 archivos al azar");
}

int main() {
    TestTables();
    TestOldPatterns();
    TestLaunchIni();
    TestPploader();
    TestRandom();
    printf("test_plugin_table: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
