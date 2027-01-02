// SPDX-License-Identifier: GPL-3.0-or-later
// Teclado en pantalla (X3): distribuciones, teclas muertas, pulsacion larga, UTF-8, limites,
// mando, teclado USB, que lo escrito no quede en memoria ni en el log, y que ningun texto
// se corte ni se pise a 1280x720 y 640x480 en los 7 idiomas. Con un segundo argumento deja
// ahi las capturas.
#pragma warning(disable : 4566)     // CHECK() convierte a texto expresiones con letras no latinas
#include "x12a_test.h"
#include <string>
#include "screen_shot.h"
#include "osk_view.h"
#include "i18n.h"
#include "manager_font.h"

static Osk g_k;
static XboxClassicRenderer g_r;
static const char* g_shots = NULL;
static const PadSkin kSkin = { 0xFFC2EE2Au, 0xFF7FB514u, 0xFF0D1F06u, 0xFFE1FCCDu, 0xFFACE8A2u, 0xD70C3612u, 0xE6051A09u, 0xDC3EC444u, 0x46AFFF8Cu };

static OskField Field(bool password, bool basic, int minChars, int maxChars, int maxBytes) {
    OskField f;
    memset(&f, 0, sizeof(f));
    f.password = password; f.basicOnly = basic; f.minChars = minChars; f.maxChars = maxChars; f.maxBytes = maxBytes;
    return f;
}
static OskPad Pad(unsigned buttons) { OskPad p; memset(&p, 0, sizeof(p)); p.buttons = static_cast<unsigned short>(buttons); return p; }
static OskResult Frame(const OskPad& p, unsigned ms = 16) { return g_k.Update(p, ms, true); }
// Pulsar y soltar.
static OskResult Tap(unsigned buttons) {
    const OskResult r = Frame(Pad(buttons));
    const OskResult after = Frame(Pad(0));
    return r != OSK_OPEN ? r : after;
}
static void Open(const OskField& f, int lang) { g_k.Open(f, lang); Frame(Pad(0)); }
static bool Find(int kind, wchar_t ch, int& row, int& col) {
    for (row = 0; row < kOskRows; ++row)
        for (col = 0; col < g_k.Count(row); ++col)
            if (g_k.Key(row, col).kind == kind && (kind != OSKK_CHAR && kind != OSKK_DEAD || g_k.Key(row, col).ch == ch)) return true;
    return false;
}
static OskResult Hit(int kind, wchar_t ch = 0) {
    int r, c;
    const bool found = Find(kind, ch, r, c);
    CHECK(found);
    if (!found) return OSK_OPEN;
    g_k.Select(r, c);
    return Tap(OSKB_A);
}
static bool Is(const wchar_t* want) { return wcscmp(g_k.Text(), want) == 0; }
static void Type(const wchar_t* s) { for (; *s; ++s) g_k.NativeKey(*s, 0); }

static bool HasChar(int page, wchar_t c) {
    for (int i = 0; i < 4 && g_k.Page() != page; ++i) Tap(OSKB_RB);
    int r, col;
    return g_k.Page() == page && Find(OSKK_CHAR, c, r, col);
}

