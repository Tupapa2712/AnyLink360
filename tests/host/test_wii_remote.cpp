// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdio.h>
#include <string.h>

#include "src/hid_parse.h"
#include "src/wii_calib.h"

static int failures = 0;

static void Check(bool condition, const char* message) {
    if (!condition) {
        ++failures;
        printf("FAIL: %s\n", message);
    }
}

// #63: calibracion de fabrica del Nunchuk con datos sinteticos.
static void CheckNunchukCalibration() {
    u8 block[16] = { 128, 128, 128, 0, 154, 154, 154, 0, 224, 32, 126, 219, 36, 132, 0, 0 };
    WiiStickCal cal;
    Check(WiiCalib_ParseBlock(block, cal) && cal.xMax == 224 && cal.xMin == 32 && cal.xCtr == 126 &&
          cal.yMax == 219 && cal.yMin == 36 && cal.yCtr == 132, "calibration block field order");
    u8 sum = 0;
    for (int i = 0; i < 14; ++i) sum = (u8)(sum + block[i]);
    Check(!WiiCalib_ChecksumOk(block), "wrong checksum detected");
    block[14] = (u8)(sum + 0x55);
    block[15] = (u8)(sum + 0xAA);
    Check(WiiCalib_ChecksumOk(block), "checksum accepted");

    u8 bad[16];
    WiiStickCal untouched = cal;
    memset(bad, 0xFF, sizeof(bad));
    Check(!WiiCalib_ParseBlock(bad, untouched) && untouched.xCtr == 126, "all-FF block rejected");
    memset(bad, 0, sizeof(bad));
    Check(!WiiCalib_ParseBlock(bad, untouched), "all-zero block rejected");
    memcpy(bad, block, sizeof(bad));
    bad[10] = 60;
    Check(!WiiCalib_ParseBlock(bad, untouched), "off-center X rejected");
    memcpy(bad, block, sizeof(bad));
    bad[11] = 140;
    Check(!WiiCalib_ParseBlock(bad, untouched), "short Y range rejected");

    Check(WiiCalib_ScaleAxis(126, 32, 126, 224) == 0 && WiiCalib_ScaleAxis(132, 32, 126, 224) == 0 &&
          WiiCalib_ScaleAxis(120, 32, 126, 224) == 0, "center and deadzone are zero");
    Check(WiiCalib_ScaleAxis(133, 32, 126, 224) > 0 && WiiCalib_ScaleAxis(119, 32, 126, 224) < 0,
          "first step outside the deadzone moves");
    Check(WiiCalib_ScaleAxis(224, 32, 126, 224) == 32767 && WiiCalib_ScaleAxis(32, 32, 126, 224) == -32767,
          "calibrated extremes reach full scale");
    Check(WiiCalib_ScaleAxis(255, 32, 126, 224) == 32767 && WiiCalib_ScaleAxis(0, 32, 126, 224) == -32767,
          "beyond the extremes clamps");

    short x = 111, y = 222;
    const u8 r32[] = { 0x32, 0, 0, 224, 36, 0, 0, 0, 3 };
    Check(WiiCalib_Apply(r32, sizeof(r32), cal, x, y) && x == 32767 && y == -32767, "apply on 0x32");
    const u8 r35[] = { 0x35, 0, 0, 1, 2, 3, 126, 132, 0, 0, 0, 3 };
    Check(WiiCalib_Apply(r35, sizeof(r35), cal, x, y) && x == 0 && y == 0, "apply on 0x35 centers");
    x = 111; y = 222;
    const u8 empty[] = { 0x32, 0, 0, 255, 255, 255, 255, 255, 255 };
    const u8 core[] = { 0x30, 0, 0 };
    Check(!WiiCalib_Apply(empty, sizeof(empty), cal, x, y) && !WiiCalib_Apply(core, sizeof(core), cal, x, y) &&
          !WiiCalib_Apply(r32, 8, cal, x, y) && x == 111 && y == 222, "no extension leaves axes untouched");

    u8 reply[22] = { 0x21, 0, 0, 0xF0, 0x00, 0x20 };
    memcpy(reply + 6, block, 16);
    uint16_t addr = 0;
    const uint8_t* data = 0;
    int size = 0;
    Check(WiiCalib_ParseReadReply(reply, sizeof(reply), addr, data, size) == 0 && addr == 0x0020 &&
          size == 16 && data == reply + 6, "read reply parsed");
    Check(WiiCalib_ParseReadReply(reply, 10, addr, data, size) == -1, "truncated read reply rejected");
    reply[3] = 0xF8;
    Check(WiiCalib_ParseReadReply(reply, sizeof(reply), addr, data, size) == 8, "read error reported");

    WiiCalTable table, loaded;
    memset(&table, 0, sizeof(table));
    u8 mac[6] = { 1, 2, 3, 4, 5, 6 };
    Check(WiiCalib_Upsert(table, mac, cal) && !WiiCalib_Upsert(table, mac, cal) && table.count == 1,
          "unchanged calibration is not rewritten");
    u8 file[kWiiCalFileMax];
    const size_t n = WiiCalib_Serialize(table, file, sizeof(file));
    Check(n == 24 && WiiCalib_Parse(file, n, loaded) && loaded.count == 1 &&
          WiiCalib_Find(loaded, mac) == 0 && memcmp(&loaded.cal[0], &cal, sizeof(cal)) == 0,
          "calibration file round trip");
    file[10] ^= 1;
    Check(!WiiCalib_Parse(file, n, loaded) && loaded.count == 0, "bad CRC leaves the table empty");
    file[10] ^= 1;
    Check(!WiiCalib_Parse(file, n - 1, loaded), "truncated file rejected");
    for (int i = 0; i < kWiiCalMaxEntries; ++i) {
        mac[5] = (u8)(10 + i);
        WiiCalib_Upsert(table, mac, cal);
    }
    mac[5] = 6;
    Check(table.count == kWiiCalMaxEntries && WiiCalib_Find(table, mac) < 0, "full table drops the oldest");
}

