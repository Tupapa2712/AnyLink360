// SPDX-License-Identifier: GPL-3.0-or-later
// Pantalla "Plugins de la consola": siempre pregunta y empieza en No, avisa si es AnyLink, la
// flash no se toca y todo cabe en los 7 idiomas a 1280x720 y 640x480. Con un argumento guarda
// ahi las capturas.
#include "wizard_shot.h"
#include "plugin_screen.h"

class FakePlugins : public PluginHost {
public:
    unsigned found;
    bool pp, readable, rerun;
    std::string text[kPluginSourceCount];
    PluginSlotsResult force;
    int changes, reboots;
    FakePlugins() : found(0u), pp(false), readable(true), rerun(false), force(PSLOT_OK), changes(0), reboots(0) {}
    virtual void Load(PluginView& v, int at) {
        memset(&v, 0, sizeof(v));
        v.files = PluginSources_Order(found, pp, v.order);
        v.rerun = rerun;
        if (v.files == 0) return;
        v.at = at < v.files ? at : 0;
        v.readable = readable;
        if (readable) v.count = PluginSlots_List(text[v.order[v.at]].c_str(), v.entry);
        for (int i = 0; i < v.count; ++i) {
            v.self[i] = LaunchIni_IsAnyLinkPlugin(v.entry[i].value);
            v.row[i] = v.self[i] ? NULL : PluginTable_Lookup(v.entry[i].value);
            v.badge[i] = static_cast<unsigned char>(v.self[i] ? PLB_LOADED : i == 2 ? PLB_MISSING : PLB_NONE);
        }
    }
    virtual PluginSlotsResult Change(const PluginSource& ini, const PluginEntry& what, int* slot) {
        ++changes;
        if (force != PSLOT_OK) return force;
        static char out[4096];
        int at = 0;                             // cada .cpp tiene su copia de la tabla: por contenido
        while (strcmp(kPluginSources[at].show, ini.show) != 0) ++at;
        std::string& t = text[at];
        const PluginSlotsResult r = PluginSlots_Toggle(t.c_str(), what, out, sizeof(out), slot);
        if (r == PSLOT_OK) t = out;
        return r;
    }
    virtual void Reboot() { ++reboots; }
};

static PluginScreen g_s;
static FakePlugins g_h;
static ManagerText Foot(char b) { return g_s.Prompt(b); }
struct Paint { void operator()(float x, float y, float w, float h) const { g_s.Draw(g_r, kSkin, x, y, w, h); } };
static bool Press(char b) {
    PadKeys k = { b == 'u', b == 'd', b == 'l', b == 'r', b == 'a', b == 'b', b == 'x', false };
    return g_s.Update(g_h, k);
}
static void Keys(const char* s) { while (*s) Press(*s++); }

static const char kDash[] = "[Plugins]\r\nplugin1 = Hdd:\\AnyLink360.xex\r\nplugin2 = Hdd:\\Plugins\\GodStixTools.xex\r\n"
    "plugin3 = Usb:\\xbdm.xex\r\nplugin4 =\r\nplugin5 = Hdd:\\UsbdSecPatch.xex\r\n";
static void Reset() {
    g_h = FakePlugins();
    g_s = PluginScreen();
    g_h.found = 1u | (1u << 3);
    g_h.text[0] = kDash;
    g_h.text[3] = "[Plugins]\r\nplugin1 = Hdd:\\otro.xex\r\n";
}

