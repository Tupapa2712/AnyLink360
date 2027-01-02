// SPDX-License-Identifier: GPL-3.0-or-later
// Distribuciones del teclado en pantalla (X3), hechas a partir de las disposiciones
// estandar de cada idioma (QWERTY, AZERTY, QWERTZ, QWERTY polaco y JCUKEN ruso).
// Archivo en UTF-8 con BOM: el compilador de Xbox lo necesita para los L"".
// Son datos, no textos de pantalla: por eso no estan en un .cpp ni en i18n.
#pragma once

static const int kOskCharRows = 4;

// En la pagina de letras estos cinco signos son teclas muertas.
static const wchar_t* const kOskDeadMarks = L"´¨`^~";

// Una fila por linea de teclas, como mucho 12. Orden de ManagerLang: EN ES PT FR RU PL DE ZH (letras latinas: no hay
// conversion de pinyin) DA.
static const wchar_t* const kOskLetters[9][kOskCharRows] = {
    { L"1234567890",   L"qwertyuiop",   L"asdfghjkl@",   L"zxcvbnm,.-_" },
    { L"1234567890",   L"qwertyuiop´",  L"asdfghjklñ¨",  L"zxcvbnm,.-_" },
    { L"1234567890",   L"qwertyuiop´`", L"asdfghjklç~^", L"zxcvbnm,.-_" },
    { L"1234567890",   L"azertyuiop^¨", L"qsdfghjklmù",  L"wxcvbn,'éèàç" },
    { L"1234567890-.", L"йцукенгшщзхъ", L"фывапролджэё", L"ячсмитьбю," },
    { L"1234567890.-", L"qwertyuiopęó", L"asdfghjkląśł", L"zxcvbnmżźćń," },
    { L"1234567890ß",  L"qwertzuiopü",  L"asdfghjklöä",  L"yxcvbnm,.-_" },
    { L"1234567890",   L"qwertyuiop",   L"asdfghjkl@",   L"zxcvbnm,.-_" },
    { L"1234567890",   L"qwertyuiopå",  L"asdfghjklæø",  L"zxcvbnm,.-_" }
};

// Los 32 signos ASCII, mas las cifras.
static const wchar_t* const kOskSymbols[kOskCharRows] = {
    L"1234567890", L"!@#$%&*()-", L"_+=/\\|<>[]", L"{}^~`'\":;?,."
};

static const wchar_t* const kOskAccents[kOskCharRows] = {
    L"áàâãäéèêëíìî", L"ïóòôõöúùûüñç", L"ßąćęłńśźżý", L"¿¡«»°"
};

// Pulsacion larga: la letra y sus formas. La primera es la de partida.
static const wchar_t* const kOskVariants[] = {
    L"aáàâãäąåæ", L"cçć", L"eéèêëę", L"iíìîï", L"lł", L"nñń", L"oóòôõöø", L"sśß",
    L"uúùûü", L"yý", L"zźż", L"её", L"ьъ"
};

// Tecla muerta + letra = letra con marca.
static const wchar_t* const kOskDeadFrom[5] = { L"aeiouycnsz", L"aeiouy", L"aeiou", L"aeiou", L"ano" };
static const wchar_t* const kOskDeadTo[5]   = { L"áéíóúýćńśź", L"äëïöüÿ", L"àèìòù", L"âêîôû", L"ãñõ" };

// Etiqueta de la tecla de pagina segun la pagina a la que lleva.
static const char* const kOskPageLabel[4] = { "ABC", "ABC", "123", "\xC3\x81\xC3\x89\xC3\x8D" };
static const char* const kOskPageLabelCyrillic = "\xD0\x90\xD0\x91\xD0\x92";

// Teclado USB ruso: lo que da cada tecla de la A a la Z de un teclado fisico.
static const wchar_t* const kOskUsbCyrillic = L"фисвуапршолдьтщзйкыегмцчня";
// Y las teclas de signos: [ ] ; ' , . `
static const wchar_t* const kOskUsbCyrillicMarks = L"хъжэбюё";

// Teclado polaco: AltGr + letra.
static const wchar_t* const kOskPolishBase  = L"acelnosxz";
static const wchar_t* const kOskPolishAltGr = L"ąćęłńóśźż";
