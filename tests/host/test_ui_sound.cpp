// SPDX-License-Identifier: GPL-3.0-or-later
// Sonidos del Manager: los datos (extremos, picos, mezcla), que suena en cada caso y las voces.
#include "x12a_test.h"
#include "ui_sound.h"
#include "ui_sounds_data.h"
#include <stdlib.h>
#include <string.h>
#include <vector>

static UiSoundFrame Still() {
    UiSoundFrame f;
    memset(&f, 0, sizeof(f));
    f.online = true;
    return f;
}

// Deja pasar ms en cuadros de 16 y cuenta lo que suena.
struct Run {
    UiSoundPicker p;
    UiSoundFrame f;
    unsigned now;
    int count[UISND_COUNT];
    int total;
    Run(unsigned start = 1000u) : f(Still()), now(start), total(0) { memset(count, 0, sizeof(count)); }
    int Step(bool quiet = false) {
        int s[2] = { UISND_NONE, UISND_NONE };
        now += 16u;
        const int n = p.End(now, f, quiet, s);
        CHECK(n >= 0 && n <= 2);
        for (int i = 0; i < n; ++i) ++count[s[i]], ++total;
        return n == 0 ? UISND_NONE : s[n - 1];
    }
    void Wait(unsigned ms, bool quiet = false) { for (unsigned t = 0; t < ms; t += 16u) Step(quiet); }
    int Nav(int s) { p.Nav(s); return Step(); }
    void Clear() { memset(count, 0, sizeof(count)); total = 0; }
};

static void Data() {
    CHECK(sizeof(kUiPcm) / sizeof(kUiPcm[0]) == UISND_COUNT && kUiPcmRate == 24000u);
    const char* const names[UISND_COUNT] = { "move", "select", "back", "open", "close", "pair", "unpair", "wifi", "warn", "error" };
    std::vector<int> mix(48000, 0);
    int top[UISND_COUNT];
    for (int i = 0; i < UISND_COUNT; ++i) {
        const UiPcm& p = kUiPcm[i];
        CHECK(strcmp(p.name, names[i]) == 0 && p.samples > 1000u && p.samples < 24000u);
        std::vector<short> out(p.samples * 2u);
        UiSound_Double(p.data, p.samples, &out[0]);
        int peak = 0, step = 0;
        for (unsigned k = 0; k < out.size(); ++k) {
            peak = abs(out[k]) > peak ? abs(out[k]) : peak;
            if (k) step = abs(out[k] - out[k - 1]) > step ? abs(out[k] - out[k - 1]) : step;
        }
        top[i] = peak;
        CHECK(out[0] == 0 && abs(out[1]) < 8 && abs(out[out.size() - 1]) < 8 && abs(out[out.size() - 2]) < 8);
        CHECK(peak < 32768 * 3 / 10 && peak > 1500 && step < 1500);
    }
    CHECK(top[UISND_MOVE] < top[UISND_SELECT] * 6 / 10 && kUiPcm[UISND_MOVE].samples < 24u * 80u);
    // Lo peor a la vez, al 100 %: tres de boton y un aviso, con los picos alineados.
    CHECK(3 * top[UISND_SELECT] + top[UISND_ERROR] < 32768);

    // Un valor constante sigue constante lejos de los bordes, y no se desborda.
    short flat[64], up[128];
    for (int i = 0; i < 64; ++i) flat[i] = 32767;
    UiSound_Double(flat, 64u, up);
    for (int i = 20; i < 108; ++i) CHECK(up[i] >= 32766);
    for (int i = 0; i < 128; ++i) CHECK(up[i] >= 0);
    std::vector<short> cut(1000, 20000);
    UiSound_FadeCut(&cut[0], 1000u);
    CHECK(cut[999] == 0 && cut[759] == 20000 && cut[880] < 11000);
    UiSound_FadeCut(&cut[0], 1u);
    CHECK(cut[0] == 0);
}

