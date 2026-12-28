// SPDX-License-Identifier: GPL-3.0-or-later
#include "pad_art.h"
#include "hid_device_class_policy.h"
#include "native_pad.h"
#include "pad_map.h"
#include "pad_art_data.h"
#include "stb_image.h"

#include <string.h>

const PadArtSheet& PadArt_Sheet(PadArtId id) {
    return kPadArtSheets[id >= 0 && id < PAD_ART_COUNT ? id : PAD_ART_GENERIC];
}

const char* PadArt_Name(PadArtId id) {
    static const char* const k[PAD_ART_COUNT] = {
        "", "XBOX 360", "XBOX ONE / SERIES", "PLAYSTATION 1-3", "PLAYSTATION 4", "PLAYSTATION 5",
        "SWITCH PRO", "JOY-CON", "WII REMOTE", "WII REMOTE + NUNCHUK", "WII CLASSIC", "WII U PRO", "GAMECUBE",
        "NINTENDO 64", "8BITDO / RETRO", "", "", "", ""
    };
    return k[id >= 0 && id < PAD_ART_COUNT ? id : PAD_ART_GENERIC];
}

const char* PadArt_ButtonName(PadArtId id, int target) {
    // A, B, X, Y, start, select, guia, LB, RB, LT, RT
    static const char* const kXbox[11] = { "A", "B", "X", "Y", "START", "BACK", "GUIDE", "LB", "RB", "LT", "RT" };
    static const char* const kPlay[11] = { "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "START / OPTIONS", "SELECT / SHARE", "PS", "L1", "R1", "L2", "R2" };
    // En Nintendo el boton de abajo es B: por posicion, no por letra.
    static const char* const kNin[11] = { "B", "A", "Y", "X", "+", "-", "HOME", "L", "R", "ZL", "ZR" };
    static const char* const kWii[11] = { "A", "B", "1", "2", "+", "-", "HOME", "C", "Z", "LT", "RT" };
    static const char* const kGc[11] = { "A", "B", "X", "Y", "START", "BACK", "GUIDE", "LB", "Z", "L", "R" };
    int i = target >= PT_A && target <= PT_HOTKEY ? target : target == PT_LSHOULDER ? 7 : target == PT_RSHOULDER ? 8
          : target == PT_LTRIGGER ? 9 : target == PT_RTRIGGER ? 10 : -1;
    if (i < 0) return "?";
    if (id == PAD_ART_N64 && i == 9) return "Z";
    if ((id == PAD_ART_GENERIC || id == PAD_ART_RETRO) && i >= 9) return kPlay[i];
    if (id == PAD_ART_GENERIC && i >= 7) return kPlay[i];
    if (id == PAD_ART_N64 && (i == 7 || i == 8)) return kNin[i];
    switch (id) {
        case PAD_ART_RETRO: return i >= 4 && i <= 5 ? kXbox[i] : kNin[i];
        case PAD_ART_PS3: case PAD_ART_PS4: case PAD_ART_PS5: return kPlay[i];
        case PAD_ART_SWITCH_PRO: case PAD_ART_JOYCON: case PAD_ART_WII_CLASSIC: case PAD_ART_WIIU_PRO: return kNin[i];
        case PAD_ART_WIIMOTE: case PAD_ART_NUNCHUK: return kWii[i];
        case PAD_ART_GAMECUBE: return kGc[i];
        default: return kXbox[i];
    }
}

namespace {

// Mandos arcade: VID:PID de initial_arcadestick_devices de SDL (licencia zlib).
bool IsArcadeStick(unsigned short vid, unsigned short pid) {
    static const unsigned short k[][2] = {
        { 0x0079, 0x181A }, { 0x0079, 0x181B }, { 0x0C12, 0x0EF6 }, { 0x0F0D, 0x0016 }, { 0x0F0D, 0x001B },
        { 0x0F0D, 0x0063 }, { 0x0F0D, 0x006A }, { 0x0F0D, 0x0078 }, { 0x0F0D, 0x008A }, { 0x0F0D, 0x008B },
        { 0x0F0D, 0x008C }, { 0x0F0D, 0x00AA }, { 0x0F0D, 0x00ED }, { 0x0F0D, 0x011C }, { 0x0F0D, 0x011E },
        { 0x0F0D, 0x0184 }, { 0x146B, 0x0604 }, { 0x1532, 0x0A00 }, { 0x1BAD, 0xF03D }, { 0x1BAD, 0xF502 },
        { 0x1BAD, 0xF504 }, { 0x1BAD, 0xF506 }, { 0x20D6, 0xA715 }, { 0x24C6, 0x5000 }, { 0x24C6, 0x5501 },
        { 0x24C6, 0x550E }, { 0x2C22, 0x2300 }, { 0x2C22, 0x2302 }, { 0x2C22, 0x2303 }, { 0x2C22, 0x2500 },
        { 0x2C22, 0x2502 }, { 0x2C22, 0x2503 }
    };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) if (k[i][0] == vid && k[i][1] == pid) return true;
    return false;
}

float Unit(int v, int full) {
    if (v <= 0) return 0.0f;
    return v >= full ? 1.0f : static_cast<float>(v) / static_cast<float>(full);
}

void Raise(float& v, float to) { if (to > v) v = to; }

} // namespace

