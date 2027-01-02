// SPDX-License-Identifier: GPL-3.0-or-later
// Todo texto visible existe en los 8 idiomas (6.0 fase 1 y W8b).
//   cl /EHsc /I. tests\host\test_manager_i18n_complete.cpp manager\i18n.cpp manager\ui_msg.cpp + lang.cpp
// Se ejecuta desde la raiz: ademas de las tablas lee el codigo del Manager y del
// plugin y falla si aparece un texto visible suelto, escrito en un solo idioma.
#include "../../manager/i18n.h"
#include "../../manager/ui_msg.h"
#include "../../manager/manager_font.h"
#include "../../src/lang.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what, const char* detail = "") {
    ++g_checks;
    if (!ok && ++g_fails <= 60) printf("FAIL: %s  %s\n", what, detail);
}

static std::string ReadAll(const std::string& path) {
    std::string s;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return s;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}

// --- tablas -----------------------------------------------------------------

// Marcadores de formato en orden ("%4u" y "%u" son distintos; "%%" no cuenta).
template <class C> static std::string Specs(const C* s) {
    std::string out;
    while (*s) {
        if (*s++ != '%') continue;
        if (*s == '%') { ++s; continue; }
        out += '%';
        while (*s && strchr("-+ #0123456789.*lhI", static_cast<char>(*s))) out += static_cast<char>(*s++);
        if (*s) out += static_cast<char>(*s++);
    }
    return out;
}

static bool NextCp(const char*& p, unsigned& cp) {
    const unsigned char c = static_cast<unsigned char>(*p);
    if (c < 0x80u) { cp = c; ++p; return true; }
    const int n = (c & 0xE0u) == 0xC0u ? 1 : (c & 0xF0u) == 0xE0u ? 2 : 0;
    if (!n) return false;
    cp = c & (n == 1 ? 0x1Fu : 0x0Fu);
    ++p;
    for (int i = 0; i < n; ++i, ++p) {
        if ((static_cast<unsigned char>(*p) & 0xC0u) != 0x80u) return false;
        cp = cp << 6 | (static_cast<unsigned char>(*p) & 0x3Fu);
    }
    return true;
}

// "A-tilde + 3": la segunda mitad de un UTF-8 leido byte a byte nunca sigue a una letra.
static bool Mojibake(unsigned prev, unsigned cp) {
    return cp == 0xFFFDu || ((prev == 0xC2u || prev == 0xC3u || prev == 0xC4u || prev == 0xC5u || prev == 0xD0u || prev == 0xD1u) && cp >= 0x80u && cp <= 0xBFu);
}

static bool IsHan(unsigned cp) { return (cp >= 0x3000u && cp <= 0x9FFFu) || (cp >= 0xFF00u && cp <= 0xFF60u); }
static bool IsCyrillic(unsigned cp) { return cp >= 0x400u && cp <= 0x4FFu; }

