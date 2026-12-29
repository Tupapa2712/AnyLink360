// SPDX-License-Identifier: GPL-3.0-or-later
// Desactivar y reactivar plugins (manager/plugin_slots.h): orden de lectura de cada cargador, que
// nada ajeno cambie, ida y vuelta, y que un fallo al escribir no toque el ini.
#include "../../manager/plugin_slots.h"
#include <string>
#include <windows.h>

static int g_checks = 0, g_fails = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_fails; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static PluginEntry E(int slot, bool off, const char* value) {
    PluginEntry e;
    memset(&e, 0, sizeof(e));
    e.slot = slot; e.off = off;
    strcpy(e.value, value);
    return e;
}
static PluginSlotsResult g_r;
static int g_slot;
static std::string Flip(const std::string& in, const PluginEntry& e) {
    static char out[20000];
    out[0] = '\0';
    g_r = PluginSlots_Toggle(in.c_str(), e, out, sizeof(out), &g_slot);
    return out;
}
static std::string Show(const std::string& ini) {      // "1:a 2: 3:c | 2-b"
    PluginEntry e[kPluginEntryMax];
    const int n = PluginSlots_List(ini.c_str(), e);
    std::string s;
    for (int i = 0; i < n; ++i) { char b[8]; sprintf(b, "%d%c", e[i].slot, e[i].off ? '-' : ':'); s += b; s += e[i].value; s += ' '; }
    return s;
}

// Lo mismo que hace pploader 1.2 (ParsePluginIni), escrito aparte: lo que cargaria de verdad.
static std::string Loader(const std::string& ini) {
    std::string v[5], line;
    bool in = false;
    for (size_t i = 0; i <= ini.size(); ++i) {
        if (i < ini.size() && ini[i] != '\r' && ini[i] != '\n') { line += ini[i]; continue; }
        const size_t a = line.find_first_not_of(" \t");
        std::string l = a == std::string::npos ? "" : line.substr(a);
        line = "";
        if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { in = _strnicmp(l.c_str(), "[plugins]", 9) == 0; continue; }
        if (!in || _strnicmp(l.c_str(), "plugin", 6) != 0 || l[6] < '1' || l[6] > '5') continue;
        const size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string x = l.substr(eq + 1);
        const size_t c = x.find(" ;");
        if (c != std::string::npos) x = x.substr(0, c);
        while (!x.empty() && (x[0] == ' ' || x[0] == '\t')) x = x.substr(1);
        while (!x.empty() && (x[x.size() - 1] == ' ' || x[x.size() - 1] == '\t')) x = x.substr(0, x.size() - 1);
        v[l[6] - '1'] = x;
    }
    return v[0] + "|" + v[1] + "|" + v[2] + "|" + v[3] + "|" + v[4];
}

static const char kIni[] =
    "; mi launch.ini\r\n[Paths]\r\nDefault = Hdd:\\Aurora\\Aurora.xex\r\nplugin2 = no es de aqui\r\n\r\n"
    "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\n  Plugin2=Usb:\\p\\otro.xex\r\n; nota\r\nplugin3 =\r\n"
    "plugin5 = Hdd:\\xbdm.xex\r\n\r\n[Settings]\r\nnxemini = false\r\n";

static void TestOrder() {
    int o[kPluginSourceCount];
    // DashLaunch: USB 0, 1 y 2, disco, memorias y por ultimo la flash; pploader: USB y disco.
    static const char* const kWant[11] = { "Usb0:\\launch.ini", "Usb1:\\launch.ini", "Usb2:\\launch.ini", "Hdd:\\launch.ini",
        "IntMu:\\launch.ini", "MmcMu:\\launch.ini", "Mu0:\\launch.ini", "Mu1:\\launch.ini", "Flash:\\launch.ini",
        "Usb:\\pploader.ini", "Hdd:\\pploader.ini" };
    CHECK(kPluginSourceCount == 11 && PluginSources_Order(0x7FFu, false, o) == 11);
    for (int i = 0; i < 11; ++i) CHECK(strcmp(kPluginSources[o[i]].show, kWant[i]) == 0);
    for (int i = 0; i < 11; ++i) CHECK(kPluginSources[i].readOnly == (i == 8));
    CHECK(PluginSources_Winner(o, 3) == 0 && PluginSources_Winner(o, 0) == 0 && PluginSources_Winner(o, 10) == 9);
    CHECK(PluginSources_Order(0x7FFu, true, o) == 11 && o[0] == 9 && o[1] == 10 && o[2] == 0);
    CHECK(PluginSources_Order(1u << 3, false, o) == 1 && o[0] == 3 && PluginSources_Winner(o, 0) == 0);
    CHECK(PluginSources_Order((1u << 3) | (1u << 10), false, o) == 2 && o[0] == 3 && PluginSources_Winner(o, 1) == 1);
    CHECK(PluginSources_Order(0u, true, o) == 0);
}

