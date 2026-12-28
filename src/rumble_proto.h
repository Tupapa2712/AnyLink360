// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "pad_types_sdl.h"
#include "rumble_radio.h"

// Que formato de vibracion entiende cada mando USB y sus bytes exactos. Fuentes de
// cada formato en docs\VIBRACION.md. Solo lo incluye usb_hid.cpp: lleva las tablas.
#ifdef _XBOX
#pragma optimize("s", on) // se usa pocas veces por segundo: que ocupe poco
#endif

enum RumbleProto {
    RUMBLE_NONE = 0,     // no se le manda nada
    // Familias
    RUMBLE_XINPUT, RUMBLE_PS3, RUMBLE_PS4, RUMBLE_PS5, RUMBLE_SWITCH, RUMBLE_GIP,
    RUMBLE_XID, RUMBLE_FLYDIGI,
    // De aqui en adelante, nada hasta que el juego pida vibracion
    RUMBLE_XINPUT_HID,   // paquete XInput a un HID
    RUMBLE_GAMECUBE,
    // Marcas: SET_REPORT del primer informe de salida del descriptor
    RUMBLE_DRAGONRISE, RUMBLE_GREENASIA, RUMBLE_PANTHERLORD, RUMBLE_JESS, RUMBLE_SJOY,
    RUMBLE_MAYFLASH, RUMBLE_BETOP, RUMBLE_MEGAWORLD, RUMBLE_ZEROPLUS, RUMBLE_LOGITECH1,
    RUMBLE_LOGITECH2, RUMBLE_PS3_VENDOR
};

struct RumbleBrand {
    u16 vid;
    u16 pid;
    u8  proto;
    u8  minValues; // bytes que el descriptor debe declarar en ese informe
};

static const RumbleBrand kRumbleBrands[] = {
    { 0x0079u, 0x0006u, RUMBLE_DRAGONRISE, 7u },
    { 0x0E8Fu, 0x0012u, RUMBLE_GREENASIA, 6u },
    { 0x0810u, 0x0001u, RUMBLE_PANTHERLORD, 4u }, { 0x0810u, 0x0002u, RUMBLE_PANTHERLORD, 4u },
    { 0x0E8Fu, 0x0003u, RUMBLE_PANTHERLORD, 4u }, { 0x0F30u, 0x0111u, RUMBLE_JESS, 4u },
    { 0x6666u, 0x8801u, RUMBLE_SJOY, 3u },        { 0x6666u, 0x8802u, RUMBLE_SJOY, 3u },
    { 0x6666u, 0x8804u, RUMBLE_SJOY, 3u },        { 0x0925u, 0x0005u, RUMBLE_SJOY, 3u },
    { 0x0925u, 0x8888u, RUMBLE_SJOY, 3u },        { 0x0925u, 0x8866u, RUMBLE_SJOY, 3u },
    { 0x0B43u, 0x0003u, RUMBLE_SJOY, 3u },
    { 0x0079u, 0x1801u, RUMBLE_MAYFLASH, 2u },    { 0x0079u, 0x1803u, RUMBLE_MAYFLASH, 2u },
    { 0x0079u, 0x1843u, RUMBLE_MAYFLASH, 2u },    { 0x0079u, 0x1844u, RUMBLE_MAYFLASH, 2u },
    { 0x0079u, 0x1846u, RUMBLE_MAYFLASH, 2u },
    { 0x11C2u, 0x2208u, RUMBLE_BETOP, 4u },       { 0x11C0u, 0x5506u, RUMBLE_BETOP, 4u },
    { 0x11C0u, 0x9105u, RUMBLE_BETOP, 4u },       { 0x8380u, 0x1850u, RUMBLE_BETOP, 4u },
    { 0x20BCu, 0x5500u, RUMBLE_BETOP, 4u },
    { 0x07B5u, 0x0312u, RUMBLE_MEGAWORLD, 4u },
    { 0x0C12u, 0x0005u, RUMBLE_ZEROPLUS, 4u },    { 0x0C12u, 0x0030u, RUMBLE_ZEROPLUS, 4u },
    { 0x046Du, 0xC211u, RUMBLE_LOGITECH1, 7u },   { 0x046Du, 0xC219u, RUMBLE_LOGITECH1, 7u },
    { 0x046Du, 0xC20Au, RUMBLE_LOGITECH2, 7u },   { 0x046Du, 0xC218u, RUMBLE_LOGITECH2, 7u },
    // Licenciados de PS3 con salida FF00:2621 de 8 bytes. El descriptor del PowerA (#60) es
    // identico byte a byte al del BigBen 146B:0902, cuyo formato consta en hid-bigbenff.c.
    { 0x20D6u, 0x576Du, RUMBLE_PS3_VENDOR, 8u },  { 0x146Bu, 0x0902u, RUMBLE_PS3_VENDOR, 8u }
};