static void TestTables() {
    char d[160];
    int cyr[ML_COUNT] = { 0 }, han[ML_COUNT] = { 0 };
    for (int lang = 0; lang < ML_COUNT; ++lang) {
        MSetLang(lang);
        for (int id = 0; id < MT_COUNT; ++id) {
            const char* t = MText(static_cast<ManagerText>(id));
            _snprintf(d, sizeof(d) - 1, "%s id=%d %.90s", MLangCode(lang), id, t ? t : "");
            d[sizeof(d) - 1] = '\0';
            ck(t && t[0], "Manager: falta el texto", d);
            if (!t) continue;
            ck(Specs(t) == Specs(MTextIn(ML_EN, static_cast<ManagerText>(id))), "Manager: marcadores distintos del ingles", d);
            unsigned prev = 0;
            for (const char* p = t; *p;) {
                unsigned cp = 0;
                if (!NextCp(p, cp)) { ck(false, "Manager: UTF-8 roto", d); break; }
                ck(cp == '\n' || ManagerFont_HasGlyph(cp), "Manager: letra que la fuente no tiene", d);
                if (IsCyrillic(cp)) { ++cyr[lang]; ck(lang == ML_RU, "cirilico fuera del ruso", d); }
                if (IsHan(cp)) { ++han[lang]; ck(lang == ML_ZH, "chino fuera del chino", d); }
                ck(!Mojibake(prev, cp), "Manager: doble codificacion", d);
                prev = cp;
            }
        }
        for (int id = 0; id < LT_COUNT; ++id) {
            Lang_Set(static_cast<u8>(lang));
            const wchar_t* t = LT(static_cast<LangText>(id));
            Lang_Set(LANG_EN);
            const wchar_t* en = LT(static_cast<LangText>(id));
            _snprintf(d, sizeof(d) - 1, "%s LT=%d", MLangCode(lang), id);
            ck(t && t[0], "plugin: falta el texto", d);
            if (!t) continue;
            ck(Specs(t) == Specs(en), "plugin: marcadores distintos del ingles", d);
            // Los avisos sin datos: dos renglones de aviso como mucho.
            ck(wcslen(t) <= 95u, "plugin: aviso demasiado largo", d);
            for (const wchar_t* p = t; *p; ++p) {
                ck(!IsCyrillic(*p) || lang == ML_RU, "plugin: cirilico fuera del ruso", d);
                ck(*p == L'\n' || (*p >= 0x20 && *p < 0x7F) || (*p >= 0xA1 && *p <= 0x17F) || IsCyrillic(*p) || (lang == ML_ZH && IsHan(*p)),
                   "plugin: letra rara", d);
                ck(p == t || !Mojibake(p[-1], *p), "plugin: doble codificacion", d);
            }
        }
    }
    ck(cyr[ML_RU] > 5000, "el ruso esta en cirilico");
    ck(han[ML_ZH] > 5000, "el chino esta en chino");

    // Un solo numero de idioma en los dos lados.
    ck(static_cast<int>(ML_COUNT) == static_cast<int>(LANG_COUNT) &&
       static_cast<int>(ML_EN) == static_cast<int>(LANG_EN) && static_cast<int>(ML_ES) == static_cast<int>(LANG_ES) &&
       static_cast<int>(ML_PT) == static_cast<int>(LANG_PT) && static_cast<int>(ML_FR) == static_cast<int>(LANG_FR) &&
       static_cast<int>(ML_RU) == static_cast<int>(LANG_RU) && static_cast<int>(ML_PL) == static_cast<int>(LANG_PL) &&
       static_cast<int>(ML_DE) == static_cast<int>(LANG_DE) && static_cast<int>(ML_ZH) == static_cast<int>(LANG_ZH) &&
       static_cast<int>(ML_DA) == static_cast<int>(LANG_DA), "mismo orden de idiomas en Manager y plugin");
    for (int lang = 0; lang < ML_COUNT; ++lang) {
        Lang_Set(static_cast<u8>(lang));
        ck(strcmp(Lang_Code(static_cast<u8>(lang)), MLangCode(lang)) == 0, "mismo codigo de idioma", MLangCode(lang));
    }
    Lang_Set(LANG_EN);

    MSetLang(ML_ES);
    ck(strcmp(MText(MT_MH_NO_CAMERA), "SIN C\xC3\x81MARA") == 0, "acentos en UTF-8", MText(MT_MH_NO_CAMERA));
    ck(strstr(MText(MT_PLUGIN_MISSING_HINT_PP), "Hdd:\\pploader.ini") != NULL, "ruta de Peer Pressure");
    MSetLang(ML_EN);
    ck(strcmp(MText(MT_MH_REFRESHED), "STATUS REFRESHED") == 0, "ingles de siempre");
}

// --- letras ------------------------------------------------------------------

