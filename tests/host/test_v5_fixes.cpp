// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression tests for AnyLink 360 v5.0 fixes (#18, #33, #36, #45, #46, #47, #48, #50, #52).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <direct.h>

#include "src/hid_parse.h"
#include "src/hid_stability_policy.h"
#include "src/usb_filter.h"
#include "src/bt_chipset.h"
#include "src/firmware_store.h"
#include "src/ble_link.h"
#include "src/ble_hogp.h"
#include "src/bt_stack.h"
#include "src/bt_hid.h"
#include "src/lang.h"
#include "src/launch_ini_editor.h"
#include "src/logger.h"
#include "src/config_store.h"
#include "src/guide_hook_policy.h"
#include "src/config_save_policy.h"
#include "src/ampjack/xbox360/hud_fetch_policy.h"
#include "src/ampjack/xbox360/hud_visibility_policy.h"
#include "src/ampjack/xbox360/hud_scanout_policy.h"
#include "src/enet_nic_policy.h"
#include "src/xbox_hook_policy.h"
#include "src/bt_audio_reconnect_policy.h"
#include "src/cloud_compat_policy.h"
#include "src/ampjack/core/gip_rsa.h"
#include "rsa_v1_vector.h"
#include <ctype.h>

// Minimal host stubs for runtime/logger symbols used by plugin modules.
void LogInfo(const char*, ...) {}
void LogError(const char*, ...) {}
void ShowConsoleNotification(const wchar_t*) {}
void Kbm_UpdateKeyboard(const HidKeyboardState&) {}
void Kbm_UpdateMouse(const HidMouseState&) {}
void Remap_Apply(HidPadState&) {}
bool Remap_IsCustom() { return false; }
bool Hid_DecodeKeyboardBoot(const u8*, u16, HidKeyboardState&) { return false; }
bool Hid_DecodeMouseBoot(const u8*, u16, HidMouseState&) { return false; }

static int g_checks = 0;
static int g_fails = 0;
static void ck(bool cond, const char* msg) {
    ++g_checks;
    if (!cond) {
        ++g_fails;
        printf("FAIL: %s\n", msg);
    }
}

static void TestXbox360HidInput() {
    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    info.vid = 0x045Eu;
    info.pid = 0x028Eu;
    info.kind = HID_KIND_GAMEPAD;
    info.family = HID_FAMILY_GENERIC;
    const u16 buttons[] = {
        0x0001u, 0x0002u, 0x0004u, 0x0008u, 0x0010u, 0x0020u,
        0x0040u, 0x0080u, 0x0100u, 0x0200u, 0x0400u,
        0x1000u, 0x2000u, 0x4000u, 0x8000u
    };
    u8 report[20] = { 0x00u, 0x14u };
    HidPadState pad;
    for (unsigned i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        report[2] = static_cast<u8>(buttons[i] & 0xFFu);
        report[3] = static_cast<u8>(buttons[i] >> 8);
        const bool ok = Hid_DecodeGamepad(info, report, sizeof(report), pad);
        ck(ok && pad.buttons == buttons[i],
           "#45 XInput HID synthetic report preserves one button without phantoms");
    }

    report[2] = 0;
    report[3] = 0x40u;
    report[4] = 25u; report[5] = 200u;
    report[6] = 0; report[7] = 0x80u;
    report[8] = 0xFFu; report[9] = 0x7Fu;
    u8 withId[21] = { 0x01u };
    memcpy(withId + 1, report, sizeof(report));
    ck(Hid_DecodeGamepad(info, withId, sizeof(withId), pad) &&
       pad.buttons == 0x4000u && pad.leftTrigger == 25u && pad.rightTrigger == 200u &&
       pad.leftX == -32768 && pad.leftY == 32767,
       "#45 XInput HID prefixed report preserves buttons, triggers and axes");
    ck(UsbFilter_ShouldClaim(0x045Eu, 0x028Eu, 0xFFu, 0x03u, 0u, 0u, 0u,
                             false, false, false, true) &&
       !UsbFilter_ShouldClaim(0x045Eu, 0x028Eu, 0xFFu, 0xFFu, 0x5Du, 0x01u, 0u,
                              false, false, false, true),
       "#45 only HID interface is claimed, native XInput remains untouched");
}

// ---------------------------------------------------------------------------
// 1. Test #45: ShanWan 2563:0575 short report (reportIds=0, byte0=0x01) must
//    NOT mis-trigger DecodePs3(), while genuine 49-byte Sony DS3 still works.
// ---------------------------------------------------------------------------
static void TestShanWan0575VsDs3() {
    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    info.vid = 0x2563u;
    info.pid = 0x0575u;
    info.kind = HID_KIND_GAMEPAD;
    info.family = HID_FAMILY_PS3;
    info.hasReportIds = 0u;
    info.fieldCount = 2u;
    info.buttonCount = 12u;
    // Field 0: button 1 at bit 0 (expanded by Hid_ParseReportDescriptor with usage=1)
    info.fields[0].reportType = 0;
    info.fields[0].reportId = 0;
    info.fields[0].usagePage = 0x09u;
    info.fields[0].usage = 1u;
    info.fields[0].usageMin = 1u;
    info.fields[0].usageMax = 1u;
    info.fields[0].logicalMin = 0;
    info.fields[0].logicalMax = 1;
    info.fields[0].bitOffset = 0u;
    info.fields[0].bitSize = 1u;
    info.fields[0].count = 1u;
    info.fields[0].flags = HID_FIELD_VARIABLE;
    // Field 1: X axis at byte 3 (bit 24)
    info.fields[1].reportType = 0;
    info.fields[1].reportId = 0;
    info.fields[1].usagePage = 0x01u;
    info.fields[1].usage = 0x30u;
    info.fields[1].usageMin = 0x30u;
    info.fields[1].usageMax = 0x30u;
    info.fields[1].logicalMin = 0;
    info.fields[1].logicalMax = 255;
    info.fields[1].bitOffset = 24u;
    info.fields[1].bitSize = 8u;
    info.fields[1].count = 1u;
    info.fields[1].flags = HID_FIELD_VARIABLE;

    // 19-byte ShanWan report: button 1 pressed (byte0=0x01), hat=0x0F, sticks centered 0x80.
    // Previously byte0==0x01 triggered DecodePs3 -> read 0x80 as Square/PS/Dpad!
    u8 shanwan[19];
    memset(shanwan, 0, sizeof(shanwan));
    shanwan[0] = 0x01u; // single button 1
    shanwan[1] = 0x00u;
    shanwan[2] = 0x0Fu; // neutral hat
    shanwan[3] = 0x80u;
    shanwan[4] = 0x80u;
    shanwan[5] = 0x80u;
    shanwan[6] = 0x80u;

    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    const bool ok = Hid_DecodeGamepad(info, shanwan, sizeof(shanwan), pad);
    ck(ok, "#45 ShanWan 2563:0575 decodes cleanly");
    ck(pad.rawButtons == 0x01u, "#45 ShanWan single button 1 does NOT trigger phantom PS3 buttons");
    ck((pad.buttons & HID_PAD_GUIDE_BIT) == 0u, "#45 ShanWan no phantom Guide/PS button");

    // Genuine 49-byte Sony DualShock 3 report (0x01 + 48 bytes) still decodes via DecodePs3.
    HidDeviceInfo ds3;
    memset(&ds3, 0, sizeof(ds3));
    ds3.vid = 0x054Cu;
    ds3.pid = 0x0268u;
    ds3.kind = HID_KIND_GAMEPAD;
    ds3.family = HID_FAMILY_PS3;
    ds3.hasReportIds = 1u;
    u8 ds3Rep[49];
    memset(ds3Rep, 0, sizeof(ds3Rep));
    ds3Rep[0] = 0x01u;
    ds3Rep[3] = 0x40u; // Cross -> A (0x1000)
    ds3Rep[6] = 0x80u; ds3Rep[7] = 0x80u; ds3Rep[8] = 0x80u; ds3Rep[9] = 0x80u;
    HidPadState ds3Pad;
    memset(&ds3Pad, 0, sizeof(ds3Pad));
    ck(Hid_DecodeGamepad(ds3, ds3Rep, sizeof(ds3Rep), ds3Pad), "DS3 49B still decodes");
    ck((ds3Pad.buttons & 0x1000u) != 0u, "DS3 Cross maps to A");

    // Short 19B PS3 report WITH hasReportIds=1 (short PS3 clone) still decodes via DecodePs3.
    HidDeviceInfo shortPs3;
    memset(&shortPs3, 0, sizeof(shortPs3));
    shortPs3.vid = 0x054Cu;
    shortPs3.pid = 0x0268u;
    shortPs3.kind = HID_KIND_GAMEPAD;
    shortPs3.family = HID_FAMILY_PS3;
    shortPs3.hasReportIds = 1u;
    shortPs3.fieldCount = 4u;
    u8 shortPs3Rep[19];
    memset(shortPs3Rep, 0, sizeof(shortPs3Rep));
    shortPs3Rep[0] = 0x01u;
    shortPs3Rep[2] = 0x08u; // Start -> 0x0010
    shortPs3Rep[3] = 0x40u; // Cross -> A (0x1000)
    shortPs3Rep[6] = 0x80u; shortPs3Rep[7] = 0x80u; shortPs3Rep[8] = 0x80u; shortPs3Rep[9] = 0x80u;
    HidPadState shortPad;
    memset(&shortPad, 0, sizeof(shortPad));
    ck(Hid_DecodeGamepad(shortPs3, shortPs3Rep, sizeof(shortPs3Rep), shortPad),
       "DecodePs3 guard: short 19B PS3 with hasReportIds=1 still decodes");
    ck((shortPad.buttons & 0x1000u) != 0u && (shortPad.buttons & 0x0010u) != 0u,
       "DecodePs3 guard: short 19B PS3 Cross+Start decoded");

    // Short 19B PS3 report with fieldCount==0 (no descriptor) also still uses DecodePs3.
    shortPs3.hasReportIds = 0u;
    shortPs3.fieldCount = 0u;
    memset(&shortPad, 0, sizeof(shortPad));
    ck(Hid_DecodeGamepad(shortPs3, shortPs3Rep, sizeof(shortPs3Rep), shortPad),
       "DecodePs3 guard: short 19B PS3 with fieldCount==0 still decodes");
    ck((shortPad.buttons & 0x1000u) != 0u, "DecodePs3 guard: fieldCount==0 Cross decoded");
}

