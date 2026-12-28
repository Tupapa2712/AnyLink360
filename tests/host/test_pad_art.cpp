// SPDX-License-Identifier: GPL-3.0-or-later
// Dibujos de mandos: cual toca a cada mando, que se enciende, sitio en el atlas y memoria.
// Con un segundo argumento guarda ahi una captura de cada dibujo.
#include "x12a_test.h"
#include "screen_shot.h"
#include "pad_view.h"
#include "src/pad_map.h"
#include "src/native_pad.h"
#include "src/hid_device_class_policy.h"

static PadArtId Dev(u16 vid, u16 pid, u8 model = 0, u8 proto = 0, u8 cls = 0, u8 nk = 0, u8 ne = 0, u8 sub = 0) {
    PadArtDevice d; memset(&d, 0, sizeof(d));
    d.vid = vid; d.pid = pid; d.model = model; d.protocol = proto; d.hidClass = cls; d.nativeKind = nk; d.nativeExt = ne; d.xinputSubtype = sub;
    return PadArt_ForDevice(d);
}
static void TestChoice() {
    CHECK(Dev(0x1234, 0x5678) == PAD_ART_GENERIC && Dev(0, 0) == PAD_ART_GENERIC);
    CHECK(Dev(0x045E, 0x028E) == PAD_ART_XBOX360 && Dev(0x045E, 0x0B13) == PAD_ART_XBOXONE);
    CHECK(Dev(0x054C, 0x0268) == PAD_ART_PS3 && Dev(0x054C, 0x09CC) == PAD_ART_PS4 && Dev(0x054C, 0x0CE6) == PAD_ART_PS5);
    CHECK(Dev(0x057E, 0x2009) == PAD_ART_SWITCH_PRO && Dev(0x057E, 0x2006) == PAD_ART_JOYCON && Dev(0x057E, 0x200E) == PAD_ART_JOYCON && Dev(0x057E, 0x2019) == PAD_ART_N64);
    CHECK(Dev(0x057E, 0x0306) == PAD_ART_WIIMOTE && Dev(0x057E, 0x0306, 0, 0, 0, NATIVE_WII, WII_EXT_NUNCHUK) == PAD_ART_NUNCHUK);
    CHECK(Dev(0x057E, 0x0306, 0, 0, 0, NATIVE_WII, WII_EXT_CLASSIC_PRO) == PAD_ART_WII_CLASSIC && Dev(0x057E, 0x0330) == PAD_ART_WIIU_PRO && Dev(0x057E, 0x0337) == PAD_ART_GAMECUBE);
    CHECK(Dev(0x2DC8, 0x6001) == PAD_ART_RETRO && Dev(0x0F0D, 0x0016) == PAD_ART_FIGHTSTICK);
    CHECK(Dev(0x12BA, 0x0100, 0, 0, HID_CLASS_GUITAR) == PAD_ART_GUITAR && Dev(0x12BA, 0x0210, 0, 0, HID_CLASS_DRUMS) == PAD_ART_DRUMS && Dev(0x046D, 0xC24F, 0, 0, HID_CLASS_WHEEL) == PAD_ART_WHEEL);
    CHECK(Dev(0x045E, 0x028E, 0, 0, 0, 0, 0, 3) == PAD_ART_FIGHTSTICK && Dev(0x045E, 0x028E, 0, 0, 0, 0, 0, 7) == PAD_ART_GUITAR && Dev(0x045E, 0x028E, 0, 0, 0, 0, 0, 1) == PAD_ART_XBOX360);
    CHECK(Dev(0x1234, 0x5678, 0, HID_PROTO_PS4) == PAD_ART_PS4);
    for (int l = 0; l < PAD_LAYOUT_COUNT; ++l) CHECK(PadArt_ForLayout(static_cast<PadDiagramLayout>(l)) < PAD_ART_COUNT);
}
static void TestSheets() {
    for (int i = 0; i < PAD_ART_COUNT; ++i) {
        const PadArtSheet& s = PadArt_Sheet(static_cast<PadArtId>(i));
        CHECK(s.count > 8 && s.count < 32);
        for (int a = 0; a < s.count; ++a) {
            const PadArtPart& p = s.parts[a];
            CHECK(p.ctl < PAC_COUNT && p.x >= 0 && p.y >= 0 && p.w > 0 && p.h > 0 && p.x + p.w <= PAD_ART_W && p.y + p.h <= PAD_ART_H);
            CHECK(p.u >= 0 && p.v >= 0 && p.u + p.w <= s.atlasW && p.v + p.h <= s.atlasH);
            for (int b = 0; b < a; ++b) {
                const PadArtPart& q = s.parts[b];
                CHECK(p.u + p.w <= q.u || q.u + q.w <= p.u || p.v + p.h <= q.v || q.v + q.h <= p.v);
                CHECK(p.ctl != q.ctl);
            }
        }
        for (int which = 0; which < 2; ++which) {
            int w = 0, h = 0; unsigned char* px = PadArt_Decode(s, which, w, h);
            CHECK(px != NULL && w == (which ? s.atlasW : PAD_ART_W) && h == (which ? s.atlasH : PAD_ART_H));
            PadArt_Free(px);
        }
        int dx, dy;
        for (int t = -1; t <= PT_COUNT; ++t) { const int c = PadArt_ControlForTarget(static_cast<PadArtId>(i), t, dx, dy); CHECK(c == -1 || PadArt_FindPart(s, c) != NULL); }
        CHECK(PadArt_ControlForTarget(static_cast<PadArtId>(i), PT_A, dx, dy) == PAC_A);
    }
    CHECK(&PadArt_Sheet(static_cast<PadArtId>(99)) == &PadArt_Sheet(PAD_ART_GENERIC));
}
static void TestLevels() {
    float v[PAC_COUNT]; PadArtState st; memset(&st, 0, sizeof(st));
    PadArt_Levels(PAD_ART_XBOX360, st, v); for (int i = 0; i < PAC_COUNT; ++i) CHECK(v[i] == 0.0f);
    st.buttons = 0x1400; st.lt = 255; st.rt = 51; PadArt_Levels(PAD_ART_XBOX360, st, v);
    CHECK(v[PAC_A] == 1 && v[PAC_GUIDE] == 1 && v[PAC_LT] == 1 && v[PAC_RT] > .19f && v[PAC_RT] < .21f && v[PAC_B] == 0);
    memset(&st, 0, sizeof(st)); st.buttons = 0x8201; PadArt_Levels(PAD_ART_DRUMS, st, v); CHECK(v[PAC_CYMBAL_Y] == 1 && v[PAC_Y] == 0);
    st.buttons = 0x8080; PadArt_Levels(PAD_ART_DRUMS, st, v); CHECK(v[PAC_CYMBAL_Y] == 0 && v[PAC_Y] == 1);
    // Wii: se enciende el boton fisico aunque el modo horizontal o el emulador den otra cosa.
    memset(&st, 0, sizeof(st)); st.native = true; st.buttons = 0x1000; st.nativeButtons = NB_BIT(NB_WM_2) | NB_BIT(NB_C);
    PadArt_Levels(PAD_ART_NUNCHUK, st, v); CHECK(v[PAC_Y] == 1 && v[PAC_A] == 0 && v[PAC_LB] == 1);
    st.nativeButtons = NB_BIT(NB_A) | NB_BIT(NB_L); PadArt_Levels(PAD_ART_WII_CLASSIC, st, v); CHECK(v[PAC_B] == 1 && v[PAC_LB] == 1 && v[PAC_LT] == 0);
    PadArt_Levels(PAD_ART_GAMECUBE, st, v); CHECK(v[PAC_A] == 1 && v[PAC_LT] == 1);
    memset(&st, 0, sizeof(st)); st.rx = -32768; PadArt_Levels(PAD_ART_GUITAR, st, v); CHECK(v[PAC_WHAMMY] == 0);
    st.rx = 32767; PadArt_Levels(PAD_ART_GUITAR, st, v); CHECK(v[PAC_WHAMMY] == 1);
}
static void TestDraw(const char* dir) {
    XboxClassicRenderer r; PadView view; PadArtState idle, busy; memset(&idle, 0, sizeof(idle)); idle.rx = 0;
    g_fakeRaster = dir != NULL;
    static const int kSize[2][2] = { { 1280, 720 }, { 640, 480 } };
    for (int m = 0; m < 2; ++m) {
        CHECK(ShotInit(r, kSize[m][0], kSize[m][1])); const int own = g_fakeTextures;
        for (int i = 0; i < PAD_ART_COUNT; ++i) for (int k = 0; k < 3; ++k) {
            const PadArtId id = static_cast<PadArtId>(i);
            busy = idle; busy.buttons = 0x1000 | 0x0200 | 0x0001 | 0x0010 | 0x0400; busy.lt = 150; busy.rt = 255; busy.lx = 20000; busy.ly = 20000; busy.rx = -30000; busy.ry = -9000;
            if (id == PAD_ART_DRUMS) busy.buttons = 0x8201 | 0x2000 | 0x0100;
            if (id == PAD_ART_GUITAR) { busy.rx = 32767; busy.buttons = 0x3000 | 1; }
            PadMark mark; mark.ctl = PadArt_ControlForTarget(id, k ? PT_LS_RIGHT : PT_A, mark.dx, mark.dy);
            r.BeginFrame(); r.DrawRectGrad(0, 0, static_cast<float>(r.GetWidth()), static_cast<float>(r.GetHeight()), 0xFF0C2A12u, 0xFF041008u);
            view.Draw(r, id, 0, 0, static_cast<float>(r.GetWidth()), static_cast<float>(r.GetHeight()), k == 1 ? busy : idle, k == 2 ? &mark : NULL, 0.26f);
            r.EndFrame();
            CHECK(view.Loaded() == id && g_fakeTextures == own + 2);
            CHECK(g_fakeTextureBytes < 2200000u + (r.Compact() ? 500000u : 0u));     // mas la letra suavizada de SD
            if (dir) { char p[300]; sprintf(p, "%s\\%dx%d_%02d_%d.bmp", dir, kSize[m][0], kSize[m][1], i, k); CHECK(ShotSave(p)); }
        }
        // Sin memoria para el dibujo: controles sueltos, sin texturas a medias y sin reintentar.
        view.Release(r); CHECK(g_fakeTextures == own);
        g_fakeFailTextures = true; r.BeginFrame(); PadView poor; poor.Draw(r, PAD_ART_PS5, 0, 0, 400, 300, busy, NULL, 0); r.EndFrame();
        g_fakeFailTextures = false; CHECK(poor.Loaded() == PAD_ART_COUNT && g_fakeTextures == own);
        poor.Draw(r, PAD_ART_PS5, 0, 0, 400, 300, busy, NULL, 0); CHECK(g_fakeTextures == own);
    }
    r.Shutdown();
}
int main(int argc, char** argv) {
    TestChoice(); TestSheets(); TestLevels(); TestDraw(argc > 2 ? argv[2] : NULL);
    return Finish("test_pad_art");
}