// Una mayuscula no puede parecer minuscula (X3: "VIBRACIóN"). Las acentuadas son tan altas
// como las demas, desde la primera fila hasta la septima, y el signo va aparte, encima, sin
// tocar ni la letra ni la linea de arriba.
static void TestCapitals() {
    static const unsigned kAccented[] = {
        0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC8, 0xC9, 0xCA, 0xCB, 0xCC, 0xCD, 0xCE, 0xCF, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6,
        0xD9, 0xDA, 0xDB, 0xDC, 0xDD, 0x106, 0x143, 0x15A, 0x179, 0x17B, 0x401, 0x419 };
    char d[32];
    for (size_t i = 0; i < sizeof(kAccented) / sizeof(kAccented[0]); ++i) {
        _snprintf(d, sizeof(d) - 1, "U+%04X", kAccented[i]);
        const int at = ManagerFont_ExtIndex(kAccented[i]);
        ck(at >= 0, "mayuscula sin letra propia", d);
        if (at < 0) continue;
        const ManagerFontGlyph& g = kManagerFontExt[at];
        ck(g.mark > FONT_MARK_NONE && g.mark < FONT_MARK_COUNT, "mayuscula sin acento encima", d);
        ck(g.rows[0] != 0 && g.rows[6] != 0, "mayuscula encogida", d);
    }
    for (int m = 1; m < FONT_MARK_COUNT; ++m) ck(kManagerFontMark[m][0] != 0 && kManagerFontMark[m][1] != 0 && kManagerFontMark[m][2] == 0, "signo de dos filas");
    for (int i = 0; i < kManagerFontExtCount; ++i) {
        bool listed = kManagerFontExt[i].mark == FONT_MARK_NONE;
        for (size_t k = 0; k < sizeof(kAccented) / sizeof(kAccented[0]); ++k) listed = listed || kAccented[k] == kManagerFontExt[i].cp;
        ck(listed, "signo en una letra que no es mayuscula acentuada");
    }
    for (float s = 0.9f; s <= 8.0f; s += 0.05f) {
        float from, gap;
        ManagerFont_MarkSpan(s, from, gap);
        ck(gap >= 1.0f && from - gap >= 2.0f, "signo sin hueco o de menos de dos pixeles");
        ck(from <= 2.56f * s || from == 3.0f, "el signo llega a la linea de arriba");     // paso de linea: 10,56 filas
    }
    std::vector<unsigned> others;
    others.push_back(0xC6); others.push_back(0xC7); others.push_back(0xD8); others.push_back(0x104); others.push_back(0x118); others.push_back(0x141); others.push_back(0xDF);
    for (unsigned c = 0x410; c <= 0x42F; ++c) if (c != 0x419) others.push_back(c);
    for (size_t i = 0; i < others.size(); ++i) {
        _snprintf(d, sizeof(d) - 1, "U+%04X", others[i]);
        const int at = ManagerFont_ExtIndex(others[i]);
        ck(at >= 0 && kManagerFontExt[at].rows[0] != 0, "mayuscula sin letra propia o baja", d);
    }
    for (unsigned c = 0x430; c <= 0x451; ++c) if (c != 0x450) ck(ManagerFont_HasGlyph(c), "falta una letra cirilica");
    for (int i = 1; i < kManagerFontExtCount; ++i) ck(kManagerFontExt[i - 1].cp < kManagerFontExt[i].cp, "la fuente no esta ordenada");
}

// --- mensajes por id ----------------------------------------------------------

static void TestUiMsg() {
    char inner[256], msg[640], out[640], raw[64];
    MSetLang(ML_EN);
    UiMsgSet(inner, sizeof(inner), MT_SPD_CANCELLED);
    for (int lang = 0; lang < ML_COUNT; ++lang) {
        MSetLang(lang);
        ck(strcmp(UiMsgText(inner, out, sizeof(out)), MText(MT_SPD_CANCELLED)) == 0, "un mensaje guardado sigue al idioma", MLangCode(lang));
    }
    // Todos los textos con %s: el dato llega en los 8 idiomas y no se desborda.
    for (int id = 0; id < MT_COUNT; ++id) {
        const std::string sp = Specs(MTextIn(ML_EN, static_cast<ManagerText>(id)));
        if (sp != "%s") continue;
        UiMsgSet(msg, sizeof(msg), id, inner);
        for (int lang = 0; lang < ML_COUNT; ++lang) {
            MSetLang(lang);
            ck(strstr(UiMsgText(msg, out, sizeof(out)), MText(MT_SPD_CANCELLED)) != NULL, "mensaje dentro de mensaje", out);
        }
    }
    // Para manager.log: espanol y ASCII, sea cual sea el idioma.
    MSetLang(ML_RU);
    UiMsgSet(msg, sizeof(msg), MT_MH_NO_CAMERA);
    ck(strcmp(UiMsgLog(msg, out, sizeof(out)), "SIN CAMARA") == 0, "el log no cambia con el idioma", out);
    ck(strcmp(UiMsgText("texto suelto", out, sizeof(out)), "texto suelto") == 0, "un texto suelto pasa igual");
    // Cortar un texto largo no deja media letra.
    strcpy(raw, "\xD0\x96\xD0\x96\xD0");
    UiTrimUtf8(raw);
    ck(strcmp(raw, "\xD0\x96\xD0\x96") == 0, "recorte en el borde de una letra");
    UiMsgText(msg, out, 8u);
    const char* p = out;
    unsigned cp;
    bool ok = strlen(out) < 8u;
    while (*p && ok) ok = NextCp(p, cp);
    ck(ok, "mensaje recortado valido");
    MSetLang(ML_EN);
}