static void Buttons() {
    Run r;
    CHECK(r.Step() == UISND_NONE);
    CHECK(r.Nav(UISND_MOVE) == UISND_MOVE && r.Step() == UISND_NONE);
    CHECK(r.Nav(UISND_SELECT) == UISND_SELECT && r.Nav(UISND_BACK) == UISND_BACK);
    r.p.Nav(UISND_MOVE); r.p.Nav(UISND_SELECT); r.p.Nav(UISND_MOVE);
    r.Clear();
    CHECK(r.Step() == UISND_SELECT && r.total == 1);
    r.f.screen = 4; CHECK(r.Nav(UISND_SELECT) == UISND_OPEN);
    r.f.screen = 1; CHECK(r.Nav(UISND_BACK) == UISND_CLOSE);
    r.f.screen = 2; CHECK(r.Step() == UISND_NONE);                  // cambia sola
    r.f.overlay = true; CHECK(r.Nav(UISND_SELECT) == UISND_OPEN);
    r.f.overlay = false; CHECK(r.Nav(UISND_SELECT) == UISND_SELECT);
    r.f.overlay = true; r.Step();
    r.f.overlay = false; CHECK(r.Nav(UISND_BACK) == UISND_CLOSE);
    // Un error que sale de pulsar un boton suena solo.
    r.Clear();
    r.p.Nav(UISND_SELECT); r.p.Notice(UISND_ERROR);
    CHECK(r.Step() == UISND_ERROR && r.total == 1);
    // El mismo aviso no se repite antes de su pausa; otro si suena.
    r.p.Notice(UISND_ERROR); CHECK(r.Step() == UISND_NONE);
    r.p.Notice(UISND_WARN); CHECK(r.Step() == UISND_WARN);
    r.Wait(1600u);
    r.p.Notice(UISND_NONE); CHECK(r.Step() == UISND_NONE);
    r.p.Notice(UISND_ERROR); CHECK(r.Step() == UISND_ERROR);
    // Reiniciando: ni botones ni avisos, y no quedan guardados para despues.
    r.Wait(1600u);
    r.p.Nav(UISND_SELECT); r.p.Notice(UISND_ERROR); CHECK(r.Step(true) == UISND_NONE && r.Step() == UISND_NONE);
}

static void Links(unsigned start) {
    Run r(start);
    r.f.links = 2;                          // ya estaba
    r.Wait(3000u);
    CHECK(r.total == 0);
    r.f.links = 3; r.Wait(100u); r.f.links = 2; r.Wait(1000u);
    CHECK(r.total == 0);                    // un parpadeo
    r.f.links = 3; r.Wait(5000u);
    CHECK(r.count[UISND_PAIR] == 1 && r.total == 1);
    r.f.links = 1; r.Wait(5000u);
    CHECK(r.count[UISND_UNPAIR] == 1 && r.total == 2);
    // El plugin se va y vuelve con otra cuenta: punto de partida nuevo.
    r.f.online = false; r.f.links = 0; r.Wait(5000u);
    r.f.online = true; r.Wait(1000u); r.f.links = 2; r.Wait(5000u);
    CHECK(r.total == 2);
    r.f.links = 3; r.Wait(1000u);
    CHECK(r.count[UISND_PAIR] == 2);
}

static void Wifi() {
    Run r;
    r.f.net = UINET_UP; r.Wait(500u);
    CHECK(r.total == 0);                    // ya estaba conectado al entrar
    r.f.net = UINET_DOWN; r.Wait(500u); r.f.net = UINET_UP; r.Wait(3000u);
    CHECK(r.count[UISND_WIFI] == 1 && r.total == 1);
    r.f.net = UINET_UNKNOWN; r.Wait(100u); r.f.net = UINET_UP; r.Wait(3000u);
    CHECK(r.total == 1);                    // salir y volver a entrar
    for (int i = 0; i < 5; ++i) { r.f.net = UINET_DOWN; r.Wait(2000u); r.f.net = UINET_FAILED; r.Wait(2000u); }
    CHECK(r.count[UISND_ERROR] == 1);       // los reintentos solos no insisten
    r.f.net = UINET_DOWN; r.Nav(UISND_SELECT); r.Wait(2000u); r.f.net = UINET_FAILED; r.Wait(2000u);
    CHECK(r.count[UISND_ERROR] == 2);
    r.f.net = UINET_UP; r.Wait(100u);
    CHECK(r.count[UISND_WIFI] == 2);
}