static void TestLayouts() {
    static const wchar_t* const kOwn[ML_COUNT] = { L"qwerty", L"ñ", L"ç", L"azerty", L"йцукенгшщзхъфывапролджэячсмитьбюё", L"ąćęłńóśźż", L"qwertzäöüß", L"qwerty", L"qwertyæøå" };
    static const wchar_t* const kAscii = L"0123456789!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
    for (int l = 0; l < ML_COUNT; ++l) {
        for (int pass = 0; pass < 2; ++pass) {
            Open(Field(pass != 0, pass != 0, 0, 63, 63), l);
            CHECK(g_k.Layout() == l);
            // Claves: el ruso empieza en la pagina latina y solo tiene lo que la red admite.
            CHECK(g_k.Page() == (pass && l == ML_RU ? OSKP_LATIN : OSKP_LETTERS));
            if (!(pass && l == ML_RU)) for (const wchar_t* c = kOwn[l]; *c; ++c) if (!pass || *c < 127) CHECK(HasChar(OSKP_LETTERS, *c));
            const int letters = l == ML_RU ? OSKP_LATIN : OSKP_LETTERS;
            for (wchar_t c = L'a'; c <= L'z'; ++c) CHECK(HasChar(letters, c));
            for (const wchar_t* c = kAscii; *c; ++c) CHECK(HasChar(OSKP_SYMBOLS, *c) || HasChar(letters, *c));
            CHECK(HasChar(OSKP_ACCENTS, L'é') == (pass == 0));
            CHECK(g_k.PageCount() == (pass ? (l == ML_RU ? 2 : 2) : (l == ML_RU ? 4 : 3)));
            // Cada tecla se puede pintar, en minuscula y mayuscula, y cabe en la fila.
            for (int p = 0; p < 4; ++p) {
                for (int r = 0; r < kOskRows; ++r) {
                    int units = 0;
                    for (int c = 0; c < g_k.Count(r); ++c) {
                        const OskKey& k = g_k.Key(r, c);
                        units += k.w;
                        if (k.kind == OSKK_CHAR || k.kind == OSKK_DEAD) CHECK(ManagerFont_HasGlyph(k.ch) && ManagerFont_HasGlyph(OskUpper(k.ch)));
                    }
                    CHECK(g_k.Count(r) > 0 && units <= kOskCols);
                }
                Tap(OSKB_RB);
            }
        }
    }
    // Boton de distribucion: recorre todas y vuelve.
    Open(Field(false, false, 0, 32, 32), ML_ES);
    for (int i = 0; i < ML_COUNT; ++i) Tap(OSKB_R3);
    CHECK(g_k.Layout() == ML_ES);
    Hit(OSKK_LAYOUT);
    CHECK(g_k.Layout() == ML_PT && g_k.Key(g_k.Row(), g_k.Col()).kind == OSKK_LAYOUT);
    // Fuera de rango: ingles.
    Open(Field(false, false, 0, 8, 8), 99);
    CHECK(g_k.Layout() == ML_EN);
}

static void TestDeadKeys() {
    Open(Field(false, false, 0, 64, 192), ML_ES);
    Hit(OSKK_DEAD, L'´'); CHECK(g_k.Dead() == L'´' && g_k.Length() == 0);
    Hit(OSKK_CHAR, L'a'); CHECK(Is(L"á") && g_k.Dead() == 0);
    Tap(OSKB_L3); Hit(OSKK_DEAD, L'´'); Hit(OSKK_CHAR, L'e'); CHECK(Is(L"áÉ") && g_k.Shift() == 0);
    Hit(OSKK_DEAD, L'¨'); Hit(OSKK_CHAR, L'u'); CHECK(Is(L"áÉü"));
    Hit(OSKK_DEAD, L'´'); Hit(OSKK_CHAR, L't'); CHECK(Is(L"áÉüt"));          // no se compone: la letra sola
    Hit(OSKK_DEAD, L'´'); Hit(OSKK_DEAD, L'´'); CHECK(Is(L"áÉüt'"));
    Hit(OSKK_DEAD, L'¨'); Tap(OSKB_Y); CHECK(Is(L"áÉüt'\""));
    Hit(OSKK_DEAD, L'´'); Tap(OSKB_X); CHECK(Is(L"áÉüt'\"") && g_k.Dead() == 0);   // borrar solo quita la marca
    Open(Field(false, false, 0, 64, 192), ML_PT);
    Hit(OSKK_DEAD, L'~'); Hit(OSKK_CHAR, L'a'); Hit(OSKK_DEAD, L'`'); Hit(OSKK_CHAR, L'a'); Hit(OSKK_DEAD, L'^'); Hit(OSKK_CHAR, L'o');
    CHECK(Is(L"ãàô"));
    Open(Field(false, false, 0, 64, 192), ML_FR);
    Hit(OSKK_DEAD, L'^'); Hit(OSKK_CHAR, L'i'); Hit(OSKK_DEAD, L'¨'); Hit(OSKK_CHAR, L'e'); CHECK(Is(L"îë"));
    // En una clave Wi-Fi no hay letras con marca: la tecla muerta no hace nada.
    Open(Field(true, true, 8, 64, 64), ML_ES);
    Hit(OSKK_DEAD, L'´'); CHECK(g_k.Dead() == 0 && g_k.Note() == OSKN_BASIC);
    Hit(OSKK_CHAR, L'ñ'); CHECK(g_k.Length() == 0 && g_k.Note() == OSKN_BASIC);
}

