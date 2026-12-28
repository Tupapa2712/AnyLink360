// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Pantalla del modo Cloud, dentro de Configuracion: cuando se usa (nunca, una vez, siempre),
// que se pierde y la prueba de una sola pieza. Habla con el plugin a traves de CloudHost.

#include "i18n.h"
#include "pad_screen.h"

class CloudHost {
public:
    virtual ~CloudHost() {}
    virtual unsigned long Cloud(unsigned long op, unsigned long arg) = 0;   // AnyLink360_Cloud
    virtual void Reboot() = 0;
    virtual void Failed() = 0;      // el plugin no contesta
};

class CloudScreen {
public:
    CloudScreen() : m_state(0ul), m_opened(0ul), m_cursor(0) {}
    bool Open(CloudHost& host);                         // false: el plugin no la tiene
    bool Update(CloudHost& host, const PadKeys& k);     // false: salir
    ManagerText Prompt(char button) const;
    void Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const;
    static ManagerText ModeText(unsigned long state);
    // Lo guardado no es lo que hay en marcha.
    static bool Pending(unsigned long state);

private:
    unsigned long m_state;
    unsigned long m_opened;     // al entrar, para saber si hubo cambios
    int           m_cursor;     // 0 modo, 1 prueba
};
