// SPDX-License-Identifier: GPL-3.0-or-later
// Bytes exactos de cada formato de vibracion contra los de sus fuentes, y comparacion con
// lo que mandaba la version anterior para todos los VID:PID conocidos. La lista de los que
// cambian queda en <salida>\cambios.txt.
#include "x12a_test.h"
#include "src/hid_parse.cpp"
#include "src/rumble_proto.h"

struct Pkt { u8 via; u16 wValue; u8 len; u8 d[64]; };
struct Out { int n; Pkt p[4]; };

static void Push(Out& o, u8 via, u16 wValue, const u8* d, u8 len) {
    Pkt& k = o.p[o.n++];
    memset(&k, 0, sizeof(k));
    k.via = via; k.wValue = (via == RUMBLE_VIA_CTRL) ? wValue : 0u; k.len = len;
    memcpy(k.d, d, len);
}
static bool Same(const Out& a, const Out& b) { return a.n == b.n && memcmp(a.p, b.p, sizeof(Pkt) * a.n) == 0; }

// ServiceSlotRumble de la 5.3 y de X12b, con el envio aceptado a la primera.
struct Pad { u16 vid, pid; u8 family, hasOut, flydigiV2; u16 ps5Fw; u8 ps5V2; };
static void OldSend(const Pad& s, u16 left, u16 right, u8 pl, bool newPlayer, u16 lastL, u16 lastR, Out& o) {
    o.n = 0;
    if ((s.vid == 0x20D6 && s.pid == 0x576D) || s.family == HID_FAMILY_STEAM) return;
    const u8 l = static_cast<u8>(left >> 8), r = static_cast<u8>(right >> 8);
    const u8 any = s.hasOut ? RUMBLE_VIA_INT : RUMBLE_VIA_CTRL;
    const u8 led[3] = { 1, 3, static_cast<u8>(6 + pl) };
    const u8 xi[8] = { 0, 8, 0, l, r, 0, 0, 0 };
    if (s.family == HID_FAMILY_XINPUT || (s.family == HID_FAMILY_GENERIC && Hid_IsXbox360HidPad(s.vid, s.pid))) {
        if (!s.hasOut) return;
        if (newPlayer) Push(o, RUMBLE_VIA_INT, 0, led, 3);
        Push(o, RUMBLE_VIA_INT, 0, xi, 8);
    } else if (s.family == HID_FAMILY_PS3) {
        u8 d[48] = { 0, right ? 0xFEu : 0u, right ? 1u : 0u, left ? 0xFEu : 0u, l, 0, 0, 0, 0,
                     static_cast<u8>(2 << pl), 0xFF, 0x27, 0x10, 0, 0x32, 0xFF, 0x27, 0x10, 0, 0x32,
                     0xFF, 0x27, 0x10, 0, 0x32, 0xFF, 0x27, 0x10, 0, 0x32 };
        Push(o, RUMBLE_VIA_CTRL, 0x0201, d, 48);
    } else if (s.family == HID_FAMILY_PS4 || s.family == HID_FAMILY_PS5) {
        static const u8 rgb[4][3] = { { 0, 0, 0x40 }, { 0x40, 0, 0 }, { 0, 0x40, 0 }, { 0x40, 0, 0x40 } };
        if (s.family == HID_FAMILY_PS4) {
            u8 d[32] = { 5, 7, 0, 0, r, l, rgb[pl][0], rgb[pl][1], rgb[pl][2] };
            Push(o, any, 0x0205, d, 32);
        } else {
            static const u8 leds[4] = { 4, 0x0A, 0x15, 0x1B };
            u8 d[48] = { 2, static_cast<u8>((s.ps5Fw != 0 && s.ps5V2 != 0) ? 2 : 3), 0x14, r, l };
            d[39] = static_cast<u8>(((s.ps5V2 != 0 || s.ps5Fw == 0) ? 4 : 0) | 2);
            d[42] = 2; d[44] = leds[pl];
            memcpy(d + 45, rgb[pl], 3);
            Push(o, any, 0x0202, d, 48);
        }
    } else if (s.family == HID_FAMILY_SWITCH_PRO) {
        if (!s.hasOut) return;
        u8 d[10] = { 0x10, 0, 0, 1, 0x40, 0x40, 0, 1, 0x40, 0x40 };
        if (left || right) {
            const u8 al = static_cast<u8>(l ? 0x20 + (l >> 2) : 1), ar = static_cast<u8>(r ? 0x20 + (r >> 2) : 1);
            const u8 e[8] = { 0x28, 0x88, al, 0x60, 0x28, 0x88, ar, 0x60 };
            memcpy(d + 2, e, 8);
        }
        Push(o, RUMBLE_VIA_INT, 0, d, 10);
    } else if (s.family == HID_FAMILY_XBOX_GIP) {
        if (!s.hasOut) return;
        const u8 d[13] = { 9, 0, 0, 9, 0, 0x0F, 0, 0, static_cast<u8>(l * 100 / 255), static_cast<u8>(r * 100 / 255),
                           static_cast<u8>((left || right) ? 0xFF : 0), 0, 1 };
        Push(o, RUMBLE_VIA_INT, 0, d, 13);
    } else if (s.family == HID_FAMILY_XBOX_XID) {
        const u8 d[6] = { 0, 6, 0, l, 0, r };
        Push(o, any, 0x0200, d, 6);
    } else if (s.family == HID_FAMILY_FLYDIGI) {
        const u8 v2[10] = { 3, 0x5A, 0xA5, 0x12, 6, l, r, 0, 0, 0 };
        const u8 v1[6] = { 5, 0x0F, l, r, 0, 0 };
        if (s.flydigiV2 == 2) Push(o, any, 0x0203, v2, 10);
        else if (s.flydigiV2 == 1) Push(o, any, 0x0200, xi, 8);
        else Push(o, any, 0x0205, v1, 6);
    } else if (s.hasOut && (left || right || lastL || lastR)) {
        Push(o, RUMBLE_VIA_INT, 0, xi, 8);
    }
}

