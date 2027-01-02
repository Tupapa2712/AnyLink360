// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Ajuste unico de idioma: clave language= de config.ini. Lo leen y escriben el
// plugin (config_store.cpp) y el Manager (manager_installer.cpp) con esto, asi
// que el valor significa lo mismo en los dos. Se guarda siempre como numero:
//   0 EN (por defecto), 1 ES, 2 PT, 3 FR, 4 RU, 5 PL, 6 DE, 7 ZH, 8 DA.
// El Manager y el instalador hasta la 6.0 W8 escribian el codigo ("ES"), que el
// plugin no entendia: volvia a ingles y borraba la eleccion. Se sigue leyendo.

static const int LANG_SETTING_DEFAULT = 0;
static const int LANG_SETTING_COUNT = 9;

static inline bool LangSetting_IsEnd(const char* p) {
    while (*p == ' ' || *p == '\t') ++p;
    return *p == '\0' || *p == '\r' || *p == '\n' || *p == ';' || *p == '#';
}

// Indice del idioma, o -1 si el valor no vale (vacio, fuera de rango, texto).
static inline int LangSetting_Parse(const char* value) {
    static const char kCodes[LANG_SETTING_COUNT][3] = { "EN", "ES", "PT", "FR", "RU", "PL", "DE", "ZH", "DA" };
    if (!value) return -1;
    while (*value == ' ' || *value == '\t') ++value;
    if (*value >= '0' && *value <= '9') {
        int n = 0;
        for (; *value >= '0' && *value <= '9'; ++value) {
            if (n < 1000) n = n * 10 + (*value - '0');
        }
        return (n < LANG_SETTING_COUNT && LangSetting_IsEnd(value)) ? n : -1;
    }
    for (int i = 0; i < LANG_SETTING_COUNT; ++i) {
        if ((value[0] & ~0x20) == kCodes[i][0] && value[0] != '\0' &&
            (value[1] & ~0x20) == kCodes[i][1] && LangSetting_IsEnd(value + 2)) return i;
    }
    return -1;
}

// Lo mismo, con ingles para todo lo que no valga.
static inline int LangSetting_OrDefault(const char* value) {
    const int n = LangSetting_Parse(value);
    return n < 0 ? LANG_SETTING_DEFAULT : n;
}

// "language=N\n" listo para fusionar en config.ini.
static inline void LangSetting_FormatLine(int lang, char out[12]) {
    const char* key = "language=";
    int i = 0;
    for (; key[i]; ++i) out[i] = key[i];
    out[i++] = static_cast<char>('0' + ((lang >= 0 && lang < LANG_SETTING_COUNT) ? lang : LANG_SETTING_DEFAULT));
    out[i++] = '\n';
    out[i] = '\0';
}