static void TestLongPress() {
    Open(Field(false, false, 0, 64, 192), ML_EN);
    int r, c;
    CHECK(Find(OSKK_CHAR, L'a', r, c));
    g_k.Select(r, c);
    for (int i = 0; i < 40; ++i) Frame(Pad(OSKB_A));
    CHECK(g_k.Popup() && Is(L"a") && g_k.PopupChar(g_k.PopupSel()) == L'á');
    Frame(Pad(0)); Tap(OSKB_RIGHT); Tap(OSKB_A);
    CHECK(!g_k.Popup() && Is(L"à"));
    // B cierra la ventanita y deja la letra, sin cerrar el teclado.
    for (int i = 0; i < 40; ++i) Frame(Pad(OSKB_A));
    Frame(Pad(0)); CHECK(Tap(OSKB_B) == OSK_OPEN && !g_k.Popup() && Is(L"àa"));
    // Con mayuscula, las formas tambien.
    Tap(OSKB_L3);
    for (int i = 0; i < 40; ++i) Frame(Pad(OSKB_A));
    CHECK(g_k.PopupChar(1) == L'Á');
    Frame(Pad(0)); Tap(OSKB_A); CHECK(Is(L"àaÁ"));
    // Una letra sin formas no abre nada; una pulsacion corta tampoco.
    CHECK(Find(OSKK_CHAR, L'q', r, c)); g_k.Select(r, c);
    for (int i = 0; i < 60; ++i) Frame(Pad(OSKB_A));
    CHECK(!g_k.Popup() && Is(L"àaÁq"));
    // En una clave Wi-Fi no sale.
    Open(Field(true, true, 8, 64, 64), ML_EN);
    CHECK(Find(OSKK_CHAR, L'a', r, c)); g_k.Select(r, c);
    for (int i = 0; i < 60; ++i) Frame(Pad(OSKB_A));
    CHECK(!g_k.Popup() && Is(L"a"));
}

static void TestLimitsAndUtf8() {
    char u[4];
    OskUtf8(L'a', u); CHECK(strcmp(u, "a") == 0 && OskUtf8Len(L'a') == 1);
    OskUtf8(L'ñ', u); CHECK(strcmp(u, "\xC3\xB1") == 0 && OskUtf8Len(L'ñ') == 2);
    OskUtf8(L'€', u); CHECK(strcmp(u, "\xE2\x82\xAC") == 0 && OskUtf8Len(L'€') == 3);
    CHECK(OskUpper(L'ñ') == L'Ñ' && OskUpper(L'ł') == L'Ł' && OskUpper(L'ż') == L'Ż' && OskUpper(L'я') == L'Я' && OskUpper(L'ё') == L'Ё' &&
          OskUpper(L'ß') == L'ß' && OskUpper(L'3') == L'3' && OskUpper(L'ÿ') == L'ÿ' && OskUpper(L'÷') == L'÷');

    // SSID: 32 bytes, no 32 letras.
    Open(Field(false, false, 1, 32, 32), ML_ES);
    for (int i = 0; i < 40; ++i) Type(L"ñ");
    CHECK(g_k.Length() == 16 && g_k.Bytes() == 32 && g_k.Note() == OSKN_FULL);
    Type(L"a"); CHECK(g_k.Length() == 16);
    CHECK(Tap(OSKB_START) == OSK_ACCEPT);
    // Vacio no vale salvo que el campo lo permita.
    Open(Field(false, false, 1, 32, 32), ML_EN);
    CHECK(Tap(OSKB_START) == OSK_OPEN && g_k.Note() == OSKN_SHORT);
    OskField open = Field(true, true, 8, 64, 64);
    open.allowEmpty = true;
    Open(open, ML_EN);
    CHECK(Tap(OSKB_START) == OSK_ACCEPT);
    // Clave WPA2: minimo 8, tope 64, solo ASCII.
    Open(Field(true, true, 8, 64, 64), ML_EN);
    Type(L"1234567"); CHECK(Tap(OSKB_START) == OSK_OPEN && g_k.Note() == OSKN_SHORT);
    Type(L"8"); CHECK(Tap(OSKB_START) == OSK_ACCEPT);
    Type(L"é"); CHECK(g_k.Length() == 8 && g_k.Note() == OSKN_BASIC);
    for (int i = 0; i < 80; ++i) Type(L"a");
    CHECK(g_k.Length() == 64 && g_k.Note() == OSKN_FULL);
    // La comprobacion del campo.
    struct C { static bool NoX(const wchar_t* t, void*) { return wcschr(t, L'x') == NULL; } };
    OskField f = Field(false, false, 1, 8, 24);
    f.check = C::NoX;
    Open(f, ML_EN);
    Type(L"ax"); CHECK(Tap(OSKB_START) == OSK_OPEN && g_k.Note() == OSKN_INVALID);
    Tap(OSKB_X); CHECK(Tap(OSKB_START) == OSK_ACCEPT && Is(L"a"));
}