static void NewSend(const Pad& s, u16 outBits, u8 outId, bool licensed, u16 left, u16 right, u8 pl,
                    bool newPlayer, u16 lastL, u16 lastR, Out& o) {
    o.n = 0;
    RumblePadId id;
    memset(&id, 0, sizeof(id));
    id.vid = s.vid; id.pid = s.pid; id.family = s.family; id.hasOut = s.hasOut;
    id.outBits = outBits; id.outHasId = outId ? 1u : 0u; id.licensedOk = licensed ? 1u : 0u;
    RumbleBuild b;
    memset(&b, 0, sizeof(b));
    b.proto = Rumble_SelectProto(id);
    if (b.proto == RUMBLE_NONE) return;
    const u8 t = PadType_Lookup(s.vid, s.pid);
    const bool isLic = s.family == HID_FAMILY_GENERIC && (t == PADT_PS4 || t == PADT_PS5);
    const RumbleTiming tm = Rumble_UsbTiming(b.proto, isLic);
    if (tm.onlyIfAsked && !left && !right && !lastL && !lastR) return;
    u8 seq = 0;
    b.hasOut = s.hasOut; b.player = pl; b.playerChanged = newPlayer ? 1u : 0u; b.left = left; b.right = right;
    b.ps5Fw = s.ps5Fw; b.ps5V2 = s.ps5V2; b.flydigiV2 = s.flydigiV2; b.outId = outId; b.outBits = outBits; b.seq = &seq;
    RumblePlan p;
    if (!Rumble_BuildUsb(b, p)) return;
    CHECK(p.count <= 2);
    for (int i = 0; i < p.count; ++i) {
        CHECK(p.step[i].len <= 64);
        if (p.step[i].flags & RUMBLE_FALLBACK) continue; // el primero se acepto
        Push(o, p.step[i].via, p.step[i].wValue, p.step[i].data, p.step[i].len);
    }
}

struct Case { u16 l, r; u8 pl; bool newPl; u16 pl0, pr0; };
static const Case kCases[] = {
    { 0, 0, 0, true, 0, 0 }, { 0x8000, 0x4000, 0, false, 0, 0 }, { 0xFFFF, 0xFFFF, 1, true, 0, 0 },
    { 0x0A00, 0, 2, true, 1, 0 }, { 0, 0x0A00, 3, true, 0, 1 }, { 0, 0, 3, false, 0x8000, 0 },
    { 0x00FF, 0x1234, 0, false, 0, 0 }, { 0, 0, 2, true, 0, 0 }
};