PadArtId PadArt_ForLayout(PadDiagramLayout l) {
    switch (l) {
        case PAD_LAYOUT_XBOX360:          return PAD_ART_XBOX360;
        case PAD_LAYOUT_XBOXONE:          return PAD_ART_XBOXONE;
        case PAD_LAYOUT_PLAYSTATION:      return PAD_ART_PS3;
        case PAD_LAYOUT_PLAYSTATION4:     return PAD_ART_PS4;
        case PAD_LAYOUT_PLAYSTATION5:     return PAD_ART_PS5;
        case PAD_LAYOUT_SWITCH:           return PAD_ART_SWITCH_PRO;
        case PAD_LAYOUT_GAMECUBE:         return PAD_ART_GAMECUBE;
        case PAD_LAYOUT_NINTENDO_CLASSIC: return PAD_ART_WII_CLASSIC;
        case PAD_LAYOUT_N64:              return PAD_ART_N64;
        case PAD_LAYOUT_WIIMOTE:          return PAD_ART_NUNCHUK;
        default:                          return PAD_ART_GENERIC;
    }
}

PadArtId PadArt_ForDevice(const PadArtDevice& d) {
    switch (d.xinputSubtype) {
        case 0x02u: return PAD_ART_WHEEL;
        case 0x03u: return PAD_ART_FIGHTSTICK;
        case 0x06u: case 0x07u: case 0x0Bu: return PAD_ART_GUITAR;
        case 0x08u: return PAD_ART_DRUMS;
        default: break;
    }
    if (d.hidClass == HID_CLASS_GUITAR) return PAD_ART_GUITAR;
    if (d.hidClass == HID_CLASS_DRUMS) return PAD_ART_DRUMS;
    if (d.hidClass == HID_CLASS_WHEEL || d.hidClass == HID_CLASS_PEDALS) return PAD_ART_WHEEL;
    if (d.nativeKind == NATIVE_GAMECUBE) return PAD_ART_GAMECUBE;
    if (d.nativeKind == NATIVE_WIIU_PRO) return PAD_ART_WIIU_PRO;
    if (d.nativeKind == NATIVE_WII) {
        if (d.nativeExt == WII_EXT_NUNCHUK) return PAD_ART_NUNCHUK;
        if (d.nativeExt == WII_EXT_CLASSIC || d.nativeExt == WII_EXT_CLASSIC_PRO) return PAD_ART_WII_CLASSIC;
        return PAD_ART_WIIMOTE;
    }
    if (IsArcadeStick(d.vid, d.pid)) return PAD_ART_FIGHTSTICK;
    if (d.vid == 0x2DC8u) return PAD_ART_RETRO;     // 8BitDo, en cualquiera de sus modos con su VID
    if (d.vid == 0x057Eu) {
        switch (d.pid) {
            case 0x0306u: return PAD_ART_WIIMOTE;
            case 0x0330u: return PAD_ART_WIIU_PRO;
            case 0x0337u: return PAD_ART_GAMECUBE;
            case 0x2006u: case 0x2007u: case 0x2008u: case 0x200Eu: return PAD_ART_JOYCON;
            case 0x2017u: case 0x201Eu: return PAD_ART_RETRO;    // SNES y Mega Drive de Switch
            case 0x2019u: return PAD_ART_N64;
            default: break;
        }
    }
    switch (d.model) {
        case HID_MODEL_JOYCON:     return PAD_ART_JOYCON;
        case HID_MODEL_WII_REMOTE: return PAD_ART_WIIMOTE;
        case HID_MODEL_WIIU_PRO:   return PAD_ART_WIIU_PRO;
        default: break;
    }
    return PadArt_ForLayout(ControllerLayout_FromDevice(d.vid, d.pid, d.brand, d.model, d.protocol));
}