static void TestToggle() {
    const std::string ini = kIni;
    CHECK(Show(ini) == "1:Hdd:\\AnyLink360.xex 2:Usb:\\p\\otro.xex 3: 4: 5:Hdd:\\xbdm.xex ");
    // Cualquiera, no solo los conocidos. Lo demas queda igual byte a byte.
    std::string off = Flip(ini, E(2, false, "Usb:\\p\\otro.xex"));
    std::string want = ini;
    want.replace(want.find("  Plugin2=Usb:\\p\\otro.xex\r\n"), 27, ";AnyLink-off   Plugin2=Usb:\\p\\otro.xex\r\n  Plugin2=\r\n");
    CHECK(g_r == PSLOT_OK && g_slot == 2 && off == want);
    CHECK(Loader(off) == "Hdd:\\AnyLink360.xex||||Hdd:\\xbdm.xex");
    CHECK(Show(off) == "1:Hdd:\\AnyLink360.xex 2: 3: 4: 5:Hdd:\\xbdm.xex 2-Usb:\\p\\otro.xex ");
    std::string on = Flip(off, E(2, true, "Usb:\\p\\otro.xex"));
    CHECK(g_r == PSLOT_OK && g_slot == 2 && Loader(on) == Loader(ini) && Show(on) == Show(ini) && on.find("AnyLink-off") == std::string::npos);

    // AnyLink tambien, y vuelve.
    off = Flip(ini, E(1, false, "Hdd:\\AnyLink360.xex"));
    CHECK(g_r == PSLOT_OK && Loader(off) == "|Usb:\\p\\otro.xex|||Hdd:\\xbdm.xex");
    on = Flip(off, E(1, true, "Hdd:\\AnyLink360.xex"));
    CHECK(g_r == PSLOT_OK && Loader(on) == Loader(ini));

    // Los tres apagados y encendidos en otro orden.
    std::string all = Flip(Flip(Flip(ini, E(1, false, "Hdd:\\AnyLink360.xex")), E(5, false, "Hdd:\\xbdm.xex")), E(2, false, "Usb:\\p\\otro.xex"));
    CHECK(Loader(all) == "||||");
    all = Flip(Flip(Flip(all, E(2, true, "Usb:\\p\\otro.xex")), E(1, true, "Hdd:\\AnyLink360.xex")), E(5, true, "Hdd:\\xbdm.xex"));
    CHECK(Loader(all) == Loader(ini));

    // El slot se ocupo entre medias: al primero libre, aunque su linea no exista.
    off = Flip(ini, E(2, false, "Usb:\\p\\otro.xex"));
    off.replace(off.find("  Plugin2=\r\n"), 12, "Plugin2=Hdd:\\n.xex\r\nplugin4 = Hdd:\\m.xex\r\n");
    on = Flip(off, E(2, true, "Usb:\\p\\otro.xex"));
    CHECK(g_r == PSLOT_OK && g_slot == 3 && Loader(on) == "Hdd:\\AnyLink360.xex|Hdd:\\n.xex|Usb:\\p\\otro.xex|Hdd:\\m.xex|Hdd:\\xbdm.xex");
    off.replace(off.find("plugin3 =\r\n"), 11, "plugin3 = Hdd:\\k.xex\r\n");
    Flip(off, E(2, true, "Usb:\\p\\otro.xex"));
    CHECK(g_r == PSLOT_FULL);
    std::string bare = "[Plugins]\r\nplugin1 = Hdd:\\b.xex\r\n;AnyLink-off plugin1 = Hdd:\\a.xex\r\n[X]\r\n";
    on = Flip(bare, E(1, true, "Hdd:\\a.xex"));
    CHECK(g_r == PSLOT_OK && g_slot == 2 && on == "[Plugins]\r\nplugin1 = Hdd:\\b.xex\r\nplugin2 = Hdd:\\a.xex\r\n[X]\r\n");

    // No es lo que se enseno: nada.
    Flip(ini, E(2, false, "Hdd:\\otro.xex")); CHECK(g_r == PSLOT_CHANGED);
    Flip(ini, E(3, false, "")); CHECK(g_r == PSLOT_CHANGED);
    Flip(ini, E(2, true, "Usb:\\p\\otro.xex")); CHECK(g_r == PSLOT_CHANGED);
    Flip("\xFF\xFE[", E(1, false, "a")); CHECK(g_r == PSLOT_UNREADABLE);
    char tiny[64];
    CHECK(PluginSlots_Toggle(kIni, E(1, false, "Hdd:\\AnyLink360.xex"), tiny, sizeof(tiny), &g_slot) == PSLOT_UNREADABLE);
}

