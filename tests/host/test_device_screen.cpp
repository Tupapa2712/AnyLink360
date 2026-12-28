// SPDX-License-Identifier: GPL-3.0-or-later
// Pantalla "Reiniciar dispositivos" (X10): siempre pregunta, avisa del mando en uso, no repite
// mientras dura y todo cabe en los 7 idiomas a 1280x720 y 640x480. Con un argumento guarda
// ahi las capturas.
#include "wizard_shot.h"
#include "device_screen.h"
#include "../../src/anylink_ipc.h"
#include "../../src/dev_restart.h"

class FakeDevices : public DeviceHost {
public:
    unsigned long state, asked;
    unsigned pad;
    int starts;
    FakeDevices() : state(0x80000000ul), asked(0), pad(0), starts(0) {}
    virtual unsigned long Restart(unsigned long op, unsigned long arg) {
        if (op == ANYLINK_DEV_START) { ++starts; asked = arg; state |= 0x40000000ul; }
        return state;
    }
    virtual unsigned PadKinds() { return pad; }
};

static DeviceScreen g_s;
static FakeDevices g_h;
static ManagerText Foot(char b) { return g_s.Prompt(b); }
struct Paint { void operator()(float x, float y, float w, float h) const { g_s.Draw(g_r, kSkin, x, y, w, h); } };
static bool Press(char b) {
    PadKeys k = { b == 'u', b == 'd', b == 'l', b == 'r', b == 'a', b == 'b', b == 'x', false };
    return g_s.Update(g_h, k);
}
static void Pick(int row) { for (int i = 0; i < row; ++i) Press('d'); }

int main(int argc, char** argv) {
    if (argc > 2) g_shots = argv[2];
    g_shotAll = true;
    CHECK(g_s.Open(g_h) && Foot('A') == MT_PROMPT_SELECT && Foot('B') == MT_PROMPT_BACK);
    Press('a'); CHECK(g_h.starts == 0);
    Press('a'); CHECK(g_h.starts == 0);                         // empieza en No
    Press('a'); CHECK(Press('b') && g_h.starts == 0);           // B vuelve a la lista, no sale
    Press('a'); Press('d'); Press('a');
    CHECK(g_h.starts == 1 && g_h.asked == DK_ALL && Foot('A') == MT_COUNT);
    Press('a'); Press('d'); Press('a'); Press('a');
    CHECK(g_h.starts == 1);                                     // en marcha: no hay segunda peticion
    CHECK(!Press('b'));                                         // y se puede salir
    static const unsigned kMask[6] = { DK_ALL, 1u << DK_BT, 1u << DK_ETH, 1u << DK_WIFI, 1u << DK_AUDIO, 1u << DK_HID };
    for (int i = 0; i < 6; ++i) {
        g_h.state = 0x80000000ul;
        g_s.Open(g_h); Pick(i); Press('a'); Press('u'); Press('a');
        CHECK(g_h.asked == kMask[i] && g_h.starts == 2 + i);
    }
    for (unsigned long b = DEV_BLOCK_CLOUD; b <= DEV_BLOCK_BOOT; ++b) {
        g_h.state = 0x80000000ul | (b << 20);
        CHECK(g_s.Open(g_h) && Foot('A') == MT_COUNT);
        Press('a'); Press('d'); Press('a');
        CHECK(g_h.starts == 7);
    }
    g_h.state = 0ul;
    CHECK(!g_s.Open(g_h) && Press('a') && !Press('b') && g_h.starts == 7);     // plugin anterior o que ya no esta

    struct Case { const char* name; unsigned long state; unsigned pad; int row; bool ask; };
    static const Case kCases[10] = {
        { "reinicio_lista", 0x80000000ul, 0u, 0, false }, { "reinicio_pregunta", 0x80000000ul, 0u, 0, true },
        { "reinicio_mando", 0x80000000ul, 1u << DK_BT, 1, true }, { "reinicio_en_marcha", 0xC0011123ul, 0u, 0, false },
        { "reinicio_listo", 0x80032323ul, 0u, 2, false }, { "reinicio_sin_respuesta", 0x80053425ul, 0u, 1, false },
        { "reinicio_compartido", 0x80004222ul, 0u, 5, false }, { "reinicio_nube", 0x80100000ul, 0u, 0, false },
        { "reinicio_copia", 0x80200000ul, 0u, 0, false }, { "reinicio_arranque", 0x80300000ul, 0u, 0, false } };
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(g_r, kSize[m][0], kSize[m][1]));
        for (int l = 0; l < ML_COUNT; ++l) {
            MSetLang(l);
            for (int i = 0; i < 10; ++i) {
                g_h.state = kCases[i].state; g_h.pad = kCases[i].pad;
                g_s.Open(g_h); Pick(kCases[i].row);
                if (kCases[i].ask) Press('a');
                Frame(kCases[i].name, MT_DV_TITLE, Paint(), Foot);
            }
        }
    }
    g_r.Shutdown();
    return Finish("test_device_screen");
}