// --- detector de textos sueltos ------------------------------------------------

struct Literal {
    int line;
    bool wide;
    std::string text;              // tal como esta en el codigo
    std::vector<std::string> call; // llamadas que lo envuelven, de fuera a dentro
    std::string before;            // lo que hay antes en la llamada mas interna
};

static bool IdentCh(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

static std::vector<Literal> Literals(const std::string& s) {
    std::vector<Literal> out;
    std::vector<std::string> call;
    std::vector<size_t> open;
    int line = 1;
    for (size_t i = 0; i < s.size();) {
        const char c = s[i];
        if (c == '\n') { ++line; ++i; continue; }
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') { while (i < s.size() && s[i] != '\n') ++i; continue; }
        if (c == '/' && i + 1 < s.size() && s[i + 1] == '*') {
            for (i += 2; i + 1 < s.size() && !(s[i] == '*' && s[i + 1] == '/'); ++i) if (s[i] == '\n') ++line;
            i += 2; continue;
        }
        if (c == '#') {   // preprocesador: #include "x"
            size_t b = i; while (b > 0 && (s[b - 1] == ' ' || s[b - 1] == '\t')) --b;
            if (b == 0 || s[b - 1] == '\n') { while (i < s.size() && s[i] != '\n') ++i; continue; }
        }
        if (c == '\'') { ++i; while (i < s.size() && s[i] != '\'') i += s[i] == '\\' ? 2 : 1; ++i; continue; }
        if (c == '"') {
            Literal l;
            l.line = line;
            l.wide = i > 0 && s[i - 1] == 'L';
            size_t j = i + 1;
            while (j < s.size() && s[j] != '"') j += s[j] == '\\' ? 2 : 1;
            l.text = s.substr(i + 1, j - i - 1);
            l.call = call;
            if (!open.empty()) l.before = s.substr(open.back(), i - open.back());
            out.push_back(l);
            i = j + 1; continue;
        }
        if (c == '(') {
            size_t e = i; while (e > 0 && s[e - 1] == ' ') --e;
            size_t b = e; while (b > 0 && IdentCh(s[b - 1])) --b;
            call.push_back(s.substr(b, e - b)); open.push_back(i);
        } else if (c == ')') {
            if (!call.empty()) { call.pop_back(); open.pop_back(); }
        } else if (c == '{' || c == '}') { call.clear(); open.clear(); }
        ++i;
    }
    return out;
}

static bool In(const char* const* list, const std::string& w) {
    for (; *list; ++list) if (w == *list) return true;
    return false;
}

// Lo que va a un log o se compara no lo ve nadie en pantalla.
static const char* const kNotShown[] = {
    "ManagerLog", "UiMsgLog", "LogInfo", "LogError", "LogWarn", "xa_log", "fprintf", "OutputDebugStringA", "TRACE", "_Static_assert",
    "LogSelfPathOnChange", "strcmp", "strncmp", "_stricmp", "_strnicmp", "strstr", "memcmp", "wcsstr", "FindBytes",
    "HeaderValue", "ParseKeyValueLine", "LaunchIni_EqualsNoCase", "LaunchIni_ContainsNoCase",
    "ContainsCaseInsensitiveW", "XexGetModuleHandle", "ModuleLoaded", "JoinPath", "Report_Append",
    "ApplySelfUpdateFailure",
    "FailInstall",   // su tercer dato es el detalle para manager.log; en pantalla va el MT_IERR_*
    NULL };

// Excepciones: iguales en los 8 idiomas. Marcas y nombres propios, siglas
// tecnicas, unidades y los botones tal como vienen impresos en el mando.
static const char* const kNeutral[] = {
    // marcas, nombres y programas
    "AnyLink", "ANYLINK", "MANAGER", "Manager", "PLUGIN", "Plugin", "Plugins", "plugin", "Bluetooth", "BLUETOOTH", "XBOX", "ONE", "WIRELESS", "XeUnshackle", "Peer",
    "Pressure", "Aurora", "AuroraLaunch", "Freestyle", "Xenia", "Default", "GITHUB", "RELEASES", "ROCK", "BAND",
    "GUITAR", "HERO", "NUNCHUK", "Nunchuk", "Wii", "Remote", "Classic", "Pro", "SWITCH", "SERIES", "PLAYSTATION", "JOY", "CON", "WII", "REMOTE", "CLASSIC", "PRO", "GAMECUBE", "NINTENDO", "BITDO", "RETRO", "ANDROID", "AIC", "RTW", "Sectigo", "ISRG", "Root", "GTS",
    "DigiCert", "USERTrust", "ECC", "JTAG", "RGH", "EXP", "ETHERNET",
    // siglas, unidades y estados tecnicos de la linea de diagnostico
    "USB", "ETH", "WLS", "NIC", "MAC", "ERR", "HID", "HFP", "SCO", "MIC", "BLE", "NEWDEV", "GIP", "XINPUT", "DIRECTINPUT", "XAUDIO",
    "AUDIO", "DONGLE", "FIRMWARE", "FRAMES", "DROP", "CHAT", "VOL", "VIB", "FULL", "HALF", "WPA", "WEP", "dBm", "Mbps",
    "UHZ", "BIT", "CRED", "INI", "IPC", "PAD", "PACK", "LOCAL", "TITLE", "LAYOUT", "TCP", "TLS", "HTTP", "SHA", "LINK", "KEY", "BTN",
    "allowlist", "fwState", "dongle", "ini", "rtl", "GET", "min", "max", "KHZ", "LDR",
    // notacion de los archivos de mapeo
    "hat", "axis",
    // firma de los respaldos (backup_format.cpp)
    "ALBACKUP",
    // botones
    "START", "BACK", "GUIDE", "HOME", "SELECT", "SHARE", "OPTIONS", "CREATE", "VIEW", "MENU", "TOUCHPAD", "ABXY",
    "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "ANALOG", "STICK", "ENTER", "ESC", "BKSP", "TAB",
    "LCTRL", "LSHIFT", "LALT", "LGUI", "RCTRL", "RSHIFT", "RALT", "RGUI", NULL };

// Primera palabra visible que no es neutra, o "" si el literal es tecnico.
static std::string VisibleWord(const std::string& t) {
    if (t.find("\\r\\n") != std::string::npos && t.find(' ') == t.rfind(' ')) return "";
    bool key = true;   // claves, archivos, rutas y direcciones: una sola pieza sin espacios
    std::string bare;  // sin los marcadores
    for (size_t i = 0; i < t.size(); ++i) {
        if (t[i] == ' ' || (t[i] & 0x80)) key = false;
        if (t[i] != '%') { bare += t[i]; continue; }
        ++i;
        while (i < t.size() && strchr("-+0123456789.*lhI", t[i])) ++i;
    }
    if (key && bare.find_first_of("abcdefghijklmnopqrstuvwxyz=\\.:_") != std::string::npos) return "";
    if (t.find(":\\\\") != std::string::npos ||
        t.find("Apps\\\\") != std::string::npos || t.find("..\\\\") != std::string::npos ||
        t.find("PeerPressure\\\\") != std::string::npos) return "";
    std::string w;
    for (size_t i = 0; i <= t.size(); ++i) {
        const char c = i < t.size() ? t[i] : ' ';
        if (c == '%') {   // marcador
            if (w.size() >= 2u) goto word;
            w.clear();
            ++i;
            while (i < t.size() && strchr("-+0123456789.*lhI", t[i])) ++i;
            continue;
        }
        if (c == '\\') { if (w.size() < 2u) { w.clear(); ++i; continue; } }
        else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c & 0x80)) { w += c; continue; }
word:
        if (w == "NO" || w == "SI" || (w.size() >= 3u && !In(kNeutral, w))) return w;
        w.clear();
        if (c == '%') --i;
        else if (c == '\\') ++i;
    }
    return "";
}