static void TestShapes() {
    // LF, sin salto final, BOM, clave repetida, comentario detras y mayusculas.
    std::string a = Flip("[PLUGINS]\nPLUGIN1=Hdd:\\a.xex", E(1, false, "Hdd:\\a.xex"));
    CHECK(g_r == PSLOT_OK && a == "[PLUGINS]\n;AnyLink-off PLUGIN1=Hdd:\\a.xex\nPLUGIN1=\n");
    CHECK(Flip(a, E(1, true, "Hdd:\\a.xex")) == "[PLUGINS]\nPLUGIN1= Hdd:\\a.xex\n");
    a = Flip("\xEF\xBB\xBF[Plugins]\r\nplugin1 = Hdd:\\a.xex\r\n", E(1, false, "Hdd:\\a.xex"));
    CHECK(g_r == PSLOT_OK && a.substr(0, 12) == "\xEF\xBB\xBF[Plugins]");
    const char* rep = "[Plugins]\r\nplugin1 = Hdd:\\a.xex\r\nplugin1 = Hdd:\\b.xex\r\n";
    CHECK(Show(rep).substr(0, 13) == "1:Hdd:\\b.xex ");
    a = Flip(rep, E(1, false, "Hdd:\\b.xex"));
    CHECK(g_r == PSLOT_OK && Loader(a) == "||||");
    CHECK(Loader(Flip(a, E(1, true, "Hdd:\\b.xex"))) == "Hdd:\\b.xex||||");
    a = Flip("[Plugins]\r\nplugin1 = Hdd:\\a.xex ; mio\r\n", E(1, false, "Hdd:\\a.xex"));
    CHECK(g_r == PSLOT_OK && Loader(a) == "||||" && a.find("; mio") != std::string::npos);
    a = Flip("[Plugins]\r\nplugin1 = ; libre\r\n;AnyLink-off plugin1 = Hdd:\\a.xex\r\n", E(1, true, "Hdd:\\a.xex"));
    CHECK(g_r == PSLOT_OK && a == "[Plugins]\r\n; libre\r\nplugin1 = Hdd:\\a.xex\r\n");
    // Una marca fuera de [Plugins] o un comentario cualquiera no son plugins.
    CHECK(Show("[X]\r\n;AnyLink-off plugin1 = a.xex\r\n[Plugins]\r\n;plugin2 = b.xex\r\n") == "1: 2: 3: 4: 5: ");
    CHECK(Show("") == "1: 2: 3: 4: 5: ");
    // Reparar volvio a ponerlo: no sale dos veces, y al desactivarlo no se acumulan marcas.
    a = "[Plugins]\r\nplugin2 = Hdd1:\\AnyLink360.xex\r\n;AnyLink-off plugin1 = Hdd:\\AnyLink360.xex\r\n";
    CHECK(Show(a) == "1: 2:Hdd1:\\AnyLink360.xex 3: 4: 5: ");
    a = Flip(a, E(2, false, "Hdd1:\\AnyLink360.xex"));
    CHECK(g_r == PSLOT_OK && a.find(kPluginOffTag) == a.rfind(kPluginOffTag));
    // Lo que ya hay en el Manager no toma una desactivada por instalada, y la respeta.
    LaunchIniSlots s;
    LaunchIni_ParseSlots(a.c_str(), s);
    for (int i = 0; i < 5; ++i) CHECK(s.slots[i].isEmpty);
    char out[1024], scratch[1024];
    int slot = 0;
    CHECK(LaunchIni_Edit(a.c_str(), "Hdd:\\AnyLink360.xex", 0, false, out, sizeof(out), &slot, NULL) && slot == 1 && strstr(out, kPluginOffTag));
    CHECK(PpLoaderIni_Edit(a.c_str(), "Hdd:\\AnyLink360.xex", 0, false, NULL, scratch, sizeof(scratch), out, sizeof(out), &slot, NULL, NULL) && strstr(out, kPluginOffTag));
    // Mas desactivadas de las que caben en la lista.
    a = "[Plugins]\r\n";
    for (int i = 0; i < 12; ++i) { char b[60]; sprintf(b, ";AnyLink-off plugin%d = Hdd:\\p%d.xex\r\n", i % 5 + 1, i); a += b; }
    PluginEntry e[kPluginEntryMax];
    CHECK(PluginSlots_List(a.c_str(), e) == kPluginEntryMax);
}

