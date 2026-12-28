// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// "Reiniciar dispositivos", dentro de Configuracion: todos o uno, siempre con pregunta. Quien
// lo hace es el plugin (src/dev_restart.h); aqui solo se pide y se mira como va.

#include "i18n.h"
#include "pad_screen.h"

class DeviceHost {
public:
    virtual ~DeviceHost() {}
    virtual unsigned long Restart(unsigned long op, unsigned long arg) = 0;    // AnyLink360_DevRestart
    virtual unsigned PadKinds() = 0;    // 1 << DevKind de lo que lleva el mando en uso; 0 = la consola
};

class DeviceScreen {
public:
    DeviceScreen() : m_state(0ul), m_cursor(0), m_ask(false), m_yes(false), m_pad(false) {}
    bool Open(DeviceHost& host);                        // false: el plugin no lo tiene
    bool Update(DeviceHost& host, const PadKeys& k);    // cada cuadro; false: salir
    ManagerText Prompt(char button) const;
    void Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const;

private:
    enum { kRows = 6 };
    static unsigned Mask(int row);
    static const char* Name(int row);
    unsigned Outcome(int row) const;
    unsigned long m_state;
    int  m_cursor;
    bool m_ask, m_yes, m_pad;
};