static int g_same = 0, g_changed = 0;
static int g_byProto[32];
static FILE* g_list = NULL;

// Compara un mando con el informe de salida que su formato necesita.
static void Compare(u16 vid, u16 pid) {
    for (int hasOut = 0; hasOut < 2; ++hasOut) {
        for (int fd = 0; fd < 3; ++fd) {
            Pad s = { vid, pid, Hid_DetectFamily(vid, pid), static_cast<u8>(hasOut), static_cast<u8>(fd), 0, 0 };
            if (s.family != HID_FAMILY_FLYDIGI && fd) break;
            bool same = true;
            for (unsigned i = 0; i < sizeof(kCases) / sizeof(kCases[0]); ++i) {
                const Case& c = kCases[i];
                Out a, b;
                OldSend(s, c.l, c.r, c.pl, c.newPl, c.pl0, c.pr0, a);
                NewSend(s, 64, 0, true, c.l, c.r, c.pl, c.newPl, c.pl0, c.pr0, b);
                if (!Same(a, b)) same = false;
            }
            RumblePadId id = { vid, pid, s.family, s.hasOut, 0, 64, 1 };
            const u8 proto = Rumble_SelectProto(id);
            if (same) { ++g_same; continue; }
            ++g_changed;
            ++g_byProto[proto];
            if (g_list) fprintf(g_list, "%04X:%04X epOut=%d formato=%u\n", vid, pid, hasOut, proto);
            // Solo cambia lo que el encargo manda: Switch, formatos por marca con fuente,
            // licenciados de PS4/PS5, GameCube y los que no tienen motores.
            CHECK(proto == RUMBLE_SWITCH || proto == RUMBLE_NONE || proto == RUMBLE_GAMECUBE ||
                  proto >= RUMBLE_DRAGONRISE || proto == RUMBLE_PS4 || proto == RUMBLE_PS5 ||
                  proto == RUMBLE_FLYDIGI);
            if (proto == RUMBLE_NONE || proto == RUMBLE_GAMECUBE) {
                CHECK(s.family == HID_FAMILY_GENERIC || s.family == HID_FAMILY_GAMECUBE ||
                      s.family == HID_FAMILY_WII_REMOTE);
                CHECK(!Rumble_MakerTakesXinput(vid) && !Hid_IsXbox360HidPad(vid, pid));
            }
            // Nadie mas pierde el paquete de la 5.3 si su descriptor lo admite.
            if (proto == RUMBLE_NONE && hasOut) {
                CHECK(PadType_Lookup(vid, pid) == PADT_SWITCH_INPUT || (vid == 0x2E8A && pid == 0x0003));
            }
            if (proto == RUMBLE_PS4 || proto == RUMBLE_PS5) CHECK(s.family == HID_FAMILY_GENERIC);
        }
    }
}

static bool Bytes(const RumbleStep& st, u8 via, u16 wValue, const char* hex) {
    u8 d[64];
    int n = 0;
    for (const char* p = hex; *p && n < 64; ) {
        while (*p == ' ') ++p;
        if (!*p) break;
        d[n++] = static_cast<u8>(strtoul(p, const_cast<char**>(&p), 16));
    }
    return st.via == via && st.wValue == wValue && st.len == n && memcmp(st.data, d, n) == 0;
}
static RumblePlan g_p;
static void Build(u8 proto, u16 l, u16 r, u16 outBits, u8 outId = 0) {
    static u8 seq = 0;
    RumbleBuild b;
    memset(&b, 0, sizeof(b));
    b.proto = proto; b.hasOut = 1; b.left = l; b.right = r; b.outBits = outBits; b.outId = outId; b.gcMask = 4; b.seq = &seq;
    CHECK(Rumble_BuildUsb(b, g_p));
}
#define STEP(i, hex) CHECK(Bytes(g_p.step[i], RUMBLE_VIA_CTRL, 0x0200, hex))