static int ScanText(const std::string& src, const char* name, bool wideOnly, std::string& report) {
    int found = 0;
    const std::vector<Literal> lits = Literals(src);
    for (size_t i = 0; i < lits.size(); ++i) {
        const Literal& l = lits[i];
        if (wideOnly && !l.wide) continue;
        bool shown = true;
        for (size_t k = 0; k < l.call.size(); ++k) if (In(kNotShown, l.call[k])) shown = false;
        if (!shown) continue;
        const std::string w = VisibleWord(l.text);
        if (w.empty()) continue;
        ++found;
        char d[256];
        _snprintf(d, sizeof(d) - 1, "%s:%d \"%s\" (%s)", name, l.line, l.text.c_str(), w.c_str());
        d[sizeof(d) - 1] = '\0';
        report += d;
        report += "\n";
    }
    return found;
}

static void ScanDir(const char* dir, const char* pattern, bool wideOnly, const char* const* skip, int minFiles) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((std::string(dir) + "\\" + pattern).c_str(), &fd);
    int files = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (In(skip, fd.cFileName)) continue;
            const std::string src = ReadAll(std::string(dir) + "\\" + fd.cFileName);
            ++files;
            std::string report;
            const int n = ScanText(src, fd.cFileName, wideOnly, report);
            ck(n == 0, "texto visible suelto; ponlo en i18n (Manager) o lang/hud_text (plugin) en los 8 idiomas:\n", report.c_str());
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    ck(files >= minFiles, "no se ha podido leer el codigo", dir);
}

