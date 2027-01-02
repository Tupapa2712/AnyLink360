// SPDX-License-Identifier: GPL-3.0-or-later
// W8b: un solo ajuste de idioma. La clave language= de config.ini significa lo
// mismo para el Manager y el plugin; ingles por defecto y si el valor no vale;
// un idioma ya elegido se respeta, tambien viniendo de la 5.3.
//   cl /EHsc /I. tests\host\test_language_setting.cpp + config_store, lang, i18n
#include "src/lang_setting.h"
#include "src/lang.h"
#include "src/config_store.h"
#include "src/config_merge.h"
#include "src/utf8_wide.h"
#include "manager/i18n.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>

void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what, const char* detail = "") {
    ++g_checks;
    if (!ok) { ++g_fails; printf("FAIL: %s  [%.60s]\n", what, detail); }
}

static std::string g_dir;
static std::string Ini() { return g_dir + "\\config.ini"; }

static std::string Get(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

// Lo que hace el plugin al arrancar con este config.ini.
static int PluginLang(const std::string& text) {
    FILE* f = fopen(Ini().c_str(), "wb");
    if (!f) return -2;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
    AnyLinkConfig cfg;
    LoadAnyLinkConfig(g_dir.c_str(), cfg);
    return cfg.language;
}

static int Reload() {
    AnyLinkConfig cfg;
    LoadAnyLinkConfig(g_dir.c_str(), cfg);
    return cfg.language;
}

// Lo que guarda el Manager sin plugin (AnyLinkInstaller_SaveConfigPrefs).
static std::string ManagerSaves(const std::string& old, int lang) {
    static char out[16384];
    char line[12];
    LangSetting_FormatLine(lang, line);
    ck(ConfigMerge_Build(old.c_str(), line, NULL, out, sizeof(out)), "fusionar language=");
    return out;
}

// Lo que guarda el plugin. SaveAnyLinkConfig solo escribe en la consola: aqui se
// repite su mezcla (ConfigMerge con "saved_") con las lineas de idioma que genera.
static std::string PluginSaves(const std::string& old, int lang) {
    static char out[16384];
    char gen[96];
    _snprintf(gen, sizeof(gen), "[AnyLink360]\nlanguage=%u\nlang_defaults_v11=1\n", static_cast<unsigned>(lang));
    ck(ConfigMerge_Build(old.c_str(), gen, NULL, out, sizeof(out)), "guardar desde el plugin");
    return out;
}

static void TestParse() {
    static const char* const kCodes[9] = { "EN", "ES", "PT", "FR", "RU", "PL", "DE", "ZH", "DA" };
    char v[8];
    for (int i = 0; i < 9; ++i) {
        _snprintf(v, sizeof(v), "%d", i);
        ck(LangSetting_Parse(v) == i, "numero", v);
        ck(LangSetting_Parse(kCodes[i]) == i, "codigo de la 5.3 y 6.0", kCodes[i]);
        ck(strcmp(MLangCode(i), kCodes[i]) == 0 && strcmp(Lang_Code(static_cast<u8>(i)), kCodes[i]) == 0,
           "mismo orden en Manager, plugin y config.ini", kCodes[i]);
        char line[12];
        LangSetting_FormatLine(i, line);
        ck(LangSetting_Parse(line + 9) == i && strncmp(line, "language=", 9) == 0 && line[10] == '\n', "ida y vuelta", line);
    }
    ck(LangSetting_Parse("es") == 1 && LangSetting_Parse(" 6 \r\n") == 6 && LangSetting_Parse("2 ; PT") == 2, "espacios, minusculas y comentario");
    static const char* const kBad[] = { "", " ", "9", "255", "-1", "99999999999999999999", "1x", "1.5", "0x1", "ESP", "E",
        "Spanish", "espanol", "??", "\xC3\xB1", "=", "%d", "true" };
    for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); ++i) {
        ck(LangSetting_Parse(kBad[i]) == -1, "valor que no vale", kBad[i]);
        ck(LangSetting_OrDefault(kBad[i]) == LANG_EN, "ingles si no vale", kBad[i]);
        ck(PluginLang(std::string("[AnyLink360]\nlanguage=") + kBad[i] + "\n") == LANG_EN, "plugin: ingles si no vale", kBad[i]);
    }
    ck(LangSetting_Parse(NULL) == -1 && LangSetting_OrDefault(NULL) == LANG_EN, "sin valor");
    char line[12];
    LangSetting_FormatLine(99, line);
    ck(strcmp(line, "language=0\n") == 0, "nunca se escribe un valor que no vale", line);
}

static void TestDefaults() {
    AnyLinkConfig cfg;
    memset(&cfg, 0xEE, sizeof(cfg));
    ResetDefaultConfig(cfg);
    ck(cfg.language == LANG_EN, "valores de fabrica en ingles");
    // Instalacion nueva: no hay archivo; se crea ya con ingles.
    DeleteFileA(Ini().c_str());
    ck(Reload() == LANG_EN, "instalacion nueva");
    ck(PluginLang("") == LANG_EN, "archivo vacio");
    ck(PluginLang("[AnyLink360]\naudio_volume=55\n") == LANG_EN, "falta la clave");
    ck(PluginLang(std::string("\0\xFF\xFE\x01" "basura\0\n\n==\n[", 20)) == LANG_EN, "archivo danado");
    ck(PluginLang("[AnyLink360]\nlangu") == LANG_EN, "archivo cortado");
    // Idiomas de arranque sin elegir nada: los dos lados en ingles.
    ck(MGetLang() == ML_EN && Lang_Get() == LANG_EN, "los dos arrancan en ingles");
    MSetLang(99); Lang_Set(99);
    ck(MGetLang() == ML_EN && Lang_Get() == LANG_EN, "un indice imposible es ingles");
}