// Fabricantes de mandos con varios modos (XInput, Android, DInput) a los que AnyLink ya
// mandaba el paquete XInput por HID. No consta en ninguna fuente cual de sus modos lo
// entiende, asi que lo conservan todos: quien vibraba, sigue vibrando.
static inline bool Rumble_MakerTakesXinput(u16 vid) {
    switch (vid) {
        case 0x2DC8u: // 8BitDo
        case 0x3537u: // GameSir
        case 0x1949u: // iPega
        case 0x2563u: // ShanWan
        case 0x20BCu: // Betop / EasySMX
        case 0x11C1u: // EasySMX
        case 0x2F24u: // Flydigi / EasySMX
        case 0x04B4u: // Flydigi 2,4 GHz
        case 0x045Eu:
            return true;
        default:
            return false;
    }
}

// Licenciados de PS4/PS5: solo vibran si su informe de capacidades (feature 0x03) lo
// dice. padType es PADT_PS4 o PADT_PS5.
static inline bool Rumble_LicensedPadVibrates(u8 padType, u16 vid, u16 pid, const u8* rep, u16 len) {
    if (padType == PADT_PS5 && vid == 0x3285u && (pid == 0x0D18u || pid == 0x0D19u)) return true;
    const u8 mark = (padType == PADT_PS5) ? 0x28u : 0x27u;
    if (rep != NULL && len >= 48u && rep[2] == mark) return (rep[4] & 0x08u) != 0u;
    return padType == PADT_PS4 && vid == 0x1532u; // Razer Raiju: vibra y no contesta
}

struct RumblePadId {
    u16 vid;
    u16 pid;
    u8  family;      // HidFamily con la que se decodifica
    u8  hasOut;      // endpoint interrupt OUT
    u8  outHasId;    // el descriptor usa Report ID en la salida
    u16 outBits;     // primer informe de salida (0 = no declara)
    u8  licensedOk;  // respuesta de Rumble_LicensedPadVibrates
};

static inline u8 Rumble_SelectProto(const RumblePadId& id) {
    if (id.vid == 0x2E8Au && id.pid == 0x0003u) return RUMBLE_NONE; // Hitbox RP2040: sin motores
    switch (id.family) {
        case HID_FAMILY_XINPUT:     return id.hasOut ? RUMBLE_XINPUT : RUMBLE_NONE;
        case HID_FAMILY_PS3:        return RUMBLE_PS3;
        case HID_FAMILY_PS4:        return RUMBLE_PS4;
        case HID_FAMILY_PS5:        return RUMBLE_PS5;
        case HID_FAMILY_SWITCH_PRO: return id.hasOut ? RUMBLE_SWITCH : RUMBLE_NONE;
        case HID_FAMILY_XBOX_GIP:   return id.hasOut ? RUMBLE_GIP : RUMBLE_NONE;
        case HID_FAMILY_XBOX_XID:   return RUMBLE_XID;
        case HID_FAMILY_FLYDIGI:    return RUMBLE_FLYDIGI;
        case HID_FAMILY_GAMECUBE:   return id.hasOut ? RUMBLE_GAMECUBE : RUMBLE_NONE;
        case HID_FAMILY_STEAM:      return RUMBLE_NONE; // haptica de Valve sin implementar
        default: break;
    }
    if (Hid_IsXbox360HidPad(id.vid, id.pid)) return id.hasOut ? RUMBLE_XINPUT : RUMBLE_NONE;

    for (unsigned i = 0u; i < sizeof(kRumbleBrands) / sizeof(kRumbleBrands[0]); ++i) {
        const RumbleBrand& b = kRumbleBrands[i];
        if (b.vid == id.vid && b.pid == id.pid && id.outBits >= b.minValues * 8u) return b.proto;
    }
    const u8 xinput = id.hasOut ? RUMBLE_XINPUT_HID : RUMBLE_NONE;
    if (Rumble_MakerTakesXinput(id.vid)) return xinput;

    switch (PadType_Lookup(id.vid, id.pid)) {
        case PADT_X360:    return xinput;
        case PADT_PS4:     return id.licensedOk ? RUMBLE_PS4 : RUMBLE_NONE;
        case PADT_PS5:     return id.licensedOk ? RUMBLE_PS5 : RUMBLE_NONE;
        case PADT_SWITCH_INPUT: return RUMBLE_NONE; // SDL: solo entrada, sin motores
        default:           break;
    }
    // Formato desconocido, sea o no conocida la marca: se conserva el paquete XInput de la
    // 5.3 (empieza por 00 y mide 8 bytes) para no apagar un mando que ya vibraba. Solo puede
    // entenderlo el que no use Report ID ni declare una salida mas corta.
    if (id.outHasId || (id.outBits != 0u && id.outBits < 64u)) return RUMBLE_NONE;
    return xinput;
}

