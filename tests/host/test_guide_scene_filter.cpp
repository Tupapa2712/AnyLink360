// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for #66 (vk.xex crash with guide_quick_panel=1).
//   g++ -std=c++11 -Wall -I. tests/test_guide_scene_filter.cpp -o test_guide_scene_filter
#include <stdio.h>
#include <stdint.h>
#include <wchar.h>
#include "src/guide_hook_policy.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main() {
    const GuideSceneCaller U = GUIDE_SCENE_CALLER_UNKNOWN, H = GUIDE_SCENE_CALLER_HUD, D = GUIDE_SCENE_CALLER_DENY;
    // Guide scenes (hud.xex resources) are walked.
    CHECK(GuideScene_ShouldWalk(U, L"section://81AA0000,hud#", L"GuideMain.xur", true, false, 0u));
    CHECK(GuideScene_ShouldWalk(U, L"SECTION://81AA0000,HUD#", L"x.xur", true, false, 0u));
    CHECK(GuideScene_ShouldWalk(H, L"", L"", true, false, 0u));              // caller proven inside hud.xex
    CHECK(GuideScene_ShouldWalk(H, NULL, NULL, true, false, 0u));
    // The #66 case: vk.xex keyboard scene is never walked.
    CHECK(!GuideScene_ShouldWalk(U, L"section://917D0000,vk#", L"Keyboard.xur", true, false, 0u));
    CHECK(!GuideScene_ShouldWalk(D, L"section://81AA0000,hud#", L"x.xur", true, false, 0u));
    CHECK(!GuideScene_ShouldWalk(H, L"section://917D0000,vk#", L"x.xur", true, false, 0u)); // deny wins
    // Unknown scenes (Aurora skins, other apps, NULL paths) are left alone: fail-closed.
    CHECK(!GuideScene_ShouldWalk(U, L"file://Hdd1:/Aurora/Skins/default.xzp#", L"main.xur", true, false, 0u));
    CHECK(!GuideScene_ShouldWalk(U, NULL, NULL, true, false, 0u));
    CHECK(!GuideScene_ShouldWalk(U, L"section://81AA0000,shud#", L"x", true, false, 0u)); // not ",hud#"
    // Off switches.
    CHECK(!GuideScene_ShouldWalk(H, L"section://1,hud#", L"x", false, false, 0u)); // guide_quick_panel=0
    CHECK(!GuideScene_ShouldWalk(H, L"section://1,hud#", L"x", true, true, 0u));   // Cloud Gaming Mode
    CHECK(!GuideScene_ShouldWalk(H, L"section://1,hud#", L"x", true, false, 1u));  // title process
    // Unterminated / very long strings stop at the scan limit.
    static wchar_t longPath[600];
    for (int i = 0; i < 599; ++i) longPath[i] = L'a';
    longPath[599] = 0;
    CHECK(!GuideScene_ShouldWalk(U, longPath, NULL, true, false, 0u));
    printf("test_guide_scene_filter: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