// ---------------------------------------------------------------------------
// 1b. Test #35: DS4 USB (0x01) and BT (0x11) Start/Back/Guide mapping for OG Xbox.
// ---------------------------------------------------------------------------
static void TestDs4OgXboxStartAndGuide() {
    HidDeviceInfo ds4;
    memset(&ds4, 0, sizeof(ds4));
    ds4.vid = 0x054Cu;
    ds4.pid = 0x09CCu;
    ds4.kind = HID_KIND_GAMEPAD;
    ds4.family = HID_FAMILY_PS4;
    ds4.hasReportIds = 1u;

    // DS4 USB report 0x01: byte 5 = hat(0x08 neutral), byte 6 = Share(0x10) | Options(0x20), byte 7 = PS(0x01)
    u8 usbRep[64];
    memset(usbRep, 0, sizeof(usbRep));
    usbRep[0] = 0x01u;
    usbRep[1] = 0x80u; usbRep[2] = 0x80u; usbRep[3] = 0x80u; usbRep[4] = 0x80u;
    usbRep[5] = 0x08u; // neutral hat
    usbRep[6] = 0x20u; // Options -> Start (0x0010)
    usbRep[7] = 0x01u; // PS -> Guide (0x0400)
    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    ck(Hid_DecodeGamepad(ds4, usbRep, sizeof(usbRep), pad), "#35 DS4 USB 0x01 decodes");
    ck((pad.buttons & 0x0010u) != 0u, "#35 DS4 USB Options maps to XINPUT_GAMEPAD_START (0x0010)");
    ck((pad.buttons & HID_PAD_GUIDE_BIT) != 0u, "#35 DS4 USB PS maps to HID_PAD_GUIDE_BIT (0x0400)");

    // DS4 BT full report 0x11: payload offset +2 (hat at [7], Share/Options at [8], PS at [9])
    u8 btRep[78];
    memset(btRep, 0, sizeof(btRep));
    btRep[0] = 0x11u;
    btRep[1] = 0xC0u;
    btRep[3] = 0x80u; btRep[4] = 0x80u; btRep[5] = 0x80u; btRep[6] = 0x80u;
    btRep[7] = 0x08u; // neutral hat
    btRep[8] = 0x30u; // Share (0x10) + Options (0x20)
    btRep[9] = 0x01u; // PS held
    memset(&pad, 0, sizeof(pad));
    ck(Hid_DecodeGamepad(ds4, btRep, sizeof(btRep), pad), "#35 DS4 BT 0x11 decodes");
    ck((pad.buttons & 0x0010u) != 0u, "#35 DS4 BT Options maps to Start (0x0010)");
    ck((pad.buttons & 0x0020u) != 0u, "#35 DS4 BT Share maps to Back (0x0020)");
    ck((pad.buttons & HID_PAD_GUIDE_BIT) != 0u, "#35 DS4 BT PS held keeps Guide bit (0x0400) asserted");
}

static void TestXiaomiBtGamepad() {
    u8 rep[21];
    memset(rep, 0, sizeof(rep));
    rep[0] = 0x04u;
    rep[4] = 0x0Fu; // neutral
    rep[5] = 0x80u; rep[6] = 0x80u; rep[7] = 0x80u; rep[8] = 0x80u;
    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    ck(Hid_DecodeXiaomiBt(rep, sizeof(rep), pad), "Xiaomi BT 0x04 decodes");
    ck(pad.buttons == 0u, "Xiaomi neutral buttons empty");
    ck(pad.leftX == 0 && pad.leftY == 0 && pad.rightX == 0 && pad.rightY == 0,
       "Xiaomi neutral sticks centered");
    ck(pad.hat == 0xFFu, "Xiaomi neutral hat");

    struct XiaomiButton {
        u8 byteIndex;
        u8 bit;
        u16 xinput;
        u32 raw;
        const char* name;
    };
    static const XiaomiButton buttons[] = {
        { 1u, 0x01u, 0x1000u, 1u << 0, "A" },
        { 1u, 0x02u, 0x2000u, 1u << 1, "B" },
        { 1u, 0x08u, 0x4000u, 1u << 2, "X" },
        { 1u, 0x10u, 0x8000u, 1u << 3, "Y" },
        { 1u, 0x40u, 0x0100u, 1u << 4, "LB" },
        { 1u, 0x80u, 0x0200u, 1u << 5, "RB" },
        { 2u, 0x04u, 0x0020u, 1u << 6, "Back" },
        { 2u, 0x08u, 0x0010u, 1u << 7, "Start" },
        { 2u, 0x20u, 0x0040u, 1u << 8, "L3" },
        { 2u, 0x40u, 0x0080u, 1u << 9, "R3" },
        { 20u, 0x01u, HID_PAD_GUIDE_BIT, 1u << 10, "Guide" },
    };
    for (unsigned int i = 0u; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        u8 r[21];
        memcpy(r, rep, sizeof(r));
        r[buttons[i].byteIndex] = buttons[i].bit;
        HidPadState p;
        memset(&p, 0, sizeof(p));
        Hid_DecodeXiaomiBt(r, sizeof(r), p);
        char name[96];
        _snprintf(name, sizeof(name) - 1, "Xiaomi %s maps to XInput", buttons[i].name);
        ck((p.buttons & buttons[i].xinput) != 0u, name);
        _snprintf(name, sizeof(name) - 1, "Xiaomi %s exposes raw button", buttons[i].name);
        ck((p.rawButtons & buttons[i].raw) != 0u, name);
    }

    for (u8 d = 0u; d < 8u; d += 2u) {
        u8 r[21];
        memcpy(r, rep, sizeof(r));
        r[4] = d;
        HidPadState p;
        memset(&p, 0, sizeof(p));
        Hid_DecodeXiaomiBt(r, sizeof(r), p);
        ck(p.hat == d, "Xiaomi D-Pad hat maps");
        const u16 expected = (d == 0u) ? 0x0001u : (d == 2u) ? 0x0008u : (d == 4u) ? 0x0002u : 0x0004u;
        ck((p.buttons & expected) != 0u, "Xiaomi D-Pad direction maps");
    }

    u8 full[21];
    memcpy(full, rep, sizeof(full));
    full[5] = 0xFFu; full[6] = 0xFFu; full[7] = 0x00u; full[8] = 0x00u;
    full[11] = 200u; full[12] = 150u; full[19] = 87u;
    memset(&pad, 0, sizeof(pad));
    Hid_DecodeXiaomiBt(full, sizeof(full), pad);
    ck(pad.leftX == 32512 && pad.leftY == -32512, "Xiaomi left stick axes");
    ck(pad.rightX == -32768 && pad.rightY == 32767, "Xiaomi right stick axes");
    ck(pad.leftTrigger == 200u && pad.rightTrigger == 150u, "Xiaomi triggers");
    ck(pad.battery == 87u, "Xiaomi battery");
    ck(!Hid_DecodeXiaomiBt(full, 20u, pad), "Xiaomi short report rejected");
    full[0] = 0x03u;
    ck(!Hid_DecodeXiaomiBt(full, sizeof(full), pad), "Xiaomi wrong report id rejected");
}

static void TestSteamController() {
    u8 rep[64];
    memset(rep, 0, sizeof(rep));
    rep[0] = 0x01u; rep[2] = 0x01u; rep[3] = 60u;
    HidPadState pad;
    memset(&pad, 0, sizeof(pad));
    ck(DecodeSteamControllerReport(rep, sizeof(rep), pad), "Steam wired report decodes");
    ck(pad.buttons == 0u, "Steam neutral buttons empty");

    struct SteamButton {
        u32 bit;
        u16 mask;
        u32 raw;
        const char* name;
    };
    static const SteamButton buttons[] = {
        { 0x000080u, 0x1000u, 1u << 0, "A" },
        { 0x000020u, 0x2000u, 1u << 1, "B" },
        { 0x000040u, 0x4000u, 1u << 2, "X" },
        { 0x000010u, 0x8000u, 1u << 3, "Y" },
        { 0x000008u, 0x0100u, 1u << 4, "LB" },
        { 0x000004u, 0x0200u, 1u << 5, "RB" },
        { 0x001000u, 0x0020u, 1u << 6, "Back" },
        { 0x002000u, 0x0400u, 1u << 10, "Guide" },
        { 0x004000u, 0x0010u, 1u << 7, "Start" },
        { 0x00008000u, 0x0040u, 0u, "L4" },
        { 0x00010000u, 0x0080u, 0u, "R4" },
        { 0x00020000u, 0x0040u, 0u, "left pad click" },
        { 0x00040000u, 0x0080u, 0u, "right pad click" },
        { 0x00400000u, 0x0040u, 0u, "joystick click" },
    };
    for (unsigned int i = 0u; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        u8 r[64];
        memcpy(r, rep, sizeof(r));
        r[8] = static_cast<u8>(buttons[i].bit & 0xFFu);
        r[9] = static_cast<u8>((buttons[i].bit >> 8) & 0xFFu);
        r[10] = static_cast<u8>((buttons[i].bit >> 16) & 0xFFu);
        HidPadState p;
        memset(&p, 0, sizeof(p));
        DecodeSteamControllerReport(r, sizeof(r), p);
        char name[96];
        _snprintf(name, sizeof(name) - 1, "Steam %s maps to XInput", buttons[i].name);
        ck((p.buttons & buttons[i].mask) != 0u, name);
        if (buttons[i].raw != 0u) {
            _snprintf(name, sizeof(name) - 1, "Steam %s exposes raw button", buttons[i].name);
            ck((p.rawButtons & buttons[i].raw) != 0u, name);
        }
    }

    struct SteamDpad {
        u32 bit;
        u16 mask;
    };
    static const SteamDpad dpad[] = {
        { 0x000100u, 0x0001u }, { 0x000200u, 0x0008u },
        { 0x000400u, 0x0004u }, { 0x000800u, 0x0002u },
    };
    for (unsigned int i = 0u; i < sizeof(dpad) / sizeof(dpad[0]); ++i) {
        u8 r[64];
        memcpy(r, rep, sizeof(r));
        r[9] = static_cast<u8>(dpad[i].bit >> 8);
        r[10] = static_cast<u8>(dpad[i].bit >> 16);
        HidPadState p;
        memset(&p, 0, sizeof(p));
        DecodeSteamControllerReport(r, sizeof(r), p);
        ck((p.buttons & dpad[i].mask) != 0u, "Steam D-Pad direction maps");
    }

    u8 axes[64];
    memcpy(axes, rep, sizeof(axes));
    axes[16] = 0x00u; axes[17] = 0x80u;
    memset(&pad, 0, sizeof(pad));
    DecodeSteamControllerReport(axes, sizeof(axes), pad);
    ck(pad.leftX == -32768, "Steam left stick X reads report[16]");
    axes[10] |= 0x08u; // STEAM_LEFTPAD_FINGERDOWN_MASK (0x80000)
    memset(&pad, 0, sizeof(pad));
    DecodeSteamControllerReport(axes, sizeof(axes), pad);
    ck(pad.leftX == 0, "Steam fingerdown uses left pad instead of stick");

    u8 trig[64];
    memcpy(trig, rep, sizeof(trig));
    trig[24] = 0x00u; trig[25] = 0x40u;
    trig[26] = 0x00u; trig[27] = 0x20u;
    memset(&pad, 0, sizeof(pad));
    DecodeSteamControllerReport(trig, sizeof(trig), pad);
    ck(pad.leftTrigger == 128u && pad.rightTrigger == 64u, "Steam full triggers decode");
    trig[24] = 0u; trig[25] = 0u;
    trig[11] = 77u;
    memset(&pad, 0, sizeof(pad));
    DecodeSteamControllerReport(trig, sizeof(trig), pad);
    ck(pad.leftTrigger == 77u, "Steam byte trigger fallback");

    u8 oldA[64];
    memcpy(oldA, rep, sizeof(oldA));
    oldA[10] = 0x80u; // old wrong 0x800000 mask is fingerdown, not A
    memset(&pad, 0, sizeof(pad));
    DecodeSteamControllerReport(oldA, sizeof(oldA), pad);
    ck((pad.buttons & 0x1000u) == 0u, "Steam fingerdown bit does not become A");
    ck(!DecodeSteamControllerReport(rep, 27u, pad), "Steam short report rejected");
    rep[2] = 0x02u;
    ck(!DecodeSteamControllerReport(rep, sizeof(rep), pad), "Steam non-state report rejected");
}