// flydigiV1: Vader/Apex/Direwolf con 04B4:2412 (la orden caduca enseguida).
static inline RumbleTiming Rumble_UsbTiming(u8 proto, bool licensed, bool flydigiV1 = false) {
    RumbleTiming t = { 50u, 450u, 0u, 0u };
    if (flydigiV1) t.refreshMs = 50u;
    if (proto == RUMBLE_SWITCH) {
        t.gapMs = 30u;
        t.refreshMs = 50u;
        t.strictGap = 1u;
    } else if (proto >= RUMBLE_XINPUT_HID) {
        t.onlyIfAsked = 1u;
        if (proto > RUMBLE_XINPUT_HID) t.refreshMs = 2000u;
    } else if (licensed) {
        t.onlyIfAsked = 1u;
    }
    return t;
}

struct RumbleBuild {
    u8  proto;
    u8  hasOut;
    u8  player;       // 0..3
    u8  playerChanged;
    u16 left;
    u16 right;
    u16 ps5Fw;
    u8  ps5V2;
    u8  flydigiV2;
    u8  gcMask;       // GameCube: bit n = el puerto n vibra
    u8  outId;        // primer informe de salida
    u16 outBits;
    u8* seq;          // contador de paquetes del mando
};

static inline RumbleStep& Rumble_Add(RumblePlan& p, u8 via, u16 wValue, u8 flags, u8 len) {
    RumbleStep& st = p.step[p.count++];
    memset(&st, 0, sizeof(st));
    st.via = via;
    st.wValue = wValue;
    st.flags = flags;
    st.len = len;
    return st;
}

static inline RumbleStep& Rumble_AddAuto(RumblePlan& p, const RumbleBuild& b, u8 reportId, u8 len) {
    return Rumble_Add(p, b.hasOut ? RUMBLE_VIA_INT : RUMBLE_VIA_CTRL,
                      static_cast<u16>(0x0200u | reportId), 0u, len);
}

// El mismo informe por SET_REPORT si el endpoint no lo acepta.
static inline void Rumble_AddFallback(RumblePlan& p, const RumbleBuild& b) {
    if (!b.hasOut) return;
    p.step[p.count] = p.step[p.count - 1u];
    p.step[p.count].via = RUMBLE_VIA_CTRL;
    p.step[p.count].flags = RUMBLE_FALLBACK;
    ++p.count;
}

// Informe de salida declarado por el descriptor, con su tamano y su Report ID.
static inline u8* Rumble_AddBrand(RumblePlan& p, const RumbleBuild& b) {
    const u8 head = (b.outId != 0u) ? 1u : 0u;
    u32 len = head + (static_cast<u32>(b.outBits) + 7u) / 8u;
    if (len > 64u) len = 64u;
    RumbleStep& st = Rumble_Add(p, RUMBLE_VIA_CTRL, static_cast<u16>(0x0200u | b.outId), 0u,
                                static_cast<u8>(len));
    st.data[0] = b.outId;
    return st.data + head;
}

static inline void Rumble_PlayerRgb(u8 pl, u8* rgb) {
    rgb[0] = (pl == 1u || pl == 3u) ? 0x40u : 0x00u;
    rgb[1] = (pl == 2u) ? 0x40u : 0x00u;
    rgb[2] = (pl == 0u || pl == 3u) ? 0x40u : 0x00u;
}