static void TestBrands() {
    // hid-dr.c
    Build(RUMBLE_DRAGONRISE, 0x8000, 0x4000, 56);
    CHECK(g_p.count == 2); STEP(0, "51 0 40 0 80 0 0"); STEP(1, "FA FE 0 0 0 0 0");
    Build(RUMBLE_DRAGONRISE, 0, 0x0A00, 56); STEP(0, "51 0 B 0 0 0 0");
    Build(RUMBLE_DRAGONRISE, 0, 0, 56); CHECK(g_p.count == 1); STEP(0, "F3 0 0 0 0 0 0");
    // hid-gaff.c (0xFE/0xFFFF)
    Build(RUMBLE_GREENASIA, 0xFFFF, 0x8000, 48);
    CHECK(g_p.count == 2); STEP(0, "51 0 7F 0 FE 0"); STEP(1, "FA FE 0 0 0 0");
    Build(RUMBLE_GREENASIA, 0, 0, 48); CHECK(g_p.count == 2); STEP(0, "51 0 0 0 0 0"); STEP(1, "FA FE 0 0 0 0");
    // hid-pl.c, con su informe de 4 valores de 16 bits y con el de 4 bytes
    Build(RUMBLE_PANTHERLORD, 0xFFFF, 0x8000, 32); CHECK(g_p.count == 1); STEP(0, "0 0 7F 3F");
    Build(RUMBLE_JESS, 0xFFFF, 0x8000, 32); STEP(0, "0 0 FF 7F");
    // hid-sjoy.c
    Build(RUMBLE_SJOY, 0xFFFF, 0x0001, 24); STEP(0, "1 1 FF");
    Build(RUMBLE_SJOY, 0, 0, 24); STEP(0, "1 0 0");
    // hid-mf.c, hid-betopff.c, hid-megaworld.c, hid-zpff.c
    Build(RUMBLE_MAYFLASH, 0x8000, 0x4000, 16); STEP(0, "40 80");
    Build(RUMBLE_BETOP, 0x8000, 0x4000, 32); STEP(0, "0 0 80 40");
    Build(RUMBLE_MEGAWORLD, 0x8000, 0x4000, 32); STEP(0, "2 0 80 40");
    Build(RUMBLE_ZEROPLUS, 0xFFFF, 0x8000, 32); STEP(0, "0 2 7F 3F");
    // hid-lgff.c, hid-lg2ff.c
    Build(RUMBLE_LOGITECH1, 0x8000, 0x4000, 56); STEP(0, "42 0 40 80 0 0 0");
    Build(RUMBLE_LOGITECH2, 0x8000, 0x4000, 56); STEP(0, "51 0 40 0 80 0 0");
    Build(RUMBLE_LOGITECH2, 0, 0, 56); STEP(0, "F3 0 0 0 0 0 0");
    // Con Report ID va delante; el tamano es el del descriptor, con tope de 64.
    Build(RUMBLE_BETOP, 0x8000, 0x4000, 48, 3);
    CHECK(Bytes(g_p.step[0], RUMBLE_VIA_CTRL, 0x0203, "3 0 0 80 40 0 0"));
    Build(RUMBLE_BETOP, 0x8000, 0x4000, 4000, 3); CHECK(g_p.step[0].len == 64);
    // SDL_hidapi_gamecube.c, puerto 3
    Build(RUMBLE_GAMECUBE, 1, 0, 0); CHECK(Bytes(g_p.step[0], RUMBLE_VIA_INT, 0, "11 0 0 1 0"));
    Build(RUMBLE_GAMECUBE, 0, 0, 0); CHECK(Bytes(g_p.step[0], RUMBLE_VIA_INT, 0, "11 0 0 0 0"));

    // El descriptor manda: sin informe suficiente no hay formato por marca.
    RumblePadId id = { 0x0079, 0x0006, HID_FAMILY_GENERIC, 1, 0, 56, 0 };
    CHECK(Rumble_SelectProto(id) == RUMBLE_DRAGONRISE);
    id.outBits = 48; CHECK(Rumble_SelectProto(id) == RUMBLE_NONE);
    id.outBits = 0; id.hasOut = 0; CHECK(Rumble_SelectProto(id) == RUMBLE_NONE);
    // Marca desconocida
    RumblePadId u = { 0x1234, 0x5678, HID_FAMILY_GENERIC, 1, 0, 64, 0 };
    CHECK(Rumble_SelectProto(u) == RUMBLE_XINPUT_HID);
    u.outBits = 0; CHECK(Rumble_SelectProto(u) == RUMBLE_XINPUT_HID);
    u.outBits = 32; CHECK(Rumble_SelectProto(u) == RUMBLE_NONE);
    u.outBits = 64; u.outHasId = 1; CHECK(Rumble_SelectProto(u) == RUMBLE_NONE);
    // Marca conocida sin formato con fuente (Hori, PDP, instrumentos de PS3): lo de la 5.3 si
    // el descriptor lo admite; nada si usa Report ID o su salida es mas corta.
    const u16 known[][2] = { { 0x0F0D, 0x0001 }, { 0x0E6F, 0x0109 }, { 0x12BA, 0x0100 }, { 0x0738, 0x8838 } };
    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); ++i) {
        RumblePadId k = { known[i][0], known[i][1], HID_FAMILY_GENERIC, 1, 0, 64, 0 };
        CHECK(Rumble_SelectProto(k) == RUMBLE_XINPUT_HID);
        CHECK(Rumble_UsbTiming(Rumble_SelectProto(k), false).onlyIfAsked == 1u);
        k.outBits = 32; CHECK(Rumble_SelectProto(k) == RUMBLE_NONE);
        k.outBits = 64; k.outHasId = 1; CHECK(Rumble_SelectProto(k) == RUMBLE_NONE);
    }
    // #60, Hitbox RP2040 y arcade de la tabla de SDL
    RumblePadId p60 = { 0x20D6, 0x576D, HID_FAMILY_GENERIC, 1, 0, 64, 1 };
    CHECK(Rumble_SelectProto(p60) == RUMBLE_PS3_VENDOR);
    const RumblePadId bigben = { 0x146B, 0x0902, HID_FAMILY_GENERIC, 1, 0, 64, 1 };
    CHECK(Rumble_SelectProto(bigben) == RUMBLE_PS3_VENDOR);
    p60.outBits = 32; CHECK(Rumble_SelectProto(p60) == RUMBLE_NONE);
    p60.outBits = 64;
    for (int out = 0; out < 2; ++out) {
        RumbleBuild b;
        memset(&b, 0, sizeof(b));
        b.proto = RUMBLE_PS3_VENDOR; b.hasOut = static_cast<u8>(out); b.left = 0x5A00; b.right = 0x1234; b.outBits = 64;
        RumblePlan p;
        const u8 on[8] = { 0x02, 0x08, 0x01, 0x5A, 0xFF, 0, 0, 0 }, off[8] = { 0x02, 0x08, 0, 0, 0xFF, 0, 0, 0 };
        CHECK(Rumble_BuildUsb(b, p) && p.count == 1 + out);
        for (int i = 0; i < p.count; ++i) CHECK(p.step[i].len == 8 && memcmp(p.step[i].data, on, 8) == 0);
        CHECK(p.step[0].via == (out ? RUMBLE_VIA_INT : RUMBLE_VIA_CTRL));
        CHECK(p.step[p.count - 1].via == RUMBLE_VIA_CTRL && p.step[p.count - 1].wValue == 0x0200);
        CHECK(!out || (p.step[1].flags & RUMBLE_FALLBACK));
        b.left = b.right = 0;
        CHECK(Rumble_BuildUsb(b, p) && memcmp(p.step[0].data, off, 8) == 0);
    }
    // #38: informe 5 completo y refresco corto solo en V1
    {
        RumbleBuild b;
        memset(&b, 0, sizeof(b));
        b.proto = RUMBLE_FLYDIGI; b.hasOut = 1; b.left = 0x8000; b.right = 0x4000;
        RumblePlan p;
        u8 v1[32] = { 0x05, 0x0F, 0x80, 0x40 };
        CHECK(Rumble_BuildUsb(b, p) && p.count == 2 && p.step[0].len == 32 && memcmp(p.step[0].data, v1, 32) == 0);
        CHECK(p.step[1].via == RUMBLE_VIA_CTRL && p.step[1].wValue == 0x0205 && (p.step[1].flags & RUMBLE_FALLBACK));
        CHECK(Rumble_UsbTiming(RUMBLE_FLYDIGI, false, true).refreshMs == 50u);
        CHECK(Rumble_UsbTiming(RUMBLE_FLYDIGI, false).refreshMs == 450u);
    }
    RumblePadId hb = { 0x2E8A, 0x0003, HID_FAMILY_GENERIC, 1, 0, 64, 1 };
    CHECK(Rumble_SelectProto(hb) == RUMBLE_NONE);
    RumblePadId hb4 = { 0x0C12, 0x0EF6, HID_FAMILY_GENERIC, 1, 1, 256, 0 };
    CHECK(Rumble_SelectProto(hb4) == RUMBLE_NONE);
    // 8BitDo con o sin Report ID: lo de siempre
    RumblePadId e = { 0x2DC8, 0x3106, HID_FAMILY_GENERIC, 1, 1, 40, 0 };
    CHECK(Rumble_SelectProto(e) == RUMBLE_XINPUT_HID);

    // Capacidades de los licenciados (SDL_hidapi_ps4.c y ps5.c)
    u8 rep[48];
    memset(rep, 0, sizeof(rep));
    rep[0] = 3; rep[2] = 0x27; rep[4] = 0x08;
    CHECK(Rumble_LicensedPadVibrates(PADT_PS4, 0x0F0D, 0x00EE, rep, 48));
    CHECK(!Rumble_LicensedPadVibrates(PADT_PS5, 0x0F0D, 0x0163, rep, 48));
    CHECK(!Rumble_LicensedPadVibrates(PADT_PS4, 0x0F0D, 0x00EE, rep, 47));
    rep[4] = 0x07; CHECK(!Rumble_LicensedPadVibrates(PADT_PS4, 0x0F0D, 0x00EE, rep, 48));
    rep[2] = 0x28; rep[4] = 0x08; CHECK(Rumble_LicensedPadVibrates(PADT_PS5, 0x0F0D, 0x0163, rep, 48));
    CHECK(Rumble_LicensedPadVibrates(PADT_PS4, 0x1532, 0x1000, NULL, 0));
    CHECK(!Rumble_LicensedPadVibrates(PADT_PS5, 0x1532, 0x100B, NULL, 0));
    CHECK(Rumble_LicensedPadVibrates(PADT_PS5, 0x3285, 0x0D19, NULL, 0));
}