static void TestPad() {
    Open(Field(false, false, 0, 64, 192), ML_EN);
    Type(L"abcd");
    Tap(OSKB_X); CHECK(Is(L"abc"));
    Frame(Pad(0)); OskPad lt = Pad(0); lt.lt = 255;
    Frame(lt); Frame(Pad(0)); CHECK(g_k.Cursor() == 2);
    Tap(OSKB_Y); CHECK(Is(L"ab c"));
    OskPad rt = Pad(0); rt.rt = 255;
    Frame(rt); Frame(Pad(0)); CHECK(g_k.Cursor() == 4);
    CHECK(Tap(OSKB_B) == OSK_CANCEL);
    Open(Field(false, false, 0, 64, 192), ML_EN);
    CHECK(Tap(OSKB_BACK) == OSK_CANCEL);
    // Lo que venia pulsado al abrir no hace nada hasta soltarlo.
    g_k.Open(Field(false, false, 0, 64, 192), ML_EN);
    for (int i = 0; i < 60; ++i) CHECK(Frame(Pad(OSKB_A | OSKB_B | OSKB_START)) == OSK_OPEN);
    CHECK(g_k.Length() == 0);
    Frame(Pad(0)); Tap(OSKB_A); CHECK(Is(L"q"));
    // Cursor de teclas: cruceta, stick, y da la vuelta.
    Open(Field(false, false, 0, 64, 192), ML_EN);
    CHECK(g_k.Row() == 1 && g_k.Col() == 0);
    Tap(OSKB_LEFT); CHECK(g_k.Col() == g_k.Count(1) - 1);
    Tap(OSKB_RIGHT); CHECK(g_k.Col() == 0);
    OskPad down = Pad(0); down.ly = -30000;
    Frame(down); Frame(Pad(0)); CHECK(g_k.Row() == 2);
    for (int i = 0; i < kOskRows; ++i) Tap(OSKB_DOWN);
    CHECK(g_k.Row() == 2);
    // Subir y bajar vuelve a la misma columna.
    Tap(OSKB_RIGHT); Tap(OSKB_RIGHT); Tap(OSKB_RIGHT);
    const int col = g_k.Col();
    Tap(OSKB_DOWN); Tap(OSKB_DOWN); Tap(OSKB_DOWN); Tap(OSKB_UP); Tap(OSKB_UP); Tap(OSKB_UP);
    CHECK(g_k.Row() == 2 && g_k.Col() == col);
}

