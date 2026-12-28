// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Lo que instalaron versiones sin registro (hasta la 6.0 X0) y la actual ya no usa. Se borra
// solo si el contenido es exactamente el que se repartio (hash sacado de git y de dist\), o si
// es un temporal nuestro con nombre fijo. installer\src\SetInstaller.cs lleva la misma lista.
// Rutas dentro de la unidad de AnyLink. En "dir": A = Apps\AnyLink 360, M = Apps\AnyLink 360
// Manager, P = carpeta del plugin, G = Data\GameData\FFFF3601_00000000 de Aurora: esa carpeta
// la creaba AnyLink con un numero inventado y Aurora no la lee nunca.

#include <string.h>

struct LegacyFile { char dir; const char* name; const char* sha; };   // sha NULL = temporal nuestro

static const LegacyFile kLegacyFiles[] = {
    { 'A', "firmware\\rtl8192ee_fw.bin", "40b7a23507f4190758bc616e0293c4e5bae43a8216a89f79272a654018b8e430" },
    { 'A', "firmware\\rtl8192eu_fw.bin", "7dcaafe1ff55322f04c100780d05f99bba434a4d584288ae10bfcc41ad52adf8" },
    { 'A', "firmware\\firmware.pack.tmp", NULL },
    { 'A', "firmware\\pack_manifest.tmp", NULL },
    { 'A', "assets_pack.tmp", NULL },
    { 'M', "AnyLink360_Manager_update.xex", NULL },
    { 'M', "AnyLink360_update.ini", NULL },
    { 'P', "AnyLink360_update.xex", NULL },
    { 'P', "AnyLink360.xex.dl", NULL },
    { 'G', "BKFFFF3601.asset", "a5f157e2b696633c96ffcfcae6b2101fa55f7bee2f01fce022361f0782ad3f99" },
    { 'G', "BKFFFF3601.asset", "e280487cdb08c3a424929bfb4c445c8572a1dab57181cd6b6c8cec2b979e4800" },
    { 'G', "BKFFFF3601.asset", "aadbf9144c13eb6c54ffcf6e4f739e2627101649ab9bf22ed17dd8c3071c09d1" },
    { 'G', "BKFFFF3601.asset", "f2920fbdc39ec4bfb7a710e1d6655dd41834bede44d60784e92877d158e1d96b" },
    { 'G', "BKFFFF3601.asset", "b401373ab8a75524a87e0b6220384f96761df95999ca467fd094850b256e27d2" },
    { 'G', "GCFFFF3601.asset", "dad95e9c51e30299183d9c68163ee7fe36500c9b30e55c9d5b50cfd397d096ce" },
    { 'G', "GCFFFF3601.asset", "8010ecffa890124c51ae494c4651df7504b20663cbce1d6c804108599ae48ad0" },
    { 'G', "GCFFFF3601.asset", "749f341b5acd2f763017582fa8725ebf9439ac42e99b26d47e54322cfc7ba6bd" },
    { 'G', "GCFFFF3601.asset", "e5a92befa28e82c52b0ef27ea00939c9168c531030dc1a7ab6b0312929b6fcbd" },
    { 'G', "GCFFFF3601.asset", "5b4c21445a1d082f625a1dd6e6c3d98f1bd845848926aee0e54f0644de2480af" },
    { 'G', "GLFFFF3601.asset", "20db04f8d093e1497f432fcc71bac848191bb5e60dec0f2d768863d237f9a00b" },
    { 'G', "GLFFFF3601.asset", "4af3d8e89f95e707459d3c288d5be19a2201d2fe9cad344083ea16fac0a39614" },
    { 'G', "GLFFFF3601.asset", "a49258da160274810dbb653d22666d9e511c3fbc9ef9e12e26b00362b492d9ee" },
    { 'G', "GLFFFF3601.asset", "8c710bcc174a9933d067e19ed0f4341605c8ac37786d1ca027b418db8d347e12" },
    { 'G', "GLFFFF3601.asset", "077c4bf31561cdf66f0228ec0b3031bb0ecbac30d7bcd65360396944e655f980" }
};
static const int kLegacyFileCount = sizeof(kLegacyFiles) / sizeof(kLegacyFiles[0]);

// xw.presets de fabrica: si el que hay no es uno de estos lo cambio el usuario y se queda.
static const char kFactoryPresetsSha[] = "59da5a0cba3afb7167c6d55e3d90a38e3fc2572d9c183f1607ae112d8e90b8ac";
