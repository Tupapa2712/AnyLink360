// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Politica pura de aislamiento de AmpJack xw (re-oferta USBD de nodos no
// reconocidos). xw SOLO puede considerar/re-ofrecer hardware Microsoft
// (VID 0x045E) y nunca mientras haya actividad BT/Ethernet en curso.
#include <stdint.h>

static const uint16_t BT_XW_MICROSOFT_VID = 0x045Eu;

struct BtXwRescanPolicy {
    static bool IsMicrosoftVid(uint16_t vid) {
        return vid == BT_XW_MICROSOFT_VID;
    }

    static bool IsExcludedClass(uint8_t devClass) {
        // Nunca storage (08), hub (09), BT (E0), audio (01) ni HID (03).
        return devClass == 0x08u || devClass == 0x09u || devClass == 0xE0u ||
               devClass == 0x01u || devClass == 0x03u;
    }

    static bool ShouldConsiderUnrecognized(uint16_t vid, uint8_t devClass) {
        return IsMicrosoftVid(vid) && !IsExcludedClass(devClass);
    }

    // Si no hay un 0x045E real esperando o hay actividad BT/ENET en curso,
    // xw debe permanecer 100% pasivo y no llamar a rescan/reset USBD.
    static bool MayReofferUsbd(bool btColdOrRecoverActive, bool enetColdActive,
                               bool btManagedActive, bool enetManagedActive) {
        return !(btColdOrRecoverActive || enetColdActive ||
                 btManagedActive || enetManagedActive);
    }
};