static void TestGipAuthV1Rsa() {
    u8 out[256];
    const bool ok = gip_rsa_pkcs1_encrypt(kGipRsaV1Der, kGipRsaV1Pms, kGipRsaV1Ps, out);
    ck(ok, "GIP v1 RSA public encrypt succeeds");
    ck(ok && memcmp(out, kGipRsaV1Expected, sizeof(out)) == 0,
       "GIP v1 RSA PKCS#1 vector matches Python cryptography");
    u8 badPs[205];
    memcpy(badPs, kGipRsaV1Ps, sizeof(badPs));
    badPs[10] = 0u;
    ck(!gip_rsa_pkcs1_encrypt(kGipRsaV1Der, kGipRsaV1Pms, badPs, out),
       "GIP v1 RSA rejects zero padding byte");

    // Certificate scan skips a decoy 30 82 01 0A sequence and locates the real DER RSAPublicKey.
    u8 certBlob[64 + GIP_RSA_KEY_DER_LEN + 16];
    memset(certBlob, 0xAA, sizeof(certBlob));
    certBlob[8] = 0x30u; certBlob[9] = 0x82u; certBlob[10] = 0x01u; certBlob[11] = 0x0Au; // decoy
    memcpy(certBlob + 64, kGipRsaV1Der, GIP_RSA_KEY_DER_LEN);
    const u8* found = gip_rsa_find_pubkey_in_cert(certBlob, sizeof(certBlob));
    ck(found == certBlob + 64, "GIP v1 RSA cert scan skips decoy sequence and finds real key");
    ck(gip_rsa_find_pubkey_in_cert(certBlob, 64 + GIP_RSA_KEY_DER_LEN - 1) == NULL,
       "GIP v1 RSA cert scan rejects truncated key");
    ck(gip_rsa_find_pubkey_in_cert(NULL, 0) == NULL,
       "GIP v1 RSA cert scan rejects null cert");
}

// ---------------------------------------------------------------------------
// 1c. Test cold-boot 2.4 GHz allowlist & AICSemi storage detection (#24, #38).
// ---------------------------------------------------------------------------
static void TestColdBootAllowlistAndAicSemi() {
    ck(UsbFilter_IsColdBoot24GHzAllowlisted(0x2563u, 0x0404u), "Allowlist accepts iPega PG-9218 2563:0404");
    ck(UsbFilter_IsColdBoot24GHzAllowlisted(0x3537u, 0x100Bu), "Allowlist accepts GameSir Cyclone 2 3537:100B");
    ck(UsbFilter_IsColdBoot24GHzAllowlisted(0x04B4u, 0x2412u), "Allowlist accepts Flydigi 04B4:2412");
    ck(UsbFilter_IsColdBoot24GHzAllowlisted(0x2DC8u, 0x3106u), "Allowlist accepts 8BitDo 2DC8:3106");
    ck(!UsbFilter_IsColdBoot24GHzAllowlisted(0x045Eu, 0x028Eu), "Allowlist rejects Microsoft 045E:028E");
    ck(!UsbFilter_IsColdBoot24GHzAllowlisted(0x045Eu, 0x02FEu), "Allowlist rejects Microsoft 045E:02FE");
    ck(!UsbFilter_IsColdBoot24GHzAllowlisted(0x2357u, 0x0604u), "Allowlist rejects BT dongle 2357:0604");
    ck(!UsbFilter_IsColdBoot24GHzAllowlisted(0x054Cu, 0x09CCu), "Allowlist rejects Sony DS4 054C:09CC");
    ck(!UsbFilter_IsColdBoot24GHzAllowlisted(0x1234u, 0x5678u), "Allowlist rejects unknown VID:PID");
    // #56: mandos HID ya conectados al arrancar (cable/dongle PS3) tambien
    // pueden re-enumerarse en frio; nunca Microsoft ni dispositivos ajenos.
    ck(UsbFilter_IsColdBootHidControllerAllowlisted(0x0F0Du, 0x000Au) &&
       UsbFilter_IsColdBootHidControllerAllowlisted(0x054Cu, 0x05C4u) &&
       UsbFilter_IsColdBootHidControllerAllowlisted(0x054Cu, 0x09CCu) &&
       UsbFilter_IsColdBootHidControllerAllowlisted(0x057Eu, 0x2009u) &&
       UsbFilter_IsColdBootHidControllerAllowlisted(0x20D6u, 0x576Du),
       "#56 cold HID allowlist accepts Hori, DS4, Switch Pro and PowerA PS3 dongle");
    ck(!UsbFilter_IsColdBootHidControllerAllowlisted(0x045Eu, 0x028Eu) &&
       !UsbFilter_IsColdBootHidControllerAllowlisted(0x045Eu, 0x02D1u) &&
       !UsbFilter_IsColdBootHidControllerAllowlisted(0x2357u, 0x0604u) &&
       !UsbFilter_IsColdBootHidControllerAllowlisted(0x1234u, 0x5678u),
       "#56 cold HID allowlist rejects Microsoft, BT dongle and unknown devices");

    ck(UsbFilter_IsAicSemiStorage(0x368Bu, 0x8D81u, 0x08u), "#38 AICSemi 368B:8D81 storage detected");
    ck(UsbFilter_IsAicSemiStorage(0xA69Cu, 0x5721u, 0x08u), "#38 AICSemi A69C:5721 storage detected");
    ck(UsbFilter_AicMayBeRunning(0x368Bu, 0x8D81u, 0xEFu) && UsbFilter_AicMayBeRunning(0x368Bu, 0x8D81u, 0x00u) &&
       !UsbFilter_AicMayBeRunning(0x368Bu, 0x8D81u, 0x08u) && !UsbFilter_AicMayBeRunning(0xA69Cu, 0x5721u, 0x00u),
       "#38 AIC8800 left running by a warm reboot is checked by its interfaces");
    ck(!UsbFilter_IsAicSemiStorage(0x2357u, 0x0604u, 0xE0u), "#38 Realtek 2357:0604 is NOT AICSemi storage");
}

// ---------------------------------------------------------------------------
// 2. Test #18, #33, #47, #48, #50: Realtek 0x2550 match, missing FW refusal,
//    corrupt/HTML/0-byte FW refusal (Realtek + Broadcom).
// ---------------------------------------------------------------------------
static void TestFirmwareValidation() {
    BtChipsetContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.vendorId = 0x2550u;
    ctx.productId = 0x8761u;
    ctx.manufacturerId = 0u;
    ck(kBtChipsetRealtek.match(&ctx), "#18 Realtek matches VID 0x2550 (hex, not decimal 2550)");

    // Missing firmware for UB500 (2357:0604) in nonexistent dir must return false + BTC_FW_MISSING.
    memset(&ctx, 0, sizeof(ctx));
    ctx.vendorId = 0x2357u;
    ctx.productId = 0x0604u;
    ctx.manufacturerId = 0x005Du;
    ctx.lmpSubversion = 0x8761u;
    ctx.hciRevision = 0x000Bu;
    ctx.appsDir = "Z:\\nonexistent_anylink_dir_12345";
    const bool missOk = kBtChipsetRealtek.load_firmware(&ctx);
    ck(!missOk, "#44/#48/#50 Missing RTL8761BU firmware returns false (never READY)");
    ck(ctx.firmwareState == BTC_FW_MISSING, "#48 Missing RTL8761BU sets BTC_FW_MISSING");
    ck(strstr(ctx.reason, "IntMu:") != NULL && strstr(ctx.reason, "Usb:") != NULL,
       "#47/#50 Missing firmware error includes all real roots (IntMu:, Usb:)");

    // Validate candidate helper rules (empty, too small, valid 6B config, HTML text).
    const char* rejReason = NULL;
    const u8 validCfg[6] = { 0x55, 0xAB, 0x23, 0x87, 0x00, 0x00 };
    const u8 validFw[32] = { 0x52, 0x65, 0x61, 0x6C, 0x74, 0x65, 0x63, 0x68, 0x01, 0x02 };
    const u8 htmlHdr[16] = { '<', '!', 'D', 'O', 'C', 'T', 'Y', 'P', 'E', ' ', 'h', 't', 'm', 'l', '>', 0 };
    ck(!FwStore_ValidateCandidate("rtl8761bu_fw.bin", validFw, 0, 0, &rejReason), "ValidateCandidate rejects 0B");
    ck(!FwStore_ValidateCandidate("rtl8761bu_fw.bin", validFw, 8, 8, &rejReason), "ValidateCandidate rejects <16B bin");
    ck(FwStore_ValidateCandidate("rtl8761bu_config.bin", validCfg, 6, 6, &rejReason), "ValidateCandidate accepts 6B _config.bin");
    ck(!FwStore_ValidateCandidate("rtl8761bu_fw.bin", htmlHdr, 16, 64, &rejReason), "ValidateCandidate rejects HTML");
    ck(FwStore_ValidateCandidate("rtl8761bu_fw.bin", validFw, 16, 44484, &rejReason), "ValidateCandidate accepts valid bin");

    // Corrupt HTML file named rtl8761bu_fw.bin must be rejected (BTC_FW_FAILED).
    const char* tmpRoot = "_tmp_fw_test";
    const char* tmpFwDir = "_tmp_fw_test\\firmware";
    _mkdir(tmpRoot);
    _mkdir(tmpFwDir);
    FILE* f = fopen("_tmp_fw_test\\firmware\\rtl8761bu_fw.bin", "wb");
    if (f) {
        const char* html = "<!DOCTYPE html><html>404 Not Found - padding to >32 bytes</html>";
        fwrite(html, 1, strlen(html), f);
        fclose(f);
    }
    memset(&ctx, 0, sizeof(ctx));
    ctx.vendorId = 0x2357u;
    ctx.productId = 0x0604u;
    ctx.manufacturerId = 0x005Du;
    ctx.lmpSubversion = 0x8761u;
    ctx.hciRevision = 0x000Bu;
    ctx.appsDir = tmpRoot;
    const bool htmlOk = kBtChipsetRealtek.load_firmware(&ctx);
    ck(!htmlOk, "#48/#50 HTML corrupt Realtek firmware rejected");
    ck(ctx.firmwareState == BTC_FW_MISSING || ctx.firmwareState == BTC_FW_FAILED,
       "#48/#50 HTML corrupt Realtek rejected at store or chipset level");

    // Firmware alias test: canonical rtl8761bu_fw.bin missing -> bt_2357_0604_fw.bin accepted as fallback;
    // when canonical exists, canonical takes priority over bt_2357_0604_fw.bin.
    remove("_tmp_fw_test\\firmware\\rtl8761bu_fw.bin");
    f = fopen("_tmp_fw_test\\firmware\\bt_2357_0604_fw.bin", "wb");
    if (f) {
        u8 bin[64];
        memset(bin, 0x5Au, sizeof(bin));
        fwrite(bin, 1, sizeof(bin), f);
        fclose(f);
    }
    const char* candList[2] = { "rtl8761bu_fw.bin", "bt_2357_0604_fw.bin" };
    const char* pickedName = NULL;
    char pickedPath[260];
    ck(FwStore_FindAnyFirmware(tmpRoot, candList, 2, &pickedName, pickedPath, sizeof(pickedPath), NULL, 0) &&
       pickedName != NULL && strcmp(pickedName, "bt_2357_0604_fw.bin") == 0,
       "#47/#50 Legacy alias bt_2357_0604_fw.bin accepted when canonical is absent");

    f = fopen("_tmp_fw_test\\firmware\\rtl8761bu_fw.bin", "wb");
    if (f) {
        u8 bin[64];
        memset(bin, 0xA5u, sizeof(bin));
        fwrite(bin, 1, sizeof(bin), f);
        fclose(f);
    }
    pickedName = NULL;
    ck(FwStore_FindAnyFirmware(tmpRoot, candList, 2, &pickedName, pickedPath, sizeof(pickedPath), NULL, 0) &&
       pickedName != NULL && strcmp(pickedName, "rtl8761bu_fw.bin") == 0,
       "#47/#50 Canonical rtl8761bu_fw.bin preferred over bt_2357_0604_fw.bin");
    remove("_tmp_fw_test\\firmware\\bt_2357_0604_fw.bin");

    // Zero-byte firmware file must be ignored by FwStore_FindFirmware.
    f = fopen("_tmp_fw_test\\firmware\\rtl8761bu_fw.bin", "wb");
    if (f) fclose(f);
    char foundPath[260];
    ck(!FwStore_FindFirmware(tmpRoot, "rtl8761bu_fw.bin", foundPath, sizeof(foundPath), NULL, 0),
       "#50 FwStore_FindFirmware rejects 0-byte stub");

    // Broadcom corrupt HTML .hcd rejected.
    f = fopen("_tmp_fw_test\\firmware\\BCM20702A1-0a5c-21e8.hcd", "wb");
    if (f) {
        const char* html = "<html><body>404 Not Found error page</body></html>";
        fwrite(html, 1, strlen(html), f);
        fclose(f);
    }
    memset(&ctx, 0, sizeof(ctx));
    ctx.vendorId = 0x0A5Cu;
    ctx.productId = 0x21E8u;
    ctx.manufacturerId = 0x000Fu;
    ctx.appsDir = tmpRoot;
    const bool bcmOk = kBtChipsetBroadcom.load_firmware(&ctx);
    ck(!bcmOk, "Broadcom HTML corrupt .hcd rejected");
    ck(ctx.firmwareState == BTC_FW_MISSING || ctx.firmwareState == BTC_FW_FAILED,
       "Broadcom HTML corrupt .hcd rejected cleanly");

    remove("_tmp_fw_test\\firmware\\rtl8761bu_fw.bin");
    remove("_tmp_fw_test\\firmware\\BCM20702A1-0a5c-21e8.hcd");
    _rmdir(tmpFwDir);
    _rmdir(tmpRoot);
}

