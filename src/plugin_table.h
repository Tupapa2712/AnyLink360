// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Tabla unica de plugins de terceros. La usan el plugin (compat.cpp), el Manager
// (launch_ini_editor.h) y las pruebas. El instalador de PC lleva una copia entre las
// marcas PLUGIN_TABLE de AnyLink360Installer.cs: test_plugin_table falla si difieren.
// De donde sale cada fila: docs\VARIANTES.md, apartado 9.

#include <stddef.h>

enum PluginMatch {
    PM_SUB = 0,     // el patron aparece en cualquier parte de la ruta
    PM_FILE         // nombre de archivo exacto
};

enum PluginAction {
    PA_REMOVE = 0,  // choca: se puede quitar del ini, con permiso del usuario
    PA_WARN,        // choca o puede chocar: solo se avisa
    PA_YIELD,       // AnyLink mira antes sus ganchos: encadena si es seguro y si no, cede
    PA_COEXIST      // funcionan juntos
};

enum PluginTouch {
    PT_USB = 1, PT_BT = 2, PT_PAD = 4, PT_GUIDE = 8, PT_NET = 16, PT_AUDIO = 32,
    PT_KERNEL = 64, PT_MEMORY = 128     // PT_MEMORY: misma direccion de carga que AnyLink
};

struct PluginRow {
    const char*   pattern;   // en minusculas
    unsigned char match;
    unsigned char action;
    unsigned char touches;
    const char*   label;
};

// Gana la primera fila que coincide.
extern const __declspec(selectany) PluginRow kPluginRows[] = {
    { "blue360",         PM_SUB,  PA_REMOVE,  PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360" },
    { "bt360",           PM_SUB,  PA_REMOVE,  PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360" },
    { "bt_plugin",       PM_SUB,  PA_REMOVE,  PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360" },
    { "xbox360bt",       PM_SUB,  PA_REMOVE,  PT_USB | PT_BT | PT_PAD | PT_AUDIO, "Blue360/BT360" },
    { "usbdsecpatch",    PM_SUB,  PA_REMOVE,  PT_KERNEL,                          "UsbdSecPatch" },
    { "xinputcapspatch", PM_SUB,  PA_REMOVE,  PT_KERNEL,                          "XInputCapsPatch" },
    { "hiddriver",       PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD,                    "hiddriver360" },
    { "hid_filter",      PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD,                    "USB HID" },
    { "hidfilter",       PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD,                    "USB HID" },
    { "usbhid",          PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD,                    "USB HID" },
    { "xboxhid",         PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD,                    "USB HID" },
    { "x360remap",       PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD | PT_KERNEL,        "X360Remap" },
    { "netusb360",       PM_SUB,  PA_REMOVE,  PT_USB | PT_NET,                    "NetUsb360" },
    { "usbnet360",       PM_SUB,  PA_REMOVE,  PT_USB | PT_NET,                    "NetUsb360" },
    { "cusbenet",        PM_SUB,  PA_REMOVE,  PT_USB | PT_NET,                    "CUsbEnet" },
    { "usbenet",         PM_SUB,  PA_REMOVE,  PT_USB | PT_NET,                    "CUsbEnet" },
    { "ampjack",         PM_SUB,  PA_REMOVE,  PT_USB | PT_PAD | PT_AUDIO,         "AmpJack" },
    { "xw.xex",          PM_FILE, PA_REMOVE,  PT_USB | PT_PAD | PT_AUDIO,         "AmpJack" },
    { "xw1.xex",         PM_FILE, PA_REMOVE,  PT_USB | PT_PAD | PT_AUDIO,         "AmpJack" },
    { "xa.xex",          PM_FILE, PA_REMOVE,  PT_USB | PT_PAD | PT_AUDIO,         "AmpJack" },
    { "usb_audio",       PM_SUB,  PA_REMOVE,  PT_USB | PT_AUDIO,                  "USB Audio" },
    { "usbaudio",        PM_SUB,  PA_REMOVE,  PT_USB | PT_AUDIO,                  "USB Audio" },
    { "xbaudio",         PM_SUB,  PA_REMOVE,  PT_USB | PT_AUDIO,                  "USB Audio" },
    { "wirelessinput360", PM_SUB, PA_WARN,    PT_PAD,                             "WirelessInput360" },
    { "inputbridge",     PM_SUB,  PA_WARN,    PT_PAD,                             "Omni360 Input Bridge" },
    { "godstixtools",    PM_SUB,  PA_WARN,    PT_MEMORY,                          "GodStixTools" },
    { "omni360guide",    PM_SUB,  PA_YIELD,   PT_GUIDE,                           "Omni360 Guide" },
    { "guia360",         PM_SUB,  PA_YIELD,   PT_GUIDE,                           "Series360 guia360" },
    { "nexusplugin",     PM_SUB,  PA_YIELD,   PT_GUIDE,                           "NexusPlugin" },
    { "hidmouse",        PM_SUB,  PA_YIELD,   PT_USB,                             "hidmouse" },
    { "nexuslink",       PM_SUB,  PA_COEXIST, PT_NET,                             "NexusLink" },
    { "gsnetiso",        PM_SUB,  PA_COEXIST, PT_NET,                             "GsNetIso" }
};
static const size_t kPluginRowCount = sizeof(kPluginRows) / sizeof(kPluginRows[0]);

inline char PluginTable_Lower(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// Donde aparece el patron (en minusculas) a partir de text; NULL si no esta.
inline const char* PluginTable_Find(const char* text, const char* pattern) {
    for (; *text; ++text) {
        size_t i = 0;
        while (pattern[i] && PluginTable_Lower(text[i]) == pattern[i]) ++i;
        if (!pattern[i]) return text;
    }
    return NULL;
}

// Ruta de un pluginN, nombre de archivo o nombre interno del XEX. NULL: no se conoce, o
// es el propio AnyLink.
inline const PluginRow* PluginTable_Lookup(const char* value) {
    if (!value || !value[0] || PluginTable_Find(value, "anylink360")) return NULL;
    for (size_t r = 0; r < kPluginRowCount; ++r) {
        const PluginRow& row = kPluginRows[r];
        const char* at = value;
        while ((at = PluginTable_Find(at, row.pattern)) != NULL) {
            if (row.match == PM_SUB) return &row;
            size_t n = 0;
            while (row.pattern[n]) ++n;
            const char before = (at == value) ? '\\' : at[-1];
            const char after = at[n];
            const bool starts = before == '\\' || before == '/' || before == ':' || before == ' ' ||
                                before == '\t' || before == '"' || before == '=';
            const bool ends = after == '\0' || after == ' ' || after == '\t' || after == '"' ||
                              after == ';' || after == '\r' || after == '\n';
            if (starts && ends) return &row;
            ++at;
        }
    }
    return NULL;
}