static void TestDetector() {
    // El detector ve lo que tiene que ver...
    static const char* const kBad[] = {
        "ShowToast(\"GUARDANDO CAMBIOS\");", "SetErr(\"No se pudo abrir %s\", x);",
        "_snprintf(b, n, \"VIBRACION: %u\", v);", "ShowConsoleNotification(L\"AnyLink 360: mando conectado\");",
        "const char* a = on ? \"SI\" : \"NO\";", "x = \"\xD0\x97\xD0\x92\xD0\xA3\xD0\x9A\";", "DrawText(\"SETTINGS\");",
        "m = \"%sVISTO\";", "a = \"DESCARGA/INSTALACION\";" };
    // ...y deja pasar lo tecnico y los comentarios.
    static const char* const kGood[] = {
        "ManagerLog(\"No se pudo abrir %s\", x);", "// \"GUARDANDO CAMBIOS\"\nint a;", "/* \"HOLA MUNDO\" */",
        "#include \"cosa rara.h\"\n", "_snprintf(b, n, \"USB ETH: %s %04X:%04X\", x);", "ReadKey(\"setup_done\");",
        "p = \"Hdd1:\\\\Apps\\\\AnyLink 360\\\\config.ini\";", "ShowToast(MText(MT_READY));", "char c = '\"'; int b;" };
    std::string r;
    for (size_t i = 0; i < sizeof(kBad) / sizeof(kBad[0]); ++i) ck(ScanText(kBad[i], "prueba", false, r) > 0, "el detector no ve", kBad[i]);
    for (size_t i = 0; i < sizeof(kGood) / sizeof(kGood[0]); ++i) ck(ScanText(kGood[i], "prueba", false, r) == 0, "falso aviso", kGood[i]);

    // Archivos aparte: las tablas, las imagenes, el servidor FTP (protocolo), los
    // archivos de mapeo y de RetroBat (pad_cfg.cpp) y
    // los patrones de ui_msg.cpp (textos que manda el plugin; ver TestPluginTexts).
    static const char* const kSkipMgr[] = { "i18n.cpp", "ui_msg.cpp", "ftp_server.cpp", "stb_image_impl.cpp", "pad_cfg.cpp", NULL };
    static const char* const kSkipSrc[] = { "lang.cpp", NULL };
    static const char* const kNone[] = { NULL };
    ScanDir("manager", "*.cpp", false, kSkipMgr, 9);
    ScanDir("src", "*.cpp", true, kSkipSrc, 30);        // XNotify y la Guia usan L"..."
    ScanDir("src\\wifi", "*.cpp", true, kNone, 8);
    ScanDir("src\\mousehook", "*.cpp", true, kNone, 3);
    std::string hud = ReadAll("src\\ampjack\\xbox360\\hud_panel.c");
    const size_t font = hud.find("\"ABCDEFGHIJKLMNOPQRSTUVWXYZ");
    ck(font != std::string::npos, "HUD leido");
    if (font != std::string::npos) hud.erase(font, 46u);
    std::string report;
    ck(ScanText(hud, "hud_panel.c", false, report) == 0, "texto suelto en el HUD:\n", report.c_str());
}

