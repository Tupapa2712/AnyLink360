// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Dibujos de los mandos: cual toca a cada mando y que se enciende en el. Logica pura, sin
// D3D; la pintan pad_view.cpp y las pruebas. Las imagenes salen de manager/pads/*.svg con
// scripts/gen_pad_art.py.

#include "controller_layout.h"

enum PadArtId {     // mismo orden que ORDER en gen_pad_art.py
    PAD_ART_GENERIC = 0, PAD_ART_XBOX360, PAD_ART_XBOXONE, PAD_ART_PS3, PAD_ART_PS4, PAD_ART_PS5,
    PAD_ART_SWITCH_PRO, PAD_ART_JOYCON, PAD_ART_WIIMOTE, PAD_ART_NUNCHUK, PAD_ART_WII_CLASSIC,
    PAD_ART_WIIU_PRO, PAD_ART_GAMECUBE, PAD_ART_N64, PAD_ART_RETRO, PAD_ART_GUITAR, PAD_ART_DRUMS,
    PAD_ART_WHEEL, PAD_ART_FIGHTSTICK, PAD_ART_COUNT
};

enum PadArtCtl {    // mismo orden que CTL en gen_pad_art.py
    PAC_A = 0, PAC_B, PAC_X, PAC_Y, PAC_LB, PAC_RB, PAC_LT, PAC_RT, PAC_BACK, PAC_START, PAC_LS, PAC_RS,
    PAC_UP, PAC_DOWN, PAC_LEFT, PAC_RIGHT, PAC_GUIDE, PAC_CAPTURE, PAC_TOUCH,
    PAC_RS_UP, PAC_RS_DOWN, PAC_RS_LEFT, PAC_RS_RIGHT, PAC_CYMBAL_Y, PAC_CYMBAL_B, PAC_CYMBAL_G,
    PAC_CLUTCH, PAC_WHAMMY, PAC_WHEEL, PAC_COUNT
};

enum PadArtKind { PAD_ART_PART_LIGHT = 0, PAD_ART_PART_STICK, PAD_ART_PART_TURN };

static const int PAD_ART_W = 640;
static const int PAD_ART_H = 400;

struct PadArtPart {
    unsigned char ctl;      // PadArtCtl
    unsigned char kind;     // PadArtKind
    short x, y, w, h;       // sitio en el dibujo
    short u, v;             // sitio en el atlas
    unsigned long color;    // 0xRRGGBB al encenderse
    float cx, cy, travel;   // stick: centro y recorrido; pieza que gira: eje
};

struct PadArtBlob { const unsigned char* data; unsigned int size; };

struct PadArtSheet {
    const char* name;
    const PadArtPart* parts;
    int count;
    int atlasW, atlasH;
    PadArtBlob image[4];    // base y atlas, cada una color (JPEG) y transparencia (PNG)
};

struct PadArtDevice {
    unsigned short vid, pid;
    unsigned char brand, model, protocol;
    unsigned char hidClass;         // HidDevClass
    unsigned char nativeKind;       // NativeKind
    unsigned char nativeExt;        // WiiExtType
    unsigned char xinputSubtype;    // XINPUT_DEVSUBTYPE_* de los mandos de 360; 0 = no se sabe
};

struct PadArtState {
    unsigned int buttons;           // XINPUT_GAMEPAD_* y 0x0400 = guia
    unsigned char lt, rt;
    short lx, ly, rx, ry;
    unsigned int nativeButtons;     // NativeButton
    bool native;                    // mando de Wii o GameCube: se enciende lo que se pulsa de verdad
};

const PadArtSheet& PadArt_Sheet(PadArtId id);
PadArtId PadArt_ForDevice(const PadArtDevice& d);
PadArtId PadArt_ForLayout(PadDiagramLayout l);
const char* PadArt_Name(PadArtId id);     // marca y modelo; "" si es un tipo: usar PadScreen_ArtTitle
// Lo que lleva escrito en ese mando el boton de una entrada (PadTarget de boton o gatillo).
const char* PadArt_ButtonName(PadArtId id, int target);
// 0..1 por control. Palanca de tremolo: 0 en reposo.
void PadArt_Levels(PadArtId id, const PadArtState& st, float level[PAC_COUNT]);
// Control del dibujo que corresponde a una entrada de los .cfg (PadTarget); dx,dy hacia donde
// se mueve un stick (Y hacia abajo). -1 si ese dibujo no la tiene.
int PadArt_ControlForTarget(PadArtId id, int target, int& dx, int& dy);
const PadArtPart* PadArt_FindPart(const PadArtSheet& s, int ctl);
// Descomprime base (which 0) o atlas (1) a RGBA. Se libera con PadArt_Free. NULL si falla.
unsigned char* PadArt_Decode(const PadArtSheet& s, int which, int& w, int& h);
void PadArt_Free(unsigned char* p);