const PadArtPart* PadArt_FindPart(const PadArtSheet& s, int ctl) {
    for (int i = 0; i < s.count; ++i) if (s.parts[i].ctl == ctl) return &s.parts[i];
    return NULL;
}

void PadArt_Levels(PadArtId id, const PadArtState& st, float level[PAC_COUNT]) {
    for (int i = 0; i < PAC_COUNT; ++i) level[i] = 0.0f;
    struct Bit { unsigned int mask; unsigned char ctl; };
    static const Bit kX[] = {
        { 0x0001u, PAC_UP }, { 0x0002u, PAC_DOWN }, { 0x0004u, PAC_LEFT }, { 0x0008u, PAC_RIGHT },
        { 0x0010u, PAC_START }, { 0x0020u, PAC_BACK }, { 0x0040u, PAC_LS }, { 0x0080u, PAC_RS },
        { 0x0100u, PAC_LB }, { 0x0200u, PAC_RB }, { 0x0400u, PAC_GUIDE }, { 0x1000u, PAC_A }, { 0x2000u, PAC_B },
        { 0x4000u, PAC_X }, { 0x8000u, PAC_Y }
    };
    if (st.native) {
        // Los dibujos llevan el nombre de la salida de Xbox por posicion; en GameCube, por letra.
        const bool gc = id == PAD_ART_GAMECUBE;
        const Bit kN[] = {
            { NB_BIT(NB_WM_UP) | NB_BIT(NB_UP), PAC_UP }, { NB_BIT(NB_WM_DOWN) | NB_BIT(NB_DOWN), PAC_DOWN },
            { NB_BIT(NB_WM_LEFT) | NB_BIT(NB_LEFT), PAC_LEFT }, { NB_BIT(NB_WM_RIGHT) | NB_BIT(NB_RIGHT), PAC_RIGHT },
            { NB_BIT(NB_WM_PLUS) | NB_BIT(NB_PLUS), PAC_START }, { NB_BIT(NB_WM_MINUS) | NB_BIT(NB_MINUS), PAC_BACK },
            { NB_BIT(NB_WM_HOME) | NB_BIT(NB_HOME), PAC_GUIDE }, { NB_BIT(NB_L3), PAC_LS }, { NB_BIT(NB_R3), PAC_RS },
            { NB_BIT(NB_A), static_cast<unsigned char>(gc ? PAC_A : PAC_B) },
            { NB_BIT(NB_B), static_cast<unsigned char>(gc ? PAC_B : PAC_A) },
            { NB_BIT(NB_X), static_cast<unsigned char>(gc ? PAC_X : PAC_Y) },
            { NB_BIT(NB_Y), static_cast<unsigned char>(gc ? PAC_Y : PAC_X) },
            { NB_BIT(NB_L), static_cast<unsigned char>(gc ? PAC_LT : PAC_LB) },
            { NB_BIT(NB_R), static_cast<unsigned char>(gc ? PAC_RT : PAC_RB) },
            { NB_BIT(NB_ZL), PAC_LT }, { NB_BIT(NB_ZR), PAC_RT },
            { NB_BIT(NB_WM_A), PAC_A }, { NB_BIT(NB_WM_B), PAC_B }, { NB_BIT(NB_WM_1), PAC_X }, { NB_BIT(NB_WM_2), PAC_Y },
            { NB_BIT(NB_C), PAC_LB }, { NB_BIT(NB_Z), PAC_RB }
        };
        for (size_t i = 0; i < sizeof(kN) / sizeof(kN[0]); ++i) if (st.nativeButtons & kN[i].mask) level[kN[i].ctl] = 1.0f;
        if (gc) {
            Raise(level[PAC_LT], Unit(st.lt, 255));
            Raise(level[PAC_RT], Unit(st.rt, 255));
        }
    } else {
        for (size_t i = 0; i < sizeof(kX) / sizeof(kX[0]); ++i) if (st.buttons & kX[i].mask) level[kX[i].ctl] = 1.0f;
        level[PAC_LT] = Unit(st.lt, 255);
        level[PAC_RT] = Unit(st.rt, 255);
    }
    level[PAC_RS_UP] = Unit(st.ry, 32767);
    level[PAC_RS_DOWN] = Unit(-static_cast<int>(st.ry), 32767);
    level[PAC_RS_LEFT] = Unit(-static_cast<int>(st.rx), 32767);
    level[PAC_RS_RIGHT] = Unit(st.rx, 32767);
    if (id == PAD_ART_FIGHTSTICK) {     // la palanca sale por la cruceta o por el stick
        Raise(level[PAC_UP], Unit(st.ly, 32767));
        Raise(level[PAC_DOWN], Unit(-static_cast<int>(st.ly), 32767));
        Raise(level[PAC_LEFT], Unit(-static_cast<int>(st.lx), 32767));
        Raise(level[PAC_RIGHT], Unit(st.lx, 32767));
    } else if (id == PAD_ART_WHEEL) {
        level[PAC_CLUTCH] = Unit(st.ry > st.ly ? st.ry : st.ly, 32767);
    } else if (id == PAD_ART_GUITAR) {
        level[PAC_WHAMMY] = static_cast<float>(st.rx + 32768) / 65535.0f;
    } else if (id == PAD_ART_DRUMS && (st.buttons & 0x0200u)) {
        // Marca de platillo: el mismo color, arriba. Amarillo y azul la acompanan con la cruceta.
        level[PAC_RB] = 0.0f;
        if (st.buttons & 0x8000u) { level[PAC_CYMBAL_Y] = 1.0f; level[PAC_Y] = 0.0f; }
        if (st.buttons & 0x4000u) { level[PAC_CYMBAL_B] = 1.0f; level[PAC_X] = 0.0f; }
        if (st.buttons & 0x1000u) { level[PAC_CYMBAL_G] = 1.0f; level[PAC_A] = 0.0f; }
    }
}