// Estados, motivos y errores que el plugin manda al Manager: todos con traduccion.
static void TestPluginTexts() {
    static const char* const kFiles[] = {
        "src\\usb_bt_driver.cpp", "src\\bt_chipset.cpp", "src\\bt_chipset_aic.cpp", "src\\bt_chipset_broadcom.cpp",
        "src\\bt_chipset_intel.cpp", "src\\bt_chipset_mediatek.cpp", "src\\bt_chipset_realtek.cpp",
        "src\\compat.cpp", "src\\wifi\\aic8800\\aic_usb_boot.cpp" };
    int n = 0;
    for (size_t f = 0; f < sizeof(kFiles) / sizeof(kFiles[0]); ++f) {
        const std::string src = ReadAll(kFiles[f]);
        ck(!src.empty(), "no se ha podido leer", kFiles[f]);
        const std::vector<Literal> lits = Literals(src);
        for (size_t i = 0; i < lits.size(); ++i) {
            const Literal& l = lits[i];
            if (l.call.empty() || l.text == "%s" || l.text == "%s: %s" || l.text.empty()) continue;
            const std::string& fn = l.call.back();
            const bool aic = strstr(kFiles[f], "aic_usb_boot") != NULL && (fn == "Fail" || fn == "Hold" || fn == "SetStatus");
            const bool diag = fn == "SetAdapterDiagStatus" || fn == "SetDriverLastError" || aic;
            const bool put = (fn == "_snprintf" || fn == "SetReason") &&
                (l.before.find("reason") != std::string::npos || l.before.find("statusText") != std::string::npos ||
                 l.before.find("stText") != std::string::npos || l.before.find("g_compatText") != std::string::npos);
            if (!diag && !put) continue;
            // El literal que sigue a otro es un dato ("%s" con nombre), no el texto.
            if (!diag && l.before.find('"') != std::string::npos) continue;
            std::string text;
            for (size_t k = 0; k < l.text.size(); ++k) {
                if (l.text[k] == '\\') ++k;   // \\ en el codigo
                if (l.text[k] != '%') { text += l.text[k]; continue; }
                ++k;
                while (k < l.text.size() && strchr("-+0123456789.*lhI", l.text[k])) ++k;
                text += "X1";
            }
            ++n;
            ck(UiPluginTextKnown(text.c_str()), "texto del plugin sin traduccion en ui_msg.cpp:", (std::string(kFiles[f]) + ": " + text).c_str());
        }
    }
    static const char* const kMore[] = {   // se arman por partes en el plugin
        "FIRMWARE MISSING: rtl8761bu_fw.bin", "FIRMWARE FAILED: (desconocido)", "FIRMWARE CORRUPT: fmacfw.bin",
        "INIT: AIC8800 firmware", "INIT: AIC8800 firmware OK", "tamano_incorrecto", "error_de_lectura", "no_es_firmware_del_D80" };
    for (size_t i = 0; i < sizeof(kMore) / sizeof(kMore[0]); ++i) ck(UiPluginTextKnown(kMore[i]), "texto del plugin sin traduccion:", kMore[i]);
    ck(n >= 60, "se han encontrado los textos del plugin");
    printf("  textos de estado del plugin comprobados: %d\n", n);
    char out[320];
    MSetLang(ML_PL);
    ck(strstr(UiPluginText("FIRMWARE FAILED: (desconocido)", out, sizeof(out)), "desconocido") == NULL, "sin restos en espanol", out);
    MSetLang(ML_FR);
    ck(strcmp(UiPluginText("texto de un plugin futuro", out, sizeof(out)), "texto de un plugin futuro") == 0, "lo desconocido pasa igual");
    MSetLang(ML_EN);
}

int main() {
    TestTables();
    TestCapitals();
    TestUiMsg();
    TestDetector();
    TestPluginTexts();
    printf("Manager i18n complete: %d textos Manager, %d plugin, %d comprobaciones, %d fallos\n",
           static_cast<int>(MT_COUNT), static_cast<int>(LT_COUNT), g_checks, g_fails);
    return g_fails ? 1 : 0;
}
