// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Recorrido fijo por la cadena de entrada: mapeo, volantes, remapeo general y juegos. La
// prueba lo pasa sin perfiles y compara su huella con la que dio el codigo del commit
// 01da5ac, el anterior a los perfiles, con este mismo recorrido.
static u32 g_gold = 2166136261u;
static void Gold(const HidPadState& st) {
    const u8* p = reinterpret_cast<const u8*>(&st);
    for (size_t i = 0; i < sizeof(st); ++i) g_gold = (g_gold ^ p[i]) * 16777619u;
}
template <class Chain> static void GoldenRun(const char* dir, Chain chain) {
    static const char* const kCfg[4] = {
        "a = button 9\nhotkey = button 0 + button 1\nlefttrigger = axis 5 full\ndeadzone.left = 12\ncurve.right = 1\n",
        "invert.lefty = 1\ndeadzone.right = 30\n[title:4D5307E6]\nb = button 0\ncurve.left = 2\ninvert.rightx = 1\n",
        "complete = 1\na = button 3\nleftanalogup = axis 5 -1\nwhammy = axis 2 full\n", "" };
    static const u16 kPid[6] = { 1, 2, 3, 4, 5, 6 };
    char p[300];
    sprintf(p, "%s\\mappings", dir); CreateDirectoryA(dir, NULL); CreateDirectoryA(p, NULL);
    for (int i = 0; i < 4; ++i) {
        sprintf(p, "%s\\mappings\\4321_%04X.cfg", dir, kPid[i]);
        FILE* f = fopen(p, "wb"); if (f) { fputs(kCfg[i], f); fclose(f); }
    }
    PadModes_Init(dir); Periph_Init(dir); PadMap_Init(dir); Remap_Reset();
    HidDeviceInfo info; char n[24];
    u32 seed = 77u;
#define GR() (seed = seed * 1664525u + 1013904223u, seed >> 8)
    for (int round = 0; round < 1200; ++round) {
        if (round % 40 == 0) {
            const u32 t = (round / 40) % 3 == 1 ? 0x4D5307E6u : (round / 40) % 3 == 2 ? 0x415607D1u : 0xFFFE07D1u;
            PadModes_SetTitle(t); Periph_SetTitle(t);
        }
        if (round == 600) Remap_Set(2, 5);
        if (round == 700) { Remap_SetSwapAB(true); Remap_SetAxis(REMAP_AXIS_LX, REMAP_AXIS_SRC_RX, true); }
        if (round == 900) Remap_Reset();
        const int d = round % 6;
        info = GoldenInfo(0x4321, kPid[d]);
        for (int i = 0; i < 12; ++i) {
            u8 r[7];
            for (int k = 0; k < 7; ++k) r[k] = static_cast<u8>(GR());
            if (i < 4) { r[0] &= 3u; r[1] = 0u; }
            r[2] = static_cast<u8>(r[2] % 9u);
            HidPadState st; memset(&st, 0, sizeof(st));
            if (!Hid_DecodeGamepad(info, r, 7, st)) continue;
            chain(static_cast<u8>(1 + d % 2), static_cast<u32>(d), info, r, st);
            Gold(st);
            if (i == 2) PadMap_Tick(n);
        }
    }
#undef GR
    Remap_Reset();
}