// Cuantas veces borra X mantenido durante "total" ms a un ritmo de fotograma.
static int Erased(unsigned frameMs, unsigned total) {
    Open(Field(false, false, 0, 128, 384), ML_EN);
    for (int i = 0; i < 128; ++i) Type(L"a");
    for (unsigned t = 0; t < total; t += frameMs) Frame(Pad(OSKB_X), frameMs);
    return 128 - g_k.Length();
}
static void TestRepeatAndLoss() {
    CHECK(Erased(16, 320) == 1);
    const int a = Erased(16, 3000), b = Erased(20, 3000);       // 60 y 50 Hz
    CHECK(a >= 29 && a <= 31 && abs(a - b) <= 1);
    Open(Field(false, false, 0, 128, 384), ML_EN);
    Frame(Pad(0));
    for (int t = 0; t < 1000; t += 16) Frame(Pad(OSKB_RIGHT));
    const int c60 = g_k.Col();
    Open(Field(false, false, 0, 128, 384), ML_EN);
    for (int t = 0; t < 1000; t += 20) Frame(Pad(OSKB_RIGHT), 20);
    CHECK(c60 == g_k.Col());
    // Sin mando: espera un poco y cierra.
    Open(Field(true, true, 8, 64, 64), ML_EN);
    for (int t = 0; t < 700; t += 16) CHECK(g_k.Update(Pad(0), 16, false) == OSK_OPEN);
    CHECK(g_k.Update(Pad(0), 16, true) == OSK_OPEN);
    OskResult r = OSK_OPEN;
    for (int t = 0; t < 900 && r == OSK_OPEN; t += 16) r = g_k.Update(Pad(0), 16, false);
    CHECK(r == OSK_LOST);
}

static void TestKeyboards() {
    Open(Field(false, false, 0, 64, 192), ML_EN);
    g_k.UsbKey(0x04, 0); g_k.UsbKey(0x05, 0x02); g_k.UsbKey(0x1E, 0); g_k.UsbKey(0x1F, 0x20); g_k.UsbKey(0x2D, 0x02); g_k.UsbKey(0x2C, 0);
    CHECK(Is(L"aB1@_ "));
    g_k.UsbKey(0x2A, 0); g_k.UsbKey(0x50, 0); g_k.UsbKey(0x4C, 0); CHECK(Is(L"aB1@"));
    g_k.UsbKey(0x39, 0); g_k.UsbKey(0x04, 0); g_k.UsbKey(0x04, 0x02); CHECK(Is(L"aB1@Aa")); g_k.UsbKey(0x39, 0);
    g_k.UsbKey(0x04, 0x01); g_k.UsbKey(0x04, 0x40); CHECK(Is(L"aB1@Aa"));           // Ctrl y AltGr
    CHECK(g_k.UsbKey(0x28, 0) == OSK_ACCEPT && g_k.UsbKey(0x29, 0) == OSK_CANCEL);
    Open(Field(false, false, 0, 64, 192), ML_ES);
    g_k.UsbKey(0x33, 0); g_k.UsbKey(0x33, 0x02); g_k.UsbKey(0x2D, 0); g_k.UsbKey(0x1F, 0x02);  // el signo no se adivina
    CHECK(Is(L"ñÑ"));
    Open(Field(false, false, 0, 64, 192), ML_FR);
    g_k.UsbKey(0x04, 0); g_k.UsbKey(0x14, 0); g_k.UsbKey(0x1A, 0); g_k.UsbKey(0x1E, 0); g_k.UsbKey(0x1E, 0x02); g_k.UsbKey(0x33, 0);
    CHECK(Is(L"qaz1m"));
    Open(Field(false, false, 0, 64, 192), ML_DE);
    g_k.UsbKey(0x1C, 0); g_k.UsbKey(0x1D, 0); g_k.UsbKey(0x2F, 0); g_k.UsbKey(0x2D, 0);
    CHECK(Is(L"zyüß"));
    Open(Field(false, false, 0, 64, 192), ML_PL);
    g_k.UsbKey(0x04, 0x40); g_k.UsbKey(0x1B, 0x42); g_k.UsbKey(0x1D, 0x40);
    CHECK(Is(L"ąŹż"));
    Open(Field(false, false, 0, 64, 192), ML_RU);
    g_k.UsbKey(0x04, 0); g_k.UsbKey(0x14, 0x02); g_k.UsbKey(0x2F, 0); CHECK(Is(L"фЙх"));
    Open(Field(true, true, 8, 64, 64), ML_RU);                                        // clave: latino
    g_k.UsbKey(0x04, 0); CHECK(Is(L"a"));
    // Un plugin que no manda los modificadores: Mayus vale para la letra siguiente.
    Open(Field(false, false, 0, 64, 192), ML_EN);
    g_k.UsbKey(0xE1, 0); g_k.UsbKey(0x04, 0); g_k.UsbKey(0x04, 0); CHECK(Is(L"Aa"));
    g_k.UsbKey(0xE1, 0x02); g_k.UsbKey(0x04, 0x02); g_k.UsbKey(0x04, 0); CHECK(Is(L"AaAa"));
    // Teclado de la consola o chatpad.
    g_k.NativeKey(0, 0x24); g_k.NativeKey(L'z', 0); g_k.NativeKey(0, 0x2E); CHECK(Is(L"zaAa"));
    g_k.NativeKey(0, 0x23); g_k.NativeKey(0, 0x08); g_k.NativeKey(L'\t', 0); CHECK(Is(L"zaA"));
}