int main() {
    CheckNunchukCalibration();
    HidPadState pad;
    const u8 buttons[] = { 0x30, 0x19, 0x8c };
    Check(DecodeWiiRemote(buttons, sizeof(buttons), pad), "core report accepted");
    Check(pad.buttons == 0x3415u && pad.leftX == -30000 && pad.leftY == 30000,
          "core buttons use the correct bytes");

    const u8 nunchuk32[] = { 0x32, 0, 0, 200, 255, 0x33, 0x44, 0x55, 0x02 };
    Check(DecodeWiiRemote(nunchuk32, sizeof(nunchuk32), pad), "0x32 accepted");
    Check(pad.leftX == 18432 && pad.leftY == 32512 && pad.buttons == 0x0200u &&
          pad.rawButtons == (1u << 5),
          "0x32 extension offset, axes and active-low Z");

    const u8 nunchuk35[] = { 0x35, 0, 0, 1, 2, 3, 0, 0, 0x04, 0, 0, 0x01 };
    Check(DecodeWiiRemote(nunchuk35, sizeof(nunchuk35), pad), "0x35 accepted");
    Check(pad.leftX == -32768 && pad.leftY == -32768 && pad.buttons == 0x0100u &&
          pad.rawButtons == (1u << 4),
          "0x35 extension offset, minimum axes and active-low C");

    const u8 released[] = { 0x35, 0, 0, 1, 2, 3, 128, 128, 3, 4, 5, 3 };
    Check(DecodeWiiRemote(released, sizeof(released), pad) && pad.buttons == 0 &&
          pad.leftX == 0 && pad.leftY == 0, "released C and Z remain released");
    const u8 both[] = { 0x32, 0, 0, 255, 255, 255, 0, 0, 0 };
    Check(DecodeWiiRemote(both, sizeof(both), pad) && pad.buttons == 0x0300u &&
          pad.leftX == 32512 && pad.leftY == 32512,
          "both extension buttons pressed with maximum axes");

    const u8 noExtension[] = { 0x32, 0x08, 0, 255, 255, 255, 255, 255, 255 };
    Check(DecodeWiiRemote(noExtension, sizeof(noExtension), pad) &&
          pad.buttons == 0x0001u && pad.leftX == 0 && pad.leftY == 30000,
          "empty extension retains D-pad fallback");

    const u8 truncated[] = { 0x32, 0x01, 0, 255, 255, 0, 0, 0 };
    Check(DecodeWiiRemote(truncated, sizeof(truncated), pad) &&
          pad.buttons == 0x0004u && pad.leftX == -30000 && pad.leftY == 0,
          "truncated extension does not read or invent Nunchuk data");
    Check(!DecodeWiiRemote(buttons, 2, pad), "truncated core report rejected");
    Check(!DecodeWiiRemote(0, 3, pad), "null report rejected");

    HidDeviceInfo info;
    memset(&info, 0, sizeof(info));
    info.family = HID_FAMILY_WII_REMOTE;
    Check(Hid_DecodeGamepad(info, nunchuk32, sizeof(nunchuk32), pad) &&
          pad.leftX == 18432 && pad.leftY == 32512 && pad.buttons == 0x0200u,
          "Wii family dispatch decodes Nunchuk input");

    printf("test_wii_remote: failures=%d\n", failures);
    return failures ? 1 : 0;
}