// Vectores sacados a mano de las tablas de SDL_hidapi_switch.c.
static void TestSwitch() {
    struct { u16 low, high; u8 b[4]; } v[] = {
        { 0, 0, { 0x00, 0x01, 0x40, 0x40 } },
        { 0xFFFF, 0xFFFF, { 0x74, 0xC8, 0x3D, 0x72 } },
        { 0x8000, 0x4000, { 0x74, 0x48, 0x3D, 0x62 } },
        { 514, 514, { 0x74, 0x02, 0xBD, 0x40 } },
        { 515, 0, { 0x74, 0x00, 0x3D, 0x41 } },
        { 0, 7372, { 0x74, 0x1E, 0x3D, 0x40 } },
        { 7372, 0, { 0x74, 0x00, 0xBD, 0x47 } },
        { 64315, 64316, { 0x74, 0xC8, 0xBD, 0x71 } },
        { 1, 0, { 0x74, 0x00, 0xBD, 0x40 } },
    };
    for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); ++i) {
        u8 o[8];
        SwitchRumble_Encode(v[i].low, v[i].high, o);
        if (memcmp(o, v[i].b, 4) != 0) printf("  vector %u: %02X %02X %02X %02X\n", i, o[0], o[1], o[2], o[3]);
        CHECK(memcmp(o, v[i].b, 4) == 0 && memcmp(o, o + 4, 4) == 0);
    }
    // Nunca pasa de los maximos seguros y crece con la fuerza.
    int prevH = -1, prevL = -1;
    for (u32 a = 1; a <= 0xFFFF; ++a) {
        u8 o[8];
        SwitchRumble_Encode(static_cast<u16>(a), static_cast<u16>(a), o);
        const int h = o[1], l = (o[3] << 1) | (o[2] >> 7);
        if (h < prevH || l < prevL || h > 0xC8 || o[3] > 0x72 || (o[1] & 1)) { CHECK(!"rampa"); break; }
        prevH = h; prevL = l;
    }
    CHECK(prevH == 0xC8);
}

