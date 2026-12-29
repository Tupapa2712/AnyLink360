// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// "Plugins de la consola", dentro de Configuracion: lo que hay en cada slot del launch.ini o
// pploader.ini y desactivar o reactivar cualquiera, siempre con pregunta. No necesita el plugin:
// asi se puede reactivar AnyLink. Que se escribe y donde: manager/plugin_slots.h.

#include "i18n.h"
#include "pad_screen.h"
#include "plugin_slots.h"

enum PluginBadge { PLB_NONE = 0, PLB_LOADED, PLB_MISSING };

struct PluginView {
    int  order[kPluginSourceCount];      // inis encontrados (kPluginSources)
    int  files;
    int  at;                             // cual se ensena
    bool readable;
    bool rerun;                          // hay que repetir el exploit tras reiniciar
    int  count;
    PluginEntry entry[kPluginEntryMax];
    unsigned char badge[kPluginEntryMax];        // PluginBadge
    bool self[kPluginEntryMax];                  // es AnyLink, aunque lo renombraran
    const PluginRow* row[kPluginEntryMax];       // plugin conocido, o NULL
};

class PluginHost {
public:
    virtual ~PluginHost() {}
    virtual void Load(PluginView& v, int at) = 0;       // busca los inis y lee el numero 'at'
    virtual PluginSlotsResult Change(const PluginSource& ini, const PluginEntry& what, int* slot) = 0;
    virtual void Reboot() = 0;
};

class PluginScreen {
public:
    PluginScreen();
    void Open(PluginHost& host);
    bool Update(PluginHost& host, const PadKeys& k);    // cada cuadro; false: salir
    ManagerText Prompt(char button) const;
    void Draw(XboxClassicRenderer& r, const PadSkin& k, float x, float y, float w, float h) const;

private:
    void Load(PluginHost& host, int at);
    bool CanChange() const;
    const PluginSource& Ini() const { return kPluginSources[m_view.order[m_view.at]]; }
    PluginView  m_view;
    int         m_cursor;
    bool        m_ask, m_yes;
    bool        m_changed;      // guardado y sin reiniciar
    ManagerText m_note;         // por que no se pudo; MT_COUNT = nada
};
