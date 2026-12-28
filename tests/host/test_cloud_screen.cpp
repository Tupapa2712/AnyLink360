// SPDX-License-Identifier: GPL-3.0-or-later
// Pantalla del modo Cloud (X9A): lo que hace cada boton contra un plugin simulado y que todo
// cabe en los 7 idiomas a 1280x720 y 640x480. Con un argumento guarda ahi las capturas.
#include "wizard_shot.h"
#include "cloud_screen.h"
#include "../../src/anylink_ipc.h"
#include "../../src/boot_profile.h"

class FakeCloud : public CloudHost {
public:
    unsigned long mode, test, boot;     // boot: bits 4 a 8 tal cual
    bool alive;
    int reboots, failed;
    FakeCloud() : mode(0), test(0), boot(0), alive(true), reboots(0), failed(0) {}
    virtual unsigned long Cloud(unsigned long op, unsigned long arg) {
        if (!alive) return 0ul;
        if (op == ANYLINK_CLOUD_MODE) mode = arg;
        if (op == ANYLINK_CLOUD_TEST) test = arg;
        return 0x80000000ul | mode | (test << 2) | boot;
    }
    virtual void Reboot() { ++reboots; }
    virtual void Failed() { ++failed; }
};

static CloudScreen g_s;
static FakeCloud g_h;
static ManagerText Foot(char b) { return g_s.Prompt(b); }
struct Paint { void operator()(float x, float y, float w, float h) const {
    g_s.Draw(g_r, kSkin, x, y, w, h);
} };
static bool Press(char b) {
    PadKeys k = { b == 'u', b == 'd', b == 'l', b == 'r', b == 'a', b == 'b', b == 'x', false };
    return g_s.Update(g_h, k);
}

int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    g_shotAll = true;
    CHECK(g_s.Open(g_h) && Foot('X') == MT_COUNT);
    Press('d');
    Press('a');                                         // apagado: la prueba no esta, sigue en el modo
    CHECK(g_h.mode == CLOUD_MODE_ONCE && g_h.test == 0ul && Foot('X') == MT_INST_REBOOT);
    Press('r');
    CHECK(g_h.mode == CLOUD_MODE_ON);
    Press('r');
    CHECK(g_h.mode == CLOUD_MODE_OFF && Foot('X') == MT_COUNT);
    Press('l');
    CHECK(g_h.mode == CLOUD_MODE_ON);
    Press('l');
    CHECK(g_h.mode == CLOUD_MODE_ONCE);
    Press('d');
    Press('l');
    CHECK(g_h.test == CLOUD_TEST_GUIDE && g_h.mode == CLOUD_MODE_ONCE);
    Press('a');
    CHECK(g_h.test == CLOUD_TEST_NONE);
    Press('x');
    CHECK(g_h.reboots == 1);
    g_h.alive = false;
    CHECK(Press('a') && g_h.failed == 1);
    CHECK(!Press('b') && !g_s.Open(g_h));               // plugin anterior: se queda el interruptor
    // Arranque de una vez ya gastado: el ajuste vuelve a apagado y el arranque sigue siendo Cloud.
    CHECK(CloudScreen::Pending(0x80000010ul) && !CloudScreen::Pending(0x80000011ul) && !CloudScreen::Pending(0x80000000ul));
    CHECK(CloudScreen::Pending(0x80000015ul) && !CloudScreen::Pending(0x80000035ul));

    struct Case { const char* name; unsigned long mode, test, boot; bool second; };
    static const Case kCases[5] = {
        { "nube_apagado", CLOUD_MODE_OFF, 0ul, 0ul, false }, { "nube_una_vez", CLOUD_MODE_ONCE, 0ul, 0ul, false },
        { "nube_siempre", CLOUD_MODE_ON, 0ul, 0x10ul, false }, { "nube_prueba", CLOUD_MODE_ONCE, CLOUD_TEST_KERNEL, 0ul, true },
        { "nube_prueba_en_marcha", CLOUD_MODE_ON, CLOUD_TEST_GUIDE, 0x70ul, true } };
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            for (int i = 0; i < 5; ++i) {
                g_h.alive = true;
                g_h.mode = i == 1 || i == 3 ? static_cast<unsigned long>(CLOUD_MODE_OFF) : kCases[i].mode;
                g_h.test = kCases[i].test; g_h.boot = kCases[i].boot;
                CHECK(g_s.Open(g_h));
                if (i == 1 || i == 3) Press('a');       // con cambios: sale la X de reiniciar
                if (kCases[i].second) Press('d');
                CHECK(g_h.mode == kCases[i].mode);
                Frame(kCases[i].name, MT_CLOUD_MODE_LABEL, Paint(), Foot);
            }
        }
    }
    g_r.Shutdown();
    return Finish("test_cloud_screen");
}