static void TestBle() {
    u8 o[8];
    Rumble_BuildXboxBle(0x1234, 0, o);
    CHECK(o[0] == 3 && o[1] == 0 && o[2] == 0 && o[3] == 7 && o[4] == 0 && o[5] == 0xFF && !o[6] && !o[7]);
    int prev = 0;
    for (u32 a = 0; a <= 0xFFFF; ++a) {
        Rumble_BuildXboxBle(static_cast<u16>(a), static_cast<u16>(a), o);
        if (o[3] < prev || o[3] > 100 || o[4] != o[3]) { CHECK(!"BLE no crece"); break; }
        prev = o[3];
    }
    CHECK(prev == 100);
}

// Primer informe de salida que declara el descriptor.
static void TestDescriptor() {
    static const u8 noId[] = { 0x05, 1, 0x09, 4, 0xA1, 1, 0x75, 8, 0x95, 2, 0x09, 0x30, 0x09, 0x31, 0x81, 2,
                               0x06, 0, 0xFF, 0x09, 1, 0x95, 7, 0x91, 2, 0xC0 };
    static const u8 ids[] = { 0x05, 1, 0x09, 5, 0xA1, 1, 0x85, 1, 0x75, 8, 0x95, 2, 0x09, 0x30, 0x09, 0x31, 0x81, 2,
                              0x85, 5, 0x09, 1, 0x95, 1, 0x91, 2, 0x95, 3, 0x91, 2, 0x85, 6, 0x95, 60, 0x91, 2, 0xC0 };
    static HidDeviceInfo i;
    CHECK(Hid_ParseReportDescriptor(noId, sizeof(noId), i));
    CHECK(i.outputFirstId == 0 && i.outputFirstBits == 56);
    CHECK(Hid_ParseReportDescriptor(ids, sizeof(ids), i));
    CHECK(i.outputFirstId == 5 && i.outputFirstBits == 32 && i.outputMaxBits == 480);
}

