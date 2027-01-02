// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../manager/i18n.h"
#include <stdio.h>
#include <string.h>

int main() {
    const char* const invertX[ML_COUNT] = {   // UTF-8 en octal
        "INVERT MOUSE X",   // EN
        "INVERTIR RAT\303\223N X",   // ES
        "INVERTER RATO X",   // PT
        "INVERSER AXE X",   // FR
        "\320\230\320\235\320\222\320\225\320\240\320\241\320\230\320\257 \320\234\320\253\320\250\320\230 X",   // RU
        "ODWR\303\223\304\206 O\305\232 X MYSZY",   // PL
        "MAUS-X INVERTIEREN",   // DE
        "\345\217\215\350\275\254\351\274\240\346\240\207 X \350\275\264",   // ZH
        "INVERTER MUS X",   // DA
    };
    const char* const mouseStick[ML_COUNT] = {   // UTF-8 en octal
        "MOUSE TO RIGHT STICK",   // EN
        "RAT\303\223N A STICK DERECHO",   // ES
        "RATO PARA ANAL\303\223GICO DIREITO",   // PT
        "SOURIS VERS STICK DROIT",   // FR
        "\320\234\320\253\320\250\320\254 \320\235\320\220 \320\237\320\240\320\220\320\222\320\253\320\231 \320\241\320\242\320\230\320\232",   // RU
        "MYSZ NA PRAWY DR\304\204\305\273EK",   // PL
        "MAUS AUF RECHTEN STICK",   // DE
        "\351\274\240\346\240\207\346\216\247\345\210\266\345\217\263\346\221\207\346\235\206",   // ZH
        "MUS TIL H\303\230JRE STICK",   // DA
    };
    int failures = 0;
    for (int lang = 0; lang < ML_COUNT; ++lang) {
        MSetLang(lang);
        const char* x = MText(MT_KBM_INVERT_X);
        const char* stick = MText(MT_KBM_MOUSE_TO_STICK);
        if (!x || strcmp(x, invertX[lang]) != 0) ++failures;
        if (!stick || strcmp(stick, mouseStick[lang]) != 0) ++failures;
    }
    printf("KBM Manager translations: %d failures\n", failures);
    return failures ? 1 : 0;
}