// ---------------------------------------------------------------------------
// 3. Test #46, #52, #36: BLE scan sync + filter_duplicates=0, BLE stop before
//    BR/EDR Create_Connection, Command Status fast-fail, BLE BeginConnection,
//    BLE connect timeout, and HID stale link key clear + Page Scan keepalive.
// ---------------------------------------------------------------------------
struct MockCmd {
    u16 opcode;
    u8  len;
    u8  params[32];
};
static MockCmd g_cmds[64];
static int g_cmdCount = 0;

static void ResetMockCmds() { g_cmdCount = 0; }
static bool MockSendCmd(u16 opcode, const u8* params, u8 plen) {
    if (g_cmdCount < 64) {
        g_cmds[g_cmdCount].opcode = opcode;
        g_cmds[g_cmdCount].len = plen;
        if (params && plen > 0) memcpy(g_cmds[g_cmdCount].params, params, plen < 32 ? plen : 32);
        ++g_cmdCount;
    }
    return true;
}
static bool MockSendAcl(const u8*, u16) { return true; }
static bool MockSendWait(u16 opcode, const u8* params, u8 plen,
                         u8* outEvt, u16 outCap, u16* outLen, unsigned int) {
    MockSendCmd(opcode, params, plen);
    if (outEvt && outCap >= 6u) {
        outEvt[0] = 0x0Eu; // Command Complete
        outEvt[1] = 4u;
        outEvt[2] = 1u;
        outEvt[3] = static_cast<u8>(opcode & 0xFFu);
        outEvt[4] = static_cast<u8>((opcode >> 8) & 0xFFu);
        outEvt[5] = 0x00u;
        if (outLen) *outLen = 6u;
    }
    return true;
}