int main(int argc, char** argv) {
    TestBrands();
    TestSwitch();
    TestBle();
    TestDescriptor();

    char path[600];
    _snprintf(path, sizeof(path) - 1, "%s\\cambios.txt", argc > 1 ? argv[1] : ".");
    path[sizeof(path) - 1] = 0;
    g_list = fopen(path, "w");
    int ids = 0;
    for (unsigned i = 0; i < sizeof(kHidProfiles) / sizeof(kHidProfiles[0]); ++i, ++ids)
        Compare(kHidProfiles[i].vid, kHidProfiles[i].pid ? kHidProfiles[i].pid : 0xFFF1);
    for (unsigned i = 0; i < sizeof(kRumbleBrands) / sizeof(kRumbleBrands[0]); ++i, ++ids)
        Compare(kRumbleBrands[i].vid, kRumbleBrands[i].pid);
    unsigned at = 0;
    for (unsigned g = 0; g < sizeof(kPadGroups) / sizeof(kPadGroups[0]); ++g)
        for (unsigned k = 0; k < kPadGroups[g].count; ++k, ++at, ++ids) {
            CHECK(PadType_Lookup(kPadGroups[g].vid, kPadPids[at]) == kPadGroups[g].type);
            Compare(kPadGroups[g].vid, kPadPids[at]);
        }
    CHECK(at == sizeof(kPadPids) / sizeof(kPadPids[0]));
    CHECK(PadType_Lookup(0x1234, 0x5678) == PADT_UNKNOWN);
    if (g_list) fclose(g_list);

    // Las familias propias no cambian de decodificacion por la tabla de SDL.
    CHECK(Hid_DetectFamily(0x0F0D, 0x00EE) == HID_FAMILY_GENERIC && Hid_DetectFamily(0x054C, 0x09CC) == HID_FAMILY_PS4);

    printf("  %d VID:PID: %d combinaciones iguales y %d con otros bytes; por formato:", ids, g_same, g_changed);
    for (int i = 0; i < 32; ++i) if (g_byProto[i]) printf(" %d=%d", i, g_byProto[i]);
    printf("\n  tabla de SDL: %u bytes\n", static_cast<unsigned>(sizeof(kPadGroups) + sizeof(kPadPids)));
    return Finish("test_rumble_proto");
}