// El texto en cualquier sitio del objeto, entero o casi.
static bool Holds(const void* mem, size_t n, const wchar_t* what) {
    const unsigned char* p = static_cast<const unsigned char*>(mem);
    for (size_t i = 0; i + 8 <= n; ++i) if (memcmp(p + i, what, 8) == 0) return true;
    return false;
}
static std::string ReadAll(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);
    return s;
}
static void TestSecrets() {
    static const wchar_t* const kPass = L"Zq7!Kd9#Wm";
    Open(Field(true, true, 8, 64, 64), ML_ES);
    Type(kPass);
    CHECK(Holds(&g_k, sizeof(g_k), kPass));
    CHECK(!g_k.Shown());
    g_k.Close();
    CHECK(!Holds(&g_k, sizeof(g_k), kPass) && !Holds(&g_k, sizeof(g_k), L"Wm") && g_k.Length() == 0 && g_k.Text()[0] == 0);
    // Abrir otro campo no arrastra nada, ni el que se vea.
    Open(Field(true, true, 8, 64, 64), ML_ES); Hit(OSKK_SHOW); CHECK(g_k.Shown()); Type(kPass);
    Open(Field(true, true, 8, 64, 64), ML_ES); CHECK(!g_k.Shown() && g_k.Length() == 0 && !Holds(&g_k, sizeof(g_k), kPass));
    // El teclado no escribe en ningun log, y el Manager no registra lo que sale de el.
    static const char* const kQuiet[] = { "manager\\osk.cpp", "manager\\osk.h", "manager\\osk_view.cpp" };
    static const char* const kLoud[] = { "ManagerLog(", "printf(\"", "OutputDebugString", "fopen(", "LogInfo(" };
    for (int f = 0; f < 3; ++f) {
        const std::string s = ReadAll(kQuiet[f]);
        CHECK(!s.empty());
        for (int i = 0; i < 5; ++i) CHECK(s.find(kLoud[i]) == std::string::npos);
    }
    const std::string app = ReadAll("manager\\manager_app.cpp");
    CHECK(!app.empty());
    int logs = 0;
    for (size_t at = app.find("ManagerLog("); at != std::string::npos; at = app.find("ManagerLog(", at + 1)) {
        const std::string call = app.substr(at, app.find(';', at) - at);
        ++logs;
        CHECK(call.find("m_kb.text") == std::string::npos && call.find("m_osk") == std::string::npos &&
              call.find("Text()") == std::string::npos && call.find(".pass") == std::string::npos);
    }
    CHECK(logs > 10);
}