static void TestBtAndBleFixes() {
    BtStack stack;
    BtStackTransport tr;
    tr.sendHciCmd = MockSendCmd;
    tr.sendAclData = MockSendAcl;
    tr.sendHciCmdWait = MockSendWait;

    ResetMockCmds();
    stack.BindTransport(tr);
    stack.SetBleEnabled(true);

    // Verify BleLink_StartScan sent disable(0) -> params -> enable(1, filter_dup=0)
    int idxParams = -1, idxEnable1 = -1;
    for (int i = 0; i < g_cmdCount; ++i) {
        if (g_cmds[i].opcode == 0x200Bu) idxParams = i;
        if (g_cmds[i].opcode == 0x200Cu && g_cmds[i].len >= 2 && g_cmds[i].params[0] == 1u) idxEnable1 = i;
    }
    ck(idxParams >= 0 && idxEnable1 > idxParams, "#46 BLE scan params sent before enable");
    ck(idxEnable1 >= 0 && g_cmds[idxEnable1].params[1] == 0x00u, "#46 BLE scan uses filter_duplicates=0 for SCAN_RSP");
    ck(BleLink_IsScanning(), "#46 BLE scan is active");

    // #52 JBL Go 5: BeginConnection for BR/EDR audio must STOP BLE scan BEFORE 0x0405.
    ResetMockCmds();
    BtDiscoveredDevice jbl;
    memset(&jbl, 0, sizeof(jbl));
    const u8 jblAddr[6] = { 0x76, 0x86, 0x8D, 0x59, 0x68, 0x74 };
    memcpy(jbl.bdAddr, jblAddr, 6);
    strcpy(jbl.macStr, "74:68:59:8D:86:76");
    strcpy(jbl.name, "JBL Go 5");
    jbl.classOfDevice = 0x240414u;
    jbl.isAudioDevice = true;
    ck(stack.BeginConnection(jbl, true), "#52 JBL BeginConnection succeeds");
    int idxBleStop = -1, idxCreateConn = -1;
    for (int i = 0; i < g_cmdCount; ++i) {
        if (g_cmds[i].opcode == 0x200Cu && g_cmds[i].params[0] == 0u) idxBleStop = i;
        if (g_cmds[i].opcode == HCI_OP_CREATE_CONNECTION) idxCreateConn = i;
    }
    ck(idxBleStop >= 0 && idxCreateConn > idxBleStop, "#52 BLE scan stopped BEFORE BR/EDR HCI_Create_Connection");
    ck(stack.GetState() == BT_CONN_ACL_PENDING, "#52 state is ACL_PENDING");

    // #52 Command Status error for a DIFFERENT opcode (0x0419 Remote_Name_Request) must NOT abort Create_Connection!
    u8 otherCmdStatusErr[6] = { HCI_EVT_CMD_STATUS, 4u, 0x0Cu, 1u, 0x19u, 0x04u };
    stack.OnHciEvent(otherCmdStatusErr, sizeof(otherCmdStatusErr));
    ck(stack.GetState() == BT_CONN_ACL_PENDING,
       "HCI_EVT_CMD_STATUS error for non-Create_Connection opcode ignored");

    // #52 Command Status error 0x0C for HCI_Create_Connection must fail fast (not hang 20 s).
    u8 cmdStatusErr[6] = { HCI_EVT_CMD_STATUS, 4u, 0x0Cu, 1u, 0x05u, 0x04u };
    stack.OnHciEvent(cmdStatusErr, sizeof(cmdStatusErr));
    ck(stack.GetState() == BT_CONN_FAILED, "#52 Command Status 0x0C transitions immediately to BT_CONN_FAILED");

    // BLE software deduplication with filter_duplicates=0 even when 8-entry table is full:
    // fill 8 unnamed beacons, then send Xbox ADV_IND (HID 0x1812) + duplicate ADV_IND + SCAN_RSP ("Xbox Wireless Controller").
    BleLink_Reset();
    for (u8 b = 0; b < 8u; ++b) {
        u8 adv[20];
        memset(adv, 0, sizeof(adv));
        adv[0] = 0x3Eu; adv[1] = 16u; adv[2] = 0x02u; adv[3] = 1u;
        adv[4] = 0x00u; adv[5] = 0x01u;
        adv[6] = b; adv[7] = 0x10u; adv[8] = 0x20u; adv[9] = 0x30u; adv[10] = 0x40u; adv[11] = 0x50u;
        adv[12] = 4u; // dataLen
        adv[13] = 3u; adv[14] = 0x09u; adv[15] = 'T'; adv[16] = 'V';
        adv[17] = static_cast<u8>(-70);
        BleLink_OnHciEvent(adv, 18u);
    }
    ck(BleLink_GetFoundCount() == 8, "BLE table fills to 8 entries");
    // Now send Xbox ADV_IND with 16-bit Service UUID 0x1812 (HID) twice + SCAN_RSP with name.
    u8 xboxAdv[22];
    memset(xboxAdv, 0, sizeof(xboxAdv));
    xboxAdv[0] = 0x3Eu; xboxAdv[1] = 18u; xboxAdv[2] = 0x02u; xboxAdv[3] = 1u;
    xboxAdv[4] = 0x00u; xboxAdv[5] = 0x01u;
    xboxAdv[6] = 0xAAu; xboxAdv[7] = 0xBBu; xboxAdv[8] = 0xCCu; xboxAdv[9] = 0xDDu; xboxAdv[10] = 0xEEu; xboxAdv[11] = 0xFFu;
    xboxAdv[12] = 4u; // dataLen
    xboxAdv[13] = 3u; xboxAdv[14] = 0x03u; xboxAdv[15] = 0x12u; xboxAdv[16] = 0x18u; // HID UUID 0x1812
    xboxAdv[17] = static_cast<u8>(-55);
    BleLink_OnHciEvent(xboxAdv, 18u);
    BleLink_OnHciEvent(xboxAdv, 18u); // duplicate ADV_IND

    u8 xboxRsp[42];
    memset(xboxRsp, 0, sizeof(xboxRsp));
    const char* xbName = "Xbox Wireless Controller";
    const u8 nlen = static_cast<u8>(strlen(xbName));
    xboxRsp[0] = 0x3Eu; xboxRsp[1] = static_cast<u8>(12u + 2u + nlen); xboxRsp[2] = 0x02u; xboxRsp[3] = 1u;
    xboxRsp[4] = 0x04u; xboxRsp[5] = 0x01u; // SCAN_RSP, same addrType=1
    xboxRsp[6] = 0xAAu; xboxRsp[7] = 0xBBu; xboxRsp[8] = 0xCCu; xboxRsp[9] = 0xDDu; xboxRsp[10] = 0xEEu; xboxRsp[11] = 0xFFu;
    xboxRsp[12] = static_cast<u8>(2u + nlen);
    xboxRsp[13] = static_cast<u8>(1u + nlen); xboxRsp[14] = 0x09u;
    memcpy(xboxRsp + 15, xbName, nlen);
    xboxRsp[15 + nlen] = static_cast<u8>(-50);
    BleLink_OnHciEvent(xboxRsp, static_cast<u16>(16u + nlen));

    int xboxMatches = 0;
    bool xboxMergedOk = false;
    for (int bi = 0; bi < BleLink_GetFoundCount(); ++bi) {
        const BleAdvInfo* it = BleLink_GetFound(bi);
        if (it && it->addr[0] == 0xAAu && it->addr[5] == 0xFFu) {
            ++xboxMatches;
            if (it->hasHidService && it->hasName && strcmp(it->name, xbName) == 0) {
                xboxMergedOk = true;
            }
        }
    }
    ck(xboxMatches == 1 && xboxMergedOk,
       "BLE software dedup merges ADV_IND+SCAN_RSP without duplicates even when 8 slots are full");

    // #46 Explicit BLE connect from Manager routes to LE_Create_Connection (0x200D), NOT 0x0405.
    ResetMockCmds();
    BtDiscoveredDevice xbox;
    memset(&xbox, 0, sizeof(xbox));
    const u8 xbAddr[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x66 };
    memcpy(xbox.bdAddr, xbAddr, 6);
    strcpy(xbox.macStr, "66:55:44:33:22:11");
    strcpy(xbox.name, "Xbox Wireless Controller");
    xbox.classOfDevice = 0x002508u;
    xbox.isAudioDevice = false;
    xbox.isBle = true;
    xbox.bleAddrType = 1u;
    ck(stack.BeginConnection(xbox, true), "#46 BLE Xbox BeginConnection succeeds");
    bool sawLeCreate = false, sawBrCreate = false;
    for (int i = 0; i < g_cmdCount; ++i) {
        if (g_cmds[i].opcode == 0x200Du) sawLeCreate = true;
        if (g_cmds[i].opcode == HCI_OP_CREATE_CONNECTION) sawBrCreate = true;
    }
    ck(sawLeCreate && !sawBrCreate, "#46 BLE device uses LE_Create_Connection (0x200D), not BR/EDR 0x0405");
    ck(BleHogp_IsConnecting(), "#46 BleHogp is in BLE_CONNECTING state");

    // #46 BLE connect timeout (15 s) sends LE_Create_Connection_Cancel (0x200E) and recovers.
    ResetMockCmds();
    BleHogp_Tick(15000u);
    bool sawLeCancel = false;
    for (int i = 0; i < g_cmdCount; ++i) {
        if (g_cmds[i].opcode == 0x200Eu) sawLeCancel = true;
    }
    ck(sawLeCancel && !BleHogp_IsConnecting(), "#46 BLE connect timeout cancels cleanly and resets");

    // #36 Incoming HID connect re-asserts Write_Scan_Enable(0x02) and stale HID link key clears on Auth 0x05.
    BtHid_Reset();
    const u8 ds4Addr[6] = { 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01 };
    const u8 fakeKey[16] = { 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
    stack.SetStoredLinkKey(ds4Addr, fakeKey);
    stack.SetSavedDeviceMeta(ds4Addr, "Wireless Controller", 0x002508u, 2u);
    ResetMockCmds();
    u8 connComp[13] = { HCI_EVT_CONN_COMPLETE, 11u, 0x00u, 0x42u, 0x00u,
                        0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01, 0x01u, 0x00u };
    stack.OnHciEvent(connComp, sizeof(connComp));
    bool sawScanEn = false;
    for (int i = 0; i < g_cmdCount; ++i) {
        if (g_cmds[i].opcode == HCI_OP_WRITE_SCAN_ENABLE && g_cmds[i].len >= 1 && g_cmds[i].params[0] == 0x02u) {
            sawScanEn = true;
        }
    }
    ck(BtHid_IsHandle(0x0042u), "#36 HID ACL connected on handle 0x0042");
    ck(sawScanEn, "#36 Write_Scan_Enable(0x02) re-asserted after HID connect for 2nd controller");

    // Simulate Auth Complete failure 0x05 -> stale link key must be cleared so next Link_Key_Request replies NEG.
    u8 authFail[5] = { HCI_EVT_AUTH_COMPLETE, 3u, 0x05u, 0x42u, 0x00u };
    stack.OnHciEvent(authFail, sizeof(authFail));
    ResetMockCmds();
    u8 lkReq[8] = { HCI_EVT_LINK_KEY_REQ, 6u, 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x01 };
    stack.OnHciEvent(lkReq, sizeof(lkReq));
    bool sawNegReply = false;
    for (int i = 0; i < g_cmdCount; ++i) {
        if (g_cmds[i].opcode == HCI_OP_LINK_KEY_REQ_NEG_REPLY) sawNegReply = true;
    }
    ck(sawNegReply, "#36 Stale HID link key cleared on Auth Complete 0x05 -> Link_Key_Req_Neg_Reply");
}

static void NormalizeSymbol(const char* in, char* out, size_t cap) {
    size_t j = 0u;
    for (size_t i = 0u; in && in[i] != '\0' && j + 1u < cap; ++i) {
        const unsigned char ch = static_cast<unsigned char>(in[i]);
        if (ch == '_') continue;
        out[j++] = static_cast<char>(tolower(ch));
    }
    if (cap > 0u) out[j] = '\0';
}

// ---------------------------------------------------------------------------
// 4. Static ordinal consistency test: AnyLink360.def vs src/anylink_ipc.h
//    + diag_verbose default=0 check.
// ---------------------------------------------------------------------------
static void TestDefAndIpcOrdinalsMatch() {
    static const int kMaxOrd = 128;
    char defNorm[kMaxOrd][64];
    char ipcNorm[kMaxOrd][64];
    int defPresent[kMaxOrd];
    int ipcPresent[kMaxOrd];
    memset(defNorm, 0, sizeof(defNorm));
    memset(ipcNorm, 0, sizeof(ipcNorm));
    memset(defPresent, 0, sizeof(defPresent));
    memset(ipcPresent, 0, sizeof(ipcPresent));

    FILE* fdef = fopen("..\\..\\AnyLink360.def", "r");
    ck(fdef != NULL, "Static ordinal test: open AnyLink360.def");
    int defCount = 0;
    int maxDefOrd = 0;
    bool defDup = false;
    if (fdef) {
        char line[256];
        while (fgets(line, sizeof(line), fdef)) {
            char sym[128];
            int ord = 0;
            if (sscanf(line, " AnyLink360_%127s @%d", sym, &ord) == 2) {
                if (ord > 0 && ord < kMaxOrd) {
                    if (defPresent[ord]) defDup = true;
                    defPresent[ord] = 1;
                    NormalizeSymbol(sym, defNorm[ord], sizeof(defNorm[ord]));
                    ++defCount;
                    if (ord > maxDefOrd) maxDefOrd = ord;
                }
            }
        }
        fclose(fdef);
    }

    FILE* fipc = fopen("..\\..\\src\\anylink_ipc.h", "r");
    ck(fipc != NULL, "Static ordinal test: open src/anylink_ipc.h");
    int ipcCount = 0;
    int maxIpcOrd = 0;
    bool ipcDup = false;
    if (fipc) {
        char line[256];
        while (fgets(line, sizeof(line), fipc)) {
            const char* p = strstr(line, "ANYLINK_ORD_");
            if (!p) continue;
            char sym[128];
            unsigned int ord = 0u;
            if (sscanf(p, "ANYLINK_ORD_%127[^= ] = %uu;", sym, &ord) == 2 ||
                sscanf(p, "ANYLINK_ORD_%127[^= ] = %u;", sym, &ord) == 2) {
                if (ord > 0u && ord < static_cast<unsigned int>(kMaxOrd)) {
                    if (ipcPresent[ord]) ipcDup = true;
                    ipcPresent[ord] = 1;
                    NormalizeSymbol(sym, ipcNorm[ord], sizeof(ipcNorm[ord]));
                    ++ipcCount;
                    if (static_cast<int>(ord) > maxIpcOrd) maxIpcOrd = static_cast<int>(ord);
                }
            }
        }
        fclose(fipc);
    }

    ck(!defDup && !ipcDup, "Static ordinal test: no duplicate ordinals in .def or anylink_ipc.h");
    ck(defCount >= 72 && defCount == ipcCount && maxDefOrd == maxIpcOrd,
       "Static ordinal test: .def and anylink_ipc.h have identical ordinal count and max");

    int mismatches = 0;
    const int top = (maxDefOrd > maxIpcOrd) ? maxDefOrd : maxIpcOrd;
    for (int o = 1; o <= top; ++o) {
        if (defPresent[o] != ipcPresent[o]) {
            printf("  ORD MISMATCH @%d: def=%d ipc=%d\n", o, defPresent[o], ipcPresent[o]);
            ++mismatches;
        } else if (defPresent[o] && strcmp(defNorm[o], ipcNorm[o]) != 0) {
            printf("  NAME MISMATCH @%d: def='%s' ipc='%s'\n", o, defNorm[o], ipcNorm[o]);
            ++mismatches;
        }
    }
    ck(mismatches == 0, "Static ordinal test: every ordinal 1..N matches 1-to-1 between AnyLink360.def and anylink_ipc.h");

    // Verify diag_verbose defaults to false (0) in config_store.
    AnyLinkConfig cfg;
    ResetDefaultConfig(cfg);
    ck(!cfg.diagVerbose, "Config default: diag_verbose is 0 (false) by default");
    ck(!cfg.ds4AudioEnabled, "Config default: DS4/DualSense USB audio is off (#44 stability)");
    ck(!Config_GetDiagVerbose(), "Config_GetDiagVerbose() is false by default");
    Config_SetDiagVerbose(true);
    ck(Config_GetDiagVerbose() && AnyLink_IsDiagVerbose() == 1, "Config_SetDiagVerbose(true) enables verbose flag");
    Config_SetDiagVerbose(false);
    ck(!Config_GetDiagVerbose() && AnyLink_IsDiagVerbose() == 0, "Config_SetDiagVerbose(false) disables verbose flag");
}

static void TestReconnectNotificationTexts() {
    for (u8 lang = 0u; lang < LANG_COUNT; ++lang) {
        Lang_Set(lang);
        const wchar_t* txt = LT(LT_BT_RECONNECT_ADAPTER);
        ck(txt != NULL && txt[0] != L'\0', "reconnect text present in all languages");
        ck(txt != NULL && wcsstr(txt, L"AnyLink 360") != NULL,
           "reconnect text keeps product name");
        ck(txt != NULL && (wcsstr(txt, L"Bluetooth") != NULL || wcsstr(txt, L"\x84DD\x7259") != NULL),
           "reconnect text mentions Bluetooth");
    }
    Lang_Set(LANG_EN);
}

// ---------------------------------------------------------------------------
// 5. EasySMX X05 Pro, Flydigi V2 (5A A5 EF / #40), Controller Swap Stability
//    (HidClosePolicy + XvSlotRebindPolicy), and Switch Pro Non-Blocking
//    Handshake (#55).
// ---------------------------------------------------------------------------
static void TestEasySmxFlydigiSwapAndSwitchPro() {
    // 5a) EasySMX X05 Pro / BETOP & Flydigi V2 USB filter + cold-boot allowlist:
    ck(UsbFilter_IsKnownGamepadVid(0x20BCu) &&
       UsbFilter_IsKnownGamepadVid(0x11C1u) &&
       UsbFilter_IsKnownGamepadVid(0x37D7u) &&
       UsbFilter_IsKnownGamepadVid(0x2F24u),
       "EasySMX (20BC/11C1/2F24) and Flydigi V2 (37D7) are known gamepad VIDs");
    ck(UsbFilter_IsColdBoot24GHzAllowlisted(0x20BCu, 0x5134u) &&
       UsbFilter_IsColdBoot24GHzAllowlisted(0x20BCu, 0x9100u) &&
       UsbFilter_IsColdBoot24GHzAllowlisted(0x37D7u, 0x2401u) &&
       UsbFilter_IsColdBoot24GHzAllowlisted(0x37D7u, 0x2501u) &&
       !UsbFilter_IsColdBoot24GHzAllowlisted(0x045Eu, 0x028Eu),
       "EasySMX and Flydigi V2 2.4GHz receivers allowlisted; Microsoft 045E:028E never touched");
    ck(UsbFilter_ShouldClaim(0x20BCu, 0x5134u, 0x00u, 0xFFu, 0x5Du, 0x01u, 0u, false, false, false, true),
       "EasySMX 20BC:5134 2.4GHz XInput claimed even with UsbdSecPatch active");
    ck(UsbFilter_ShouldClaim(0x11C1u, 0x9101u, 0x00u, 0x03u, 0x00u, 0x00u, 0u, false, false, false, true),
       "EasySMX 11C1:9101 HID gamepad claimed on if=0");
    ck(UsbFilter_ShouldClaim(0x37D7u, 0x2401u, 0x00u, 0x03u, 0x00u, 0x00u, 1u, false, false, false, true) &&
       UsbFilter_ShouldClaim(0x37D7u, 0x2401u, 0x00u, 0x03u, 0x00u, 0x00u, 2u, false, false, false, true) &&
       !UsbFilter_ShouldClaim(0x37D7u, 0x2401u, 0x00u, 0x03u, 0x00u, 0x00u, 0u, false, false, false, true),
       "Flydigi V2 37D7:2401 claims proprietary HID on if=1/if=2 only");
    ck(!UsbFilter_ShouldClaim(0x045Eu, 0x028Eu, 0xFFu, 0xFFu, 0x5Du, 0x01u, 0u, true, true, false, true),
       "Native Xbox 360 XInput (045E:028E FF/5D/01) remains unclaimed when UsbdSecPatch is active");

    HidProfile prof;
    memset(&prof, 0, sizeof(prof));
    ck(Hid_LookupProfile(0x20BCu, 0x5134u, prof) && prof.family == HID_FAMILY_GENERIC,
       "EasySMX 20BC:5134 profile resolves cleanly");
    ck(Hid_LookupProfile(0x11C1u, 0x9101u, prof) && prof.family == HID_FAMILY_GENERIC,
       "EasySMX 11C1:9101 profile resolves cleanly");
    ck(Hid_LookupProfile(0x37D7u, 0x2401u, prof) && prof.family == HID_FAMILY_FLYDIGI,
       "Flydigi V2 37D7:2401 profile resolves to HID_FAMILY_FLYDIGI");

    // 5b) Flydigi V2 proprietary 5A A5 EF packet decoding (#40):
    {
        HidDeviceInfo fInfo;
        memset(&fInfo, 0, sizeof(fInfo));
        fInfo.vid = 0x37D7u;
        fInfo.pid = 0x2401u;
        fInfo.kind = HID_KIND_GAMEPAD;
        fInfo.family = HID_FAMILY_FLYDIGI;

        u8 pkt[32];
        memset(pkt, 0, sizeof(pkt));
        pkt[0] = 0x5Au; pkt[1] = 0xA5u; pkt[2] = 0xEFu;
        // LX=+16000 (0x3E80), LY=-20000 (0xB1E0 -> inverted to +20000)
        pkt[3] = 0x80u; pkt[4] = 0x3Eu;
        pkt[5] = 0xE0u; pkt[6] = 0xB1u;
        // RX=-10000 (0xD8F0), RY=+12000 (0x2EE0 -> inverted to -12000)
        pkt[7] = 0xF0u; pkt[8] = 0xD8u;
        pkt[9] = 0xE0u; pkt[10] = 0x2Eu;
        pkt[11] = 0x01u | 0x10u | 0x80u; // Dpad Up + A + X
        pkt[12] = 0x01u | 0x02u | 0x04u; // Y + Start + LB
        pkt[13] = 0x04u | 0x01u;         // M1 + C
        pkt[14] = 0x08u;                 // Guide
        pkt[15] = 180u;                  // LT
        pkt[16] = 240u;                  // RT

        HidPadState pad;
        memset(&pad, 0, sizeof(pad));
        ck(Hid_DecodeGamepad(fInfo, pkt, sizeof(pkt), pad),
           "#40 Flydigi V2 5A A5 EF unnumbered packet decodes");
        ck((pad.buttons & 0x0001u) != 0u && (pad.buttons & 0x1000u) != 0u &&
           (pad.buttons & 0x4000u) != 0u && (pad.buttons & 0x8000u) != 0u &&
           (pad.buttons & 0x0010u) != 0u && (pad.buttons & 0x0100u) != 0u &&
           (pad.buttons & 0x0400u) != 0u,
           "#40 Flydigi V2 decodes Dpad Up, A, X, Y, Start, LB, Guide");
        ck(pad.leftX == 16000 && pad.leftY == 20000 &&
           pad.rightX == -10000 && pad.rightY == -12000 &&
           pad.leftTrigger == 180u && pad.rightTrigger == 240u &&
           (pad.rawButtons & (1u << 20)) != 0u && (pad.rawButtons & (1u << 24)) != 0u,
           "#40 Flydigi V2 decodes signed sticks (Y inverted), triggers, and M1/C extras");

        // Same payload prefixed with Report ID 0x03:
        u8 pktRid[33];
        pktRid[0] = 0x03u;
        memcpy(pktRid + 1, pkt, sizeof(pkt));
        HidPadState padRid;
        memset(&padRid, 0, sizeof(padRid));
        ck(Hid_DecodeGamepad(fInfo, pktRid, sizeof(pktRid), padRid) &&
           padRid.buttons == pad.buttons && padRid.leftX == 16000 && padRid.rightTrigger == 240u,
           "#40 Flydigi V2 5A A5 EF packet with Report ID prefix decodes identically");
    }

    // 5c) Switch Pro (#55): control/handshake replies 0x81 and 0x21 must be ignored by Hid_DecodeGamepad:
    {
        HidDeviceInfo swInfo;
        memset(&swInfo, 0, sizeof(swInfo));
        swInfo.vid = 0x057Eu;
        swInfo.pid = 0x2009u;
        swInfo.kind = HID_KIND_GAMEPAD;
        swInfo.family = HID_FAMILY_SWITCH_PRO;
        swInfo.hasReportIds = 1u;

        u8 pkt81[64]; memset(pkt81, 0, sizeof(pkt81)); pkt81[0] = 0x81u; pkt81[1] = 0x02u;
        u8 pkt21[64]; memset(pkt21, 0, sizeof(pkt21)); pkt21[0] = 0x21u; pkt21[1] = 0x00u;
        HidPadState pad;
        memset(&pad, 0, sizeof(pad));
        ck(!Hid_DecodeGamepad(swInfo, pkt81, sizeof(pkt81), pad) &&
           !Hid_DecodeGamepad(swInfo, pkt21, sizeof(pkt21), pad),
           "#55 Switch Pro 0x81 handshake and 0x21 subcmd ACK ignored by Hid_DecodeGamepad");
    }

    // 5d) HidClosePolicy (hard-freeze fix on hot-unplug / swap):
    ck(HidClosePolicy::EvaluateTransferWait(false, 0u, 1500u) == HID_CLOSE_PROCEED &&
       HidClosePolicy::EvaluateTransferWait(true, 1499u, 1500u) == HID_CLOSE_WAIT &&
       HidClosePolicy::EvaluateTransferWait(true, 1500u, 1500u) == HID_CLOSE_QUARANTINE,
       "HidClosePolicy waits for active TRBs then quarantines (never leaks live TRB to USBD)");
    ck(HidClosePolicy::EvaluateEndpointCloseWait(true, 0u, 1500u) == HID_CLOSE_PROCEED &&
       HidClosePolicy::EvaluateEndpointCloseWait(false, 1499u, 1500u) == HID_CLOSE_WAIT &&
       HidClosePolicy::EvaluateEndpointCloseWait(false, 1500u, 1500u) == HID_CLOSE_QUARANTINE,
       "HidClosePolicy waits for endpoint close then quarantines (never skips closing endpoints)");
    ck(HidClosePolicy::CanCompleteUsbdRemove(true, true, true) &&
       !HidClosePolicy::CanCompleteUsbdRemove(false, true, true) &&
       !HidClosePolicy::CanCompleteUsbdRemove(true, false, true) &&
       !HidClosePolicy::CanCompleteUsbdRemove(true, true, false),
       "HidClosePolicy allows UsbdRemoveDeviceComplete ONLY when idle, closed, and USBD-requested");

    // 5e) XvSlotRebindPolicy (PS5 unplug + 3x 360 + Xbox Series S swap cooldown):
    ck(XvSlotRebindPolicy::CanReuseSlot(0u, 100u, 200u),
       "XvSlotRebindPolicy allows fresh slot (unbindAtMs == 0)");
    ck(!XvSlotRebindPolicy::CanReuseSlot(1000u, 1199u, 200u) &&
       XvSlotRebindPolicy::CanReuseSlot(1000u, 1200u, 200u),
       "XvSlotRebindPolicy enforces 200ms cooldown after UnbindSlot");
    ck(!XvSlotRebindPolicy::CanReuseSlot(0xFFFFFF80u, 0x00000047u, 200u) &&
       XvSlotRebindPolicy::CanReuseSlot(0xFFFFFF80u, 0x00000048u, 200u),
       "XvSlotRebindPolicy handles 32-bit tick wraparound safely");

    // 5f) SwitchProHandshakePolicy (#55 non-blocking state machine + ghost slot prevention):
    ck(!SwitchProHandshakePolicy::ShouldStartPadValid(HID_FAMILY_SWITCH_PRO) &&
       !SwitchProHandshakePolicy::ShouldStartPadValid(HID_FAMILY_STEAM) &&
       SwitchProHandshakePolicy::ShouldStartPadValid(HID_FAMILY_PS5) &&
       SwitchProHandshakePolicy::ShouldStartPadValid(HID_FAMILY_GENERIC),
       "#55 Switch Pro and Steam start with pad.valid=0 to prevent ghost P2..P4 players");
    {
        uint8_t st = SW_HS_WAIT_INIT;
        bool full = false;
        uint8_t retries = 0u;
        ck(SwitchProHandshakePolicy::OnInputReport(st, 0x81u, 0x01u, full) == SW_HS_ACT_SEND_02 &&
           st == SW_HS_SENT_02,
           "#55 Switch Pro 0x81/0x01 triggers 80 02 handshake");
        ck(SwitchProHandshakePolicy::OnInputReport(st, 0x81u, 0x02u, full) == SW_HS_ACT_SEND_04 &&
           st == SW_HS_SENT_04,
           "#55 Switch Pro 0x81/0x02 triggers 80 04 HID-only mode");
        ck(SwitchProHandshakePolicy::OnInputReport(st, 0x30u, 0x00u, full) == SW_HS_ACT_NONE &&
           st == SW_HS_SENT_04 && full,
           "#38 Switch Pro 0x30 input does not cut the handshake short");
        ck(SwitchProHandshakePolicy::OnTick(st, full, 99u, retries) == SW_HS_ACT_NONE &&
           SwitchProHandshakePolicy::OnTick(st, full, 100u, retries) == SW_HS_ACT_SEND_FULL_MODE &&
           retries == 1u,
           "#38 Switch Pro still gets rumble/mode/LED once");
        ck(SwitchProHandshakePolicy::OnTick(st, full, 5000u, retries) == SW_HS_ACT_NONE &&
           st == SW_HS_DONE && retries == 1u &&
           SwitchProHandshakePolicy::OnTick(st, full, 9000u, retries) == SW_HS_ACT_NONE,
           "#55 Switch Pro OnTick stays idle afterwards");
    }
    {
        uint8_t st = SW_HS_WAIT_INIT;
        bool full = false;
        uint8_t retries = 0u;
        ck(SwitchProHandshakePolicy::OnTick(st, full, 59u, retries) == SW_HS_ACT_NONE &&
           SwitchProHandshakePolicy::OnTick(st, full, 60u, retries) == SW_HS_ACT_SEND_02 &&
           st == SW_HS_SENT_02,
           "#55 Switch Pro grace fallback sends 80 02 at 60ms if silent");
        ck(SwitchProHandshakePolicy::OnTick(st, full, 79u, retries) == SW_HS_ACT_NONE &&
           SwitchProHandshakePolicy::OnTick(st, full, 80u, retries) == SW_HS_ACT_SEND_04 &&
           st == SW_HS_SENT_04,
           "#55 Switch Pro grace fallback sends 80 04 at 80ms");
        ck(SwitchProHandshakePolicy::OnTick(st, full, 799u, retries) == SW_HS_ACT_NONE &&
           SwitchProHandshakePolicy::OnTick(st, full, 800u, retries) == SW_HS_ACT_SEND_FULL_MODE &&
           retries == 1u,
           "#55 Switch Pro lazy full-mode request fires at 800ms if no 0x30 yet");
        ck(SwitchProHandshakePolicy::OnTick(st, full, 1200u, retries) == SW_HS_ACT_SEND_FULL_MODE &&
           SwitchProHandshakePolicy::OnTick(st, full, 1200u, retries) == SW_HS_ACT_SEND_FULL_MODE &&
           retries == 3u &&
           SwitchProHandshakePolicy::OnTick(st, full, 5000u, retries) == SW_HS_ACT_NONE,
           "#55 Switch Pro full-mode retries capped at 3");
    }
}

static void TestGuidePanelTranslations() {
    // Cada texto nuevo del panel de la Guia existe y no esta vacio en los 7
    // idiomas; los formatos conservan los mismos especificadores en el mismo orden.
    for (int lang = 0; lang < LANG_COUNT; ++lang) {
        Lang_Set(static_cast<u8>(lang));
        bool allFilled = true;
        for (int id = LT_GP_SOUND; id <= LT_GP_ST_NO_ADAPTER; ++id) {
            const wchar_t* s = LT(static_cast<LangText>(id));
            if (!s || s[0] == L'\0') allFilled = false;
        }
        ck(allFilled, "panel Guia: todos los textos presentes en el idioma");
        wchar_t sig[3][32];
        const LangText fmts[3] = { LT_GP_DEVICE_FMT, LT_GP_MIC_FMT, LT_GP_MAIN_FMT };
        for (int f = 0; f < 3; ++f) {
            int n = 0;
            const wchar_t* s = LT(fmts[f]);
            for (; *s && n < 30; ++s) {
                if (*s == L'%' && s[1] == L'%') { ++s; continue; }
                if (*s == L'%') { sig[f][n++] = s[1]; }
            }
            sig[f][n] = L'\0';
        }
        ck(wcscmp(sig[0], L"ddssss") == 0, "formato Dispositivo: %d %d %s %s %s %s");
        ck(wcscmp(sig[1], L"us") == 0, "formato Microfono: %u %s");
        ck(wcscmp(sig[2], L"suuus") == 0, "formato panel principal: %s %u %u %u %s");
    }
    Lang_Set(LANG_EN);
}

static void TestLaunchIniEditorAndSmartHackDetection() {
    // 1) Deteccion de conflictos incluyendo Blue360, BT360, UsbdSecPatch, hiddriver, AmpJack, NetUSB360:
    ck(LaunchIni_IsConflictingPlugin("Hdd:\\bt360.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\Blue360.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\Apps\\Blue360\\Blue360Plugin.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\UsbdSecPatch.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\XInputCapsPatch.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\hiddriver.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\hiddriver360.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\AmpJack.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\xw.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\xa.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\NetUsb360.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\NetUsb360-acksmall.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\UsbNet360.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\UsbNet360-acksmall.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\CUsbEnet.xex") &&
       LaunchIni_IsConflictingPlugin("Hdd:\\CUsbEnet-acksmall.xex"),
       "detecta todos los .xex reales de Blue360/BT360, AmpJack, NetUsb360/UsbNet360, CUsbEnet, UsbdSecPatch, XInputCapsPatch y hiddriver");
    ck(!LaunchIni_IsConflictingPlugin("Hdd:\\AnyLink360.xex") &&
       !LaunchIni_IsConflictingPlugin("Hdd:\\Omni360\\Omni360.xex") &&
       !LaunchIni_IsConflictingPlugin("Hdd:\\xbdm.xex") &&
       !LaunchIni_IsConflictingPlugin("Hdd:\\Proto.xex"),
       "no marca AnyLink360, Omni360 ni plugins ajenos (xbdm/Proto) como conflicto");
    ck(strcmp(LaunchIni_ConflictLabel("Hdd:\\Blue360.xex"), "Blue360/BT360") == 0 &&
       strcmp(LaunchIni_ConflictLabel("Hdd:\\bt360.xex"), "Blue360/BT360") == 0,
       "etiqueta humana de Blue360/BT360 correcta");

    // 2) Edicion de launch.ini preservando [Paths] Default = Aurora y plugins ajenos:
    const char* sampleIni =
        "[Paths]\r\n"
        "Default = Hdd:\\Apps\\Aurora\\Aurora.xex\r\n"
        "[Plugins]\r\n"
        "plugin1 = Hdd:\\xbdm.xex\r\n"
        "plugin2 = Hdd:\\bt360.xex\r\n"
        "plugin3 = Hdd:\\UsbdSecPatch.xex\r\n"
        "plugin4 = \r\n"
        "plugin5 = Hdd:\\Proto.xex\r\n"
        "[Settings]\r\n"
        "noupdater = true\r\n";
    LaunchIniSlots parsed;
    LaunchIni_ParseSlots(sampleIni, parsed);
    ck(parsed.hasDefault && strcmp(parsed.defaultPath, "Hdd:\\Apps\\Aurora\\Aurora.xex") == 0,
       "parsea Default = Aurora correctamente");
    ck(!parsed.slots[0].isConflict && parsed.slots[1].isConflict && parsed.slots[2].isConflict &&
       parsed.slots[3].isEmpty && !parsed.slots[4].isConflict,
       "clasifica slots libres, ajenos y conflictos (Blue360 + UsbdSecPatch)");

    char edited[4096];
    int chosenSlot = 0, removed = 0;
    ck(LaunchIni_Edit(sampleIni, "Hdd:\\AnyLink360.xex", 0, true, edited, sizeof(edited), &chosenSlot, &removed),
       "LaunchIni_Edit limpia conflictos y coloca AnyLink360 en el primer hueco libre");
    ck(chosenSlot == 2 && removed == 2, "reutiliza plugin2 liberado y reporta 2 conflictos eliminados");
    ck(strstr(edited, "Default = Hdd:\\Apps\\Aurora\\Aurora.xex") != NULL &&
       strstr(edited, "plugin1 = Hdd:\\xbdm.xex") != NULL &&
       strstr(edited, "plugin2 = Hdd:\\AnyLink360.xex") != NULL &&
       strstr(edited, "plugin5 = Hdd:\\Proto.xex") != NULL &&
       strstr(edited, "bt360.xex") == NULL &&
       strstr(edited, "UsbdSecPatch.xex") == NULL &&
       strstr(edited, "noupdater = true") != NULL,
       "preserva Aurora, xbdm, Proto y Settings mientras elimina Blue360 y UsbdSecPatch");

    // 3) Reemplazo limpio de version antigua de AnyLink en su mismo slot:
    const char* oldAnyLinkIni =
        "[Plugins]\r\n"
        "plugin1 = Hdd:\\xbdm.xex\r\n"
        "plugin2 = Hdd:\\AnyLink360.xex\r\n"
        "plugin3 = Hdd:\\Blue360.xex\r\n";
    ck(LaunchIni_Edit(oldAnyLinkIni, "Hdd:\\AnyLink360.xex", 0, true, edited, sizeof(edited), &chosenSlot, &removed) &&
       chosenSlot == 2 && removed == 1 && strstr(edited, "Blue360") == NULL,
       "mantiene el slot previo de AnyLink y limpia Blue360");

    // 4) Fail-closed cuando los 5 slots estan ocupados por plugins no conflictivos en modo auto:
    const char* fullIni =
        "[Plugins]\r\n"
        "plugin1 = Hdd:\\a.xex\r\nplugin2 = Hdd:\\b.xex\r\nplugin3 = Hdd:\\c.xex\r\n"
        "plugin4 = Hdd:\\d.xex\r\nplugin5 = Hdd:\\e.xex\r\n";
    ck(!LaunchIni_Edit(fullIni, "Hdd:\\AnyLink360.xex", 0, true, edited, sizeof(edited), &chosenSlot, &removed),
       "auto fail-closed si los 5 slots tienen plugins ajenos");
    ck(LaunchIni_Edit(fullIni, "Hdd:\\AnyLink360.xex", 4, true, edited, sizeof(edited), &chosenSlot, &removed) &&
       chosenSlot == 4 && strstr(edited, "plugin4 = Hdd:\\AnyLink360.xex") != NULL,
       "slot explicito reemplaza el slot seleccionado por el usuario");

    // 5) Deteccion inteligente del hack (RGH vs ABadAvatar vs Peer Pressure):
    HackDetectSignals s;
    bool conf = false;
    memset(&s, 0, sizeof(s)); s.filePpLoaderExists = true;
    ck(LaunchIni_DetectHackFromSignals(s, &conf) == 2 && conf, "detecta Peer Pressure por pploader");
    memset(&s, 0, sizeof(s)); s.fileXeUnshackleOnUsb = true; s.fileHddLaunchIniExists = true;
    ck(LaunchIni_DetectHackFromSignals(s, &conf) == 1 && conf, "detecta ABadAvatar por XeUnshackle en Usb0:");
    memset(&s, 0, sizeof(s)); s.fileUsbLaunchIniExists = true; s.fileHddLaunchIniExists = false;
    ck(LaunchIni_DetectHackFromSignals(s, &conf) == 1 && conf, "detecta ABadAvatar por launch.ini exclusivo en Usb0:");
    memset(&s, 0, sizeof(s)); s.fileHddLaunchIniExists = true;
    ck(LaunchIni_DetectHackFromSignals(s, &conf) == 0 && conf, "detecta RGH/JTAG por launch.ini en Hdd1:");
    memset(&s, 0, sizeof(s));
    ck(LaunchIni_DetectHackFromSignals(s, &conf) == 0 && !conf, "fallback seguro a RGH con baja confianza sin senales");

    // 6) Comparacion SemVer para comprobacion opcional de actualizacion al inicio:
    ck(LaunchIni_ParseSemVer("5.1.0") == 0x00050100u && LaunchIni_ParseSemVer("v5.2.3") == 0x00050203u,
       "ParseSemVer convierte 5.1.0 y v5.2.3 correctamente");
    ck(LaunchIni_IsNewerVersion(0x00050200u, 0x00050100u, true, 0x00050100u) &&
       LaunchIni_IsNewerVersion(0x00050100u, 0x00050100u, true, 0x00050000u) &&
       !LaunchIni_IsNewerVersion(0x00050100u, 0x00050100u, true, 0x00050100u) &&
       !LaunchIni_IsNewerVersion(0x00050000u, 0x00050100u, false, 0u),
       "IsNewerVersion detecta versiones nuevas de Manager o plugin sin falsos positivos");
}

static void TestV51GuideHudDebounceEnetFixes() {
    // #58: la IAT de hud.xex solo puede contener 714/745. Los ordinales que
    // usa Nova/Aurora/FSD para el HUD deben quedar intactos.
    ck(kGuideHudIatOrdinalCount == 2u && kGuideHudIatOrdinals[0] == 714u &&
       kGuideHudIatOrdinals[1] == 745u,
       "#58 lista IAT hud.xex contiene exactamente {714,745}");
    const uint32_t forbidden[] = { 855u, 857u, 858u, 867u, 863u, 802u, 421u };
    for (unsigned i = 0; i < sizeof(forbidden) / sizeof(forbidden[0]); ++i) {
        ck(!GuideHookPolicy_IsHudIatOrdinal(forbidden[i]),
           "#58 ordinal de hud.xex prohibido en la IAT");
    }
    ck(GUIDE_SCENE_CREATE_ORDINAL == 855u && GUIDE_TRAMPOLINE_SETTLE_MS >= 15000u,
       "#58 rename usa trampolin xam@855 tras el asentamiento");
    ck(XboxIatHookPolicy::IsIndirectThunk(reinterpret_cast<const void*>(1)) &&
       !XboxIatHookPolicy::IsIndirectThunk(0) &&
       XboxIatHookPolicy::ShouldPatchIndirectSlot(true, false) &&
       !XboxIatHookPolicy::ShouldPatchIndirectSlot(true, true) &&
       !XboxIatHookPolicy::ShouldPatchThunk(true, false) &&
       XboxIatHookPolicy::ShouldPatchThunk(false, false) &&
       !XboxIatHookPolicy::ShouldPatchThunk(false, true),
       "#58 thunk indirecto lwz solo parchea su slot, nunca WriteJump16");

    // Panel verde: debounce de 800 ms de cambios interactivos de config.ini.
    uint32_t last = 0u;
    ck(ConfigSaveDebouncePolicy::Observe(true, 1000u, last) && last == 1000u,
       "debounce config: primer cambio registra 1000 ms");
    ck(!ConfigSaveDebouncePolicy::Due(false, last, 1799u) &&
       ConfigSaveDebouncePolicy::Due(false, last, 1800u),
       "debounce config: guarda exactamente a los 800 ms del ultimo cambio");
    ck(ConfigSaveDebouncePolicy::Observe(true, 1500u, last) && last == 1500u &&
       !ConfigSaveDebouncePolicy::Due(false, last, 2200u) &&
       ConfigSaveDebouncePolicy::Due(false, last, 2300u),
       "debounce config: cada cambio reinicia la espera");
    ck(ConfigSaveDebouncePolicy::Due(true, 0u, 9999u),
       "debounce config: needSaveNow guarda inmediato");
    ck(ConfigSaveDebouncePolicy::HasPending(true, 0u) &&
       ConfigSaveDebouncePolicy::HasPending(false, 500u) &&
       !ConfigSaveDebouncePolicy::HasPending(false, 0u),
       "debounce config: detecta peticion pendiente al apagar");

    // #58 HUD: no envenenar g_pic con fetch sin decodificacion valida.
    ck(HudFetchPolicy_CanTakeOwn(1u, 2u, 1),
       "HUD g_pic acepta fetch propio con decode_fetch SK_NONE");
    ck(!HudFetchPolicy_CanTakeOwn(1u, 2u, 0),
       "HUD g_pic rechaza fetch con base 0 / decode fallido");
    ck(!HudFetchPolicy_CanTakeOwn(0u, 2u, 1) &&
       !HudFetchPolicy_CanTakeOwn(1u, 3u, 1),
       "HUD g_pic exige info[0]!=0 y tipo/fetch 2");
    {
        ck(!HudVisibilityPolicy_Confirmed(0, 0, 0, 0, 0, 0, 0, 0),
           "HUD overlay: draws sin scan-out no confirma visibilidad");
        ck(HudVisibilityPolicy_Confirmed(0, 0, 0, 0, 1, 0, 0, 0),
           "HUD overlay: pres_yes confirma panel en scan-out");
        ck(HudVisibilityPolicy_Confirmed(0, 0, 0, 0, 0, 0, 1, 0),
           "HUD overlay: ens_draw confirma redibujo en scan-out");
        ck(HudVisibilityPolicy_Confirmed(0, 0, 0, 0, 0, 0, 0, 1),
           "HUD overlay: swap que coincide con scan-out confirma");
    }
    ck(HudScanoutPolicy_GpuBase(0x1E308000u, 1280u, 1280u) == 0xFE308000u &&
       HudScanoutPolicy_GpuBase(0x1F913000u, 640u, 640u) == 0xFF913000u,
       "HUD scan-out usa alias GPU 0xE0000000+phys con pitch coincidente");
    ck(HudScanoutPolicy_GpuBase(0x1E308000u, 1280u, 640u) == 0u &&
       HudScanoutPolicy_GpuBase(0u, 640u, 640u) == 0u &&
       HudScanoutPolicy_GpuBase(0x1E308001u, 640u, 640u) == 0u &&
       HudScanoutPolicy_GpuBase(0x20000000u, 640u, 640u) == 0u,
       "HUD scan-out rechaza pitch, direccion o alineacion invalidos");

    // #59 NIC: longitud de XNET_OPT_NODE_ID y escaneo de todos los usuarios.
    ck(EnetNicPolicy::kNodeIdOption == 0x2F00u && EnetNicPolicy::kNodeIdLength == 6u,
       "#59 NicDoGetOpt 0x2F00 devuelve longitud 6 de CEnetAddr");
    ck(EnetNicPolicy::IsStandardRetailUser(true, true) &&
       !EnetNicPolicy::IsStandardRetailUser(true, false) &&
       !EnetNicPolicy::IsStandardRetailUser(false, true),
       "#59 solo usuarios retail validos con filtro estandar");
    ck(EnetNicPolicy::ShouldContinueExistingUserScan(0u, 16u) &&
       EnetNicPolicy::ShouldContinueExistingUserScan(1u, 16u) &&
       !EnetNicPolicy::ShouldContinueExistingUserScan(16u, 16u),
       "#59 AttachExistingRetailTitleUser no se corta en el primer usuario");
}

static void TestV51PowerAAndManagerRevision() {
    // #60: el dongle RF PS3 PowerA (20D6:576D) mantiene el decoder generico y no
    // usa el output report del DualShock 3: su formato (8 bytes) esta en rumble_proto.h.
    ck(!Hid_UsesPs3OutputProtocol(0x20D6u, 0x576Du, HID_FAMILY_GENERIC),
       "#60 PowerA 20D6:576D fuera de la salida PS3");
    ck(Hid_UsesPs3OutputProtocol(0x054Cu, 0x0268u, HID_FAMILY_PS3) &&
       !Hid_UsesPs3OutputProtocol(0x20D6u, 0x576Eu, HID_FAMILY_GENERIC),
       "#60 salida PS3 se conserva para familia PS3 y no se generaliza a otros VID/PID");
    ck(Hid_DetectFamily(0x20D6u, 0x576Du) == HID_FAMILY_GENERIC,
       "#60 perfil de entrada PowerA 20D6:576D sigue siendo generico");
    ck(Hid_NeedsPs3UsbInitialization(HID_FAMILY_PS3) &&
       !Hid_NeedsPs3UsbInitialization(Hid_DetectFamily(0x20D6u, 0x576Du)),
       "#60 receptor RF generico no recibe inicializacion ni sixpair DS3");

    // Manager: una revision nueva de la misma version tambien avisa.
    ck(LaunchIni_IsSameVersionNewRevision(
           0x00050100u, 0x00050100u,
           "20261222-1200+aaaaaaaa", "20261222-1155+05bd9fff"),
       "Manager avisa por build distinto de la misma version 5.1.0");
    ck(!LaunchIni_IsSameVersionNewRevision(
           0x00050100u, 0x00050100u,
           "20261222-1155+05bd9fff", "20261222-1155+05bd9fff"),
       "Manager no avisa si version y build remotos son iguales");
    ck(!LaunchIni_IsSameVersionNewRevision(
           0x00050101u, 0x00050100u,
           "20261222-1200+aaaaaaaa", "20261222-1155+05bd9fff") &&
       !LaunchIni_IsSameVersionNewRevision(
           0x00050100u, 0x00050100u, "", "20261222-1155+05bd9fff") &&
         !LaunchIni_IsSameVersionNewRevision(
             0x00050100u, 0x00050100u, "20261222-1200+aaaaaaaa", ""),
       "Manager revision no avisa por version distinta ni builds ausentes");
    // Audio BT: si lastDeviceAddress apunta a un altavoz apagado, rotar a los
    // demas dispositivos de audio guardados en vez de quedarse en el primero.
    const bool audioMix[] = { true, false, true, true };
    ck(BtAudioReconnectPolicy_NextIndex(audioMix, 4, -1) == 0,
       "BT audio auto-reconnect empieza por indice 0 si no hay preferido");
    ck(BtAudioReconnectPolicy_NextIndex(audioMix, 4, 0) == 2 &&
       BtAudioReconnectPolicy_NextIndex(audioMix, 4, 2) == 3 &&
       BtAudioReconnectPolicy_NextIndex(audioMix, 4, 3) == 0,
       "BT audio auto-reconnect rota entre todos los audios guardados");
    ck(BtAudioReconnectPolicy_NextIndex(audioMix, 4, 1) == 2 &&
       BtAudioReconnectPolicy_NextIndex(audioMix, 4, 99) == 0 &&
       BtAudioReconnectPolicy_NextIndex(audioMix, 0, 0) == -1,
       "BT audio auto-reconnect salta HID y soporta cursor inicial/invalido");
    ck(CloudCompat_IsGodStixEntry(0xFFFF011Du) &&
       CloudCompat_IsGodStixEntry(0x05AB81F0u) &&
       CloudCompat_IsGodStixEntry(0xFFFE4E50u) &&
       !CloudCompat_IsGodStixEntry(0x30000EC8u),
       "Compatibilidad cloud se activa para tienda, lanzador y NexusPlay");
    ck(CloudCompat_NextActive(false, 0x05AB81F0u) &&
       CloudCompat_NextActive(false, 0xFFFF011Du) &&
       CloudCompat_NextActive(false, 0xFFFE4E50u) &&
       CloudCompat_NextActive(true, 0x05AB81F0u) &&
       CloudCompat_NextActive(true, 0xFFFF011Du) &&
       CloudCompat_NextActive(true, 0xFFFE4E50u) &&
       CloudCompat_NextActive(true, 0x5454084Eu) &&
       !CloudCompat_NextActive(true, 0xF5D10000u) &&
       !CloudCompat_NextActive(true, 0xFFFE07D1u) &&
       !CloudCompat_NextActive(false, 0x5454084Eu),
       "Latch cloud: tienda/lanzador entran, cualquier juego permanece activo y solo sale al dashboard");

    // Secuencia real: Aurora -> tienda -> lanzador -> juego -> Aurora -> juego local.
    const unsigned int seq[] = { 0xF5D10000u, 0x05AB81F0u, 0xFFFF011Du,
                                 0x5454084Eu, 0xF5D10000u, 0x5454084Eu };
    const bool expected[] = { false, true, true, true, false, false };
    bool latch = false;
    bool seqOk = true;
    for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); ++i) {
        latch = CloudCompat_NextActive(latch, seq[i]);
        seqOk = seqOk && (latch == expected[i]);
    }
    ck(seqOk, "Latch cloud: entra una vez, sale en Aurora y no se reactiva con un juego local");
}

int main() {
    TestShanWan0575VsDs3();
    TestXbox360HidInput();
    TestDs4OgXboxStartAndGuide();
    TestXiaomiBtGamepad();
    TestSteamController();
    TestGipAuthV1Rsa();
    TestColdBootAllowlistAndAicSemi();
    TestFirmwareValidation();
    TestBtAndBleFixes();
    TestDefAndIpcOrdinalsMatch();
    TestReconnectNotificationTexts();
    TestEasySmxFlydigiSwapAndSwitchPro();
    TestGuidePanelTranslations();
    TestLaunchIniEditorAndSmartHackDetection();
    TestV51GuideHudDebounceEnetFixes();
    TestV51PowerAAndManagerRevision();
    printf("test_v5_fixes: checks=%d fails=%d\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
