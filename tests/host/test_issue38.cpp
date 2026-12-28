// SPDX-License-Identifier: GPL-3.0-or-later
// #38: bateria del Flydigi y recorrido del descriptor que usa la reoferta del audio.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "flydigi_proto.h"
#include "usb_cfg_walk.h"

static int g_checks = 0, g_fails = 0;
static void ck(bool ok, const char* what) {
    ++g_checks;
    if (!ok) { ++g_fails; printf("  FALLO %s\n", what); }
}

// C-Media tipico: control 01/01, altavoz 01/02 (alt 0 y 1), microfono y HID.
static const unsigned char kDac[] = {
    9, 2, 0, 0, 4, 1, 0, 0x80, 50,
    9, 4, 0, 0, 0, 1, 1, 0, 0,
    9, 0x24, 1, 0, 1, 9, 0, 1, 1,
    9, 4, 1, 0, 0, 1, 2, 0, 0,
    9, 4, 1, 1, 1, 1, 2, 0, 0,
    9, 5, 1, 9, 200, 0, 1, 0, 0,
    9, 4, 3, 0, 1, 3, 0, 0, 0,
    7, 5, 0x87, 3, 4, 0, 2
};

int main() {
    unsigned char r[32];
    memset(r, 0, sizeof(r));
    r[0] = 4; r[11] = 106; r[15] = 0xEC;
    ck(FlydigiInfo::IsReply(r, 32) && FlydigiInfo::IsReply(r, 16), "respuesta");
    ck(!FlydigiInfo::IsReply(r, 15) && !FlydigiInfo::IsReply(NULL, 32), "corta");
    r[1] = 0xFE; ck(!FlydigiInfo::IsReply(r, 32), "un informe de entrada no es respuesta");
    r[1] = 0; r[0] = 5; ck(!FlydigiInfo::IsReply(r, 32), "otro informe");
    ck(FlydigiInfo::Percent(98) == 0 && FlydigiInfo::Percent(114) == 100 && FlydigiInfo::Percent(106) == 50, "escala");
    ck(FlydigiInfo::Percent(0) == 0xFF && FlydigiInfo::Percent(4) == 0xFF && FlydigiInfo::Percent(255) == 0xFF, "fuera de escala");
    int prev = 0;
    for (int i = 90; i <= 126; ++i) { const int p = FlydigiInfo::Percent((unsigned char)i); ck(p >= prev && p <= 100, "crece"); prev = p; }

    const unsigned n = sizeof(kDac);
    ck(UsbCfgWalk::IsColdAudio(kDac, n), "DAC con HID");
    ck(!UsbCfgWalk::IsColdAudio(kDac, 27), "solo control de audio");
    ck(UsbCfgWalk::Has(kDac, n, 3, 0, 0) && !UsbCfgWalk::Has(kDac, n, 0xFF, 0x5D, 1), "Has");
    ck(!UsbCfgWalk::IsColdAudio(NULL, n) && !UsbCfgWalk::IsColdAudio(kDac, 0), "vacio");
    static const unsigned char kBad[] = { 0x08, 0xE0 };
    for (int i = 0; i < 2; ++i) {
        unsigned char c[sizeof(kDac)];
        memcpy(c, kDac, n);
        c[n - 7 - 9 + 5] = kBad[i];
        ck(!UsbCfgWalk::IsColdAudio(c, n), "con almacenamiento o Bluetooth no se toca");
    }
    // Basura: nunca se lee fuera (el bloque termina justo en len).
    srand(38);
    for (int t = 0; t < 200000; ++t) {
        const unsigned len = 1u + rand() % 64;
        unsigned char* m = static_cast<unsigned char*>(malloc(len));
        for (unsigned i = 0; i < len; ++i) m[i] = (unsigned char)((rand() % 3) ? rand() % 12 : rand());
        unsigned off = 0, laps = 0;
        const unsigned char* d;
        while ((d = UsbCfgWalk::Next(m, len, off)) != NULL) {
            if (d < m || d + 9 > m + len || ++laps > 64) { ck(false, "fuera del descriptor"); break; }
        }
        free(m);
    }
    ck(true, "basura");
    printf("test_issue38: %d checks, %d fallos\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