static void Draw(const char* shot) {
    const float W = static_cast<float>(g_r.GetWidth()), H = static_cast<float>(g_r.GetHeight());
    g_fakeRaster = shot != NULL;
    g_r.BeginFrame(); g_r.SetOrtho2D(); g_r.SetBlendAlpha(); g_r.DrawRectGrad(0, 0, W, H, 0xFF021004u, 0xFF082B0Bu);
    OskDraw(g_r, g_k, kSkin, MText(g_k.Field().password ? MT_WIFI_KB_PASS : MT_WIFI_KB_SSID),
            MText(g_k.Field().password ? MT_WIFI_KB_PASS_OPEN : MT_WIFI_KB_SSID_HINT), 0.1f);
    g_r.EndFrame();
    const float mx = g_r.GetSafeMarginX(), my = g_r.GetSafeMarginY();
    for (int i = 0; i < g_oskTextCount; ++i) {
        const OskTextProbe& a = g_oskText[i];
        const bool in = a.x0 >= mx - 0.5f && a.x1 <= W - mx + 0.5f && a.y0 >= my - 0.5f && a.y1 <= H - my + 0.5f;
        if (a.cut) printf("  cortado %s %dp pag %d: %s\n", MLangCode(MGetLang()), g_r.GetHeight(), g_k.Page(), a.text);
        if (!in) printf("  fuera %s %dp: %s (%.0f %.0f %.0f %.0f)\n", MLangCode(MGetLang()), g_r.GetHeight(), a.text, a.x0, a.y0, a.x1, a.y1);
        CHECK(!a.cut); CHECK(in);
        for (int j = 0; j < i; ++j) {
            const OskTextProbe& b = g_oskText[j];
            if (a.popup != b.popup) continue;       // la ventanita tapa lo de debajo a proposito
            const bool hit = a.x0 < b.x1 - 1 && b.x0 < a.x1 - 1 && a.y0 < b.y1 - 1 && b.y0 < a.y1 - 1;
            if (hit) printf("  pisado %s %dp: %s | %s\n", MLangCode(MGetLang()), g_r.GetHeight(), a.text, b.text);
            CHECK(!hit);
        }
    }
    if (shot) { char p[300]; sprintf(p, "%s\\%d_%s.bmp", g_shots, g_r.GetHeight(), shot); CHECK(ShotSave(p)); }
}

static void TestDraw() {
    static const int kSize[3][2] = { { 1280, 720 }, { 640, 480 }, { 848, 480 } };
    for (int m = 0; m < 3; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            const bool shots = g_shots && m < 2;
            char name[64];
            // Clave: oculta, con un aviso, y visible y larga.
            Open(Field(true, true, 8, 64, 64), l);
            Type(L"Casa-2026!"); g_k.Select(2, 3);
            sprintf(name, "%s_clave", MLangCode(l)); Draw(shots ? name : NULL);
            Hit(OSKK_SHOW);
            for (int i = 0; i < 80; ++i) Type(L"w");
            Draw(NULL);
            Open(Field(true, true, 8, 64, 64), l); Tap(OSKB_START);
            Draw(NULL);
            // Nombre de red: cada pagina, en minuscula y mayuscula.
            Open(Field(false, false, 1, 32, 32), l);
            Type(L"Red de Ñandú 5G");
            const int pages = g_k.PageCount();
            for (int p = 0; p < pages; ++p) {
                sprintf(name, "%s_pag%d", MLangCode(l), p); Draw(shots ? name : NULL);
                Tap(OSKB_L3); sprintf(name, "%s_pag%d_may", MLangCode(l), p); Draw(shots && p == 0 ? name : NULL); Tap(OSKB_L3); Tap(OSKB_L3);
                Tap(OSKB_RB);
            }
            // La ventanita de la pulsacion larga.
            Open(Field(false, false, 1, 32, 32), l);
            int r, c;
            if (l == ML_RU) Tap(OSKB_RB);
            CHECK(Find(OSKK_CHAR, L'e', r, c)); g_k.Select(r, c);
            for (int i = 0; i < 40; ++i) Frame(Pad(OSKB_A));
            CHECK(g_k.Popup());
            sprintf(name, "%s_acentos", MLangCode(l)); Draw(shots && l == ML_ES ? name : NULL);
        }
    }
    MSetLang(ML_EN);
}

int main(int argc, char** argv) {
    g_shots = argc > 2 ? argv[2] : NULL;
    TestLayouts();
    TestDeadKeys();
    TestLongPress();
    TestLimitsAndUtf8();
    TestPad();
    TestRepeatAndLoss();
    TestKeyboards();
    TestSecrets();
    TestDraw();
    g_r.Shutdown();
    return Finish("test_osk");
}