static void TestKeep() {
    const std::string v53 = Get("tests\\host\\data\\config_53_real.ini");
    ck(v53.find("language=1") != std::string::npos, "config.ini real de la 5.3");
    ck(PluginLang(v53) == LANG_ES, "5.3 en espanol sigue en espanol");
    ck(PluginLang(PluginSaves(v53, PluginLang(v53))) == LANG_ES, "y tras guardar y volver a arrancar");
    char d[32];
    for (int i = 0; i < 9; ++i) {
        _snprintf(d, sizeof(d), "language=%d", i);
        std::string s = v53;
        s.replace(s.find("language=1"), 10, d);
        ck(PluginLang(s) == i && PluginLang(PluginSaves(s, i)) == i, "5.3: idioma elegido respetado", d);
        // Sin la marca lang_defaults_v11 (mas vieja): tampoco se pisa.
        const size_t m = s.find("lang_defaults_v11=1");
        s.erase(m, 19);
        ck(PluginLang(s) == i && PluginLang(PluginSaves(s, i)) == i, "migracion sin marca", d);
        // El Manager hasta la 6.0 W8 y el instalador escribian el codigo.
        _snprintf(d, sizeof(d), "language=%s\nsetup_done=1", MLangCode(i));
        s = v53;
        s.replace(s.find("language=1"), 10, d);
        const int read = PluginLang(s);
        ck(read == i, "codigo escrito por el Manager anterior", d);
        const std::string saved = PluginSaves(s, read);
        ck(PluginLang(saved) == i, "el plugin no pisa la eleccion al guardar", d);
        _snprintf(d, sizeof(d), "language=%d", i);
        ck(saved.find(d) != std::string::npos, "queda guardado como numero", d);
    }
}

static void TestOneSetting() {
    // Elegir en el Manager sin plugin y arrancar despues el plugin, y al reves.
    const std::string v53 = Get("tests\\host\\data\\config_53_real.ini");
    for (int i = 0; i < 9; ++i) {
        const std::string saved = ManagerSaves(v53, i);
        ck(PluginLang(saved) == i, "elegido en el Manager -> plugin", MLangCode(i));
        ck(saved.find("saved_0_key=") != std::string::npos && saved.find("language=", saved.find("language=") + 1) == std::string::npos,
           "no toca lo demas ni repite la clave", MLangCode(i));
        // En caliente: AnyLink360_SetLanguage llama a Lang_Set y guarda.
        const std::string text = PluginSaves(saved, (i + 3) % 9);
        ck(PluginLang(text) == (i + 3) % 9, "cambio con el plugin en marcha", MLangCode(i));
        ck(LangSetting_Parse(text.c_str() + text.find("language=") + 9) == (i + 3) % 9, "y el Manager lee lo mismo", MLangCode(i));
        Lang_Set(static_cast<u8>(i));
        MSetLang(i);
        ck(Lang_Get() == i && MGetLang() == i, "se aplica al momento", MLangCode(i));
        ck(LT(LT_GP_SOUND) != NULL && MText(MT_LANGUAGE)[0] != '\0', "hay texto", MLangCode(i));
    }
    Lang_Set(LANG_EN);
    MSetLang(ML_EN);
    ck(PluginLang(ManagerSaves("", 4)) == LANG_RU, "sin config.ini previo");
}

static void TestWide() {
    wchar_t w[8];
    Utf8ToWideSafe(w, 8, "Jos\xC3\xA9");
    ck(wcscmp(w, L"Jos\x00E9") == 0, "acento en un aviso");
    Utf8ToWideSafe(w, 8, "\xD0\x96\xE2\x82\xAC\xF0\x9F\x98\x80");
    ck(w[0] == 0x416 && w[1] == 0x20AC && w[2] == L'?' && w[3] == 0, "cirilico, euro y fuera del BMP");
    Utf8ToWideSafe(w, 8, "\xE9" "A\x01\xC3");
    ck(w[0] == L'?' && w[1] == L'A' && w[2] == L'?' && w[3] == L'?' && w[4] == 0, "bytes sueltos y de control");
    Utf8ToWideSafe(w, 4, "ABCDEFG");
    ck(wcscmp(w, L"ABC") == 0, "recorte");
    Utf8ToWideSafe(w, 4, NULL);
    ck(w[0] == 0, "nulo");
}

// SaveAnyLinkConfig genera de verdad esas dos lineas.
static void TestSaveSource() {
    const std::string src = Get("src\\config_store.cpp");
    ck(src.find("CFG_APPEND( \"language=%u\\n\", static_cast<unsigned>(config.language));") != std::string::npos &&
       src.find("lang_defaults_v11=1\\n") != std::string::npos, "lineas que guarda el plugin");
}

int main() {
    char tmp[MAX_PATH], dir[MAX_PATH];
    GetTempPathA(sizeof(tmp), tmp);
    _snprintf(dir, sizeof(dir) - 1, "%sanylink_lang_%lu", tmp, GetCurrentProcessId());
    dir[sizeof(dir) - 1] = '\0';
    CreateDirectoryA(dir, NULL);
    g_dir = dir;
    TestParse();
    TestDefaults();
    TestKeep();
    TestOneSetting();
    TestWide();
    TestSaveSource();
    DeleteFileA(Ini().c_str());
    DeleteFileA((Ini() + ".new").c_str());
    DeleteFileA((Ini() + ".bak").c_str());
    RemoveDirectoryA(dir);
    printf("test_language_setting: %d comprobaciones, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