int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    g_shotAll = true;
    Reset();
    g_s.Open(g_h);
    CHECK(Foot('A') == MT_PROMPT_SELECT && Foot('B') == MT_PROMPT_BACK && Foot('X') == MT_COUNT);
    Keys("aa"); CHECK(g_h.changes == 0);                    // empieza en No
    Press('a'); CHECK(Press('b') && g_h.changes == 0);      // B vuelve a la lista, no sale
    Keys("ddda"); CHECK(Foot('A') == MT_COUNT);             // slot libre: nada que hacer
    Keys("da"); CHECK(Foot('A') == MT_PROMPT_SELECT);
    Keys("da");                                             // plugin5, si
    CHECK(g_h.changes == 1 && g_h.text[0].find(";AnyLink-off plugin5 = Hdd:\\UsbdSecPatch.xex") != std::string::npos);
    CHECK(Foot('X') == MT_INST_REBOOT);
    Press('x'); CHECK(g_h.reboots == 1);
    // AnyLink fuera y de vuelta, sin salir de aqui; al volver a entrar sigue pendiente el reinicio.
    g_s.Open(g_h); CHECK(Foot('X') == MT_INST_REBOOT);
    Keys("ada"); CHECK(g_h.changes == 2 && g_h.text[0].find("\r\nplugin1 = Hdd:\\AnyLink360.xex") == std::string::npos);
    g_s.Open(g_h); Keys("uuada");                           // la penultima: la primera desactivada
    CHECK(g_h.changes == 3 && g_h.text[0].find("\r\nplugin1 = Hdd:\\AnyLink360.xex") != std::string::npos);
    // El otro archivo se puede ver y cambiar.
    g_s.Open(g_h); Keys("rada");
    CHECK(g_h.text[3].find(";AnyLink-off plugin1 = Hdd:\\otro.xex") != std::string::npos);
    CHECK(!Press('b'));
    // La flash, un ini ilegible o ninguno: no se ofrece nada.
    Reset(); g_h.found = 1u << 8; g_h.text[8] = kDash; g_s.Open(g_h); Keys("ada"); CHECK(g_h.changes == 0 && Foot('A') == MT_COUNT);
    Reset(); g_h.readable = false; g_s.Open(g_h); Keys("dada"); CHECK(g_h.changes == 0 && Foot('A') == MT_COUNT);
    Reset(); g_h.found = 0u; g_s.Open(g_h); Keys("dlrada"); CHECK(g_h.changes == 0 && !Press('b'));
    // Si no se pudo guardar no se pide reiniciar.
    Reset(); g_h.force = PSLOT_WRITE; g_s.Open(g_h); Keys("ada"); CHECK(g_h.changes == 1 && Foot('X') == MT_COUNT);
    // El USB se saco con la pregunta abierta: queda el otro archivo, sin indices rotos.
    Reset(); g_s.Open(g_h); Keys("dddd"); Press('a'); g_h.found = 1u << 3; g_h.force = PSLOT_UNREADABLE; Keys("da");
    CHECK(g_h.changes == 1 && Foot('A') == MT_COUNT && Press('u'));

    struct Case { const char* name; unsigned found; bool pp, readable, rerun; PluginSlotsResult force; const char* keys; };
    static const Case kCases[] = {
        { "plugins_lista", 1u, false, true, false, PSLOT_OK, "d" }, { "plugins_dos", 9u, false, true, false, PSLOT_OK, "" },
        { "plugins_no_usado", 9u, false, true, false, PSLOT_OK, "r" }, { "plugins_pregunta", 1u, false, true, false, PSLOT_OK, "da" },
        { "plugins_anylink", 1u, false, true, false, PSLOT_OK, "a" }, { "plugins_hecho", 1u, false, true, true, PSLOT_OK, "adadada" },
        { "plugins_activar", 1u, false, true, false, PSLOT_OK, "adaua" }, { "plugins_flash", 1u << 8, false, true, false, PSLOT_OK, "" },
        { "plugins_ilegible", 1u << 9, true, false, false, PSLOT_OK, "" }, { "plugins_ninguno", 0u, false, true, false, PSLOT_OK, "" },
        { "plugins_e_cambio", 1u, false, true, false, PSLOT_CHANGED, "ada" }, { "plugins_e_lleno", 1u, false, true, false, PSLOT_FULL, "ada" },
        { "plugins_e_leer", 1u, false, true, false, PSLOT_UNREADABLE, "ada" }, { "plugins_e_guardar", 1u, false, true, false, PSLOT_WRITE, "ada" } };
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            for (size_t i = 0; i < sizeof(kCases) / sizeof(kCases[0]); ++i) {
                const Case& c = kCases[i];
                Reset();
                g_h.found = c.found; g_h.pp = c.pp; g_h.readable = c.readable; g_h.rerun = c.rerun; g_h.force = c.force;
                g_h.text[8] = g_h.text[9] = kDash;
                g_s.Open(g_h); Keys(c.keys);
                Frame(c.name, MT_PL_TITLE, Paint(), Foot);
            }
        }
    }
    g_r.Shutdown();
    return Finish("test_plugin_screen");
}