static void Tasks() {
    Run r;
    r.f.ready = 1u; r.f.failed = 2u; r.Wait(500u);
    CHECK(r.total == 0);                    // como estaba al abrir
    r.f.ready = 5u; r.Wait(3000u);
    CHECK(r.count[UISND_WARN] == 1 && r.total == 1);
    r.f.failed = 10u; r.Wait(3000u);
    CHECK(r.count[UISND_ERROR] == 1 && r.total == 2);
    r.f.ready = r.f.failed = 0u; r.Wait(3000u);
    CHECK(r.total == 2);
}

static void Voices(unsigned now) {
    UiSoundVoices v;
    CHECK(!v.AnyBusy(now));
    const int a = v.Take(UISND_MOVE, now, 70u), b = v.Take(UISND_MOVE, now + 1u, 70u);
    CHECK(a >= 0 && b >= 0 && a != b && a < UiSoundVoices::NAV && b < UiSoundVoices::NAV);
    CHECK(v.Take(UISND_MOVE, now + 2u, 70u) == -1);                 // dos movimientos como mucho
    const int c = v.Take(UISND_SELECT, now + 3u, 170u);
    CHECK(c >= 0 && c != a && c != b && v.Take(UISND_BACK, now + 4u, 170u) == -1);
    CHECK(v.Take(UISND_PAIR, now + 5u, 520u) == UiSoundVoices::NAV && v.Take(UISND_ERROR, now + 6u, 460u) == -1);
    CHECK(v.Take(UISND_MOVE, now + 89u, 70u) == -1 && v.Take(UISND_MOVE, now + 90u, 70u) == a);
    CHECK(v.AnyBusy(now + 500u) && !v.AnyBusy(now + 546u));
    CHECK(v.Take(UISND_ERROR, now + 546u, 460u) == UiSoundVoices::NAV);
}

static void Settings() {
    CHECK(UiSound_ValidVolume(-5) == 60 && UiSound_ValidVolume(0) == 60 && UiSound_ValidVolume(101) == 60 && UiSound_ValidVolume(10) == 10 && UiSound_ValidVolume(100) == 100);
    CHECK(UiSound_StepVolume(60, 1) == 70 && UiSound_StepVolume(60, -1) == 50 && UiSound_StepVolume(10, -1) == 10 && UiSound_StepVolume(100, 1) == 100);
    for (int v = 10; v <= 100; ++v) CHECK(UiSound_StepVolume(v, 1) >= 10 && UiSound_StepVolume(v, 1) <= 100 && UiSound_StepVolume(v, -1) % 10 == 0);
    // Los tres archivos de siempre conservan el nombre.
    CHECK(strcmp(UiSound_File(UISND_MOVE), "move.wav") == 0 && strcmp(UiSound_File(UISND_SELECT), "click.wav") == 0 && strcmp(UiSound_File(UISND_BACK), "back.wav") == 0);
    for (int i = 0; i < UISND_COUNT; ++i) for (int j = 0; j < i; ++j) CHECK(strcmp(UiSound_File(i), UiSound_File(j)) != 0);
    CHECK(UiSound_File(-1)[0] == '\0' && UiSound_File(UISND_COUNT)[0] == '\0');
    CHECK(UiSound_UserFallback(UISND_OPEN) == UISND_SELECT && UiSound_UserFallback(UISND_CLOSE) == UISND_BACK && UiSound_UserFallback(UISND_ERROR) == UISND_NONE);
}

int main() {
    Data();
    Buttons();
    Links(1000u);
    Links(0xFFFFF000u);         // el contador de la consola da la vuelta
    Wifi();
    Tasks();
    Voices(1000u);
    Voices(0xFFFFFFF0u);
    Settings();
    return Finish("test_ui_sound");
}