static inline void Rumble_BuildXinput(RumblePlan& p, u8 l, u8 r) {
    RumbleStep& st = Rumble_Add(p, RUMBLE_VIA_INT, 0u, 0u, 8u);
    st.data[1] = 0x08u;
    st.data[3] = l;
    st.data[4] = r;
}

// left = motor grande (izquierdo), right = motor pequeno (derecho).
static inline bool Rumble_BuildUsb(const RumbleBuild& b, RumblePlan& p) {
    p.count = 0u;
    const u8 l = static_cast<u8>(b.left >> 8);
    const u8 r = static_cast<u8>(b.right >> 8);
    const u8 pl = static_cast<u8>(b.player & 3u);
    const bool stop = b.left == 0u && b.right == 0u;
    u8* d = NULL;

    switch (b.proto) {
    case RUMBLE_XINPUT:
        if (b.playerChanged) {
            RumbleStep& led = Rumble_Add(p, RUMBLE_VIA_INT, 0u, RUMBLE_OPTIONAL, 3u);
            led.data[0] = 0x01u;
            led.data[1] = 0x03u;
            led.data[2] = static_cast<u8>(0x06u + pl);
        }
        Rumble_BuildXinput(p, l, r);
        break;
    case RUMBLE_XINPUT_HID:
        Rumble_BuildXinput(p, l, r);
        break;
    case RUMBLE_PS3: {
        static const u8 kLedCfg[5] = { 0xFFu, 0x27u, 0x10u, 0x00u, 0x32u };
        d = Rumble_Add(p, RUMBLE_VIA_CTRL, 0x0201u, 0u, 48u).data;
        d[1] = b.right ? 0xFEu : 0x00u;
        d[2] = b.right ? 0x01u : 0x00u;
        d[3] = b.left ? 0xFEu : 0x00u;
        d[4] = l;
        d[9] = static_cast<u8>(0x02u << pl);
        for (int i = 0; i < 4; ++i) memcpy(d + 10 + i * 5, kLedCfg, 5);
        break;
    }
    case RUMBLE_PS4:
    case RUMBLE_PS5: {
        const bool ps5 = b.proto == RUMBLE_PS5;
        const u8 id = ps5 ? 0x02u : 0x05u;
        d = Rumble_AddAuto(p, b, id, ps5 ? 48u : 32u).data;
        d[0] = id;
        if (ps5) {
            static const u8 kPlayerLeds[4] = { 0x04u, 0x0Au, 0x15u, 0x1Bu };
            d[1] = (b.ps5Fw != 0u && b.ps5V2) ? 0x02u : 0x03u;
            d[2] = 0x14u; // color de la barra | LED de jugador
            d[3] = r;
            d[4] = l;
            d[39] = static_cast<u8>(((b.ps5V2 || b.ps5Fw == 0u) ? 0x04u : 0x00u) | 0x02u);
            d[42] = 0x02u;
            d[44] = kPlayerLeds[pl];
            Rumble_PlayerRgb(pl, d + 45);
        } else {
            d[1] = 0x07u; // motores | color | parpadeo
            d[4] = r;
            d[5] = l;
            Rumble_PlayerRgb(pl, d + 6);
        }
        Rumble_AddFallback(p, b);
        break;
    }
    case RUMBLE_SWITCH:
        d = Rumble_Add(p, RUMBLE_VIA_INT, 0u, 0u, 10u).data;
        d[0] = 0x10u;
        d[1] = static_cast<u8>((*b.seq)++ & 0x0Fu);
        SwitchRumble_Encode(b.left, b.right, d + 2);
        break;
    case RUMBLE_GIP:
        d = Rumble_Add(p, RUMBLE_VIA_INT, 0u, 0u, 13u).data;
        d[0] = 0x09u;
        d[2] = (*b.seq)++;
        d[3] = 0x09u;
        d[5] = 0x0Fu;
        d[8] = static_cast<u8>(l * 100u / 255u);
        d[9] = static_cast<u8>(r * 100u / 255u);
        d[10] = stop ? 0x00u : 0xFFu;
        d[12] = 0x01u;
        break;
    case RUMBLE_XID:
        d = Rumble_AddAuto(p, b, 0u, 6u).data;
        d[1] = 0x06u;
        d[3] = l;
        d[5] = r;
        break;
    case RUMBLE_FLYDIGI:
        if (b.flydigiV2 == 2u) {
            d = Rumble_AddAuto(p, b, 0x03u, 10u).data;
            d[0] = 0x03u; d[1] = 0x5Au; d[2] = 0xA5u; d[3] = 0x12u; d[4] = 0x06u;
            d[5] = l;
            d[6] = r;
        } else if (b.flydigiV2 == 1u) {
            d = Rumble_AddAuto(p, b, 0u, 8u).data;
            d[1] = 0x08u;
            d[3] = l;
            d[4] = r;
        } else {
            // El informe de salida 5 mide 32 bytes: cortado, por cable no vibraba (#38).
            d = Rumble_AddAuto(p, b, 0x05u, 32u).data;
            d[0] = 0x05u;
            d[1] = 0x0Fu;
            d[2] = l;
            d[3] = r;
            Rumble_AddFallback(p, b);
        }
        break;
    case RUMBLE_GAMECUBE:
        d = Rumble_Add(p, RUMBLE_VIA_INT, 0u, 0u, 5u).data;
        d[0] = 0x11u;
        for (u8 i = 0u; i < 4u; ++i) d[1u + i] = (!stop && (b.gcMask & (1u << i))) ? 1u : 0u;
        break;
    case RUMBLE_DRAGONRISE:
        d = Rumble_AddBrand(p, b);
        if (stop) {
            d[0] = 0xF3u;
        } else {
            d[0] = 0x51u;
            d[2] = (r == 0x0Au) ? 0x0Bu : r; // 0A bloquea los dos motores
            d[4] = l;
            d = Rumble_AddBrand(p, b);
            d[0] = 0xFAu;
            d[1] = 0xFEu;
        }
        break;
    case RUMBLE_GREENASIA:
        d = Rumble_AddBrand(p, b);
        d[0] = 0x51u;
        d[2] = static_cast<u8>(static_cast<u32>(b.right) * 0xFEu / 0xFFFFu);
        d[4] = static_cast<u8>(static_cast<u32>(b.left) * 0xFEu / 0xFFFFu);
        d = Rumble_AddBrand(p, b);
        d[0] = 0xFAu;
        d[1] = 0xFEu;
        break;
    case RUMBLE_PANTHERLORD:
    case RUMBLE_JESS:
    case RUMBLE_ZEROPLUS: {
        const u32 top = (b.proto == RUMBLE_JESS) ? 0xFFu : 0x7Fu;
        d = Rumble_AddBrand(p, b);
        if (b.proto == RUMBLE_ZEROPLUS) d[1] = 0x02u;
        d[2] = static_cast<u8>(b.left * top / 0xFFFFu);
        d[3] = static_cast<u8>(b.right * top / 0xFFFFu);
        break;
    }
    case RUMBLE_SJOY:
        d = Rumble_AddBrand(p, b);
        d[0] = 0x01u;
        d[1] = b.right ? 0x01u : 0x00u;
        d[2] = l;
        break;
    case RUMBLE_MAYFLASH:
        d = Rumble_AddBrand(p, b);
        d[0] = r;
        d[1] = l;
        break;
    case RUMBLE_BETOP:
    case RUMBLE_MEGAWORLD:
        d = Rumble_AddBrand(p, b);
        if (b.proto == RUMBLE_MEGAWORLD) d[0] = 0x02u;
        d[2] = l;
        d[3] = r;
        break;
    case RUMBLE_LOGITECH1:
        d = Rumble_AddBrand(p, b);
        d[0] = 0x42u;
        d[2] = r;
        d[3] = l;
        break;
    case RUMBLE_PS3_VENDOR:
        d = Rumble_AddBrand(p, b);
        d[0] = 0x02u; // 1 = luces, 2 = motores
        d[1] = 0x08u;
        d[2] = b.right ? 0x01u : 0x00u;
        d[3] = l;
        d[4] = 0xFFu; // sin fin: la parada es otra orden
        if (b.hasOut) p.step[0].via = RUMBLE_VIA_INT;
        Rumble_AddFallback(p, b);
        break;
    case RUMBLE_LOGITECH2:
        d = Rumble_AddBrand(p, b);
        d[0] = stop ? 0xF3u : 0x51u;
        d[2] = r;
        d[4] = l;
        break;
    default:
        break;
    }
    return p.count != 0u;
}

#ifdef _XBOX
#pragma optimize("", on)
#endif