int PadArt_ControlForTarget(PadArtId id, int target, int& dx, int& dy) {
    static const signed char k[PT_COUNT] = {
        PAC_A, PAC_B, PAC_X, PAC_Y, PAC_START, PAC_BACK, PAC_GUIDE, PAC_UP, PAC_DOWN, PAC_LEFT, PAC_RIGHT,
        PAC_LB, PAC_RB, PAC_LS, PAC_RS, PAC_LT, PAC_RT, PAC_LS, PAC_LS, PAC_LS, PAC_LS, PAC_RS, PAC_RS, PAC_RS, PAC_RS,
        PAC_WHAMMY, PAC_B, PAC_Y, PAC_X, PAC_A, PAC_CYMBAL_Y, PAC_CYMBAL_B, PAC_CYMBAL_G
    };
    dx = dy = 0;
    if (target < 0 || target >= PT_COUNT) return -1;
    int c = k[target];
    if (target >= PT_LS_UP && target <= PT_RS_RIGHT) {
        const int d = (target - PT_LS_UP) & 3;
        dx = d == 2 ? -1 : d == 3 ? 1 : 0;
        dy = d == 0 ? -1 : d == 1 ? 1 : 0;
    }
    const PadArtSheet& s = PadArt_Sheet(id);
    if (id == PAD_ART_WHEEL) {
        if (target == PT_LS_LEFT || target == PT_LS_RIGHT) c = PAC_WHEEL;
        if (target == PT_RS_UP) { c = PAC_CLUTCH; dx = dy = 0; }
    }
    if (id == PAD_ART_N64 && target >= PT_RS_UP && target <= PT_RS_RIGHT) {
        c = PAC_RS_UP + (target - PT_RS_UP);
        dx = dy = 0;
    }
    return PadArt_FindPart(s, c) ? c : -1;
}

unsigned char* PadArt_Decode(const PadArtSheet& s, int which, int& w, int& h) {
    const PadArtBlob& color = s.image[which * 2];
    const PadArtBlob& alpha = s.image[which * 2 + 1];
    int aw = 0, ah = 0, n = 0;
    unsigned char* rgba = stbi_load_from_memory(color.data, static_cast<int>(color.size), &w, &h, &n, 4);
    if (!rgba) return NULL;
    unsigned char* a = stbi_load_from_memory(alpha.data, static_cast<int>(alpha.size), &aw, &ah, &n, 1);
    if (!a || aw != w || ah != h) {
        if (a) stbi_image_free(a);
        stbi_image_free(rgba);
        return NULL;
    }
    for (int i = 0; i < w * h; ++i) rgba[i * 4 + 3] = a[i];
    stbi_image_free(a);
    return rgba;
}

void PadArt_Free(unsigned char* p) { stbi_image_free(p); }