class FaultFs : public FileTxnFs {
public:
    int failWrite, failCopy, failRename;
    FaultFs() : failWrite(0), failCopy(0), failRename(0) {}
    virtual bool Write(const char* p, const void* d, size_t n) { return failWrite > 0 && --failWrite == 0 ? false : FileTxnFs::Write(p, d, n); }
    virtual bool Copy(const char* a, const char* b) { return failCopy > 0 && --failCopy == 0 ? false : FileTxnFs::Copy(a, b); }
    virtual bool Rename(const char* a, const char* b) { return failRename > 0 && --failRename == 0 ? false : FileTxnFs::Rename(a, b); }
};
static void Put(const std::string& p, const std::string& s) { FILE* f = fopen(p.c_str(), "wb"); if (f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static std::string Get(const std::string& p) {
    std::string s;
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return "<no>";
    for (int c; (c = fgetc(f)) != EOF;) s += static_cast<char>(c);
    fclose(f);
    return s;
}

static void TestFile(const std::string& dir) {
    const std::string ini = dir + "\\launch.ini", bak = ini + ".anylink.bak";
    remove(bak.c_str());
    Put(ini, kIni);
    FaultFs fs;
    CHECK(PluginSlots_Apply(fs, ini.c_str(), E(2, false, "Usb:\\p\\otro.xex"), &g_slot) == PSLOT_OK);
    const std::string one = Get(ini);
    CHECK(Loader(one) == "Hdd:\\AnyLink360.xex||||Hdd:\\xbdm.xex" && Get(bak) == kIni && Get(ini + ".bak") == kIni);
    // La segunda no pisa la copia de antes de empezar.
    CHECK(PluginSlots_Apply(fs, ini.c_str(), E(1, false, "Hdd:\\AnyLink360.xex"), &g_slot) == PSLOT_OK);
    CHECK(Get(bak) == kIni && Get(ini + ".bak") == one);
    const std::string two = Get(ini);
    CHECK(PluginSlots_Apply(fs, ini.c_str(), E(1, false, "Hdd:\\AnyLink360.xex"), &g_slot) == PSLOT_CHANGED && Get(ini) == two);
    // Fallos de disco en cada paso: el ini se queda como estaba.
    for (int kind = 0; kind < 3; ++kind) {
        int failed = 0;
        for (int n = 1; n <= 4; ++n) {
            Put(ini, kIni);
            FaultFs bad;
            (kind == 0 ? bad.failWrite : kind == 1 ? bad.failCopy : bad.failRename) = n;
            const PluginSlotsResult r = PluginSlots_Apply(bad, ini.c_str(), E(5, false, "Hdd:\\xbdm.xex"), &g_slot);
            CHECK(r == PSLOT_OK || (r == PSLOT_WRITE && Get(ini) == kIni));
            if (r == PSLOT_WRITE) ++failed;
        }
        CHECK(failed > 0);
    }
    // Un corte entre los dos renombrados se arregla al leer.
    Put(ini + ".old", kIni);
    remove(ini.c_str());
    char text[kPpLoaderIniMax];
    CHECK(PluginSlots_Read(fs, ini.c_str(), text) == PSLOT_OK && Get(ini) == kIni);
    // Lo que pploader no cargaria por tamano no se escribe.
    std::string big = kIni;
    while (big.size() < 16370u) big += ";";
    Put(ini, big);
    CHECK(PluginSlots_Apply(fs, ini.c_str(), E(5, false, "Hdd:\\xbdm.xex"), &g_slot) == PSLOT_UNREADABLE && Get(ini) == big);
    remove(ini.c_str());
    CHECK(PluginSlots_Apply(fs, ini.c_str(), E(5, false, "Hdd:\\xbdm.xex"), &g_slot) == PSLOT_UNREADABLE && Get(ini) == "<no>");
}

int main(int argc, char** argv) {
    TestOrder();
    TestToggle();
    TestShapes();
    TestFile(argc > 1 ? argv[1] : ".");
    printf("test_plugin_slots: %d checks, %d fails\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
